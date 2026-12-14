#!/usr/bin/env python3
"""
tools/train_couch_llm.py — Train & Export the On-Device Curator Couch Friend PLE TinyLM
("Amigo de Sofa" / "Couch Friend") using MIT-licensed slvDev/esp32-ai architecture.

Grounded strictly on Curator OS's real database:
  - curator-data/deep_dossiers.json (6,120 games)
  - curator-data/community_insights.json (4,747 player insights)
  - curator-data/secrets_legends.json (verified secrets)
  - curator-data/brazil_memory_shelf.json (Brazilian gaming memories)
  - cache/ra/offline_cache/patches/*.json (real RichPresence & achievement titles)

Exports:
  - build/curator_couch_llm.bin  (exact slvDev/esp32-ai "PLE\\0" 4-bit binary for runtime/llm.h)
  - build/curator_couch_tok.bin  (CTK1 compact tokenizer table for C99 inference)
"""
from __future__ import annotations

import sys as _archive_sys
if "--i-know-this-is-destructive" not in _archive_sys.argv:
    _archive_sys.stderr.write(
        "ERROR: Archived legacy script in tools/archive/. It may overwrite versioned catalog/data or delete ROMs.\n"
        "Pass --i-know-this-is-destructive if you really intend to run it.\n"
    )
    raise SystemExit(2)


import json
import math
import os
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
CACHE_DIR = ROOT / "cache" / "couch_llm"
CACHE_DIR.mkdir(parents=True, exist_ok=True)
OUT_DIR.mkdir(parents=True, exist_ok=True)

MAGIC_PLE = 0x00454C50  # "PLE\0"
FORMAT_VERSION = 1
HEADER_BYTES = 56
FLAG_TIED_HEAD = 1 << 0
GROUP = 64  # divides d_model=160? wait: 160/32=5, 64/32=2 -> use GROUP=32 for exact alignment!
GROUP = 32

SPECIAL_TOKENS = [
    "<PAD>", "<BOS>", "<END>", "<OUT>",
    "<PT>", "<EN>",
    "<START>", "<ZONE>", "<LIFE>", "<BOSS>", "<ACH>", "<QUIET>", "<PITCH>", "<NEXT>",
]


def to_clean_ascii(s: str, max_len: int = 120) -> str:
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


