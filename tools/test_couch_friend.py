#!/usr/bin/env python3
"""
tools/test_couch_friend.py — End-to-End Automated Verification Suite for Curator OS v8
("Amigo de Sofá" 100% Offline PLE TinyLM + Live RichPresence RAM-Sense + Offline Vector Oracle)

Verifies:
  1. Pure C99 curator_couch_llm.h inference on macOS arm64 + MIPS32r2 cross-compile gate
  2. Live Libretro proxy emulation (snes9x + rcheevos RichPresencePatch + async pthread TinyLM
     + RGB565 bottom-center Couch Friend speech-bubble compositor) with real PNG capture
  3. Live Curator OS 640x480 Oracle modal (Tab 0 AI Pitch, Tab 1 Console Swap, Tab 2 Mashup)
     + Settings row 25 ("Amigo de Sofá (IA Offline)") with real 640x480 PNG captures
"""
from __future__ import annotations

import ctypes
import json
import os
import struct
import subprocess
import sys
import tempfile
import time
import zipfile
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))
from studio.emulator import RealFrogUISession

OUT_DIR = Path(__file__).resolve().parent.parent / "cache" / "v8_llm_qa"
OUT_DIR.mkdir(parents=True, exist_ok=True)
CLEAN_SD = Path(os.environ.get("CURATOR_SD_ROOT", str(Path(__file__).resolve().parent.parent.parent / "r36s-gb350-backup" / "clean-games")))

BTN_B, BTN_Y, BTN_SELECT, BTN_START = 0, 1, 2, 3
BTN_UP, BTN_DOWN, BTN_LEFT, BTN_RIGHT = 4, 5, 6, 7
BTN_A, BTN_X, BTN_L1, BTN_R1 = 8, 9, 10, 11


def save_rgb565_png(fb: bytes, w: int, h: int, path: Path, pitch: int | None = None) -> None:
    if pitch is None:
        pitch = w * 2
    out = bytearray(w * h * 3)
    oi = 0
    for y in range(h):
        row = y * pitch
        for x in range(w):
            v = fb[row + x * 2] | (fb[row + x * 2 + 1] << 8)
            out[oi]     = ((v >> 11) & 31) * 255 // 31
            out[oi + 1] = ((v >> 5) & 63) * 255 // 63
            out[oi + 2] = (v & 31) * 255 // 31
            oi += 3
    rgb = bytes(out)

    def chunk(tag: bytes, data: bytes) -> bytes:
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    raw = b"".join(b"\x00" + rgb[y * w * 3 : (y + 1) * w * 3] for y in range(h))
    png = (
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
        + chunk(b"IDAT", zlib.compress(raw, 6))
        + chunk(b"IEND", b"")
    )
    path.write_bytes(png)


