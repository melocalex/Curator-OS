"""Phase 2 tests: unified cli.py add pipeline, stable IDs, platform sniffing, custom_games & generation stamps."""
from __future__ import annotations

import csv
import json
import struct
import sys
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parent.parent
if str(REPO) not in sys.path:
    sys.path.insert(0, str(REPO))

from pipeline import add_game as add_mod  # noqa: E402
from pipeline import rom_scanner  # noqa: E402
from studio.env_config import compute_catalog_gen, make_stable_collision_id  # noqa: E402


def _make_fake_nes_rom(path: Path, body: bytes = b"NESGAME") -> Path:
    # Valid 16-byte iNES header + 16 KiB PRG dummy payload
    hdr = b"NES\x1a\x01\x00\x00\x00" + b"\x00" * 8
    path.write_bytes(hdr + body.ljust(16384, b"\x00"))
    return path


def _make_fake_32x_rom(path: Path, title: str = "KNUCKLES CHAOTIX") -> Path:
    buf = bytearray(0x400)
    buf[0x100:0x108] = b"SEGA 32X"
    t = title.encode("ascii")[:48]
    buf[0x120:0x120 + len(t)] = t
    buf[0x150:0x150 + len(t)] = t
    path.write_bytes(bytes(buf))
    return path


def _make_fake_ngpc_rom(path: Path, title: str = "METAL SLUG") -> Path:
    buf = bytearray(0x100)
    buf[0x00:0x10] = b"COPYRIGHT BY SNK"
    buf[0x23] = 0x10
    t = title.encode("ascii")[:12]
    buf[0x24:0x24 + len(t)] = t
    path.write_bytes(bytes(buf))
    return path


def test_rom_scanner_sniffs_nes_32x_and_ngpc(tmp_path):
    nes_p = _make_fake_nes_rom(tmp_path / "test_nes.nes")
    h_nes = rom_scanner.sniff_rom_header(nes_p.name, nes_p.read_bytes())
    assert h_nes["detected_platform"] == "nes"
    assert h_nes["confidence"] == "binary_header"

    x32_p = _make_fake_32x_rom(tmp_path / "chaotix.32x")
    h_32x = rom_scanner.sniff_rom_header(x32_p.name, x32_p.read_bytes())
    assert h_32x["detected_platform"] == "32x"
    assert "KNUCKLES CHAOTIX" in h_32x["header_title"]

    ngp_p = _make_fake_ngpc_rom(tmp_path / "slug.ngc")
    h_ngp = rom_scanner.sniff_rom_header(ngp_p.name, ngp_p.read_bytes())
    assert h_ngp["detected_platform"] == "ngpc"
    assert "METAL SLUG" in h_ngp["header_title"]


def test_stable_collision_id_independent_of_catalog_size():
    existing_small = {"snes_same_name"}
    existing_large = {"snes_same_name"} | {f"g_{i}" for i in range(500)}
    id1 = make_stable_collision_id("snes", "same_name", existing_small, seed_text="Same Name (Beta).sfc")
    id2 = make_stable_collision_id("snes", "same_name", existing_large, seed_text="Same Name (Beta).sfc")
    assert id1 == id2
    assert id1 != "snes_same_name"


def test_add_game_dry_run_makes_zero_writes(tmp_path):
    sd = tmp_path / "sd"
    data = tmp_path / "data"
    rom = _make_fake_nes_rom(tmp_path / "Sample Quest (USA).nes")
    plan = add_mod.add_game(rom, sd_root=sd, data_dir=data, dry_run=True, run_paid=True)
    assert plan["dry_run"] is True
    assert plan["platform"] == "nes"
    assert plan["estimated_usd"] > 0
    assert not (sd / "roms").exists()
    assert not (data / "catalog.tsv").exists()


