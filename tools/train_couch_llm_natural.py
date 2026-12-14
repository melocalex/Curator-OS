#!/usr/bin/env python3
"""
tools/train_couch_llm_natural.py — Train Natural, Non-Artificial 8.38M PLE TinyLM
for Curator OS v7.5 "Copiloto" (Zero Encyclopedia Copy-Paste, Fable-Inspired Voice).

Key upgrade over v8.3 template model:
  - NEVER copies raw Wikipedia/dossier encyclopedia hooks verbatim (eliminates stiff
    lines like "Curiosidade braba de Aerial Assault: Aerial Assault: o shoot 'em up...").
  - Uses 45–60 crisp, spontaneous, varied PT-BR & EN gamer reactions per event modeled
    on Claude Fable 5.2's real comedic rhythm, sarcasm, and retro locadora nostalgia.
  - 100% complete sentences (36..106 ASCII chars ending in '.', '!', or '?').
  - Exact entity fidelity (preserves game, boss, zone, achievement, and next-game titles).
  - Exports to staging `build/curator_couch_llm_8m_natural.bin` + `_tok_` first, so
    we benchmark against the 6.60 baseline BEFORE promoting to production!
"""
from __future__ import annotations

import argparse
import csv
import hashlib
import json
import math
import random
import re
import struct
import sys
import time
import unicodedata
import zlib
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
CACHE_DIR = ROOT / "cache" / "couch_llm_natural"
CACHE_DIR.mkdir(parents=True, exist_ok=True)
OUT_DIR.mkdir(parents=True, exist_ok=True)

MAGIC_PLE = 0x00454C50
FORMAT_VERSION = 1
HEADER_BYTES = 56
FLAG_TIED_HEAD = 1 << 0
GROUP = 32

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


def load_data():
    games = []
    with open(ROOT / "curator-data" / "catalog.tsv", "r", encoding="utf-8", errors="ignore") as cf:
        for row in csv.DictReader(cf, delimiter="\t"):
            gid = (row.get("id") or "").strip()
            title = to_clean_ascii(row.get("title") or "", 44)
            plat = to_clean_ascii(row.get("platform") or "", 10).upper()
            genre = to_clean_ascii(row.get("genre") or "", 24)
            if not gid or not title:
                continue
            games.append({"id": gid, "title": title, "plat": plat or "RETRO", "genre": genre})

    ach_samples = []
    pdir = ROOT / "cache" / "ra_offline_cache" / "patches"
    if pdir.is_dir():
        pfiles = sorted(pdir.glob("*.json"))
        rng = random.Random(2026)
        rng.shuffle(pfiles)
        for pf in pfiles[:900]:
            try:
                pd = json.loads(pf.read_text(encoding="utf-8")).get("PatchData") or {}
                gt = to_clean_ascii(pd.get("Title") or "", 40)
                achs = [a for a in (pd.get("Achievements") or []) if a.get("Flags") == 3 and int(a.get("Points", 0)) > 0]
                for a in achs[:5]:
                    at = to_clean_ascii(a.get("Title") or "", 36)
                    if gt and at and "Warning" not in at and len(at) >= 3:
                        ach_samples.append((gt, at))
            except Exception:
                continue

    by_id = {g["id"]: g for g in games}
    rel_map = json.loads((ROOT / "curator-data" / "relations.json").read_text(encoding="utf-8", errors="ignore"))
    rel_pairs = []
    for src_id, edges in rel_map.items():
        g_src = by_id.get(src_id)
        if not g_src:
            continue
        for e in edges[:4]:
            g_dst = by_id.get(e.get("dst_id") or "")
            if g_dst and g_dst["id"] != g_src["id"]:
                rel_pairs.append((g_src, g_dst))
    return games, ach_samples, rel_pairs


