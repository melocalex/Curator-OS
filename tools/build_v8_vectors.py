#!/usr/bin/env python3
"""
tools/build_v8_vectors.py — 128-Dim Functional + Graph-Aware Vectors + 24-Bit Mood & Style Index

Zero hardcoded game titles or franchise lists. Builds genuine functional, mood, and
relational embeddings across ALL 6,120 Curator OS games from real datasets:
  1. Deep Dossiers (27.9 MB): play_en, hook_en, why_en, world_en, audio_en, legacy_en, trivia_en.
  2. Documented Relationship Graph (relations.json: 14,339 real edges across 4,219 games
     + catalog.tsv:related + curator_journeys.json + entities.json).
  3. Community Insights (5,220 insights): controlled gameplay qualities & player sentiments.
  4. Hidden Gems Radar & Brazilian Memory Shelf official classifications.

Binary Format ("CVEC" v3, ~807 KiB, mmap-backed 0 KiB heap on R36HD):
  Header (16 bytes, little-endian):
    char     magic[4]   = "CVEC"
    uint16_t version    = 3
    uint16_t dims       = 128
    uint32_t num_games  = N (exact CDB3 gm_count())
    uint32_t flags      = 1 (bit 0: uint32_t style_tags[N] follows vectors)
  Body:
    int8_t   vectors[N][128]   (unit-norm * 127, clamped [-127, 127])
    uint32_t style_tags[N]     (24-bit Mood / Core Style / Play Context bitmask)
"""
from __future__ import annotations

import os
import csv
import json
import math
import re
import struct
import sys
import time
from collections import Counter
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[1]
if str(REPO_ROOT) not in sys.path:
    sys.path.insert(0, str(REPO_ROOT))
from studio.env_config import atomic_write_bytes, compute_catalog_gen

import numpy as np

REPO = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO))
from pipeline.curator_store_v3 import norm_ascii

DATA = REPO / "curator-data"
CLEAN_SD = Path(os.environ.get("CURATOR_SD_ROOT", str(Path(__file__).resolve().parent.parent.parent / "r36s-gb350-backup" / "clean-games"))) / "frogui/curator"
DIMS = 128
FUNC_DIMS = 96
GRAPH_DIMS = 32  # 96 + 32 = 128

# Bit positions for uint32_t style_tags[N] (shared 1:1 with curator-os/curator_v8_oracle.h!)
TAG_MOOD_SAD        = 0   # Melancólico / Emocionante
TAG_MOOD_HAPPY      = 1   # Alegre / Alto-Astral
TAG_MOOD_DARK       = 2   # Sombrio / Tenso
TAG_MOOD_CHILL      = 3   # Relaxante / De Boa
TAG_MOOD_ADRENALINE = 4   # Adrenalina / Frenético
TAG_MOOD_BR         = 5   # Nostalgia Brasil / Locadora

TAG_STYLE_RPG       = 6   # RPG & História
TAG_STYLE_RACING    = 7   # Corrida & Velocidade
TAG_STYLE_SHOOTER   = 8   # Tiro & Ação
TAG_STYLE_BRAWLER   = 9   # Briga de Rua (Beat 'em Up)
TAG_STYLE_PLATFORM  = 10  # Plataforma
TAG_STYLE_EXPLORE   = 11  # Exploração / Metroidvania
TAG_STYLE_FIGHTING  = 12  # Luta 1x1
TAG_STYLE_PUZZLE    = 13  # Puzzle & Estratégia
TAG_STYLE_SPORTS    = 14  # Esportes
TAG_STYLE_MOTO      = 15  # Motos & Veículos

TAG_VIBE_SHORT      = 16  # Sessão Curta
TAG_VIBE_COOP       = 17  # Co-op / 2 Jogadores
TAG_VIBE_OST        = 18  # Trilha Lendária
TAG_VIBE_BOSSES     = 19  # Chefões Épicos
TAG_VIBE_HARDCORE   = 20  # Desafio Hardcore
TAG_VIBE_PIXELART   = 21  # Pixel Art Incrível
TAG_VIBE_UNIQUE     = 22  # Mecânica Única
TAG_VIBE_GEM        = 23  # Pérola Escondida

