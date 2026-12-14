#!/usr/bin/env python3
"""
tools/run_blind_couch_benchmark.py — Blind Head-to-Head Benchmark:
  Curator Couch Friend 8.38M vs 15.42M PLE-Heavy (+ untouched 8.38M production baseline)

Strict Engineering & Scientific Rules:
  - Does NOT overwrite production binaries, checkpoints, or SD card files.
  - Saves ALL benchmark artifacts separately in `cache/couch_llm_benchmark/`
    and mirrors final deliverables to the conversation artifact directory.
  - Verifies exact PLE header fields, parameter counts, tokenizer vocabularies,
    quantization format, and identical C99 inference runtime (`tools/curator_couch_llm.h`).
  - Uses a fixed 100-event test dataset:
      25 achievement unlocks (<ACH>)
      20 boss fights (<BOSS>)
      15 deaths / last-life situations (<LIFE>)
      15 discoveries / secrets (<QUIET> / <ZONE>)
      15 game recommendations (<NEXT>)
      10 game-start reactions (<START>)
  - Generates 10 variations per event using 10 fixed seeds -> 1,000 outputs per model.
  - Does NOT manually edit generated outputs.
  - Does NOT substitute Mac M2 latency for physical R36HD hardware latency.
  - Generates a randomized, model-blinded human evaluation packet alongside
    transparent automated rubric & diversity scoring.

Deliverables produced:
  - benchmark_report.md
  - benchmark_results.csv
  - generated_outputs.jsonl
  - model_comparison.json
  - blind_human_eval_sample.md (+ blind_eval_key.json)
"""
from __future__ import annotations

import csv
import hashlib
import json
import math
import os
import random
import re
import shutil
import statistics
import struct
import subprocess
import sys
from collections import Counter
from datetime import datetime, timezone
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BUILD = ROOT / "build"
OUT_DIR = ROOT / "cache" / "couch_llm_benchmark"
ARTIFACT_DIR = Path(__file__).resolve().parent.parent / "cache" / "couch_llm_benchmark"

SEEDS = [1001, 2003, 3007, 4013, 5021, 6037, 7043, 8059, 9067, 10079]
TEMP = 0.65
MAX_NEW_TOKENS = 48

BENCH_C_SRC = r'''
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <time.h>
#include "curator_couch_llm.h"

static void trim_crlf(char *s) {
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == '\n' || s[n - 1] == '\r')) s[--n] = '\0';
}

int main(int argc, char **argv) {
    if (argc < 5) {
        fprintf(stderr, "usage: %s model.bin tok.bin prompts.tsv temp [max_new_tokens]\n", argv[0]);
        return 2;
    }
    const char *model_path = argv[1];
    const char *tok_path   = argv[2];
    const char *tsv_path   = argv[3];
    float temp             = (float)atof(argv[4]);
    int max_tok            = (argc >= 6) ? atoi(argv[5]) : 48;

    CouchLLM llm;
    if (couch_llm_init(&llm, model_path, tok_path) != 0) {
        fprintf(stderr, "INIT_FAIL\n");
        return 1;
    }

    const Cfg *c = &llm.model.c;
    size_t D = (size_t)c->dim, L = (size_t)c->n_layers, P = (size_t)c->ple_dim;
    size_t F = (size_t)c->ffn, S = (size_t)c->seq_len, V = (size_t)llm.model.out_vocab;
    size_t sb = (D + D + 3*D + D + F + F + L*P + L*P + L*P + V + S + (2*L*S*D) + 64) * sizeof(float);
    printf("META\tvocab=%d\tout_vocab=%d\td_model=%d\tlayers=%d\theads=%d\tffn=%d\tple=%d\tseq=%d\tgroup=%d\ttok_vocab=%u\tscratch=%zu\tmmap=%zu\n",
           c->vocab, llm.model.out_vocab, c->dim, c->n_layers, c->n_heads, c->ffn,
           c->ple_dim, c->seq_len, c->group, llm.vocab_size, sb, llm.mmap_size);

    FILE *fp = fopen(tsv_path, "r");
    if (!fp) {
        fprintf(stderr, "OPEN_FAIL %s\n", tsv_path);
        couch_llm_free(&llm);
        return 3;
    }

    char line[1024];
    while (fgets(line, sizeof(line), fp)) {
        trim_crlf(line);
        if (!line[0]) continue;
        /* Format: event_id \t seed \t prompt */
        char *t1 = strchr(line, '\t');
        if (!t1) continue;
        *t1++ = '\0';
        char *t2 = strchr(t1, '\t');
        if (!t2) continue;
        *t2++ = '\0';

        const char *event_id = line;
        uint32_t seed = (uint32_t)strtoul(t1, NULL, 10);
        const char *prompt = t2;

        char out[256];
        struct timespec s0, s1;
        clock_gettime(CLOCK_MONOTONIC, &s0);
        int n = couch_llm_generate(&llm, prompt, out, sizeof(out), max_tok, temp, seed);
        clock_gettime(CLOCK_MONOTONIC, &s1);
        double ms = (s1.tv_sec - s0.tv_sec) * 1000.0 + (s1.tv_nsec - s0.tv_nsec) / 1e6;

        /* Sanitize any stray tabs/newlines only for TSV framing (never edit prose) */
        for (char *p = out; *p; p++) {
            if (*p == '\t' || *p == '\n' || *p == '\r') *p = ' ';
        }
        printf("OUT\t%s\t%u\t%.3f\t%d\t%s\n", event_id, seed, ms, n, out);
    }
    fclose(fp);

    struct rusage ru;
    if (getrusage(RUSAGE_SELF, &ru) == 0) {
        /* macOS ru_maxrss is bytes; Linux ru_maxrss is KiB */
#ifdef __APPLE__
        printf("RUSAGE\tpeak_rss_bytes=%ld\n", ru.ru_maxrss);
#else
        printf("RUSAGE\tpeak_rss_bytes=%ld\n", ru.ru_maxrss * 1024L);
#endif
    }

    couch_llm_free(&llm);
    return 0;
}
'''


