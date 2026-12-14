#!/usr/bin/env python3
"""Blazing-fast parallel PT-BR mass translator + Brazil flag cover badge stamper for R36HD."""
from __future__ import annotations

import concurrent.futures
import os
import shutil
import struct
import subprocess
import sys
import threading
import time
import urllib.request
import zlib
from pathlib import Path

STUDIO = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(STUDIO))

from pipeline import patcher
from pipeline import pobre
from studio import systems

SD = Path("/Volumes/R36HD")
WORK = STUDIO / "work_ptbr"
CACHE_DIR = STUDIO / "cache" / "pobre-patches"
BACKUP_DIR = STUDIO / "backups" / "originals"

print_lock = threading.Lock()


def fetch_cached_patch(url: str) -> tuple[str, bytes]:
    CACHE_DIR.mkdir(parents=True, exist_ok=True)
    fname = os.path.basename(url.split("?")[0]) or "patch.zip"
    safe = "".join(c if c.isalnum() or c in "._-" else "_" for c in fname)[:120]
    h = f"{zlib.crc32(url.encode()) & 0xffffffff:08x}"
    cached = CACHE_DIR / f"{h}_{safe}"
    if cached.is_file() and cached.stat().st_size > 16:
        return fname, cached.read_bytes()
    req = urllib.request.Request(url, headers={"User-Agent": "R36HD-Studio/1.0"})
    with urllib.request.urlopen(req, timeout=25) as r:
        data = r.read()
    cached.write_bytes(data)
    return fname, data


def patch_one_job(job: dict) -> dict:
    rom_sd = Path(job["rom_path"])
    folder = job["folder"]
    trs = job["translations"]

    local_dir = WORK / "stage" / folder
    local_dir.mkdir(parents=True, exist_ok=True)
    local_rom = local_dir / rom_sd.name
    if not local_rom.exists():
        shutil.copy2(rom_sd, local_rom)

    last_err = ""
    for tr in trs:
        url = tr.get("download_url")
        if not url:
            continue
        try:
            arc_name, arc_bytes = fetch_cached_patch(url)
            patches = patcher.extract_patches_from_upload(arc_name, arc_bytes)
            if not patches:
                last_err = f"no ips/bps in {arc_name}"
                continue
            # Prefer BPS over IPS, and prefer non-headered/matching variant
            patches.sort(key=lambda x: (0 if x[0].lower().endswith(".bps") else 1, x[0].lower()))
            applied = None
            for pname, pbytes in patches:
                hdr_tries = [None]
                if folder == "snes":
                    if tr.get("needs_header_hint"):
                        hdr_tries = ["add_snes_512", None, "strip_snes_512"]
                    else:
                        hdr_tries = [None, "add_snes_512", "strip_snes_512"]
                for hf in hdr_tries:
                    try:
                        res = patcher.apply_patch_to_rom(
                            local_rom,
                            pbytes,
                            pname,
                            BACKUP_DIR,
                            mode="copy_ptbr",
                            header_fix=hf,
                        )
                        applied = (tr, pname, res)
                        break
                    except Exception as pe:
                        last_err = str(pe)
                if applied:
                    break
            if applied:
                tr_ok, pname_ok, res_ok = applied
                out_path = Path(res_ok["output_rom"])
                # Remove temporary local source copy so work_ptbr/stage only holds PT-BR outputs
                local_rom.unlink(missing_ok=True)
                return {
                    "ok": True,
                    "folder": folder,
                    "title": tr_ok.get("title", rom_sd.stem),
                    "progress": tr_ok.get("progress", ""),
                    "patch": pname_ok,
                    "local_out": str(out_path),
                    "sd_dir": str(rom_sd.parent),
                    "orig_stem": rom_sd.stem,
                }
        except Exception as e:
            last_err = str(e)

    local_rom.unlink(missing_ok=True)
    return {
        "ok": False,
        "folder": folder,
        "title": rom_sd.stem,
        "error": last_err,
    }


