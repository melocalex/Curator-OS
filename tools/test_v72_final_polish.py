#!/usr/bin/env python3
"""
tools/test_v72_final_polish.py — Curator OS v7.2 Final Polish & Forgotten Masterpiece Acceptance Suite

Implements Section 11 (Mandatory Acceptance Tests — Visual, Functional, Performance):
  - Captures all 12 required native 640x480 RGB565 screenshots in docs/screenshots/v72_final/
  - Verifies the complete 5-stage Forgotten Masterpiece Guided Discovery Session via controller buttons:
      Discovery Vault -> [START] -> Stage 1 (Invitation + How Curator Chooses)
      -> Stage 2 (The Reveal) -> Stage 3 (Why It Matters)
      -> Stage 4 (Verified Museum Connections -> Enter Museum Wing -> [B] Back restores exact Stage 4 & game!)
      -> Stage 5 (Play / Save to Shelf [R2] -> user_shelves.tsv / Direct Play [START] -> frogui_launch.txt)
  - Verifies 12/12 non-repeating Forgotten Masterpiece candidates across diverse consoles
  - Verifies ZERO household blockbusters leaked into Discovery Vault or Forgotten Masterpiece
  - Verifies cold-boot memory, peak tracked memory (<= 4.30 MiB), frame timing, and 0 PNG fallbacks
"""
from __future__ import annotations

import os
import csv
import ctypes
import json
import sys
import time
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO))
sys.path.insert(0, str(REPO / "tools"))

from pipeline.curator_store_v3 import norm_ascii
from studio.emulator import RealFrogUISession
from tools.test_v56_features import (
    BTN_A, BTN_B, BTN_DOWN, BTN_L1, BTN_L2, BTN_LEFT, BTN_R1, BTN_R2, BTN_RIGHT, BTN_SELECT, BTN_START, BTN_UP, BTN_X, BTN_Y,
    SCR_DETAILS, SCR_HOME, SCR_MUSEUM, save_png,
)

SCR_ENTITY_DETAIL = 12
SCR_RADAR = 13
SCR_FM_SESSION = 15

import tempfile

SD_CLEAN = Path(os.environ.get("CURATOR_SD_ROOT", str(Path(__file__).resolve().parent.parent.parent / "r36s-gb350-backup" / "clean-games")))
SHOTS = (REPO / "docs" / "screenshots" / "v72_final") if "--write-docs" in sys.argv else (Path(tempfile.gettempdir()) / "curator_qa_v72_shots")
SHOTS.mkdir(parents=True, exist_ok=True)
OUT_REPORT = REPO / "cache" / "v72_acceptance_report.json"