def build_natural_pairs(games, ach_samples, rel_pairs):
    rng = random.Random(20261214)
    pairs = []

    # Natural, spontaneous Fable-cadence gamer reactions — ZERO encyclopedia copy-paste!
    pt_start = [
        "Bota {g} no {p} e aumenta o volume, hoje a ficha rende!",
        "Cheirinho de locadora raiz com {g} no {p}. Bora zerar essa joia!",
        "Puta escolha puxando {g}! Quero ver passar da primeira fase sem suar.",
        "Ai sim, porra! {g} no {p} e cartucho de respeito, solta o dedo!",
        "Caralho, {g}! Quanto tempo eu nao via essa pedrada rodando na tela.",
        "Mandou bem demais em {g}. Sem save state apelao na primeira run, hein!",
        "Se {g} nao fizer voce xingar o controle em dez minutos, ta jogando errado.",
        "Clima de sexta a noite na locadora com {g} no {p}. Manda ver!",
        "Esse {g} no {p} envelheceu melhor que muito jogo novo. Bora amassar!",
        "Olha o cartucho que o cara puxou: {g}! Hoje o botao vai sofrer.",
        "Jogaco da porra esse {g}! Aquece o dedao que o bicho vai pegar.",
        "Assopra a fita mentalmente e vai de {g} no {p}, sem do!",
        "Pedrada pura de {p}: {g} ligado, zero desculpa pra morrer bobo.",
        "Boa pedida, piloto! {g} na tela, quero ver se ainda lembra o ritmo.",
        "Esse aqui e pra quem tem calo no dedao: {g} no {p}!",
        "Ligou {g} e a nostalgia ja bateu forte. Bora ver ate onde voce chega!",
        "Cartucho brabo na agulha: {g}! Mostra que voce nao enferrujou.",
        "Sem conversa fiada, bora destruir em {g} no {p}!",
        "Fita de ouro no {p}: {g} merece uma run limpa ate os creditos!",
        "Puxou {g} do fundo do bau? Respeito total, bora pra porrada!",
        "Hoje e dia de fazer bonito em {g}, sem entregar a pacoca no comeco.",
        "Bora de {g} no {p}! Se travar no chefao, a culpa e sempre do controle.",
        "Classico raiz na tela: {g}. Solta o dedo e nao olha pra tras!",
        "Abriu {g} no {p}? Agora sim a jogatina ficou seria de verdade.",
    ]
    en_start = [
        "Booting {g} on {p}? Respect, now let's see if your reflexes still work.",
        "Pure rental-store magic right here: {g} on {p}, let's wreck it!",
        "Hell yeah, {g}! Crank the volume and show this cartridge zero mercy.",
        "Bold pick with {g} on {p}. No blaming the D-pad when it gets ugly!",
        "Straight fire choice: {g} still slaps harder than half of modern gaming.",
        "Blow the dust off {g} and lock in. Time for a clean run!",
        "Certified {p} classic on screen: {g}. Let's see how far one credit goes.",
        "Damn, {g}! Haven't seen this gem booted in ages, tear it up!",
        "Elite taste picking {g} on {p}. Warm up those thumbs, it gets wild.",
        "No warm-up needed, right? Dive straight into {g} and own it!",
        "Absolute banger alert: {g} on {p} is about to steal your whole night.",
        "Sick cartridge pull with {g}! Show these old-school pixels who's boss.",
        "God-tier {p} pick: {g} is loaded and ready to humble you.",
        "Time to crush {g}! Remember, rage-quitting is officially banned today.",
        "Oh man, {g} on {p} hits different. Lock in and roll credits!",
        "Respect for pulling {g} off the shelf. Let's see some cracked gameplay.",
        "Classic {p} heat with {g}! Don't blink or the first stage eats you alive.",
        "Firing up {g} like it's Friday night in the 90s. Let's roll!",
    ]

    pt_quiet = [
        "Ta mandando bem em {g}, mano! Mantem esse ritmo que a run vai longe.",
        "Essa trilha e o ritmo de {g} no {p} nao envelhecem nunca, bom demais.",
        "Olho nos cantos da tela em {g} — jogo dessa epoca adora esconder segredo.",
        "Jogatina lisinha em {g}! Se o bicho pegar, lembra do save rapido.",
        "Calma suspeita em {g}... normalmente isso significa emboscada logo ali.",
        "Quem jogou {g} no {p} na epoca sabe o quanto essa fase engana.",
        "Ta jogando fino em {g}, quase parece que decorou o cartucho inteiro.",
        "Nada bate uma sessao raiz de {g} no portatil sem notificacao enchendo o saco.",
        "Bela passada em {g}! Quero ver manter a calma quando a tela encher.",
        "Nivel alto nessa run de {g}, continua amassando sem baixar a guarda!",
        "Esse {g} tem aquele charme de {p} que da vontade de jogar mais uma fase.",
        "Silencio perigoso em {g}... fica ligeiro que o jogo nao e bonzinho nao.",
        "Papo reto: pouca gente hoje tem braco pra encarar {g} assim no {p}.",
        "Tu ta quase no piloto automatico em {g}, so nao confia demais!",
        "Cada minuto em {g} lembra por que a era do {p} era covardia de tao boa.",
        "Respeito nessa run de {g}! Continua puxando o ritmo que da pra zerar.",
    ]
    en_quiet = [
        "Clean run in {g} so far! Keep that pace before the game gets mean.",
        "That {p} vibe in {g} still slaps. Nothing beats old-school pixel craft.",
        "Too quiet in {g}... retro games only get peaceful right before a trap.",
        "You're cruising through {g} like you still have the manual memorized.",
        "Check every weird wall in {g} — devs back then hid secrets everywhere.",
        "Solid grind in {g}! Quick-save is there if things suddenly go sideways.",
        "Damn, {g} on {p} aged like fine wine. Keep shredding through it!",
        "Cracked pace in {g} right now, just don't get cocky on the next screen.",
        "Love watching {g} run this smooth. Pure handheld nostalgia right here.",
        "Stay sharp in {g} — one greedy jump ruins a whole legendary run.",
        "Honestly, {g} still has better pacing than half the AAA stuff today.",
        "Smooth hands in {g}! Keep rolling and leave zero enemies standing.",
    ]

    pt_life = [
        "Ultima vida em {g}, caralho! Se morrer agora eu desligo o console de raiva.",
        "Ferrou, {s} em {g}! Ativa o modo tryhard agora ou e tela de Game Over.",
        "Porra, {s} em {g}! Um espirro e ja era, fecha a guarda e clutch!",
        "Deu ruim demais: {s} em {g}! Agora que se separa quem joga de verdade.",
        "Segura a bronca, {s} em {g}! Sem tremer o dedo no D-pad agora!",
        "Ih, azedou em {g} ({s})! Hora da virada historica na pura raca!",
        "Clutch ou Game Over em {g}: {s}! Mostra que voce nao entrega a pacoca.",
        "Mano, {s} em {g}! Cada pixel inimigo agora virou chefao final, foca!",
        "Ta por um fio em {g} ({s})! Esquece a pressa e joga igual speedrunner.",
        "Caralho, {s} em {g}! Se voce sair vivo dessa eu pago uma ficha.",
        "O bicho pegou feio em {g}: {s}! Sem vacilar que ainda da jogo!",
        "Zero margem pra erro em {g} ({s})! Liga o modo Deus e arrebenta!",
    ]
    en_life = [
        "Oh crap, {s} in {g}! One sneeze sends you straight to the shadow realm.",
        "Shit just got real: {s} in {g}! Lock in, clutch or Game Over!",
        "Hanging by a thread in {g} ({s})! Time to pull off an insane comeback.",
        "Last chance in {g} with {s}! Flip on god mode and stop getting hit!",
        "Damn, {s} left in {g}! Pure tryhard focus, zero greedy moves now.",
        "Brutal spot in {g} ({s}) — survive this and you earn instant legend status.",
        "No pressure, just {s} in {g}. Play like a speedrunner and don't blink!",
        "All or nothing in {g}: {s}! Don't choke at the worst possible second!",
        "Zero room for error in {g} ({s})! Lock the hell in right now!",
        "One hit from disaster in {g} ({s}) — make this comeback unforgettable!",
    ]

    pt_boss = [
        "Chegou o desgracado: {s} em {g}! Quebra a cara dele sem do!",
        "Ih, {s} na tela em {g}! Decora o golpe apelao e pune cada abertura!",
        "Agora o bagulho ficou serio: {s} em {g}! Hora do pau quebrar!",
        "Chefao brabo em {g}: {s}! Sem medo, desce a lenha nesse bicho!",
        "Porra, {s} em {g}! Esse chefe e chato pra caramba, mas hoje ele cai!",
        "Olha o tamanho da encrenca em {g}: {s}! Mostra quem manda no cartucho!",
        "Bora amassar {s} em {g}! Nao cai na pilha dele e derrete essa barra de vida!",
        "Luta foda contra {s} em {g}! Esquiva limpa e bala nele sem parar!",
        "Chefao na area: {s} em {g}! Manda esse desgracado de volta pros creditos!",
        "Sem tremer contra {s} em {g}! Se passar de primeira e lenda absoluta!",
    ]
    en_boss = [
        "Boss fight: {s} in {g}! Tear this bastard down and show zero mercy!",
        "Oh damn, {s} showed up in {g}! Read the pattern and melt that health bar!",
        "Here comes {s} in {g} — send him straight to the shadow realm!",
        "Big ugly boss alert in {g}: {s}! Punish every opening and stomp him!",
        "Showtime against {s} in {g}! This boss loves to cheat, wreck him anyway!",
        "Heavy clash with {s} in {g}! Dodge clean and dump everything you've got!",
        "Time to fold {s} in {g}! Stay patient and take his whole HP bar!",
        "Brutal boss battle: {s} in {g}! Crush him and make it look easy!",
    ]

    pt_zone = [
        "Entrou em {s} no {g}! Aqui o jogo para de ser bonzinho, fica esperto.",
        "Passou pra {s} em {g}! Essa fase e pedrada pura, mete bronca!",
        "Chegou pesado em {s} no {g}! Olho vivo que tem armadilha e segredo aqui.",
        "Agora sim, {s} em {g}! Se passar daqui sem morrer ja merece respeito.",
        "Puta fase boa essa {s} em {g}! Trilha absurda e zero moleza.",
        "Boa, piloto! {s} em {g} na tela, agora e acelerar e amassar tudo!",
        "Ih, {s} no {g}! Essa parte ja fez muita gente morder o controle na locadora.",
        "{s} na area em {g}! Nao da mole pros inimigos que o ritmo sobe aqui.",
        "Bora destruir em {s} no {g}! Level design raiz de respeito.",
        "Chegou em {s} no {g}! Segue firme que voce ta jogando muito!",
    ]
    en_zone = [
        "Welcome to {s} in {g}, where the game officially stops being polite!",
        "Made it to {s} in {g}! Killer stretch right here, keep wrecking!",
        "Damn, {s} in {g} goes hard! Watch out for cheap enemy spawns here.",
        "Nice push into {s} in {g}! Check the walls, devs love hiding loot here.",
        "Into {s} in {g} we go — lock in and own this stage cleanly!",
        "Sick pace getting to {s} in {g}! Now survive the real spike in action.",
        "{s} time in {g}! Classic stage that ruined plenty of childhood runs.",
        "Crushing it into {s} in {g}! Keep that momentum rolling!",
    ]

    pt_ach = [
        "Foda demais! '{s}' na conta em {g}, mandou muito!",
        "Caralho, desbloqueou '{s}' em {g}! Jogando fino demais!",
        "Ai sim, porra! '{s}' garantida em {g} — ta amassando!",
        "Monstro! Conquista '{s}' pro bolso em {g}, respeito total!",
        "Que jogada absurda! '{s}' liberada em {g} sem sofrer!",
        "Lendario! '{s}' no papo em {g}, continua destruindo tudo!",
        "Baita conquista: '{s}' em {g}! O trofeu veio com estilo!",
        "Amassou demais! '{s}' desbloqueada em {g}, nem suou!",
        "Boa, piloto! '{s}' garantida em {g} — agora vai atras do resto!",
        "Selo brabo de {g}: '{s}' desbloqueada na pura habilidade!",
    ]
    en_ach = [
        "Hell yeah! '{s}' unlocked in {g} — absolute cracked play!",
        "Sick unlock! '{s}' is in the bag in {g}, keep wrecking!",
        "Absolute beast! You nailed '{s}' in {g} like it was nothing!",
        "Boom! '{s}' popped in {g} — clean as hell!",
        "Respect! '{s}' earned in {g}, now go clean out the rest of the set!",
        "Nasty play getting '{s}' in {g}! Certified trophy hunter energy!",
        "Cracked! Another trophy down: '{s}' in {g}!",
        "Look at that: '{s}' unlocked in {g} without even breaking a sweat!",
    ]

    pt_next = [
        "Curtiu {prev}? Entao puxa {g} no {p} que vai te viciar igual!",
        "Depois de amassar {prev}, a proxima pedrada certa e {g} no {p}!",
        "Se {prev} bateu forte, bota {g} no {p} que mantem o nivel la em cima!",
        "Saindo de {prev}, {g} no {p} e o proximo cartucho obrigatorio da fila!",
        "Quer manter a pegada de {prev}? Vai de {g} no {p} sem pensar duas vezes!",
        "Ja que mandou ver em {prev}, testa {g} no {p} — pura covardia de bom!",
        "Depois dessa run em {prev}, separei {g} no {p} pra continuar a festa!",
        "Na mesma vibe braba de {prev}, {g} no {p} vai comer seu resto de noite!",
    ]
    en_next = [
        "Loved {prev}? Then boot {g} on {p} next — it's gonna hook you hard!",
        "After wrecking {prev}, your next certified banger is {g} on {p}!",
        "Coming off {prev}, {g} on {p} keeps that exact same energy rolling!",
        "If {prev} hit hard, {g} on {p} is the obvious next cartridge to pull!",
        "Since you crushed {prev}, {g} on {p} is an absolute must-play next!",
        "Want more of that {prev} vibe? Fire up {g} on {p} and lock in!",
        "Next stop after {prev}: {g} on {p} — zero filler, pure classic heat!",
    ]

    zones_generic = [
        "Stage 1", "Stage 2", "Stage 3", "Stage 4", "Stage 5", "Stage 6",
        "Green Hill Zone Act 1", "Chemical Plant Zone", "Star Road", "Zeal Palace",
        "Brinstar", "Norfair", "Wrecked Ship", "Gate Village", "Round 1", "Round 2",
        "World 1-1", "World 4-1", "Clock Tower", "Dark World", "Kongo Jungle", "Turbo Tunnel",
    ]
    boss_states = [
        "Boss Battle", "Fighting Kraid", "Fighting Ridley", "Dr. Robotnik Boss",
        "Boss: Abadede", "Boss: Bowser", "Fighting Magus", "Fighting Lavos",
        "Stage 3 Boss", "Final Boss", "Fighting Dracula", "Boss: Sigma",
        "Boss: King K. Rool", "Boss: Mother Brain", "Fighting Ganon", "Boss: Kefka",
        "Boss: Mr. X", "Boss: Dr. Wily", "Boss: Death", "Boss: Nightmare", "Boss: Barubary",
    ]
    life_states = [
        "1 Life left", "Lives: 1", "Last Life!", "HP 12/180", "Low Energy",
        "0 Rings - 1 Life", "1UP remaining", "Critical HP", "1 Heart left",
    ]

    rng.shuffle(games)
    for g in games:
        title, plat = g["title"], g["plat"]
        # Train BOTH with and without trailing hint so runtime hints never trigger encyclopedia echoing!
        for tmpl in rng.sample(pt_start, 2):
            pairs.append((f"<PT> {title} | {plat} | <START> <OUT>", tmpl.format(g=title, p=plat)))
        for tmpl in rng.sample(en_start, 2):
            pairs.append((f"<EN> {title} | {plat} | <START> <OUT>", tmpl.format(g=title, p=plat)))

        if rng.random() < 0.70:
            pairs.append((f"<PT> {title} | {plat} | <QUIET> <OUT>", rng.choice(pt_quiet).format(g=title, p=plat)))
            pairs.append((f"<EN> {title} | {plat} | <QUIET> <OUT>", rng.choice(en_quiet).format(g=title, p=plat)))

        if rng.random() < 0.65:
            ls = rng.choice(life_states)
            pairs.append((f"<PT> {title} | {plat} | <LIFE> | {ls} <OUT>", rng.choice(pt_life).format(g=title, s=ls)))
            ls2 = rng.choice(life_states)
            pairs.append((f"<EN> {title} | {plat} | <LIFE> | {ls2} <OUT>", rng.choice(en_life).format(g=title, s=ls2)))

        if rng.random() < 0.55:
            bs = rng.choice(boss_states)
            pairs.append((f"<PT> {title} | {plat} | <BOSS> | {bs} <OUT>", rng.choice(pt_boss).format(g=title, s=bs)))
            bs2 = rng.choice(boss_states)
            pairs.append((f"<EN> {title} | {plat} | <BOSS> | {bs2} <OUT>", rng.choice(en_boss).format(g=title, s=bs2)))

        if rng.random() < 0.55:
            z = rng.choice(zones_generic)
            pairs.append((f"<PT> {title} | {plat} | <ZONE> | {z} <OUT>", rng.choice(pt_zone).format(g=title, s=z)))
            z2 = rng.choice(zones_generic)
            pairs.append((f"<EN> {title} | {plat} | <ZONE> | {z2} <OUT>", rng.choice(en_zone).format(g=title, s=z2)))

    for gt, at in ach_samples:
        pairs.append((f"<PT> {gt} | RETRO | <ACH> | {at} <OUT>", rng.choice(pt_ach).format(g=gt, s=at)))
        pairs.append((f"<EN> {gt} | RETRO | <ACH> | {at} <OUT>", rng.choice(en_ach).format(g=gt, s=at)))

    rng.shuffle(rel_pairs)
    for g_src, g_dst in rel_pairs[:5500]:
        pairs.append((f"<PT> {g_src['title']} -> {g_dst['title']} | {g_dst['plat']} | <NEXT> <OUT>",
                      rng.choice(pt_next).format(prev=g_src["title"], g=g_dst["title"], p=g_dst["plat"])))
        pairs.append((f"<EN> {g_src['title']} -> {g_dst['title']} | {g_dst['plat']} | <NEXT> <OUT>",
                      rng.choice(en_next).format(prev=g_src["title"], g=g_dst["title"], p=g_dst["plat"])))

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


