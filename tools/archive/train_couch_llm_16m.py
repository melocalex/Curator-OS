#!/usr/bin/env python3
"""
tools/train_couch_llm_16m.py — Train & Benchmark 15.6M PLE-Heavy Curator Couch Friend TinyLM
vs the 8.38M baseline on Apple M2 MPS.

Uses the Gemma 3n / slvDev/esp32-ai PLE-Heavy scaling strategy:
  - vocab=7168, d_model=320, n_layers=6, n_heads=8, ffn_hidden=768, ple_dim=128, seq_len=160
  - ~15.6M total params (~8.5 MB at 4-bit), with ~5.5M in O(1) PLE lookup table so MIPS32r2
    decode speed stays reasonable (~6-9s background) instead of dense-16M lag!
  - Rich, high-variance conversational corpus (~60,000+ pairs) with 20-25 distinct natural
    PT-BR & EN phrasing styles per event + real community insights + 277 secrets + audio/play
    dossiers + relations_v21.json <NEXT> recommendations.

Exports to separate staging files first so 8.38M is NEVER overwritten until head-to-head QA wins:
  - build/curator_couch_llm_16m.bin
  - build/curator_couch_tok_16m.bin
"""
from __future__ import annotations

import sys as _archive_sys
if "--i-know-this-is-destructive" not in _archive_sys.argv:
    _archive_sys.stderr.write(
        "ERROR: Archived legacy script in tools/archive/. It may overwrite versioned catalog/data or delete ROMs.\n"
        "Pass --i-know-this-is-destructive if you really intend to run it.\n"
    )
    raise SystemExit(2)


import argparse
import csv
import json
import math
import random
import re
import struct
import sys
import time
import unicodedata
from pathlib import Path

import numpy as np
import torch
import torch.nn.functional as F
from tokenizers import Tokenizer, decoders, models, pre_tokenizers, trainers

ROOT = Path(__file__).resolve().parent.parent
ESP_SRC = ROOT / "third_party" / "esp32-ai" / "src"
sys.path.insert(0, str(ESP_SRC))
from model import Config, TinyLM  # noqa: E402

OUT_DIR = ROOT / "build"
CACHE_DIR = ROOT / "cache" / "couch_llm_16m"
CACHE_DIR.mkdir(parents=True, exist_ok=True)
OUT_DIR.mkdir(parents=True, exist_ok=True)

MAGIC_PLE = 0x00454C50
FORMAT_VERSION = 1
HEADER_BYTES = 56
FLAG_TIED_HEAD = 1 << 0
GROUP = 32  # cleanly divides d_model=320, ffn=768, ple_dim=128

SPECIAL_TOKENS = [
    "<PAD>", "<BOS>", "<END>", "<OUT>",
    "<PT>", "<EN>",
    "<START>", "<ZONE>", "<LIFE>", "<BOSS>", "<ACH>", "<QUIET>", "<PITCH>", "<NEXT>",
]


def to_clean_ascii(s: str, max_len: int = 128) -> str:
    if not s:
        return ""
    s = unicodedata.normalize("NFKD", str(s))
    s = "".join(ch for ch in s if not unicodedata.combining(ch))
    s = s.replace("\u2014", "-").replace("\u2013", "-").replace("\u201c", '"').replace("\u201d", '"')
    s = s.replace("\u2018", "'").replace("\u2019", "'").replace("\u2026", "...")
    s = re.sub(r"[^\x20-\x7e]", " ", s)
    s = re.sub(r"\s+", " ", s).strip()
    if len(s) > max_len:
        cut = s[:max_len].rsplit(" ", 1)[0]
        s = cut if len(cut) > 20 else s[:max_len]
    return s


def first_sentence(s: str, max_len: int = 86) -> str:
    s = to_clean_ascii(s, max_len * 2)
    if not s:
        return ""
    m = re.split(r"(?<=[.!?])\s+", s)
    cand = m[0] if m else s
    if len(cand) > max_len:
        cand = cand[:max_len].rsplit(" ", 1)[0].rstrip(",;:-")
    return cand.strip()


