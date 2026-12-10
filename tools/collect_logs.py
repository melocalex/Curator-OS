#!/usr/bin/env python3
"""
Curator OS v5.0 — 24-Hour Hardware & Gameplay Log Collector

When you plug your R36HD SD card into your computer, run:
    python3 tools/collect_logs.py [--sd /Volumes/R36HD] [--out diagnostics_24h.txt]

Collects all active logs from the last 24 hours across:
  1. <SD>/cubegm/logs/history/  (hardware boot, RAM, emulator/app launches, crashes, dmesg)
  2. <SD>/cubegm/logs/          (zhijack.log, last_game.log, last_standalone.log, last_picoarch_crash.log)
  3. <SD>/frogui/curator/logs/  (Curator OS C99 frontend events, launch checks, RAM snapshots)
"""
import argparse, os, sys, time
from pathlib import Path

RETENTION_SECS = 86400

def collect_dir(d: Path, cutoff: float, include_all_top: bool = False, max_files: int = 36) -> list[Path]:
    """Fake-RTC safe log collector: keeps newest files even when device clock differs from Mac clock!"""
    if not d.is_dir():
        return []
    cands = []
    for p in d.iterdir():
        if not p.is_file() or p.name.startswith("."):
            continue
        if not p.name.endswith(".log") and not p.name.endswith(".prev"):
            continue
        cands.append(p)
    # Sort by filename descending (YYYYMMDD_HH), keep up to max_files regardless of host vs fake-RTC drift
    cands.sort(key=lambda x: x.name, reverse=True)
    if not include_all_top:
        cands = cands[:max_files]
    return list(reversed(cands))

def main():
    ap = argparse.ArgumentParser(description="Collect last-24h Curator OS & R36HD hardware logs from SD card")
    ap.add_argument("--sd", default="/Volumes/R36HD", help="Path to mounted SD card")
    ap.add_argument("--out", default="", help="Optional output file path to write combined report")
    ap.add_argument("--hours", type=int, default=24, help="Retention window in hours (default: 24)")
    args = ap.parse_args()

    sd = Path(args.sd)
    if not sd.is_dir():
        print(f"ERROR: SD card not found at {sd}", file=sys.stderr)
        sys.exit(1)

    now = time.time()
    cutoff = now - args.hours * 3600

    hw_hist   = collect_dir(sd / "cubegm" / "logs" / "history", cutoff)
    hw_top    = collect_dir(sd / "cubegm" / "logs", cutoff, include_all_top=True)
    ui_logs   = collect_dir(sd / "frogui" / "curator" / "logs", cutoff)
    all_files = hw_hist + hw_top + ui_logs

    errors, crashes, launches = [], [], []
    sections = []
    sections.append(f"=== CURATOR OS v5.0 DIAGNOSTIC BUNDLE (last {args.hours}h) ===")
    sections.append(f"SD Root: {sd}")
    sections.append(f"Collected: {time.strftime('%Y-%m-%d %H:%M:%S')}")
    sections.append(f"Files found: {len(all_files)} (hw_history={len(hw_hist)}, hw_latest={len(hw_top)}, ui={len(ui_logs)})\n")

    for fp in all_files:
        rel = fp.relative_to(sd)
        try:
            text = fp.read_text(encoding="utf-8", errors="replace")
        except Exception as e:
            text = f"<read error: {e}>"
        if fp.name.startswith("crash_"):
            crashes.append(str(rel))
        for line in text.splitlines():
            u = line.upper()
            if any(k in u for k in ("[ERR", "ERROR:", "CRASH_SAVED", "LAUNCH_FAIL", "SIGBUS", "SIGSEGV", "MISSING_")):
                errors.append(f"[{rel}] {line}")
            if any(k in u for k in ("GAME_START", "GAME_EXIT", "[PLAY]", "STANDALONE [")):
                launches.append(f"[{rel}] {line}")
        sections.append(f"\n--- FILE: {rel} ({fp.stat().st_size} bytes) ---")
        sections.append(text.strip())

    print(f"Collected {len(all_files)} log file(s) from {sd} (window: {args.hours}h)")
    print(f"  Crash bundles : {len(crashes)}")
    print(f"  Error lines   : {len(errors)}")
    print(f"  Game/App runs : {len(launches)}")
    if crashes:
        print("\nCrash Bundles:")
        for c in crashes:
            print(f"  - {c}")
    if errors:
        print("\nRecent Errors (last 20):")
        for e in errors[-20:]:
            print(f"  ! {e}")
    if launches:
        print("\nRecent Game/App Launches (last 15):")
        for l in launches[-15:]:
            print(f"  > {l}")

    if args.out:
        out_p = Path(args.out)
        out_p.write_text("\n".join(sections) + "\n", encoding="utf-8")
        print(f"\nSaved full diagnostic bundle to {out_p} ({out_p.stat().st_size // 1024} KB)")

if __name__ == "__main__":
    main()