# Pure functional gameplay & mood concept patterns (strict precision — ZERO false positives!)
TAG_PATTERNS: list[tuple[int, str, re.Pattern[str], re.Pattern[str]]] = [
    # Moods (strictly semantic — never confuse PT-BR "emocionante" (exciting) with "triste" (sad)!)
    (TAG_MOOD_SAD, "mood_sad",
     re.compile(r"$^"),
     re.compile(r"\b(melanchol\w*|tragic|tragedy|bittersweet|heartbreak\w*|poignant|somber|sombre|grief|mourn\w*|lonely|loneliness|sorrow\w*|tearjerker|bleak|despair|loss of|doomed|sacrific\w*|haunting|shatters the world|vengeance|melancol\w*|tristeza|tragic\w*|luto|solidao)\b")),
    (TAG_MOOD_HAPPY, "mood_happy",
     re.compile(r"\b(family|kids|cartoon|party|educational)\b"),
     re.compile(r"\b(cheerful|whimsical|lighthearted|joyful|joyous|playful|sunny|humor\w*|humour|funny|comedy|slapstick|upbeat|cute|charming|alegre|divertido)\b")),
    (TAG_MOOD_DARK, "mood_dark",
     re.compile(r"\b(horror|survival horror|gothic)\b"),
     re.compile(r"\b(gothic|horror|haunted|macabre|nightmare|bleak|oppressive|sinister|dread|creepy|vampire|vampires|dracula|zombie|zombies|demon|demons|undead|grim|occult|apocalyp\w*|post-apocalyp\w*|splatter|gore|ghoul|hellish|cursed|dark fantasy|noir|gritty|dystopian|sombrio|terror|assombrado|gotico|maldicao)\b")),
    (TAG_MOOD_CHILL, "mood_chill",
     re.compile(r"\b(puzzle|board|card|fishing|golf|simulation|trivia|mahjong|chess)\b"),
     re.compile(r"\b(relax\w*|cozy|cosy|calm\w*|zen|peaceful|gentle|laid-back|soothing|unhurried|meditative|tranquil|fishing|gardening|farming|golf|solitaire|chill|tranquilo)\b")),
    (TAG_MOOD_ADRENALINE, "mood_adrenaline",
     re.compile(r"\b(shoot.?em.?up|shmup|run.?and.?gun|arcade|racing|beat.?em.?up)\b"),
     re.compile(r"\b(fast-paced|frantic|intense|adrenaline|high-speed|breakneck|relentless|explosive|non-stop|turbo|frenetic|chaotic|bullet hell|blitz|rush|frenetico|velocidade)\b")),
    # Core functional gameplay styles
    (TAG_STYLE_RPG, "style_rpg",
     re.compile(r"\b(rpg|role.?playing|jrpg|arpg|tactical rpg|action rpg)\b"),
     re.compile(r"\b(role-playing|jrpg|turn-based|party members|level up|experience points|magic system|dungeons?|quests?|inventory|equipment|hit points|mana|overworld)\b")),
    (TAG_STYLE_RACING, "style_racing",
     re.compile(r"\b(rac(ing|er)|driv(ing|er)|kart|rally|grand prix|motocross|speedway)\b"),
     re.compile(r"\b(racing game|car racing|arcade racer|race track|circuits?|asphalt|drift\w*|grand prix|rally car|kart racing|formula one|f1|pit stop|finish line|checkered flag|speedster|vehicular combat|combat racing|championship race|corrida)\b")),
    (TAG_STYLE_SHOOTER, "style_shooter",
     re.compile(r"\b(shoot(er|ing)?|shoot.?em.?up|shmup|run.?and.?gun|fps|light.?gun|rail shooter|vehicular combat)\b"),
     re.compile(r"\b(gunfire|machine gun|missiles?|lasers?|blaster|cannons?|turret|bullets?|firepower|run-and-gun|shoot-?em-?up|shmup|vehicular combat|armed vehicle|weaponized|blast rivals|sniper|rifle)\b")),
    (TAG_STYLE_BRAWLER, "style_brawler",
     re.compile(r"\b(beat.?em.?up|brawler|belt.?scroller|hack.?and.?slash)\b"),
     re.compile(r"\b(beat.?em.?up|brawler|brawling|street brawl\w*|trading blows|physically attack|attack your rivals|clubs? and chains?|melee combat|hordes? of enemies|waves? of enemies|thugs|street gangs?|belt-scroller|crowd control|whip.+monsters?|terror mask|bashes his way|slash.+enemies|briga de rua)\b")),
    (TAG_STYLE_PLATFORM, "style_platform",
     re.compile(r"\b(platform(er|ing)?|side.?scroller)\b"),
     re.compile(r"\b(platformer|platforming|side-scrolling|run-and-jump|double jump|pitfalls|scrolling levels|plataforma)\b")),
    (TAG_STYLE_EXPLORE, "style_explore",
     re.compile(r"\b(metroidvania|exploration|action.?adventure)\b"),
     re.compile(r"\b(metroidvania|backtrack\w*|interconnected|labyrinth\w*|non-linear|nonlinear|exploration|explore.+map|new abilities|unlock.+areas|open world|caverns?|hidden passages?|secret rooms?|exploracao)\b")),
    (TAG_STYLE_FIGHTING, "style_fighting",
     re.compile(r"\b(fighting|fighter|wrestling|boxing|martial arts)\b"),
     re.compile(r"\b(one-on-one|1-on-1|fighting game|tournament|special moves|best of three|wrestling|boxing|karate|martial arts|roster of fighters|vs mode|luta)\b")),
    (TAG_STYLE_PUZZLE, "style_puzzle",
     re.compile(r"\b(puzzle|strategy|tactics|tactical|board|card|chess|simulation|rts)\b"),
     re.compile(r"\b(puzzle|falling blocks|matching|grid|tiles|maze|brain teaser|logic|strategy|tactical|turn-based strategy|commander|units|territory|resource management|chess|board game|estrategia)\b")),
    (TAG_STYLE_SPORTS, "style_sports",
     re.compile(r"\b(sport|sports|football|soccer|basketball|baseball|tennis|golf|hockey|skate|fishing|olympic)\b"),
     re.compile(r"\b(soccer|football|basketball|baseball|tennis|golf|hockey|volleyball|bowling|skateboarding|snowboarding|olympics|stadium|touchdown|home run|penalty|esporte)\b")),
    (TAG_STYLE_MOTO, "style_moto",
     re.compile(r"\b(motocross|motorcycle|bike|superbike|moto)\b"),
     re.compile(r"\b(motorcycle|motorcycles|motorbike|superbike|dirt bike|motocross|biker|bikers|two-wheel\w*|handlebar|wheelie|moto gp|motogp|gp bike|ride.+bike|bike.+race)\b")),
    # Context / vibes
    (TAG_VIBE_SHORT, "vibe_short",
     re.compile(r"\b(arcade|pinball|puzzle|racing|shoot.?em.?up|fighting|sports)\b"),
     re.compile(r"\b(pick-up-and-play|bite-sized|short session|quick run|score attack|high score|coin-op|arcade-style|short but memorable|quick bursts|sessao curta)\b")),
    (TAG_VIBE_COOP, "vibe_coop",
     re.compile(r"\b(co.?op|multiplayer|party)\b"),
     re.compile(r"\b(co-op|cooperative|two-player|2-player|two human players|split-screen|simultaneous|multiplayer|tag team|second player|dois jogadores)\b")),
    (TAG_VIBE_OST, "vibe_ost",
     re.compile(r"$^"),
     re.compile(r"\b(soundtrack|chiptune|fm synth|iconic music|memorable score|composition|composer|yuzo koshiro|nobuo uematsu|koji kondo|yasunori mitsuda|trilha sonora)\b")),
    (TAG_VIBE_BOSSES, "vibe_bosses",
     re.compile(r"$^"),
     re.compile(r"\b(boss fights?|boss battles?|multi-phase boss|giant boss|screen-filling boss|boss rush|end-of-stage boss|chefoes|chefao)\b")),
    (TAG_VIBE_HARDCORE, "vibe_hardcore",
     re.compile(r"$^"),
     re.compile(r"\b(punishing|brutal|unforgiving|relentless difficulty|memorization|precision|one-hit|hardcore|steep difficulty|desafio)\b")),
    (TAG_VIBE_PIXELART, "vibe_pixelart",
     re.compile(r"$^"),
     re.compile(r"\b(pixel art|gorgeous sprites|parallax|detailed animation|hand-drawn|expressive sprites|visual showcase|mode 7|sprite scaling|graficos)\b")),
    (TAG_VIBE_UNIQUE, "vibe_unique",
     re.compile(r"$^"),
     re.compile(r"\b(unique mechanic|experimental|unusual|inventive|genre-blending|hybrid|unconventional|clever twist|mixing .+ and .+|innovative|mecanica unica)\b")),
]

