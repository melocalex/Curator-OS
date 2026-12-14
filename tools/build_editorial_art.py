#!/usr/bin/env python3
"""
tools/build_editorial_art.py — Bake editorial photography & Modo Locadora backdrop
into native zero-decode R565 assets (/frogui/curator/r565_editorial/*.r565).

Header format matches curator-os/curator_res.h (`res_load_r565_file`):
  "R565" (4B) + u16 w + u16 h + u16 flags + u16 rsv + u32 crc32 + raw LE RGB565 pixels.
"""
from __future__ import annotations

import argparse
import os
import struct
import subprocess
import tempfile
import zlib
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
SRC_DIR = REPO / "curator-data" / "editorial_src"
DEFAULT_SD = Path(
    os.environ.get(
        "CURATOR_SD_ROOT",
        str(REPO.parent / "r36s-gb350-backup" / "clean-games"),
    )
)


def decode_rgb_fitted(src: Path, target_w: int, target_h: int) -> bytes:
    """Decode & center-crop resize any JPG/PNG to raw RGB24 bytes (uses Pillow if present, else ffmpeg/sips)."""
    try:
        from PIL import Image, ImageOps  # type: ignore

        with Image.open(src) as im:
            return ImageOps.fit(im.convert("RGB"), (target_w, target_h), method=Image.Resampling.LANCZOS).tobytes()
    except ImportError:
        pass

    # Fallback 1: ffmpeg (fast, high-quality Lanczos center-crop!)
    vf = f"scale={target_w}:{target_h}:force_original_aspect_ratio=increase:flags=lanczos,crop={target_w}:{target_h}"
    try:
        res = subprocess.run(
            ["ffmpeg", "-v", "error", "-i", str(src), "-vf", vf, "-f", "rawvideo", "-pix_fmt", "rgb24", "-"],
            capture_output=True,
            check=True,
        )
        if len(res.stdout) == target_w * target_h * 3:
            return res.stdout
    except (FileNotFoundError, subprocess.CalledProcessError):
        pass

    # Fallback 2: macOS sips -> BMP
    with tempfile.NamedTemporaryFile(suffix=".bmp", delete=False) as tf:
        bmp_path = Path(tf.name)
    try:
        subprocess.run(
            ["sips", "-z", str(target_h), str(target_w), "-s", "format", "bmp", str(src), "--out", str(bmp_path)],
            capture_output=True,
            check=True,
        )
        b = bmp_path.read_bytes()
        off = struct.unpack_from("<I", b, 10)[0]
        bw, bh = struct.unpack_from("<ii", b, 18)
        bpp = struct.unpack_from("<H", b, 28)[0] // 8
        top_down = bh < 0
        bh = abs(bh)
        stride = ((bw * bpp + 3) // 4) * 4
        out = bytearray(bw * bh * 3)
        o = 0
        for y in range(bh):
            sy = y if top_down else (bh - 1 - y)
            row = b[off + sy * stride : off + sy * stride + bw * bpp]
            for x in range(bw):
                out[o] = row[x * bpp + 2]
                out[o + 1] = row[x * bpp + 1]
                out[o + 2] = row[x * bpp]
                o += 3
        return bytes(out)
    finally:
        bmp_path.unlink(missing_ok=True)


def encode_r565(src: Path, target_w: int, target_h: int) -> bytes:
    raw_rgb = decode_rgb_fitted(src, target_w, target_h)
    out = bytearray(target_w * target_h * 2)
    o = 0
    for i in range(0, len(raw_rgb), 3):
        r = raw_rgb[i]
        g = raw_rgb[i + 1]
        b = raw_rgb[i + 2]
        px = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)
        out[o] = px & 0xFF
        out[o + 1] = (px >> 8) & 0xFF
        o += 2
    crc = zlib.crc32(out) & 0xFFFFFFFF
    hdr = struct.pack("<4sHHHHI", b"R565", target_w, target_h, 0, 0, crc)
    return hdr + bytes(out)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--sd-root", type=Path, default=DEFAULT_SD)
    args = ap.parse_args()

    out_dir = args.sd_root / "frogui" / "curator" / "r565_editorial"
    out_dir.mkdir(parents=True, exist_ok=True)

    count = 0
    for src in sorted(SRC_DIR.glob("*.jpg")):
        stem = src.stem
        if stem == "locadora_bg" or stem.startswith("cult_bg_"):
            tw, th = 320, 240
        else:
            tw, th = 224, 126
        blob = encode_r565(src, tw, th)
        dst = out_dir / f"{stem}.r565"
        tmp = out_dir / f".{stem}.r565.tmp"
        tmp.write_bytes(blob)
        tmp.replace(dst)
        print(f"  [OK] {dst.name:20s} ({tw}x{th}, {len(blob)/1024:.1f} KB)")
        count += 1

    print(f"Built {count} editorial .r565 assets in {out_dir}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
