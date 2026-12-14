#!/usr/bin/env python3
"""
tools/test_v56_features.py — Comprehensive Automated Acceptance & Regression Suite
for Curator OS v5.6 ("Beyond Emulation" Phases A–D, Bilingual/Accessibility,
Launch/Return Safety, User Data Migration, Memory & Native 640x480 RGB565 Fixtures).

Runs against an isolated temporary overlay of --sd so the real SD's user state
files (prefs.cfg, user_*.tsv, journal.tsv, favorites.txt, recent.txt) are NEVER mutated.
"""
from __future__ import annotations

import argparse
import ctypes
import json
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))
from studio.emulator import RealFrogUISession, SD_SYMLINK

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
SCR_HOME          = 0
SCR_LIBRARY       = 1
SCR_CONSOLE       = 2
SCR_COLLECTION    = 3
SCR_DETAILS       = 4
SCR_MUSEUM        = 5
SCR_ARTICLE       = 6
SCR_SEARCH        = 7
SCR_SETTINGS      = 8
SCR_SERIES_DETAIL = 9

DEFAULT_SD  = str(Path(os.environ.get("CURATOR_SD_ROOT", str(Path(__file__).resolve().parent.parent.parent / "r36s-gb350-backup" / "clean-games"))))
DEFAULT_OUT = str(Path(__file__).resolve().parent.parent / "cache" / "v56_shots")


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


def rgb565_pixel(fb: bytes, x: int, y: int, w: int = 640) -> int:
    idx = (y * w + x) * 2
    return fb[idx] | (fb[idx + 1] << 8)


def rgb565_region_diff(fb1: bytes, fb2: bytes, x0: int, y0: int, x1: int, y1: int, w: int = 640) -> int:
    diff = 0
    for y in range(y0, y1):
        row = y * w * 2
        s = row + x0 * 2
        e = row + x1 * 2
        if fb1[s:e] != fb2[s:e]:
            for i in range(s, e, 2):
                if fb1[i : i + 2] != fb2[i : i + 2]:
                    diff += 1
    return diff


def pcm_peak(pcm: bytes) -> int:
    if not pcm or len(pcm) < 2:
        return 0
    n = len(pcm) // 2
    samples = struct.unpack(f"<{n}h", pcm[: n * 2])
    return max(abs(s) for s in samples) if samples else 0


def build_isolated_sd_overlay(real_sd: Path, temp_sd: Path) -> None:
    """Create a fast isolated SD overlay symlinking read-only media/packs and copying mutable user files."""
    temp_sd.mkdir(parents=True, exist_ok=True)
    for item in real_sd.iterdir():
        if item.name in ("frogui", "roms", "cubegm"):
            continue
        dst = temp_sd / item.name
        if not dst.exists() and not dst.is_symlink():
            dst.symlink_to(item)

    # roms/ overlay (real dir so stub ROMs never touch real_sd)
    roms_dst = temp_sd / "roms"
    roms_dst.mkdir(exist_ok=True)
    real_roms = real_sd / "roms"
    if real_roms.is_dir():
        for sub in real_roms.iterdir():
            sub_dst = roms_dst / sub.name
            if sub.is_dir():
                sub_dst.mkdir(exist_ok=True)
                for f in sub.iterdir():
                    if not (sub_dst / f.name).exists():
                        (sub_dst / f.name).symlink_to(f)
            else:
                if not sub_dst.exists():
                    sub_dst.symlink_to(sub)

    # cubegm/ overlay (clean local state)
    (temp_sd / "cubegm" / "cores").mkdir(parents=True, exist_ok=True)
    real_cores = real_sd / "cubegm" / "cores"
    if real_cores.is_dir():
        for c in real_cores.iterdir():
            if not (temp_sd / "cubegm" / "cores" / c.name).exists():
                (temp_sd / "cubegm" / "cores" / c.name).symlink_to(c)

    # frogui/ overlay
    fdst = temp_sd / "frogui"
    fdst.mkdir(exist_ok=True)
    fsrc = real_sd / "frogui"
    if fsrc.is_dir():
        for item in fsrc.iterdir():
            if item.name == "curator":
                continue
            dst = fdst / item.name
            if item.is_dir():
                if not dst.exists():
                    dst.symlink_to(item)
            elif item.is_file():
                shutil.copy2(item, dst)

    cdst = fdst / "curator"
    cdst.mkdir(exist_ok=True)
    (cdst / "logs").mkdir(exist_ok=True)
    csrc = fsrc / "curator"
    readonly_curator = {
        "r565", "curator_store.cdb3", "curator_search.idx",
        "hardware_pack.bin", "journeys_pack.bin", "secrets_pack.bin", "catalog.tsv",
    }
    if csrc.is_dir():
        for item in csrc.iterdir():
            if item.name == "logs":
                continue
            dst = cdst / item.name
            if item.name in readonly_curator:
                if not dst.exists():
                    dst.symlink_to(item)
            elif item.is_file():
                shutil.copy2(item, dst)


def patch_cdb3_bump_generation(src_cdb3: Path, dst_cdb3: Path) -> tuple[int, int]:
    """Copy CDB3 store, bump generation by +1, and recompute the 88-byte header CRC32."""
    buf = bytearray(src_cdb3.read_bytes())
    old_gen = struct.unpack_from("<I", buf, 8)[0]
    new_gen = old_gen + 1
    struct.pack_into("<I", buf, 8, new_gen)
    struct.pack_into("<I", buf, 12, 0)
    hcrc = zlib.crc32(buf[:88]) & 0xFFFFFFFF
    struct.pack_into("<I", buf, 12, hcrc)
    if dst_cdb3.is_symlink() or dst_cdb3.exists():
        dst_cdb3.unlink()
    dst_cdb3.write_bytes(bytes(buf))
    return old_gen, new_gen


def patch_cdb3_mark_unavailable(cdb3_path: Path, game_idx: int) -> None:
    """Clear C3F_AVAIL (bit 0) on game_idx inside a copied CDB3 file."""
    buf = bytearray(cdb3_path.read_bytes())
    idx_off = struct.unpack_from("<I", buf, 32)[0]
    p = idx_off + game_idx * 56
    buf[p + 15] &= ~0x01
    cdb3_path.write_bytes(bytes(buf))


