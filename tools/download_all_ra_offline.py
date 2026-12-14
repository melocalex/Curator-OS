#!/usr/bin/env python3
"""
tools/download_all_ra_offline.py — Resumable, rate-limited downloader for ALL verified
RetroAchievements offline definitions (r=patch) across the Curator OS catalog.

Strictly adheres to RA API limits:
  - 1 req/s, <= 60 req/min, concurrency = 1, honors HTTP 429 Retry-After (via ra_service.RA_LIMITER)
  - Skips already-cached patches (100% resumable)
  - Syncs incrementally to /Volumes/R36HD/frogui/curator/ra_cache/ every 50 games when mounted
"""
from __future__ import annotations

import hashlib
import json
import shutil
import sys
import time
import urllib.parse
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))
from studio import ra_service  # noqa: E402


def sync_to_sd(sd_root: Path, manifest: dict) -> int:
    if not (sd_root / "frogui" / "curator").is_dir():
        return 0
    sd_cache = sd_root / "frogui" / "curator" / "ra_cache"
    sd_cache.mkdir(parents=True, exist_ok=True)
    manifest_path = ra_service.OFFLINE_CACHE_DIR / "manifest.json"
    if manifest_path.is_file():
        shutil.copy2(manifest_path, sd_cache / "manifest.json")
    copied = 0
    for pfile in ra_service.PATCHES_DIR.glob("*.json"):
        dst = sd_cache / pfile.name
        if not dst.is_file() or dst.stat().st_size != pfile.stat().st_size:
            shutil.copy2(pfile, dst)
            copied += 1

    # Update ra_user_progress.tsv (preserve existing unlocked counts!)
    prog_path = sd_root / "frogui" / "curator" / "ra_user_progress.tsv"
    existing: dict[int, tuple[int, int]] = {}
    if prog_path.is_file():
        for ln in prog_path.read_text(encoding="utf-8", errors="ignore").splitlines():
            parts = ln.split("\t")
            if len(parts) >= 3 and parts[0].isdigit():
                existing[int(parts[0])] = (int(parts[1]), int(parts[2]))
    for rid_s, meta in manifest.get("games", {}).items():
        if rid_s.isdigit():
            rid = int(rid_s)
            prev_u = existing.get(rid, (0, 0))[0]
            existing[rid] = (prev_u, int(meta.get("num_achievements", 0)))
    plines = ["ra_game_id\tunlocked_casual\ttotal_ach"]
    for rid in sorted(existing):
        u_c, t_a = existing[rid]
        plines.append(f"{rid}\t{u_c}\t{t_a}")
    ra_service._atomic_write_text(prog_path, "\n".join(plines) + "\n")
    ra_service.write_sd_ra_profile(sd_root)
    return copied


def main() -> int:
    s = ra_service.load_session()
    if not s.get("connected"):
        print("ERROR: Not connected to RetroAchievements!", flush=True)
        return 1

    compat = json.loads(ra_service.COMPAT_JSON.read_text(encoding="utf-8"))
    # Collect all unique verified RA game IDs (ordered by achievement count desc so richest sets come first)
    by_rid: dict[int, dict] = {}
    for v in compat.values():
        if isinstance(v, dict) and (v.get("orig_supported") or v.get("ptbr_supported")) and int(v.get("ra_id", 0)) > 0:
            rid = int(v["ra_id"])
            if rid not in by_rid:
                by_rid[rid] = v

    ordered = sorted(by_rid.items(), key=lambda kv: (-int(kv[1].get("num_achievements", 0)), kv[1].get("title", "")))
    total = len(ordered)

    ra_service.PATCHES_DIR.mkdir(parents=True, exist_ok=True)
    manifest_path = ra_service.OFFLINE_CACHE_DIR / "manifest.json"
    manifest = json.loads(manifest_path.read_text(encoding="utf-8")) if manifest_path.is_file() else {"schema": "1.0", "games": {}}
    sd_root = Path("/Volumes/R36HD")

    already = sum(1 for rid, _ in ordered if (ra_service.PATCHES_DIR / f"{rid}.json").is_file())
    print(f"=== Curator OS Full RA Offline Cache Downloader ===", flush=True)
    print(f"User: {s['username']} | Unique verified RA sets: {total} | Already cached: {already} | Remaining: {total - already}", flush=True)

    downloaded = 0
    errors = 0
    t0 = time.monotonic()

    for idx, (rid, info) in enumerate(ordered, 1):
        pfile = ra_service.PATCHES_DIR / f"{rid}.json"
        if pfile.is_file() and pfile.stat().st_size > 20:
            if str(rid) not in manifest["games"]:
                try:
                    raw = pfile.read_text(encoding="utf-8")
                    parsed = json.loads(raw)
                    achs = (parsed.get("PatchData") or {}).get("Achievements") or []
                    manifest["games"][str(rid)] = {
                        "sha256": hashlib.sha256(raw.encode("utf-8")).hexdigest(),
                        "cached_at": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
                        "title": (parsed.get("PatchData") or {}).get("Title", info.get("title", "")),
                        "num_achievements": len(achs),
                    }
                except Exception:
                    pass
            continue

        q = urllib.parse.urlencode({"r": "patch", "u": s["username"], "t": s["token"], "g": str(rid)})
        st, body = ra_service.RA_LIMITER.request(f"{ra_service.RA_ENDPOINT}?{q}")
        if st == 200:
            try:
                parsed = json.loads(body.decode("utf-8"))
                if parsed.get("Success") and parsed.get("PatchData"):
                    raw_str = json.dumps(parsed, ensure_ascii=False)
                    ra_service._atomic_write_text(pfile, raw_str)
                    achs = parsed["PatchData"].get("Achievements") or []
                    manifest["games"][str(rid)] = {
                        "sha256": hashlib.sha256(raw_str.encode("utf-8")).hexdigest(),
                        "cached_at": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
                        "title": parsed["PatchData"].get("Title", info.get("title", "")),
                        "num_achievements": len(achs),
                    }
                    downloaded += 1
                else:
                    errors += 1
                    print(f"  [WARN] ra_id={rid} ({info.get('title')}): {parsed.get('Error')}", flush=True)
            except Exception as exc:
                errors += 1
                print(f"  [WARN] ra_id={rid} parse error: {exc}", flush=True)
        else:
            errors += 1
            print(f"  [WARN] ra_id={rid} HTTP {st}", flush=True)
            if st == 429:
                time.sleep(10)

        if downloaded > 0 and (downloaded % 50 == 0):
            ra_service._atomic_write_text(manifest_path, json.dumps(manifest, indent=2))
            sd_copied = sync_to_sd(sd_root, manifest)
            elapsed = max(1.0, time.monotonic() - t0)
            rate = downloaded / elapsed
            rem = max(0, total - len(manifest["games"]))
            eta_min = (rem / rate) / 60.0 if rate > 0 else 0.0
            print(
                f"[{len(manifest['games'])}/{total}] +{downloaded} new | err={errors} | "
                f"SD synced=+{sd_copied} | rate={rate:.2f}/s | ETA={eta_min:.1f} min",
                flush=True,
            )

    ra_service._atomic_write_text(manifest_path, json.dumps(manifest, indent=2))
    sd_copied = sync_to_sd(sd_root, manifest)
    total_cached = len(list(ra_service.PATCHES_DIR.glob("*.json")))
    print(
        f"\n=== ALL DONE! total_cached={total_cached}/{total} | new={downloaded} | "
        f"errors={errors} | final_sd_copied={sd_copied} ===",
        flush=True,
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