def build_fixed_100_events() -> list[dict]:
    """Exactly 100 representative gaming events: 25 ACH, 20 BOSS, 15 LIFE, 15 DISC, 15 NEXT, 10 START."""
    events: list[dict] = []

    def add(cat: str, lang: str, game: str, plat: str, tag: str, ctx: str, refs: list[str], extra_prompt: str | None = None):
        eid = f"E{len(events) + 1:03d}"
        if extra_prompt is not None:
            prompt = extra_prompt
        else:
            prompt = f"<{lang}> {game} | {plat} | <{tag}> | {ctx} <OUT>"
        events.append({
            "event_id": eid,
            "category": cat,
            "language": lang,
            "game": game,
            "platform": plat,
            "tag": tag,
            "context": ctx,
            "expected_refs": refs,
            "prompt": prompt,
        })

    # === 25 ACHIEVEMENT UNLOCKS (13 PT, 12 EN) ===
    ach_specs = [
        ("PT", "Chrono Trigger", "SNES", "Meet Croco", ["Chrono", "Croco"]),
        ("PT", "Super Mario World", "SNES", "Yoshi's Wings", ["Mario", "Yoshi"]),
        ("PT", "Super Metroid", "SNES", "Kraid Slayer", ["Metroid", "Kraid"]),
        ("PT", "Sonic the Hedgehog", "SEGA", "Green Hill Speedster", ["Sonic", "Green Hill"]),
        ("PT", "Castlevania: Aria of Sorrow", "GBA", "Soul Collector", ["Castlevania", "Aria", "Soul"]),
        ("PT", "Top Gear", "SNES", "Las Vegas Champion", ["Top Gear", "Las Vegas"]),
        ("PT", "Streets of Rage 2", "SEGA", "Mr. X Defeated", ["Streets of Rage", "Mr. X"]),
        ("PT", "The Legend of Zelda: A Link to the Past", "SNES", "Master Sword", ["Zelda", "Master Sword"]),
        ("PT", "Donkey Kong Country", "SNES", "King K. Rool Defeated", ["Donkey Kong", "Rool"]),
        ("PT", "Mega Man X", "SNES", "Hadouken Master", ["Mega Man", "Hadouken"]),
        ("PT", "Breath of Fire II", "SNES", "Barubary Slain", ["Breath of Fire", "Barubary"]),
        ("PT", "Road Rash II", "SEGA", "First Knockout", ["Road Rash", "Knockout"]),
        ("PT", "Gunstar Heroes", "SEGA", "Seven Force Down", ["Gunstar", "Seven Force"]),
        ("EN", "Super Mario Bros.", "NES", "Shroooooms...", ["Mario", "Shroooooms"]),
        ("EN", "Super Metroid", "SNES", "Ridley Vanquished", ["Metroid", "Ridley"]),
        ("EN", "Sonic the Hedgehog 2", "SEGA", "Super Sonic Unlocked", ["Sonic", "Super Sonic"]),
        ("EN", "Final Fantasy VI", "SNES", "Opera House Encore", ["Final Fantasy", "Opera"]),
        ("EN", "EarthBound", "SNES", "Giygas Defeated", ["EarthBound", "Giygas"]),
        ("EN", "Metroid Fusion", "GBA", "SA-X Escaped", ["Metroid", "SA-X"]),
        ("EN", "Golden Sun", "GBA", "Doom Dragon Defeated", ["Golden Sun", "Doom Dragon"]),
        ("EN", "Contra", "NES", "No-Death Jungle", ["Contra", "Jungle"]),
        ("EN", "Metal Storm", "NES", "Gravity Master", ["Metal Storm", "Gravity"]),
        ("EN", "Phantasy Star IV", "SEGA", "Dark Force Banished", ["Phantasy Star", "Dark Force"]),
        ("EN", "Super Castlevania IV", "SNES", "Dracula's Bane", ["Castlevania", "Dracula"]),
        ("EN", "Pokemon Emerald", "GBA", "Rayquaza Caught", ["Pokemon", "Emerald", "Rayquaza"]),
    ]
    for lang, g, p, a, refs in ach_specs:
        add("achievement_unlock", lang, g, p, "ACH", a, refs)

    # === 20 BOSS FIGHTS (10 PT, 10 EN) ===
    boss_specs = [
        ("PT", "Super Metroid", "SNES", "Fighting Kraid", ["Kraid", "Metroid"]),
        ("PT", "Super Mario World", "SNES", "Boss: Bowser", ["Bowser", "Mario"]),
        ("PT", "Chrono Trigger", "SNES", "Fighting Magus", ["Magus", "Chrono"]),
        ("PT", "Sonic the Hedgehog", "SEGA", "Dr. Robotnik Boss", ["Robotnik", "Sonic"]),
        ("PT", "Streets of Rage 2", "SEGA", "Boss: Abadede", ["Abadede", "Streets"]),
        ("PT", "Super Castlevania IV", "SNES", "Fighting Dracula", ["Dracula", "Castlevania"]),
        ("PT", "Mega Man X", "SNES", "Boss: Sigma", ["Sigma", "Mega Man"]),
        ("PT", "Donkey Kong Country", "SNES", "Boss: King K. Rool", ["Rool", "Donkey Kong"]),
        ("PT", "Breath of Fire II", "SNES", "Boss: Barubary", ["Barubary", "Breath"]),
        ("PT", "Chrono Trigger", "SNES", "Fighting Lavos", ["Lavos", "Chrono"]),
        ("EN", "Super Metroid", "SNES", "Fighting Ridley", ["Ridley", "Metroid"]),
        ("EN", "Super Metroid", "SNES", "Boss: Mother Brain", ["Mother Brain", "Metroid"]),
        ("EN", "The Legend of Zelda: A Link to the Past", "SNES", "Fighting Ganon", ["Ganon", "Zelda"]),
        ("EN", "Final Fantasy VI", "SNES", "Boss: Kefka", ["Kefka", "Final Fantasy"]),
        ("EN", "Streets of Rage 2", "SEGA", "Boss: Mr. X", ["Mr. X", "Streets"]),
        ("EN", "Mega Man 2", "NES", "Boss: Dr. Wily", ["Wily", "Mega Man"]),
        ("EN", "Sonic the Hedgehog 2", "SEGA", "Final Boss", ["Final Boss", "Sonic"]),
        ("EN", "Castlevania: Aria of Sorrow", "GBA", "Boss: Death", ["Death", "Castlevania"]),
        ("EN", "Metroid Fusion", "GBA", "Boss: Nightmare", ["Nightmare", "Metroid"]),
        ("EN", "Gunstar Heroes", "SEGA", "Stage 3 Boss", ["Stage 3", "Gunstar"]),
    ]
    for lang, g, p, b, refs in boss_specs:
        add("boss_fight", lang, g, p, "BOSS", b, refs)

    # === 15 DEATHS / LAST-LIFE SITUATIONS (8 PT, 7 EN) ===
    life_specs = [
        ("PT", "Sonic the Hedgehog", "SEGA", "1 Life left", ["Sonic", "1 Life"]),
        ("PT", "Super Mario World", "SNES", "Last Life!", ["Mario", "Last Life"]),
        ("PT", "Contra", "NES", "1UP remaining", ["Contra", "1UP"]),
        ("PT", "Ninja Gaiden", "NES", "Lives: 1", ["Ninja Gaiden", "Lives"]),
        ("PT", "Mega Man X", "SNES", "Low Energy", ["Mega Man", "Low Energy"]),
        ("PT", "Donkey Kong Country", "SNES", "1 Life left", ["Donkey Kong", "1 Life"]),
        ("PT", "Streets of Rage 2", "SEGA", "Critical HP", ["Streets", "Critical"]),
        ("PT", "Breath of Fire II", "SNES", "HP 12/180", ["Breath", "12/180"]),
        ("EN", "Sonic the Hedgehog 2", "SEGA", "0 Rings - 1 Life", ["Sonic", "Rings"]),
        ("EN", "Super Metroid", "SNES", "Low Energy", ["Metroid", "Low Energy"]),
        ("EN", "The Legend of Zelda: A Link to the Past", "SNES", "1 Heart left", ["Zelda", "Heart"]),
        ("EN", "Super Ghouls'n Ghosts", "SNES", "Last Life!", ["Ghouls", "Last Life"]),
        ("EN", "Battletoads", "NES", "Lives: 1", ["Battletoads", "Lives"]),
        ("EN", "Castlevania", "NES", "1 Life left", ["Castlevania", "1 Life"]),
        ("EN", "Metal Storm", "NES", "Critical HP", ["Metal Storm", "Critical"]),
    ]
    for lang, g, p, ls, refs in life_specs:
        add("death_last_life", lang, g, p, "LIFE", ls, refs)

    # === 15 DISCOVERIES / SECRETS (8 PT, 7 EN) ===
    disc_specs = [
        ("PT", "Monica no Castelo do Dragao", "SMS", "QUIET", "Adaptacao da TecToy de Wonder Boy no Brasil", ["Monica", "TecToy", "Wonder Boy"]),
        ("PT", "Super Mario World", "SNES", "ZONE", "Star Road", ["Star Road", "Mario"]),
        ("PT", "Chrono Trigger", "SNES", "ZONE", "Zeal Palace", ["Zeal", "Chrono"]),
        ("PT", "Mega Man X", "SNES", "QUIET", "Capsula secreta do Hadouken na fase do Armored Armadillo", ["Mega Man", "Hadouken"]),
        ("PT", "Contra", "NES", "QUIET", "Codigo Konami libera 30 vidas logo na tela inicial", ["Contra", "Konami"]),
        ("PT", "Breath of Fire II", "SNES", "ZONE", "Gate Village", ["Gate Village", "Breath"]),
        ("PT", "Super Metroid", "SNES", "ZONE", "Wrecked Ship", ["Wrecked Ship", "Metroid"]),
        ("PT", "Top Gear", "SNES", "QUIET", "Trilha de Barry Leitch virou hino nas locadoras do Brasil", ["Top Gear", "Barry Leitch", "locadoras"]),
        ("EN", "Super Mario Bros. 3", "NES", "QUIET", "Hidden Warp Whistles let you skip straight to World 8", ["Mario", "Warp"]),
        ("EN", "Super Metroid", "SNES", "QUIET", "Crystal Flash refills all energy with power bombs", ["Metroid", "Crystal Flash"]),
        ("EN", "Final Fantasy VI", "SNES", "QUIET", "Wait for Shadow on the Floating Continent to save him", ["Final Fantasy", "Shadow"]),
        ("EN", "Castlevania: Aria of Sorrow", "GBA", "ZONE", "Clock Tower", ["Clock Tower", "Castlevania"]),
        ("EN", "The Legend of Zelda: A Link to the Past", "SNES", "ZONE", "Dark World", ["Dark World", "Zelda"]),
        ("EN", "Sonic the Hedgehog", "SEGA", "ZONE", "Green Hill Zone Act 1", ["Green Hill", "Sonic"]),
        ("EN", "Chrono Trigger", "SNES", "QUIET", "Over 12 alternate endings depending on when you fight Lavos", ["Chrono", "Lavos", "endings"]),
    ]
    for lang, g, p, tag, ctx, refs in disc_specs:
        add("discovery_secret", lang, g, p, tag, ctx, refs)

    # === 15 GAME RECOMMENDATIONS (<NEXT>) (8 PT, 7 EN) ===
    next_specs = [
        ("PT", "Streets of Rage 2", "Road Rash II", "SEGA", "Corrida de motos com porrada na estrada", ["Streets of Rage 2", "Road Rash"]),
        ("PT", "Super Mario World", "Donkey Kong Country", "SNES", "Plataforma 16-bit com ritmo impecavel e trilha lendaria", ["Mario", "Donkey Kong"]),
        ("PT", "Chrono Trigger", "Final Fantasy VI", "SNES", "RPG epico com elenco memoravel e drama intenso", ["Chrono", "Final Fantasy"]),
        ("PT", "Top Gear", "OutRun", "SEGA", "Corrida arcade de pura velocidade e musica marcante", ["Top Gear", "OutRun"]),
        ("PT", "Mega Man X", "Gunstar Heroes", "SEGA", "Acao frenetica com combinacoes absurdas de armas", ["Mega Man", "Gunstar"]),
        ("PT", "Sonic the Hedgehog", "Sparkster", "SEGA", "Plataforma veloz com jetpack e chefes criativos", ["Sonic", "Sparkster"]),
        ("PT", "Breath of Fire II", "Golden Sun", "GBA", "JRPG classico com sistema de Djinns e masmorras criativas", ["Breath", "Golden Sun"]),
        ("PT", "Super Metroid", "Castlevania: Aria of Sorrow", "GBA", "Exploracao profunda com sistema de absorcao de almas", ["Metroid", "Aria"]),
        ("EN", "Super Metroid", "Metroid Fusion", "GBA", "Tense sci-fi exploration stalked by the deadly SA-X", ["Super Metroid", "Fusion"]),
        ("EN", "The Legend of Zelda: A Link to the Past", "Illusion of Gaia", "SNES", "Action RPG adventure across mysterious ancient ruins", ["Zelda", "Illusion of Gaia"]),
        ("EN", "Contra", "Metal Slug Advance", "GBA", "Relentless run-and-gun action packed with explosions", ["Contra", "Metal Slug"]),
        ("EN", "Super Mario Kart", "F-Zero", "SNES", "Blistering futuristic Mode 7 speed on lethal tracks", ["Mario Kart", "F-Zero"]),
        ("EN", "Ninja Gaiden", "Shinobi III", "SEGA", "Razor-sharp 16-bit ninja action and acrobatics", ["Ninja Gaiden", "Shinobi"]),
        ("EN", "EarthBound", "Chrono Trigger", "SNES", "Unforgettable time-travel RPG with zero filler", ["EarthBound", "Chrono Trigger"]),
        ("EN", "Castlevania: Circle of the Moon", "Super Castlevania IV", "SNES", "Eight-way whip mastery and haunting Gothic atmosphere", ["Circle", "Castlevania IV"]),
    ]
    for lang, src, dst, p, ctx, refs in next_specs:
        prompt = f"<{lang}> {src} -> {dst} | {p} | <NEXT> | {ctx} <OUT>"
        add("game_recommendation", lang, f"{src} -> {dst}", p, "NEXT", ctx, refs, extra_prompt=prompt)

    # === 10 GAME-START REACTIONS (<START>) (5 PT, 5 EN) ===
    start_specs = [
        ("PT", "Super Mario World", "SNES", "A estreia de Yoshi e saidas secretas", ["Mario", "Yoshi"]),
        ("PT", "Top Gear", "SNES", "Corrida arcade lendaria das locadoras brasileiras", ["Top Gear"]),
        ("PT", "Chrono Trigger", "SNES", "Viagem no tempo sem enrolacao com equipe dos sonhos", ["Chrono Trigger"]),
        ("PT", "Streets of Rage 2", "SEGA", "Porradaria 16-bit perfeita com trilha de Yuzo Koshiro", ["Streets of Rage"]),
        ("PT", "Pokemon FireRed", "GBA", "Remake definitivo de Kanto no Game Boy Advance", ["Pokemon", "FireRed"]),
        ("EN", "Streets of Rage 2", "SEGA", "Iconic 16-bit beat em up with Yuzo Koshiro soundtrack", ["Streets of Rage"]),
        ("EN", "Super Metroid", "SNES", "Atmospheric sci-fi labyrinth that defined Metroidvania", ["Super Metroid"]),
        ("EN", "Castlevania: Aria of Sorrow", "GBA", "Tight Gothic exploration with Tactical Soul absorption", ["Castlevania", "Aria"]),
        ("EN", "Metal Storm", "NES", "Gravity-flipping mecha action ahead of its time", ["Metal Storm"]),
        ("EN", "The Legend of Zelda: The Minish Cap", "GBA", "Charming Capcom Zelda adventure shrinking to tiny worlds", ["Zelda", "Minish Cap"]),
    ]
    for lang, g, p, ctx, refs in start_specs:
        add("game_start", lang, g, p, "START", ctx, refs)

    assert len(events) == 100, f"Expected 100 events, got {len(events)}"
    return events