def load_real_curator_data() -> tuple[list[dict], dict[str, list[str]], dict[str, list[str]], list[tuple[str, str, str]]]:
    import csv
    dossiers_by_id: dict[str, dict] = {}
    dossiers_path = ROOT / "curator-data" / "deep_dossiers.json"
    if dossiers_path.is_file():
        dossiers_by_id = json.loads(dossiers_path.read_text(encoding="utf-8"))

    games: list[dict] = []
    cat_path = ROOT / "curator-data" / "catalog.tsv"
    if cat_path.is_file():
        with open(cat_path, "r", encoding="utf-8", errors="ignore") as cf:
            reader = csv.DictReader(cf, delimiter="\t")
            for row in reader:
                gid = (row.get("id") or "").strip()
                title = to_clean_ascii(row.get("title") or "", 44)
                plat = to_clean_ascii(row.get("platform") or "", 10).upper()
                if not gid or not title:
                    continue
                dd = dossiers_by_id.get(gid) or {}
                games.append({
                    "id": gid,
                    "title": title,
                    "plat": plat or "RETRO",
                    "year": (row.get("year") or "").strip(),
                    "dev": to_clean_ascii(row.get("dev") or "", 28),
                    "hook_pt": first_sentence(dd.get("hook_pt") or row.get("hook_pt") or "", 80),
                    "hook_en": first_sentence(dd.get("hook_en") or row.get("hook_en") or "", 80),
                    "play_pt": first_sentence(dd.get("play_pt") or "", 80),
                    "play_en": first_sentence(dd.get("play_en") or "", 80),
                    "why_pt": first_sentence(dd.get("why_pt") or "", 80),
                    "why_en": first_sentence(dd.get("why_en") or "", 80),
                    "trivia_pt": first_sentence(dd.get("trivia_pt") or row.get("trivia_pt") or "", 80),
                    "trivia_en": first_sentence(dd.get("trivia_en") or row.get("trivia_en") or "", 80),
                })

    secrets_by_id: dict[str, list[str]] = {}
    sec_path = ROOT / "curator-data" / "secrets_legends.json"
    if sec_path.is_file():
        sraw = json.loads(sec_path.read_text(encoding="utf-8"))
        slist = sraw if isinstance(sraw, list) else (sraw.get("items") or sraw.get("secrets") or [])
        for it in slist:
            if not isinstance(it, dict):
                continue
            gid = it.get("game_id") or it.get("id") or ""
            txt = first_sentence(it.get("text_pt") or it.get("text_en") or it.get("body_pt") or "", 78)
            if gid and txt:
                secrets_by_id.setdefault(gid, []).append(txt)

    voices_by_id: dict[str, list[str]] = {}
    vpath = ROOT / "curator-data" / "community_insights.json"
    if vpath.is_file():
        vraw = json.loads(vpath.read_text(encoding="utf-8"))
        vlist = vraw if isinstance(vraw, list) else (vraw.get("insights") or [])
        for it in vlist:
            if not isinstance(it, dict):
                continue
            gid = it.get("game_id") or ""
            txt = first_sentence(it.get("summary_pt") or it.get("text_pt") or it.get("text_en") or "", 74)
            if gid and txt and len(txt) >= 18:
                voices_by_id.setdefault(gid, []).append(txt)

    # Sample real achievement names from cached RA patches
    ach_samples: list[tuple[str, str, str]] = []
    patches_dir = ROOT / "cache" / "ra_offline_cache" / "patches"
    if patches_dir.is_dir():
        pfiles = sorted(patches_dir.glob("*.json"))
        rng = random.Random(42)
        rng.shuffle(pfiles)
        for pf in pfiles[:500]:
            try:
                pd = json.loads(pf.read_text(encoding="utf-8")).get("PatchData") or {}
                gt = to_clean_ascii(pd.get("Title") or "", 40)
                achs = [a for a in (pd.get("Achievements") or []) if a.get("Flags") == 3 and int(a.get("Points", 0)) > 0]
                for a in achs[:4]:
                    at = to_clean_ascii(a.get("Title") or "", 36)
                    ad = first_sentence(a.get("Description") or "", 52)
                    if gt and at and "Warning" not in at:
                        ach_samples.append((gt, at, ad))
            except Exception:
                continue

    return games, secrets_by_id, voices_by_id, ach_samples