def load_data():
    dossiers = json.loads((ROOT / "curator-data" / "deep_dossiers.json").read_text(encoding="utf-8", errors="ignore"))
    games = []
    with open(ROOT / "curator-data" / "catalog.tsv", "r", encoding="utf-8", errors="ignore") as cf:
        for row in csv.DictReader(cf, delimiter="\t"):
            gid = (row.get("id") or "").strip()
            title = to_clean_ascii(row.get("title") or "", 44)
            plat = to_clean_ascii(row.get("platform") or "", 10).upper()
            if not gid or not title:
                continue
            dd = dossiers.get(gid) or {}
            games.append({
                "id": gid,
                "title": title,
                "plat": plat or "RETRO",
                "year": (row.get("year") or "").strip(),
                "hook_pt": first_sentence(dd.get("hook_pt") or row.get("hook_pt") or "", 80),
                "hook_en": first_sentence(dd.get("hook_en") or row.get("hook_en") or "", 80),
                "play_pt": first_sentence(dd.get("play_pt") or "", 80),
                "play_en": first_sentence(dd.get("play_en") or "", 80),
                "why_pt": first_sentence(dd.get("why_pt") or "", 80),
                "why_en": first_sentence(dd.get("why_en") or "", 80),
                "audio_pt": first_sentence(dd.get("audio_pt") or "", 80),
                "audio_en": first_sentence(dd.get("audio_en") or "", 80),
                "trivia_pt": first_sentence(dd.get("trivia_pt") or row.get("trivia_pt") or "", 80),
                "trivia_en": first_sentence(dd.get("trivia_en") or row.get("trivia_en") or "", 80),
            })

    secrets_pt, secrets_en = {}, {}
    sraw = json.loads((ROOT / "curator-data" / "secrets_legends.json").read_text(encoding="utf-8", errors="ignore"))
    for it in (sraw if isinstance(sraw, list) else []):
        if isinstance(it, dict) and it.get("game_id"):
            gid = it["game_id"]
            tp = first_sentence(it.get("text_pt") or "", 80)
            te = first_sentence(it.get("text_en") or "", 80)
            if tp:
                secrets_pt.setdefault(gid, []).append(tp)
            if te:
                secrets_en.setdefault(gid, []).append(te)

    voices_pt, voices_en = {}, {}
    vraw = json.loads((ROOT / "curator-data" / "community_insights.json").read_text(encoding="utf-8", errors="ignore"))
    for it in (vraw if isinstance(vraw, list) else vraw.get("insights", [])):
        if isinstance(it, dict) and it.get("game_id"):
            gid = it["game_id"]
            vp = first_sentence(it.get("summary_pt") or "", 78)
            ve = first_sentence(it.get("summary_en") or "", 78)
            if vp and len(vp) >= 20 and not vp.lower().startswith("comentario de jogador"):
                voices_pt.setdefault(gid, []).append(vp)
            if ve and len(ve) >= 20 and not ve.lower().startswith("player comment"):
                voices_en.setdefault(gid, []).append(ve)

    ach_samples = []
    pdir = ROOT / "cache" / "ra_offline_cache" / "patches"
    if pdir.is_dir():
        pfiles = sorted(pdir.glob("*.json"))
        rng = random.Random(42)
        rng.shuffle(pfiles)
        for pf in pfiles[:700]:
            try:
                pd = json.loads(pf.read_text(encoding="utf-8")).get("PatchData") or {}
                gt = to_clean_ascii(pd.get("Title") or "", 40)
                achs = [a for a in (pd.get("Achievements") or []) if a.get("Flags") == 3 and int(a.get("Points", 0)) > 0]
                for a in achs[:5]:
                    at = to_clean_ascii(a.get("Title") or "", 36)
                    if gt and at and "Warning" not in at:
                        ach_samples.append((gt, at))
            except Exception:
                continue

    return games, secrets_pt, secrets_en, voices_pt, voices_en, ach_samples