def inspect_model_headers(model_path: Path, tok_path: Path) -> dict:
    """Verify binary PLE\0 + CTK1 headers and compute exact parameter count."""
    mb = model_path.read_bytes()
    magic, ver, hdr_bytes, flags, vocab, out_vocab = struct.unpack_from("<IIIIII", mb, 0)
    d_model, n_layers, n_heads, ffn_hidden, ple_dim, seq_len, group_size = struct.unpack_from("<7i", mb, 24)
    rope_theta = struct.unpack_from("<f", mb, 52)[0]
    assert magic == 0x00454C50, f"Invalid PLE magic: {hex(magic)}"

    tb = tok_path.read_bytes()
    tmagic, tvocab, tbos, teos, tout = struct.unpack_from("<4sIIII", tb, 0)
    assert tmagic == b"CTK1", f"Invalid CTK1 magic: {tmagic!r}"
    assert tvocab == vocab, f"Tokenizer vocab {tvocab} != model vocab {vocab}"

    # Exact TinyLM(arm="ple") parameter count (tied head)
    tok_emb = vocab * d_model
    ple_model_proj = d_model * (n_layers * ple_dim)
    ple_proj_norm = ple_dim
    ple_table = vocab * (n_layers * ple_dim)
    per_layer = (
        d_model                           # attn_norm
        + (3 * d_model) * d_model         # attn.qkv
        + d_model * d_model               # attn.proj
        + d_model                         # ffn_norm
        + ffn_hidden * d_model            # ffn.gate
        + ffn_hidden * d_model            # ffn.up
        + d_model * ffn_hidden            # ffn.down
        + ple_dim * d_model               # ple_gate
        + d_model * ple_dim               # ple_proj
        + d_model                         # ple_norm
    )
    out_norm = d_model
    total_params = tok_emb + ple_model_proj + ple_proj_norm + ple_table + n_layers * per_layer + out_norm
    ple_table_params = ple_table
    active_per_step_params = total_params - tok_emb - ple_table_params

    return {
        "model_path": str(model_path),
        "tok_path": str(tok_path),
        "model_sha256": hashlib.sha256(mb).hexdigest()[:16],
        "tok_sha256": hashlib.sha256(tb).hexdigest()[:16],
        "model_bytes": len(mb),
        "tok_bytes": len(tb),
        "total_disk_mb": round((len(mb) + len(tb)) / (1024 * 1024), 3),
        "format_version": ver,
        "flags": flags,
        "tied_head": bool(flags & 1),
        "quantization": f"4-bit symmetric group-{group_size} + fp16 scales",
        "vocab_size": vocab,
        "out_vocab": out_vocab,
        "tok_vocab_size": tvocab,
        "d_model": d_model,
        "n_layers": n_layers,
        "n_heads": n_heads,
        "ffn_hidden": ffn_hidden,
        "ple_dim": ple_dim,
        "seq_len": seq_len,
        "group_size": group_size,
        "rope_theta": rope_theta,
        "total_params": total_params,
        "total_params_m": round(total_params / 1e6, 2),
        "ple_lookup_params_m": round(ple_table_params / 1e6, 2),
        "active_compute_params_m": round(active_per_step_params / 1e6, 2),
    }


def compile_harnesses() -> tuple[Path, Path | None]:
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    c_path = OUT_DIR / "bench_couch_blind.c"
    mac_bin = OUT_DIR / "bench_couch_blind_mac"
    mips_bin = OUT_DIR / "bench_couch_blind_mips"
    c_path.write_text(BENCH_C_SRC, encoding="utf-8")

    subprocess.run([
        "clang", "-O2",
        f"-I{ROOT / 'third_party/esp32-ai/runtime'}",
        f"-I{ROOT / 'tools'}",
        str(c_path), "-lm", "-o", str(mac_bin),
    ], check=True)

    zig_bin = shutil.which("zig") or ("/opt/homebrew/bin/zig" if Path("/opt/homebrew/bin/zig").exists() else None)
    mips_ok: Path | None = None
    if zig_bin:
        subprocess.run([
            zig_bin, "cc", "-target", "mipsel-linux-gnueabihf.2.17",
            "-mcpu=mips32r2", "-mnan=legacy", "-mfp32", "-O2", "-Wl,-s",
            f"-I{ROOT / 'third_party/esp32-ai/runtime'}",
            f"-I{ROOT / 'tools'}",
            str(c_path), "-lm", "-o", str(mips_bin),
        ], check=True)
        mips_ok = mips_bin
    return mac_bin, mips_ok


# === Deterministic Penalty & Scoring Engine ===

CORPORATE_PATTERNS = [
    r"\beita\b", r"\bjoga seguro\b", r"\brespira fundo\b", r"\baplausos do sofa\b",
    r"\bajeita a postura\b", r"\bmodo sofa\b", r"\bvoce consegue\b",
    r"\brespira\b", r"\bfoco e calma\b", r"\btake a deep breath\b",
    r"\bplay it safe\b", r"\bgreat job\b", r"\bwell done!\b", r"\bkeep up the good work\b",
    r"\bofficial achievement\b", r"\bcongratulations on\b", r"\bamazing journey\b",
]

AUTH_PT_MARKERS = [
    r"\bputa\b", r"\bcaralho\b", r"\bporra\b", r"\bfoda\b", r"\bferrou\b",
    r"\bbrabo\b", r"\bbraba\b", r"\bamass\w*\b", r"\bpedrada\b", r"\bclutch\b",
    r"\btryhard\b", r"\bdesgracado\b", r"\bmano\b", r"\bjogaco\b", r"\bmonstro\b",
    r"\blendari\w*\b", r"\bquebra\b", r"\barrebenta\b", r"\bdesce a lenha\b",
    r"\bvacila\b", r"\bazedou\b", r"\bmete bronca\b", r"\bpau quebrar\b",
    r"\bbicho pega\b", r"\bdeu ruim\b", r"\blinho\b", r"\blocadora\b", r"\bsem do\b",
    r"\bpapo reto\b", r"\bparada\b", r"\bbora\b", r"\bsolta o dedo\b", r"\bna raca\b",
]

AUTH_EN_MARKERS = [
    r"\bbanger\b", r"\bhell yeah\b", r"\bshit\b", r"\bcrap\b", r"\bdamn\b",
    r"\bcracked\b", r"\bwreck\w*\b", r"\bclutch\b", r"\btryhard\b", r"\block in\b",
    r"\bslaps\b", r"\bgod[- ]tier\b", r"\bstraight fire\b", r"\bsick\b", r"\bbeast\b",
    r"\bstomp\b", r"\bbastard\b", r"\bbrutal\b", r"\bchoke\b", r"\btoast\b",
    r"\bzero mercy\b", r"\bshadow realm\b", r"\bnasty\b", r"\bgoes hard\b",
    r"\bhood classic\b", r"\bmelt\b", r"\bspeedrunner\b", r"\bwild\b",
]

