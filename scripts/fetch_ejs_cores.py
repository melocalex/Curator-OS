#!/usr/bin/env python3
"""Pre-download all EmulatorJS runtime & console WASM cores for 100% offline R36HD Studio play."""
import concurrent.futures
import os
import urllib.request
from pathlib import Path

BASE = "https://cdn.emulatorjs.org/stable/data/"
OUT = Path(__file__).resolve().parent.parent / "static" / "ejs-data"

RUNTIME = [
    "loader.js", "emulator.min.js", "emulator.min.css", "version.json",
    "compression/extract7z.js", "compression/extractzip.js",
    "compression/libunrar.js", "compression/libunrar.wasm",
    "localization/pt-BR.json",
]
CORES = [
    "snes9x", "gambatte", "mgba", "genesis_plus_gx", "smsplus", "picodrive",
    "fceumm", "pcsx_rearmed", "mednafen_pce", "mednafen_ngp", "mednafen_wswan",
    "stella2014", "fbneo", "mame2003_plus",
]

def dl(rel: str) -> tuple[str, str]:
    dst = OUT / rel
    dst.parent.mkdir(parents=True, exist_ok=True)
    if dst.is_file() and dst.stat().st_size > 100:
        return (rel, "cached")
    try:
        req = urllib.request.Request(BASE + rel, headers={"User-Agent": "CuratorOS/1.0"})
        with urllib.request.urlopen(req, timeout=30) as r:
            dst.write_bytes(r.read())
        return (rel, "ok")
    except Exception as e:
        return (rel, f"skip ({e})")

def main() -> None:
    files = list(RUNTIME)
    for c in CORES:
        for suf in ("-wasm.data", "-legacy-wasm.data", "-thread-wasm.data", "-thread-legacy-wasm.data"):
            files.append(f"cores/{c}{suf}")
    ok = 0
    with concurrent.futures.ThreadPoolExecutor(max_workers=12) as ex:
        for rel, st in ex.map(dl, files):
            if st in ("ok", "cached"):
                ok += 1
    print(f"Ready: {ok} offline EmulatorJS files cached in {OUT}")

if __name__ == "__main__":
    main()