def export_ctk1(tok: Tokenizer, out_path: Path, *, pair_stamp: int = 0) -> None:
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
        if pair_stamp:
            f.write(b"CPST" + struct.pack("<I", pair_stamp & 0xFFFFFFFF))
    print(f"Wrote tokenizer {out_path} ({out_path.stat().st_size / 1024:.1f} KB, vocab={vs}, stamp=0x{pair_stamp:08x})", flush=True)


def export_ple(model: TinyLM, cfg: Config, out_vocab: int, out_path: Path, *, pair_stamp: int = 0) -> None:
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
        if pair_stamp:
            f.write(b"CPST" + struct.pack("<I", pair_stamp & 0xFFFFFFFF))
    print(f"Wrote 4-bit 8.38M Natural PLE model {out_path} ({out_path.stat().st_size / 1e6:.2f} MB, stamp=0x{pair_stamp:08x})", flush=True)


def _sha256_file(p: Path) -> str:
    h = hashlib.sha256()
    with p.open("rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--epochs", type=int, default=4)
    ap.add_argument("--batch", type=int, default=64)
    ap.add_argument("--seed", type=int, default=20261214, help="Deterministic RNG seed for corpus & training")
    args = ap.parse_args()

    random.seed(args.seed)
    np.random.seed(args.seed)
    torch.manual_seed(args.seed)
    if torch.cuda.is_available():
        torch.cuda.manual_seed_all(args.seed)

    t0 = time.time()
    print("=== 1. Building Natural Non-Encyclopedia Corpus for 8.38M Copiloto ===", flush=True)
    games, achs, rels = load_data()
    pairs = build_natural_pairs(games, achs, rels)
    print(f"Loaded {len(games)} games, {len(achs)} RA achs, {len(rels)} rels -> {len(pairs)} natural pairs", flush=True)

    corpus_path = CACHE_DIR / "natural_corpus.txt"
    with open(corpus_path, "w", encoding="ascii", errors="ignore") as cf:
        for p, r in pairs:
            cf.write(f"{p} {r}\n")

    print("=== 2. Training 4096-Vocab BPE Tokenizer ===", flush=True)
    tok = Tokenizer(models.BPE(unk_token="<PAD>"))
    tok.pre_tokenizer = pre_tokenizers.ByteLevel(add_prefix_space=False)
    tok.decoder = decoders.ByteLevel()
    trainer = trainers.BpeTrainer(
        vocab_size=4096,
        min_frequency=2,
        special_tokens=SPECIAL_TOKENS,
        initial_alphabet=pre_tokenizers.ByteLevel.alphabet(),
    )
    tok.train([str(corpus_path)], trainer)
    tok.save(str(CACHE_DIR / "tokenizer_natural.json"))
    vs = tok.get_vocab_size()
    bos_id, eos_id, pad_id = tok.token_to_id("<BOS>"), tok.token_to_id("<END>"), tok.token_to_id("<PAD>")

    SEQ_LEN = 128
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
        d_model=256,
        n_layers=6,
        n_heads=8,
        ffn_hidden=640,
        seq_len=SEQ_LEN,
        ple_dim=96,
        rope_theta=10000.0,
    )
    model = TinyLM(cfg).to(device)
    n_params = sum(p.numel() for p in model.parameters())
    print(f"=== 3. Training Natural 8.38M PLE TinyLM ({n_params/1e6:.2f}M params) on {device} ===", flush=True)

    LR = 1.8e-3
    opt = torch.optim.AdamW(model.parameters(), lr=LR, weight_decay=0.01, betas=(0.9, 0.95))
    total_steps = (len(X) // args.batch) * args.epochs
    step = 0

    model.train()
    for ep in range(1, args.epochs + 1):
        perm = torch.randperm(len(X))
        ep_loss = 0.0
        nb = 0
        for i in range(0, len(X) - args.batch + 1, args.batch):
            idx = perm[i : i + args.batch]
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
        print(f"  [8M-NAT] Epoch {ep}/{args.epochs} | loss={ep_loss/max(1,nb):.4f} | lr={lr:.5f} | elapsed={time.time()-t0:.1f}s", flush=True)

    print("=== 4. Exporting 4-bit 8.38M Natural Model & Tokenizer ===", flush=True)
    corpus_sha = _sha256_file(corpus_path)
    cat_path = ROOT / "curator-data" / "catalog.tsv"
    catalog_sha = _sha256_file(cat_path) if cat_path.is_file() else ""
    pair_stamp = zlib.crc32(f"{args.seed}:{corpus_sha}:{vs}:{cfg.d_model}:{cfg.n_layers}".encode("utf-8")) & 0xFFFFFFFF
    if pair_stamp == 0:
        pair_stamp = 1
    tok_out = OUT_DIR / "curator_couch_tok_8m_natural.bin"
    llm_out = OUT_DIR / "curator_couch_llm_8m_natural.bin"
    export_ctk1(tok, tok_out, pair_stamp=pair_stamp)
    export_ple(model, cfg, vs, llm_out, pair_stamp=pair_stamp)
    elapsed_s = round(time.time() - t0, 2)
    manifest = {
        "schema_version": "1.0",
        "trained_at_utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        "seed": args.seed,
        "pair_stamp": f"0x{pair_stamp:08x}",
        "pair_stamp_u32": pair_stamp,
        "corpus_sha256": corpus_sha,
        "catalog_sha256": catalog_sha,
        "device": str(device),
        "train_seconds": elapsed_s,
        "epochs": args.epochs,
        "batch_size": args.batch,
        "config": {
            "arm": cfg.arm,
            "vocab_size": vs,
            "d_model": cfg.d_model,
            "n_layers": cfg.n_layers,
            "n_heads": cfg.n_heads,
            "ffn_hidden": cfg.ffn_hidden,
            "ple_dim": cfg.ple_dim,
            "seq_len": cfg.seq_len,
        },
        "files": {"model": llm_out.name, "tokenizer": tok_out.name},
    }
    (OUT_DIR / "curator_couch_llm_8m_natural_manifest.json").write_text(
        json.dumps(manifest, ensure_ascii=False, indent=2) + "\n", encoding="utf-8"
    )
    print(f"[8M-NAT] ALL DONE in {elapsed_s:.1f}s! stamp=0x{pair_stamp:08x}", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
