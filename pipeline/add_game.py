#!/usr/bin/env python3
"""Unified, atomic game ingestion pipeline for Curator OS (`cli.py add <rom>`).

Replaces ad-hoc chained scripts with a declarative, fail-fast stage pipeline:
  - Identifies ROM via binary header + No-Intro CRC32 (NES, SNES, MD, 32X, SMS, GG, GB/GBC, GBA, NGPC)
  - Copies ROM onto SD card and optionally seeds Wikipedia/boxart/PT-BR
  - Rebuilds catalog.tsv (preserving all existing IDs), CDB3, CSX1 search, CVEC vectors, RA index
    with a single shared `catalog_gen` stamp
  - Publishes all compiled binaries to `<sd>/frogui/curator/` together from a staging directory
  - Tracks per-game stage completion & paid spend in `curator-data/pipeline_state.json`
"""
from __future__ import annotations

import csv
import dataclasses
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path
from typing import Any, Callable

REPO_ROOT = Path(__file__).resolve().parent.parent
if str(REPO_ROOT) not in sys.path:
    sys.path.insert(0, str(REPO_ROOT))

from pipeline import rom_scanner
from studio.env_config import atomic_write_bytes, atomic_write_text

DEFAULT_MAX_USD = 0.50


@dataclasses.dataclass(frozen=True)
class StageSpec:
    name: str
    inputs: tuple[str, ...]
    outputs: tuple[str, ...]
    paid: bool
    required: bool
    estimated_usd: float = 0.0


STAGES: tuple[StageSpec, ...] = (
    StageSpec(
        name="identify_and_copy_rom",
        inputs=("rom_file",),
        outputs=("sd/roms/<platform>/<rom>",),
        paid=False,
        required=True,
    ),
    StageSpec(
        name="sync_catalog",
        inputs=("sd/roms/*",),
        outputs=("catalog.tsv", "collections.tsv", "museum.tsv"),
        paid=False,
        required=True,
    ),
    StageSpec(
        name="build_cdb3",
        inputs=("catalog.tsv", "custom_games.json", "deep_dossiers.json"),
        outputs=("curator_store.cdb3", "v5_secrets.bin", "v5_journeys.bin", "v5_hardware.bin"),
        paid=False,
        required=True,
    ),
    StageSpec(
        name="build_search_index",
        inputs=("curator_store.cdb3",),
        outputs=("curator_search.idx", "search_index.sqlite"),
        paid=False,
        required=True,
    ),
    StageSpec(
        name="build_vectors",
        inputs=("catalog.tsv", "deep_dossiers.json", "relations.json"),
        outputs=("v8_vectors.bin",),
        paid=False,
        required=True,
    ),
    StageSpec(
        name="build_ra_index",
        inputs=("catalog.tsv", "sd/roms/*"),
        outputs=("ra_index.bin", "ra_hashes.tsv"),
        paid=False,
        required=False,
    ),
    StageSpec(
        name="paid_x_harvest",
        inputs=("game_id",),
        outputs=("cache/x_production_2200.sqlite3",),
        paid=True,
        required=False,
        estimated_usd=0.02,
    ),
    StageSpec(
        name="paid_dossier_anthropic",
        inputs=("game_id",),
        outputs=("cache/dossier_pipeline_prod",),
        paid=True,
        required=False,
        estimated_usd=0.05,
    ),
    StageSpec(
        name="paid_fable_start_lines",
        inputs=("game_id",),
        outputs=("curator-data/fable_distilled_pairs.jsonl.gz", "curator_fable_pack.bin"),
        paid=True,
        required=False,
        estimated_usd=0.01,
    ),
)


def _load_pipeline_state(state_path: Path) -> dict[str, Any]:
    if state_path.is_file():
        try:
            data = json.loads(state_path.read_text(encoding="utf-8"))
            if isinstance(data, dict):
                data.setdefault("games", {})
                return data
        except (ValueError, OSError):
            pass
    return {"schema_version": "1.0", "games": {}}