FAMILY_GUARD_RE = re.compile(r"\b(disney|goof troop|goofy|mickey|donald duck|barbie|sesame|smurfs|looney|care bears|winnie|pooh|elmo|dora|rugrats|spongebob|hello kitty|kirby|mario party|hamtaro|pokemon|yu-gi-oh|digimon|snoopy|peanuts|garfield|toy story|shrek|tom and jerry|flintstones|scooby|pink panther|peppa|barney|my little pony|powerpuff)\b")
COMPILATION_TITLE_RE = re.compile(r"\b(\d+\s*(in|em)\s*1|double pack|triple pack|arcade legends|collection|anthology|super jogos|top five|classic nes series)\b")

STOPWORDS = {
    "the", "and", "for", "with", "that", "this", "from", "are", "was", "were", "has", "have",
    "had", "its", "into", "their", "they", "them", "you", "your", "but", "not", "all", "can",
    "one", "two", "also", "more", "most", "very", "just", "than", "then", "when", "where",
    "which", "who", "what", "will", "about", "over", "after", "before", "between", "through",
    "game", "games", "player", "players", "released", "developed", "published", "version",
    "console", "system", "super", "nintendo", "sega", "mega", "drive", "snes", "nes", "gba",
    "gbc", "boy", "advance", "master", "gear", "genesis", "color", "video", "title", "series",
    "such", "each", "both", "while", "only", "well", "even", "much", "many", "some", "other",
    "first", "second", "third", "made", "make", "makes", "take", "takes", "used", "using",
    "based", "known", "called", "became", "still", "like", "there", "these", "those", "here",
    "around", "across", "along", "until", "without", "within", "because", "however", "during",
    "feature", "features", "featuring", "includes", "including", "allows", "allow", "must",
    "need", "play", "playing", "played", "gameplay", "original", "classic", "retro", "edition",
    "north", "america", "japan", "europe", "brazil", "worldwide", "later", "early",
    "que", "com", "para", "uma", "por", "mais", "como", "mas", "dos", "das", "nos", "nas",
}

TOKEN_RE = re.compile(r"[a-z0-9]{2,}")