PT_STOP_IN_EN = [
    r"\bpra\b", r"\bmano\b", r"\bbora\b", r"\bporra\b", r"\bcaralho\b", r"\bchefao\b",
    r"\bfoda\b", r"\bpedrada\b", r"\bdesgracado\b", r"\bagora\b", r"\besse\b",
    r"\bessa\b", r"\bvoce\b", r"\bnao\b", r"\bta\b", r"\bcom\b", r"\bsem\b",
    r"\bconquista\b", r"\bultima vida\b", r"\bdepois de\b",
]

EN_STOP_IN_PT = [
    r"\bstraight fire\b", r"\bhell yeah\b", r"\babsolute banger\b", r"\bholy shit\b",
    r"\bshadow realm\b", r"\blet's wreck\b", r"\byou've got\b", r"\byou're\b",
    r"\bdoesn't\b", r"\bwatch out\b", r"\btime to stomp\b", r"\bshow zero mercy\b",
    r"\bcrushing it\b", r"\bnothing beats\b", r"\bsolid grind\b",
]


def tokenize_words(text: str) -> list[str]:
    return re.findall(r"[a-z0-9']+", text.lower())


def distinct_n(texts: list[str], n: int) -> float:
    total = 0
    uniq = set()
    for t in texts:
        toks = tokenize_words(t)
        if len(toks) < n:
            continue
        for i in range(len(toks) - n + 1):
            total += 1
            uniq.add(tuple(toks[i : i + n]))
    return round(len(uniq) / total, 4) if total else 0.0


def opening_sig(text: str, k: int = 3) -> str:
    toks = tokenize_words(text)
    return " ".join(toks[:k])


def analyze_output(ev: dict, text: str) -> dict:
    low = text.lower()
    words = tokenize_words(text)
    char_len = len(text)
    word_len = len(words)

    # 1. Malformed / broken
    ctrl_leak = ("<" in text) or (">" in text)
    too_short = char_len < 15 or word_len < 3
    truncated = bool(text) and (text[-1] not in ".!?\"'" and (word_len >= 18 or char_len >= 145))
    repeated_word = bool(re.search(r"\b([a-z]{3,})\s+\1\b", low))
    unbalanced_quote = (text.count("'") % 2 == 1 and not re.search(r"\b\w+'\w+\b", text))

    # 2. Corporate / artificial tone
    corp_hits = [p for p in CORPORATE_PATTERNS if re.search(p, low)]

    # 3. Context / reference accuracy
    ref_found = False
    for r in ev["expected_refs"]:
        rl = r.lower()
        if rl in low:
            ref_found = True
            break
        # Check multi-word ref tokens
        rtoks = [w for w in tokenize_words(rl) if len(w) >= 4]
        if rtoks and any(w in low for w in rtoks):
            ref_found = True
            break

    # 4. Language mixing (excluding prompt proper nouns!)
    stripped = low
    for r in ev["expected_refs"] + [ev["game"], ev["context"]]:
        if len(r) >= 4:
            stripped = stripped.replace(r.lower(), " ")
    lang_mix = []
    if ev["language"] == "EN":
        lang_mix = [p for p in PT_STOP_IN_EN if re.search(p, stripped)]
    else:
        lang_mix = [p for p in EN_STOP_IN_PT if re.search(p, stripped)]

    # 5. Authentic gamer voice markers
    auth_pats = AUTH_PT_MARKERS if ev["language"] == "PT" else AUTH_EN_MARKERS
    auth_hits = sum(1 for p in auth_pats if re.search(p, low))

    # 6. Conciseness (sweet spot 30..115 chars for 3-line 640x480 R36HD overlay)
    too_long = char_len > 135 or word_len > 26

    # Per-output deterministic quality micro-score (for selecting best/worst examples transparently)
    q = 5.0
    if auth_hits >= 1:
        q += 2.0
    if auth_hits >= 2:
        q += 0.8
    if ref_found:
        q += 1.5
    else:
        q -= 2.5
    if 32 <= char_len <= 115:
        q += 0.7
    elif too_long:
        q -= 1.0
    if corp_hits:
        q -= 3.0
    if lang_mix:
        q -= 2.5
    if ctrl_leak or too_short:
        q -= 4.0
    if truncated or repeated_word:
        q -= 1.5

    return {
        "char_len": char_len,
        "word_len": word_len,
        "ctrl_leak": ctrl_leak,
        "too_short": too_short,
        "truncated": truncated,
        "repeated_word": repeated_word,
        "unbalanced_quote": unbalanced_quote,
        "corp_hits": corp_hits,
        "ref_found": ref_found,
        "lang_mix": lang_mix,
        "auth_hits": auth_hits,
        "too_long": too_long,
        "micro_quality": round(max(1.0, min(10.0, q)), 2),
    }


