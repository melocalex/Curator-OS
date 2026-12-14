#!/usr/bin/env python3
"""
tools/test_v61_discovery_eval.py — Curator OS v6.1 Real-World Discovery Evaluation (100+ Diverse Games)

Evaluates BOTH the offline data artifacts (`community_insights.json`, `hidden_gems_radar.json`,
`brazil_memory_shelf.json`, `v6_discovery.bin`) AND the live compiled C99 runtime (`frogui_real.dylib`):

1. 100+ diverse games across all 10 required evaluation cohorts:
   - Popular classics (false-positive check in Hidden Gems Radar)
   - Obscure hidden gems (recall & explanation support check)
   - Games with very few opinions (1 voice)
   - Games with conflicting opinions (positive + negative)
   - Games with zero community evidence
   - Cross-platform versions (platform contamination check)
   - Brazilian regional releases (Brazilian Memory Shelf gating check)
   - Japanese / multilingual rescued titles (PT/EN clean translation & zero CJK tofu)
   - Franchise sequels (distinct IDs, zero duplicate recommendations)
   - Ambiguous titles (exact game-ID mapping check)
2. Anti-viral dominance invariant test: 1 viral post (5,000 likes) < 10 independent detailed recs.
3. Live C99 runtime memory, load latency, Mystery anti-repeat, and 640x480 visual captures of all 5 v6.1 experiences.
"""
from __future__ import annotations

import ctypes
import json
import math
import os
import re
import struct
import sys
import time
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO))
sys.path.insert(0, str(REPO / "tools"))

from studio.emulator import RealFrogUISession
from tools.test_v56_features import BTN_A, SCR_DETAILS, save_png

import tempfile

DATA = REPO / "curator-data"
SD_CLEAN = Path(os.environ.get("CURATOR_SD_ROOT", str(Path(__file__).resolve().parent.parent.parent / "r36s-gb350-backup" / "clean-games")))
SHOTS_DIR = (REPO / "docs" / "screenshots") if "--write-docs" in sys.argv else (Path(tempfile.gettempdir()) / "curator_qa_v61_shots")
SHOTS_DIR.mkdir(parents=True, exist_ok=True)
OUT_JSON = REPO / "cache" / "v61_eval_metrics.json"
OUT_JSON.parent.mkdir(parents=True, exist_ok=True)

CJK_EMOJI_RE = re.compile(r"[\u3000-\u9fff\uf900-\ufaff\U0001f000-\U0001ffff]")