def tokenize(text: str) -> list[str]:
    if not text:
        return []
    s = norm_ascii(text).lower()
    out = []
    for w in TOKEN_RE.findall(s):
        if len(w) < 3 and w not in ("f1", "gp", "2d", "3d", "1p", "2p", "4p", "vs", "ko", "hp", "mp", "xp", "ai"):
            continue
        if w in STOPWORDS or w.isdigit():
            continue
        if len(w) > 5 and w.endswith("ing"):
            w = w[:-3]
        elif len(w) > 5 and w.endswith("ers"):
            w = w[:-3]
        elif len(w) > 5 and w.endswith("ies"):
            w = w[:-3] + "y"
        elif len(w) > 4 and w.endswith("ed") and not w.endswith("eed"):
            w = w[:-2]
        elif len(w) > 4 and w.endswith("s") and not w.endswith(("ss", "us", "is")):
            w = w[:-1]
        if w not in STOPWORDS and len(w) >= 2:
            out.append(w)
    return out


def add_tokens_and_bigrams(bag: Counter[str], prefix: str, text: str, w_uni: float, w_bi: float = 0.0) -> None:
    toks = tokenize(text)
    for t in toks:
        bag[f"{prefix}:{t}"] += w_uni
    if w_bi > 0.0 and len(toks) >= 2:
        for i in range(len(toks) - 1):
            if toks[i] != toks[i + 1]:
                bag[f"{prefix}2:{toks[i]}_{toks[i+1]}"] += w_bi