def main() -> None:
    t0 = time.time()
    if WORK.exists():
        shutil.rmtree(WORK)
    (WORK / "stage").mkdir(parents=True, exist_ok=True)

    print("1/3 Indexing all ROMs on /Volumes/R36HD...")
    rom_index = []
    seen_dirs = set()
    for sys_def in systems.SYSTEMS:
        for folder in sys_def.folders:
            d = SD / "roms" / folder
            if not d.is_dir() or str(d) in seen_dirs:
                continue
            seen_dirs.add(str(d))
            for p in sorted(d.iterdir()):
                if not p.is_file() or p.name.startswith("."):
                    continue
                if not patcher.is_rom_file(p.name, sys_def):
                    continue
                info = patcher.compute_rom_hashes(p, sys_def)
                if info:
                    rom_index.append(info)

    data = pobre.find_translations_for_roms(rom_index)
    items = data["items"]

    # Build jobs for ALL exact-CRC32 matches not yet translated on SD
    jobs = []
    already_done = 0
    for it in items:
        if it.get("best_match_kind") != "exact_crc":
            continue
        rom = it["rom"]
        rp = Path(rom["rom_path"])
        # Check if already translated
        if it.get("already_translated") or any(
            p.name.startswith(rp.stem) and "(pt-br)" in p.name.lower()
            for p in rp.parent.iterdir()
        ):
            already_done += 1
            continue
        exact_trs = [t for t in it["translations"] if t.get("match_kind") == "exact_crc"]
        if not exact_trs:
            continue
        jobs.append({
            "rom_path": rom["rom_path"],
            "folder": rom["folder"],
            "translations": exact_trs,
        })

    print(
        f"    Found {len(jobs)} unpatched exact-CRC32 games "
        f"(+{already_done} already translated = {len(jobs) + already_done} total compatible!)"
    )

    print("2/3 Downloading & patching in parallel on Mac NVMe SSD (16 workers)...")
    ok_list = []
    err_list = []
    done_cnt = 0

    with concurrent.futures.ThreadPoolExecutor(max_workers=16) as ex:
        futs = [ex.submit(patch_one_job, j) for j in jobs]
        for fut in concurrent.futures.as_completed(futs):
            res = fut.result()
            done_cnt += 1
            if res["ok"]:
                ok_list.append(res)
            else:
                err_list.append(res)
            if done_cnt % 25 == 0 or done_cnt == len(jobs):
                print(f"    Progress: {done_cnt}/{len(jobs)} | OK={len(ok_list)} | Skipped/Unsupported={len(err_list)}")

    # Copy newly patched ROMs cleanly onto SD card!
    print(f"3/3 Copying {len(ok_list)} freshly translated PT-BR ROMs to /Volumes/R36HD...")
    by_folder: dict[str, int] = {}
    for r in ok_list:
        src = Path(r["local_out"])
        dst_dir = Path(r["sd_dir"])
        dst = dst_dir / src.name
        shutil.copy2(src, dst)
        # Copy original box art to match PT-BR stem if it doesn't exist yet
        res_dir = dst_dir / ".res"
        if res_dir.is_dir():
            orig_cov = res_dir / f"{r['orig_stem']}.png"
            ptbr_cov = res_dir / f"{dst.stem}.png"
            if orig_cov.is_file() and not ptbr_cov.is_file():
                shutil.copy2(orig_cov, ptbr_cov)
        by_folder[r["folder"]] = by_folder.get(r["folder"], 0) + 1

    elapsed = time.time() - t0
    print(f"\nMASS TRANSLATION COMPLETE in {elapsed:.1f}s!")
    print(f"  Newly translated: +{len(ok_list)} ({by_folder})")
    print(f"  Previously translated: {already_done}")
    print(f"  Total PT-BR games on SD: {len(ok_list) + already_done}")
    print(f"  Skipped (xdelta/ups/no ips-bps): {len(err_list)}")
    if err_list:
        print("  Sample skipped (first 8):")
        for e in err_list[:8]:
            print(f"    [{e['folder']}] {e['title'][:36]} -> {e['error'][:60]}")


if __name__ == "__main__":
    main()