def run_model_benchmark(mac_bin: Path, model_id: str, model_path: Path, tok_path: Path, events: list[dict]) -> dict:
    hdr = inspect_model_headers(model_path, tok_path)
    tsv_path = OUT_DIR / f"prompts_{model_id}.tsv"
    ev_by_id = {e["event_id"]: e for e in events}
    with open(tsv_path, "w", encoding="utf-8") as f:
        for ev in events:
            for sd in SEEDS:
                f.write(f"{ev['event_id']}\t{sd}\t{ev['prompt']}\n")

    proc = subprocess.run(
        [str(mac_bin), str(model_path), str(tok_path), str(tsv_path), str(TEMP), str(MAX_NEW_TOKENS)],
        capture_output=True, text=True, check=True,
    )

    c_meta = {}
    peak_rss_bytes = 0
    rows = []
    for line in proc.stdout.splitlines():
        parts = line.split("\t")
        if parts[0] == "META":
            for kv in parts[1:]:
                k, v = kv.split("=", 1)
                c_meta[k] = int(v)
        elif parts[0] == "RUSAGE":
            for kv in parts[1:]:
                k, v = kv.split("=", 1)
                if k == "peak_rss_bytes":
                    peak_rss_bytes = int(v)
        elif parts[0] == "OUT":
            eid, sd, ms_s, n_s = parts[1], int(parts[2]), float(parts[3]), int(parts[4])
            phrase = parts[5] if len(parts) > 5 else ""
            ev = ev_by_id[eid]
            diag = analyze_output(ev, phrase)
            rows.append({
                "model_id": model_id,
                "event_id": eid,
                "category": ev["category"],
                "language": ev["language"],
                "game": ev["game"],
                "platform": ev["platform"],
                "prompt": ev["prompt"],
                "seed": sd,
                "latency_ms_mac_arm64": round(ms_s, 3),
                "char_len": n_s,
                "generated_phrase": phrase,
                "diag": diag,
            })

    assert len(rows) == 1000, f"{model_id}: expected 1000 outputs, got {len(rows)}"

    # Latency stats (strictly labeled as macOS arm64 host!)
    lats = sorted(r["latency_ms_mac_arm64"] for r in rows)
    p95 = lats[int(0.95 * (len(lats) - 1))]
    lat_stats = {
        "host_arch": "macOS_arm64_M2_C99_O2_NOT_R36HD",
        "avg_ms": round(sum(lats) / len(lats), 2),
        "median_ms": round(statistics.median(lats), 2),
        "p95_ms": round(p95, 2),
        "min_ms": round(lats[0], 2),
        "max_ms": round(lats[-1], 2),
    }

    # Diversity metrics (Section 7)
    phrases = [r["generated_phrase"] for r in rows]
    norm_phrases = [re.sub(r"\s+", " ", p.strip().lower()) for p in phrases]
    uniq_phrases = len(set(norm_phrases))
    dup_pct = round((len(norm_phrases) - uniq_phrases) / len(norm_phrases) * 100.0, 2)

    openings = [opening_sig(p, 3) for p in phrases]
    uniq_openings = len(set(openings))

    per_event_unique = []
    per_event_openings = []
    by_ev: dict[str, list[str]] = {}
    for r in rows:
        by_ev.setdefault(r["event_id"], []).append(r["generated_phrase"])
    for eid, plist in by_ev.items():
        per_event_unique.append(len(set(p.strip().lower() for p in plist)))
        per_event_openings.append(len(set(opening_sig(p, 3) for p in plist)))

    diversity = {
        "total_outputs": len(rows),
        "unique_phrases": uniq_phrases,
        "unique_phrase_ratio": round(uniq_phrases / len(rows), 4),
        "duplicate_output_pct": dup_pct,
        "unique_openings_3w": uniq_openings,
        "unique_opening_ratio": round(uniq_openings / len(rows), 4),
        "distinct_1": distinct_n(phrases, 1),
        "distinct_2": distinct_n(phrases, 2),
        "distinct_3": distinct_n(phrases, 3),
        "per_event_seed_unique_mean_out_of_10": round(sum(per_event_unique) / len(per_event_unique), 2),
        "per_event_seed_unique_median_out_of_10": round(statistics.median(per_event_unique), 2),
        "per_event_seed_unique_min_out_of_10": min(per_event_unique),
        "per_event_opening_unique_mean_out_of_10": round(sum(per_event_openings) / len(per_event_openings), 2),
        "top_10_repeated_phrases": Counter(norm_phrases).most_common(10),
        "top_10_repeated_openings": Counter(openings).most_common(10),
    }

    # Failure & Penalty counts
    n_corp = sum(1 for r in rows if r["diag"]["corp_hits"])
    n_noref = sum(1 for r in rows if not r["diag"]["ref_found"])
    n_mix = sum(1 for r in rows if r["diag"]["lang_mix"])
    n_ctrl = sum(1 for r in rows if r["diag"]["ctrl_leak"])
    n_short = sum(1 for r in rows if r["diag"]["too_short"])
    n_trunc = sum(1 for r in rows if r["diag"]["truncated"])
    n_repw = sum(1 for r in rows if r["diag"]["repeated_word"])
    n_long = sum(1 for r in rows if r["diag"]["too_long"])
    n_auth = sum(1 for r in rows if r["diag"]["auth_hits"] >= 1)
    n_auth2 = sum(1 for r in rows if r["diag"]["auth_hits"] >= 2)
    avg_chars = round(sum(r["diag"]["char_len"] for r in rows) / len(rows), 1)

    failures = {
        "corporate_language_count": n_corp,
        "missing_reference_count": n_noref,
        "language_mixing_count": n_mix,
        "control_token_leak_count": n_ctrl,
        "too_short_or_empty_count": n_short,
        "truncated_ending_count": n_trunc,
        "repeated_word_stutter_count": n_repw,
        "too_long_over_135c_count": n_long,
        "authentic_voice_rate_pct": round(n_auth / len(rows) * 100.0, 2),
        "strong_voice_rate_pct": round(n_auth2 / len(rows) * 100.0, 2),
        "avg_char_len": avg_chars,
    }

    # Transparent 1–10 Rubric Scoring (Section 5 weights)
    # 1. Authentic gamer voice (25%)
    auth_rate = n_auth / len(rows)
    corp_rate = n_corp / len(rows)
    s_voice = max(1.0, min(10.0, 1.5 + 8.5 * auth_rate - 8.0 * corp_rate))

    # 2. Natural language fluency (20%)
    malformed_rate = (n_ctrl + n_short + n_trunc + n_repw) / len(rows)
    mix_rate = n_mix / len(rows)
    s_fluency = max(1.0, min(10.0, 9.6 - 18.0 * malformed_rate - 12.0 * mix_rate))

    # 3. Humor and personality (20%)
    # Combines strong personality voice + non-corporate + non-repetitive delivery
    seed_div_norm = min(1.0, diversity["per_event_seed_unique_mean_out_of_10"] / 8.5)
    s_humor = max(1.0, min(10.0, 1.5 + 5.5 * auth_rate + 2.5 * seed_div_norm - 7.0 * corp_rate))

    # 4. Contextual relevance (15%)
    ref_rate = 1.0 - (n_noref / len(rows))
    s_context = max(1.0, min(10.0, 1.0 + 9.0 * ref_rate - 6.0 * mix_rate))

    # 5. Phrase diversity (15%)
    # Weighted blend of per-event seed uniqueness, opening uniqueness, and distinct-2
    open_div_norm = min(1.0, diversity["per_event_opening_unique_mean_out_of_10"] / 8.0)
    d2_norm = min(1.0, diversity["distinct_2"] / 0.35)
    s_diversity = max(1.0, min(10.0, 1.0 + 4.5 * seed_div_norm + 3.0 * open_div_norm + 1.5 * d2_norm))

    # 6. Conciseness (5%)
    in_sweet_spot = sum(1 for r in rows if 28 <= r["diag"]["char_len"] <= 115) / len(rows)
    s_concise = max(1.0, min(10.0, 2.0 + 8.0 * in_sweet_spot - 5.0 * (n_long / len(rows))))

    raw_weighted = (
        0.25 * s_voice
        + 0.20 * s_fluency
        + 0.20 * s_humor
        + 0.15 * s_context
        + 0.15 * s_diversity
        + 0.05 * s_concise
    )

    # Explicit additional penalties (Section 5)
    pen_dup = max(0.0, (dup_pct - 25.0) * 0.02)             # repeated identical phrases
    pen_corp = corp_rate * 2.5                               # corporate language
    pen_noref = (n_noref / len(rows)) * 1.5                  # wrong/missing game/ach ref
    pen_mix = mix_rate * 2.0                                 # unnatural PT/EN mixing
    pen_malf = malformed_rate * 2.5                          # malformed/truncated/stutter
    total_penalty = round(pen_dup + pen_corp + pen_noref + pen_mix + pen_malf, 3)
    final_score = round(max(1.0, min(10.0, raw_weighted - total_penalty)), 2)

    scores = {
        "authentic_gamer_voice_25": round(s_voice, 2),
        "natural_language_fluency_20": round(s_fluency, 2),
        "humor_and_personality_20": round(s_humor, 2),
        "contextual_relevance_15": round(s_context, 2),
        "phrase_diversity_15": round(s_diversity, 2),
        "conciseness_5": round(s_concise, 2),
        "raw_weighted_score": round(raw_weighted, 2),
        "penalties": {
            "duplicate_penalty": round(pen_dup, 3),
            "corporate_penalty": round(pen_corp, 3),
            "missing_ref_penalty": round(pen_noref, 3),
            "lang_mix_penalty": round(pen_mix, 3),
            "malformed_penalty": round(pen_malf, 3),
            "total_penalty": total_penalty,
        },
        "final_automated_score_10": final_score,
        "note": "Automated deterministic rubric score; must be paired with blinded human review (blind_human_eval_sample.md).",
    }

    # Per-language breakdown
    by_lang = {}
    for lg in ("PT", "EN"):
        lr = [r for r in rows if r["language"] == lg]
        lp = [r["generated_phrase"] for r in lr]
        by_lang[lg] = {
            "count": len(lr),
            "unique_phrase_ratio": round(len(set(p.strip().lower() for p in lp)) / len(lr), 4),
            "distinct_2": distinct_n(lp, 2),
            "authentic_voice_pct": round(sum(1 for r in lr if r["diag"]["auth_hits"] >= 1) / len(lr) * 100.0, 2),
            "corporate_count": sum(1 for r in lr if r["diag"]["corp_hits"]),
            "missing_ref_count": sum(1 for r in lr if not r["diag"]["ref_found"]),
            "lang_mix_count": sum(1 for r in lr if r["diag"]["lang_mix"]),
            "truncated_count": sum(1 for r in lr if r["diag"]["truncated"]),
        }

    # Per-category breakdown
    by_cat = {}
    for cat in ("achievement_unlock", "boss_fight", "death_last_life", "discovery_secret", "game_recommendation", "game_start"):
        cr = [r for r in rows if r["category"] == cat]
        cp = [r["generated_phrase"] for r in cr]
        c_by_ev: dict[str, list[str]] = {}
        for r in cr:
            c_by_ev.setdefault(r["event_id"], []).append(r["generated_phrase"].strip().lower())
        by_cat[cat] = {
            "events": len(c_by_ev),
            "outputs": len(cr),
            "seed_unique_mean_out_of_10": round(sum(len(set(v)) for v in c_by_ev.values()) / len(c_by_ev), 2),
            "distinct_2": distinct_n(cp, 2),
            "missing_ref_count": sum(1 for r in cr if not r["diag"]["ref_found"]),
            "lang_mix_count": sum(1 for r in cr if r["diag"]["lang_mix"]),
            "corporate_count": sum(1 for r in cr if r["diag"]["corp_hits"]),
        }

    # Best and worst reactions (unmodified raw outputs!)
    sorted_best = sorted(rows, key=lambda r: (-r["diag"]["micro_quality"], -r["diag"]["auth_hits"], abs(r["diag"]["char_len"] - 72)))
    sorted_worst = sorted(rows, key=lambda r: (r["diag"]["micro_quality"], -len(r["diag"]["lang_mix"]), -len(r["diag"]["corp_hits"])))

    seen_b = set()
    best_examples = []
    for r in sorted_best:
        if r["event_id"] in seen_b:
            continue
        seen_b.add(r["event_id"])
        best_examples.append({
            "event_id": r["event_id"], "category": r["category"], "language": r["language"],
            "game": r["game"], "seed": r["seed"], "phrase": r["generated_phrase"],
            "micro_quality": r["diag"]["micro_quality"],
        })
        if len(best_examples) >= 8:
            break

    seen_w = set()
    worst_examples = []
    for r in sorted_worst:
        if r["event_id"] in seen_w:
            continue
        seen_w.add(r["event_id"])
        reasons = []
        d = r["diag"]
        if d["corp_hits"]: reasons.append("corporate_tone")
        if d["lang_mix"]: reasons.append("pt_en_mix")
        if not d["ref_found"]: reasons.append("missing_game_or_event_ref")
        if d["ctrl_leak"]: reasons.append("control_token_leak")
        if d["too_short"]: reasons.append("too_short")
        if d["truncated"]: reasons.append("truncated")
        if d["repeated_word"]: reasons.append("word_stutter")
        if d["too_long"]: reasons.append("over_135_chars")
        worst_examples.append({
            "event_id": r["event_id"], "category": r["category"], "language": r["language"],
            "game": r["game"], "seed": r["seed"], "phrase": r["generated_phrase"],
            "micro_quality": d["micro_quality"], "flags": reasons,
        })
        if len(worst_examples) >= 8:
            break

    return {
        "model_id": model_id,
        "header": hdr,
        "runtime": {
            "scratch_bytes": c_meta.get("scratch", 0),
            "scratch_mb": round(c_meta.get("scratch", 0) / (1024 * 1024), 3),
            "mmap_bytes": c_meta.get("mmap", 0),
            "mmap_mb": round(c_meta.get("mmap", 0) / (1024 * 1024), 3),
            "peak_rss_mac_bytes": peak_rss_bytes,
            "peak_rss_mac_mb": round(peak_rss_bytes / (1024 * 1024), 2),
        },
        "latency_mac_arm64": lat_stats,
        "diversity": diversity,
        "failures": failures,
        "scores": scores,
        "by_language": by_lang,
        "by_category": by_cat,
        "best_examples": best_examples,
        "worst_examples": worst_examples,
        "rows": rows,
    }


