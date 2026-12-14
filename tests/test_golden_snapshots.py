"""Stage 0 Safety Net: 640x480 Pixel-Exact Golden Snapshots + MIPS ELF Size/.bss Guard.

Captures & verifies deterministic native macOS C99 renders across:
  - Game Details (Chrono Trigger)
  - Museum Grand Hall
  - Discovery Vault (Radar Tab 0)
  - Estúdio IA (Tab 0 Mood & Style on Chrono Trigger)
  - RetroAchievements Library Tab (sub_tab=5)
  - Home Screen (structural non-blank + memory budget check)

Top-right clock region (x>=565, y<36) is masked so minute boundaries never cause false failures.
Run with UPDATE_GOLDEN=1 to regenerate baseline PNGs in tests/golden/.
"""
from __future__ import annotations

import ctypes
import hashlib
import json
import os
import struct
import sys
import zlib
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parent.parent
if str(REPO) not in sys.path:
    sys.path.insert(0, str(REPO))

GOLDEN_DIR = REPO / "tests" / "golden"
DYLIB = REPO / "build" / "frogui_real.dylib"
MIPS_SO = REPO / "build" / "frogui_libretro_mips.so"
SD_ROOT = Path(
    os.environ.get(
        "CURATOR_SD_ROOT",
        str(REPO.parent / "r36s-gb350-backup" / "clean-games"),
    )
)

# Recorded MIPS32r2 baselines (updated for 138-title 4-World Cultural Atlas + 94 illustrated exhibitions + True-3D Locadora)
BASELINE_MIPS_SO_BYTES = 2350620
BASELINE_MIPS_BSS_BYTES = 3347256

W, H = 640, 480
SCR_HOME = 0
SCR_LIBRARY = 1
SCR_DETAILS = 4
SCR_MUSEUM = 5
BTN_B = 0
BTN_DOWN = 5
BTN_A = 8


def rgb565_to_rgb24(buf: bytes) -> bytearray:
    out = bytearray(W * H * 3)
    mv = memoryview(buf)
    idx = 0
    for off in range(0, W * H * 2, 2):
        px = mv[off] | (mv[off + 1] << 8)
        out[idx] = ((px >> 11) & 0x1F) * 255 // 31
        out[idx + 1] = ((px >> 5) & 0x3F) * 255 // 63
        out[idx + 2] = (px & 0x1F) * 255 // 31
        idx += 3
    return out


def mask_clock_region(rgb: bytearray) -> bytearray:
    """Zero out top-right clock (x>=565, y<36) and bottom-right random R2 series pill (x>=320, y>=444)."""
    for y in range(36):
        row_off = y * W * 3 + 565 * 3
        rgb[row_off : y * W * 3 + W * 3] = b"\x00" * ((W - 565) * 3)
    for y in range(444, H):
        row_off = y * W * 3 + 320 * 3
        rgb[row_off : y * W * 3 + W * 3] = b"\x00" * ((W - 320) * 3)
    return rgb


def encode_png(rgb: bytes) -> bytes:
    def chunk(tag: bytes, data: bytes) -> bytes:
        return (
            struct.pack(">I", len(data))
            + tag
            + data
            + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)
        )

    raw = bytearray()
    stride = W * 3
    for y in range(H):
        raw.append(0)
        raw.extend(rgb[y * stride : (y + 1) * stride])
    ihdr = struct.pack(">IIBBBBB", W, H, 8, 2, 0, 0, 0)
    return (
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", ihdr)
        + chunk(b"IDAT", zlib.compress(bytes(raw), 6))
        + chunk(b"IEND", b"")
    )


def decode_png_rgb(path: Path) -> bytes:
    data = path.read_bytes()
    assert data[:8] == b"\x89PNG\r\n\x1a\n"
    pos = 8
    idat = bytearray()
    while pos < len(data):
        ln = struct.unpack(">I", data[pos : pos + 4])[0]
        tag = data[pos + 4 : pos + 8]
        payload = data[pos + 8 : pos + 8 + ln]
        pos += 12 + ln
        if tag == b"IDAT":
            idat.extend(payload)
        elif tag == b"IEND":
            break
    raw = zlib.decompress(bytes(idat))
    out = bytearray()
    stride = W * 3
    for y in range(H):
        row_start = y * (stride + 1)
        assert raw[row_start] == 0
        out.extend(raw[row_start + 1 : row_start + 1 + stride])
    return bytes(out)


