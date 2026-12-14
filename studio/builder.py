"""Dual-target native builder for R36HD Studio:
- macOS native .dylib (clang) -> instant 60 FPS live preview in Virtual R36HD Emulator
- R36HD MIPS32r2 O32 Linux .so (zig cc) -> deploy directly to TreeFrogUI roms/ports/
"""
from __future__ import annotations

import json
import os
import re
import shutil
import struct
import subprocess
import zlib
from pathlib import Path
from typing import Any

APP_DIR = Path(__file__).resolve().parent.parent
SDK_DIR = APP_DIR / "sdk"
APPS_DIR = APP_DIR / "apps"
BUILD_DIR = APP_DIR / "build"


def sanitize_id(name: str) -> str:
    s = re.sub(r"[^a-zA-Z0-9_-]+", "_", name.strip().lower()).strip("_")
    return s or "custom_app"


def list_apps() -> list[dict[str, Any]]:
    APPS_DIR.mkdir(parents=True, exist_ok=True)
    out = []
    for p in sorted(APPS_DIR.glob("*.c")):
        code = p.read_text("utf-8", errors="replace")
        m_name = re.search(r'#define\s+R36_APP_NAME\s+"([^"]+)"', code)
        friendly = m_name.group(1) if m_name else p.stem.replace("_", " ").title()
        out.append({
            "id": p.stem,
            "name": friendly,
            "path": str(p),
            "size": p.stat().st_size,
        })
    return out


def build_mac_dylib(app_id: str) -> dict[str, Any]:
    src = APPS_DIR / f"{app_id}.c"
    if not src.is_file():
        raise FileNotFoundError(f"App source not found: {src}")
    BUILD_DIR.mkdir(parents=True, exist_ok=True)
    # Unique build counter avoids dlopen caching the old dylib
    stamp = int(src.stat().st_mtime_ns)
    out_dylib = BUILD_DIR / f"{app_id}_{stamp}.dylib"
    # Clean old dylibs for this app
    for old in BUILD_DIR.glob(f"{app_id}_*.dylib"):
        if old != out_dylib:
            old.unlink(missing_ok=True)

    cmd = [
        "clang", "-O2", "-shared", "-fPIC",
        f"-I{SDK_DIR}",
        str(src), "-lm",
        "-o", str(out_dylib),
    ]
    res = subprocess.run(cmd, capture_output=True, text=True)
    if res.returncode != 0:
        return {"ok": False, "error": (res.stderr or res.stdout).strip(), "cmd": " ".join(cmd)}
    return {"ok": True, "dylib": str(out_dylib), "warnings": res.stderr.strip()}


def _verify_mips_elf(so_path: Path) -> dict[str, Any]:
    with open(so_path, "rb") as f:
        hdr = f.read(52)
    if hdr[:4] != b"\x7fELF":
        return {"valid": False, "reason": "Not an ELF binary"}
    e_type, e_machine, _, _, _, _, e_flags = struct.unpack("<HHIIIII", hdr[16:40])
    return {
        "valid": e_machine == 8 and e_type == 3,
        "machine": e_machine,
        "e_flags": f"0x{e_flags:08X}",
        "mips32r2": ((e_flags >> 28) & 0xF) == 7,
        "o32": ((e_flags >> 12) & 0xF) == 1,
        "legacy_nan": not bool(e_flags & 0x400),
    }


def build_mips_so(app_id: str) -> dict[str, Any]:
    src = APPS_DIR / f"{app_id}.c"
    if not src.is_file():
        raise FileNotFoundError(f"App source not found: {src}")
    zig = shutil.which("zig") or "/opt/homebrew/bin/zig"
    if not Path(zig).exists():
        return {"ok": False, "error": "zig compiler not found (install via brew install zig)"}

    BUILD_DIR.mkdir(parents=True, exist_ok=True)
    out_so = BUILD_DIR / f"{app_id}_libretro.so"
    cmd = [
        zig, "cc",
        "-target", "mipsel-linux-gnueabihf.2.17",
        "-mcpu=mips32r2",
        "-mnan=legacy",
        "-mfp32",
        "-O2", "-shared", "-fPIC",
        f"-I{SDK_DIR}",
        str(src), "-lm",
        "-o", str(out_so),
    ]
    res = subprocess.run(cmd, capture_output=True, text=True)
    if res.returncode != 0:
        return {"ok": False, "error": (res.stderr or res.stdout).strip(), "cmd": " ".join(cmd)}
    elf = _verify_mips_elf(out_so)
    return {
        "ok": True,
        "so_path": str(out_so),
        "size": out_so.stat().st_size,
        "elf": elf,
        "warnings": res.stderr.strip(),
    }


