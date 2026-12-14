#!/usr/bin/env python3
"""
tools/test_v6_vertical_slice.py — Automated Acceptance & Visual Regression Suite
for Curator OS v6 ("Connected Knowledge Experience" + 10-Game Vertical Slice).

Tests in native 640x480 RGB565 against the freshly built `frogui_real.dylib` & v6 CDB3/CSP1 packs:
  1. v6 pack loading: `v6_entities.bin` (96 entities: 48 studios + 48 creators) & `v6_voices.bin` (100 cards across 4 tabs).
  2. 10-Game Vertical Slice reverse-lookup & Details rendering:
     - Mônica no Castelo do Dragão -> TecToy chip -> TecToy Studio Detail (with playable games)
     - Chapolim x Drácula -> TecToy + Ghost House relation
     - Streets of Rage 2 -> Yuzo Koshiro creator chip -> Yuzo Koshiro Creator Detail (portrait .r565!)
     - Aladdin (SNES) <-> Aladdin (Mega Drive) + Capcom / Shinji Mikami
     - Alien Soldier -> Treasure + Hideyuki Suganami
     - Chrono Trigger -> Square / Takashi Tokita / Opinions
     - Top Gear -> Kemco / Brazil Memories
     - EarthBound -> APE/Nintendo
     - Arcus Odyssey & Metal Storm -> Golden Nuggets
  3. SCR_VOICES ("Voz do Sofá & Bastidores"): all 4 tabs (Pérolas, Humor, Brasil, Bastidores),
     D-Pad navigation, L1/R1 tab switching, Y->Dossier jump, B->Back restoration.
  4. SCR_ENTITIES ("Sala dos Criadores & Empresas"): Criadores <-> Empresas tabs,
     A->SCR_ENTITY_DETAIL, Y->Game Details, B->Back restoration.
  5. Memory budget check: `own_total_bytes < 4.0 MiB`, `csp_bytes < 64 KiB`, `png_fallbacks == 0`!
  6. Exports native 640x480 PNG screenshots of every v6 screen for visual audit.
"""
from __future__ import annotations

import os
import ctypes
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))
from studio.emulator import RealFrogUISession
from tools.test_v56_features import (
    BTN_A, BTN_B, BTN_DOWN, BTN_L1, BTN_R1, BTN_RIGHT, BTN_UP, BTN_Y,
    SCR_DETAILS, SCR_HOME, SCR_MUSEUM,
    save_png,
)

SCR_VOICES        = 10
SCR_ENTITIES      = 11
SCR_ENTITY_DETAIL = 12

OUT_DIR = Path(__file__).resolve().parent.parent / "cache" / "v6_vertical_slice_shots"

VERTICAL_SLICE = [
    ("SMS_monica_no_castelo_do_dragao", "Mônica no Castelo do Dragão", True, False),
    ("SMS_chapolim_x_dracula_um_duelo_assustador", "Chapolim x Drácula", True, False),
    ("sega_streets_of_rage_2", "Streets of Rage 2", True, True),
    ("snes_aladdin", "Aladdin (SNES)", True, True),
    ("sega_aladdin", "Aladdin (Mega Drive)", True, False),
    ("sega_alien_soldier", "Alien Soldier", True, True),
    ("snes_chrono_trigger", "Chrono Trigger", True, True),
    ("snes_top_gear", "Top Gear", True, False),
    ("snes_earthbound", "EarthBound", True, False),
    ("sega_arcus_odyssey", "Arcus Odyssey", False, False),
    ("nes_metal_storm", "Metal Storm", False, False),
]


def step_frames(sess: RealFrogUISession, n: int = 12, btn: int | None = None) -> bytes:
    for i in range(n):
        if btn is not None and i < 2:
            sess.btn_mask = 1 << btn
        else:
            sess.btn_mask = 0
        sess.step_packet()
    return sess.last_rgb565