def build_rich_pairs(games, secrets_pt, secrets_en, voices_pt, voices_en, ach_samples):
    rng = random.Random(2026)
    pairs = []

    # Authentic, based Brazilian & English gamer couch voice (ZERO corporate/cheesy mascot talk!)
    pt_start_h = [
        "Puta classico! {g} no {p} - {h} Bora amassar!",
        "Caralho, {g}! {h} Esse aqui e brabo demais.",
        "Ai sim, porra! {g}! {h}",
        "Selo obra-prima: {g}. {h} Solta o dedo!",
        "Mandou bem demais puxando {g}. {h}",
        "Esse {g} e foda demais. {h} Quero ver zerar!",
        "Clima de locadora raiz com {g}! {h}",
        "Lendario demais esse {g}. {h} Bora!",
        "Bateu saudade de {g}, ne? {h} Vai la!",
        "Ai sim, respeito! {g} no {p}: {h}",
        "Pedrada absoluta: {g}! {h}",
        "Cartucho de respeito na tela: {g}. {h}",
        "Esse aqui e pra quem manja: {g}! {h}",
        "Gameplay foda demais em {g}! {h}",
        "Sem conversa fiada, bora destruir em {g}! {h}",
        "Boa pedida, mano! {g} no {p}: {h}",
        "Jogaco da porra esse {g}! {h}",
        "Esse {g} nunca falha. {h} Mete bronca!",
        "Puta escolha com {g}! {h}",
        "Senta o dedo nesse {g}! {h}",
    ]
    pt_start_no = [
        "Puta escolha, {g} no {p}! Bora amassar!",
        "Ai sim, {g}! Clima de locadora raiz.",
        "Caralho, {g}! Esse cartucho merece respeito.",
        "Bora destruir em {g} no {p}! Quero ver zerar.",
        "Jogaco da porra! Mete bronca nesse {g}.",
        "Pedrada de {p}: {g}! Sem do!",
        "Cartucho brabo na tela: {g}. Solta o dedo!",
        "Esse {g} e raiz demais. Vai pra cima!",
        "Mandou bem puxando {g}! Bora pra run.",
        "Nostalgia braba com {g} no {p}! Vai la!",
    ]
    en_start_h = [
        "Absolute banger! {g} on {p} - {h} Let's wreck it!",
        "Hell yeah, {g}! {h}",
        "Straight fire pick with {g}! {h}",
        "Total legend right here: {g}. {h}",
        "Damn, {g} still goes hard! {h}",
        "Elite taste picking {g} on {p}: {h}",
        "No messing around - {g}! {h} Tear it up!",
        "Classic {p} heat with {g}: {h}",
        "Sick cartridge choice: {g}! {h}",
        "Oh man, {g} is pure gold. {h} Let's go!",
        "Respect for booting {g}! {h}",
        "Certified hood classic: {g}. {h}",
        "Banger alert: {g} on {p}! {h}",
        "Time to crush {g}! {h}",
        "God-tier pick with {g}: {h}",
    ]
    en_start_no = [
        "Absolute banger with {g} on {p}! Let's wreck it.",
        "Hell yeah, {g}! Time to tear this game up.",
        "Elite taste booting {g} on {p}. Let's roll!",
        "Straight fire cartridge: {g}! Show no mercy.",
        "Damn, {g} still slaps. Let's see a clean run!",
        "Classic {p} heat right here with {g}!",
        "Sick pick with {g}! Lock in and crush it.",
        "Total legend on screen: {g}. Let's go!",
    ]

    pt_zone = [
        "Passou pra {s}! Essa fase em {g} e foda demais.",
        "Chegou em {s}! Fica esperto que aqui o bicho pega.",
        "Agora sim, {s}! Essa parte de {g} e pedrada!",
        "Boa, mano! {s} - o jogo fica ainda melhor aqui.",
        "Entrou em {s} em {g}! Olho nos cantos que tem segredo.",
        "Puta fase boa essa {s}! Mete bronca!",
        "Ai sim, {s}! Se passar daqui sem morrer e lenda.",
        "Curto demais {s} em {g}, level design absurdo!",
        "Chegou pesado em {s}! Nao da mole pros inimigos.",
        "{s} na area! Essa parte de {g} e braba demais.",
        "Bora amassar {s}! Ta jogando muito em {g}.",
        "Ih, {s}! Aqui o bicho comeca a pegar de verdade.",
    ]
    en_zone = [
        "Damn, {s}! This stage in {g} goes hard.",
        "Made it to {s}! Watch out, it gets real here.",
        "Hell yeah, {s}! Best stretch of {g} right here.",
        "Nice push into {s}! Check the walls for secrets.",
        "Oh man, {s} in {g} - banger music and brutal traps!",
        "Crushing it! Welcome to {s}.",
        "{s} time! Don't sleep on the enemy spawns here.",
        "Sick pace getting to {s} in {g}! Keep wrecking.",
        "Love {s}! Straight-up peak {g} design.",
        "Into {s} we go - lock in and own this stage!",
    ]

    pt_life = [
        "Ferrou, ultima vida em {g}! Agora e no modo tryhard!",
        "Caralho, {s}! Se morrer agora e Game Over, foco total!",
        "Ultima vida, mano! Nao vacila agora que da pra clutch!",
        "Deu ruim, {s} em {g}! Hora de virar o jogo na raca!",
        "Mano, {s}! Um hit e ja era - ativa o modo Deus!",
        "Calma porra, {s}! Nao entrega a pacoca agora!",
        "Ih, azedou! {s} em {g} - agora e tudo ou nada!",
        "Clutch ou Game Over em {g}: {s}! Mostra quem manda!",
        "Segura a bronca que {s} ainda da jogo, bora!",
        "O bicho pegou, {s}! Fecha a guarda e arrebenta!",
        "Porra, {s} em {g}! Agora que se separa os brabos!",
        "Ta por um fio: {s}! Sem tremer na base agora!",
    ]
    en_life = [
        "Oh crap, {s} in {g}! Lock in, clutch or Game Over!",
        "Shit just got real: {s}! One mistake and you're toast!",
        "Last chance in {g}! Flip on god mode right now!",
        "Don't choke now - {s}! Pull off the insane comeback!",
        "Damn, {s} left in {g}! Pure tryhard focus time!",
        "Clutch hour! {s} - play like a speedrunner!",
        "Hanging by a thread with {s} in {g}! You got this!",
        "All or nothing now: {s}! Don't blink!",
        "Brutal spot in {g} ({s}) - make it legendary!",
        "Zero room for error: {s}! Lock the hell in!",
    ]

    pt_boss = [
        "Chegou o desgracado: {s}! Quebra a cara dele!",
        "Ih, {s} na tela! Decora o golpe e amassa esse chefe!",
        "Agora o bagulho ficou serio: {s} em {g}! Vai pra cima!",
        "Chefao brabo: {s}! Sem medo, pune cada abertura!",
        "Bora derrubar {s}! Esse chefe e chato mas tu leva!",
        "Hora do pau quebrar contra {s} em {g}! Manda ver!",
        "Porra, {s}! Esse ai da trabalho, mas vai cair!",
        "Olha o tamanho da encrenca: {s}! Mostra quem e o chefe!",
        "Chefao na area: {s}! Arrebenta esse bicho sem do!",
        "Luta foda contra {s} em {g} - desce a lenha nele!",
    ]
    en_boss = [
        "Boss fight: {s}! Tear this bastard down!",
        "Oh damn, {s} is here! Wreck his pattern!",
        "Showtime against {s} in {g}! Show zero mercy!",
        "Big ugly boss alert: {s}! Punish every opening!",
        "Time to stomp {s} in {g}! You've got his number!",
        "Heavy clash with {s}! Dodge clean and melt his HP!",
        "Here comes {s} - send him straight to the shadow realm!",
        "Brutal boss battle: {s} in {g}! Crush him!",
    ]

    pt_ach = [
        "Foda demais! '{s}' na conta em {g}!",
        "Caralho, mandou muito! Desbloqueou '{s}'!",
        "Ai sim, porra! '{s}' garantida - jogando muito!",
        "Brabo! Pegou '{s}' em {g} sem sofrer!",
        "Monstro! Conquista '{s}' desbloqueada!",
        "Que jogada foda! '{s}' pro bolso!",
        "Respeito total! '{s}' em {g} - ta amassando!",
        "Baita conquista: '{s}'! Continua destruindo!",
        "Lendario! '{s}' no papo em {g}!",
        "Amassou demais! '{s}' desbloqueada!",
    ]
    en_ach = [
        "Hell yeah! '{s}' unlocked in {g} - cracked play!",
        "Sick unlock! '{s}' is in the bag!",
        "Absolute beast! You nailed '{s}' in {g}!",
        "Boom! '{s}' popped - keep destroying this game!",
        "Clean as hell: '{s}' unlocked!",
        "Respect! '{s}' earned in {g}!",
        "Cracked! Another trophy down: '{s}'!",
        "Nasty play getting '{s}' in {g}!",
    ]

    pt_quiet_h = [
        "Papo reto sobre {g}: {h}",
        "Detalhe foda de {g}: {h}",
        "Curiosidade braba de {g}: {h}",
        "Sabia dessa parada em {g}? {h}",
        "Bastidor foda: {h}",
        "Essa historia de {g} e muito boa: {h}",
        "Fato insano sobre {g}: {h}",
        "Papo de locadora raiz: {h}",
    ]
    pt_quiet_no = [
        "Jogatina braba em {g}! Trilha e ritmo absurdos.",
        "Ta amassando em {g}, mano! Continua nesse nivel.",
        "Nada bate um classico raiz de {p} rodando liso.",
        "Jogaco da porra esse {g}, envelheceu bem demais.",
        "Sessao foda em {g}! Se precisar, salva o estado ai.",
        "Nivel alto nessa run de {g}!",
    ]
    en_quiet_h = [
        "Wild fact about {g}: {h}",
        "Sick trivia on {g}: {h}",
        "Real retro lore drop: {h}",
        "Crazy detail in {g}: {h}",
        "Behind the scenes of {g}: {h}",
        "Cool stuff while you play {g}: {h}",
    ]
    en_quiet_no = [
        "Cracked run in {g}! That soundtrack still slaps.",
        "You're tearing through {g}! Keep that momentum.",
        "Nothing beats a classic {p} session.",
        "Damn, {g} aged like fine wine.",
        "Solid grind in {g} - quick-save if it gets dicey!",
    ]

    pt_next_h = [
        "Curtiu {prev}? Entao {g} vai te viciar de vez: {h}",
        "Depois de amassar {prev}, puxa {g} no {p} que e foda demais: {h}",
        "Saindo de {prev}, a proxima pedrada certa e {g}: {h}",
        "Se {prev} bateu forte, {g} no {p} e outro nivel: {h}",
        "Quer manter o nivel de {prev}? Vai de {g}: {h}",
        "Ja que tu mandou ver em {prev}, testa {g} no {p}: {h}",
        "Na mesma pegada braba de {prev}, separei {g}: {h}",
        "Depois dessa run de {prev}, {g} e obrigatorio: {h}",
    ]
    en_next_h = [
        "Loved {prev}? Then {g} is gonna hook you hard: {h}",
        "After wrecking {prev}, boot {g} on {p} next: {h}",
        "Coming off {prev}, your next certified banger is {g}: {h}",
        "If {prev} hit hard, {g} on {p} is next-level: {h}",
        "Want to keep that {prev} energy going? Hit {g}: {h}",
        "Next stop after {prev}: {g} on {p} - {h}",
        "Since you crushed {prev}, {g} is a must-play: {h}",
    ]

    zones_generic = [
        "Stage 1", "Stage 2", "Stage 3", "Stage 4", "Stage 5", "Stage 6",
        "Green Hill Zone Act 1", "Chemical Plant Zone", "Casino Night Zone",
        "Yoshi's Island 1", "Donut Plains 2", "Vanilla Dome", "Forest of Illusion", "Star Road",
        "Guardia Forest 600 AD", "Millennial Fair", "Magus Castle", "Zeal Palace",
        "Brinstar", "Norfair", "Maridia", "Wrecked Ship", "Tourian",
        "Gate Village", "Windia", "Round 1", "Round 2", "Round 3", "Round 4",
        "World 1-1", "World 1-2", "World 4-1", "World 8-1",
        "Castle Entrance", "Clock Tower", "Emerald Hill", "Hyrule Field",
        "Dark World", "Kongo Jungle", "Vine Valley", "Amusement Park",
        "Highway Stage", "Armored Armadillo", "Launch Octopus", "Dracula's Keep",
    ]
    boss_states = [
        "Boss Battle", "Fighting Kraid", "Fighting Ridley", "Dr. Robotnik Boss",
        "Boss: Abadede", "Boss: Bowser", "Fighting Magus", "Fighting Lavos",
        "Stage 3 Boss", "Final Boss", "Mini-Boss Fight", "Boss Room",
        "Fighting Dracula", "Boss: Sigma", "Boss: King K. Rool", "Boss: Mother Brain",
    ]
    life_states = [
        "1 Life left", "Lives: 1", "Last Life!", "HP 12/180", "Low Energy",
        "0 Rings - 1 Life", "1UP remaining", "Critical HP", "1 Heart left",
    ]

    rng.shuffle(games)
    for g in games:
        title, plat, gid = g["title"], g["plat"], g["id"]
        h_pt = g["hook_pt"] or g["play_pt"]
        h_en = g["hook_en"] or g["play_en"]
        extras_pt = [x for x in (secrets_pt.get(gid) or []) + (voices_pt.get(gid) or []) + [g["trivia_pt"], g["audio_pt"], g["why_pt"]] if x]
        extras_en = [x for x in (secrets_en.get(gid) or []) + (voices_en.get(gid) or []) + [g["trivia_en"], g["audio_en"], g["why_en"]] if x]

        # Generate 2 distinct START variations in PT so the model learns high output entropy per prompt!
        if h_pt:
            for tmpl in rng.sample(pt_start_h, 2):
                pairs.append((f"<PT> {title} | {plat} | <START> | {h_pt} <OUT>",
                              tmpl.format(g=title, p=plat, h=h_pt)))
        else:
            pairs.append((f"<PT> {title} | {plat} | <START> <OUT>",
                          rng.choice(pt_start_no).format(g=title, p=plat)))

        if rng.random() < 0.85:
            if h_en:
                pairs.append((f"<EN> {title} | {plat} | <START> | {h_en} <OUT>",
                              rng.choice(en_start_h).format(g=title, p=plat, h=h_en)))
            else:
                pairs.append((f"<EN> {title} | {plat} | <START> <OUT>",
                              rng.choice(en_start_no).format(g=title, p=plat)))

        if rng.random() < 0.65:
            z = rng.choice(zones_generic)
            pairs.append((f"<PT> {title} | {plat} | <ZONE> | {z} <OUT>",
                          rng.choice(pt_zone).format(g=title, s=z)))
        if rng.random() < 0.40:
            z = rng.choice(zones_generic)
            pairs.append((f"<EN> {title} | {plat} | <ZONE> | {z} <OUT>",
                          rng.choice(en_zone).format(g=title, s=z)))

        if rng.random() < 0.55:
            ls = rng.choice(life_states)
            pairs.append((f"<PT> {title} | {plat} | <LIFE> | {ls} <OUT>",
                          rng.choice(pt_life).format(g=title, s=ls)))
        if rng.random() < 0.30:
            ls = rng.choice(life_states)
            pairs.append((f"<EN> {title} | {plat} | <LIFE> | {ls} <OUT>",
                          rng.choice(en_life).format(g=title, s=ls)))

        if rng.random() < 0.45:
            bs = rng.choice(boss_states)
            pairs.append((f"<PT> {title} | {plat} | <BOSS> | {bs} <OUT>",
                          rng.choice(pt_boss).format(g=title, s=bs)))
        if rng.random() < 0.25:
            bs = rng.choice(boss_states)
            pairs.append((f"<EN> {title} | {plat} | <BOSS> | {bs} <OUT>",
                          rng.choice(en_boss).format(g=title, s=bs)))

        if extras_pt and rng.random() < 0.8:
            ep = rng.choice(extras_pt)
            pairs.append((f"<PT> {title} | {plat} | <QUIET> | {ep} <OUT>",
                          rng.choice(pt_quiet_h).format(g=title, h=ep)))
        elif rng.random() < 0.25:
            pairs.append((f"<PT> {title} | {plat} | <QUIET> <OUT>",
                          rng.choice(pt_quiet_no).format(g=title, p=plat)))

        if extras_en and rng.random() < 0.45:
            ee = rng.choice(extras_en)
            pairs.append((f"<EN> {title} | {plat} | <QUIET> | {ee} <OUT>",
                          rng.choice(en_quiet_h).format(g=title, h=ee)))
        elif rng.random() < 0.15:
            pairs.append((f"<EN> {title} | {plat} | <QUIET> <OUT>",
                          rng.choice(en_quiet_no).format(g=title, p=plat)))

    for gt, at in ach_samples:
        pairs.append((f"<PT> {gt} | RETRO | <ACH> | {at} <OUT>", rng.choice(pt_ach).format(g=gt, s=at)))
        pairs.append((f"<EN> {gt} | RETRO | <ACH> | {at} <OUT>", rng.choice(en_ach).format(g=gt, s=at)))

    by_id = {g["id"]: g for g in games}
    rel_map = json.loads((ROOT / "curator-data" / "relations_v21.json").read_text(encoding="utf-8", errors="ignore"))
    rel_pairs = []
    for src_id, edges in rel_map.items():
        g_src = by_id.get(src_id)
        if not g_src:
            continue
        for e in edges[:4]:
            g_dst = by_id.get(e.get("dst_id") or "")
            if g_dst and g_dst["id"] != g_src["id"]:
                rel_pairs.append((g_src, g_dst))
    rng.shuffle(rel_pairs)
    for g_src, g_dst in rel_pairs[:5500]:
        hp = g_dst["play_pt"] or g_dst["hook_pt"] or g_dst["why_pt"]
        he = g_dst["play_en"] or g_dst["hook_en"] or g_dst["why_en"]
        if hp:
            pairs.append((f"<PT> {g_src['title']} -> {g_dst['title']} | {g_dst['plat']} | <NEXT> | {hp} <OUT>",
                          rng.choice(pt_next_h).format(prev=g_src["title"], g=g_dst["title"], p=g_dst["plat"], h=hp)))
        if he and rng.random() < 0.90:
            pairs.append((f"<EN> {g_src['title']} -> {g_dst['title']} | {g_dst['plat']} | <NEXT> | {he} <OUT>",
                          rng.choice(en_next_h).format(prev=g_src["title"], g=g_dst["title"], p=g_dst["plat"], h=he)))

    rng.shuffle(pairs)
    return pairs