def _make_simple_png(width: int, height: int, rgb_bytes: bytes) -> bytes:
    """Minimal pure-Python RGB PNG encoder for crisp port boxart."""
    def chunk(tag: bytes, data: bytes) -> bytes:
        crc = zlib.crc32(tag + data) & 0xFFFFFFFF
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", crc)

    raw = bytearray()
    stride = width * 3
    for y in range(height):
        raw.append(0)
        raw.extend(rgb_bytes[y * stride : (y + 1) * stride])
    ihdr = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)
    return (
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", ihdr)
        + chunk(b"IDAT", zlib.compress(bytes(raw), 6))
        + chunk(b"IEND", b"")
    )


def render_app_snapshot_png(app_id: str, dylib_path: str, out_png: Path) -> None:
    """Capture frame 15 of the app as its TreeFrogUI port boxart.png!"""
    import ctypes
    lib = ctypes.CDLL(dylib_path)
    lib.retro_init()
    w = lib.r36_host_width()
    h = lib.r36_host_height()
    af = lib.r36_host_audio_frames()
    rgba = (ctypes.c_uint8 * (w * h * 4))()
    abuf = (ctypes.c_int16 * (af * 2))()
    for _ in range(15):
        lib.r36_host_step(ctypes.c_uint32(0), rgba, abuf)
    raw = bytes(rgba)
    rgb = bytearray(w * h * 3)
    for i in range(w * h):
        rgb[i * 3 + 0] = raw[i * 4 + 0]
        rgb[i * 3 + 1] = raw[i * 4 + 1]
        rgb[i * 3 + 2] = raw[i * 4 + 2]
    out_png.write_bytes(_make_simple_png(w, h, bytes(rgb)))


def deploy_app_to_sd(app_id: str, sd_root: str) -> dict[str, Any]:
    """Cross-compile app_id to MIPS32r2 .so and deploy as a full TreeFrogUI Port on SD card."""
    src = APPS_DIR / f"{app_id}.c"
    code = src.read_text("utf-8", errors="replace")
    m_name = re.search(r'#define\s+R36_APP_NAME\s+"([^"]+)"', code)
    friendly = m_name.group(1) if m_name else app_id.replace("_", " ").title()

    mips_res = build_mips_so(app_id)
    if not mips_res.get("ok"):
        return mips_res

    sd = Path(sd_root)
    ports_dir = (sd / "roms" / "ports") if (sd / "roms").is_dir() else (sd / "ports")
    port_dir = ports_dir / app_id
    res_dir = ports_dir / ".res"
    port_dir.mkdir(parents=True, exist_ok=True)
    res_dir.mkdir(parents=True, exist_ok=True)

    so_name = f"{app_id}_libretro.so"
    shutil.copy2(mips_res["so_path"], port_dir / so_name)
    (port_dir / f"{app_id}.dat").write_text(f"{friendly} — built by R36HD Studio\n", "utf-8")

    run_sh = f"""#!/bin/sh
set -eu
PORT_DIR=/mnt/sdcard/roms/ports/{app_id}
cd "$PORT_DIR"
rm -f /mnt/sdcard/cubegm/port_error.txt
exec /mnt/sdcard/cubegm/picoarch \\
    "$PORT_DIR/{so_name}" \\
    "$PORT_DIR/{app_id}.dat"
"""
    (port_dir / "run.sh").write_text(run_sh, "utf-8")
    os.chmod(port_dir / "run.sh", 0o755)

    launcher_sh = f"""#!/bin/sh
set -eu
exec /mnt/sdcard/roms/ports/{app_id}/run.sh "$@"
"""
    launcher_path = ports_dir / f"{friendly}.sh"
    launcher_path.write_text(launcher_sh, "utf-8")
    os.chmod(launcher_path, 0o755)

    cfg = {
        "schema_version": 1,
        "id": app_id,
        "name": friendly,
        "launcher": f"{friendly}.sh",
        "launch": {"type": "libretro", "binary": so_name, "content": f"{app_id}.dat"},
        "required_file_sets": [],
    }
    (port_dir / "config.json").write_text(json.dumps(cfg, indent=2) + "\n", "utf-8")

    # Auto-capture live screenshot of the app as its TreeFrogUI boxart!
    mac_res = build_mac_dylib(app_id)
    if mac_res.get("ok"):
        box = port_dir / "boxart.png"
        render_app_snapshot_png(app_id, mac_res["dylib"], box)
        shutil.copy2(box, res_dir / f"{friendly}.png")

    subprocess.run(["dot_clean", "-m", str(ports_dir)], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    subprocess.run(["sync"])

    return {
        "ok": True,
        "name": friendly,
        "launcher": str(launcher_path),
        "so_path": str(port_dir / so_name),
        "size": mips_res["size"],
        "elf": mips_res["elf"],
    }