def _save_pipeline_state(state_path: Path, state: dict[str, Any]) -> None:
    state["updated_at"] = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())
    atomic_write_text(state_path, json.dumps(state, ensure_ascii=False, indent=2) + "\n")


def _find_game_id_for_rom(catalog_tsv: Path, platform: str, filename: str) -> str | None:
    target = f"/mnt/sdcard/roms/{platform}/{filename}"
    if not catalog_tsv.is_file():
        return None
    with catalog_tsv.open(encoding="utf-8", errors="ignore") as f:
        for row in csv.DictReader(f, delimiter="\t"):
            if row.get("orig_path") == target or row.get("ptbr_path") == target:
                return (row.get("id") or "").strip() or None
    return None


def _run_step(cmd: list[str], label: str) -> None:
    res = subprocess.run(cmd, cwd=str(REPO_ROOT), capture_output=True, text=True)
    if res.returncode != 0:
        detail = (res.stderr or res.stdout or "").strip()[-800:]
        raise RuntimeError(f"Stage '{label}' failed (rc={res.returncode}): {detail}")


def _publish_staging_dir(stage_curator_dir: Path, target_curator_dir: Path) -> list[str]:
    """Atomically publish all staged binary packs together into target_curator_dir."""
    target_curator_dir.mkdir(parents=True, exist_ok=True)
    published: list[str] = []
    for item in sorted(stage_curator_dir.iterdir()):
        if not item.is_file() or item.name.endswith(".tmp"):
            continue
        atomic_write_bytes(target_curator_dir / item.name, item.read_bytes())
        published.append(item.name)
    return published