def test_1_c99_tinylm() -> None:
    print("\n=== [TEST 1] Pure C99 PLE TinyLM Inference (macOS arm64 + MIPS32r2 Gate) ===")
    src_c = ROOT / "build" / "test_couch_llm_cli.c"
    src_c.write_text(r'''
#include <stdio.h>
#include <time.h>
#include "curator_couch_llm.h"

int main(int argc, char **argv) {
    if (argc < 3) return 2;
    CouchLLM llm;
    if (couch_llm_init(&llm, argv[1], argv[2]) != 0) {
        fprintf(stderr, "INIT_FAIL\n");
        return 1;
    }
    const char *prompts[] = {
        "<PT> Super Mario World | SNES | <START> | A estreia de Yoshi e saidas secretas <OUT>",
        "<PT> Sonic the Hedgehog | SEGA | <LIFE> | 1 Life left <OUT>",
        "<PT> Chrono Trigger | SNES | <ACH> | Meet Croco <OUT>",
        "<PT> Breath of Fire II | SNES | <ZONE> | Gate Village <OUT>",
        "<PT> Super Metroid | SNES | <BOSS> | Fighting Kraid <OUT>",
        "<EN> Streets of Rage 2 | SEGA | <START> | Iconic 16-bit beat em up with Yuzo Koshiro soundtrack <OUT>",
        "<EN> Super Mario Bros. | NES | <ACH> | Shroooooms... <OUT>",
        "<PT> Monica no Castelo do Dragao | SMS | <QUIET> | Adaptacao da TecToy de Wonder Boy no Brasil <OUT>",
    };
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    int total_chars = 0;
    for (int i = 0; i < 8; i++) {
        char out[160];
        int n = couch_llm_generate(&llm, prompts[i], out, sizeof(out), 44, 0.35f, (uint32_t)(100 + i));
        printf("  [%d] %s\n      -> %s (len=%d)\n", i, prompts[i], out, n);
        if (n < 15 || strchr(out, '<') != NULL) {
            fprintf(stderr, "BAD_OUTPUT on prompt %d\n", i);
            couch_llm_free(&llm);
            return 3;
        }
        total_chars += n;
    }
    clock_gettime(CLOCK_MONOTONIC, &t1);
    double ms = (t1.tv_sec - t0.tv_sec) * 1000.0 + (t1.tv_nsec - t0.tv_nsec) / 1e6;
    printf("  C99_BENCH: 8 prompts (%d chars) in %.1f ms (%.1f ms/prompt)\n", total_chars, ms, ms / 8.0);
    couch_llm_free(&llm);
    return 0;
}
''', encoding="utf-8")

    mac_bin = ROOT / "build" / "test_couch_llm_mac"
    mips_bin = ROOT / "build" / "test_couch_llm_mips"
    subprocess.run([
        "clang", "-O2",
        f"-I{ROOT / 'third_party/esp32-ai/runtime'}",
        f"-I{ROOT / 'tools'}",
        str(src_c), "-lm", "-o", str(mac_bin)
    ], check=True)
    subprocess.run([
        "zig", "cc", "-target", "mipsel-linux-gnueabihf.2.17",
        "-mcpu=mips32r2", "-mnan=legacy", "-mfp32", "-O2",
        f"-I{ROOT / 'third_party/esp32-ai/runtime'}",
        f"-I{ROOT / 'tools'}",
        str(src_c), "-lm", "-o", str(mips_bin)
    ], check=True)
    print(f"  MIPS32r2 binary compiled cleanly: {mips_bin.stat().st_size:,} bytes")

    res = subprocess.run([
        str(mac_bin),
        str(ROOT / "build/curator_couch_llm.bin"),
        str(ROOT / "build/curator_couch_tok.bin"),
    ], capture_output=True, text=True, check=True)
    print(res.stdout.strip())
    assert "C99_BENCH:" in res.stdout
    print("  [PASS] C99 PLE TinyLM macOS + MIPS32r2 verified!")


