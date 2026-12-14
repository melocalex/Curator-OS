#!/usr/bin/env python3
"""
prepare_hero_media.py — Companion Hero Media Preparer for Curator OS

Separates media types cleanly:
  - Covers (256px max thumbnail cache): /roms/<sys>/.res/<rom>.png
  - Hero Landscape Art (640x224 static 280 KiB slot): /frogui/curator/hero/<game_id>.png

Fetches authentic in-game screenshots (Libretro `Named_Snaps` — real 4:3/landscape
game scenes, NEVER stretched box covers!) and prepares crisp 640x224 PNGs on macOS
so the R36HD MIPS32r2 handheld blits them at 60 FPS with zero runtime scaling cost.
"""
from __future__ import annotations

import csv
import shutil
import subprocess
import sys
import urllib.parse
import urllib.request
from pathlib import Path

BASE_DIR = Path(__file__).resolve().parent.parent
HERO_DIR = BASE_DIR / "hero"
SD_HERO_DIR = Path("/Volumes/R36HD/frogui/curator/hero")

# Verified Libretro Thumbnail repo + exact Named_Snaps filenames for flagship games
HERO_MANIFEST: list[tuple[str, str, str]] = [
    ("snes_chrono_trigger",       "Nintendo_-_Super_Nintendo_Entertainment_System", "Chrono Trigger (USA).png"),
    ("snes_super_mario_world",    "Nintendo_-_Super_Nintendo_Entertainment_System", "Super Mario World (USA).png"),
    ("snes_super_metroid",        "Nintendo_-_Super_Nintendo_Entertainment_System", "Super Metroid (Japan, USA) (En,Ja).png"),
    ("snes_zelda_alttp",          "Nintendo_-_Super_Nintendo_Entertainment_System", "Legend of Zelda, The - A Link to the Past (USA).png"),
    ("snes_donkey_kong_country",  "Nintendo_-_Super_Nintendo_Entertainment_System", "Donkey Kong Country (USA).png"),
    ("snes_donkey_kong_country_2","Nintendo_-_Super_Nintendo_Entertainment_System", "Donkey Kong Country 2 - Diddy's Kong Quest (USA) (En,Fr).png"),
    ("snes_final_fantasy_iii",    "Nintendo_-_Super_Nintendo_Entertainment_System", "Final Fantasy III (USA).png"),
    ("snes_street_fighter_ii",    "Nintendo_-_Super_Nintendo_Entertainment_System", "Street Fighter II (USA).png"),
    ("snes_mega_man_x",           "Nintendo_-_Super_Nintendo_Entertainment_System", "Mega Man X (USA).png"),
    ("snes_yoshis_island",        "Nintendo_-_Super_Nintendo_Entertainment_System", "Super Mario World 2 - Yoshi's Island (USA).png"),
    ("snes_super_mario_kart",     "Nintendo_-_Super_Nintendo_Entertainment_System", "Super Mario Kart (USA).png"),
    ("snes_top_gear",             "Nintendo_-_Super_Nintendo_Entertainment_System", "Top Gear (USA).png"),
    ("snes_earthbound",           "Nintendo_-_Super_Nintendo_Entertainment_System", "EarthBound (USA).png"),
    ("snes_secret_of_mana",       "Nintendo_-_Super_Nintendo_Entertainment_System", "Secret of Mana (USA).png"),
    ("snes_super_castlevania_iv", "Nintendo_-_Super_Nintendo_Entertainment_System", "Super Castlevania IV (USA).png"),
    ("snes_contra_iii_the_alien_wars", "Nintendo_-_Super_Nintendo_Entertainment_System", "Contra III - The Alien Wars (USA).png"),
    ("snes_super_mario_rpg",      "Nintendo_-_Super_Nintendo_Entertainment_System", "Super Mario RPG - Legend of the Seven Stars (USA).png"),
    ("sega_sonic_2",              "Sega_-_Mega_Drive_-_Genesis",                    "Sonic The Hedgehog 2 (World).png"),
    ("sega_streets_of_rage_2",    "Sega_-_Mega_Drive_-_Genesis",                    "Streets of Rage 2 (USA).png"),
    ("sega_shining_force_ii",     "Sega_-_Mega_Drive_-_Genesis",                    "Shining Force II (USA).png"),
    ("sega_phantasy_star_iv",     "Sega_-_Mega_Drive_-_Genesis",                    "Phantasy Star IV (USA).png"),
    ("sega_ristar",               "Sega_-_Mega_Drive_-_Genesis",                    "Ristar (USA, Europe).png"),
    ("gba_metroid_fusion",        "Nintendo_-_Game_Boy_Advance",                    "Metroid Fusion (USA).png"),
    ("gba_pokemon_emerald",       "Nintendo_-_Game_Boy_Advance",                    "Pokemon - Emerald Version (USA, Europe).png"),
    ("gba_golden_sun",            "Nintendo_-_Game_Boy_Advance",                    "Golden Sun (USA, Europe).png"),
]