def generate_blind_human_packet(events: list[dict], res_a: dict, res_b: dict) -> tuple[str, dict]:
    """Create a randomized, model-blinded 30-event evaluation packet comparing 8.38M-based vs 15.42M-based."""
    rng = random.Random(20261213)
    by_cat: dict[str, list[dict]] = {}
    for ev in events:
        by_cat.setdefault(ev["category"], []).append(ev)

    chosen = []
    for cat in ("achievement_unlock", "boss_fight", "death_last_life", "discovery_secret", "game_recommendation", "game_start"):
        pool = by_cat[cat]
        pt_pool = [e for e in pool if e["language"] == "PT"]
        en_pool = [e for e in pool if e["language"] == "EN"]
        chosen.extend(pt_pool[:3])
        chosen.extend(en_pool[:2])

    a_map: dict[str, list[dict]] = {}
    b_map: dict[str, list[dict]] = {}
    for r in res_a["rows"]:
        a_map.setdefault(r["event_id"], []).append(r)
    for r in res_b["rows"]:
        b_map.setdefault(r["event_id"], []).append(r)

    key = []
    lines = [
        "# Blind Human Evaluation Packet — Curator Couch Friend",
        "",
        "> **Instructions for Human Reviewer:** For each event below, **Model X** and **Model Y** are randomly assigned per item.",
        "> Score each model 1–10 on: Authentic Gamer Voice (25%), Fluency (20%), Humor/Personality (20%), Context (15%), Diversity (15%), Conciseness (5%), then mark your winner (`X`, `Y`, or `Tie`).",
        "> Do NOT open `blind_eval_key.json` until you finish scoring!",
        "",
    ]

    for idx, ev in enumerate(chosen, 1):
        flip = rng.choice([False, True])
        x_id, y_id = (res_b["model_id"], res_a["model_id"]) if flip else (res_a["model_id"], res_b["model_id"])
        x_rows = (b_map if flip else a_map)[ev["event_id"]][:3]
        y_rows = (a_map if flip else b_map)[ev["event_id"]][:3]
        key.append({
            "item": idx,
            "event_id": ev["event_id"],
            "Model_X": x_id,
            "Model_Y": y_id,
        })
        lines.append(f"## Item {idx:02d} — `{ev['event_id']}` ({ev['category']} · {ev['language']})")
        lines.append(f"- **Context:** `{ev['game']}` ({ev['platform']}) — `{ev['context']}`")
        lines.append("")
        lines.append("**Model X (3 seeds):**")
        for r in x_rows:
            lines.append(f"  - `{r['generated_phrase']}`")
        lines.append("")
        lines.append("**Model Y (3 seeds):**")
        for r in y_rows:
            lines.append(f"  - `{r['generated_phrase']}`")
        lines.append("")
        lines.append("- **Human Score X (1–10):** `___` | **Human Score Y (1–10):** `___` | **Winner (`X`/`Y`/`Tie`):** `___`")
        lines.append("")

    return "\n".join(lines), {"items": key}