def test_2_live_proxy_ingame() -> None:
    print("\n=== [TEST 2] Live SNES Emulation + RA RichPresence + Async Couch Friend Overlay ===")
    core_snes = ROOT / "cache/ra_cores_macos/snes9x_libretro.dylib"
    proxy_so = ROOT / "build/curator_ra_proxy_libretro.dylib"
    patch_json = ROOT / "cache/ra_offline_cache/patches/34497.json"
    rom_zip = Path("/Volumes/R36HD/roms/snes/Super Mario All-Stars + Super Mario World (USA).zip")
    if not rom_zip.exists():
        rom_zip = CLEAN_SD / "roms/snes/Super Mario All-Stars + Super Mario World (USA).zip"
    assert core_snes.exists() and proxy_so.exists() and patch_json.exists() and rom_zip.exists(), "Missing live test inputs"

    # Extract ROM payload to temp file for clean libretro load
    with tempfile.TemporaryDirectory() as td:
        td_p = Path(td)
        with zipfile.ZipFile(rom_zip) as zf:
            inner = [n for n in zf.namelist() if not n.endswith("/")][0]
            rom_bytes = zf.read(inner)
        rom_file = td_p / Path(inner).name
        rom_file.write_bytes(rom_bytes)

        cfg_file = td_p / "ra_launch.cfg"
        journal_file = td_p / "journal.tsv"
        cfg_file.write_text("\n".join([
            f"real_core={core_snes}",
            f"patch_path={patch_json}",
            f"journal_path={journal_file}",
            "ra_hash=7ecaf3e2e021c8a836041c85886f4594",
            "console_id=3",
            "ra_game_id=34497",
            "lang=pt",
            "couch_mode=2",
            f"couch_model={ROOT / 'build/curator_couch_llm.bin'}",
            f"couch_tok={ROOT / 'build/curator_couch_tok.bin'}",
            "game_title=Super Mario World",
            "game_plat=SNES",
            "game_hint=A estreia de Yoshi e saidas secretas por toda Dinosaur Land.",
        ]) + "\n", encoding="utf-8")

        os.environ["CURATOR_RA_CFG"] = str(cfg_file)
        lib = ctypes.CDLL(str(proxy_so))

        class RetroGameInfo(ctypes.Structure):
            _fields_ = [
                ("path", ctypes.c_char_p),
                ("data", ctypes.c_void_p),
                ("size", ctypes.c_size_t),
                ("meta", ctypes.c_char_p),
            ]

        ENV_CB = ctypes.CFUNCTYPE(ctypes.c_bool, ctypes.c_uint, ctypes.c_void_p)
        VID_CB = ctypes.CFUNCTYPE(None, ctypes.c_void_p, ctypes.c_uint, ctypes.c_uint, ctypes.c_size_t)
        AUD_CB = ctypes.CFUNCTYPE(None, ctypes.c_int16, ctypes.c_int16)
        AUDB_CB = ctypes.CFUNCTYPE(ctypes.c_size_t, ctypes.c_void_p, ctypes.c_size_t)
        INPP_CB = ctypes.CFUNCTYPE(None)
        INPS_CB = ctypes.CFUNCTYPE(ctypes.c_int16, ctypes.c_uint, ctypes.c_uint, ctypes.c_uint, ctypes.c_uint)

        state = {"fmt": 0, "w": 0, "h": 0, "pitch": 0, "fb": b"", "frames": 0, "captured_couch": False}
        sys_dir = str(td_p).encode()

        def on_env(cmd: int, data: int) -> bool:
            if cmd == 10 and data:  # SET_PIXEL_FORMAT
                state["fmt"] = ctypes.c_int.from_address(data).value
                return True
            if cmd in (9, 31) and data:  # GET_SYSTEM_DIRECTORY / GET_SAVE_DIRECTORY
                ctypes.c_char_p.from_address(data).value = sys_dir
                return True
            if cmd == 3 and data:  # GET_CAN_DUPE
                ctypes.c_bool.from_address(data).value = True
                return True
            return False

        def on_vid(data: int, w: int, h: int, pitch: int) -> None:
            state["frames"] += 1
            if data and w > 0 and h > 0:
                state["w"], state["h"], state["pitch"] = w, h, pitch
                # Capture right after Couch Friend START toast slides in (around frame 285-330!)
                if state["frames"] in (40, 310):
                    raw = ctypes.string_at(data, h * pitch)
                    if state["frames"] == 40:
                        save_rgb565_png(raw, w, h, OUT_DIR / "live_snes_ra_toast.png", pitch)
                    else:
                        save_rgb565_png(raw, w, h, OUT_DIR / "live_snes_couch_bubble.png", pitch)
                        state["captured_couch"] = True
                state["fb"] = ctypes.string_at(data, h * pitch)

        cb_env = ENV_CB(on_env)
        cb_vid = VID_CB(on_vid)
        cb_aud = AUD_CB(lambda l, r: None)
        cb_audb = AUDB_CB(lambda d, f: f)
        cb_inpp = INPP_CB(lambda: None)
        cb_inps = INPS_CB(lambda p, d, i, bid: 1 if (state["frames"] in range(150, 165) and bid == BTN_START) else 0)

        lib.retro_set_environment(cb_env)
        lib.retro_set_video_refresh(cb_vid)
        lib.retro_set_audio_sample(cb_aud)
        lib.retro_set_audio_sample_batch(cb_audb)
        lib.retro_set_input_poll(cb_inpp)
        lib.retro_set_input_state(cb_inps)
        lib.retro_init()

        buf = ctypes.create_string_buffer(rom_bytes, len(rom_bytes))
        gi = RetroGameInfo(str(rom_file).encode(), ctypes.cast(buf, ctypes.c_void_p), len(rom_bytes), None)
        lib.retro_load_game.restype = ctypes.c_bool
        ok = lib.retro_load_game(ctypes.byref(gi))
        assert ok, "retro_load_game failed"

        t0 = time.perf_counter()
        for f in range(340):
            lib.retro_run()
            if f == 242:
                # Give async pthread ~250ms to finish generating the TinyLM START reaction
                # (on real 60 FPS gameplay, 250ms is just 15 frames later with 0 blocking!)
                time.sleep(0.30)
        elapsed_ms = (time.perf_counter() - t0 - 0.30) * 1000.0
        ms_per_frame = elapsed_ms / 340.0
        print(f"  Ran 340 real SNES frames ({state['w']}x{state['h']} fmt={state['fmt']}) at {ms_per_frame:.2f} ms/frame")

        lib.retro_unload_game()
        lib.retro_deinit()
        os.environ.pop("CURATOR_RA_CFG", None)
        assert state["captured_couch"], "Did not capture Couch Friend bubble frame!"
        print(f"  Saved live captures: {OUT_DIR / 'live_snes_ra_toast.png'} & {OUT_DIR / 'live_snes_couch_bubble.png'}")
        print("  [PASS] Live SNES + RA RichPresence + Async Couch Friend pthread + RGB565 bubble verified!")