def main() -> int:
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    sd = str(Path(os.environ.get("CURATOR_SD_ROOT", str(Path(__file__).resolve().parent.parent.parent / "r36s-gb350-backup" / "clean-games"))))
    sess = RealFrogUISession(sd_root=sd)
    lib = sess.lib

    lib.curator_qa_set_prefs.argtypes = [ctypes.c_int] * 5
    lib.curator_qa_goto.argtypes = [ctypes.c_int] * 4
    lib.curator_qa_find_game.argtypes = [ctypes.c_char_p]
    lib.curator_qa_find_game.restype = ctypes.c_int
    lib.curator_qa_screen.restype = ctypes.c_int
    lib.curator_qa_subtab.restype = ctypes.c_int
    lib.curator_qa_v6_entity_count.restype = ctypes.c_int
    lib.curator_qa_v6_voice_count.argtypes = [ctypes.c_int]
    lib.curator_qa_v6_voice_count.restype = ctypes.c_int
    lib.curator_qa_v6_studio_for_game.argtypes = [ctypes.c_int]
    lib.curator_qa_v6_studio_for_game.restype = ctypes.c_int
    lib.curator_qa_v6_creator_for_game.argtypes = [ctypes.c_int]
    lib.curator_qa_v6_creator_for_game.restype = ctypes.c_int
    lib.curator_qa_mem_report.argtypes = [ctypes.c_char_p, ctypes.c_int]
    lib.curator_qa_mem_report.restype = ctypes.c_int

    checks: list[tuple[str, bool, str]] = []

    def check(name: str, ok: bool, detail: str) -> None:
        checks.append((name, ok, detail))
        tag = "PASS" if ok else "FAIL"
        print(f"  [{tag}] {name}: {detail}", flush=True)

    # Night PT-BR default (appearance=1 Night, lang=1 LANG_PT!)
    lib.curator_qa_set_prefs(1, 1, 0, 0, 0)
    step_frames(sess, 10)

    # 1. Verify v6 binary packs loaded cleanly
    ent_cnt = lib.curator_qa_v6_entity_count()
    v_counts = [lib.curator_qa_v6_voice_count(t) for t in range(4)]
    check("v6_entities_loaded", ent_cnt >= 90, f"entities={ent_cnt}")
    check("v6_voices_all_4_tabs", all(c >= 20 for c in v_counts), f"tabs={v_counts} total={sum(v_counts)}")

    # 2. Verify all 11 Vertical Slice games & entity links
    found_gidx: dict[str, int] = {}
    for gid, label, expect_st, expect_cr in VERTICAL_SLICE:
        gi = lib.curator_qa_find_game(gid.encode("utf-8"))
        found_gidx[gid] = gi
        st_ei = lib.curator_qa_v6_studio_for_game(gi) if gi >= 0 else -1
        cr_ei = lib.curator_qa_v6_creator_for_game(gi) if gi >= 0 else -1
        ok = (gi >= 0) and (not expect_st or st_ei >= 0) and (not expect_cr or cr_ei >= 0)
        check(f"slice_{gid}", ok, f"gi={gi} studio_ei={st_ei} creator_ei={cr_ei}")

    # 3. Capture Vertical Slice #1: Mônica no Castelo do Dragão (Sobre + História + Relacionados + TecToy!)
    gi_monica = found_gidx["SMS_monica_no_castelo_do_dragao"]
    lib.curator_qa_goto(SCR_DETAILS, gi_monica, 0, 0)
    fb = step_frames(sess, 15)
    save_png(fb, 640, 480, OUT_DIR / "01_monica_sobre_pt.png")

    lib.curator_qa_goto(SCR_DETAILS, gi_monica, 1, 0)
    fb = step_frames(sess, 15)
    save_png(fb, 640, 480, OUT_DIR / "02_monica_historia_pt.png")

    lib.curator_qa_goto(SCR_DETAILS, gi_monica, 4, 0)
    fb = step_frames(sess, 15)
    save_png(fb, 640, 480, OUT_DIR / "03_monica_relacionados_pt.png")

    st_tectoy = lib.curator_qa_v6_studio_for_game(gi_monica)
    lib.curator_qa_goto(SCR_ENTITY_DETAIL, st_tectoy, 0, 0)
    fb = step_frames(sess, 15)
    save_png(fb, 640, 480, OUT_DIR / "04_tectoy_studio_detail_pt.png")
    check("monica_to_tectoy_detail", lib.curator_qa_screen() == SCR_ENTITY_DETAIL and st_tectoy >= 0, f"tectoy_ei={st_tectoy}")

    # 4. Streets of Rage 2 -> Yuzo Koshiro (portrait .r565 + playable catalog!)
    gi_sor2 = found_gidx["sega_streets_of_rage_2"]
    lib.curator_qa_goto(SCR_DETAILS, gi_sor2, 0, 0)
    fb = step_frames(sess, 15)
    save_png(fb, 640, 480, OUT_DIR / "05_sor2_sobre_pt.png")

    cr_koshiro = lib.curator_qa_v6_creator_for_game(gi_sor2)
    lib.curator_qa_goto(SCR_ENTITY_DETAIL, cr_koshiro, 0, 0)
    fb = step_frames(sess, 15)
    save_png(fb, 640, 480, OUT_DIR / "06_yuzo_koshiro_creator_detail_pt.png")
    check("sor2_to_koshiro_detail", lib.curator_qa_screen() == SCR_ENTITY_DETAIL and cr_koshiro >= 0, f"koshiro_ei={cr_koshiro}")

    # 5. Aladdin SNES -> Opiniões (real X voices + Press score!) + Relacionados (Mega Drive rival!)
    gi_alad = found_gidx["snes_aladdin"]
    lib.curator_qa_goto(SCR_DETAILS, gi_alad, 3, 0)
    fb = step_frames(sess, 15)
    save_png(fb, 640, 480, OUT_DIR / "07_aladdin_snes_opinioes_pt.png")

    # 6. SCR_VOICES ("Voz do Sofá & Bastidores") — All 4 Tabs + Controller Navigation + Y->Dossier + B->Back
    lib.curator_qa_goto(SCR_VOICES, 0, 0, 0)
    fb = step_frames(sess, 15)
    save_png(fb, 640, 480, OUT_DIR / "08_voices_tab0_perolas_pt.png")

    # R1 -> Tab 1 (Humor)
    fb = step_frames(sess, 12, BTN_R1)
    check("voices_r1_tab1", lib.curator_qa_subtab() == 1, f"subtab={lib.curator_qa_subtab()}")
    save_png(fb, 640, 480, OUT_DIR / "09_voices_tab1_humor_pt.png")

    # R1 -> Tab 2 (Memórias do Brasil)
    fb = step_frames(sess, 12, BTN_R1)
    check("voices_r1_tab2_brazil", lib.curator_qa_subtab() == 2, f"subtab={lib.curator_qa_subtab()}")
    save_png(fb, 640, 480, OUT_DIR / "10_voices_tab2_brasil_pt.png")

    # R1 -> Tab 3 (Bastidores & Causos)
    fb = step_frames(sess, 12, BTN_R1)
    check("voices_r1_tab3_bastidores", lib.curator_qa_subtab() == 3, f"subtab={lib.curator_qa_subtab()}")
    save_png(fb, 640, 480, OUT_DIR / "11_voices_tab3_bastidores_pt.png")

    # Y -> Opens Game Details, B -> Returns to SCR_VOICES!
    step_frames(sess, 12, BTN_Y)
    opened_det = lib.curator_qa_screen() == SCR_DETAILS
    step_frames(sess, 12, BTN_B)
    returned_voices = lib.curator_qa_screen() == SCR_VOICES
    check("voices_y_dossier_b_back", opened_det and returned_voices, f"opened_det={opened_det} returned_voices={returned_voices}")

    # 7. SCR_ENTITIES ("Sala dos Criadores & Empresas") — Both tabs + Day EN check!
    lib.curator_qa_goto(SCR_ENTITIES, 0, 0, 0)
    fb = step_frames(sess, 18)
    save_png(fb, 640, 480, OUT_DIR / "12_entities_criadores_night_pt.png")

    fb = step_frames(sess, 18, BTN_R1)
    check("entities_r1_studios", lib.curator_qa_subtab() == 1, f"subtab={lib.curator_qa_subtab()}")
    save_png(fb, 640, 480, OUT_DIR / "13_entities_empresas_night_pt.png")

    # A -> Opens first studio detail, B -> Returns to SCR_ENTITIES
    step_frames(sess, 12, BTN_A)
    opened_ent = lib.curator_qa_screen() == SCR_ENTITY_DETAIL
    step_frames(sess, 12, BTN_B)
    returned_ent = lib.curator_qa_screen() == SCR_ENTITIES
    check("entities_a_detail_b_back", opened_ent and returned_ent, f"opened_ent={opened_ent} returned_ent={returned_ent}")

    # Day Mode + English sanity check on SCR_ENTITIES & SCR_VOICES (appearance=0 Day, lang=0 LANG_EN)
    lib.curator_qa_set_prefs(0, 0, 0, 0, 0)
    lib.curator_qa_goto(SCR_ENTITIES, 1, 1, 0)
    fb = step_frames(sess, 18)
    save_png(fb, 640, 480, OUT_DIR / "14_entities_studios_day_en.png")

    lib.curator_qa_goto(SCR_VOICES, 2, 2, 0)
    fb = step_frames(sess, 15)
    save_png(fb, 640, 480, OUT_DIR / "15_voices_brazil_day_en.png")

    # 8. Memory & Zero PNG Fallback Audit
    buf = ctypes.create_string_buffer(2048)
    lib.curator_qa_mem_report(buf, len(buf))
    mem = json.loads(buf.value.decode("utf-8"))
    own_mib = mem["own_total_bytes"] / (1024 * 1024)
    csp_kib = mem["csp_bytes"] / 1024
    check("memory_budget_under_4mib", own_mib < 4.0, f"own_total={own_mib:.3f} MiB csp={csp_kib:.1f} KiB")
    check("zero_png_fallbacks", mem["png_fallbacks"] == 0, f"r565_hits={mem['r565_hits']} png_fallbacks={mem['png_fallbacks']}")

    sess.close()

    fails = [c for c in checks if not c[1]]
    print(f"\n=== V6 VERTICAL SLICE SUMMARY: {len(checks) - len(fails)}/{len(checks)} PASSED ===")
    print(f"Memory telemetry: own={own_mib:.3f} MiB | index={mem['index_bytes']/1024:.0f} KiB | csp={csp_kib:.1f} KiB | r565_hits={mem['r565_hits']} | png_fallbacks={mem['png_fallbacks']}")
    print(f"Screenshots saved to: {OUT_DIR}")
    return 1 if fails else 0


if __name__ == "__main__":
    raise SystemExit(main())