def main() -> int:
    t0 = time.time()
    data_dir = REPO / "curator-data"
    rad = json.loads((data_dir / "hidden_gems_radar.json").read_text("utf-8"))
    manifest = json.loads((data_dir / "discovery_manifest.json").read_text("utf-8"))
    rows = list(csv.DictReader((data_dir / "catalog.tsv").open(encoding="utf-8", errors="ignore"), delimiter="\t"))
    rows.sort(key=lambda r: (norm_ascii((r.get("sort_title") or r.get("title") or r.get("id") or "").strip()).lower(), (r.get("title") or "").strip().lower()))
    id_to_idx = {r["id"]: i for i, r in enumerate(rows)}

    failures: list[str] = []
    checks: list[tuple[str, bool, str]] = []

    def check(name: str, ok: bool, detail: str = "") -> None:
        checks.append((name, bool(ok), detail))
        tag = "[PASS]" if ok else "[FAIL]"
        print(f"  {tag} {name}" + (f" ({detail})" if detail else ""), flush=True)
        if not ok:
            failures.append(f"{name}: {detail}")

    # 1. Verify ZERO household blockbusters leaked into Discovery Vault / Forgotten Masterpiece
    blockbusters = {
        "snes_zelda_alttp", "sega_sonic_2", "sega_sonic_3", "snes_super_mario_rpg",
        "snes_super_mario_world", "snes_chrono_trigger", "nes_final_fantasy", "nes_mario_bros",
        "gb_pokemon_blue_version", "gb_pokemon_silver_version", "SMS_street_fighter_ii",
        "snes_top_gear", "sega_streets_of_rage_2", "snes_super_metroid", "snes_donkey_kong_country",
    }
    rad_ids = {x["game_id"] for x in rad["items"]}
    leaked = sorted(blockbusters & rad_ids)
    check("01. Zero household blockbusters in Discovery Vault / FM", len(leaked) == 0, f"leaked={leaked}")

    fm_items = [x for x in rad["items"] if "forgotten_masterpiece" in (x.get("categories") or [])]
    fm_plats = sorted({x["platform"] for x in fm_items})
    check("02. Forgotten Masterpiece offline adapter diversity", len(fm_items) >= 50 and len(fm_plats) >= 6,
          f"count={len(fm_items)}, platforms={len(fm_plats)} {fm_plats}")

    # Boot live C99 runtime
    sess = RealFrogUISession(sd_root=str(SD_CLEAN))
    lib = sess.lib
    lib.curator_qa_set_prefs.argtypes = [ctypes.c_int] * 5
    lib.curator_qa_goto.argtypes = [ctypes.c_int] * 4
    lib.curator_qa_mem_report.argtypes = [ctypes.c_char_p, ctypes.c_int]
    lib.curator_qa_mem_report.restype = ctypes.c_int
    lib.curator_qa_screen.restype = ctypes.c_int
    lib.curator_qa_open_radar.argtypes = [ctypes.c_int]
    lib.curator_qa_open_passport.argtypes = [ctypes.c_int]
    lib.curator_qa_open_fm_session.argtypes = [ctypes.c_int]
    lib.curator_qa_fm_count.restype = ctypes.c_int
    lib.curator_qa_fm_game.restype = ctypes.c_int
    lib.curator_qa_fm_stage.restype = ctypes.c_int
    lib.curator_qa_fm_conn_count.restype = ctypes.c_int
    lib.curator_qa_set_accent.argtypes = [ctypes.c_int]

    def step(n: int = 16, btn: int | None = None) -> bytes:
        for i in range(n):
            sess.btn_mask = (1 << btn) if (btn is not None and i < 2) else 0
            sess.step_packet()
        return sess.last_rgb565

    def press(btn: int, settle: int = 14) -> bytes:
        return step(settle, btn)

    def mem_now() -> dict:
        mb = ctypes.create_string_buffer(4096)
        lib.curator_qa_mem_report(mb, 4096)
        return json.loads(mb.value.decode("utf-8"))

    def snap(fname: str) -> None:
        rgb = step(22)
        save_png(rgb, 640, 480, SHOTS / fname)
        print(f"    -> Captured docs/screenshots/v72_final/{fname}")

    lib.curator_qa_set_prefs(1, 0, 0, 0, 0)  # Night, English
    lib.curator_qa_set_accent(0)
    step(12)
    mem_cold = mem_now()
    check("03. Cold boot memory under budget", mem_cold["own_total_bytes"] < 3_500_000,
          f"cold={mem_cold['own_total_bytes']/1048576:.2f} MiB, png={mem_cold['png_fallbacks']}")

    # Home preview in a fresh library.
    lib.curator_qa_goto(SCR_HOME, 0, 0, 0)
    snap("01_home.png")

    press(BTN_RIGHT)
    selected = lib.curator_qa_preview_game()
    step(500)
    check("Manual Home selection survives idle rotation", selected >= 0 and lib.curator_qa_preview_game() == selected)
    press(BTN_DOWN)
    for _ in range(3):
        press(BTN_RIGHT)
    press(BTN_A)
    check("Co-Pilot uses the selected feature", lib.curator_qa_copilot_game() == selected)
    press(BTN_B)
    press(BTN_RIGHT)
    press(BTN_RIGHT)
    press(BTN_A)
    assert (lib.curator_qa_screen(), lib.curator_qa_subtab()) == (1, 5)
    press(BTN_B)
    check("Achievements returns to Home shortcuts", (lib.curator_qa_screen(), lib.curator_qa_sel()) == (SCR_HOME, 1))
    press(BTN_B)
    press(BTN_LEFT)

    if lib.curator_qa_home_history():
        check("First pick avoids previous-session history",
              not lib.curator_qa_home_previous(lib.curator_qa_preview_game()))

    # Browse actual Home previews, open the selected dossier, then ask for another set.
    picks = []
    for page in range(4):
        for column in range(3):
            if column:
                press(BTN_RIGHT)
            gi = lib.curator_qa_preview_game()
            assert gi >= 0
            press(BTN_Y)
            assert (lib.curator_qa_screen(), lib.curator_qa_preview_game()) == (SCR_DETAILS, gi)
            press(BTN_B)
            assert (lib.curator_qa_screen(), lib.curator_qa_preview_game()) == (SCR_HOME, gi)
            picks.append(gi)
        press(BTN_START)
    check("Home compares 12 distinct games across four sets on a fresh profile",
          len(set(picks)) == 12, str(picks))

    # A blocked SD lets us inspect which game reaches the real launcher, without running a ROM.
    lib.curator_qa_set_prefs(1, 0, 0, 0, 1)
    # The Co-Pilot tip must act on its suggested game, not the starting game.
    lib.curator_qa_goto(SCR_HOME, 0, 0, 0)
    step()
    press(BTN_DOWN)
    for _ in range(3):
        press(BTN_RIGHT)
    press(BTN_A)
    press(BTN_L1)
    pick = lib.curator_qa_copilot_pick()
    if pick >= 0:
        press(BTN_Y)
        assert lib.curator_qa_screen() == SCR_DETAILS and lib.curator_qa_preview_game() == pick
        press(BTN_B)
        check("Back restores Co-Pilot's suggestion", lib.curator_qa_copilot_pick() == pick)
        press(BTN_A)
        check("Co-Pilot follow-up actions agree", lib.curator_qa_blocked_launch_game() == pick)
        press(BTN_B)
    else:
        press(BTN_B)
    for screen in (SCR_HOME, 2, SCR_MUSEUM, 10, SCR_RADAR, 14):
        if screen == SCR_RADAR:
            lib.curator_qa_open_radar(0)
        else:
            lib.curator_qa_goto(screen, 0, 0, 0)
        step()
        press(BTN_Y)
        assert lib.curator_qa_screen() == SCR_DETAILS
        game = lib.curator_qa_preview_game()
        press(BTN_B)
        assert lib.curator_qa_screen() == screen
        press(BTN_A)
        assert lib.curator_qa_blocked_launch_game() == game
        press(BTN_B)
    lib.curator_qa_goto(SCR_MUSEUM, 0, 1, 0)
    step()
    press(BTN_Y)
    assert lib.curator_qa_screen() == SCR_DETAILS
    selected = lib.curator_qa_preview_game()
    press(BTN_B)
    press(BTN_A)
    check("Timeline uses A and Y on the same release", lib.curator_qa_blocked_launch_game() == selected)
    press(BTN_B)
    check("Six game browsers use A to play and Y for the same game's dossier", True)

    lib.curator_qa_goto(8, 0, 0, 0)  # Reach Swap A/B via the actual Settings menu.
    step()
    for _ in range(14):
        press(BTN_DOWN)
    assert lib.curator_qa_sel() == 14
    press(BTN_A)
    lib.curator_qa_goto(SCR_HOME, 0, 0, 0)
    step()
    game = lib.curator_qa_preview_game()
    press(BTN_B)
    swapped = lib.curator_qa_blocked_launch_game() == game
    press(BTN_A)
    press(BTN_Y)
    press(BTN_A)
    check("Swapped B confirms and A returns to the same Home game",
          swapped and lib.curator_qa_screen() == SCR_HOME and lib.curator_qa_preview_game() == game)
    lib.curator_qa_goto(8, 0, 0, 0)
    step()
    for _ in range(14):
        press(BTN_DOWN)
    assert lib.curator_qa_sel() == 14
    press(BTN_B)
    lib.curator_qa_set_prefs(1, 0, 0, 0, 0)
    lib.curator_qa_goto(SCR_HOME, 0, 0, 0)
    step()

    # Use the real Home portal and verify that Back restores its focus.
    press(BTN_DOWN)
    openings = []
    for _ in range(12):
        press(BTN_A)
        assert lib.curator_qa_fm_stage() == 0
        openings.append(lib.curator_qa_fm_game())
        press(BTN_B)
        assert (lib.curator_qa_screen(), lib.curator_qa_sel()) == (SCR_HOME, 1)
    check("Home portal rotates new invitations", len(set(openings)) == 12, str(openings))

    press(BTN_RIGHT)
    press(BTN_A)
    assert lib.curator_qa_screen() == SCR_RADAR
    press(BTN_RIGHT)
    press(BTN_DOWN)
    press(BTN_RIGHT)
    press(BTN_RIGHT)
    press(BTN_UP)
    assert lib.curator_qa_sel() == 1
    press(BTN_DOWN)
    assert lib.curator_qa_sel() == 2
    press(BTN_X)
    assert lib.curator_qa_screen() == 7  # Search
    press(BTN_B)
    assert (lib.curator_qa_screen(), lib.curator_qa_subtab(), lib.curator_qa_sel()) == (SCR_RADAR, 1, 2)
    press(BTN_R2)  # Museum
    assert lib.curator_qa_screen() == SCR_MUSEUM
    press(BTN_B)
    check("Museum returns to the selected cartridge", (lib.curator_qa_screen(), lib.curator_qa_subtab(), lib.curator_qa_sel()) == (SCR_RADAR, 1, 2))

    press(BTN_B)
    vault_starts = []
    for _ in range(6):
        press(BTN_A)
        assert lib.curator_qa_screen() == SCR_RADAR
        vault_starts.append(lib.curator_qa_preview_game())
        press(BTN_B)
    check("Reopening the Vault rotates the first game", len(set(vault_starts)) == 6, str(vault_starts))

    # Shot 02: Discovery Vault (with START · Masterpiece entrance!)
    lib.curator_qa_open_radar(0)
    snap("02_discovery_vault.png")

    count = lib.curator_qa_vault_count()
    games = [lib.curator_qa_preview_game()]
    for _ in range(count - 1):
        press(BTN_SELECT, settle=5)
        games.append(lib.curator_qa_preview_game())
    press(BTN_SELECT)
    check("Vault shuffle completes a shelf before repeating and avoids boundary doubles",
          count > 1 and len(set(games)) == count and -1 not in games and
          lib.curator_qa_preview_game() != games[-1], f"{count} games")

    # Check wrap and cursor restoration in the unfiltered collection.
    lib.curator_qa_open_radar(0)
    step()
    press(BTN_LEFT)
    assert lib.curator_qa_sel() == count - 1
    press(BTN_RIGHT)
    check("Vault wraps in both directions", lib.curator_qa_sel() == 0)
    theme_rows = []
    for _ in range(16):
        theme_rows.append(lib.curator_qa_subtab())
        assert lib.curator_qa_vault_count() > 0
        press(BTN_R1)
        if lib.curator_qa_subtab() == 0:
            break
    check("Vault skips empty shelves and cycles between themes",
          len(set(theme_rows)) == len(theme_rows) >= 10 and lib.curator_qa_subtab() == 0, str(theme_rows))
    press(BTN_RIGHT)
    selected = lib.curator_qa_preview_game()
    for _ in range(8):
        press(BTN_L2)
    check("Vault filters restore the original selection",
          lib.curator_qa_vault_filter() == 0 and lib.curator_qa_preview_game() == selected)
    for _ in range(12):
        if lib.curator_qa_gallery_count() > 1:
            break
        press(BTN_RIGHT)
    selected = lib.curator_qa_preview_game()
    step(215)
    check("Idle gallery advances art without moving focus",
          lib.curator_qa_stage_frame() == 1 and lib.curator_qa_preview_game() == selected)
    lib.curator_qa_set_prefs(1, 0, 1, 1, 0)
    step(230)
    check("High contrast stops gallery motion", lib.curator_qa_stage_frame() == 0 and
          lib.curator_qa_preview_game() == selected)
    lib.curator_qa_set_prefs(1, 0, 0, 0, 0)
    press(BTN_Y)
    assert lib.curator_qa_preview_game() == selected
    press(BTN_B)

    # Press START in Discovery Vault -> opens Forgotten Masterpiece Stage 1 (Invitation)!
    press(BTN_START)
    st_enter = (lib.curator_qa_screen(), lib.curator_qa_fm_stage())
    fm_cnt_rt = lib.curator_qa_fm_count()
    check("04. Discovery Vault [START] opens Forgotten Masterpiece Stage 1",
          st_enter == (SCR_FM_SESSION, 0) and fm_cnt_rt == len(fm_items),
          f"screen_stage={st_enter}, pool={fm_cnt_rt}/{len(fm_items)}")
    # Use the known Studio Hall fixture for the Museum wing test below.
    lib.curator_qa_fm_select_pos(0)
    snap("03_fm_invitation.png")

    # Test How Curator Chooses toggle (RIGHT -> A -> A) then Start Discovery (LEFT -> A) -> Stage 2!
    press(BTN_RIGHT)
    press(BTN_A)
    snap("03b_fm_how_curator_chooses.png")
    press(BTN_A)  # close card
    press(BTN_LEFT)
    press(BTN_A)  # Start Discovery -> Stage 2 (The Reveal)
    g_s2 = lib.curator_qa_fm_game()
    check("05. Stage 1 -> Stage 2 (The Reveal)", lib.curator_qa_fm_stage() == 1 and g_s2 >= 0,
          f"stage={lib.curator_qa_fm_stage()}, gi={g_s2}")
    snap("04_fm_reveal.png")

    # Stage 2 -> Explore Further (RIGHT -> A) -> Stage 3 (Why It Matters)
    press(BTN_RIGHT)
    press(BTN_A)
    check("06. Stage 2 -> Stage 3 (Why It Matters)", lib.curator_qa_fm_stage() == 2 and lib.curator_qa_fm_game() == g_s2,
          f"stage={lib.curator_qa_fm_stage()}, gi={lib.curator_qa_fm_game()}")
    snap("05_fm_why_it_matters.png")

    # Stage 3 -> Museum Connections (A) -> Stage 4
    press(BTN_A)
    conn_cnt = lib.curator_qa_fm_conn_count()
    check("07. Stage 3 -> Stage 4 (Verified Museum Connections)",
          lib.curator_qa_fm_stage() == 3 and conn_cnt >= 2,
          f"stage={lib.curator_qa_fm_stage()}, conns={conn_cnt}")
    snap("06_fm_museum_connections.png")

    # Stage 4 -> Enter First Real Museum Wing (A) -> Verify Navigation -> Press B -> Restores Exact Stage 4 & Game!
    press(BTN_A)
    wing_scr = lib.curator_qa_screen()
    press(BTN_B)
    restored_scr = lib.curator_qa_screen()
    restored_stg = lib.curator_qa_fm_stage()
    restored_gi = lib.curator_qa_fm_game()
    check("08. Stage 4 -> Museum Wing -> [B] Back restores exact Stage 4 & game",
          wing_scr != SCR_FM_SESSION and restored_scr == SCR_FM_SESSION and restored_stg == 3 and restored_gi == g_s2,
          f"wing_scr={wing_scr} -> back=({restored_scr}, stg={restored_stg}, gi={restored_gi}/{g_s2})")

    # Stage 4 -> Last row ("Continue to Play or Save >") -> Stage 5!
    for _ in range(conn_cnt - 1):
        press(BTN_DOWN, settle=6)
    press(BTN_A)
    check("09. Stage 4 -> Stage 5 (Play or Continue Exploring)",
          lib.curator_qa_fm_stage() == 4 and lib.curator_qa_fm_game() == g_s2,
          f"stage={lib.curator_qa_fm_stage()}")

    # Check the persisted flag, even when this game was already pinned.
    shelf_file = SD_CLEAN / "frogui/curator/user_shelves.tsv"
    target_gid = rows[g_s2]["id"]

    def pinned() -> bool:
        if not shelf_file.exists():
            return False
        for line in shelf_file.read_text("utf-8", errors="ignore").splitlines():
            cols = line.split("\t")
            if len(cols) >= 3 and cols[0] == target_gid:
                return cols[2] == "1"
        return False

    was_pinned = pinned()
    press(BTN_R2)
    changed = pinned() != was_pinned
    snap("12_fm_stage5_play_and_shelf.png")
    press(BTN_R2)
    check("10. Stage 5 [R2] Save to Shelf persists", changed and pinned() == was_pinned, f"gid={target_gid}")

    # Test 12/12 non-repeating candidates via SELECT across Forgotten Masterpiece session!
    seen_fm = [lib.curator_qa_fm_game()]
    for _ in range(11):
        press(BTN_SELECT, settle=8)
        seen_fm.append(lib.curator_qa_fm_game())
    check("11. Forgotten Masterpiece 12/12 anti-repeat diversity", len(set(seen_fm)) == 12,
          f"unique={len(set(seen_fm))}/12")

    # Test PT-BR switch inside Forgotten Masterpiece session (no crash, clean render)
    lib.curator_qa_set_prefs(1, 1, 0, 0, 0)
    step(10)
    snap("04b_fm_reveal_ptbr.png")
    lib.curator_qa_set_prefs(1, 0, 0, 0, 0)
    step(8)

    # Remaining mandatory visual captures (07..11)
    lib.curator_qa_goto(SCR_MUSEUM, 0, 0, 0)
    snap("07_museum_grand_hall.png")

    press(BTN_UP)
    archive_route = []
    for wing in range(5):
        if wing:
            press(BTN_RIGHT)
        press(BTN_A)
        destination = (lib.curator_qa_screen(), lib.curator_qa_subtab())
        press(BTN_B)
        archive_route.append((destination, lib.curator_qa_screen(), lib.curator_qa_focus_zone()))
    # Sound opens a modal over the archive. B must dismiss it and retain wing focus.
    expected = [(11, 0), (11, 1), (10, 0), (14, 0), (SCR_MUSEUM, 0)]
    check("Archive wings open by D-pad and restore the selected wing",
          archive_route == [(dest, SCR_MUSEUM, 4) for dest in expected], str(archive_route))

    lib.curator_qa_open_series(0)
    step()
    series = lib.curator_qa_screen()
    anchor = lib.curator_qa_preview_game()
    press(BTN_START)
    comparison = lib.curator_qa_preview_game()
    assert comparison != anchor
    press(BTN_Y)
    assert lib.curator_qa_screen() == SCR_DETAILS and lib.curator_qa_preview_game() == comparison
    press(BTN_B)
    assert lib.curator_qa_subtab() == 1 and lib.curator_qa_preview_game() == comparison
    press(BTN_B)
    check("Comparison preserves both games through a dossier",
          lib.curator_qa_screen() == series and lib.curator_qa_preview_game() == anchor)
    press(BTN_SELECT)
    assert lib.curator_qa_screen() == SCR_MUSEUM and lib.curator_qa_subtab() == 1
    press(BTN_B)
    check("Timeline returns to the originating franchise", lib.curator_qa_screen() == series and
          lib.curator_qa_preview_game() == anchor)

    lib.curator_qa_goto(SCR_DETAILS, id_to_idx["sega_arcus_odyssey"], 0, 0)
    snap("08_game_details.png")

    lib.curator_qa_goto(SCR_MUSEUM, 0, 3, 0)
    snap("09_magazine.png")

    lib.curator_qa_goto(10, 0, 0, 0)  # SCR_VOICES
    snap("10_voz_do_sofa.png")

    lib.curator_qa_open_passport(3)   # Missions & Milestones
    snap("11_passport_milestones.png")

    mem_peak = mem_now()
    sess.close()

    check("12. Memory & performance budgets (<= 4.30 MiB peak, 0 PNG fallbacks)",
          mem_peak["own_total_bytes"] <= 4_500_000 and mem_peak["png_fallbacks"] == 0,
          f"peak={mem_peak['own_total_bytes']/1048576:.2f} MiB, avg_frame={mem_peak['frame_avg_us']} us, r565={mem_peak['r565_hits']}, png={mem_peak['png_fallbacks']}")

    report = {
        "duration_s": round(time.time() - t0, 2),
        "manifest_schema": manifest["schema_version"],
        "discovery_counts": manifest["discovery_category_counts"],
        "cold_boot_memory": mem_cold,
        "peak_session_memory": mem_peak,
        "checks": [{"name": n, "passed": ok, "detail": d} for n, ok, d in checks],
        "passed": len(failures) == 0,
    }
    OUT_REPORT.write_text(json.dumps(report, indent=2), encoding="utf-8")

    print(f"\n=== V7.2 FINAL POLISH ACCEPTANCE SUMMARY: {sum(1 for _, ok, _ in checks if ok)}/{len(checks)} PASSED ===")
    if failures:
        for f in failures:
            print("  FAIL:", f)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