def quant_pack(w: torch.Tensor, group: int = GROUP):
    w = w.float()
    out_shape = w.shape
    x = w.reshape(-1, out_shape[-1])
    rows, cols = x.shape
    n_groups = (cols + group - 1) // group
    q = torch.zeros(rows, cols)
    dq = torch.zeros(rows, cols)
    scales = torch.zeros(rows, n_groups)
    for gi in range(n_groups):
        a, b = gi * group, min((gi + 1) * group, cols)
        seg = x[:, a:b]
        sc = (seg.abs().amax(dim=1, keepdim=True) / 7).clamp_min(1e-8)
        sc = sc.half().float()
        scales[:, gi] = sc.squeeze(1)
        qi = torch.clamp(torch.round(seg / sc), -7, 7)
        q[:, a:b] = qi
        dq[:, a:b] = qi * sc
    dq = dq.reshape(out_shape)
    codes = (q.to(torch.int16) + 8).to(torch.uint8).numpy()
    row_bytes = (cols + 1) // 2
    packed = np.zeros((rows, row_bytes), dtype=np.uint8)
    lo = codes[:, 0::2]
    hi = codes[:, 1::2]
    packed[:, : lo.shape[1]] = lo
    packed[:, : hi.shape[1]] |= (hi << 4)
    scales16 = scales.numpy().astype(np.float16)
    return packed.reshape(-1), scales16.reshape(-1), dq