class V56FeatureHarness:
    def __init__(self, temp_sd: Path, out_dir: Path):
        self.sd_root = temp_sd
        self.out_dir = out_dir
        self.out_dir.mkdir(parents=True, exist_ok=True)
        self.s = RealFrogUISession(str(temp_sd))
        self._bind_lib(self.s.lib)
        self.mem_log: list[dict] = []
        self.results: list[tuple[str, bool, str]] = []
        self.last_pcm_peak = 0

    def _bind_lib(self, lib) -> None:
        self.lib = lib
        lib.curator_qa_mem_report.argtypes = [ctypes.c_char_p, ctypes.c_int]
        lib.curator_qa_mem_report.restype = ctypes.c_int
        lib.curator_qa_find_game.argtypes = [ctypes.c_char_p]
        lib.curator_qa_find_game.restype = ctypes.c_int
        lib.curator_qa_set_prefs.argtypes = [ctypes.c_int] * 5
        lib.curator_qa_goto.argtypes = [ctypes.c_int] * 4
        lib.curator_qa_set_details_scroll.argtypes = [ctypes.c_int, ctypes.c_int]
        lib.curator_qa_open_modal.argtypes = [ctypes.c_int]
        lib.curator_qa_open_exhibit.argtypes = [ctypes.c_int]

    def step(self, frames: int = 10) -> int:
        peak = 0
        for _ in range(frames):
            pkt = self.s.step_packet()
            if pkt and len(pkt) >= 8:
                w, h, af, fmt = struct.unpack_from("<HHHH", pkt, 0)
                pcm_off = 8 + w * h * 2
                if af > 0 and len(pkt) >= pcm_off + af * 4:
                    p = pcm_peak(pkt[pcm_off : pcm_off + af * 4])
                    if p > peak:
                        peak = p
        self.last_pcm_peak = peak
        return peak

    def press(self, btn: int, hold: int = 3, settle: int = 8) -> int:
        self.s.btn_mask = 1 << btn
        p1 = self.step(hold)
        self.s.btn_mask = 0
        p2 = self.step(settle)
        return max(p1, p2)

    def mem(self, stage: str) -> dict:
        buf = ctypes.create_string_buffer(2048)
        self.lib.curator_qa_mem_report(buf, 2048)
        data = json.loads(buf.value.decode("utf-8"))
        data["stage"] = stage
        self.mem_log.append(data)
        return data

    def snap(self, name: str, settle: int = 16) -> Path:
        self.step(settle)
        p = self.out_dir / f"{name}.png"
        save_png(self.s.last_rgb565, 640, 480, p)
        return p

    def check(self, name: str, cond: bool, detail: str = "") -> None:
        self.results.append((name, bool(cond), detail))
        status = "PASS" if cond else "FAIL"
        print(f"  [{status}] {name}" + (f" ({detail})" if detail else ""))

    def find_gi(self, game_id: str) -> int:
        return int(self.lib.curator_qa_find_game(game_id.encode("utf-8")))

    def curator_dir(self) -> Path:
        return self.sd_root / "frogui" / "curator"

    def reboot_session(self) -> None:
        self.s.close()
        self.s = RealFrogUISession(str(self.sd_root))
        self._bind_lib(self.s.lib)
        self.step(12)

    def run_all(self) -> int:
        self.step(12)
        self.mem("01_cold_boot")

        # Deterministic fixture indices
        contra_gi     = self.find_gi("nes_contra")
        aladdin_gi    = self.find_gi("snes_aladdin")
        battle_gi     = self.find_gi("sega_battletoads")
        ct_gi         = self.find_gi("snes_chrono_trigger")
        nightfire_gi  = self.find_gi("gba_007_nightfire")
        nocov_tier0   = self.find_gi("gb_action_replay_pro")
        en_only_gi    = self.find_gi("nes_3_d_worldrunner")

        assert contra_gi >= 0 and aladdin_gi >= 0 and ct_gi >= 0, "Core test fixtures missing from CDB3"

        # ====================================================================
        # PHASE A: What Should We Play?, Mystery Cartridge, Secrets, Shelf
        # ====================================================================
        print("\n=== PHASE A: DISCOVERY QUICK WINS ===")

        # A1. What Should We Play? (SELECT on Home -> 5 presets, 3-pick list, R1 reroll, Y Details)
        self.lib.curator_qa_set_prefs(1, 0, 0, 0, 0)  # Night, EN
        self.lib.curator_qa_goto(SCR_HOME, 0, 0, 0)
        self.step(12)
        fb_home = self.s.last_rgb565
        self.press(BTN_SELECT)
        fb_wtp0 = self.s.last_rgb565
        self.snap("v56_01_what_to_play_en")

        preset_fbs = [fb_wtp0]
        for _ in range(4):
            self.press(BTN_L1)
            preset_fbs.append(self.s.last_rgb565)
        distinct_presets = len(set(preset_fbs))

        fb_before_reroll = self.s.last_rgb565
        self.press(BTN_R1)  # Reroll
        fb_after_reroll = self.s.last_rgb565

        # Switch back to Preset 0, move to action row (Details), or press Y -> opens SCR_DETAILS
        self.press(BTN_L1)
        self.press(BTN_Y)
        wtp_opened_details = (self.lib.curator_qa_screen() == SCR_DETAILS)
        self.press(BTN_B)
        wtp_back_home = (self.lib.curator_qa_screen() == SCR_HOME)
        self.check(
            "A1. What Should We Play? (5 presets, 3-pick, reroll, Details CTA)",
            fb_wtp0 != fb_home and distinct_presets >= 4 and fb_after_reroll != fb_before_reroll and wtp_opened_details and wtp_back_home,
            f"distinct_presets={distinct_presets}/5, rerolled={fb_after_reroll != fb_before_reroll}",
        )

        # A2. Mystery Cartridge (toggle via L2, masked state, reveal with A, next mystery with SELECT)
        self.press(BTN_SELECT)
        self.press(BTN_L2)  # Switch to Mystery Mode
        fb_myst_masked = self.s.last_rgb565
        self.snap("v56_02_mystery_masked")
        self.press(BTN_A)  # Reveal Cartridge
        fb_myst_revealed = self.s.last_rgb565
        self.snap("v56_03_mystery_revealed")
        self.press(BTN_SELECT)  # Next Mystery
        fb_myst_next = self.s.last_rgb565
        # Verify Y Details CTA from revealed state works too
        self.press(BTN_A)  # Reveal again
        self.press(BTN_Y)  # Open Details
        myst_det = (self.lib.curator_qa_screen() == SCR_DETAILS)
        self.press(BTN_B)
        self.check(
            "A2. Mystery Cartridge (L2 toggle, masked -> A reveal -> SEL next -> Y details)",
            fb_myst_masked != fb_myst_revealed and fb_myst_next != fb_myst_revealed and myst_det,
        )
        self.mem("02_phase_a_surprise_mystery")

        # A3. Secrets & Legends (nes_contra has secrets; gba_007_nightfire has NO secrets)
        self.lib.curator_qa_set_prefs(1, 1, 0, 0, 0)  # Night, PT-BR
        self.lib.curator_qa_goto(SCR_DETAILS, contra_gi, 0, 0)
        self.step(12)
        fb_contra_det = self.s.last_rgb565
        # Navigate to About badge: focus_zone 1 -> DOWN -> zone 2 -> DOWN -> zone 3 -> UP -> Secrets pill -> A
        self.press(BTN_DOWN)
        self.press(BTN_DOWN)
        self.press(BTN_UP)
        self.press(BTN_A)
        fb_secrets_drawer = self.s.last_rgb565
        self.snap("v56_04_secrets_drawer_pt")
        # Scroll / navigate next record if multiple
        self.press(BTN_RIGHT)
        self.press(BTN_DOWN)
        self.press(BTN_B)  # Close drawer
        fb_after_close = self.s.last_rgb565

        # Also check Details -> More tab on nes_contra includes Secrets row (row 9 -> 11 rows, row 10 is Hide)
        # Note: focus_zone is currently 3 from About badge navigation, so pressing R1 stays in focus_zone 3 at scroll=0
        for _ in range(5):
            self.press(BTN_R1)
        for _ in range(9):
            self.press(BTN_DOWN, hold=2, settle=3)
        self.press(BTN_A)  # Should open Secrets drawer from More row 9!
        fb_more_sec = self.s.last_rgb565
        self.press(BTN_B)

        # Honest empty gating on game WITHOUT secrets (gba_007_nightfire, port_cnt==0, sec_cnt==0)
        self.lib.curator_qa_goto(SCR_DETAILS, nightfire_gi, 0, 0)
        self.step(10)
        self.press(BTN_DOWN)  # zone 2
        self.press(BTN_DOWN)  # zone 3
        self.press(BTN_UP)    # Focuses Studio chip if linked in v6, else returns directly to zone 2
        if hasattr(self.lib, "curator_qa_v6_studio_for_game") and (
            self.lib.curator_qa_v6_studio_for_game(nightfire_gi) >= 0
            or self.lib.curator_qa_v6_creator_for_game(nightfire_gi) >= 0
        ):
            self.press(BTN_UP)  # From Studio chip -> returns to zone 2
        no_badge_zone = self.lib.curator_qa_focus_zone()
        self.press(BTN_A)     # Confirms zone 2 -> enters zone 3 (does NOT open Secrets drawer!)
        fb_nf_after_a = self.s.last_rgb565
        # On More tab, there are only 10 rows (0..9), row 9 is Hide (NOT Secrets)
        self.lib.curator_qa_goto(SCR_DETAILS, nightfire_gi, 5, 0)
        self.step(8)
        self.press(BTN_DOWN)  # zone 2
        self.press(BTN_DOWN)  # zone 3
        for _ in range(9):
            self.press(BTN_DOWN, hold=2, settle=3)
        fb_nf_more_before = self.s.last_rgb565
        self.press(BTN_A)  # Toggles Hide, does NOT open Secrets drawer!
        fb_nf_more_after = self.s.last_rgb565
        # Restore hidden off so nightfire stays visible
        self.press(BTN_A)
        self.check(
            "A3. Secrets & Legends (sourced drawer on nes_contra + honest empty gating on nightfire)",
            fb_secrets_drawer != fb_contra_det
            and fb_more_sec != fb_contra_det
            and no_badge_zone == 2
            and rgb565_region_diff(fb_nf_more_before, fb_nf_more_after, 100, 100, 500, 380) < 30000,
            f"no_badge_zone={no_badge_zone}",
        )

        # A4. Virtual Game Shelf (L2 quick-pin on Details/Library, sub_tab==4, filters, grid/list, user_shelves.tsv)
        self.lib.curator_qa_goto(SCR_DETAILS, contra_gi, 0, 0)
        self.step(10)
        self.press(BTN_L2)  # Pin nes_contra
        self.lib.curator_qa_goto(SCR_DETAILS, ct_gi, 0, 0)
        self.step(10)
        self.press(BTN_L2)  # Pin snes_chrono_trigger

        shelf_tsv = self.curator_dir() / "user_shelves.tsv"
        shelf_txt = shelf_tsv.read_text("utf-8") if shelf_tsv.exists() else ""

        self.lib.curator_qa_goto(SCR_LIBRARY, 0, 4, 0)
        self.step(12)
        shelf_cnt = self.lib.curator_qa_list_count()
        self.snap("v56_05_virtual_shelf_grid")
        fb_shelf_grid = self.s.last_rgb565

        self.press(BTN_START)  # Toggle Grid -> List
        self.snap("v56_06_virtual_shelf_list")
        fb_shelf_list = self.s.last_rgb565
        self.press(BTN_START)  # Back to Grid

        # Cycle 5 filter chips (My Shelf -> Playing -> Want -> Finished -> Favorites)
        self.press(BTN_UP)  # focus_zone == 3
        fz_shelf = self.lib.curator_qa_focus_zone()
        filter_fbs = []
        for _ in range(5):
            self.press(BTN_RIGHT)
            filter_fbs.append(self.s.last_rgb565)

        # Quick-pin from Library sub_tab==4 removes item cleanly, then re-pin via Details
        self.press(BTN_DOWN)  # focus_zone == 1
        self.press(BTN_L2)    # Unpin first item
        shelf_cnt_after_unpin = self.lib.curator_qa_list_count()
        # Re-pin contra via Details so both remain pinned for persistence check
        self.lib.curator_qa_goto(SCR_DETAILS, contra_gi, 0, 0)
        self.step(8)
        if "nes_contra\t0\t1" not in (shelf_tsv.read_text("utf-8") if shelf_tsv.exists() else ""):
            self.press(BTN_L2)

        self.check(
            "A4. Virtual Game Shelf (L2 quick-pin, sub_tab=4, grid/list, 5 filters, user_shelves.tsv)",
            "nes_contra\t0\t1" in shelf_txt
            and "snes_chrono_trigger\t0\t1" in shelf_txt
            and shelf_cnt >= 2
            and fb_shelf_grid != fb_shelf_list
            and fz_shelf == 3
            and len(set(filter_fbs)) >= 3
            and shelf_cnt_after_unpin == shelf_cnt - 1,
            f"shelf_cnt={shelf_cnt}->{shelf_cnt_after_unpin}",
        )

        # ====================================================================
        # PHASE B: Curator Journeys, Play Through History, Version Explorer
        # ====================================================================
        print("\n=== PHASE B: SIGNATURE DISCOVERY ===")

        # B5. Curator Journeys (SCR_MUSEUM sub_tab==2 mode 2, inspect stop, user_journeys.tsv #v1, Home row >= 3)
        self.lib.curator_qa_goto(SCR_MUSEUM, 0, 2, 0)
        self.step(10)
        self.press(BTN_Y)  # mode 0 -> 1
        self.press(BTN_Y)  # mode 1 -> 2 (Guided Journeys)
        self.snap("v56_07_journeys_list_pt")
        self.press(BTN_A)  # Open Journey 0 (jrn_brasil_tectoy)
        self.snap("v56_08_journey_stops_pt")
        self.press(BTN_Y)  # Inspect stop 0 -> advances JSTEP_READ & opens SCR_DETAILS
        jrn_opened_det = (self.lib.curator_qa_screen() == SCR_DETAILS)

        jrn_tsv = self.curator_dir() / "user_journeys.tsv"
        jrn_txt = jrn_tsv.read_text("utf-8") if jrn_tsv.exists() else ""

        # Return to Home and check Continue your journey row is strictly at row >= 3
        self.lib.curator_qa_goto(SCR_HOME, 0, 0, 0)
        self.step(12)
        home_row_titles_ok = True
        self.press(BTN_DOWN)
        r1 = self.lib.curator_qa_sel()
        self.press(BTN_DOWN)
        r2 = self.lib.curator_qa_sel()
        self.press(BTN_DOWN)  # row 3 (Spotlight)
        self.press(BTN_DOWN)  # row 4 (Continue your journey!)
        r4 = self.lib.curator_qa_sel()
        self.snap("v56_08b_home_continue_journey")
        # Pressing Y on Continue Journey row opens stop Details
        self.press(BTN_Y)
        jrn_home_det = (self.lib.curator_qa_screen() == SCR_DETAILS)
        self.check(
            "B5. Curator Journeys (Guided Journeys, stop inspect, #v1 user_journeys.tsv, Home row >= 3)",
            jrn_opened_det
            and jrn_txt.startswith("#v1\n")
            and "jrn_brasil_tectoy\t" in jrn_txt
            and r1 == 1 and r2 == 2 and r4 >= 3
            and jrn_home_det,
            f"r4={r4}, jrn_lines={len(jrn_txt.splitlines())}",
        )

        # B6. Play Through History (Timeline focus_zone==3, Undated hidden during run, Limpar resets)
        self.lib.curator_qa_goto(SCR_MUSEUM, 0, 1, 0)
        self.step(10)
        total_years = self.lib.curator_qa_year_count()
        # Open Year Picker initially to observe active count (includes Undated)
        self.press(BTN_Y)
        fb_yp_all = self.s.last_rgb565
        self.press(BTN_B)

        # Navigate up to focus_zone == 3 ("Play Chronologically") and press A
        self.press(BTN_UP)
        fz_chrono = self.lib.curator_qa_focus_zone()
        self.press(BTN_A)
        self.snap("v56_09_play_through_history")
        fz_after_jump = self.lib.curator_qa_focus_zone()
        # Open Year Picker during history run -> Undated (year==0) is hidden so picker differs
        self.press(BTN_Y)
        fb_yp_run = self.s.last_rgb565
        self.press(BTN_B)

        # Click Console filter to activate Limpar button, then click Limpar at (590, 96) -> resets g_tl_history_run = 0
        self.s.handle_click(130, 96)
        self.step(6)
        self.s.handle_click(590, 96)
        self.step(8)
        self.press(BTN_Y)
        fb_yp_reset = self.s.last_rgb565
        self.press(BTN_B)
        # Cell k=28 (r=4, c=4 -> x=407..485, y=324..364) is the Undated (N/A) cell when ac==29,
        # and is absent (solid card background) when Undated is hidden during Play Through History (ac==28).
        na_diff_run   = rgb565_region_diff(fb_yp_all, fb_yp_run, 407, 324, 485, 364)
        na_diff_reset = rgb565_region_diff(fb_yp_all, fb_yp_reset, 407, 324, 485, 364)
        self.check(
            "B6. Play Through History (focus_zone=3, Undated hidden on run, Limpar resets)",
            fz_chrono == 3 and fz_after_jump == 1 and total_years >= 28 and na_diff_run > 200 and na_diff_reset == 0,
            f"total_years={total_years}, na_diff_run={na_diff_run}, na_diff_reset={na_diff_reset}",
        )

        # B7. Version Explorer (snes_aladdin 6 ports + sega_battletoads Orig/PT-BR toggle)
        self.lib.curator_qa_goto(SCR_DETAILS, aladdin_gi, 0, 0)
        self.step(10)
        self.press(BTN_DOWN)  # zone 2
        self.press(BTN_DOWN)  # zone 3
        self.press(BTN_UP)    # g_det_about_sel = 0 (Version Explorer badge)
        self.press(BTN_A)     # Open Version Explorer modal
        self.snap("v56_10_version_explorer")
        fb_ve_aladdin = self.s.last_rgb565
        self.press(BTN_DOWN)  # Move to cross-platform port row 1
        fb_ve_port_sel = self.s.last_rgb565
        self.press(BTN_Y)     # Open Details for that port!
        ve_jumped_details = (self.lib.curator_qa_screen() == SCR_DETAILS)

        # Test Original / PT-BR toggle on sega_battletoads
        self.lib.curator_qa_goto(SCR_DETAILS, battle_gi, 0, 0)
        self.step(10)
        self.press(BTN_DOWN)
        self.press(BTN_DOWN)
        self.press(BTN_UP)
        self.press(BTN_A)     # Open Version Explorer on battletoads (row 0 selected)
        self.press(BTN_RIGHT) # Toggle Orig / PT-BR -> saves prefer_orig to user_status.tsv
        ust_txt = (self.curator_dir() / "user_status.tsv").read_text("utf-8") if (self.curator_dir() / "user_status.tsv").exists() else ""
        self.press(BTN_B)
        self.check(
            "B7. Version Explorer (cross-platform ports + port jump + Orig/PT-BR toggle)",
            fb_ve_port_sel != fb_ve_aladdin and ve_jumped_details and "sega_battletoads\t" in ust_txt,
        )
        self.mem("03_phase_b_journeys_history_versions")

        # ====================================================================
        # PHASE C: Gaming Journal Note Editor, 3-Tab Journal/Passport, Attract
        # ====================================================================
        print("\n=== PHASE C: PERSONAL EXPERIENCE ===")

        # C8. Gaming Journal Note Editor (open from Details -> More, add tag + chars, save -> journal.tsv)
        self.lib.curator_qa_goto(SCR_DETAILS, ct_gi, 5, 0)
        self.step(10)
        self.press(BTN_DOWN)  # zone 2
        self.press(BTN_DOWN)  # zone 3
        for _ in range(8):    # Row 8 = DET_MORE_JOURNAL_NOTE
            self.press(BTN_DOWN, hold=2, settle=3)
        self.press(BTN_A)     # Open Note Editor
        self.press(BTN_UP)    # zone 0 (Quick retro tags)
        self.press(BTN_A)     # Append tag ("100% Concluído" / "Completed 100%")
        self.press(BTN_DOWN)  # zone 1 (KBD_ROWS)
        self.press(BTN_RIGHT)
        self.press(BTN_A)     # Append char 'B' (row 0, col 1 of KBD_ROWS -> '2' or 'B')
        self.snap("v56_11_note_editor")
        self.press(BTN_START) # Save note & close
        jrn_file = self.curator_dir() / "journal.tsv"
        jrn_note_txt = jrn_file.read_text("utf-8") if jrn_file.exists() else ""
        self.check(
            "C8. Gaming Journal Note Editor (tag + char + START save -> journal.tsv)",
            "snes_chrono_trigger\t" in jrn_note_txt and "100%" in jrn_note_txt,
            f"journal_bytes={len(jrn_note_txt)}",
        )

        # Also finish an unplayed NES 1988 game (nes_contra) in Details -> More (status = Finished)
        # so Passport earns NEW stamps (con_nes & era_80s) and writes user_passport.tsv!
        self.lib.curator_qa_goto(SCR_DETAILS, contra_gi, 5, 0)
        self.step(8)
        self.press(BTN_DOWN, hold=1, settle=3)  # zone 2
        self.press(BTN_DOWN, hold=1, settle=3)  # zone 3 (scroll=0)
        for _ in range(4):                      # Row 4 = DET_MORE_STATUS
            self.press(BTN_DOWN, hold=1, settle=3)
        self.press(BTN_LEFT)  # None -> Finished
        self.step(6)

        # C9. 3-Tab Gaming Journal & Passport Modal (Settings -> Journal & Passport, switch tabs, user_passport.tsv)
        self.lib.curator_qa_goto(SCR_SETTINGS, 0, 0, 0)
        self.step(10)
        for _ in range(16):   # Row 16 = Gaming Journal & Passport
            self.press(BTN_DOWN, hold=2, settle=2)
        self.press(BTN_A)
        self.snap("v56_12_journal_overview")
        fb_j0 = self.s.last_rgb565
        self.press(BTN_R1)    # Tab 1: Played & Notes
        self.snap("v56_13_journal_played_notes")
        fb_j1 = self.s.last_rgb565
        self.press(BTN_R1)    # Tab 2: Curator Passport
        self.snap("v56_14_curator_passport")
        fb_j2 = self.s.last_rgb565
        self.press(BTN_B)     # Close modal

        pass_file = self.curator_dir() / "user_passport.tsv"
        pass_txt = pass_file.read_text("utf-8") if pass_file.exists() else ""

        # Invalid-clock subprocess test: verify earned_epoch == 0 & updated_epoch == 0 when time() < 2024
        invalid_clock_ok, invalid_clock_detail = self._verify_invalid_clock_epochs()

        self.check(
            "C9. 3-Tab Journal & Passport (Settings open, 3 tabs, user_passport.tsv #v1, invalid clock epoch==0)",
            fb_j0 != fb_j1 and fb_j1 != fb_j2
            and pass_txt.startswith("#v1\n")
            and "con_nes\t" in pass_txt
            and "era_80s\t" in pass_txt
            and "con_snes\t" in pass_txt
            and invalid_clock_ok,
            invalid_clock_detail,
        )

        # C10. Attract Mode (START on Museum Magazine + Settings + High Contrast + [X] exhibit jump)
        self.lib.curator_qa_set_prefs(1, 0, 1, 0, 0)  # Night, EN, High Contrast = 1
        self.lib.curator_qa_goto(SCR_MUSEUM, 0, 3, 0)
        self.step(10)
        self.press(BTN_START)  # Launch Attract Mode directly from Museum Magazine!
        self.snap("v56_15_attract_hc_en")
        fb_attract_hc = self.s.last_rgb565
        # Check High Contrast pure black canvas at (10, 40) & (630, 440)
        hc_px1 = rgb565_pixel(fb_attract_hc, 10, 40)
        hc_px2 = rgb565_pixel(fb_attract_hc, 630, 440)
        self.press(BTN_X)      # [X] inside Attract Mode opens displayed Exhibition!
        attract_opened_ex = (self.lib.curator_qa_screen() == SCR_ARTICLE)
        self.press(BTN_B)

        # Also test Settings Row 17 launch
        self.lib.curator_qa_goto(SCR_SETTINGS, 0, 0, 0)
        self.step(8)
        for _ in range(17):
            self.press(BTN_DOWN, hold=2, settle=2)
        self.press(BTN_A)
        fb_attract_set = self.s.last_rgb565
        self.press(BTN_B)
        self.check(
            "C10. Attract Mode (Magazine START, Settings launch, High Contrast #000000, [X] exhibit jump)",
            hc_px1 == 0 and hc_px2 == 0 and attract_opened_ex and fb_attract_set != fb_j0,
            f"hc_px=({hc_px1:#06x},{hc_px2:#06x})",
        )
        self.mem("04_phase_c_journal_attract")

        # ====================================================================
        # PHASE D: Curator Magazine, Inside the Machine, Sound Museum
        # ====================================================================
        print("\n=== PHASE D: EDITORIAL DEPTH & AUDIO ===")

        # D11. Curator Magazine (category filters, scroll & user_reading.tsv restore, completed==1 opens at top)
        self.lib.curator_qa_set_prefs(1, 1, 0, 0, 0)  # Night, PT-BR, Normal
        # Clear any pre-existing user_reading.tsv so test is deterministic
        read_file = self.curator_dir() / "user_reading.tsv"
        read_file.unlink(missing_ok=True)
        self.reboot_session()
        self.lib.curator_qa_set_prefs(1, 1, 0, 0, 0)

        self.lib.curator_qa_goto(SCR_MUSEUM, 0, 3, 0)
        self.step(10)
        cat_fbs = [self.s.last_rgb565]
        for _ in range(5):
            self.press(BTN_SELECT)
            cat_fbs.append(self.s.last_rgb565)
        self.press(BTN_SELECT)  # Back to All (cat 0)

        # Open article 0 (ex_locadoras_brasil)
        self.press(BTN_A)
        self.step(10)
        fb_art_top = self.s.last_rgb565
        self.press(BTN_R1)  # Scroll down 260px
        self.press(BTN_R1)
        self.step(10)
        fb_art_mid = self.s.last_rgb565
        self.press(BTN_B)   # Exit -> saves bookmark

        read_mid_txt = read_file.read_text("utf-8") if read_file.exists() else ""
        # Reopen -> should restore scroll offset (matches mid, NOT top!)
        self.press(BTN_A)
        self.step(12)
        fb_art_resumed = self.s.last_rgb565
        self.snap("v56_16_magazine_resumed_pt")

        # Mark completed by jumping to bottom with Y -> saves completed == 1
        self.press(BTN_Y)
        self.step(8)
        self.press(BTN_B)
        read_done_txt = read_file.read_text("utf-8") if read_file.exists() else ""

        # Reopen completed article -> MUST open at top (scroll == 0)!
        self.press(BTN_A)
        self.step(12)
        fb_art_completed_reopen = self.s.last_rgb565
        self.press(BTN_B)

        # Also test Large Text reflow & proportional clamping on article 1
        self.press(BTN_DOWN)  # Select article 1
        self.press(BTN_A)
        self.step(8)
        self.press(BTN_R1)
        self.press(BTN_B)
        self.lib.curator_qa_set_prefs(1, 1, 0, 1, 0)  # Large Text = 1
        self.step(6)
        self.press(BTN_A)     # Reopen article 1 under Large Text -> clamps cleanly without crash
        self.step(10)
        art_large_ok = (self.lib.curator_qa_screen() == SCR_ARTICLE)
        self.press(BTN_B)
        self.lib.curator_qa_set_prefs(1, 1, 0, 0, 0)

        self.check(
            "D11. Curator Magazine (category filters, user_reading.tsv bookmark restore, completed==1 top-open, Large Text clamp)",
            len(set(cat_fbs)) >= 5
            and fb_art_mid != fb_art_top
            and read_mid_txt.startswith("#v1\n")
            and "ex_locadoras_brasil\t" in read_mid_txt
            and rgb565_region_diff(fb_art_resumed, fb_art_mid, 20, 42, 620, 440) == 0
            and "\t100\t1\n" in read_done_txt
            and rgb565_region_diff(fb_art_completed_reopen, fb_art_top, 20, 42, 620, 440) == 0
            and art_large_ok,
        )

        # D12. Inside the Machine ([Y] on Consoles, [L1] on SCR_CONSOLE, [A] -> museum_id Exhibition, [Y] -> Sound Museum)
        self.lib.curator_qa_set_prefs(0, 0, 0, 0, 0)  # Day, EN
        self.lib.curator_qa_goto(SCR_LIBRARY, 0, 0, 0)
        self.step(10)
        fb_con_cards = self.s.last_rgb565
        self.press(BTN_Y)  # Open Inside the Machine for SNES (sel=0)
        fb_hw_modal = self.s.last_rgb565
        self.snap("v56_17_inside_machine_day_en")
        self.press(BTN_A)  # Jump to PlatformInfo.museum_id Exhibition!
        hw_opened_ex = (self.lib.curator_qa_screen() == SCR_ARTICLE)
        self.press(BTN_B)  # Back to SCR_LIBRARY

        # Enter SCR_CONSOLE (SNES) -> [L1] -> Inside the Machine -> [Y] -> Sound Museum
        self.press(BTN_A)
        in_con = (self.lib.curator_qa_screen() == SCR_CONSOLE)
        self.press(BTN_L1)
        fb_hw_from_con = self.s.last_rgb565
        self.press(BTN_Y)  # Jump to Sound Museum!
        self.step(8)
        fb_sm_from_hw = self.s.last_rgb565
        self.press(BTN_B)  # Close Sound Museum
        self.check(
            "D12. Inside the Machine (Consoles [Y], Console [L1], [A] -> Exhibit, [Y] -> Sound Museum)",
            fb_hw_modal != fb_con_cards
            and hw_opened_ex
            and in_con
            and fb_hw_from_con != fb_con_cards
            and fb_sm_from_hw != fb_hw_from_con,
        )

        # D13. Sound Museum (silent on entry when ambient_music==0, [A] non-zero audio, reduce_motion static bars, zero leak after exit)
        # Ensure ambient_music==0 and ui_sounds==0 (via clean prefs.cfg + reboot so g_prefs.ui_sounds==0!)
        prefs_path = self.curator_dir() / "prefs.cfg"
        prefs_path.write_text("appearance=1\nlanguage=1\nhigh_contrast=0\ntext_large=0\nreduce_motion=0\nui_sounds=0\nambient_music=0\n")
        self.reboot_session()
        self.lib.curator_qa_goto(SCR_MUSEUM, 0, 3, 0)
        self.step(10)

        # Open Sound Museum with [Y] on Magazine
        self.press(BTN_Y)
        entry_peak = self.step(18)  # Must be 0 (strict silence on entry!)
        self.snap("v56_18_sound_museum_silent_ready")

        # Audition with [A] -> non-zero synthesized PCM!
        self.press(BTN_A)
        play_peak = self.step(18)
        self.snap("v56_19_sound_museum_playing")

        # Enable reduce_motion = 1 while playing -> bars must be static (zero pixel oscillation!)
        self.lib.curator_qa_set_prefs(1, 1, 0, 0, 0)  # First verify normal animation differs
        self.step(4)
        fb_anim_1 = self.s.last_rgb565
        self.step(6)
        fb_anim_2 = self.s.last_rgb565
        anim_diff = rgb565_region_diff(fb_anim_1, fb_anim_2, 240, 120, 610, 210)

        # Now toggle reduce_motion = 1 via Settings? Wait: curator_qa_set_prefs doesn't take reduce_motion,
        # so let's set reduce_motion=1 in prefs.cfg + reboot OR toggle Settings row 11!
        # Let's exit Sound Museum, toggle Settings row 11 (Reduce Motion), re-enter Sound Museum, audition, and verify static bars!
        self.press(BTN_B)  # Exits & stops Sound Museum
        exit_peak = self.step(18)  # Must be 0 (zero audio leak after exit!)

        self.lib.curator_qa_goto(SCR_SETTINGS, 0, 0, 0)
        self.step(8)
        for _ in range(11):  # Row 11 = reduce_motion
            self.press(BTN_DOWN, hold=2, settle=2)
        self.press(BTN_A)     # Toggle reduce_motion = 1
        self.lib.curator_qa_goto(SCR_MUSEUM, 0, 3, 0)
        self.step(8)
        self.press(BTN_Y)     # Open Sound Museum
        self.press(BTN_A)     # Audition while reduce_motion == 1
        self.step(6)
        fb_rm_1 = self.s.last_rgb565
        self.step(10)
        fb_rm_2 = self.s.last_rgb565
        rm_diff = rgb565_region_diff(fb_rm_1, fb_rm_2, 240, 120, 610, 210)
        self.press(BTN_B)
        exit_peak_2 = self.step(18)

        self.check(
            "D13. Sound Museum (silent on entry, [A] audio > 0, reduce_motion static bars, zero exit leak)",
            entry_peak == 0 and play_peak > 100 and anim_diff > 0 and rm_diff == 0 and exit_peak == 0 and exit_peak_2 == 0,
            f"entry={entry_peak}, play={play_peak}, anim_diff={anim_diff}, rm_diff={rm_diff}, exit=({exit_peak},{exit_peak_2})",
        )
        self.mem("05_phase_d_magazine_hardware_sound")

        # ====================================================================
        # CROSS-CUTTING R3/R4 CHECKS
        # ====================================================================
        print("\n=== CROSS-CUTTING R3/R4 CHECKS ===")

        # R1. PT-BR fallback notice when blocks_pt == [] (nes_3_d_worldrunner)
        self.lib.curator_qa_set_prefs(1, 1, 0, 0, 0)  # Night, PT-BR
        self.lib.curator_qa_goto(SCR_DETAILS, en_only_gi, 1, 0)
        self.step(14)
        fb_en_fallback_pt = self.s.last_rgb565
        self.snap("v56_20_en_only_fallback_pt")
        self.lib.curator_qa_set_prefs(1, 0, 0, 0, 0)  # Night, EN
        self.step(10)
        fb_en_native = self.s.last_rgb565
        self.check(
            "R1. Bilingual EN-only dossier in PT-BR mode (blocks_pt=[] fallback notice vs EN)",
            fb_en_fallback_pt != fb_en_native and self.lib.curator_qa_screen() == SCR_DETAILS,
        )

        # R2. Missing cover art + incomplete metadata (enrich_tier == 0: gb_action_replay_pro)
        self.lib.curator_qa_set_prefs(0, 0, 0, 0, 0)  # Day, EN
        self.lib.curator_qa_goto(SCR_DETAILS, nocov_tier0, 0, 0)
        self.step(12)
        self.snap("v56_21_missing_art_tier0_day_en")
        self.lib.curator_qa_goto(SCR_DETAILS, nocov_tier0, 1, 0)
        self.step(12)
        self.snap("v56_22_missing_art_tier0_history")
        self.check(
            "R2. Missing artwork & enrich_tier==0 honest fallback (zero crash)",
            self.lib.curator_qa_screen() == SCR_DETAILS,
        )

        # R3. Theme & Large Text matrix fixtures (Day, Night, HC, Large Text)
        self.lib.curator_qa_set_prefs(0, 1, 0, 0, 0)  # Day, PT-BR
        self.lib.curator_qa_goto(SCR_HOME, 0, 0, 0)
        self.snap("v56_23_home_day_pt")
        self.lib.curator_qa_set_prefs(1, 0, 1, 1, 0)  # HC, EN, Large Text
        self.lib.curator_qa_goto(SCR_LIBRARY, 0, 4, 0)
        self.snap("v56_24_shelf_hc_large_en")
        hc_shelf_bg = rgb565_pixel(self.s.last_rgb565, 2, 42)
        self.check(
            "R3. Day/Night/High-Contrast/Large-Text rendering (HC canvas == #000000)",
            hc_shelf_bg == 0,
            f"hc_shelf_bg={hc_shelf_bg:#06x}",
        )

        # R4. picoarch launch/return contract & unavailable game safety
        self.lib.curator_qa_set_prefs(1, 1, 0, 0, 0)
        stub_core = self.sd_root / "cubegm" / "cores" / "snes9x2005_plus_libretro.so"
        stub_core.write_bytes(b"stub")
        stub_rom = self.sd_root / "roms" / "snes" / "Chrono Trigger (USA) (PT-BR).zip"
        stub_rom.write_bytes(b"PK\x05\x06" + b"\x00" * 18)

        # Missing ROM (contra without stub ROM) MUST NOT launch or write frogui_launch.txt
        self.lib.curator_qa_goto(SCR_DETAILS, contra_gi, 0, 0)
        self.step(8)
        self.press(BTN_A)  # Attempt launch with missing ROM -> error modal 3, NO launch file!
        bad_launch = self.s.read_launch_request()
        self.press(BTN_B)  # Dismiss error modal

        # Available ROM + core -> valid launch request + recent.txt + user_status.tsv + clean return
        self.lib.curator_qa_goto(SCR_DETAILS, ct_gi, 0, 0)
        self.step(8)
        self.press(BTN_A)
        good_launch = self.s.read_launch_request()
        recent_txt = (self.sd_root / "frogui" / "recent.txt").read_text("utf-8") if (self.sd_root / "frogui" / "recent.txt").exists() else ""
        ust_after_launch = (self.curator_dir() / "user_status.tsv").read_text("utf-8") if (self.curator_dir() / "user_status.tsv").exists() else ""
        self.s.reset()
        self.step(12)
        returned_home = (self.lib.curator_qa_screen() == SCR_HOME)

        # Simulated unavailable game (C3F_AVAIL == 0 in CDB3 copy): pressing A on Details does NOT launch!
        cdb_copy = self.curator_dir() / "curator_store.cdb3"
        src_cdb = Path(cdb_copy.resolve())
        unavail_ok = self._verify_unavailable_game_never_launches(src_cdb, ct_gi)

        self.check(
            "R4. picoarch launch/return contract & unavailable game safety",
            bad_launch is None
            and good_launch is not None
            and good_launch.get("system_id") == "snes"
            and "Chrono Trigger" in recent_txt
            and "snes_chrono_trigger\t" in ust_after_launch
            and returned_home
            and unavail_ok,
            f"launch_sys={good_launch.get('system_id') if good_launch else None}, unavail_safe={unavail_ok}",
        )

        # R5. User-data survival across simulated CDB3 generation bump + legacy ID migration + favorites.txt seeding
        mig_ok, mig_detail = self._verify_cdb3_generation_bump_and_migration(src_cdb)
        self.check("R5. User-data survival across CDB3 generation bump & legacy ID migration", mig_ok, mig_detail)

        # Memory & Zero Render I/O Check
        m_final = self.mem("06_final_post_migration")
        peak_own = max(m["own_total_bytes"] for m in self.mem_log)
        peak_cov = max(m["covers_bytes"] for m in self.mem_log)
        peak_csp = max(m.get("csp_bytes", 0) for m in self.mem_log)
        max_png  = max(m["png_fallbacks"] for m in self.mem_log)
        in_render_now = self.lib.curator_qa_in_render()

        print("\n=== MEMORY & ASSET BUDGET SUMMARY ===")
        for m in self.mem_log:
            print(
                f"  {m['stage']:34s} | own={m['own_total_bytes']/1048576:.2f} MiB "
                f"| cov={m['covers_bytes']//1024:4d} KB | csp={m.get('csp_bytes',0)//1024:2d} KB "
                f"| png={m['png_fallbacks']}"
            )
        self.check(
            "R6. Memory budgets (<10 MiB total, <=1536 KB covers, <=64 KB CSP1, 0 PNG fallbacks)",
            peak_own < 10 * 1024 * 1024
            and peak_cov <= 1536 * 1024
            and peak_csp <= 65536
            and max_png == 0
            and in_render_now == 0,
            f"own={peak_own/1048576:.2f}MiB, cov={peak_cov//1024}KB, csp={peak_csp//1024}KB, png={max_png}",
        )

        # R7. Lazy secrets_pack.bin (> 44 KiB, full_resident == 0) preserves sv.platform string
        lazy_ok, lazy_detail = self._verify_lazy_secrets_pack_gt44k()
        self.check("R7. Lazy secrets_pack.bin (>44 KiB) preserves platform string", lazy_ok, lazy_detail)

        # R8. Track 1 validator & press-review extraction regressions (disambiguation, non-game, scores)
        t1_ok, t1_detail = self._verify_track1_validator_regressions()
        self.check("R8. Track 1 disambiguation, non-game filter, & press-score regressions", t1_ok, t1_detail)

        report = {
            "passed": sum(1 for _, ok, _ in self.results if ok),
            "total": len(self.results),
            "results": [{"name": n, "passed": ok, "detail": d} for n, ok, d in self.results],
            "peak_own_bytes": peak_own,
            "peak_covers_bytes": peak_cov,
            "peak_csp_bytes": peak_csp,
            "png_fallbacks": max_png,
            "stages": self.mem_log,
        }
        (self.out_dir / "v56_features_report.json").write_text(json.dumps(report, indent=2))
        self.s.close()

        fails = [r for r in self.results if not r[1]]
        if fails:
            print(f"\nV5.6 FEATURE SUITE FAILED: {len(fails)}/{len(self.results)} failures")
            return 1
        print(f"\nALL {len(self.results)}/{len(self.results)} V5.6 FEATURE CHECKS PASSED!")
        return 0

    def _verify_invalid_clock_epochs(self) -> tuple[bool, str]:
        """Run isolated subprocess with interposed time()=1000 (<2024) and assert earned_epoch==0 & updated_epoch==0."""
        with tempfile.TemporaryDirectory(prefix="v56_clk_") as td:
            td_p = Path(td)
            c_src = td_p / "faketime.c"
            dylib = td_p / "libfaketime.dylib"
            c_src.write_text(
                "#include <time.h>\n"
                "typedef struct { const void *rep; const void *ori; } interpose_t;\n"
                "time_t fake_time(time_t *t) { if (t) *t = 1000; return 1000; }\n"
                "__attribute__((used)) static const interpose_t interposers[] "
                "__attribute__((section(\"__DATA,__interpose\"))) = {\n"
                "  { (const void *)fake_time, (const void *)time }\n"
                "};\n"
            )
            subprocess.run(["clang", "-shared", "-o", str(dylib), str(c_src)], check=True)
            clk_sd = td_p / "sd"
            build_isolated_sd_overlay(self.sd_root, clk_sd)
            # Clear user state files so stamps & journey steps are freshly earned under the invalid clock
            for fn in ("user_passport.tsv", "user_journeys.tsv", "user_status.tsv", "playtime.tsv"):
                (clk_sd / "frogui" / "curator" / fn).unlink(missing_ok=True)
            (clk_sd / "frogui" / "recent.txt").unlink(missing_ok=True)
            script = (
                "import sys; sys.path.insert(0, %r)\n"
                "from emulator import RealFrogUISession\n"
                "s = RealFrogUISession(%r)\n"
                "def press(btn, n=1):\n"
                "  for _ in range(n):\n"
                "    s.btn_mask = 1 << btn\n"
                "    s.step_packet()\n"
                "    s.btn_mask = 0\n"
                "    for _ in range(4): s.step_packet()\n"
                "ct = s.lib.curator_qa_find_game(b'snes_chrono_trigger')\n"
                "s.lib.curator_qa_goto(4, ct, 5, 0)\n"  # SCR_DETAILS More tab
                "for _ in range(6): s.step_packet()\n"
                "press(5, 2)\n"  # DOWN -> zone 2 -> zone 3 (scroll=0)
                "press(5, 4)\n"  # Row 4 = Personal Status
                "press(6, 1)\n"  # LEFT -> Finished (earns con_snes & era_90s!)
                "s.lib.curator_qa_open_modal(4)\n"     # Opens Passport & reconciles/saves user_passport.tsv
                "for _ in range(6): s.step_packet()\n"
                "s.lib.curator_qa_goto(5, 0, 2, 0)\n"  # SCR_MUSEUM Percursos
                "for _ in range(6): s.step_packet()\n"
                "press(1, 2)\n"  # Y, Y -> Guided Journeys
                "press(8, 1)\n"  # A -> Journey 0
                "press(1, 1)\n"  # Y -> inspect stop 0 (writes user_journeys.tsv)
                "s.close()\n"
            ) % (str(ROOT), str(clk_sd))
            env = dict(os.environ, DYLD_INSERT_LIBRARIES=str(dylib))
            self.s.close()
            try:
                subprocess.run([sys.executable, "-c", script], env=env, check=True)
                p_txt = (clk_sd / "frogui" / "curator" / "user_passport.tsv").read_text("utf-8")
                j_txt = (clk_sd / "frogui" / "curator" / "user_journeys.tsv").read_text("utf-8")
                p_epochs = [int(ln.split("\t")[1]) for ln in p_txt.splitlines() if ln and not ln.startswith("#")]
                j_epochs = [int(ln.split("\t")[3]) for ln in j_txt.splitlines() if ln and not ln.startswith("#")]
                ok = bool(p_epochs) and all(e == 0 for e in p_epochs) and bool(j_epochs) and all(e == 0 for e in j_epochs)
                detail = f"passport_epochs={p_epochs[:3]}, journey_epochs={j_epochs}"
            finally:
                self.s = RealFrogUISession(str(self.sd_root))
                self._bind_lib(self.s.lib)
                self.step(10)
            return ok, detail

    def _verify_unavailable_game_never_launches(self, src_cdb: Path, ct_gi: int) -> bool:
        with tempfile.TemporaryDirectory(prefix="v56_unavail_") as td:
            usd = Path(td) / "sd"
            build_isolated_sd_overlay(self.sd_root, usd)
            cdb_dst = usd / "frogui" / "curator" / "curator_store.cdb3"
            if cdb_dst.is_symlink() or cdb_dst.exists():
                cdb_dst.unlink()
            shutil.copy2(src_cdb, cdb_dst)
            patch_cdb3_mark_unavailable(cdb_dst, ct_gi)
            self.s.close()
            try:
                us = RealFrogUISession(str(usd))
                us.lib.curator_qa_goto(SCR_DETAILS, ct_gi, 0, 0)
                for _ in range(8):
                    us.step_packet()
                us.btn_mask = 1 << BTN_A
                for _ in range(3):
                    us.step_packet()
                us.btn_mask = 0
                for _ in range(8):
                    us.step_packet()
                req = us.read_launch_request()
                us.close()
                return (req is None)
            finally:
                self.s = RealFrogUISession(str(self.sd_root))
                self._bind_lib(self.s.lib)
                self.step(10)

    def _verify_cdb3_generation_bump_and_migration(self, src_cdb: Path) -> tuple[bool, str]:
        with tempfile.TemporaryDirectory(prefix="v56_mig_") as td:
            msd = Path(td) / "sd"
            build_isolated_sd_overlay(self.sd_root, msd)
            cdir = msd / "frogui" / "curator"

            # Seed legacy IDs (from id_migration.json) & all user files before generation bump
            (msd / "frogui" / "favorites.txt").write_text(
                "Super Metroid|/mnt/sdcard/roms/snes/Super Metroid (USA).zip\n"
            )
            (cdir / "user_status.tsv").write_text(
                "id\tfavorite\tstatus\tprefer_orig\trecent_rank\tplaytime_sec\n"
                "md_3_ninjas_kick_back\t1\t2\t0\t3\t420\n"
            )
            (cdir / "user_shelves.tsv").write_text(
                "gb_the_legend_of_zelda_link_s_awakening\t0\t1\n"
            )
            (cdir / "journal.tsv").write_text(
                "id\tstars\tcompleted\tnote\n"
                "SMS_wonder_boy_in_monster_land\t5\t1\tLegacy migrated note\n"
            )
            (cdir / "user_journeys.tsv").write_text(
                "#v1\n"
                "jrn_brasil_tectoy\tsms_alex_kidd\t1\t0\n"
            )
            (cdir / "user_reading.tsv").write_text(
                "#v1\n"
                "ex_locadoras_brasil\t180\t35\t0\n"
            )
            (cdir / "user_passport.tsv").write_text(
                "#v1\n"
                "con_snes\t0\n"
            )

            # Bump CDB3 generation +1 with valid header CRC32
            old_gen, new_gen = patch_cdb3_bump_generation(src_cdb, cdir / "curator_store.cdb3")

            self.s.close()
            try:
                ms = RealFrogUISession(str(msd))
                self._bind_lib(ms.lib)
                for _ in range(10):
                    ms.step_packet()

                # Trigger saves in C via UI actions (toggle favorite on a new game, pin on shelf, save note, advance journey)
                # First open Virtual Shelf -> verify migrated gb_zelda_links_awakening is present!
                ms.lib.curator_qa_goto(SCR_LIBRARY, 0, 4, 0)
                for _ in range(8):
                    ms.step_packet()
                shelf_cnt = ms.lib.curator_qa_list_count()

                # Open Favorites -> verify seeded snes_super_metroid + migrated sega_3_ninjas_kick_back!
                ms.lib.curator_qa_goto(SCR_LIBRARY, 0, 1, 0)
                for _ in range(8):
                    ms.step_packet()
                fav_cnt = ms.lib.curator_qa_list_count()

                # Force user_status, user_shelves, journal, user_journeys, user_reading, user_passport saves
                ms.lib.curator_qa_goto(SCR_DETAILS, ms.lib.curator_qa_find_game(b"snes_chrono_trigger"), 5, 0)
                for _ in range(6):
                    ms.step_packet()
                # Toggle favorite -> saves user_status.tsv
                ms.btn_mask = 1 << BTN_L2  # Toggle shelf -> saves user_shelves.tsv
                for _ in range(3):
                    ms.step_packet()
                ms.btn_mask = 0
                for _ in range(5):
                    ms.step_packet()

                # Open Note Editor on sms_wonder_boy (row 8 of More) & save -> rewrites journal.tsv with migrated canonical ID
                wb_gi = ms.lib.curator_qa_find_game(b"sms_wonder_boy")
                ms.lib.curator_qa_goto(SCR_DETAILS, wb_gi, 5, 0)
                for _ in range(6):
                    ms.step_packet()
                for btn in [BTN_DOWN, BTN_DOWN] + [BTN_DOWN] * 8 + [BTN_A, BTN_START]:
                    ms.btn_mask = 1 << btn
                    ms.step_packet()
                    ms.btn_mask = 0
                    for _ in range(3):
                        ms.step_packet()

                # Open Passport modal -> reconciles & preserves con_snes
                ms.lib.curator_qa_open_modal(4)
                for _ in range(6):
                    ms.step_packet()
                ms.close()

                fav_txt = (msd / "frogui" / "favorites.txt").read_text("utf-8")
                jrn_out = (cdir / "journal.tsv").read_text("utf-8")
                uj_out  = (cdir / "user_journeys.tsv").read_text("utf-8")
                ur_out  = (cdir / "user_reading.tsv").read_text("utf-8")
                up_out  = (cdir / "user_passport.tsv").read_text("utf-8")
                us_out  = (cdir / "user_shelves.tsv").read_text("utf-8")
                ok = (
                    shelf_cnt >= 1
                    and fav_cnt >= 2
                    and "Super Metroid" in fav_txt
                    and "sms_wonder_boy\t5\t1\tLegacy migrated note" in jrn_out
                    and "gb_zelda_links_awakening\t0\t1" in us_out
                    and "jrn_brasil_tectoy\tsms_alex_kidd\t1\t0" in uj_out
                    and "ex_locadoras_brasil\t180\t35\t0" in ur_out
                    and "con_snes\t" in up_out
                )
                detail = f"gen={old_gen}->{new_gen}, fav_cnt={fav_cnt}, shelf_cnt={shelf_cnt}"
                return ok, detail
            finally:
                self.s = RealFrogUISession(str(self.sd_root))
                self._bind_lib(self.s.lib)
                self.step(10)

    def _verify_lazy_secrets_pack_gt44k(self) -> tuple[bool, str]:
        """Generate >44 KiB CSP1 secrets_pack.bin (full_resident==0) and verify sv.platform renders."""
        from pipeline.curator_store_v3 import compile_secrets_pack

        def _make_pack(contra_platform: str) -> bytes:
            entries = [
                {
                    "game_id": "nes_contra",
                    "tag": "VERIFIED_CODE",
                    "platform": contra_platform,
                    "revision": "Rev-A",
                    "source_url": "https://tcrf.net/Contra",
                    "text_en": "Konami code grants 30 lives.",
                    "text_pt": "Codigo Konami concede 30 vidas.",
                }
            ]
            for i in range(180):
                entries.append({
                    "game_id": f"zz_pad_{i:03d}",
                    "tag": "VERIFIED_FACT",
                    "platform": "Nintendo (NES)",
                    "revision": "Pad",
                    "source_url": "https://tcrf.net/Pad",
                    "text_en": f"Padding historical trivia entry {i:03d}: " + ("Z" * 240),
                    "text_pt": "",
                })
            valid_ids = {e["game_id"] for e in entries}
            blob, _ = compile_secrets_pack(entries, valid_ids)
            return blob

        blob_with = _make_pack("Nintendo (NES)")
        blob_empty = _make_pack("")

        def _render_secrets_drawer(blob: bytes) -> tuple[bytes, int]:
            with tempfile.TemporaryDirectory(prefix="v56_lazysec_") as td:
                lsd = Path(td) / "sd"
                build_isolated_sd_overlay(self.sd_root, lsd)
                sec_dst = lsd / "frogui" / "curator" / "secrets_pack.bin"
                if sec_dst.is_symlink() or sec_dst.exists():
                    sec_dst.unlink()
                sec_dst.write_bytes(blob)

                ls = RealFrogUISession(str(lsd))
                try:
                    self._bind_lib(ls.lib)
                    ls.lib.curator_qa_set_prefs(1, 0, 0, 0, 0)  # Night, EN
                    gi = ls.lib.curator_qa_find_game(b"nes_contra")
                    ls.lib.curator_qa_goto(SCR_DETAILS, gi, 5, 0)  # More tab -> row 9 = DET_MORE_SECRETS
                    for _ in range(10):
                        ls.step_packet()
                    for btn in [BTN_DOWN, BTN_DOWN] + [BTN_DOWN] * 9 + [BTN_A]:
                        ls.btn_mask = 1 << btn
                        ls.step_packet()
                        ls.btn_mask = 0
                        for _ in range(4):
                            ls.step_packet()
                    mbuf = ctypes.create_string_buffer(2048)
                    ls.lib.curator_qa_mem_report(mbuf, 2048)
                    csp_bytes = int(json.loads(mbuf.value.decode("utf-8")).get("csp_bytes", 0))
                    fb = ls.last_rgb565
                    return fb, csp_bytes
                finally:
                    ls.close()

        self.s.close()
        try:
            fb_with, csp_with = _render_secrets_drawer(blob_with)
            fb_empty, csp_empty = _render_secrets_drawer(blob_empty)
            diff = rgb565_region_diff(fb_with, fb_empty, 40, 60, 600, 440)
            ok = (
                len(blob_with) > 45056
                and len(blob_empty) > 45056
                and csp_with < len(blob_with)
                and csp_empty < len(blob_empty)
                and diff > 100
            )
            detail = (
                f"pack_len={len(blob_with)}B (>45056), csp_bytes=({csp_with},{csp_empty}), "
                f"drawer_diff={diff}"
            )
            return ok, detail
        finally:
            self.s = RealFrogUISession(str(self.sd_root))
            self._bind_lib(self.s.lib)
            self.step(10)

    def _verify_track1_validator_regressions(self) -> tuple[bool, str]:
        """Verify disambiguation, film/non-game lead, partial-score & platform-exclusion guards."""
        tools_dir = str(ROOT / "tools")
        if tools_dir not in sys.path:
            sys.path.insert(0, tools_dir)
        from validate_harvest import title_matches_article, is_video_game_article
        from enrich_library_v56 import extract_press_reviews_v56

        c_disambig = (title_matches_article("Asterix", "Asterix (disambiguation)") is False)
        c_film = (
            is_video_game_article(
                "Days of Thunder is a 1990 American sports action drama film starring Tom Cruise.",
                "Days of Thunder",
            )
            is False
        )
        revs_score = extract_press_reviews_v56(
            "Its review scores included 8/10 from GameSpot, 82/100 from GameSpy.",
            "https://en.wikipedia.org/wiki/Example",
            "snes",
            1995,
            "Example Game",
        )
        scores_extracted = [r["score"] for r in revs_score]
        c_no_partial = ("2/10" not in scores_extracted) and ("8/10" in scores_extracted)

        revs_except = extract_press_reviews_v56(
            "GameSpot awarded 8/10 across all console versions except the Game Boy Advance version.",
            "https://en.wikipedia.org/wiki/Example",
            "gba",
            2002,
            "Example Game",
        )
        c_no_except_gba = (len(revs_except) == 0)

        ok = c_disambig and c_film and c_no_partial and c_no_except_gba
        detail = (
            f"disambig={c_disambig}, non_game_film={c_film}, "
            f"scores={scores_extracted}, gba_except_empty={c_no_except_gba}"
        )
        return ok, detail


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--sd", default=DEFAULT_SD)
    ap.add_argument("--out", default=DEFAULT_OUT)
    args = ap.parse_args()

    real_sd = Path(args.sd).resolve()
    if not real_sd.is_dir():
        print(f"ERROR: SD path does not exist: {real_sd}", file=sys.stderr)
        return 2

    temp_sd = Path(tempfile.mkdtemp(prefix="curator_v56_test_sd_"))
    try:
        build_isolated_sd_overlay(real_sd, temp_sd)
        return V56FeatureHarness(temp_sd, Path(args.out)).run_all()
    finally:
        # Restore /tmp/r36hd_sd symlink back to the real SD and clean temp overlay
        try:
            if SD_SYMLINK.is_symlink() or SD_SYMLINK.exists():
                SD_SYMLINK.unlink()
            SD_SYMLINK.symlink_to(real_sd)
        except Exception:
            pass
        shutil.rmtree(temp_sd, ignore_errors=True)


if __name__ == "__main__":
    raise SystemExit(main())