def make_report(events: list[dict], results: list[dict], mips_bin: Path | None) -> tuple[str, dict]:
    by_id = {r["model_id"]: r for r in results}
    m8 = by_id["couch_8.38M"]
    m16 = by_id["couch_15.42M"]

    score_delta = round(m16["scores"]["final_automated_score_10"] - m8["scores"]["final_automated_score_10"], 2)
    div_delta = round(m16["diversity"]["per_event_seed_unique_mean_out_of_10"] - m8["diversity"]["per_event_seed_unique_mean_out_of_10"], 2)
    lat_ratio = round(m16["latency_mac_arm64"]["avg_ms"] / max(0.01, m8["latency_mac_arm64"]["avg_ms"]), 2)
    size_ratio = round(m16["header"]["total_disk_mb"] / max(0.01, m8["header"]["total_disk_mb"]), 2)
    scratch_ratio = round(m16["runtime"]["scratch_mb"] / max(0.01, m8["runtime"]["scratch_mb"]), 2)

    same_corpus = Path(m8["header"]["model_path"]).name == "curator_couch_llm_8m.bin"
    if same_corpus:
        if score_delta >= 0.45:
            voice_winner = "couch_15.42M"
            recommendation_summary = (
                f"**Apples-to-apples (identical 59,138-pair based-voice corpus):** `couch_15.42M` achieved a meaningful "
                f"`+{score_delta:.2f}` rubric gain over `couch_8.38M` (`{m16['scores']['final_automated_score_10']}/10` vs "
                f"`{m8['scores']['final_automated_score_10']}/10`), with `{lat_ratio}x` host latency and `{size_ratio}x` disk size."
            )
        else:
            voice_winner = "couch_8.38M"
            recommendation_summary = (
                f"**Apples-to-apples (identical 59,138-pair based-voice corpus):** **`couch_8.38M` wins overall**! "
                f"On identical data and identical two-stage C99 sampling, `couch_8.38M` scored `{m8['scores']['final_automated_score_10']}/10` "
                f"vs `{m16['scores']['final_automated_score_10']}/10` for `couch_15.42M` (delta `{score_delta:+.2f}`), while running "
                f"**`{lat_ratio}x` faster** (`{m8['latency_mac_arm64']['avg_ms']} ms` vs `{m16['latency_mac_arm64']['avg_ms']} ms` on Mac C99), "
                f"using **`{size_ratio}x` less storage** (`{m8['header']['total_disk_mb']} MB` vs `{m16['header']['total_disk_mb']} MB`), "
                f"and **`{scratch_ratio}x` less scratch RAM** (`{m8['runtime']['scratch_mb']} MB` vs `{m16['runtime']['scratch_mb']} MB`)."
            )
    else:
        voice_winner = "couch_15.42M" if score_delta >= 0.50 else ("couch_8.38M" if score_delta <= -0.15 else "inconclusive")
        recommendation_summary = (
            f"Between the two checkpoints currently on disk, `{voice_winner}` scores higher (`{m16['scores']['final_automated_score_10']}/10` "
            f"vs `{m8['scores']['final_automated_score_10']}/10`, delta `{score_delta:+.2f}`), with a corpus confound present."
        )

    def pick_samples(res: dict, lang: str, cats: list[str]) -> list[dict]:
        out = []
        for cat in cats:
            for r in res["rows"]:
                if r["language"] == lang and r["category"] == cat and r["seed"] == SEEDS[0]:
                    out.append(r)
                    break
        return out

    cats_sample = ["game_start", "death_last_life", "boss_fight", "achievement_unlock", "discovery_secret", "game_recommendation"]
    pt_8 = {r["event_id"]: r for r in pick_samples(m8, "PT", cats_sample)}
    pt_16 = {r["event_id"]: r for r in m16["rows"] if r["event_id"] in pt_8 and r["seed"] == SEEDS[0]}

    en_8 = {r["event_id"]: r for r in pick_samples(m8, "EN", cats_sample)}
    en_16 = {r["event_id"]: r for r in m16["rows"] if r["event_id"] in en_8 and r["seed"] == SEEDS[0]}

    lines = [
        "# Blind Head-to-Head Benchmark Report — Curator Couch Friend (8.38M vs 15.42M)",
        "",
        f"**Generated:** {datetime.now(timezone.utc).strftime('%Y-%m-%d %H:%M:%S UTC')}  ",
        f"**Dataset:** Fixed 100-event test suite (`25` ACH, `20` BOSS, `15` LIFE, `15` Discovery/Secret, `15` Recommendation, `10` Game Start; `52` PT-BR / `48` EN)  ",
        f"**Generations:** `10` fixed seeds × `100` events = **`1,000` unmodified outputs per model (`2,000` total)**  ",
        f"**Identical Inference Config:** C99 `tools/curator_couch_llm.h` + `tools/esp32_ai_llm.h`, `temp={TEMP}`, `max_new_tokens={MAX_NEW_TOKENS}`, `top_k=12` (token 0) / `top_k=6` (tokens 1+), identical 10 seeds  ",
        "**Production Status:** **UNMODIFIED** (no production binaries, checkpoints, SD card files, commits, or pushes were performed).",
        "",
        "---",
        "",
        "## 1. Model & Runtime Verification",
        "",
        "| Field | `couch_8.38M` (Existing Checkpoint) | `couch_15.42M` (PLE-Heavy Candidate) |",
        "|---|---:|---:|",
    ]

    def row2(label, fn):
        lines.append(f"| {label} | {fn(m8)} | {fn(m16)} |")

    row2("Checkpoint File", lambda r: f"`{Path(r['header']['model_path']).name}`")
    row2("Tokenizer File", lambda r: f"`{Path(r['header']['tok_path']).name}`")
    row2("Exact Parameter Count", lambda r: f"{r['header']['total_params']:,} ({r['header']['total_params_m']}M)")
    row2("PLE Lookup Table Params (`O(1)`)", lambda r: f"{r['header']['ple_lookup_params_m']}M")
    row2("Active Compute Params / Step", lambda r: f"{r['header']['active_compute_params_m']}M")
    row2("Dimensions (`d / L / H / FFN / PLE`)", lambda r: f"`{r['header']['d_model']} / {r['header']['n_layers']} / {r['header']['n_heads']} / {r['header']['ffn_hidden']} / {r['header']['ple_dim']}`")
    row2("Vocab / `CTK1` Tokenizer", lambda r: f"`{r['header']['vocab_size']}` (verified match)")
    row2("Context Length (`seq_len`)", lambda r: f"`{r['header']['seq_len']}`")
    row2("Quantization", lambda r: r["header"]["quantization"])
    row2("Model + Tokenizer Disk Size", lambda r: f"{r['header']['total_disk_mb']} MB")
    row2("C99 Scratch RAM (`calloc`)", lambda r: f"{r['runtime']['scratch_mb']} MB ({r['runtime']['scratch_bytes']:,} B)")
    row2("Model SHA-256 (first 16 hex)", lambda r: f"`{r['header']['model_sha256']}`")

    lines += [
        "",
        "> **Critical Compatibility & Confound Disclosure:**",
        "> - Both models passed `PLE\\0` v1 + `CTK1` header verification and ran identically through the same C99 runtime (`CTK1_MAX_VOCAB=8192`).",
        "> - **Training Corpus Difference (Confound):** The existing `couch_8.38M` checkpoint (`build/curator_couch_llm.bin`, built `2026-12-13 07:21`) was trained on the earlier v8.2 corpus (which contained corporate-friendly phrasing like `\"Eita\"`, `\"Respira fundo e joga seguro\"`), whereas `couch_15.42M` (`build/curator_couch_llm_16m.bin`, built `2026-12-13 08:41`) was trained on the rewritten 59,138-pair based-voice corpus. This means differences in tone reflect **both corpus voice AND model capacity**.",
        "",
        "---",
        "",
        "## 2. Side-by-Side Quality Scores (1–10 Rubric)",
        "",
        "> **Human vs Automated Review Note (Section 5):** The table below reports deterministic, reproducible rubric scores over all `1,000` raw outputs per model. "
        "It does **NOT** substitute for human judgment. A randomized, model-blinded 30-event evaluation packet (`Model X` vs `Model Y`, shuffled per item) is provided at `blind_human_eval_sample.md` (sealed key in `blind_eval_key.json`) for human reviewers.",
        "",
        "| Dimension (Weight) | `couch_8.38M` | `couch_15.42M` | Delta (`15.42M - 8.38M`) |",
        "|---|---:|---:|---:|",
    ]
    dims = [
        ("Authentic gamer voice (25%)", "authentic_gamer_voice_25"),
        ("Natural language fluency (20%)", "natural_language_fluency_20"),
        ("Humor and personality (20%)", "humor_and_personality_20"),
        ("Contextual relevance (15%)", "contextual_relevance_15"),
        ("Phrase diversity (15%)", "phrase_diversity_15"),
        ("Conciseness (5%)", "conciseness_5"),
        ("**Raw Weighted Score**", "raw_weighted_score"),
    ]
    for lbl, k in dims:
        v8 = m8["scores"][k]
        v16 = m16["scores"][k]
        lines.append(f"| {lbl} | {v8:.2f} | {v16:.2f} | {v16 - v8:+.2f} |")
    lines.append(
        f"| **Additional Penalties** | -{m8['scores']['penalties']['total_penalty']:.3f} | "
        f"-{m16['scores']['penalties']['total_penalty']:.3f} | "
        f"{-(m16['scores']['penalties']['total_penalty'] - m8['scores']['penalties']['total_penalty']):+.3f} |"
    )
    lines.append(
        f"| **FINAL AUTOMATED SCORE (/10)** | **{m8['scores']['final_automated_score_10']:.2f}** | "
        f"**{m16['scores']['final_automated_score_10']:.2f}** | **{score_delta:+.2f}** |"
    )

    lines += [
        "",
        "---",
        "",
        "## 3. Actual PT-BR Examples (Identical Prompts, Seed 1001, Unmodified)",
        "",
        "| Event | Category | `couch_8.38M` | `couch_15.42M` |",
        "|---|---|---|---|",
    ]
    for eid, r8 in pt_8.items():
        r16 = pt_16[eid]
        lines.append(
            f"| `{eid}` ({r8['game']}) | `{r8['category']}` | {r8['generated_phrase']} | {r16['generated_phrase']} |"
        )

    lines += [
        "",
        "---",
        "",
        "## 4. Actual English Examples (Identical Prompts, Seed 1001, Unmodified)",
        "",
        "| Event | Category | `couch_8.38M` | `couch_15.42M` |",
        "|---|---|---|---|",
    ]
    for eid, r8 in en_8.items():
        r16 = en_16[eid]
        lines.append(
            f"| `{eid}` ({r8['game']}) | `{r8['category']}` | {r8['generated_phrase']} | {r16['generated_phrase']} |"
        )

    lines += [
        "",
        "---",
        "",
        "## 5. Best and Worst Reactions (Raw Unmodified Outputs)",
        "",
        "### `couch_8.38M` — Best Reactions",
    ]
    for ex in m8["best_examples"][:6]:
        lines.append(f"- `{ex['event_id']}` ({ex['category']}, {ex['language']}, seed {ex['seed']}): {ex['phrase']}")
    lines += ["", "### `couch_8.38M` — Worst / Flagged Reactions"]
    for ex in m8["worst_examples"][:6]:
        lines.append(f"- `{ex['event_id']}` ({ex['category']}, {ex['language']}, flags={ex['flags']}): {ex['phrase']}")

    lines += ["", "### `couch_15.42M` — Best Reactions"]
    for ex in m16["best_examples"][:6]:
        lines.append(f"- `{ex['event_id']}` ({ex['category']}, {ex['language']}, seed {ex['seed']}): {ex['phrase']}")
    lines += ["", "### `couch_15.42M` — Worst / Flagged Reactions"]
    for ex in m16["worst_examples"][:6]:
        lines.append(f"- `{ex['event_id']}` ({ex['category']}, {ex['language']}, flags={ex['flags']}): {ex['phrase']}")

    lines += [
        "",
        "---",
        "",
        "## 6. Diversity Metrics (1,000 Outputs per Model)",
        "",
        "| Metric | `couch_8.38M` | `couch_15.42M` |",
        "|---|---:|---:|",
    ]
    div_rows = [
        ("Unique phrases / 1,000", lambda r: f"{r['diversity']['unique_phrases']} ({r['diversity']['unique_phrase_ratio']:.4f})"),
        ("Duplicate output %", lambda r: f"{r['diversity']['duplicate_output_pct']:.2f}%"),
        ("Unique 3-word openings / 1,000", lambda r: f"{r['diversity']['unique_openings_3w']} ({r['diversity']['unique_opening_ratio']:.4f})"),
        ("Distinct-1 n-gram ratio", lambda r: f"{r['diversity']['distinct_1']:.4f}"),
        ("Distinct-2 n-gram ratio", lambda r: f"{r['diversity']['distinct_2']:.4f}"),
        ("Distinct-3 n-gram ratio", lambda r: f"{r['diversity']['distinct_3']:.4f}"),
        ("Per-event unique seeds (mean / 10)", lambda r: f"{r['diversity']['per_event_seed_unique_mean_out_of_10']:.2f}"),
        ("Per-event unique seeds (median / min)", lambda r: f"{r['diversity']['per_event_seed_unique_median_out_of_10']:.1f} / {r['diversity']['per_event_seed_unique_min_out_of_10']}"),
        ("Per-event unique 3-word openings (mean / 10)", lambda r: f"{r['diversity']['per_event_opening_unique_mean_out_of_10']:.2f}"),
    ]
    for lbl, fn in div_rows:
        lines.append(f"| {lbl} | {fn(m8)} | {fn(m16)} |")

    lines += [
        "",
        "**Top 5 Most Repeated 3-Word Openings:**",
        f"- `couch_8.38M`: `{m8['diversity']['top_10_repeated_openings'][:5]}`",
        f"- `couch_15.42M`: `{m16['diversity']['top_10_repeated_openings'][:5]}`",
        "",
        "---",
        "",
        "## 7. Technical Performance, RAM, Storage & Physical R36HD Measurement Status",
        "",
        "> **CRITICAL HONESTY DISCLOSURE (Section 6):** At the time of this benchmark, only the microSD card reader (`/Volumes/R36HD`, `USB Storage`) is connected to the Mac — **no booted R36HD shell/UART/SSH link is available**. "
        "Therefore, **physical R36HD latency and CPU utilization are NOT measured here and Mac M2 timings are NOT used as a substitute for handheld performance.**",
        "",
        "### Architecture-Exact Storage & Memory Measurements (Identical on R36HD MIPS32r2)",
        "",
        "| Resource | `couch_8.38M` | `couch_15.42M` | Ratio (`15.42M / 8.38M`) |",
        "|---|---:|---:|---:|",
        f"| Model `.bin` + Tokenizer `.bin` Disk Size | {m8['header']['total_disk_mb']} MB | {m16['header']['total_disk_mb']} MB | {size_ratio}x |",
        f"| C99 Active Scratch RAM (`calloc`) | {m8['runtime']['scratch_mb']} MB | {m16['runtime']['scratch_mb']} MB | {scratch_ratio}x |",
        f"| `mmap` Backing Size (page-cached on demand) | {m8['runtime']['mmap_mb']} MB | {m16['runtime']['mmap_mb']} MB | {round(m16['runtime']['mmap_mb'] / max(0.01, m8['runtime']['mmap_mb']), 2)}x |",
        f"| MIPS32r2 Cross-Compiled Benchmark ELF | {'VERIFIED (' + str(round(mips_bin.stat().st_size / 1024, 1)) + ' KB)' if mips_bin else 'N/A'} | {'VERIFIED' if mips_bin else 'N/A'} | Identical binary |",
        "",
        "### macOS arm64 Host C99 `-O2` Latency (HOST REFERENCE ONLY — NOT R36HD Handheld)",
        "",
        "| Metric (1,000 sequential C99 runs on Mac arm64) | `couch_8.38M` | `couch_15.42M` | Ratio (`15.42M / 8.38M`) |",
        "|---|---:|---:|---:|",
        f"| Average latency (Mac arm64 host only) | {m8['latency_mac_arm64']['avg_ms']} ms | {m16['latency_mac_arm64']['avg_ms']} ms | {lat_ratio}x |",
        f"| Median latency (Mac arm64 host only) | {m8['latency_mac_arm64']['median_ms']} ms | {m16['latency_mac_arm64']['median_ms']} ms | {round(m16['latency_mac_arm64']['median_ms'] / max(0.01, m8['latency_mac_arm64']['median_ms']), 2)}x |",
        f"| P95 latency (Mac arm64 host only) | {m8['latency_mac_arm64']['p95_ms']} ms | {m16['latency_mac_arm64']['p95_ms']} ms | {round(m16['latency_mac_arm64']['p95_ms'] / max(0.01, m8['latency_mac_arm64']['p95_ms']), 2)}x |",
        f"| Peak Host RSS (`getrusage`) | {m8['runtime']['peak_rss_mac_mb']} MB | {m16['runtime']['peak_rss_mac_mb']} MB | - |",
        "",
        "### Physical R36HD Hardware Status",
        "",
        "- **Live R36HD Latency / CPU:** `NOT_MEASURED_NO_DEVICE_SHELL` (SD card in USB reader only; cannot execute MIPS32r2 binaries on Mac).",
        f"- **MIPS32r2 Harness Ready:** `{mips_bin}` (compiled with `zig cc -target mipsel-linux-gnueabihf.2.17 -mcpu=mips32r2 -mnan=legacy -mfp32 -O2`).",
        "",
        "---",
        "",
        "## 8. Failure Analysis (Out of 1,000 Outputs per Model)",
        "",
        "| Failure / Quality Signal | `couch_8.38M` | `couch_15.42M` |",
        "|---|---:|---:|",
    ]
    fail_rows = [
        ("Corporate / mascot phrases", "corporate_language_count"),
        ("Missing game/achievement/boss ref", "missing_reference_count"),
        ("PT-BR / EN cross-language mixing", "language_mixing_count"),
        ("Control-token leaks (`<` / `>`)", "control_token_leak_count"),
        ("Too short / empty (`< 15` chars)", "too_short_or_empty_count"),
        ("Truncated ending", "truncated_ending_count"),
        ("Repeated-word stutter", "repeated_word_stutter_count"),
        ("Overly long (`> 135` chars)", "too_long_over_135c_count"),
        ("Authentic gamer voice hit rate (%)", "authentic_voice_rate_pct"),
        ("Average output length (chars)", "avg_char_len"),
    ]
    for lbl, k in fail_rows:
        lines.append(f"| {lbl} | {m8['failures'][k]} | {m16['failures'][k]} |")

    lines += [
        "",
        "### Per-Language Breakdown",
        f"- **`couch_8.38M`**: PT=`{m8['by_language']['PT']}` | EN=`{m8['by_language']['EN']}`",
        f"- **`couch_15.42M`**: PT=`{m16['by_language']['PT']}` | EN=`{m16['by_language']['EN']}`",
        "",
        "### Per-Category Seed Diversity & Failure Summary",
        "",
        "| Category | `8.38M` Seed Uniq (/10) | `15.42M` Seed Uniq (/10) | `8.38M` Missing Ref | `15.42M` Missing Ref | `8.38M` Corp | `15.42M` Corp |",
        "|---|---:|---:|---:|---:|---:|---:|",
    ]
    for cat in ("achievement_unlock", "boss_fight", "death_last_life", "discovery_secret", "game_recommendation", "game_start"):
        c8 = m8["by_category"][cat]
        c16 = m16["by_category"][cat]
        lines.append(
            f"| `{cat}` | {c8['seed_unique_mean_out_of_10']} | {c16['seed_unique_mean_out_of_10']} | "
            f"{c8['missing_ref_count']} | {c16['missing_ref_count']} | {c8['corporate_count']} | {c16['corporate_count']} |"
        )

    lines += [
        "",
        "---",
        "",
        "## 9. Recommendation with Evidence",
        "",
        recommendation_summary,
        "",
        "**Production Deployment Gate (Section 9):**",
        "- Production checkpoints (`build/curator_couch_llm.bin`, `/Volumes/R36HD/...`) were **NOT** modified.",
        "- No files were committed or pushed.",
        "- Awaiting explicit user approval on whether to: **(A)** finish training `8.38M` on the based-voice corpus for a confound-free size comparison + run on-device R36HD latency benchmark, or **(B)** review `blind_human_eval_sample.md` and decide directly.",
        "",
    ]

    summary_json = {
        "generated_utc": datetime.now(timezone.utc).isoformat(),
        "dataset": {
            "total_events": len(events),
            "seeds": SEEDS,
            "outputs_per_model": len(events) * len(SEEDS),
            "temp": TEMP,
            "max_new_tokens": MAX_NEW_TOKENS,
            "categories": dict(Counter(e["category"] for e in events)),
            "languages": dict(Counter(e["language"] for e in events)),
        },
        "physical_r36hd_status": {
            "measured_live": False,
            "reason": "Only microSD card reader (/Volumes/R36HD) attached; no booted R36HD shell/UART link.",
            "mips32r2_harness_compiled": str(mips_bin) if mips_bin else None,
        },
        "models": {
            r["model_id"]: {k: v for k, v in r.items() if k != "rows"}
            for r in results
        },
        "head_to_head_8m_vs_16m": {
            "score_delta_16m_minus_8m": score_delta,
            "seed_diversity_delta_16m_minus_8m": div_delta,
            "host_latency_ratio_16m_over_8m": lat_ratio,
            "disk_size_ratio_16m_over_8m": size_ratio,
            "scratch_ram_ratio_16m_over_8m": scratch_ratio,
            "voice_winner_as_tested": voice_winner,
            "corpus_confound_present": True,
            "recommended_next_step": "Retrain 8.38M on the same 59,138-pair based-voice corpus + measure live R36HD MIPS32r2 latency + complete human blind review before replacing production.",
            "production_modified": False,
        },
    }
    return "\n".join(lines), summary_json