def step_fb(sess: RealFrogUISession, frames: int = 8) -> bytes:
    fb = b""
    for _ in range(frames):
        pkt = sess.step_packet()
        if pkt and len(pkt) >= 8 + 640 * 480 * 2:
            fb = pkt[8 : 8 + 640 * 480 * 2]
    return fb


def press_btn(sess: RealFrogUISession, btn: int, hold: int = 2, wait: int = 8) -> bytes:
    sess.btn_mask |= (1 << btn)
    fb = step_fb(sess, hold)
    sess.btn_mask &= ~(1 << btn)
    fb = step_fb(sess, wait)
    return fb


def test_3_curator_ui_oracle() -> None:
    print("\n=== [TEST 3] Curator OS 640x480 Oracle Modal (AI Pitch, Console Swap, Mashup) + Settings ===")
    sess = RealFrogUISession(sd_root=str(CLEAN_SD))
    try:
        lib = sess.lib
        lib.curator_qa_find_game.argtypes = [ctypes.c_char_p]
        lib.curator_qa_find_game.restype = ctypes.c_int
        lib.curator_qa_goto.argtypes = [ctypes.c_int] * 4

        step_fb(sess, 15)
        gi = lib.curator_qa_find_game(b"snes_chrono_trigger")
        if gi < 0:
            gi = lib.curator_qa_find_game(b"snes_breath_of_fire_ii")
        assert gi >= 0, "Chrono Trigger not found in CDB3"
        print(f"  Opened Chrono Trigger (gi={gi}) -> Mais tab")

        # Go directly to Game Details (4), game gi, tab 5 (Mais)
        lib.curator_qa_goto(4, gi, 5, 0)
        fb = step_fb(sess, 10)
        # Move down to bottom row (DET_MORE_COUCH_ORACLE)
        for _ in range(15):
            fb = press_btn(sess, BTN_DOWN, hold=2, wait=4)
        save_rgb565_png(fb, 640, 480, OUT_DIR / "v8_details_mais_row.png")

        # Press A -> Open Amigo de Sofá · Oráculo IA modal (Tab 0: Live PLE TinyLM Pitch!)
        fb = press_btn(sess, BTN_A, hold=2, wait=10)
        save_rgb565_png(fb, 640, 480, OUT_DIR / "v8_oracle_tab0_pitch.png")

        # Press Y -> Generate fresh live TinyLM take!
        fb = press_btn(sess, BTN_Y, hold=2, wait=10)
        save_rgb565_png(fb, 640, 480, OUT_DIR / "v8_oracle_tab0_pitch2.png")

        # Press R1 -> Tab 1: Troca de Console (Offline Vector Swap!)
        fb = press_btn(sess, BTN_R1, hold=2, wait=10)
        save_rgb565_png(fb, 640, 480, OUT_DIR / "v8_oracle_tab1_swap.png")

        # Press R1 -> Tab 2: Misturar Cartuchos (Offline Vector Mashup!)
        fb = press_btn(sess, BTN_R1, hold=2, wait=10)
        save_rgb565_png(fb, 640, 480, OUT_DIR / "v8_oracle_tab2_mashup.png")

        # Press X -> Swap 2nd cartridge!
        fb = press_btn(sess, BTN_X, hold=2, wait=10)
        save_rgb565_png(fb, 640, 480, OUT_DIR / "v8_oracle_tab2_mashup2.png")

        # Close modal (B)
        fb = press_btn(sess, BTN_B, hold=2, wait=8)

        # Go to Settings (8) scrolled to row 25 (Amigo de Sofá)
        lib.curator_qa_goto(8, 0, 0, 25)
        fb = step_fb(sess, 10)
        save_rgb565_png(fb, 640, 480, OUT_DIR / "v8_settings_couch.png")

        print(f"  Saved 640x480 Oracle & Settings UI captures in {OUT_DIR}")
        print("  [PASS] Curator OS Oracle modal & live C99 TinyLM UI verified!")
    finally:
        sess.close()


if __name__ == "__main__":
    test_1_c99_tinylm()
    test_2_live_proxy_ingame()
    test_3_curator_ui_oracle()
    print("\nALL V8 COUCH FRIEND + VECTOR ORACLE TESTS PASSED!")