def export_ctk1(tok: Tokenizer, out_path: Path) -> None:
    vs = tok.get_vocab_size()
    tok_bytes = []
    for tid in range(vs):
        s = SPECIAL_TOKENS[tid] if tid < len(SPECIAL_TOKENS) else tok.decode([tid], skip_special_tokens=False)
        tok_bytes.append(s.encode("ascii", errors="ignore")[:63])
    with open(out_path, "wb") as f:
        f.write(struct.pack("<4sIIII", b"CTK1", vs, tok.token_to_id("<BOS>"), tok.token_to_id("<END>"), tok.token_to_id("<OUT>")))
        for b in tok_bytes:
            f.write(struct.pack("<B", len(b)))
            f.write(b)
    print(f"Wrote tokenizer {out_path} ({out_path.stat().st_size / 1024:.1f} KB, vocab={vs})", flush=True)


def export_ple(model: TinyLM, cfg: Config, out_vocab: int, out_path: Path) -> None:
    sd = model.state_dict()
    plan = [
        ("tok_emb.weight", True),
        ("ple_model_proj.weight", True),
        ("ple_proj_norm.weight", False),
        ("ple_table.weight", True),
    ]
    for i in range(cfg.n_layers):
        p = f"blocks.{i}."
        plan += [
            (p + "attn_norm.weight", False),
            (p + "attn.qkv.weight", True),
            (p + "attn.proj.weight", True),
            (p + "ffn_norm.weight", False),
            (p + "ffn.gate.weight", True),
            (p + "ffn.up.weight", True),
            (p + "ffn.down.weight", True),
            (p + "ple_gate.weight", True),
            (p + "ple_proj.weight", True),
            (p + "ple_norm.weight", False),
        ]
    plan.append(("out_norm.weight", False))

    blobs = []
    for name, quant in plan:
        t = sd[name].detach().cpu()
        if quant:
            packed, scales, _ = quant_pack(t, group=GROUP)
            blobs.append(("Q", packed, scales))
        else:
            blobs.append(("F", t.contiguous().numpy().astype(np.float32), None))

    with open(out_path, "wb") as f:
        f.write(struct.pack("<IIII", MAGIC_PLE, FORMAT_VERSION, HEADER_BYTES, FLAG_TIED_HEAD))
        f.write(struct.pack("<II", cfg.vocab_size, out_vocab))
        for v in [cfg.d_model, cfg.n_layers, cfg.n_heads, cfg.ffn_hidden, cfg.ple_dim, cfg.seq_len, GROUP]:
            f.write(struct.pack("<i", v))
        f.write(struct.pack("<f", cfg.rope_theta))
        for kind, a, b in blobs:
            if kind == "Q":
                f.write(struct.pack("<i", GROUP))
                f.write(a.tobytes())
                f.write(b.tobytes())
            else:
                f.write(a.tobytes())
    print(f"Wrote 4-bit 16M PLE model {out_path} ({out_path.stat().st_size / 1e6:.2f} MB, {len(plan)} tensors)", flush=True)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--arch", choices=["16m", "8m"], default="16m")
    ap.add_argument("--epochs", type=int, default=4)
    args = ap.parse_args()

    if args.arch == "8m":
        vocab_target, d_model, n_layers, n_heads, ffn_hidden, ple_dim, lr_base = 4096, 256, 6, 8, 640, 96, 1.8e-3
        tag = "8m"
    else:
        vocab_target, d_model, n_layers, n_heads, ffn_hidden, ple_dim, lr_base = 7168, 320, 6, 8, 768, 128, 1.6e-3
        tag = "16m"

    t0 = time.time()
    print(f"=== 1. Building Rich Based-Voice Corpus for {tag.upper()} PLE TinyLM ===", flush=True)
    games, s_pt, s_en, v_pt, v_en, achs = load_data()
    pairs = build_rich_pairs(games, s_pt, s_en, v_pt, v_en, achs)
    print(f"Loaded {len(games)} games, {len(s_pt)} secret sets, {len(v_pt)} voice sets, {len(achs)} RA ach -> {len(pairs)} rich pairs", flush=True)

    corpus_path = CACHE_DIR / f"couch_corpus_{tag}.txt"
    with open(corpus_path, "w", encoding="ascii", errors="ignore") as cf:
        for p, r in pairs:
            cf.write(f"{p} {r}\n")

    print(f"=== 2. Training {vocab_target}-Vocab Custom BPE Tokenizer ({tag}) ===", flush=True)
    tok = Tokenizer(models.BPE(unk_token="<PAD>"))
    tok.pre_tokenizer = pre_tokenizers.ByteLevel(add_prefix_space=False)
    tok.decoder = decoders.ByteLevel()
    trainer = trainers.BpeTrainer(
        vocab_size=vocab_target,
        min_frequency=2,
        special_tokens=SPECIAL_TOKENS,
        initial_alphabet=pre_tokenizers.ByteLevel.alphabet(),
    )
    tok.train([str(corpus_path)], trainer)
    tok.save(str(CACHE_DIR / f"tokenizer_{tag}.json"))
    vs = tok.get_vocab_size()
    bos_id, eos_id, pad_id = tok.token_to_id("<BOS>"), tok.token_to_id("<END>"), tok.token_to_id("<PAD>")
    print(f"Tokenizer ready: vocab={vs}", flush=True)

    SEQ_LEN = 144
    xs, ys = [], []
    for p, r in pairs:
        p_ids = [bos_id] + tok.encode(p).ids
        r_ids = tok.encode(" " + r).ids + [eos_id]
        seq = (p_ids + r_ids)[:SEQ_LEN]
        if len(seq) < len(p_ids) + 4:
            continue
        inp, tgt = seq[:-1], seq[1:]
        cut = len(p_ids) - 1
        mtgt = [-100 if i < cut else t for i, t in enumerate(tgt)]
        pad_n = (SEQ_LEN - 1) - len(inp)
        if pad_n > 0:
            inp = inp + [pad_id] * pad_n
            mtgt = mtgt + [-100] * pad_n
        xs.append(inp)
        ys.append(mtgt)

    X = torch.tensor(xs, dtype=torch.long)
    Y = torch.tensor(ys, dtype=torch.long)
    print(f"Encoded tensor dataset: {X.shape}", flush=True)

    device = torch.device("mps" if torch.backends.mps.is_available() else "cpu")
    cfg = Config(
        arm="ple",
        vocab_size=vs,
        d_model=d_model,
        n_layers=n_layers,
        n_heads=n_heads,
        ffn_hidden=ffn_hidden,
        seq_len=SEQ_LEN,
        ple_dim=ple_dim,
        rope_theta=10000.0,
    )
    model = TinyLM(cfg).to(device)
    n_params = sum(p.numel() for p in model.parameters())
    print(f"=== 3. Training {tag.upper()} PLE TinyLM ({n_params/1e6:.2f}M params) on {device} ===", flush=True)

    EPOCHS = args.epochs
    BATCH = 64
    LR = lr_base
    opt = torch.optim.AdamW(model.parameters(), lr=LR, weight_decay=0.01, betas=(0.9, 0.95))
    total_steps = (len(X) // BATCH) * EPOCHS
    step = 0

    model.train()
    for ep in range(1, EPOCHS + 1):
        perm = torch.randperm(len(X))
        ep_loss = 0.0
        nb = 0
        for i in range(0, len(X) - BATCH + 1, BATCH):
            idx = perm[i : i + BATCH]
            xb, yb = X[idx].to(device), Y[idx].to(device)
            step += 1
            if step < 150:
                lr = LR * (step / 150.0)
            else:
                prog = (step - 150) / max(1, total_steps - 150)
                lr = LR * (0.1 + 0.9 * 0.5 * (1.0 + math.cos(math.pi * min(1.0, prog))))
            for pg in opt.param_groups:
                pg["lr"] = lr

            logits, _ = model(xb)
            loss = F.cross_entropy(logits.reshape(-1, vs), yb.reshape(-1), ignore_index=-100)
            opt.zero_grad(set_to_none=True)
            loss.backward()
            torch.nn.utils.clip_grad_norm_(model.parameters(), 1.0)
            opt.step()
            ep_loss += float(loss.item())
            nb += 1
        print(f"  [{tag.upper()}] Epoch {ep}/{EPOCHS} | loss={ep_loss/max(1,nb):.4f} | lr={lr:.5f} | elapsed={time.time()-t0:.1f}s", flush=True)

    print(f"=== 4. Exporting 4-bit {tag.upper()} Staging Model & Tokenizer ===", flush=True)
    export_ctk1(tok, OUT_DIR / f"curator_couch_tok_{tag}.bin")
    export_ple(model, cfg, vs, OUT_DIR / f"curator_couch_llm_{tag}.bin")
    print(f"[{tag.upper()}] ALL DONE in {time.time()-t0:.1f}s!", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