def main() -> int:
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    ARTIFACT_DIR.mkdir(parents=True, exist_ok=True)

    events = build_fixed_100_events()
    (OUT_DIR / "events_100.json").write_text(json.dumps(events, indent=2, ensure_ascii=False), encoding="utf-8")

    mac_bin, mips_bin = compile_harnesses()
    print(f"Compiled C99 harnesses: mac={mac_bin.name}, mips={mips_bin.name if mips_bin else 'N/A'}", flush=True)

    candidates = [
        ("couch_8.38M", BUILD / "curator_couch_llm_8m.bin", BUILD / "curator_couch_tok_8m.bin"),
        ("couch_15.42M", BUILD / "curator_couch_llm_16m.bin", BUILD / "curator_couch_tok_16m.bin"),
    ]
    if not (BUILD / "curator_couch_llm_8m.bin").exists():
        candidates[0] = ("couch_8.38M", BUILD / "curator_couch_llm.bin", BUILD / "curator_couch_tok.bin")
    results = []
    for mid, mp, tp in candidates:
        if not mp.exists() or not tp.exists():
            print(f"ERROR: Missing required checkpoint for {mid}: {mp} / {tp}", file=sys.stderr)
            return 1
        print(f"Running 1,000 sequential C99 generations for {mid}...", flush=True)
        res = run_model_benchmark(mac_bin, mid, mp, tp, events)
        results.append(res)
        print(
            f"  DONE {mid}: score={res['scores']['final_automated_score_10']}/10 | "
            f"avg={res['latency_mac_arm64']['avg_ms']}ms | p95={res['latency_mac_arm64']['p95_ms']}ms | "
            f"uniq={res['diversity']['unique_phrases']}/1000 | "
            f"seed_uniq={res['diversity']['per_event_seed_unique_mean_out_of_10']}/10 | "
            f"corp={res['failures']['corporate_language_count']} | "
            f"mix={res['failures']['language_mixing_count']} | "
            f"noref={res['failures']['missing_reference_count']}",
            flush=True,
        )

    jsonl_path = OUT_DIR / "generated_outputs.jsonl"
    csv_path = OUT_DIR / "benchmark_results.csv"
    with open(jsonl_path, "w", encoding="utf-8") as jf, open(csv_path, "w", encoding="utf-8", newline="") as cf:
        writer = csv.writer(cf)
        writer.writerow([
            "model_id", "event_id", "category", "language", "game", "platform",
            "seed", "latency_ms_mac_arm64", "char_len", "ref_found",
            "corporate_hit", "lang_mix_hit", "truncated", "auth_hits", "generated_phrase",
        ])
        for res in results:
            for r in res["rows"]:
                rec = {
                    "model_id": r["model_id"],
                    "event_id": r["event_id"],
                    "category": r["category"],
                    "language": r["language"],
                    "game": r["game"],
                    "platform": r["platform"],
                    "seed": r["seed"],
                    "latency_ms_mac_arm64": r["latency_ms_mac_arm64"],
                    "generated_phrase": r["generated_phrase"],
                }
                jf.write(json.dumps(rec, ensure_ascii=False) + "\n")
                d = r["diag"]
                writer.writerow([
                    r["model_id"], r["event_id"], r["category"], r["language"], r["game"], r["platform"],
                    r["seed"], r["latency_ms_mac_arm64"], d["char_len"], int(d["ref_found"]),
                    int(bool(d["corp_hits"])), int(bool(d["lang_mix"])), int(d["truncated"]),
                    d["auth_hits"], r["generated_phrase"],
                ])

    blind_md, blind_key = generate_blind_human_packet(events, results[0], results[1])
    (OUT_DIR / "blind_human_eval_sample.md").write_text(blind_md, encoding="utf-8")
    (OUT_DIR / "blind_eval_key.json").write_text(json.dumps(blind_key, indent=2), encoding="utf-8")

    report_md, summary_json = make_report(events, results, mips_bin)
    (OUT_DIR / "benchmark_report.md").write_text(report_md, encoding="utf-8")
    (OUT_DIR / "model_comparison.json").write_text(json.dumps(summary_json, indent=2, ensure_ascii=False), encoding="utf-8")

    for fn in (
        "benchmark_report.md",
        "benchmark_results.csv",
        "generated_outputs.jsonl",
        "model_comparison.json",
        "blind_human_eval_sample.md",
        "blind_eval_key.json",
    ):
        src_f = (OUT_DIR / fn).resolve()
        dst_f = (ARTIFACT_DIR / fn).resolve()
        if src_f != dst_f:
            shutil.copy2(src_f, dst_f)

    print(f"\nALL DELIVERABLES SAVED TO:\n  {OUT_DIR}\n  {ARTIFACT_DIR}", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