def test_end_to_end_add_game_preserves_existing_ids_and_matches_gen_stamps(tmp_path, monkeypatch):
    sd = tmp_path / "sd"
    data = tmp_path / "data"
    (sd / "roms" / "snes").mkdir(parents=True)
    (sd / "roms" / "nes").mkdir(parents=True)
    data.mkdir(parents=True)

    # Seed an existing SNES ROM and initial catalog
    (sd / "roms" / "snes" / "Chrono Trigger (USA).sfc").write_bytes(b"\x00" * 4096)
    (sd / "roms" / "snes" / "Mystic Hero (USA).sfc").write_bytes(b"\x01" * 4096)

    # Seed custom_games.json to verify long story & year flow into CDB3!
    (data / "custom_games.json").write_text(
        json.dumps(
            {
                "games": {
                    "Starlight Odyssey": {
                        "year": 1991,
                        "dev": "PixelForge",
                        "long_story_en": "An atmospheric 8-bit adventure across shattered moons.",
                        "guide_en": "Hold B while jumping to dash.",
                    }
                }
            }
        ),
        encoding="utf-8",
    )

    # Initial sync so we can snapshot existing IDs
    import pipeline.curator_sync as csync
    csync.main(["--sd", str(sd), "--repo-data", str(data), "--force"])
    before_ids = {
        r["title"]: r["id"]
        for r in csv.DictReader((data / "catalog.tsv").open(encoding="utf-8"), delimiter="\t")
    }
    assert "Mystic Hero" in before_ids
    old_mystic_id = before_ids["Mystic Hero"]

    # Mock paid stage runner: first paid stage succeeds ($0.02), second fails (must queue cleanly!)
    paid_calls: list[str] = []

    def fake_paid(stage, game_id, remaining_usd):
        paid_calls.append(f"{stage.name}:{game_id}")
        if stage.name == "paid_dossier_anthropic":
            raise RuntimeError("simulated API timeout")
        return stage.estimated_usd

    new_rom = _make_fake_nes_rom(tmp_path / "Starlight Odyssey (USA).nes", body=b"STARLIGHT")
    res = add_mod.add_game(
        new_rom,
        sd_root=sd,
        data_dir=data,
        run_paid=True,
        max_usd=0.50,
        offline_ra=True,
        force_shrink=True,
        paid_runner=fake_paid,
    )

    assert res["platform"] == "nes"
    assert res["game_id"].startswith("nes_")
    assert "paid_dossier_anthropic" in res["queued_paid"]
    assert "paid_x_harvest" in res["completed_stages"]
    assert "curator_store.cdb3" in res["published_files"]
    assert "curator_search.idx" in res["published_files"]
    assert "v8_vectors.bin" in res["published_files"]

    # 1. Existing IDs MUST NOT have changed
    after_rows = list(csv.DictReader((data / "catalog.tsv").open(encoding="utf-8"), delimiter="\t"))
    after_ids = {r["title"]: r["id"] for r in after_rows}
    assert after_ids["Mystic Hero"] == old_mystic_id
    assert "Starlight Odyssey" in after_ids

    # 2. Verify CDB3, CSX1, CVEC (and RA if built) ALL share the EXACT same catalog_gen!
    from pipeline.curator_store_v3 import norm_ascii
    sorted_rows = sorted(
        after_rows,
        key=lambda r: (
            norm_ascii((r.get("sort_title") or r.get("title") or r.get("id") or "").strip()).lower(),
            (r.get("title") or "").strip().lower(),
        ),
    )
    expected_gen = compute_catalog_gen([r["id"] for r in sorted_rows])
    sd_cur = sd / "frogui" / "curator"

    cdb3_hdr = (sd_cur / "curator_store.cdb3").read_bytes()[:88]
    assert cdb3_hdr[:4] == b"CDB3"
    cdb3_gen = struct.unpack_from("<I", cdb3_hdr, 8)[0]
    assert cdb3_gen == expected_gen

    # Verify custom_games.json content flowed into CDB3 blob!
    cdb3_raw = (sd_cur / "curator_store.cdb3").read_bytes()
    assert b"shattered moons" in cdb3_raw

    csx_hdr = (sd_cur / "curator_search.idx").read_bytes()[:32]
    assert csx_hdr[:4] == b"CSX1"
    csx_gen = struct.unpack_from("<I", csx_hdr, 28)[0]
    assert csx_gen == expected_gen

    cvec_raw = (sd_cur / "v8_vectors.bin").read_bytes()
    assert cvec_raw[:4] == b"CVEC"
    cvec_flags = struct.unpack_from("<I", cvec_raw, 12)[0]
    assert (cvec_flags & 2) == 2
    cvec_gen = struct.unpack_from("<I", cvec_raw, len(cvec_raw) - 4)[0]
    assert cvec_gen == expected_gen

    if (sd_cur / "ra_index.bin").is_file():
        ra_hdr = (sd_cur / "ra_index.bin").read_bytes()[:28]
        assert ra_hdr[:4] == b"CSP1"
        ra_gen = struct.unpack_from("<I", ra_hdr, 16)[0]
        assert ra_gen == expected_gen

    # 3. Verify pipeline_state.json recorded spend and queued failed paid stage
    state = json.loads((data / "pipeline_state.json").read_text("utf-8"))
    gstate = state["games"][res["game_id"]]
    assert "paid_x_harvest" in gstate["paid_stages"]
    assert "paid_dossier_anthropic" in gstate["queued_paid"]
    assert gstate["total_usd"] > 0