def build_training_pairs(games, secrets_by_id, voices_by_id, ach_samples) -> list[tuple[str, str]]:
    rng = random.Random(1337)
    pairs: list[tuple[str, str]] = []

    zones_generic = [
        "Stage 1", "Stage 2", "Stage 3", "Stage 4", "Stage 5",
        "Green Hill Zone Act 1", "Green Hill Zone Act 2", "Chemical Plant Zone",
        "Yoshi's Island 1", "Donut Plains 2", "Vanilla Dome", "Forest of Illusion",
        "Guardia Forest 600 AD", "Millennial Fair", "Magus Castle",
        "Brinstar", "Norfair", "Maridia", "Tourian",
        "Gate Village", "Windia", "Round 1", "Round 2", "Round 3",
        "World 1-1", "World 1-2", "World 4-1", "World 8-1",
        "Castle Entrance", "Clock Tower", "Emerald Hill", "Hyrule Field",
        "Dark World", "Kongo Jungle", "Vine Valley", "Amusement Park",
        "Highway Stage", "Armored Armadillo", "Launch Octopus",
    ]
    boss_states = [
        "Boss Battle", "Fighting Kraid", "Fighting Ridley", "Dr. Robotnik Boss",
        "Boss: Abadede", "Boss: Bowser", "Fighting Magus", "Fighting Lavos",
        "Stage 3 Boss", "Final Boss", "Mini-Boss Fight", "Boss Room",
    ]
    life_states = [
        "1 Life left", "Lives: 1", "Last Life!", "HP 12/180", "Low Energy",
        "0 Rings · 1 Life", "1UP remaining", "Critical HP",
    ]

    # Rich conversational variety so pressing "Nova frase IA" / playing multiple sessions always feels fresh!
    pt_start_h = [
        "Opa, {g}! {h} Bora mandar ver!",
        "Boa escolha com {g}! {h}",
        "Adoro {g}! {h} Puxa o controle e bora!",
        "Clima de sofa ligado com {g}. {h}",
        "Esse {g} e classico demais! {h}",
        "Senta ai que {g} merece respeito: {h}",
        "Se liga em {g} no {p}! {h}",
        "Liguei o modo sofa pra {g}. {h} Aproveita!",
        "Que pedida, {g}! {h} Vai ser bom demais.",
        "Cartucho de peso na tela: {g}! {h}",
    ]
    pt_start_no = [
        "Opa, {g}! Puxa o controle que essa sessao promete.",
        "Bora de {g} no {p}! To aqui torcendo por voce.",
        "Clima de locadora com {g}! Vamos nessa.",
        "Boa pedida! {g} sempre rende uma jogatina da boa.",
        "Liguei o modo sofa pra acompanhar seu {g}!",
        "Partiu {g}! Quero ver ate onde voce chega hoje.",
        "Olha so, {g} no {p}! Ajeita a postura e manda ver.",
    ]
    en_start_h = [
        "Nice pick, {g}! {h} Let's roll!",
        "Love {g}! {h}",
        "Couch mode on for {g}! {h}",
        "Classic {g} vibes! {h} You got this.",
        "Alright, {g}! {h}",
        "Solid cartridge choice with {g}: {h}",
        "Oh yeah, {g} on {p}! {h} Enjoy the run.",
        "Grab the pad for {g}! {h}",
        "Always excited to watch {g}. {h}",
    ]
    en_start_no = [
        "Nice pick with {g}! Grab the pad and let's go.",
        "Always down for {g} on {p}. I'm right here with you!",
        "Classic couch session with {g}. Let's see how far you get!",
        "Fired up {g}! Let's have a great run.",
        "Great mood for {g} on {p}. Let's dive in!",
        "Settling in for {g}! Show this game who's boss.",
    ]

    pt_zone = [
        "Chegou em {s}! Fica ligado nos cantos da tela.",
        "Opa, {s}! Essa parte de {g} e boa demais.",
        "Avancou pra {s}! Vai com calma e le o padrao.",
        "Agora sim, {s}! Manda ver que o ritmo ta otimo.",
        "Entrando em {s} em {g} - olho vivo nos segredos!",
    ]
    en_zone = [
        "Made it to {s}! Keep an eye on the corners.",
        "Nice, {s}! This part of {g} hits different.",
        "Onward to {s}! Read the pattern and take your time.",
        "Welcome to {s} in {g} - watch for hidden stuff!",
        "Cruising into {s}! Good pace so far.",
    ]

    pt_life = [
        "Eita, ultima vida em {g}! Respira fundo e joga seguro.",
        "Calma! {s} - nada de correr no escuro agora!",
        "Coracao acelerado! Segura firme que da pra virar em {g}.",
        "Ultima chance agora! Respira, le o inimigo e vai na boa.",
        "Opa, {s}! Hora de concentracao total no controle!",
    ]
    en_life = [
        "Whoa, last life in {g}! Breathe and play it smart.",
        "Easy now! {s} - don't rush into danger.",
        "Clutch time in {g}! Lock in, you can pull this off.",
        "Down to the wire! Take a breath and watch the pattern.",
        "Heads up, {s}! Full focus mode now.",
    ]

    pt_boss = [
        "Chegou o chefe: {s}! Observa o ataque antes de punir.",
        "Hora do chefe em {g}! Calma no pulo e espera a brecha.",
        "Olha so, {s}! Voce ja passou por pior, manda ver!",
        "Treta grande em {g}: {s}! Vai no timing certo!",
    ]
    en_boss = [
        "Boss time: {s}! Watch the attack cycle first.",
        "Big fight in {g}! Stay patient and punish the opening.",
        "Here we go, {s}! You've got this!",
        "Showdown in {g}: {s}! Keep your cool!",
    ]

    pt_ach = [
        "BOAAA! Conquista '{s}' desbloqueada em {g}!",
        "Mandou muito bem! '{s}' garantida no bolso!",
        "Ai sim! Mais uma conquista: '{s}' em {g}!",
        "Show de bola! Desbloqueou '{s}' - ta jogando fino!",
        "Essa foi bonita! Conquista '{s}' pra conta!",
    ]
    en_ach = [
        "NICE! Unlocked '{s}' in {g}!",
        "Clean play! '{s}' is in the bag!",
        "Boom! Another trophy down: '{s}'!",
        "You nailed '{s}' in {g} - keep that streak going!",
        "Awesome! '{s}' unlocked!",
    ]

    pt_quiet_h = [
        "Sabia dessa de {g}? {h}",
        "Dica de sofa pra {g}: {h}",
        "Papo de locadora: {h}",
        "Curiosidade rapida: {h}",
    ]
    pt_quiet_no = [
        "Jogatina boa demais em {g}! Curte a trilha e o ritmo.",
        "Ta indo bem em {g}! Se cansar, salva o estado e respira.",
        "Nada como um classico de {p} sem pressa.",
        "Fico aqui fazendo companhia enquanto voce explora {g}!",
    ]
    en_quiet_h = [
        "Fun fact about {g}: {h}",
        "Couch tip for {g}: {h}",
        "Retro lore drop: {h}",
        "Little detail on {g}: {h}",
    ]
    en_quiet_no = [
        "Solid run in {g}! Soak in that soundtrack.",
        "You're doing great in {g}! Remember you can quick-save anytime.",
        "Nothing beats a chill {p} session.",
        "Hanging out on the couch while you explore {g}!",
    ]

    rng.shuffle(games)
    # Sample across all 6,120 games so the PLE table sees every console, franchise & vibe!
    for g in games:
        title, plat = g["title"], g["plat"]
        gid = g["id"]
        h_pt = g["hook_pt"]
        h_en = g["hook_en"]
        sec_list = secrets_by_id.get(gid) or []
        voi_list = voices_by_id.get(gid) or []
        extra_pt = (sec_list[0] if sec_list else (voi_list[0] if voi_list else g["trivia_pt"]))
        extra_en = g["trivia_en"] or h_en

        # 1. START (PT + EN)
        if h_pt:
            p = f"<PT> {title} | {plat} | <START> | {h_pt} <OUT>"
            r = rng.choice(pt_start_h).format(g=title, p=plat, h=h_pt)
        else:
            p = f"<PT> {title} | {plat} | <START> <OUT>"
            r = rng.choice(pt_start_no).format(g=title, p=plat)
        pairs.append((p, r))

        if rng.random() < 0.6:
            if h_en:
                p = f"<EN> {title} | {plat} | <START> | {h_en} <OUT>"
                r = rng.choice(en_start_h).format(g=title, p=plat, h=h_en)
            else:
                p = f"<EN> {title} | {plat} | <START> <OUT>"
                r = rng.choice(en_start_no).format(g=title, p=plat)
            pairs.append((p, r))

        # 2. ZONE
        if rng.random() < 0.55:
            z = rng.choice(zones_generic)
            pairs.append((f"<PT> {title} | {plat} | <ZONE> | {z} <OUT>",
                          rng.choice(pt_zone).format(g=title, s=z)))
        if rng.random() < 0.35:
            z = rng.choice(zones_generic)
            pairs.append((f"<EN> {title} | {plat} | <ZONE> | {z} <OUT>",
                          rng.choice(en_zone).format(g=title, s=z)))

        # 3. LAST_LIFE
        if rng.random() < 0.45:
            ls = rng.choice(life_states)
            pairs.append((f"<PT> {title} | {plat} | <LIFE> | {ls} <OUT>",
                          rng.choice(pt_life).format(g=title, s=ls)))
        if rng.random() < 0.25:
            ls = rng.choice(life_states)
            pairs.append((f"<EN> {title} | {plat} | <LIFE> | {ls} <OUT>",
                          rng.choice(en_life).format(g=title, s=ls)))

        # 4. BOSS
        if rng.random() < 0.35:
            bs = rng.choice(boss_states)
            pairs.append((f"<PT> {title} | {plat} | <BOSS> | {bs} <OUT>",
                          rng.choice(pt_boss).format(g=title, s=bs)))
        if rng.random() < 0.20:
            bs = rng.choice(boss_states)
            pairs.append((f"<EN> {title} | {plat} | <BOSS> | {bs} <OUT>",
                          rng.choice(en_boss).format(g=title, s=bs)))

        # 5. QUIET companionship (with real secrets / voices / trivia!)
        if extra_pt and rng.random() < 0.7:
            pairs.append((f"<PT> {title} | {plat} | <QUIET> | {extra_pt} <OUT>",
                          rng.choice(pt_quiet_h).format(g=title, h=extra_pt)))
        elif rng.random() < 0.25:
            pairs.append((f"<PT> {title} | {plat} | <QUIET> <OUT>",
                          rng.choice(pt_quiet_no).format(g=title, p=plat)))

        if extra_en and rng.random() < 0.35:
            pairs.append((f"<EN> {title} | {plat} | <QUIET> | {extra_en} <OUT>",
                          rng.choice(en_quiet_h).format(g=title, h=extra_en)))
        elif rng.random() < 0.15:
            pairs.append((f"<EN> {title} | {plat} | <QUIET> <OUT>",
                          rng.choice(en_quiet_no).format(g=title, p=plat)))

    # 6. ACHIEVEMENT UNLOCKS from real cached RA definitions!
    for gt, at, ad in ach_samples:
        pairs.append((f"<PT> {gt} | RETRO | <ACH> | {at} <OUT>",
                      rng.choice(pt_ach).format(g=gt, s=at)))
        pairs.append((f"<EN> {gt} | RETRO | <ACH> | {at} <OUT>",
                      rng.choice(en_ach).format(g=gt, s=at)))

    # 7. NEXT-GAME RECOMMENDATIONS (<NEXT>) from real documented relations_v21.json edges!
    # Pre-computed silently in background while playing so Home screen wakes up instantly!
    by_id = {g["id"]: g for g in games}
    rel_path = ROOT / "curator-data" / "relations_v21.json"
    pt_next_h = [
        "Curtiu {prev}? Entao {g} vai te pegar de jeito: {h}",
        "Depois de {prev}, vale muito puxar {g} no {p}! {h}",
        "Na mesma pegada de {prev}, separei {g} pra voce: {h}",
        "Saindo de {prev}, que tal experimentar {g}? {h}",
        "Se {prev} bateu bem, {g} e a proxima parada certa: {h}",
    ]
    en_next_h = [
        "Enjoyed {prev}? Then {g} is right up your alley: {h}",
        "After {prev}, jump into {g} on {p}! {h}",
        "Coming off {prev}, I picked {g} for your next session: {h}",
        "If {prev} hit the spot, give {g} a spin: {h}",
        "Ready for what's next after {prev}? Try {g}: {h}",
    ]
    if rel_path.is_file():
        rel_map = json.loads(rel_path.read_text(encoding="utf-8", errors="ignore"))
        rel_pairs = []
        for src_id, edges in rel_map.items():
            g_src = by_id.get(src_id)
            if not g_src:
                continue
            for e in edges[:3]:
                g_dst = by_id.get(e.get("dst_id") or "")
                if g_dst and g_dst["id"] != g_src["id"]:
                    rel_pairs.append((g_src, g_dst))
        rng.shuffle(rel_pairs)
        for g_src, g_dst in rel_pairs[:3500]:
            h_pt = g_dst["play_pt"] or g_dst["hook_pt"] or g_dst["why_pt"]
            h_en = g_dst["play_en"] or g_dst["hook_en"] or g_dst["why_en"]
            if h_pt:
                pairs.append((
                    f"<PT> {g_src['title']} -> {g_dst['title']} | {g_dst['plat']} | <NEXT> | {h_pt} <OUT>",
                    rng.choice(pt_next_h).format(prev=g_src["title"], g=g_dst["title"], p=g_dst["plat"], h=h_pt),
                ))
            if h_en and rng.random() < 0.7:
                pairs.append((
                    f"<EN> {g_src['title']} -> {g_dst['title']} | {g_dst['plat']} | <NEXT> | {h_en} <OUT>",
                    rng.choice(en_next_h).format(prev=g_src["title"], g=g_dst["title"], p=g_dst["plat"], h=h_en),
                ))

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


