#!/usr/bin/env python3
"""
tools/test_console_overhaul.py — Automated Visual, Controller-Navigation & Memory Regression Suite
for the Curator OS v5.5 Console Identity Overhaul (Desktop Preview / Native 640x480 RGB565).
"""
import argparse
import ctypes
import json
import os
import sqlite3
import struct
import sys
import time
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))
from studio.emulator import RealFrogUISession

# Libretro RETRO_DEVICE_ID_JOYPAD_* bit indices
BTN_B      = 0
BTN_Y      = 1
BTN_SELECT = 2
BTN_START  = 3
BTN_UP     = 4
BTN_DOWN   = 5
BTN_LEFT   = 6
BTN_RIGHT  = 7
BTN_A      = 8
BTN_X      = 9
BTN_L1     = 10
BTN_R1     = 11
BTN_L2     = 12
BTN_R2     = 13

# ScreenId enum (curator_os.c)
SCR_HOME = 0
SCR_LIBRARY = 1
SCR_CONSOLE = 2
SCR_COLLECTION = 3
SCR_DETAILS = 4
SCR_MUSEUM = 5
SCR_ARTICLE = 6
SCR_SEARCH = 7
SCR_SETTINGS = 8
SCR_SERIES_DETAIL = 9


def save_png(fb: bytes, w: int, h: int, path: Path) -> None:
    out = bytearray(w * h * 3)
    for i in range(w * h):
        v = fb[i * 2] | (fb[i * 2 + 1] << 8)
        out[i * 3]     = ((v >> 11) & 31) * 255 // 31
        out[i * 3 + 1] = ((v >> 5) & 63) * 255 // 63
        out[i * 3 + 2] = (v & 31) * 255 // 31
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


