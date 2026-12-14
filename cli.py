#!/usr/bin/env python3
"""CLI for R36HD Studio: Box Art Scraper + PT-BR Translation Auto-Patcher."""
from __future__ import annotations

import argparse
import os
import subprocess
import sys
from pathlib import Path

from pipeline.patcher import (
    apply_patch_to_rom,
    compute_rom_hashes,
    extract_patches_from_upload,
    inspect_patch_bytes,
    match_patch_to_roms,
)
from pipeline.scraper import scrape_folder
from studio.server import BACKUP_ROOT, resolve_roms_dir, scan_library, serve
from studio.systems import is_rom_file, resolve_system


def cmd_scan(args: argparse.Namespace) -> None:
    lib = scan_library(args.root)
    print(f"Root: {lib['roms_dir']}")
    print(f"Total: {lib['total_games']} games | {lib['total_covers']} covers")
    for c in lib["consoles"]:
        pct = (100.0 * c["covers"] / c["games"]) if c["games"] else 0.0
        print(f"  {c['folder']:8s} ({c['name']:24s}): {c['games']:4d} games | {c['covers']:4d} covers ({pct:5.1f}%)")


def cmd_scrape(args: argparse.Namespace) -> None:
    roms_dir = resolve_roms_dir(args.root)
    folders = args.folders or [
        d.name for d in sorted(roms_dir.iterdir())
        if d.is_dir() and not d.name.startswith(".") and resolve_system(d.name)
    ]
    total_dl = total_skip = total_unmatched = total_fail = 0
    for folder in folders:
        fp = roms_dir / folder
        sys_def = resolve_system(folder)
        if not fp.is_dir() or not sys_def:
            continue
        roms = [p for p in fp.iterdir() if p.is_file() and is_rom_file(p.name, sys_def)]
        if not roms:
            continue
        print(f"\n[{folder}] {sys_def.name} ({len(roms)} ROMs)...", flush=True)

        def _cb(p):
            if p.get("done", 0) % 25 == 0 or p.get("done") == p.get("total"):
                print(
                    f"  {p['done']}/{p['total']} | +{p['downloaded']} new, {p['skipped']} cached, {p['unmatched']} unmatched",
                    flush=True,
                )

        res = scrape_folder(fp, sys_def, overwrite=args.overwrite, workers=args.workers, progress_cb=_cb)
        total_dl += res["downloaded"]
        total_skip += res["skipped"]
        total_unmatched += res["unmatched_count"]
        total_fail += res["failed"]
        print(
            f"  DONE {folder}: +{res['downloaded']} covers, {res['skipped']} existing, {res['unmatched_count']} unmatched, {res['failed']} failed",
            flush=True,
        )

    subprocess.run(["dot_clean", "-m", str(roms_dir)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    subprocess.run(["sync"])
    print(f"\nALL DONE: +{total_dl} downloaded | {total_skip} skipped | {total_unmatched} unmatched | {total_fail} failed")


def cmd_patch(args: argparse.Namespace) -> None:
    roms_dir = resolve_roms_dir(args.root)
    print(f"Indexing ROM CRC32 hashes in {roms_dir}...", flush=True)
    rom_index = []
    for entry in sorted(roms_dir.iterdir()):
        if not entry.is_dir() or entry.name.startswith("."):
            continue
        sys_def = resolve_system(entry.name)
        if not sys_def:
            continue
        for p in entry.iterdir():
            if p.is_file() and is_rom_file(p.name, sys_def):
                info = compute_rom_hashes(p, sys_def)
                if info:
                    rom_index.append(info)
    print(f"Indexed {len(rom_index)} ROMs.", flush=True)

    patch_paths: list[Path] = []
    for raw_p in args.patches:
        p = Path(raw_p)
        if p.is_dir():
            patch_paths.extend(sorted(x for x in p.rglob("*") if x.is_file() and x.suffix.lower() in (".bps", ".ips", ".zip")))
        elif p.is_file():
            patch_paths.append(p)

    for pp in patch_paths:
        for pname, pbytes in extract_patches_from_upload(pp.name, pp.read_bytes()):
            try:
                pinfo = inspect_patch_bytes(pname, pbytes)
            except Exception as exc:
                print(f"SKIP {pname}: {exc}")
                continue
            matches = match_patch_to_roms(pinfo, rom_index)
            if not matches:
                print(f"NO MATCH: {pname} (src CRC: {pinfo.get('source_crc32') or 'N/A'})")
                continue
            best = matches[0]
            rom = best["rom"]
            print(
                f"MATCH [{best['match_type']} {best['confidence']:.0%}]: {pname} -> {rom['folder']}/{rom['filename']}"
            )
            if args.apply:
                if pinfo["format"] == "bps" and not best["match_type"].startswith("exact_crc"):
                    print("  Skipping BPS without exact CRC32 match.")
                    continue
                res = apply_patch_to_rom(
                    rom_path=Path(rom["rom_path"]),
                    patch_bytes=pbytes,
                    patch_name=pname,
                    backup_root=BACKUP_ROOT,
                    mode="replace_inplace" if args.inplace else "copy_ptbr",
                    header_fix=best.get("header_fix"),
                )
                print(f"  APPLIED -> {res['output_rom']} (CRC {res['output_crc32']})")


def cmd_add(args: argparse.Namespace) -> None:
    import json as _json
    from pipeline.add_game import add_game

    sd_root = Path(args.sd or os.environ.get("CURATOR_SD_ROOT") or "/Volumes/R36HD")
    res = add_game(
        Path(args.rom),
        sd_root=sd_root,
        data_dir=Path(args.data_dir) if args.data_dir else None,
        dry_run=args.dry_run,
        fetch_web=args.web,
        scrape_cover=args.scrape,
        apply_ptbr=args.ptbr,
        run_paid=args.paid,
        max_usd=args.max_usd,
        offline_ra=not args.online_ra,
        force_shrink=args.force,
    )
    print(_json.dumps(res, ensure_ascii=False, indent=2))


def cmd_copilot(args: argparse.Namespace) -> None:
    import json as _json
    from tools.copilot_promote import promote_copilot_pair

    if args.copilot_cmd == "promote":
        sd_root = Path(args.sd) if args.sd else (Path(os.environ["CURATOR_SD_ROOT"]) if os.environ.get("CURATOR_SD_ROOT") else None)
        res = promote_copilot_pair(
            Path(args.model),
            Path(args.tokenizer),
            build_dir=Path(args.build_dir) if args.build_dir else None,
            sd_root=sd_root,
            allow_legacy_unstamped=args.allow_legacy,
        )
        print(_json.dumps(res, indent=2))


def main() -> None:
    parser = argparse.ArgumentParser(description="R36HD Studio — Box Art Scraper, PT-BR Patcher & Curator OS Pipeline")
    sub = parser.add_subparsers(dest="cmd", required=True)

    p_add = sub.add_parser("add", help="Add & index a ROM into Curator OS (catalog, CDB3, search, vectors, RA)")
    p_add.add_argument("rom", help="Path to ROM file (.zip/.sfc/.smc/.nes/.md/.32x/.gba/.gb/.gbc/.sms/.gg/.ngp/.ngc)")
    p_add.add_argument("--sd", default=None, help="Target SD root (defaults to CURATOR_SD_ROOT or /Volumes/R36HD)")
    p_add.add_argument("--data-dir", default=None, help="Optional curator-data override")
    p_add.add_argument("--dry-run", action="store_true", help="Show stages and estimated cost without writing anything")
    p_add.add_argument("--web", action="store_true", help="Fetch Wikipedia EN/PT summary into custom_games.json")
    p_add.add_argument("--scrape", action="store_true", help="Scrape Libretro box art for the ROM's console folder")
    p_add.add_argument("--ptbr", action="store_true", help="Check and apply PO.B.R.E. PT-BR translation patch")
    p_add.add_argument("--paid", action="store_true", help="Also run optional paid X/Anthropic/Fable enrichment stages")
    p_add.add_argument("--max-usd", type=float, default=0.50, help="Spend cap for optional paid stages (default: $0.50)")
    p_add.add_argument("--online-ra", action="store_true", help="Allow RetroAchievements API refresh during RA indexing")
    p_add.add_argument("--force", action="store_true", help="Allow catalog shrink override")

    p_scan = sub.add_parser("scan", help="Scan SD card ROMs and cover art coverage")
    p_scan.add_argument("--root", default="/Volumes/R36HD")

    p_scrape = sub.add_parser("scrape", help="Download & resize box art into .res/ folders")
    p_scrape.add_argument("--root", default="/Volumes/R36HD")
    p_scrape.add_argument("--folders", nargs="*", help="Specific rom folders (default: all)")
    p_scrape.add_argument("--overwrite", action="store_true")
    p_scrape.add_argument("--workers", type=int, default=12)

    p_patch = sub.add_parser("patch", help="Match (and optionally apply) .bps/.ips/.zip patches")
    p_patch.add_argument("--root", default="/Volumes/R36HD")
    p_patch.add_argument("patches", nargs="+", help="Patch files, zips, or directories")
    p_patch.add_argument("--apply", action="store_true", help="Actually apply matched patches")
    p_patch.add_argument("--inplace", action="store_true", help="Replace ROM in-place instead of creating (PT-BR) copy")

    p_serve = sub.add_parser("serve", help="Start local web studio UI")
    p_serve.add_argument("--port", type=int, default=8765)

    p_cop = sub.add_parser("copilot", help="Manage Co-Pilot TinyLM models & promotion")
    cop_sub = p_cop.add_subparsers(dest="copilot_cmd", required=True)
    p_prom = cop_sub.add_parser("promote", help="Verify matching CPST pair stamps and atomically promote model + tokenizer")
    p_prom.add_argument("--model", default="build/curator_couch_llm_8m_natural.bin")
    p_prom.add_argument("--tokenizer", default="build/curator_couch_tok_8m_natural.bin")
    p_prom.add_argument("--build-dir", default=None)
    p_prom.add_argument("--sd", default=None, help="Target SD root (defaults to CURATOR_SD_ROOT if set)")
    p_prom.add_argument("--allow-legacy", action="store_true", help="Allow promoting unstamped legacy binaries")

    args = parser.parse_args()
    if args.cmd == "add":
        cmd_add(args)
    elif args.cmd == "scan":
        cmd_scan(args)
    elif args.cmd == "scrape":
        cmd_scrape(args)
    elif args.cmd == "patch":
        cmd_patch(args)
    elif args.cmd == "serve":
        serve(port=args.port)
    elif args.cmd == "copilot":
        cmd_copilot(args)


if __name__ == "__main__":
    main()