def export_ctk1_tokenizer(tok: Tokenizer, out_path: Path) -> None:
    vocab_size = tok.get_vocab_size()
    # Extract decoded raw ASCII string for every token id 0..vocab_size-1
    tok_bytes: list[bytes] = []
    for tid in range(vocab_size):
        if tid < len(SPECIAL_TOKENS):
            s = SPECIAL_TOKENS[tid]
        else:
            s = tok.decode([tid], skip_special_tokens=False)
        b = s.encode("ascii", errors="ignore")[:63]
        tok_bytes.append(b)
    bos_id = tok.token_to_id("<BOS>")
    eos_id = tok.token_to_id("<END>")
    out_id = tok.token_to_id("<OUT>")
    with open(out_path, "wb") as f:
        f.write(struct.pack("<4sIIII", b"CTK1", vocab_size, bos_id, eos_id, out_id))
        for b in tok_bytes:
            f.write(struct.pack("<B", len(b)))
            f.write(b)
    print(f"Wrote tokenizer {out_path} ({out_path.stat().st_size / 1024:.1f} KB, vocab={vocab_size})", flush=True)


def export_ple_bin(model: TinyLM, cfg: Config, out_vocab: int, out_path: Path) -> TinyLM:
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

    dq_sd = {k: v.clone().cpu() for k, v in sd.items()}
    blobs = []
    for name, quant in plan:
        t = sd[name].detach().cpu()
        if quant:
            packed, scales, dq = quant_pack(t, group=GROUP)
            dq_sd[name] = dq
            blobs.append(("Q", packed, scales))
        else:
            blobs.append(("F", t.contiguous().numpy().astype(np.float32), None))

    if "head.weight" in dq_sd:
        dq_sd["head.weight"] = dq_sd["tok_emb.weight"]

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

    print(f"Wrote 4-bit PLE model {out_path} ({out_path.stat().st_size / 1e6:.2f} MB, {len(plan)} tensors)", flush=True)
    gold = TinyLM(cfg)
    gold.load_state_dict(dq_sd)
    gold.eval()
    return gold