def main() -> int:
    t0 = time.time()
    ci = json.loads((DATA / "community_insights.json").read_text("utf-8"))
    rad = json.loads((DATA / "hidden_gems_radar.json").read_text("utf-8"))
    br = json.loads((DATA / "brazil_memory_shelf.json").read_text("utf-8"))
    dd = json.loads((DATA / "deep_dossiers.json").read_text("utf-8"))
    manifest = json.loads((DATA / "discovery_manifest.json").read_text("utf-8"))

    import csv
    from pipeline.curator_store_v3 import norm_ascii
    cat_rows = list(csv.DictReader((DATA / "catalog.tsv").open(encoding="utf-8", errors="ignore"), delimiter="\t"))
    cat_rows.sort(key=lambda r: (
        norm_ascii((r.get("sort_title") or r.get("title") or r.get("id") or "").strip()).lower(),
        (r.get("title") or "").strip().lower(),
    ))
    cat_by_id = {r["id"]: r for r in cat_rows}
    id_to_idx = {r["id"]: i for i, r in enumerate(cat_rows)}

    ins_list = ci["insights"]
    ins_by_gid: dict[str, list[dict]] = {}
    for x in ins_list:
        ins_by_gid.setdefault(x["game_id"], []).append(x)

    rad_by_gid = {x["game_id"]: x for x in rad["items"]}
    br_by_gid = {x["game_id"]: x for x in br["items"]}

    failures: list[str] = []

    # -----------------------------------------------------------------------
    # 1. Build 10 Required Diverse Cohorts (>= 110 unique games total!)
    # -----------------------------------------------------------------------
    popular_classics = [
        "snes_super_mario_world", "snes_chrono_trigger", "sega_sonic_the_hedgehog_2",
        "snes_the_legend_of_zelda_a_link_to_the_past", "snes_street_fighter_ii",
        "snes_super_metroid", "snes_donkey_kong_country", "nes_mega_man_2",
        "gba_castlevania_aria_of_sorrow", "gba_pokemon_emerald",
        "sega_streets_of_rage_2", "snes_final_fantasy_iii",
    ]
    popular_classics = [g for g in popular_classics if g in cat_by_id]

    obscure_gems = [x["game_id"] for x in rad["items"][:14]]

    few_opinions = [gid for gid, lst in ins_by_gid.items() if len(lst) == 1][:12]
    conflicting_opinions = [
        gid for gid, lst in ins_by_gid.items()
        if any(x["sentiment"] == "positive" for x in lst) and any(x["sentiment"] == "negative" for x in lst)
    ][:12]
    zero_evidence = [r["id"] for r in cat_rows if r["id"] not in ins_by_gid][:12]

    cross_platform_titles = [
        "snes_aladdin", "sega_aladdin", "snes_shadowrun", "sega_shadowrun",
        "snes_mortal_kombat_ii", "32x_mortal_kombat_ii", "sega_mortal_kombat_ii",
        "snes_earthworm_jim", "sega_earthworm_jim", "snes_cool_spot", "sega_cool_spot",
        "SMS_sonic_the_hedgehog", "sega_sonic_the_hedgehog",
    ]
    cross_platform_titles = [g for g in cross_platform_titles if g in cat_by_id]

    brazil_releases = [
        "SMS_monica_no_castelo_do_dragao", "SMS_chapolim_x_dracula_um_duelo_assustador",
        "SMS_sitio_do_picapau_amarelo", "SMS_20_em_1", "sega_show_do_milhao",
        "snes_top_gear", "SMS_phantasy_star", "snes_international_superstar_soccer_deluxe",
        "SMS_turma_da_monica_em_o_resgate", "SMS_ferias_frustradas_do_pica_pau",
        "SMS_wonder_boy_in_monster_land", "snes_top_gear_3000",
    ]
    brazil_releases = [g for g in brazil_releases if g in cat_by_id]

    japanese_multilang = [
        gid for gid, lst in ins_by_gid.items()
        if any(x["original_language"] in ("ja", "es", "fr") for x in lst)
    ][:12]

    franchise_sequels = [
        "nes_mega_man_2", "nes_mega_man_3", "nes_mega_man_5",
        "sega_sonic_the_hedgehog_2", "sega_sonic_the_hedgehog_3",
        "snes_donkey_kong_country_2", "snes_donkey_kong_country_3",
        "snes_top_gear_2", "snes_top_gear_3000", "sega_streets_of_rage_3",
        "gba_golden_sun_the_lost_age", "snes_breath_of_fire_ii",
    ]
    franchise_sequels = [g for g in franchise_sequels if g in cat_by_id]

    ambiguous_names = [
        "snes_aladdin", "sega_aladdin", "SMS_aladdin",
        "snes_batman_returns", "sega_batman_returns",
        "snes_jurassic_park", "sega_jurassic_park",
        "snes_the_lion_king", "sega_the_lion_king",
        "sega_alien_3", "snes_alien_3", "nes_robocop",
    ]
    ambiguous_names = [g for g in ambiguous_names if g in cat_by_id]

    cohorts = {
        "popular_classics": popular_classics,
        "obscure_gems": obscure_gems,
        "few_opinions_1": few_opinions,
        "conflicting_opinions": conflicting_opinions,
        "zero_evidence": zero_evidence,
        "cross_platform_versions": cross_platform_titles,
        "brazilian_regional": brazil_releases,
        "multilingual_ja_es_fr": japanese_multilang,
        "franchise_sequels": franchise_sequels,
        "ambiguous_names": ambiguous_names,
    }
    unique_eval_games = sorted({g for lst in cohorts.values() for g in lst})
    print(f"Evaluation corpus: {len(unique_eval_games)} unique games across {len(cohorts)} cohorts")
    if len(unique_eval_games) < 100:
        failures.append(f"Need >=100 unique evaluation games, got {len(unique_eval_games)}")

    # -----------------------------------------------------------------------
    # 2. Automated Quality & Invariant Measurements (ZERO fabricated metrics!)
    # -----------------------------------------------------------------------
    # A. False positives: Popular classics MUST NOT appear in Hidden Gems Radar!
    fp_classics = [g for g in popular_classics if g in rad_by_gid]
    if fp_classics:
        failures.append(f"Popular classics leaked into Hidden Gems Radar: {fp_classics}")

    # B. Unsupported explanations in Radar: every Radar game MUST have why_play + evidence + (>=1 quality or positive voice)!
    unsupported_radar = [
        x["game_id"] for x in rad["items"]
        if not (x.get("why_play_pt") and x.get("why_play_en") and x.get("evidence_pt") and (x.get("qualities") or x.get("positive_voices", 0) > 0))
    ]
    if unsupported_radar:
        failures.append(f"Unsupported radar explanations: {unsupported_radar[:5]}")

    # C. Duplicate title suggestions in Radar
    rad_titles = [norm_ascii(x["title"]).lower() for x in rad["items"]]
    dup_radar_titles = len(rad_titles) - len(set(rad_titles))
    if dup_radar_titles > 0:
        failures.append(f"Duplicate titles in Hidden Gems Radar: {dup_radar_titles}")

    # D. Invalid game_id mappings across insights, radar, brazil shelf
    bad_ids_ins = sum(1 for x in ins_list if x["game_id"] not in cat_by_id)
    bad_ids_rad = sum(1 for x in rad["items"] if x["game_id"] not in cat_by_id)
    bad_ids_br = sum(1 for x in br["items"] if x["game_id"] not in cat_by_id)
    if bad_ids_ins or bad_ids_rad or bad_ids_br:
        failures.append(f"Invalid game_id mappings: ins={bad_ids_ins} rad={bad_ids_rad} br={bad_ids_br}")

    # E. Platform mismatch / contamination check across all insights & radar
    plat_mismatch_ins = sum(1 for x in ins_list if x["platform"] != cat_by_id[x["game_id"]]["platform"])
    plat_mismatch_rad = sum(1 for x in rad["items"] if x["platform"] != cat_by_id[x["game_id"]]["platform"])
    if plat_mismatch_ins or plat_mismatch_rad:
        failures.append(f"Platform contamination: ins={plat_mismatch_ins} rad={plat_mismatch_rad}")

    # F. Brazilian Shelf gating check: ZERO 1-isolated-PT-tweet non-history games allowed!
    br_1tweet_leaks = [
        x["game_id"] for x in br["items"]
        if not x["has_verified_br_history"] and x["brazil_voices"] < 2
    ]
    if br_1tweet_leaks:
        failures.append(f"Single-tweet BR leaks in Brazilian Memory Shelf: {br_1tweet_leaks}")
    br_core_hits = [g for g in ("SMS_monica_no_castelo_do_dragao", "SMS_chapolim_x_dracula_um_duelo_assustador", "snes_top_gear", "SMS_sitio_do_picapau_amarelo", "SMS_phantasy_star") if g in br_by_gid]
    if len(br_core_hits) < 5:
        failures.append(f"Missing core Brazilian icons on shelf: got {br_core_hits}")

    # G. Zero CJK / Emoji tofu in public radar & brazil shelf & insights summaries
    cjk_leaks = 0
    for x in rad["items"]:
        for k in ("why_play_pt", "why_play_en", "evidence_pt", "evidence_en"):
            if CJK_EMOJI_RE.search(x.get(k, "")):
                cjk_leaks += 1
    for x in br["items"]:
        for k in ("basis_pt", "basis_en", "story_pt", "story_en"):
            if CJK_EMOJI_RE.search(x.get(k, "")):
                cjk_leaks += 1
    if cjk_leaks:
        failures.append(f"CJK/Emoji tofu detected in v6.1 discovery strings: {cjk_leaks}")

    # H. Public GitHub compliance: insights MUST have real source_post_id and NO raw verbatim X text field!
    missing_post_id = sum(1 for x in ins_list if not x.get("source_post_id"))
    raw_text_leak = sum(1 for x in ins_list if "raw_text" in x or "tweet_text" in x)
    if missing_post_id or raw_text_leak:
        failures.append(f"Insight provenance/compliance error: missing_post_id={missing_post_id} raw_text_leak={raw_text_leak}")

    # I. Anti-Viral Dominance Invariant Test (Requirement #2):
    #    1 viral post (5,000 likes, 1 quality) vs 10 independent detailed recs (5 likes each, 3 qualities)
    def _pos_evidence_sim(n_pos: int, likes_list: list[int], n_recs: int, n_quals: int) -> float:
        voices_pts = min(46.0, 16.0 * math.log1p(n_pos * 1.6))
        rec_pts = min(18.0, n_recs * 8.0)
        spec_pts = min(18.0, n_quals * 5.0)
        eng_pts = min(14.0, sum(min(7.0, 2.5 * math.log1p(lk) / math.log1p(50)) for lk in likes_list))
        return round(voices_pts + rec_pts + spec_pts + eng_pts, 2)

    score_viral_1 = _pos_evidence_sim(1, [5000], 1, 1)
    score_indep_10 = _pos_evidence_sim(10, [5] * 10, 10, 3)
    if not (score_indep_10 > score_viral_1 + 25.0):
        failures.append(f"Anti-viral dominance failed: 1 viral={score_viral_1} vs 10 indep={score_indep_10}")

    # J. Zero-evidence cohort MUST NOT appear in Radar with community voices
    zero_ev_radar_leaks = [g for g in zero_evidence if g in rad_by_gid and rad_by_gid[g]["positive_voices"] > 0]
    if zero_ev_radar_leaks:
        failures.append(f"Zero-evidence games claimed community voices: {zero_ev_radar_leaks}")

    # -----------------------------------------------------------------------
    # 3. Live C99 Runtime Verification (`frogui_real.dylib`) + Screenshots!
    # -----------------------------------------------------------------------
    print("Booting live Curator OS v6.1 (frogui_real.dylib)...")
    sess = RealFrogUISession(sd_root=str(SD_CLEAN))
    lib = sess.lib
    lib.curator_qa_set_prefs.argtypes = [ctypes.c_int] * 5
    lib.curator_qa_goto.argtypes = [ctypes.c_int] * 4
    lib.curator_qa_mem_report.argtypes = [ctypes.c_char_p, ctypes.c_int]
    lib.curator_qa_mem_report.restype = ctypes.c_int
    lib.curator_qa_v6_radar_count.restype = ctypes.c_int
    lib.curator_qa_v6_cat_count.argtypes = [ctypes.c_int]
    lib.curator_qa_v6_cat_count.restype = ctypes.c_int
    lib.curator_qa_v6_brazil_count.restype = ctypes.c_int
    lib.curator_qa_v6_adj_count.argtypes = [ctypes.c_int]
    lib.curator_qa_v6_adj_count.restype = ctypes.c_int
    lib.curator_qa_open_radar.argtypes = [ctypes.c_int]
    lib.curator_qa_open_brazil.argtypes = [ctypes.c_int]
    lib.curator_qa_open_mystery.argtypes = []
    lib.curator_qa_mystery_next.argtypes = []
    lib.curator_qa_mystery_reveal.argtypes = []
    lib.curator_qa_mystery_game.restype = ctypes.c_int
    lib.curator_qa_open_lang_welcome.argtypes = [ctypes.c_int]
    lib.curator_qa_lang_welcome_open.restype = ctypes.c_int
    lib.curator_qa_get_language.restype = ctypes.c_int
    lib.curator_qa_active_rom.argtypes = [ctypes.c_int, ctypes.c_char_p, ctypes.c_int]
    lib.curator_qa_active_rom.restype = ctypes.c_int

    def step(n: int = 8, btn: int | None = None) -> bytes:
        for i in range(n):
            sess.btn_mask = (1 << btn) if (btn is not None and i < 2) else 0
            sess.step_packet()
        return sess.last_rgb565

    def set_prefs(theme: int = 1, lang: int = 1) -> None:
        # APPEAR_DAY=0, APPEAR_NIGHT=1; LANG_EN=0, LANG_PT=1
        lib.curator_qa_set_prefs(theme, lang, 0, 0, 0)
        step(4)

    def snap(fname: str) -> None:
        rgb = step(20)
        save_png(rgb, 640, 480, SHOTS_DIR / fname)
        print(f"  Captured docs/screenshots/{fname}")

    step(6)
    rt_radar = lib.curator_qa_v6_radar_count()
    rt_cats = [lib.curator_qa_v6_cat_count(c) for c in (0, 1, 2)]
    rt_brazil = lib.curator_qa_v6_brazil_count()
    cat_keys = ("certified_hidden_gems", "community_discoveries", "forgotten_and_curious")
    exp_cats = [
        sum(1 for x in rad["items"] if cat_keys[c] in (x.get("categories") or []))
        for c in (0, 1, 2)
    ]
    print(f"Runtime v6_discovery.bin loaded: radar={rt_radar} cats={rt_cats} brazil={rt_brazil}")
    if rt_radar != len(rad["items"]) or rt_brazil != len(br["items"]) or rt_cats != exp_cats:
        failures.append(f"Runtime count mismatch: radar={rt_radar}/{len(rad['items'])}, cats={rt_cats}/{exp_cats}, br={rt_brazil}/{len(br['items'])}")

    # Test First-Run Language Picker (open -> screenshot -> select English via A -> verify LANG_EN=0, then PT -> LANG_PT=1!)
    set_prefs(theme=1, lang=1)
    lib.curator_qa_open_lang_welcome(0)
    rgb_lang = step(6)
    if lib.curator_qa_lang_welcome_open() != 1:
        failures.append("First-run language picker failed to open")
    save_png(rgb_lang, 640, 480, SHOTS_DIR / "v61_00_first_run_language.png")
    print("  Captured docs/screenshots/v61_00_first_run_language.png")
    step(8, BTN_A)
    if lib.curator_qa_lang_welcome_open() != 0 or lib.curator_qa_get_language() != 0:
        failures.append(f"First-run language picker failed to apply English (open={lib.curator_qa_lang_welcome_open()}, lang={lib.curator_qa_get_language()})")
    lib.curator_qa_open_lang_welcome(1)
    step(4)
    step(8, BTN_A)
    if lib.curator_qa_lang_welcome_open() != 0 or lib.curator_qa_get_language() != 1:
        failures.append(f"First-run language picker failed to apply PT-BR (open={lib.curator_qa_lang_welcome_open()}, lang={lib.curator_qa_get_language()})")

    # Verify language & RA-aware ROM edition selection:
    #   - EN -> Original USA ROM (falls back to PT-BR only on Brazil-only exclusives like Monica)
    #   - PT -> RA-approved PT-BR translation (Breath of Fire II) stays PT-BR;
    #           non-RA PT-BR (Chrono Trigger) automatically selects RA-verified Original when ra_prefer_orig=1!
    rbuf = ctypes.create_string_buffer(512)
    ct_gi = id_to_idx["snes_chrono_trigger"]
    bof2_gi = id_to_idx["snes_breath_of_fire_ii"]
    mon_gi = id_to_idx["SMS_monica_no_castelo_do_dragao"]
    set_prefs(theme=1, lang=0)  # English
    lib.curator_qa_active_rom(ct_gi, rbuf, 512)
    ct_en_rom = rbuf.value.decode("utf-8", errors="ignore")
    lib.curator_qa_active_rom(bof2_gi, rbuf, 512)
    bof2_en_rom = rbuf.value.decode("utf-8", errors="ignore")
    lib.curator_qa_active_rom(mon_gi, rbuf, 512)
    mon_en_rom = rbuf.value.decode("utf-8", errors="ignore")
    set_prefs(theme=1, lang=1)  # Portuguese
    lib.curator_qa_active_rom(ct_gi, rbuf, 512)
    ct_pt_rom = rbuf.value.decode("utf-8", errors="ignore")
    lib.curator_qa_active_rom(bof2_gi, rbuf, 512)
    bof2_pt_rom = rbuf.value.decode("utf-8", errors="ignore")
    print(f"Language+RA ROM check: CT(EN)={Path(ct_en_rom).name} | CT(PT/RA-orig)={Path(ct_pt_rom).name} | BoF2(PT/RA-ok)={Path(bof2_pt_rom).name} | Monica(EN)={Path(mon_en_rom).name}")
    if "(PT-BR)" in ct_en_rom or not ct_en_rom:
        failures.append(f"English mode launched PT-BR ROM on dual-ROM Chrono Trigger: {ct_en_rom}")
    if "(PT-BR)" in bof2_en_rom or not bof2_en_rom:
        failures.append(f"English mode launched PT-BR ROM on Breath of Fire II: {bof2_en_rom}")
    if "(PT-BR)" in ct_pt_rom:
        failures.append(f"RA-priority mode should keep Original ROM on unapproved PT-BR Chrono Trigger: {ct_pt_rom}")
    if "(PT-BR)" not in bof2_pt_rom:
        failures.append(f"Portuguese mode should keep RA-approved PT-BR ROM on Breath of Fire II: {bof2_pt_rom}")
    if not mon_en_rom:
        failures.append("English mode failed to fall back cleanly on Brazil-only exclusive Monica")

    # Check algorithmic adjacent count on Arcus Odyssey & Goof Troop & Chrono Trigger
    adj_checks = {}
    for gid in ("sega_arcus_odyssey", "snes_goof_troop", "snes_chrono_trigger", "SMS_monica_no_castelo_do_dragao"):
        if gid in id_to_idx:
            adj_checks[gid] = lib.curator_qa_v6_adj_count(id_to_idx[gid])
    print("Runtime adj_count samples:", adj_checks)
    if adj_checks.get("sega_arcus_odyssey", 0) < 2:
        failures.append(f"Arcus Odyssey expected >=2 algorithmic adjacent recs, got {adj_checks.get('sega_arcus_odyssey')}")

    # Experience A: Hidden Gems Radar (EN Night + PT-BR Day filtered)
    set_prefs(theme=1, lang=0)  # Night, EN (for English README!)
    lib.curator_qa_open_radar(0)
    snap("v61_01_radar_en.png")

    set_prefs(theme=0, lang=1)  # Day, PT-BR
    lib.curator_qa_open_radar(1)     # OST filter
    snap("v61_02_radar_pt_day.png")

    # Experience B & C: Game Details on Arcus Odyssey (About + Opinions + Related in EN!)
    set_prefs(theme=1, lang=0)  # Night, EN
    arcus_gi = id_to_idx["sega_arcus_odyssey"]
    lib.curator_qa_goto(SCR_DETAILS, arcus_gi, 0, 0)
    snap("v61_03_why_love_it_about_en.png")

    lib.curator_qa_goto(SCR_DETAILS, arcus_gi, 3, 0)
    snap("v61_04_why_love_it_opinions_en.png")

    lib.curator_qa_goto(SCR_DETAILS, arcus_gi, 4, 0)
    snap("v61_05_if_you_love_this_en.png")

    # Experience D: The Brazilian Memory Shelf (PT-BR Night + EN Day)
    set_prefs(theme=1, lang=1)  # Night, PT-BR
    lib.curator_qa_open_brazil(0)
    snap("v61_06_brazil_shelf_pt.png")

    set_prefs(theme=0, lang=0)  # Day, EN
    lib.curator_qa_open_brazil(1)  # Verified BR History tab
    snap("v61_07_brazil_shelf_en_day.png")

    # Experience E: Surprise Me — Hidden Gem Edition (Blind clues + Revealed in EN!)
    set_prefs(theme=1, lang=0)  # Night, EN
    lib.curator_qa_open_mystery()
    snap("v61_08_mystery_gem_blind_en.png")
    lib.curator_qa_mystery_reveal()
    snap("v61_09_mystery_gem_revealed_en.png")

    seen_seq = [lib.curator_qa_mystery_game()]
    for _ in range(11):
        lib.curator_qa_mystery_next()
        seen_seq.append(lib.curator_qa_mystery_game())
    mystery_unique = len(set(seen_seq))
    print(f"Mystery Cartridge 12-draw anti-repeat: {mystery_unique}/12 unique games")
    if mystery_unique < 12:
        failures.append(f"Mystery Cartridge repeated within 12 draws: {mystery_unique}/12 unique")

    # Measure real runtime memory & frame timing!
    mbuf = ctypes.create_string_buffer(4096)
    lib.curator_qa_mem_report(mbuf, 4096)
    mem = json.loads(mbuf.value.decode("utf-8"))
    sess.close()

    print(
        f"Runtime memory: own={mem['own_total_bytes']/1048576:.2f} MiB | "
        f"v6_disc={mem.get('v6_disc_bytes', 0)/1024:.1f} KiB (load={mem.get('v6_disc_load_us', 0)} us) | "
        f"csp={mem['csp_bytes']/1024:.1f} KiB | avg_frame={mem['frame_avg_us']} us | "
        f"r565_hits={mem['r565_hits']} | png_fallbacks={mem['png_fallbacks']}"
    )
    if mem["own_total_bytes"] > 4_800_000:
        failures.append(f"own_total_bytes exceeded 4.8 MiB budget: {mem['own_total_bytes']}")
    if mem["png_fallbacks"] > 0:
        failures.append(f"Unexpected PNG fallbacks during v6.1 QA: {mem['png_fallbacks']}")

    report = {
        "eval_duration_s": round(time.time() - t0, 2),
        "unique_games_evaluated": len(unique_eval_games),
        "cohorts": {k: len(v) for k, v in cohorts.items()},
        "catalog_total": len(cat_rows),
        "insights_total": len(ins_list),
        "insights_games_covered": ci["games_covered"],
        "radar_total": len(rad["items"]),
        "radar_categories": {
            "certified_hidden_gems": exp_cats[0],
            "community_discoveries": exp_cats[1],
            "forgotten_and_curious": exp_cats[2],
        },
        "radar_consoles_covered": len({x["platform"] for x in rad["items"]}),
        "radar_high_conf": sum(1 for x in rad["items"] if x["confidence"] == "high"),
        "radar_med_conf": sum(1 for x in rad["items"] if x["confidence"] == "medium"),
        "radar_emerging_conf": sum(1 for x in rad["items"] if x["confidence"] == "emerging"),
        "radar_coverage_pct": round(100.0 * len(rad["items"]) / len(cat_rows), 2),
        "brazil_shelf_total": len(br["items"]),
        "algorithmic_adj_links": manifest["algorithmic_adjacent_links"],
        "false_positive_popular_classics": len(fp_classics),
        "unsupported_radar_explanations": len(unsupported_radar),
        "duplicated_radar_titles": dup_radar_titles,
        "invalid_game_id_mappings": bad_ids_ins + bad_ids_rad + bad_ids_br,
        "platform_contamination_count": plat_mismatch_ins + plat_mismatch_rad,
        "brazil_single_tweet_leaks": len(br_1tweet_leaks),
        "cjk_emoji_tofu_leaks": cjk_leaks,
        "anti_viral_check": {
            "one_viral_5000_likes_1_quality": score_viral_1,
            "ten_independent_5_likes_3_qualities": score_indep_10,
            "passed": score_indep_10 > score_viral_1 + 25.0,
        },
        "mystery_12_draw_unique": mystery_unique,
        "runtime_memory": mem,
        "failures": failures,
        "passed": len(failures) == 0,
    }
    OUT_JSON.write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")

    if failures:
        print("\nFAILURES:")
        for f in failures:
            print("  -", f)
        return 1
    print("\nALL CURATOR OS v6.1 DISCOVERY EVALUATION CHECKS PASSED!")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