@pytest.fixture(scope="module")
def rendered_screens():
    if not DYLIB.is_file() or not (SD_ROOT / "frogui" / "curator" / "curator_store.cdb3").is_file():
        pytest.skip("Local macOS build/frogui_real.dylib or CURATOR_SD_ROOT not available (CI mode)")

    from studio.emulator import RealFrogUISession

    # Isolate mutable discovery_history.tsv & prefs.cfg so golden renders are 100% deterministic
    # and never pollute user state on SD_ROOT!
    cur_dir = SD_ROOT / "frogui" / "curator"
    state_files = [cur_dir / "discovery_history.tsv", cur_dir / "prefs.cfg"]
    saved_state: dict[Path, bytes | None] = {}
    for sf in state_files:
        saved_state[sf] = sf.read_bytes() if sf.is_file() else None
    (cur_dir / "discovery_history.tsv").unlink(missing_ok=True)

    sess = RealFrogUISession(sd_root=str(SD_ROOT))
    try:
        lib = sess.lib
        lib.curator_qa_set_prefs.argtypes = [ctypes.c_int] * 5
        lib.curator_qa_goto.argtypes = [ctypes.c_int] * 4
        lib.curator_qa_find_game.argtypes = [ctypes.c_char_p]
        lib.curator_qa_find_game.restype = ctypes.c_int
        lib.curator_qa_open_radar.argtypes = [ctypes.c_int]
        lib.curator_qa_set_accent.argtypes = [ctypes.c_int]
        lib.curator_qa_mem_report.argtypes = [ctypes.c_char_p, ctypes.c_int]
        lib.curator_qa_mem_report.restype = ctypes.c_int

        def step(n: int = 20, btn: int | None = None) -> bytes:
            for i in range(n):
                sess.btn_mask = (1 << btn) if (btn is not None and i < 2) else 0
                sess.step_packet()
            return sess.last_rgb565

        # Lock deterministic appearance=Night(1), lang=PT(1), hc=0, text_large=0, storage_err=0, accent=0
        lib.curator_qa_set_prefs(1, 1, 0, 0, 0)
        lib.curator_qa_set_accent(0)
        step(16)

        screens: dict[str, bytes] = {}

        # 1. Home (structural check — hero picks rotate across boots)
        lib.curator_qa_goto(SCR_HOME, 0, 0, 0)
        screens["home"] = bytes(mask_clock_region(rgb565_to_rgb24(step(22))))

        # 2. Details: Chrono Trigger (100% deterministic!)
        gi_ct = lib.curator_qa_find_game(b"snes_chrono_trigger")
        assert gi_ct >= 0
        lib.curator_qa_goto(SCR_DETAILS, gi_ct, 0, 0)
        screens["details_chrono"] = bytes(mask_clock_region(rgb565_to_rgb24(step(24))))

        # 3. Estúdio IA Tab 0 (Humor & Estilo) opened from Details > Mais (sub_tab=5)
        lib.curator_qa_goto(SCR_DETAILS, gi_ct, 5, 0)
        step(12)
        for _ in range(16):
            step(6, BTN_DOWN)
        screens["ai_studio_mood"] = bytes(mask_clock_region(rgb565_to_rgb24(step(22, BTN_A))))
        # Close AI Studio modal cleanly before navigating to Museum / Discovery / RA!
        step(14, BTN_B)
        step(8)

        # 4. Museum Grand Hall
        lib.curator_qa_goto(SCR_MUSEUM, 0, 0, 0)
        screens["museum_hub"] = bytes(mask_clock_region(rgb565_to_rgb24(step(22))))

        # 5. Discovery Vault (Radar Tab 0)
        lib.curator_qa_open_radar(0)
        screens["discovery_vault"] = bytes(mask_clock_region(rgb565_to_rgb24(step(22))))

        # 6. RetroAchievements Library Tab (sub_tab=5)
        lib.curator_qa_goto(SCR_LIBRARY, 0, 5, 0)
        screens["ra_library"] = bytes(mask_clock_region(rgb565_to_rgb24(step(22))))

        mb = ctypes.create_string_buffer(4096)
        lib.curator_qa_mem_report(mb, 4096)
        mem = json.loads(mb.value.decode("utf-8"))
        return screens, mem
    finally:
        sess.close()
        for sf, raw in saved_state.items():
            if raw is None:
                sf.unlink(missing_ok=True)
            else:
                sf.write_bytes(raw)


@pytest.mark.parametrize(
    "name",
    ["details_chrono", "ai_studio_mood", "museum_hub", "discovery_vault", "ra_library"],
)
def test_golden_pixel_exact(rendered_screens, name: str):
    screens, _ = rendered_screens
    rgb = screens[name]
    GOLDEN_DIR.mkdir(parents=True, exist_ok=True)
    gpath = GOLDEN_DIR / f"{name}.png"
    if os.environ.get("UPDATE_GOLDEN") == "1" or not gpath.is_file():
        gpath.write_bytes(encode_png(rgb))
        return
    expected = decode_png_rgb(gpath)
    assert rgb == expected, f"Pixel mismatch detected in golden snapshot: {name}"


def test_golden_screens_are_all_distinct(rendered_screens):
    """Fail immediately if two different golden screens capture the same stuck modal/frame."""
    screens, _ = rendered_screens
    names = ["details_chrono", "ai_studio_mood", "museum_hub", "discovery_vault", "ra_library"]
    hashes = {n: hashlib.sha256(screens[n]).hexdigest() for n in names}
    assert len(set(hashes.values())) == len(names), f"Duplicate golden screen renders detected: {hashes}"


def test_home_and_memory_budget(rendered_screens):
    screens, mem = rendered_screens
    home_rgb = screens["home"]
    # Verify non-black render (rich pixel variance)
    assert len(set(home_rgb[::997])) > 20, "Home screen rendered blank or degenerate!"
    assert mem["own_total_bytes"] <= 4.30 * 1024 * 1024
    assert mem["png_fallbacks"] == 0


def test_mips_elf_size_and_bss_guard():
    if not MIPS_SO.is_file():
        pytest.skip("build/frogui_libretro_mips.so not present (CI mode)")
    d = MIPS_SO.read_bytes()
    assert len(d) <= BASELINE_MIPS_SO_BYTES, f"MIPS .so grew: {len(d)} > {BASELINE_MIPS_SO_BYTES}"
    e_shoff = struct.unpack_from("<I", d, 32)[0]
    e_shentsize, e_shnum, e_shstrndx = struct.unpack_from("<HHH", d, 46)
    secs = [struct.unpack_from("<10I", d, e_shoff + i * e_shentsize) for i in range(e_shnum)]
    shstr = d[secs[e_shstrndx][4] : secs[e_shstrndx][4] + secs[e_shstrndx][5]]
    bss = 0
    for sh in secs:
        nm = shstr[sh[0] : shstr.index(b"\x00", sh[0])].decode()
        if nm == ".bss":
            bss = sh[5]
    assert bss <= BASELINE_MIPS_BSS_BYTES, f"MIPS .bss grew: {bss} > {BASELINE_MIPS_BSS_BYTES}"