def crop_to_640x224(src_png: Path, dst_png: Path) -> bool:
    """Aspect-preserving cover-crop of an authentic 4:3 / 3:2 game screenshot to 640x224 (zero stretch!)."""
    swift = r'''
import Cocoa
let args = CommandLine.arguments
guard args.count == 3, let img = NSImage(contentsOfFile: args[1]),
      let cg = img.cgImage(forProposedRect: nil, context: nil, hints: nil) else { exit(1) }
let sw = Double(cg.width), sh = Double(cg.height)
let tw = 640.0, th = 224.0
let scale = max(tw / sw, th / sh)
let rw = sw * scale, rh = sh * scale
let dx = (tw - rw) / 2.0
let dy = (th - rh) * 0.55 // slight upper-center bias to keep characters/sky visible
let cs = CGColorSpaceCreateDeviceRGB()
guard let ctx = CGContext(data: nil, width: 640, height: 224, bitsPerComponent: 8, bytesPerRow: 0,
                          space: cs, bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue) else { exit(2) }
ctx.interpolationQuality = .none // preserve authentic crisp pixel-art edges!
ctx.draw(cg, in: CGRect(x: dx, y: dy, width: rw, height: rh))
guard let out = ctx.makeImage() else { exit(3) }
let rep = NSBitmapImageRep(cgImage: out)
guard let data = rep.representation(using: .png, properties: [:]) else { exit(4) }
try! data.write(to: URL(fileURLWithPath: args[2]))
'''
    r = subprocess.run(["swift", "-", str(src_png), str(dst_png)], input=swift, text=True, capture_output=True)
    return r.returncode == 0 and dst_png.exists()


def main():
    HERO_DIR.mkdir(parents=True, exist_ok=True)
    tmp_dir = BASE_DIR / "cache" / "hero_raw"
    tmp_dir.mkdir(parents=True, exist_ok=True)
    ok = 0
    for gid, repo, fn in HERO_MANIFEST:
        dst = HERO_DIR / f"{gid}.png"
        if dst.exists() and dst.stat().st_size > 2000:
            ok += 1
            continue
        raw = tmp_dir / f"{gid}.png"
        url = f"https://raw.githubusercontent.com/libretro-thumbnails/{repo}/master/Named_Snaps/{urllib.parse.quote(fn, safe='')}"
        try:
            req = urllib.request.Request(url, headers={"User-Agent": "CuratorOS-HeroPrep/1.0"})
            with urllib.request.urlopen(req, timeout=10) as resp:
                raw.write_bytes(resp.read())
            if crop_to_640x224(raw, dst):
                ok += 1
                print(f"  [OK] {gid} -> {dst.stat().st_size/1024:.1f} KB")
            else:
                print(f"  [FAIL crop] {gid}")
        except Exception as e:
            print(f"  [MISS] {gid} ({fn}): {e}")

    if SD_HERO_DIR.parent.exists():
        SD_HERO_DIR.mkdir(parents=True, exist_ok=True)
        for p in HERO_DIR.glob("*.png"):
            shutil.copy2(p, SD_HERO_DIR / p.name)
    print(f"Prepared {ok}/{len(HERO_MANIFEST)} crisp 640x224 pixel-art hero banners.")


if __name__ == "__main__":
    main()