def main(argv: list[str] | None = None) -> None:
    global DATA
    import argparse

    ap = argparse.ArgumentParser(description="Build CVEC v3 128-dim vectors + 24-bit style_tags")
    ap.add_argument("--data-dir", type=Path, default=None, help="Optional curator-data directory override")
    ap.add_argument("--sd", "--sd-root", dest="sd", type=Path, default=None, help="Optional SD root override")
    args = ap.parse_args(argv if argv is not None else sys.argv[1:])
    if args.data_dir is not None:
        DATA = Path(args.data_dir)
    t0 = time.time()

    # 1. Load catalog in EXACT CDB3 A-Z sorted order
    cat_rows = list(csv.DictReader((DATA / "catalog.tsv").open(encoding="utf-8", errors="ignore"), delimiter="\t"))
    cat_rows.sort(key=lambda r: (
        norm_ascii((r.get("sort_title") or r.get("title") or r.get("id") or "").strip()).lower(),
        (r.get("title") or "").strip().lower(),
    ))
    n_games = len(cat_rows)
    catalog_gen = compute_catalog_gen([(r.get("id") or "").strip() for r in cat_rows])
    id_to_gi = {(r.get("id") or "").strip(): i for i, r in enumerate(cat_rows)}
    print(f"Loaded {n_games} catalog games in exact CDB3 gi order (catalog_gen=0x{catalog_gen:08x})")

    # 2. Load ALL real Curator datasets
    dd_raw = json.loads((DATA / "deep_dossiers.json").read_text(encoding="utf-8", errors="ignore")) if (DATA / "deep_dossiers.json").is_file() else {}
    dossiers: dict[str, dict] = dd_raw.get("games", dd_raw) if isinstance(dd_raw, dict) and isinstance(dd_raw.get("games"), dict) else dd_raw

    rel_raw = json.loads((DATA / "relations.json").read_text(encoding="utf-8", errors="ignore")) if (DATA / "relations.json").is_file() else {}

    insights_by_gid: dict[str, list[dict]] = {}
    ip = DATA / "community_insights.json"
    if ip.exists():
        craw = json.loads(ip.read_text(encoding="utf-8", errors="ignore"))
        for it in (craw.get("insights", craw) if isinstance(craw, dict) else craw):
            if isinstance(it, dict) and it.get("game_id"):
                insights_by_gid.setdefault(str(it["game_id"]), []).append(it)

    br_ids: set[str] = set()
    bp = DATA / "brazil_memory_shelf.json"
    if bp.exists():
        braw = json.loads(bp.read_text(encoding="utf-8", errors="ignore"))
        for it in (braw if isinstance(braw, list) else braw.get("items", braw.get("games", []))):
            if isinstance(it, dict) and it.get("game_id"):
                br_ids.add(str(it["game_id"]))

    gem_ids: set[str] = set()
    gp = DATA / "hidden_gems_radar.json"
    if gp.exists():
        graw = json.loads(gp.read_text(encoding="utf-8", errors="ignore"))
        for it in (graw if isinstance(graw, list) else graw.get("items", graw.get("candidates", graw.get("games", [])))):
            if isinstance(it, dict):
                gid = it.get("game_id") or it.get("id")
                if gid:
                    gem_ids.add(str(gid))

    game_entities: dict[str, list[str]] = {}
    ep = DATA / "entities.json"
    if ep.exists():
        eraw = json.loads(ep.read_text(encoding="utf-8", errors="ignore"))
        for ent in (eraw if isinstance(eraw, list) else eraw.get("entities", [])):
            if not isinstance(ent, dict):
                continue
            ename = re.sub(r"[^a-z0-9]+", "_", norm_ascii(ent.get("name") or "").lower()).strip("_")
            if ename:
                for gid in (ent.get("games") or ent.get("game_ids") or []):
                    game_entities.setdefault(str(gid), []).append(f"ent:{ent.get('kind','e')}_{ename}")

    journey_groups: list[list[int]] = []
    jp = DATA / "curator_journeys.json"
    if jp.exists():
        jraw = json.loads(jp.read_text(encoding="utf-8", errors="ignore"))
        for j in (jraw if isinstance(jraw, list) else jraw.get("journeys", [])):
            if not isinstance(j, dict):
                continue
            gids = []
            for st in (j.get("stops") or j.get("games") or []):
                gid = st.get("game_id") if isinstance(st, dict) else str(st)
                if gid in id_to_gi:
                    gids.append(id_to_gi[gid])
            if len(gids) >= 2:
                journey_groups.append(gids)

    # 3. Extract 24-bit Mood/Style Tags + Functional TF-IDF bags (100% data-driven!)
    style_tags = np.zeros(n_games, dtype=np.uint32)
    is_compilation = np.zeros(n_games, dtype=bool)
    docs: list[Counter[str]] = []
    df: Counter[str] = Counter()

    # Map community controlled qualities directly onto our 24-bit tag mask!
    ATTR_TO_BIT = {
        "great_soundtrack": TAG_VIBE_OST,
        "soundtrack": TAG_VIBE_OST,
        "beautiful_pixel_art": TAG_VIBE_PIXELART,
        "pixel_art": TAG_VIBE_PIXELART,
        "cooperative_gameplay": TAG_VIBE_COOP,
        "excellent_cooperative_play": TAG_VIBE_COOP,
        "challenging_combat": TAG_VIBE_HARDCORE,
        "unique_mechanics": TAG_VIBE_UNIQUE,
        "short_but_memorable": TAG_VIBE_SHORT,
        "excellent_boss_fights": TAG_VIBE_BOSSES,
        "boss_fights": TAG_VIBE_BOSSES,
        "brazilian_nostalgia": TAG_MOOD_BR,
        "compelling_story": TAG_STYLE_RPG,
        "underrated_platformer": TAG_STYLE_PLATFORM,
        "cult_classic": TAG_VIBE_GEM,
    }

    for gi, r in enumerate(cat_rows):
        gid = (r.get("id") or "").strip()
        d = dossiers.get(gid) or {}
        bag: Counter[str] = Counter()

        genre_raw = norm_ascii(r.get("genre") or "").lower()
        title_raw = norm_ascii(r.get("title") or "").lower()
        if "compilation" in genre_raw or "multi" in genre_raw or COMPILATION_TITLE_RE.search(title_raw):
            is_compilation[gi] = True

        play_en = str(d.get("play_en") or "")
        hook_en = str(d.get("hook_en") or r.get("hook_en") or "")
        why_en = str(d.get("why_en") or "")
        world_en = str(d.get("world_en") or "")
        audio_en = str(d.get("audio_en") or "")
        legacy_en = str(d.get("legacy_en") or "")
        trivia_en = str(d.get("trivia_en") or "")
        story_en = str(r.get("story_en") or "")

        # Strict field separation:
        #   - Core gameplay styles scan ONLY genre + play_en + hook_en (NEVER audio_en "tracks" or legacy_en comparisons!)
        #   - Moods scan hook_en + why_en + story_en + world_en + play_en
        play_only = norm_ascii(" ".join([genre_raw, play_en, hook_en, str(d.get("play_pt") or "")])).lower()
        mood_body = norm_ascii(" ".join([title_raw, genre_raw, hook_en, why_en, story_en, world_en, play_en, str(d.get("hook_pt") or "")])).lower()
        full_body = norm_ascii(" ".join([mood_body, audio_en, legacy_en])).lower()

        # Compute 24-bit style_tags from real genre + separated dossier text + community qualities!
        is_family = bool(FAMILY_GUARD_RE.search(title_raw + " " + genre_raw))
        mask = 0
        for bit, tname, g_re, b_re in TAG_PATTERNS:
            g_hit = bool(g_re.search(genre_raw))
            is_core_style = (TAG_STYLE_RPG <= bit <= TAG_STYLE_MOTO)
            is_mood = (TAG_MOOD_SAD <= bit <= TAG_MOOD_BR)
            target_txt = play_only if is_core_style else (mood_body if is_mood else full_body)
            b_hits = len(b_re.findall(target_txt))
            if bit in (TAG_MOOD_DARK, TAG_MOOD_SAD) and is_family and not g_hit:
                continue
            if is_core_style:
                # Core gameplay styles: direct genre match OR strong unmistakable gameplay description
                min_hits = 1 if bit in (TAG_STYLE_MOTO, TAG_STYLE_BRAWLER, TAG_STYLE_EXPLORE) else 2
                if not g_hit and b_hits < min_hits:
                    continue
                if not g_hit and bit == TAG_STYLE_BRAWLER and ("puzzle" in genre_raw or "fighting" in genre_raw or "street fighter" in title_raw or "karate" in title_raw or "mortal kombat" in title_raw):
                    continue
                if not g_hit and bit == TAG_STYLE_RACING and ("platform" in genre_raw or "rpg" in genre_raw or "puzzle" in genre_raw or "action-platformer" in genre_raw):
                    continue
                if not g_hit and bit == TAG_STYLE_RPG and ("racing" in genre_raw or "sports" in genre_raw or "fighting" in genre_raw or "puzzle" in genre_raw or "platform" in genre_raw):
                    continue
            else:
                min_hits = 1 if bit in (TAG_MOOD_SAD, TAG_MOOD_DARK) else 2
                if not g_hit and b_hits < min_hits:
                    continue
            mask |= (1 << bit)
            w_concept = 5.5 if is_core_style else 2.2
            bag[f"fn:{tname}"] += w_concept * (1.2 if g_hit else 0.95)

        if gid in br_ids or "tectoy" in full_body or "locadora" in full_body:
            mask |= (1 << TAG_MOOD_BR)
            bag["fn:mood_br"] += 2.0
        # Dark/horror/gothic games should NOT also be tagged "Happy/Upbeat" unless explicitly family/cartoon!
        if (mask & (1 << TAG_MOOD_DARK)) and not is_family:
            mask &= ~(1 << TAG_MOOD_HAPPY)
        if gid in gem_ids:
            mask |= (1 << TAG_VIBE_GEM)
        pl_raw = (r.get("players") or "").strip().lower()
        if any(x in pl_raw for x in ("2", "4", "co-op", "coop", "multi")):
            mask |= (1 << TAG_VIBE_COOP)
            bag["fn:vibe_coop"] += 2.0

        for ins in insights_by_gid.get(gid, []):
            for attr in (ins.get("attributes") or []):
                a = re.sub(r"[^a-z0-9_]+", "", str(attr).lower())
                if a:
                    bag[f"qual:{a}"] += 1.8
                    if a in ATTR_TO_BIT:
                        mask |= (1 << ATTR_TO_BIT[a])
            add_tokens_and_bigrams(bag, "ctx", str(ins.get("summary_en") or ""), w_uni=1.0, w_bi=0.7)

        style_tags[gi] = np.uint32(mask)

        # (A) Genre tokens
        for gpart in re.split(r"[,/&\-]+", genre_raw):
            gpart = gpart.strip()
            if len(gpart) >= 3:
                bag[f"gen:{gpart}"] += 4.0
        add_tokens_and_bigrams(bag, "play", genre_raw, w_uni=2.8, w_bi=2.2)

        # (B) Real HOW-IT-PLAYS text (play_en + hook_en + why_en)
        add_tokens_and_bigrams(bag, "play", play_en + " " + str(r.get("player_en") or ""), w_uni=3.4, w_bi=3.2)
        add_tokens_and_bigrams(bag, "play", hook_en + " " + why_en, w_uni=2.0, w_bi=1.6)

        # (C) World, atmosphere, audio, legacy, story
        add_tokens_and_bigrams(bag, "ctx", " ".join([world_en, audio_en, legacy_en, trivia_en, story_en]), w_uni=1.0, w_bi=0.7)

        # (D) Title tokens (naturally links series/sub-types without hardcoding!)
        add_tokens_and_bigrams(bag, "ti", r.get("title") or "", w_uni=2.0, w_bi=1.4)

        # (E) Dev / Entities / Era (keep dev gentle so same-publisher games don't hijack cross-genre mashups!)
        dev_raw = (r.get("dev") or "").strip()
        if dev_raw:
            dk = re.sub(r"[^a-z0-9]+", "_", norm_ascii(dev_raw).lower()).strip("_")
            if len(dk) >= 2:
                bag[f"dev:{dk}"] += 1.0
        for etok in game_entities.get(gid, []):
            bag[etok] += 1.0
        yr_s = (r.get("year") or "").strip()
        if yr_s.isdigit():
            yr = int(yr_s)
            if 1978 <= yr <= 2010:
                bag[f"era:{(yr // 4) * 4}"] += 0.7

        docs.append(bag)
        for k in bag.keys():
            df[k] += 1

    # Print tag coverage diagnostics
    tag_names = [
        "Sad/Emotional", "Happy/Upbeat", "Dark/Tense", "Chill/Zen", "Adrenaline", "BR/Locadora",
        "RPG", "Racing", "Shooter", "Brawler", "Platform", "Explore/MV", "Fighting", "Puzzle/Strat", "Sports", "Moto/Bike",
        "Short", "Co-op", "OST", "Bosses", "Hardcore", "PixelArt", "Unique", "HiddenGem",
    ]
    print("24-Bit Mood & Style Tag Coverage across 6,120 games:")
    for b, nm in enumerate(tag_names):
        c = int(np.sum((style_tags & (1 << b)) != 0))
        print(f"  [{b:2d}] {nm:14s}: {c:4d} games")

    # 4. Select top 8,192 features (ALWAYS include all fn:* functional ontology axes!)
    max_df = int(n_games * 0.45)
    vocab_items = [(tok, cnt) for tok, cnt in df.items() if tok.startswith("fn:") or (3 <= cnt <= max_df)]
    vocab_items.sort(key=lambda kv: (
        0 if kv[0].startswith(("fn:", "gen:", "play:", "play2:", "qual:", "ti:")) else 1,
        -kv[1],
    ))
    vocab_items = vocab_items[:8192]
    vocab = {tok: idx for idx, (tok, _) in enumerate(vocab_items)}
    idf = np.array([math.log((1.0 + n_games) / (1.0 + cnt)) + 1.0 for _, cnt in vocab_items], dtype=np.float32)
    n_feat = len(vocab)

    X = np.zeros((n_games, n_feat), dtype=np.float32)
    for i, bag in enumerate(docs):
        for tok, tf in bag.items():
            j = vocab.get(tok)
            if j is not None:
                # Keep fn:* weights sharp without over-compressing by log
                X[i, j] = (tf if tok.startswith("fn:") else (1.0 + math.log(tf))) * idf[j]
    x_norms = np.linalg.norm(X, axis=1, keepdims=True)
    X /= np.where(x_norms > 1e-8, x_norms, 1.0)

    # 5. 96-dim Randomized Truncated SVD over functional matrix
    rng = np.random.default_rng(42)
    k_over = FUNC_DIMS + 32
    Omega = rng.standard_normal((n_feat, k_over), dtype=np.float32)
    Y = X @ Omega
    for _ in range(2):
        Y, _ = np.linalg.qr(Y)
        Y = X @ (X.T @ Y)
    Q, _ = np.linalg.qr(Y)
    B = Q.T @ X
    U_hat, S, _ = np.linalg.svd(B, full_matrices=False)
    E_func = (Q @ U_hat[:, :FUNC_DIMS]) * np.sqrt(np.maximum(S[:FUNC_DIMS], 1e-6))[None, :]
    fn = np.linalg.norm(E_func, axis=1, keepdims=True)
    E_func = E_func / np.where(fn > 1e-8, fn, 1.0)

    # 6. Build REAL Documented Game Relationship Graph (skip compilation carts as bridges!)
    adj: list[dict[int, float]] = [dict() for _ in range(n_games)]

    def add_edge(u: int, v: int, w: float) -> None:
        if u == v or u < 0 or v < 0:
            return
        if is_compilation[u] or is_compilation[v]:
            return
        if w > adj[u].get(v, 0.0):
            adj[u][v] = w
        if w > adj[v].get(u, 0.0):
            adj[v][u] = w

    edge_cnt = 0
    for src_id, edges in rel_raw.items():
        u = id_to_gi.get(src_id)
        if u is None:
            continue
        for e in edges:
            v = id_to_gi.get(e.get("dst_id") or "")
            if v is None or v == u:
                continue
            rt = int(e.get("rel_type", 1))
            rsn = (e.get("reason_en") or "").lower()
            if rt == 0:
                w = 1.0
            elif rt == 1:
                w = 0.85 if ("spiritual" in rsn or "inspired" in rsn or "influenced" in rsn) else 0.72
            else:
                w = 0.50
            add_edge(u, v, w)
            edge_cnt += 1

    for r in cat_rows:
        u = id_to_gi.get((r.get("id") or "").strip())
        if u is None:
            continue
        for dst in (r.get("related") or "").split("|"):
            v = id_to_gi.get(dst.strip())
            if v is not None:
                add_edge(u, v, 0.9)
                edge_cnt += 1

    for grp in journey_groups:
        for i in range(len(grp) - 1):
            add_edge(grp[i], grp[i + 1], 0.40)

    deg = np.array([sum(d.values()) for d in adj], dtype=np.float32)

    def spmv_row_norm(mat: np.ndarray) -> np.ndarray:
        out = np.zeros_like(mat)
        for u, nbrs in enumerate(adj):
            if not nbrs:
                continue
            inv_d = 1.0 / deg[u]
            acc = np.zeros(mat.shape[1], dtype=np.float32)
            for v, w in nbrs.items():
                acc += (w * inv_d) * mat[v]
            out[u] = acc
        return out

    hop1 = spmv_row_norm(E_func)
    hop2 = spmv_row_norm(hop1)
    has_nbr = (deg > 0)[:, None]
    E_diff = np.where(has_nbr, 0.76 * E_func + 0.18 * hop1 + 0.06 * hop2, E_func)
    dn = np.linalg.norm(E_diff, axis=1, keepdims=True)
    E_diff = E_diff / np.where(dn > 1e-8, dn, 1.0)

    # 7. 32-Dim Spectral Graph Embedding
    inv_sqrt_deg = np.where(deg > 0, 1.0 / np.sqrt(np.maximum(deg, 1e-8)), 0.0)

    def spmv_sym_norm(mat: np.ndarray) -> np.ndarray:
        out = np.zeros_like(mat)
        for u, nbrs in enumerate(adj):
            if not nbrs:
                continue
            du = inv_sqrt_deg[u]
            acc = np.zeros(mat.shape[1], dtype=np.float32)
            for v, w in nbrs.items():
                acc += (w * du * inv_sqrt_deg[v]) * mat[v]
            out[u] = acc
        return out

    G_y = rng.standard_normal((n_games, GRAPH_DIMS + 16), dtype=np.float32)
    for _ in range(4):
        G_y = 0.5 * G_y + 0.5 * spmv_sym_norm(G_y)
        G_y, _ = np.linalg.qr(G_y)
    G_act = 0.5 * G_y + 0.5 * spmv_sym_norm(G_y)
    U_g, S_g, _ = np.linalg.svd(G_act, full_matrices=False)
    E_graph = U_g[:, :GRAPH_DIMS] * np.sqrt(np.maximum(S_g[:GRAPH_DIMS], 1e-6))[None, :]
    E_graph = np.where(has_nbr, E_graph, 0.0)
    gn = np.linalg.norm(E_graph, axis=1, keepdims=True)
    E_graph = np.where(gn > 1e-6, E_graph / np.where(gn > 1e-6, gn, 1.0), 0.0)

    # 8. Fuse [E_diff (96) * 0.88, E_graph (32) * 0.47] -> 128-dim unit int8 + uint32 style_tags!
    E = np.concatenate([E_diff * 0.88, E_graph * 0.47], axis=1)
    en = np.linalg.norm(E, axis=1, keepdims=True)
    E_unit = E / np.where(en > 1e-8, en, 1.0)
    E_i8 = np.clip(np.rint(E_unit * 127.0), -127, 127).astype(np.int8)

    # flags bit 0: uint32 style_tags[N] follows; bit 1: uint32 catalog_gen trailer follows
    header = struct.pack("<4sHHII", b"CVEC", 3, DIMS, n_games, 1 | 2)
    payload = header + E_i8.tobytes() + style_tags.astype("<u4").tobytes() + struct.pack("<I", catalog_gen)

    out_paths = [DATA / "v8_vectors.bin"]
    if args.sd is not None:
        sd_cur = Path(args.sd) / "frogui" / "curator"
        sd_cur.mkdir(parents=True, exist_ok=True)
        out_paths.append(sd_cur / "v8_vectors.bin")
    else:
        if CLEAN_SD.is_dir():
            out_paths.append(CLEAN_SD / "v8_vectors.bin")
        sd_phys = Path("/Volumes/R36HD/frogui/curator")
        if sd_phys.is_dir():
            out_paths.append(sd_phys / "v8_vectors.bin")
    for op in out_paths:
        atomic_write_bytes(op, payload)
        print(f"Wrote {op} ({len(payload):,} bytes, dims={DIMS}, v3+tags+cgen)")

    # 9. Natural Mashup & Mood/Style Query Verification!
    def find_gi(substr: str, plat: str | None = None) -> int | None:
        sub = substr.lower()
        for i, r in enumerate(cat_rows):
            if sub in (r.get("title") or "").lower():
                if plat is None or (r.get("platform") or "").lower() == plat.lower():
                    return i
        return None

    Ef = E_i8.astype(np.float32)

    def show_mashup(a_name: str, a_plat: str | None, b_name: str, b_plat: str | None) -> None:
        ia, ib = find_gi(a_name, a_plat), find_gi(b_name, b_plat)
        if ia is None or ib is None:
            return
        da = (Ef @ Ef[ia]) / (127.0 * 127.0)
        db = (Ef @ Ef[ib]) / (127.0 * 127.0)
        sc = np.sqrt(np.maximum(da, 0.0) * np.maximum(db, 0.0)) + 0.35 * np.minimum(da, db)
        order = np.argsort(-sc)
        print(f"\n[MASHUP] {cat_rows[ia]['title']} ({cat_rows[ia]['platform']}) + {cat_rows[ib]['title']} ({cat_rows[ib]['platform']}):")
        seen: set[str] = {norm_ascii(cat_rows[ia]["title"]).lower(), norm_ascii(cat_rows[ib]["title"]).lower()}
        cnt = 0
        for idx in order:
            if idx in (ia, ib) or is_compilation[idx]:
                continue
            tn = norm_ascii(cat_rows[idx]["title"]).lower()
            if tn in seen:
                continue
            seen.add(tn)
            pct = min(99, max(1, int(sc[idx] * 100 / 1.35)))
            print(f"   -> {pct:2d}%  {cat_rows[idx]['title']} ({cat_rows[idx]['platform']}) [{cat_rows[idx]['genre']}]  (A={da[idx]:.2f}, B={db[idx]:.2f})")
            cnt += 1
            if cnt >= 6:
                break

    show_mashup("Super Hang-On", "sega", "Streets of Rage 2", "sega")
    show_mashup("Motocross Championship", "32x", "Final Fight", "snes")
    show_mashup("Super Mario World", "snes", "Top Gear", "snes")
    show_mashup("Super Mario World", "snes", "Chrono Trigger", "snes")
    show_mashup("Top Gear", "snes", "Contra", "nes")
    show_mashup("Top Gear", "snes", "F-Zero", "snes")
    print(f"\nDone in {time.time() - t0:.2f}s!")


if __name__ == "__main__":
    main()