def main() -> int:
    t0 = time.time()
    print("=== 1. Building Grounded Curator Couch Friend Corpus ===", flush=True)
    games, secrets_by_id, voices_by_id, ach_samples = load_real_curator_data()
    pairs = build_training_pairs(games, secrets_by_id, voices_by_id, ach_samples)
    print(f"Loaded {len(games)} games, {len(secrets_by_id)} secret sets, {len(voices_by_id)} voice sets, {len(ach_samples)} RA ach -> {len(pairs)} training pairs", flush=True)

    corpus_path = CACHE_DIR / "couch_corpus.txt"
    with open(corpus_path, "w", encoding="ascii", errors="ignore") as cf:
        for p, r in pairs:
            cf.write(f"{p} {r}\n")

    print("=== 2. Training 4096-Vocab Custom BPE Tokenizer ===", flush=True)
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
    tok_json = CACHE_DIR / "tokenizer.json"
    tok.save(str(tok_json))
    vocab_size = tok.get_vocab_size()
    bos_id = tok.token_to_id("<BOS>")
    eos_id = tok.token_to_id("<END>")
    pad_id = tok.token_to_id("<PAD>")
    out_id = tok.token_to_id("<OUT>")
    print(f"Tokenizer ready: vocab={vocab_size} bos={bos_id} eos={eos_id} out={out_id}", flush=True)

    # Encode sequences with completion-only loss masking!
    SEQ_LEN = 144
    xs, ys = [], []
    for p, r in pairs:
        p_ids = [bos_id] + tok.encode(p).ids
        r_ids = tok.encode(" " + r).ids + [eos_id]
        seq = (p_ids + r_ids)[:SEQ_LEN]
        if len(seq) < len(p_ids) + 4:
            continue
        inp = seq[:-1]
        tgt = seq[1:]
        # Mask prompt tokens with -100 so loss focuses 100% on Couch Friend replies!
        prompt_cut = len(p_ids) - 1
        masked_tgt = [-100 if i < prompt_cut else t for i, t in enumerate(tgt)]
        pad_n = (SEQ_LEN - 1) - len(inp)
        if pad_n > 0:
            inp = inp + [pad_id] * pad_n
            masked_tgt = masked_tgt + [-100] * pad_n
        xs.append(inp)
        ys.append(masked_tgt)

    X = torch.tensor(xs, dtype=torch.long)
    Y = torch.tensor(ys, dtype=torch.long)
    print(f"Encoded tensor dataset: {X.shape} (seq={SEQ_LEN})", flush=True)

    device = torch.device("mps" if torch.backends.mps.is_available() else "cpu")
    cfg = Config(
        arm="ple",
        vocab_size=vocab_size,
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
    print(f"=== 3. Training Upgraded PLE TinyLM ({n_params/1e6:.2f}M params) on {device} ===", flush=True)

    EPOCHS = 4
    BATCH = 64
    LR = 2.0e-3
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
            xb = X[idx].to(device)
            yb = Y[idx].to(device)
            # Cosine LR with short warmup
            step += 1
            if step < 100:
                lr = LR * (step / 100.0)
            else:
                prog = (step - 100) / max(1, total_steps - 100)
                lr = LR * (0.1 + 0.9 * 0.5 * (1.0 + math.cos(math.pi * min(1.0, prog))))
            for pg in opt.param_groups:
                pg["lr"] = lr

            logits, _ = model(xb)
            loss = F.cross_entropy(logits.reshape(-1, vocab_size), yb.reshape(-1), ignore_index=-100)
            opt.zero_grad(set_to_none=True)
            loss.backward()
            torch.nn.utils.clip_grad_norm_(model.parameters(), 1.0)
            opt.step()
            ep_loss += float(loss.item())
            nb += 1
        print(f"  Epoch {ep}/{EPOCHS} | loss={ep_loss/max(1,nb):.4f} | lr={lr:.5f} | elapsed={time.time()-t0:.1f}s", flush=True)

    print("=== 4. Exporting 4-bit PLE Binary & CTK1 Tokenizer ===", flush=True)
    model_bin = OUT_DIR / "curator_couch_llm.bin"
    tok_bin = OUT_DIR / "curator_couch_tok.bin"
    export_ctk1_tokenizer(tok, tok_bin)
    gold = export_ple_bin(model, cfg, vocab_size, model_bin)

    print("\n=== 5. Live Sample Generations from Quantized 4-bit PLE Model ===", flush=True)
    test_prompts = [
        "<PT> Super Mario World | SNES | <START> | A estreia de Yoshi e saidas secretas <OUT>",
        "<PT> Sonic the Hedgehog | SEGA | <LIFE> | 1 Life left <OUT>",
        "<PT> Chrono Trigger | SNES | <ACH> | Meet Croco <OUT>",
        "<PT> Breath of Fire II | SNES | <ZONE> | Gate Village <OUT>",
        "<PT> Super Metroid | SNES | <BOSS> | Fighting Kraid <OUT>",
        "<EN> Streets of Rage 2 | SEGA | <START> | Iconic 16-bit beat em up with Yuzo Koshiro soundtrack <OUT>",
        "<EN> Super Mario Bros. | NES | <ACH> | Shroooooms... <OUT>",
        "<PT> Monica no Castelo do Dragao | SMS | <QUIET> | Adaptacao da TecToy de Wonder Boy no Brasil <OUT>",
        "<PT> Chrono Trigger -> Golden Sun | GBA | <NEXT> | RPG classico com quebra-cabecas de Psynergy e batalhas epicas <OUT>",
        "<EN> Super Metroid -> Castlevania: Aria of Sorrow | GBA | <NEXT> | Gothic castle exploration with hundreds of monster souls to collect <OUT>",
    ]
    for pr in test_prompts:
        ids = [bos_id] + tok.encode(pr).ids
        gen = []
        with torch.no_grad():
            for _ in range(36):
                inp = torch.tensor([ids[-SEQ_LEN:]], dtype=torch.long)
                logits, _ = gold(inp)
                nxt = int(logits[0, -1, :vocab_size].argmax().item())
                if nxt == eos_id:
                    break
                ids.append(nxt)
                gen.append(nxt)
        txt = tok.decode(gen, skip_special_tokens=True).strip()
        print(f"  PROMPT: {pr}")
        print(f"  COUCH : {txt}\n", flush=True)

    print(f"ALL DONE in {time.time()-t0:.1f}s!", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