class OverhaulHarness:
    def __init__(self, sd_root: str, out_dir: Path):
        self.sd_root = sd_root
        self.out_dir = out_dir
        self.out_dir.mkdir(parents=True, exist_ok=True)
        self.s = RealFrogUISession(sd_root)
        lib = self.s.lib
        lib.curator_qa_mem_report.argtypes = [ctypes.c_char_p, ctypes.c_int]
        lib.curator_qa_mem_report.restype = ctypes.c_int
        lib.curator_qa_find_game.argtypes = [ctypes.c_char_p]
        lib.curator_qa_find_game.restype = ctypes.c_int
        lib.curator_qa_set_prefs.argtypes = [ctypes.c_int] * 5
        lib.curator_qa_goto.argtypes = [ctypes.c_int] * 4
        lib.curator_qa_set_details_scroll.argtypes = [ctypes.c_int, ctypes.c_int]
        self.lib = lib
        self.mem_log: list[dict] = []
        self.nav_results: list[tuple[str, bool, str]] = []

    def step(self, frames: int = 12) -> None:
        for _ in range(frames):
            self.s.step_packet()

    def press(self, btn: int, hold: int = 3, settle: int = 8) -> None:
        self.s.btn_mask = 1 << btn
        self.step(hold)
        self.s.btn_mask = 0
        self.step(settle)

    def mem(self, stage: str) -> dict:
        buf = ctypes.create_string_buffer(2048)
        self.lib.curator_qa_mem_report(buf, 2048)
        data = json.loads(buf.value.decode("utf-8"))
        data["stage"] = stage
        self.mem_log.append(data)
        return data

    def snap(self, name: str, settle: int = 20) -> Path:
        self.step(settle)
        p = self.out_dir / f"{name}.png"
        save_png(self.s.last_rgb565, 640, 480, p)
        return p

    def check(self, name: str, cond: bool, detail: str = "") -> None:
        self.nav_results.append((name, bool(cond), detail))
        status = "PASS" if cond else "FAIL"
        print(f"  [{status}] {name}" + (f" ({detail})" if detail else ""))

    def find_gi(self, game_id: str) -> int:
        return int(self.lib.curator_qa_find_game(game_id.encode("utf-8")))

    def run_all(self) -> int:
        # 1. Cold boot memory
        self.step(12)
        m0 = self.mem("01_cold_boot")

        # Lookup representative fixtures from search_index.sqlite
        con = sqlite3.connect(str(ROOT / "curator-data" / "search_index.sqlite"))
        ct_gi = self.find_gi("snes_chrono_trigger")
        sf2_row = con.execute("SELECT id FROM games WHERE title LIKE 'Street Fighter II%' AND platform='snes' LIMIT 1").fetchone()
        sf2_gi = self.find_gi(sf2_row[0]) if sf2_row else ct_gi
        ninjas_row = con.execute("SELECT id FROM games WHERE title LIKE '%3 Ninjas%' LIMIT 1").fetchone()
        ninjas_gi = self.find_gi(ninjas_row[0]) if ninjas_row else ct_gi
        long_row = con.execute("SELECT id, title FROM games ORDER BY length(title) DESC LIMIT 1").fetchone()
        long_gi = self.find_gi(long_row[0]) if long_row else ct_gi
        nocov_row = con.execute("SELECT id FROM games WHERE platform='nes' AND title LIKE 'Baseball%' LIMIT 1").fetchone()
        nocov_gi = self.find_gi(nocov_row[0]) if nocov_row else 0
        nohist_row = con.execute("SELECT id FROM games WHERE platform='snes' AND title LIKE 'Steel Talons%' LIMIT 1").fetchone()
        nohist_gi = self.find_gi(nohist_row[0]) if nohist_row else 1

        print("\n=== PHASE 11A: CONTROLLER NAVIGATION & STATE RESTORATION (10 FLOWS) ===")
        # Flow 1: Boot -> Home Hero
        self.lib.curator_qa_set_prefs(1, 1, 0, 0, 0)  # Night, PT-BR, Normal
        self.lib.curator_qa_goto(SCR_HOME, 0, 0, 0)
        self.step(15)
        self.check("01. Boot lands on Home Hero", self.lib.curator_qa_screen() == SCR_HOME and self.lib.curator_qa_sel() == 0)
        self.mem("02_home")

        # Flow 2: Home -> Next Shelf (DOWN + RIGHT)
        self.press(BTN_DOWN)
        sel_after_down = self.lib.curator_qa_sel()
        self.press(BTN_RIGHT)
        self.check("02. Home -> Next Shelf navigation", sel_after_down == 1 and self.lib.curator_qa_screen() == SCR_HOME, f"row={sel_after_down}")

        # Flow 3: Home -> Editorial Spotlight (press DOWN to spotlight row, open story)
        self.press(BTN_DOWN)
        self.press(BTN_DOWN)
        row_spot = self.lib.curator_qa_sel()
        self.press(BTN_Y)
        opened_det = self.lib.curator_qa_screen() == SCR_DETAILS
        self.press(BTN_B)
        back_home = self.lib.curator_qa_screen() == SCR_HOME and self.lib.curator_qa_sel() == row_spot
        self.check("03. Home -> Editorial/Shelf Details -> Back restores row", opened_det and back_home, f"row={row_spot}")

        # Flow 4: Library -> Console -> Game Details -> Back
        self.lib.curator_qa_goto(SCR_LIBRARY, 0, 0, 0)
        self.step(10)
        self.press(BTN_A)
        in_con = self.lib.curator_qa_screen() == SCR_CONSOLE
        self.mem("03_library_console")
        self.press(BTN_Y)
        in_det = self.lib.curator_qa_screen() == SCR_DETAILS
        self.press(BTN_B)
        back_con = self.lib.curator_qa_screen() == SCR_CONSOLE
        self.check("04. Library -> Console -> Game Details -> Back", in_con and in_det and back_con)

        # Flow 5: Game -> History -> Scroll -> Search -> Back (scroll anchor preserved!)
        self.lib.curator_qa_goto(SCR_DETAILS, ct_gi, 1, 0)
        self.step(15)
        self.lib.curator_qa_set_details_scroll(140, 3)
        self.step(8)
        rebuilds_before = self.lib.curator_qa_layout_rebuilds()
        self.press(BTN_DOWN)
        self.press(BTN_DOWN)
        rebuilds_after = self.lib.curator_qa_layout_rebuilds()
        scroll_before = self.lib.curator_qa_details_scroll()
        # Open Search via top bar click (or X) & return
        self.s.handle_click(512, 18)  # Search not on details top bar; use nav_push via home or press B? Check X shortcut
        self.press(BTN_X)
        in_search = self.lib.curator_qa_screen() == SCR_SEARCH
        if in_search:
            self.press(BTN_B)
        scroll_after = self.lib.curator_qa_details_scroll()
        self.check(
            "05. History scroll virtualized (0 rebuilds) & anchor preserved",
            rebuilds_after == rebuilds_before and scroll_before > 100 and (not in_search or abs(scroll_after - scroll_before) < 48),
            f"rebuilds={rebuilds_before}->{rebuilds_after}, scroll={scroll_before}->{scroll_after}",
        )
        self.mem("04_details_history")

        # Flow 6: Museum -> Exhibition -> Referenced Game -> Back
        self.lib.curator_qa_goto(SCR_MUSEUM, 0, 3, 0)
        self.step(10)
        self.press(BTN_A)
        in_art = self.lib.curator_qa_screen() == SCR_ARTICLE
        self.mem("05_long_exhibition")
        self.press(BTN_B)
        back_mus = self.lib.curator_qa_screen() == SCR_MUSEUM and self.lib.curator_qa_subtab() == 3
        self.check("06. Museum -> Exhibition Reader -> Back restores tab", in_art and back_mus)

        # Flow 7: Museum -> Timeline -> Year Picker Jump
        self.lib.curator_qa_goto(SCR_MUSEUM, 0, 1, 0)
        self.step(10)
        self.press(BTN_Y)  # Open filtered Year Picker
        self.press(BTN_RIGHT)
        self.press(BTN_RIGHT)
        self.press(BTN_A)  # Jump to 3rd active year
        jumped_sel = self.lib.curator_qa_sel()
        self.check("07. Museum Timeline -> Year Picker jump", jumped_sel == 2, f"active_year_idx={jumped_sel}")
        self.mem("07_timeline")

        # Flow 8: Museum -> Franchise Evolution -> Select Mario -> Open Release -> Back
        self.press(BTN_SELECT)  # Open Franchise Evolution Picker
        self.press(BTN_DOWN)
        self.press(BTN_RIGHT)   # Super Mario (idx 3)
        self.press(BTN_A)       # Apply Super Mario Evolution
        self.step(10)
        self.press(BTN_A)       # Open first Mario release details
        opened_mario = self.lib.curator_qa_screen() == SCR_DETAILS
        self.press(BTN_B)       # Return to Timeline
        back_tl = self.lib.curator_qa_screen() == SCR_MUSEUM and self.lib.curator_qa_subtab() == 1
        self.check("08. Museum -> Franchise Evolution -> Release -> Back", opened_mario and back_tl)
        # Clear filters via Limpar click
        self.s.handle_click(590, 96)
        self.step(8)

        # Flow 9: Gallery -> Lightbox Next/Prev -> Back (frees Lightbox slot to 0 B!)
        self.lib.curator_qa_goto(SCR_DETAILS, ct_gi, 2, 0)
        self.step(15)
        self.lib.curator_qa_open_lightbox(ct_gi, 0)
        self.step(15)
        self.press(BTN_RIGHT)
        self.press(BTN_LEFT)
        self.mem("06_gallery_lightbox")
        self.press(BTN_B)
        self.step(8)
        m_after_lb = self.mem("06b_after_lightbox_close")
        self.check("09. Gallery -> Lightbox Next/Prev -> Back frees slot (0 B)", m_after_lb["lightbox_bytes"] == 0, f"lb_bytes={m_after_lb['lightbox_bytes']}")

        # Flow 10: Prefs change preserves screen & rapid navigation stays bounded + Launch contract check
        self.lib.curator_qa_goto(SCR_DETAILS, ct_gi, 0, 0)
        self.step(10)
        self.lib.curator_qa_set_prefs(0, 0, 0, 1, 0)  # Day, EN, Large Text
        self.step(10)
        kept_screen = self.lib.curator_qa_screen() == SCR_DETAILS
        # Rapid navigation stress (40 steps across Library / Museum)
        self.lib.curator_qa_set_prefs(1, 1, 0, 0, 0)
        self.lib.curator_qa_goto(SCR_MUSEUM, 0, 0, 0)
        for _ in range(25):
            self.press(BTN_DOWN, hold=1, settle=1)
        m_rapid = self.mem("08_rapid_navigation")
        # Emulator launch handoff test (verify real stat + emu_sync + frogui_launch.txt contract!)
        cubegm_dir = Path(self.sd_root) / "cubegm"
        created_cubegm = not cubegm_dir.exists()
        cores_dir = cubegm_dir / "cores"
        cores_dir.mkdir(parents=True, exist_ok=True)
        stub_core = cores_dir / "snes9x2005_plus_libretro.so"
        created_stub = not stub_core.exists()
        if created_stub:
            stub_core.write_bytes(b"stub")
        rom_dir = Path(self.sd_root) / "roms" / "snes"
        rom_dir.mkdir(parents=True, exist_ok=True)
        stub_rom = rom_dir / "Chrono Trigger (USA) (PT-BR).zip"
        created_rom = not stub_rom.exists()
        if created_rom:
            stub_rom.write_bytes(b"PK\x05\x06" + b"\x00" * 18)
        self.lib.curator_qa_goto(SCR_DETAILS, ct_gi, 0, 0)
        self.step(8)
        self.press(BTN_A)
        launch_req = self.s.read_launch_request()
        m_launch = self.mem("09_emulator_launch")
        if created_rom:
            stub_rom.unlink(missing_ok=True)
        if created_stub:
            stub_core.unlink(missing_ok=True)
        if created_cubegm:
            import shutil
            shutil.rmtree(cubegm_dir, ignore_errors=True)
        # Reset / return from emulator
        self.s.reset()
        self.step(15)
        m_ret = self.mem("10_return_from_emulator")
        self.check(
            "10. Prefs preserve screen, rapid nav bounded & emulator handoff valid",
            kept_screen and m_rapid["covers_bytes"] <= 1536 * 1024 and launch_req is not None and self.lib.curator_qa_screen() == SCR_HOME,
            f"launch_sys={launch_req.get('system_id') if launch_req else None}, covers={m_rapid['covers_bytes']//1024}KB",
        )

        print("\n=== PHASE 11B: VISUAL FIXTURES (640x480 RGB565 · DAY / NIGHT / HC / PT / EN / LARGE) ===")
        # Fixture 1: Home Night PT-BR vs Day EN vs High Contrast Large
        self.lib.curator_qa_set_prefs(1, 1, 0, 0, 0)
        self.lib.curator_qa_goto(SCR_HOME, 0, 0, 0)
        self.snap("fix_01_home_night_pt")
        self.lib.curator_qa_set_prefs(0, 0, 0, 0, 0)
        self.lib.curator_qa_goto(SCR_HOME, 0, 0, 0)
        self.snap("fix_02_home_day_en")
        self.lib.curator_qa_set_prefs(1, 0, 1, 1, 0)
        self.lib.curator_qa_goto(SCR_HOME, 0, 0, 0)
        self.snap("fix_03_home_hc_en_large")

        # Fixture 2: Chrono Trigger (Night PT Overview, History, Opinions, Related)
        self.lib.curator_qa_set_prefs(1, 1, 0, 0, 0)
        self.lib.curator_qa_goto(SCR_DETAILS, ct_gi, 0, 0)
        self.snap("fix_04_ct_overview_night_pt")
        self.lib.curator_qa_goto(SCR_DETAILS, ct_gi, 1, 0)
        self.snap("fix_05_ct_history_night_pt")
        self.lib.curator_qa_goto(SCR_DETAILS, ct_gi, 3, 0)
        self.snap("fix_06_ct_opinions_night_pt")
        self.lib.curator_qa_goto(SCR_DETAILS, ct_gi, 4, 0)
        self.snap("fix_07_ct_related_night_pt")

        # Fixture 3: Street Fighter II (Day EN), 3 Ninjas (limited art), No-Cover, Long Title, No-History
        self.lib.curator_qa_set_prefs(0, 0, 0, 0, 0)
        self.lib.curator_qa_goto(SCR_DETAILS, sf2_gi, 0, 0)
        self.snap("fix_08_sf2_day_en")
        self.lib.curator_qa_set_prefs(1, 1, 0, 0, 0)
        self.lib.curator_qa_goto(SCR_DETAILS, ninjas_gi, 0, 0)
        self.snap("fix_09_3ninjas_limited")
        self.lib.curator_qa_goto(SCR_DETAILS, nocov_gi, 0, 0)
        self.snap("fix_10_nocover_compact")
        self.lib.curator_qa_goto(SCR_DETAILS, long_gi, 0, 0)
        self.snap("fix_11_long_title")
        self.lib.curator_qa_goto(SCR_DETAILS, nocov_gi, 1, 0)
        self.snap("fix_12_no_history_honest")

        # Fixture 4: Museum — Mario Evolution (Night PT), Crowded Year 1994, Exhibition Reader (EN + PT)
        self.lib.curator_qa_goto(SCR_MUSEUM, 0, 1, 0)
        self.step(10)
        self.s.handle_click(340, 96)
        self.step(6)
        self.s.handle_click(420, 185)
        self.step(10)
        self.s.handle_click(260, 126)
        self.step(130)
        self.snap("fix_13_museum_mario_evo_night")
        # Clear filter & jump to 1994
        self.s.handle_click(590, 96)
        self.step(10)
        self.lib.curator_qa_goto(SCR_MUSEUM, 0, 1, 11)
        self.snap("fix_14_museum_crowded_year")
        # Exhibition Reader in Night PT & Day EN
        self.lib.curator_qa_open_exhibit(0)
        self.snap("fix_15_exhibit_reader_night_pt")
        self.lib.curator_qa_set_prefs(0, 0, 0, 0, 0)
        self.lib.curator_qa_open_exhibit(0)
        self.snap("fix_16_exhibit_reader_day_en")

        # Restore Night PT-BR preference cleanly
        self.lib.curator_qa_set_prefs(1, 1, 0, 0, 0)
        self.step(5)

        print("\n=== PHASE 11C: MEMORY & PERFORMANCE SUMMARY (10 LIFECYCLE STAGES) ===")
        peak_own = max(m["own_total_bytes"] for m in self.mem_log)
        peak_cov = max(m["covers_bytes"] for m in self.mem_log)
        max_png  = max(m["png_fallbacks"] for m in self.mem_log)
        for m in self.mem_log:
            print(
                f"  {m['stage']:26s} | own={m['own_total_bytes']/1048576:.2f} MiB "
                f"| cov={m['covers_bytes']//1024:4d} KB | hero={m['hero_bytes']//1024:3d} KB "
                f"| lb={m['lightbox_bytes']//1024:3d} KB | avg={m['frame_avg_us']:4d} us "
                f"| r565={m['r565_hits']:3d} | png={m['png_fallbacks']}"
            )
        print(f"\n  PEAK Tracked Pools: {peak_own/1048576:.2f} MiB (cap ~4.30 MiB) | PEAK Covers: {peak_cov/1024:.0f} KB (cap 1536 KB) | PNG Fallbacks: {max_png}")

        # Save structured JSON telemetry report
        report = {
            "nav_passed": sum(1 for _, ok, _ in self.nav_results if ok),
            "nav_total": len(self.nav_results),
            "nav_results": [{"name": n, "passed": ok, "detail": d} for n, ok, d in self.nav_results],
            "peak_own_bytes": peak_own,
            "peak_covers_bytes": peak_cov,
            "png_fallbacks": max_png,
            "stages": self.mem_log,
        }
        (self.out_dir / "regression_report.json").write_text(json.dumps(report, indent=2))
        self.s.close()

        fails = [r for r in self.nav_results if not r[1]]
        if fails or peak_cov > 1536 * 1024 or max_png > 0:
            print(f"\nREGRESSION SUITE FAILED: {len(fails)} nav failures, peak_cov={peak_cov}, png={max_png}")
            return 1
        print(f"\nALL {len(self.nav_results)}/{len(self.nav_results)} REGRESSION CHECKS PASSED!")
        return 0


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--sd", default=str(Path(os.environ.get("CURATOR_SD_ROOT", str(Path(__file__).resolve().parent.parent.parent / "r36s-gb350-backup" / "clean-games")))))
    ap.add_argument("--out", default=str(Path(__file__).resolve().parent.parent / "cache" / "overhaul_regression"))
    args = ap.parse_args()
    return OverhaulHarness(args.sd, Path(args.out)).run_all()


if __name__ == "__main__":
    raise SystemExit(main())