def add_game(
    rom_path: Path,
    *,
    sd_root: Path,
    data_dir: Path | None = None,
    dry_run: bool = False,
    fetch_web: bool = False,
    scrape_cover: bool = False,
    apply_ptbr: bool = False,
    run_paid: bool = False,
    max_usd: float = DEFAULT_MAX_USD,
    offline_ra: bool = True,
    force_shrink: bool = False,
    paid_runner: Callable[[StageSpec, str, float], float] | None = None,
) -> dict[str, Any]:
    """Run the unified add-game pipeline for a single ROM."""
    rom_path = Path(rom_path).resolve()
    if not rom_path.is_file():
        raise FileNotFoundError(f"ROM file not found: {rom_path}")

    sd_root = Path(sd_root).resolve()
    active_data = Path(data_dir).resolve() if data_dir is not None else (REPO_ROOT / "curator-data")
    active_data.mkdir(parents=True, exist_ok=True)
    state_path = active_data / "pipeline_state.json"

    info = rom_scanner.analyze_rom(rom_path, fetch_web=fetch_web and not dry_run)
    plat = info["platform"]
    if plat == "unknown":
        raise ValueError(f"Could not detect platform for ROM: {rom_path.name}")

    selected_stages = [s for s in STAGES if (not s.paid or run_paid)]
    est_usd = round(sum(s.estimated_usd for s in selected_stages if s.paid), 4)
    clean_stem = re.sub(r'[<>:"/\\|?*]', "_", info["official_name"]).strip().rstrip(".") or rom_path.stem
    dst_rom = sd_root / "roms" / plat / f"{clean_stem}{rom_path.suffix.lower()}"

    plan_summary = {
        "dry_run": dry_run,
        "rom_file": str(rom_path),
        "destination_rom": str(dst_rom),
        "platform": plat,
        "official_name": info["official_name"],
        "crc32": info["crc32"],
        "estimated_usd": est_usd,
        "max_usd": max_usd,
        "stages": [
            {
                "name": s.name,
                "paid": s.paid,
                "required": s.required,
                "estimated_usd": s.estimated_usd,
                "inputs": list(s.inputs),
                "outputs": list(s.outputs),
            }
            for s in selected_stages
        ],
    }
    if dry_run:
        return plan_summary

    if run_paid and est_usd > max_usd:
        raise RuntimeError(
            f"Estimated paid stage cost (${est_usd:.2f}) exceeds --max-usd (${max_usd:.2f})."
        )

    # Stage 1: copy ROM onto SD
    dst_rom.parent.mkdir(parents=True, exist_ok=True)
    if rom_path != dst_rom.resolve():
        shutil.copy2(rom_path, dst_rom)

    # Seed custom_games.json if Wikipedia data was fetched
    if info.get("wikipedia_en") or info.get("wikipedia_pt"):
        cpath = active_data / "custom_games.json"
        cdata = json.loads(cpath.read_text("utf-8")) if cpath.is_file() else {"games": {}}
        gmap = cdata.setdefault("games", {})
        base_title = re.sub(r"\s*\([^)]*\)", "", info["official_name"]).strip()
        entry = gmap.setdefault(base_title, {})
        if info.get("wikipedia_en") and not entry.get("story_en"):
            s_en = info["wikipedia_en"]["summary"]
            entry["hook_en"] = s_en.split(".")[0][:185] + "."
            entry["story_en"] = s_en[:520]
            entry["sources"] = "Wikipedia"
        if info.get("wikipedia_pt") and not entry.get("story_pt"):
            s_pt = info["wikipedia_pt"]["summary"]
            entry["hook_pt"] = s_pt.split(".")[0][:185] + "."
            entry["story_pt"] = s_pt[:520]
            entry["sources"] = "Wikipedia (EN / PT-BR)"
        atomic_write_text(cpath, json.dumps(cdata, ensure_ascii=False, indent=2) + "\n")

    if scrape_cover:
        _run_step(
            [sys.executable, str(REPO_ROOT / "cli.py"), "scrape", "--root", str(sd_root), "--folders", plat, "--workers", "4"],
            "scrape_cover",
        )

    if apply_ptbr and info.get("ptbr_translations"):
        from pipeline import pobre
        best_tr = info["ptbr_translations"][0]
        pobre.download_and_apply_pobre_patch(
            best_tr["id"], dst_rom, REPO_ROOT / "backups" / "originals", mode="copy_ptbr"
        )

    completed: list[str] = ["identify_and_copy_rom"]
    warnings: list[str] = []
    queued_paid: list[str] = []
    spent_usd = 0.0

    # Stage 2..6: build all binaries into a temporary staging SD root, then publish atomically together!
    with tempfile.TemporaryDirectory(prefix="curator_add_stage_") as tmp_dir:
        stage_sd = Path(tmp_dir) / "sd"
        stage_cur = stage_sd / "frogui" / "curator"
        stage_cur.mkdir(parents=True, exist_ok=True)
        # Symlink roms/ into staging SD so builders read the real ROM files without duplicating bytes
        os.symlink(sd_root / "roms", stage_sd / "roms")

        # 2. sync_catalog
        sync_cmd = [
            sys.executable,
            str(REPO_ROOT / "pipeline" / "curator_sync.py"),
            "--sd", str(stage_sd),
            "--repo-data", str(active_data),
        ]
        if force_shrink:
            sync_cmd.append("--force")
        _run_step(sync_cmd, "sync_catalog")
        completed.append("sync_catalog")

        game_id = _find_game_id_for_rom(active_data / "catalog.tsv", plat, dst_rom.name)
        if not game_id:
            raise RuntimeError(f"Added ROM {dst_rom.name} did not appear in catalog.tsv after sync_catalog")

        # 3. build_cdb3
        _run_step(
            [
                sys.executable,
                str(REPO_ROOT / "pipeline" / "curator_store_v3.py"),
                "--sd", str(stage_sd),
                "--data-dir", str(active_data),
            ],
            "build_cdb3",
        )
        completed.append("build_cdb3")

        # 4. build_search_index
        _run_step(
            [
                sys.executable,
                str(REPO_ROOT / "tools" / "build_search_index.py"),
                "--sd", str(stage_sd),
                "--data-dir", str(active_data),
            ],
            "build_search_index",
        )
        completed.append("build_search_index")

        # 5. build_vectors
        _run_step(
            [
                sys.executable,
                str(REPO_ROOT / "tools" / "build_v8_vectors.py"),
                "--sd", str(stage_sd),
                "--data-dir", str(active_data),
            ],
            "build_vectors",
        )
        completed.append("build_vectors")

        # 6. build_ra_index (optional if librcheevos_hash.dylib not built on this machine)
        ra_cmd = [
            sys.executable,
            str(REPO_ROOT / "tools" / "build_ra_index.py"),
            "--sd", str(stage_sd),
            "--data-dir", str(active_data),
        ]
        if offline_ra:
            ra_cmd.append("--offline")
        try:
            _run_step(ra_cmd, "build_ra_index")
            completed.append("build_ra_index")
        except RuntimeError as exc:
            warnings.append(str(exc))

        # Publish all staged binaries to the real SD atomically together
        published_files = _publish_staging_dir(stage_cur, sd_root / "frogui" / "curator")

    # Optional paid stages (respecting low --max-usd cap; failures are queued, never break local install)
    state = _load_pipeline_state(state_path)
    gstate = state["games"].setdefault(
        game_id,
        {"title": info["official_name"], "platform": plat, "paid_stages": {}, "queued_paid": [], "total_usd": 0.0},
    )
    if run_paid:
        for st in STAGES:
            if not st.paid:
                continue
            if st.name in gstate.get("paid_stages", {}):
                completed.append(st.name)
                continue
            if spent_usd + st.estimated_usd > max_usd:
                queued_paid.append(st.name)
                warnings.append(f"Queued paid stage '{st.name}': would exceed --max-usd=${max_usd:.2f}")
                continue
            try:
                if paid_runner is not None:
                    cost = float(paid_runner(st, game_id, max_usd - spent_usd))
                else:
                    cost = _run_default_paid_stage(st, game_id, max_usd - spent_usd)
                spent_usd = round(spent_usd + cost, 6)
                gstate["paid_stages"][st.name] = {
                    "completed_at": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
                    "usd": cost,
                }
                completed.append(st.name)
            except Exception as exc:
                queued_paid.append(st.name)
                warnings.append(f"Paid stage '{st.name}' queued after error: {exc}")

    gstate["title"] = info["official_name"]
    gstate["platform"] = plat
    gstate["last_local_stages"] = completed
    gstate["queued_paid"] = sorted(set(queued_paid))
    gstate["total_usd"] = round(float(gstate.get("total_usd", 0.0)) + spent_usd, 6)
    _save_pipeline_state(state_path, state)

    return {
        "dry_run": False,
        "game_id": game_id,
        "platform": plat,
        "official_name": info["official_name"],
        "destination_rom": str(dst_rom),
        "completed_stages": completed,
        "published_files": published_files,
        "queued_paid": queued_paid,
        "spent_usd": spent_usd,
        "warnings": warnings,
    }


def _run_default_paid_stage(stage: StageSpec, game_id: str, remaining_usd: float) -> float:
    """Invoke the real paid stage CLI with strict spend cap."""
    if stage.name == "paid_x_harvest":
        _run_step(
            [
                sys.executable,
                str(REPO_ROOT / "tools" / "dossier_pipeline" / "x_harvester.py"),
                "--game-ids", game_id,
                "--db-name", "x_production_2200.sqlite3",
            ],
            stage.name,
        )
        return stage.estimated_usd
    if stage.name == "paid_dossier_anthropic":
        _run_step(
            [
                sys.executable,
                str(REPO_ROOT / "tools" / "dossier_pipeline" / "anthropic_batch_runner.py"),
                "--reprocess-game-id", game_id,
                "--max-usd", f"{remaining_usd:.2f}",
            ],
            stage.name,
        )
        return stage.estimated_usd
    if stage.name == "paid_fable_start_lines":
        _run_step(
            [
                sys.executable,
                str(REPO_ROOT / "tools" / "distill_fable_missing_starts.py"),
                "--max-usd", f"{remaining_usd:.2f}",
            ],
            stage.name,
        )
        return stage.estimated_usd
    raise ValueError(f"Unknown paid stage: {stage.name}")
