#!/usr/bin/env python3
"""
build_search_index.py — Per-Game Semantic Search Indexer for Curator OS v5.5

Reads ALL 6,120+ games directly from curator-data/curator_store.cdb3 (guaranteeing 100%
exact game_idx alignment with the R36HD runtime!) plus deep_dossiers.json &
museum_exhibitions.json, indexes every single game by:
  - Title tokens (accent-folded, Roman numerals normalized ii->2/iii->3/iv->4/vi->6)
  - Franchise / Universe & character associations (Mario <-> Yoshi/Wario/Luigi/DK, Zelda <-> Link/Hyrule, etc.)
  - Semantic PT-BR & EN concept tags (futebol, corrida, luta, rpg, nave, terror, puzzle, coop, brasil, ptbr, tectoy...)
  - Platform aliases (snes, mega, gba, nintendinho, fliperama, ps1...), Developer, Genre, Year & Decade
  - Verified dossier & exhibition cross-game relations graph (up to 6 related games per title)
  - Precomputed relevance weights combining match strength + prestige + playability + PT-BR + cover

Outputs BOTH:
  1. curator-data/search_index.sqlite  — Full SQLite + FTS5 searchable database (games, terms, postings, related)
  2. curator-data/curator_search.idx   — Ultra-compact CSX1 binary inverted index + related graph for R36HD
                                         (O(log T) binary search in <0.3 ms with ZERO disk I/O in RAM!)
"""
from __future__ import annotations

import argparse
import json
import os
import re
import sqlite3
import struct
import time
import unicodedata
from collections import defaultdict
from pathlib import Path
import sys

REPO_ROOT = Path(__file__).resolve().parent.parent
if str(REPO_ROOT) not in sys.path:
    sys.path.insert(0, str(REPO_ROOT))
from studio.env_config import compute_catalog_gen

ROOT = Path(__file__).resolve().parent.parent
DATA = ROOT / "curator-data"
CDB3_PATH = DATA / "curator_store.cdb3"
DOSSIERS_PATH = DATA / "deep_dossiers.json"
EXHIBITS_PATH = DATA / "museum_exhibitions.json"
OUT_SQLITE = DATA / "search_index.sqlite"
OUT_CSX = DATA / "curator_search.idx"


def detect_sd_root(override: str | None = None) -> Path | None:
    if override:
        p = Path(override)
        return p if p.is_dir() else None
    for cand in (
        Path("/Volumes/R36HD"),
        Path("/tmp/r36hd_sd"),
        Path(os.environ.get("CURATOR_SD_ROOT", str(Path(__file__).resolve().parent.parent.parent / "r36s-gb350-backup" / "clean-games"))),
    ):
        if cand.is_dir() and ((cand / "frogui").is_dir() or (cand / "roms").is_dir()):
            return cand
    return None

PLAT_META = [
    ("snes",   ["snes", "super", "supernintendo", "sfc", "16bit"]),
    ("sega",   ["mega", "megadrive", "genesis", "sega", "md", "16bit"]),
    ("gba",    ["gba", "advance", "gameboyadvance", "portatil", "32bit"]),
    ("gb",     ["gb", "gbc", "gameboy", "color", "portatil", "8bit"]),
    ("SMS",    ["sms", "master", "mastersystem", "tectoy", "sega", "8bit"]),
    ("gg",     ["gg", "gamegear", "sega", "portatil", "8bit"]),
    ("nes",    ["nes", "nintendinho", "famicom", "nintendo", "8bit"]),
    ("32x",    ["32x", "sega32x", "sega", "32bit"]),
    ("ngpc",   ["ngpc", "neogeo", "pocket", "snk", "portatil"]),
    ("ps1",    ["ps1", "psx", "playstation", "sony", "32bit"]),
    ("arcade", ["arcade", "fliperama", "fliper", "cps", "neogeo", "capcom", "snk"]),
    ("ports",  ["port", "ports", "homebrew", "nativo"]),
]

STOPWORDS = {
    "the", "of", "and", "in", "to", "a", "an", "for", "on", "at", "by", "de", "do", "da", "dos", "das",
    "no", "na", "em", "com", "para", "por", "e", "o", "os", "as", "um", "uma", "usa", "europe", "japan",
    "world", "rev", "proto", "beta", "demo", "en", "fr", "es", "it", "pt", "br", "v1", "v2",
}

ROMAN_MAP = {"ii": "2", "iii": "3", "iv": "4", "vi": "6", "vii": "7", "viii": "8", "ix": "9"}

# Rich Franchise / Universe associations: canonical key -> (title triggers, associated search terms)
UNIVERSE_RULES = [
    ("mario", ["mario", "yoshi", "wario", "luigi", "dr. mario", "mariokart", "mario kart", "super mario"],
     ["mario", "supermario", "nintendo", "cogumelo", "princesa", "peach", "bowser", "luigi", "yoshi", "smw", "smb"]),
    ("zelda", ["zelda", "link's awakening", "minish cap", "ocarina", "alttp", "hyrule"],
     ["zelda", "link", "hyrule", "triforce", "nintendo", "aventura", "lttp", "alttp"]),
    ("sonic", ["sonic", "tails", "knuckles", "chaotix", "dr. robotnik"],
     ["sonic", "tails", "knuckles", "sega", "ourico", "velocidade"]),
    ("donkeykong", ["donkey kong", "diddy kong"],
     ["donkey", "kong", "dk", "dkc", "macaco", "rare", "nintendo", "mario"]),
    ("pokemon", ["pokemon", "pikachu", "poke "],
     ["pokemon", "poke", "pikachu", "monstro", "rpg", "nintendo", "gamefreak"]),
    ("megaman", ["mega man", "megaman", "rockman"],
     ["megaman", "rockman", "mm", "mmx", "capcom", "robo"]),
    ("metroid", ["metroid"],
     ["metroid", "samus", "metroidvania", "nintendo", "espaco", "alien"]),
    ("castlevania", ["castlevania", "dracula", "bloodlines", "aria of sorrow", "circle of the moon", "harmony of dissonance"],
     ["castlevania", "dracula", "vampiro", "belmont", "konami", "metroidvania", "terror"]),
    ("streetfighter", ["street fighter", "super street fighter"],
     ["street", "fighter", "sf", "sf2", "ryu", "ken", "chun", "luta", "capcom", "arcade"]),
    ("mortalkombat", ["mortal kombat"],
     ["mortal", "kombat", "mk", "subzero", "scorpion", "luta", "fatality"]),
    ("finalfantasy", ["final fantasy"],
     ["final", "fantasy", "ff", "rpg", "square", "turno", "magia"]),
    ("chrono", ["chrono trigger"],
     ["chrono", "trigger", "ct", "rpg", "square", "viagem", "tempo", "turno"]),
    ("mana", ["secret of mana", "sword of mana", "seiken densetsu"],
     ["mana", "seiken", "rpg", "square", "acao", "fantasia"]),
    ("phantasystar", ["phantasy star"],
     ["phantasy", "star", "rpg", "sega", "tectoy", "espaco", "brasil"]),
    ("dragonball", ["dragon ball", "dbz"],
     ["dragonball", "dbz", "goku", "vegeta", "anime", "luta"]),
    ("disney", ["aladdin", "lion king", "rei leao", "mickey", "donald", "goof troop", "duck tales", "ducktales", "castle of illusion", "quackshot", "jungle book", "hercules", "tarzan", "toy story", "pinocchio"],
     ["disney", "desenho", "infantil", "mickey", "aladdin"]),
    ("monica", ["monica", "turma da monica", "chapolim", "sapo xule", "gerald", "sitio do picapau"],
     ["monica", "tectoy", "brasil", "nacional", "portugues"]),
    ("kirby", ["kirby"],
     ["kirby", "nintendo", "hal", "plataforma", "rosa"]),
    ("bomberman", ["bomberman", "mega bomberman"],
     ["bomberman", "bomba", "hudson", "multiplayer", "2p", "coop"]),
    ("metalslug", ["metal slug"],
     ["metal", "slug", "snk", "tiro", "guerra", "arcade", "runandgun"]),
    ("kof", ["king of fighters", "fatal fury", "samurai shodown", "art of fighting"],
     ["kof", "snk", "neogeo", "luta", "arcade", "fatal"]),
    ("contra", ["contra", "probotector", "hard corps", "super c"],
     ["contra", "tiro", "acao", "konami", "coop", "2p", "guerra"]),
    ("starfox", ["star fox", "starwing"],
     ["starfox", "nave", "espaco", "3d", "nintendo", "tiro"]),
    ("fzero", ["f-zero", "f zero"],
     ["fzero", "corrida", "futurista", "nave", "velocidade", "nintendo"]),
    ("topgear", ["top gear"],
     ["topgear", "corrida", "carro", "brasil", "locadora", "2p", "velocidade"]),
    ("soccer", ["soccer", "fifa", "superstar soccer", "super sidekicks", "tecmo world cup", "goal!", "ronaldinho", "futebol", "kick off", "sensible soccer", "striker", "football"],
     ["futebol", "soccer", "bola", "copa", "esporte", "gol", "iss", "fifa", "2p"]),
    ("racing", ["racing", "rally", "kart", "grand prix", "outrun", "out run", "road rash", "formula 1", "f-1 ", "chase hq", "hang-on", "hang on", "enduro", "micro machines", "rc pro-am", "cruis", "need for speed", "gran turismo", "ridge racer", "mario kart", "rock n' roll racing", "top gear"],
     ["corrida", "racing", "carro", "velocidade", "pista", "kart", "esporte"]),
    ("fighting", ["street fighter", "virtua fighter", "kombat", "fatal fury", "samurai shodown", "tekken", "killer instinct", "primal rage", "darkstalkers", "marvel vs", "x-men vs", "king of fighters", "art of fighting", "punch-out", "punch out"],
     ["luta", "fighting", "porrada", "versus", "2p", "arcade"]),
    ("beatemup", ["streets of rage", "bare knuckle", "final fight", "double dragon", "golden axe", "battletoads", "turtles in time", "hyperstone", "tmnt", "teenage mutant", "river city", "comix zone", "cadillacs", "captain commando", "knights of the round", "alien vs predator"],
     ["beatemup", "briga", "porrada", "rua", "luta", "coop", "2p", "arcade"]),
    ("shmup", ["r-type", "gradius", "thunder force", "axelay", "space harrier", "after burner", "galaga", "galaxian", "xevious", "1942", "1943", "1944", "raiden", "darius", "parodius", "strikers", "gunbird", "radiant", "ikaruga", "blazing lazers", "musha", "truxton", "gaiares", "fantasy zone", "defender ii", "stargate"],
     ["nave", "shmup", "tiro", "espaco", "shooter", "arcade"]),
    ("puzzle", ["tetris", "columns", "puyo", "dr. mario", "panel de pon", "bust-a-move", "puzzle bobble", "lemmings", "lolo", "klax", "arkanoid", "boulder dash", "lode runner", "sokoban", "chu chu"],
     ["puzzle", "quebracabeca", "logica", "blocos", "casual"]),
    ("horror", ["resident evil", "silent hill", "splatterhouse", "ghost house", "ghosts 'n goblins", "ghouls", "zombies ate my neighbors", "clock tower", "castlevania", "nightmare", "monster"],
     ["terror", "horror", "zumbi", "vampiro", "monstro", "suspense"]),
    ("shinobi", ["shinobi", "ninja gaiden", "shadow dancer", "strider", "hagane", "mystical ninja"],
     ["ninja", "shinobi", "espada", "acao", "sega"]),
]

GENRE_SYNONYMS = {
    "rpg":        ["rpg", "turno", "fantasia", "historia", "aventura", "nivel"],
    "action":     ["acao", "action", "aventura"],
    "platform":   ["plataforma", "platform", "pulo", "2d"],
    "racing":     ["corrida", "racing", "carro", "velocidade"],
    "fighting":   ["luta", "fighting", "porrada", "versus"],
    "shooter":    ["tiro", "nave", "shooter", "shmup", "acao"],
    "sports":     ["esporte", "sports", "competicao"],
    "puzzle":     ["puzzle", "quebracabeca", "logica"],
    "adventure":  ["aventura", "adventure", "exploracao"],
    "strategy":   ["estrategia", "strategy", "tatica", "guerra"],
    "beat":       ["beatemup", "briga", "porrada", "coop"],
    "simulation": ["simulacao", "simulador", "gestao"],
}

def fold_ascii(s: str) -> str:
    if not s:
        return ""
    s = unicodedata.normalize("NFKD", s)
    s = "".join(ch for ch in s if not unicodedata.combining(ch))
    return s.lower()

def tokenize(s: str) -> list[str]:
    f = fold_ascii(s)
    raw = re.findall(r"[a-z0-9]+", f)
    out = []
    for t in raw:
        if len(t) < 2 and not t.isdigit():
            continue
        if t in STOPWORDS:
            continue
        out.append(t)
        if t in ROMAN_MAP:
            out.append(ROMAN_MAP[t])
    return out

def read_cstr(pool: bytes, off: int) -> str:
    if off >= len(pool):
        return ""
    end = pool.find(b"\x00", off)
    if end < 0:
        end = len(pool)
    return pool[off:end].decode("utf-8", errors="ignore")

def load_cdb3(path: Path):
    blob = path.read_bytes()
    hdr = struct.unpack_from("<4sIIIIIIIIIIIIIQQIIII", blob, 0)
    magic, ver, gen, crc, n_games, n_exh, n_col, n_yr, idx_off, idx_len, str_off, str_len, fac_off, fac_len, blob_off, blob_len, n_ser, n_gen, n_dev, n_mig = hdr
    assert magic == b"CDB3" and ver == 3, f"Invalid CDB3 header: {magic} v{ver}"
    str_pool = blob[str_off:str_off + str_len]

    # Parse facet tables (series, genre, dev names are at the end of fac_buf right before mig_entries)
    fac = blob[fac_off:fac_off + fac_len]
    mig_bytes = n_mig * 8
    dev_off_pos = len(fac) - mig_bytes - n_dev * 4
    gen_off_pos = dev_off_pos - n_gen * 4
    ser_off_pos = gen_off_pos - n_ser * 4

    series_names = [read_cstr(str_pool, struct.unpack_from("<I", fac, ser_off_pos + i * 4)[0]) for i in range(n_ser)]
    genre_names  = [read_cstr(str_pool, struct.unpack_from("<I", fac, gen_off_pos + i * 4)[0]) for i in range(n_gen)]
    dev_names    = [read_cstr(str_pool, struct.unpack_from("<I", fac, dev_off_pos + i * 4)[0]) for i in range(n_dev)]

    # Parse all n_games Cdb3IdxRec entries (56 bytes each!)
    games = []
    rec_size = struct.calcsize("<IIIHBBBBBBHHHHQIIIII")
    assert rec_size == 56, f"Unexpected rec_size={rec_size}"
    for gi in range(n_games):
        rec = struct.unpack_from("<IIIHBBBBBBHHHHQIIIII", blob, idx_off + gi * rec_size)
        id_s, tit_s, srt_s, year, plat_idx, flags, gal_cnt, gal_st, enr_tier, uflags, ser_id, gen_id, dev_id, cov_h, b_off, b_len, b_crc, _, _, _ = rec
        games.append({
            "gi": gi,
            "id": read_cstr(str_pool, id_s),
            "title": read_cstr(str_pool, tit_s),
            "sort": read_cstr(str_pool, srt_s),
            "year": year,
            "plat_idx": plat_idx,
            "flags": flags,
            "avail": bool(flags & 1),
            "ptbr": bool(flags & 2),
            "cover": bool(flags & 4),
            "is_2p": bool(flags & 8),
            "gem": bool(flags & 16),
            "classic": bool(flags & 32),
            "masterpiece": bool(flags & 64),
            "enrich_tier": enr_tier,
            "series_id": ser_id,
            "series": series_names[ser_id] if ser_id < len(series_names) else "",
            "genre": genre_names[gen_id] if gen_id < len(genre_names) else "",
            "dev": dev_names[dev_id] if dev_id < len(dev_names) else "",
        })
    return games

def main(argv: list[str] | None = None):
    global DATA, CDB3_PATH, DOSSIERS_PATH, EXHIBITS_PATH, OUT_CSX, OUT_SQLITE
    ap = argparse.ArgumentParser(description="Build CSX1 & SQLite search indexes from CDB3")
    ap.add_argument("--sd", "--sd-root", dest="sd", type=str, default=None, help="Optional SD root to sync curator_search.idx")
    ap.add_argument("--data-dir", type=Path, default=None, help="Optional curator-data directory override")
    args = ap.parse_args(argv)
    if args.data_dir is not None:
        DATA = Path(args.data_dir)
        CDB3_PATH = DATA / "curator_store.cdb3"
        DOSSIERS_PATH = DATA / "deep_dossiers.json"
        EXHIBITS_PATH = DATA / "museum_exhibitions.json"
        OUT_CSX = DATA / "curator_search.idx"
        OUT_SQLITE = DATA / "search_index.sqlite"
    sd_root = detect_sd_root(args.sd)

    t0 = time.time()
    games = load_cdb3(CDB3_PATH)
    n = len(games)
    catalog_gen = compute_catalog_gen([g["id"] for g in games])
    print(f"Loaded {n} games directly from {CDB3_PATH.name} (catalog_gen=0x{catalog_gen:08x})")

    id_to_gi = {g["id"]: g["gi"] for g in games}

    # Load verified curated/wikipedia dossiers & exhibitions for richer semantic terms & relations
    dossiers = json.loads(DOSSIERS_PATH.read_text("utf-8")) if DOSSIERS_PATH.exists() else {}
    exhibits = json.loads(EXHIBITS_PATH.read_text("utf-8")) if EXHIBITS_PATH.exists() else []
    feat_path = DATA / "museum_features.json"
    if feat_path.is_file():
        exhibits.extend(json.loads(feat_path.read_text("utf-8")))
    loc_path = DATA / "museum_locadora_articles.json"
    if loc_path.is_file():
        exhibits.extend(json.loads(loc_path.read_text("utf-8")))

    # Map game_id -> exhibition tags & sibling games in same exhibition
    exh_siblings = defaultdict(set)
    exh_terms = defaultdict(set)
    for ex in exhibits if isinstance(exhibits, list) else []:
        ex_games = [id_to_gi[gid] for gid in (ex.get("games") or []) if gid in id_to_gi]
        cat_toks = tokenize(ex.get("cat_pt", ex.get("category_pt", "")) + " " + ex.get("title_pt", ""))
        for gi in ex_games:
            for t in cat_toks[:6]:
                if len(t) >= 4:
                    exh_terms[gi].add(t)
            for ogi in ex_games:
                if ogi != gi:
                    exh_siblings[gi].add(ogi)

    # Precompute base editorial prestige score (0..250) per game
    base_score = [0] * n
    for g in games:
        gi = g["gi"]
        s = 0
        if g["avail"]:       s += 60
        if g["masterpiece"]: s += 130
        elif g["classic"]:   s += 80
        elif g["gem"]:       s += 45
        if g["ptbr"]:        s += 30
        if g["cover"]:       s += 15
        if g["enrich_tier"] >= 2: s += 25
        elif g["enrich_tier"] == 1: s += 10
        base_score[gi] = s

    # Build term -> {gi: max_weight} inverted index AND per-game universe/series membership
    postings: dict[str, dict[int, int]] = defaultdict(dict)
    game_terms_summary: list[list[tuple[str, int]]] = [[] for _ in range(n)]
    universe_members: dict[str, list[int]] = defaultdict(list)
    series_members: dict[int, list[int]] = defaultdict(list)
    dev_genre_buckets: dict[tuple[str, str], list[int]] = defaultdict(list)

    def add_term(term: str, gi: int, weight: int):
        if not term or len(term) > 28:
            return
        w = min(999, max(1, weight))
        prev = postings[term].get(gi, 0)
        if w > prev:
            postings[term][gi] = w

    for g in games:
        gi = g["gi"]
        bs = base_score[gi]
        title_f = fold_ascii(g["title"])
        ser_f = fold_ascii(g["series"])
        dev_f = fold_ascii(g["dev"])
        gen_f = fold_ascii(g["genre"])

        if g["series_id"] != 0xFFFF and g["series"]:
            series_members[g["series_id"]].append(gi)
        if dev_f and gen_f:
            dev_genre_buckets[(dev_f, gen_f)].append(gi)

        # 1. Title tokens (highest precision — exact first word gets extra boost!)
        ttoks = tokenize(g["title"])
        for pos, tok in enumerate(ttoks):
            w = (520 if pos == 0 else 440) + bs
            add_term(tok, gi, w)
        # Also compound consecutive title words for quick franchise queries ("supermario", "megaman", "topgear")
        if len(ttoks) >= 2 and len(ttoks[0] + ttoks[1]) <= 16:
            add_term(ttoks[0] + ttoks[1], gi, 480 + bs)

        # 2. Series / Franchise tokens
        for tok in tokenize(g["series"]):
            add_term(tok, gi, 410 + bs)

        # 3. Universe & Semantic concept associations (PT-BR + EN, word-boundary safe!)
        hay = f" {title_f} {ser_f} "
        for uname, triggers, utags in UNIVERSE_RULES:
            hit = False
            direct = False
            for trig in triggers:
                if len(trig) <= 4:
                    m = bool(re.search(r"\b" + re.escape(trig.strip()) + r"\b", hay))
                else:
                    m = (trig in hay)
                if m:
                    hit = True
                    if trig.strip() in title_f:
                        direct = True
                    break
            if hit:
                universe_members[uname].append(gi)
                for ut in utags:
                    add_term(ut, gi, (390 if direct else 280) + bs)

        # 4. Genre & semantic PT-BR synonyms
        for tok in tokenize(g["genre"]):
            add_term(tok, gi, 200 + bs)
        for gkey, syns in GENRE_SYNONYMS.items():
            if gkey in gen_f:
                for syn in syns:
                    add_term(syn, gi, 210 + bs)

        # 5. Developer tokens
        for tok in tokenize(g["dev"]):
            add_term(tok, gi, 240 + bs)

        # 6. Platform aliases
        if g["plat_idx"] < len(PLAT_META):
            for pa in PLAT_META[g["plat_idx"]][1]:
                add_term(pa, gi, 140 + bs)

        # 7. Year & decade
        yr = g["year"]
        if 1975 <= yr <= 2025:
            add_term(str(yr), gi, 160 + bs)
            if 1980 <= yr <= 1989: add_term("80s", gi, 120 + bs)
            elif 1990 <= yr <= 1999: add_term("90s", gi, 120 + bs)
            elif 2000 <= yr <= 2009: add_term("2000s", gi, 120 + bs)

        # 8. Flags (PT-BR, 2P Co-op, Classics/Masterpieces)
        if g["ptbr"]:
            for pt_tag in ("ptbr", "portugues", "traduzido", "brasil"):
                add_term(pt_tag, gi, 220 + bs)
        if g["is_2p"]:
            for mp_tag in ("2p", "coop", "multiplayer", "dois"):
                add_term(mp_tag, gi, 190 + bs)
        if g["masterpiece"]:
            add_term("obraprima", gi, 240 + bs)
            add_term("classico", gi, 200 + bs)
        elif g["classic"]:
            add_term("classico", gi, 170 + bs)

        # 9. Curated dossier hook/tags + exhibition themes
        dos = dossiers.get(g["id"])
        if isinstance(dos, dict):
            for kw in tokenize(dos.get("hook_pt", "") + " " + dos.get("tagline_pt", ""))[:10]:
                if len(kw) >= 4:
                    add_term(kw, gi, 150 + bs)
        for et in exh_terms.get(gi, ()):
            add_term(et, gi, 130 + bs)

    # ---- Build Related Games Graph (up to 6 strongest related games per game!) ----
    related_graph: list[list[int]] = [[] for _ in range(n)]
    # Pre-sort universe & series buckets by base_score descending so top classics always link first!
    for k in universe_members:
        universe_members[k].sort(key=lambda x: (-base_score[x], games[x]["title"]))
    for k in series_members:
        series_members[k].sort(key=lambda x: (-base_score[x], games[x]["title"]))
    for k in dev_genre_buckets:
        dev_genre_buckets[k].sort(key=lambda x: (-base_score[x], games[x]["title"]))

    # Map game -> universes
    game_unis = defaultdict(list)
    for uname, members in universe_members.items():
        # Skip overly broad genre buckets for tight related graph
        if uname in ("racing", "fighting", "beatemup", "shmup", "puzzle", "horror", "soccer", "disney"):
            continue
        for gi in members:
            game_unis[gi].append(uname)

    for g in games:
        gi = g["gi"]
        cands: dict[int, int] = {}

        # A. Same CDB3 series (strongest bond!)
        if g["series_id"] in series_members:
            for ogi in series_members[g["series_id"]][:12]:
                if ogi != gi:
                    cands[ogi] = max(cands.get(ogi, 0), 500 + base_score[ogi])

        # B. Same character universe (e.g. Mario <-> Yoshi's Island <-> Wario Land <-> Mario Kart)
        for uname in game_unis.get(gi, ()):
            for ogi in universe_members[uname][:12]:
                if ogi != gi:
                    cands[ogi] = max(cands.get(ogi, 0), 420 + base_score[ogi])

        # C. Same verified museum exhibition
        for ogi in exh_siblings.get(gi, ()):
            if ogi != gi:
                cands[ogi] = max(cands.get(ogi, 0), 340 + base_score[ogi])

        # D. Same developer + genre (great for Capcom fighters, Konami action, Square RPGs!)
        dg = (fold_ascii(g["dev"]), fold_ascii(g["genre"]))
        if dg in dev_genre_buckets:
            for ogi in dev_genre_buckets[dg][:8]:
                if ogi != gi:
                    cands[ogi] = max(cands.get(ogi, 0), 220 + base_score[ogi])

        top_rel = sorted(cands.items(), key=lambda kv: (-kv[1], kv[0]))[:6]
        related_graph[gi] = [ogi for ogi, _ in top_rel]

    # ---- Trim & Sort Postings Lists (keep top 220 per broad term so RAM stays ~400 KB on R36HD!) ----
    sorted_terms = sorted(postings.keys())
    trimmed_postings: list[tuple[str, list[tuple[int, int]]]] = []
    for term in sorted_terms:
        items = sorted(postings[term].items(), key=lambda kv: (-kv[1], kv[0]))
        if len(items) > 220:
            items = items[:220]
        trimmed_postings.append((term, items))
        for gi, w in items:
            if len(game_terms_summary[gi]) < 24:
                game_terms_summary[gi].append((term, w))

    # ---- 1. Write Compact Binary Inverted Index + Related Graph: curator_search.idx (CSX1) ----
    # Layout:
    #   Header (32B): magic="CSX1", version=1, game_count, term_count, posting_count, str_len, rel_edges, reserved
    #   Terms table:   term_count * (uint32 str_off, uint32 post_start, uint16 post_count, uint16 pad) = 12B each
    #   Postings:      posting_count * (uint16 game_idx, uint16 weight) = 4B each
    #   Rel offsets:   game_count * (uint32 rel_start, uint16 rel_count, uint16 base_score) = 8B each
    #   Rel edges:     rel_edges * uint16 target_game_idx = 2B each
    #   String pool:   NUL-terminated sorted ASCII terms
    str_pool = bytearray()
    term_rows = bytearray()
    post_rows = bytearray()
    post_cursor = 0

    for term, items in trimmed_postings:
        soff = len(str_pool)
        str_pool.extend(term.encode("ascii", errors="ignore") + b"\x00")
        term_rows.extend(struct.pack("<IIHH", soff, post_cursor, len(items), 0))
        for gi, w in items:
            post_rows.extend(struct.pack("<HH", gi, w))
        post_cursor += len(items)

    rel_hdrs = bytearray()
    rel_edges = bytearray()
    rel_cursor = 0
    for gi in range(n):
        rels = related_graph[gi]
        rel_hdrs.extend(struct.pack("<IHH", rel_cursor, len(rels), base_score[gi]))
        for tgi in rels:
            rel_edges.extend(struct.pack("<H", tgi))
        rel_cursor += len(rels)

    hdr_bin = struct.pack(
        "<4sIIIIIII",
        b"CSX1", 1, n, len(trimmed_postings), post_cursor, len(str_pool), rel_cursor, catalog_gen
    )

    tmp_csx = OUT_CSX.with_suffix(".idx.tmp")
    with tmp_csx.open("wb") as f:
        f.write(hdr_bin)
        f.write(term_rows)
        f.write(post_rows)
        f.write(rel_hdrs)
        f.write(rel_edges)
        f.write(str_pool)
        f.flush()
        os.fsync(f.fileno())
    os.replace(tmp_csx, OUT_CSX)
    if sd_root:
        sd_csx = sd_root / "frogui" / "curator" / "curator_search.idx"
        sd_csx.parent.mkdir(parents=True, exist_ok=True)
        sd_tmp = sd_csx.with_suffix(".idx.tmp")
        sd_tmp.write_bytes(OUT_CSX.read_bytes())
        with sd_tmp.open("r+b") as sf:
            sf.flush()
            os.fsync(sf.fileno())
        os.replace(sd_tmp, sd_csx)
        print(f"Synced {OUT_CSX.name} -> {sd_csx}", flush=True)

    # ---- 2. Write SQLite + FTS5 Search Database: curator-data/search_index.sqlite ----
    tmp_sql = OUT_SQLITE.with_suffix(".sqlite.tmp")
    if tmp_sql.exists():
        tmp_sql.unlink()
    conn = sqlite3.connect(str(tmp_sql))
    cur = conn.cursor()
    cur.executescript("""
        PRAGMA journal_mode = OFF;
        PRAGMA synchronous = OFF;
        CREATE TABLE games (
            gi INTEGER PRIMARY KEY,
            id TEXT NOT NULL,
            title TEXT NOT NULL,
            platform TEXT NOT NULL,
            series TEXT,
            genre TEXT,
            developer TEXT,
            year INTEGER,
            base_score INTEGER,
            ptbr INTEGER,
            classic INTEGER,
            masterpiece INTEGER,
            terms_text TEXT
        );
        CREATE TABLE term_postings (
            term TEXT NOT NULL,
            gi INTEGER NOT NULL,
            weight INTEGER NOT NULL
        );
        CREATE TABLE related_games (
            gi INTEGER NOT NULL,
            target_gi INTEGER NOT NULL,
            rank INTEGER NOT NULL
        );
        CREATE VIRTUAL TABLE games_fts USING fts5(
            title, series, genre, developer, platform, terms_text,
            content='games', content_rowid='gi'
        );
    """)
    game_rows_sql = []
    for g in games:
        gi = g["gi"]
        plat = PLAT_META[g["plat_idx"]][0] if g["plat_idx"] < len(PLAT_META) else ""
        t_txt = " ".join(t for t, _ in sorted(game_terms_summary[gi], key=lambda x: -x[1]))
        game_rows_sql.append((
            gi, g["id"], g["title"], plat, g["series"], g["genre"], g["dev"],
            g["year"], base_score[gi], int(g["ptbr"]), int(g["classic"]), int(g["masterpiece"]), t_txt
        ))
    cur.executemany("INSERT INTO games VALUES (?,?,?,?,?,?,?,?,?,?,?,?,?)", game_rows_sql)

    tp_batch = []
    for term, items in trimmed_postings:
        for gi, w in items:
            tp_batch.append((term, gi, w))
    cur.executemany("INSERT INTO term_postings VALUES (?,?,?)", tp_batch)

    rel_batch = []
    for gi in range(n):
        for rk, tgi in enumerate(related_graph[gi]):
            rel_batch.append((gi, tgi, rk))
    cur.executemany("INSERT INTO related_games VALUES (?,?,?)", rel_batch)

    cur.execute("CREATE INDEX idx_tp_term ON term_postings(term, weight DESC)")
    cur.execute("CREATE INDEX idx_rel_gi ON related_games(gi, rank)")
    cur.execute("INSERT INTO games_fts(games_fts) VALUES('rebuild')")
    conn.commit()
    conn.close()
    os.replace(tmp_sql, OUT_SQLITE)

    dt = time.time() - t0
    print(f"Built {OUT_CSX.name}: {OUT_CSX.stat().st_size / 1024:.1f} KB "
          f"({len(trimmed_postings)} terms, {post_cursor} postings, {rel_cursor} related edges) in {dt:.2f}s")
    print(f"Built {OUT_SQLITE.name}: {OUT_SQLITE.stat().st_size / 1024:.1f} KB (SQLite + FTS5)")

    # Quick smoke-test of semantic search ranking!
    for q in ["mario", "futebol", "rpg", "corrida", "zelda", "tectoy", "dk", "nave", "luta"]:
        hits = postings.get(q, {})
        top5 = sorted(hits.items(), key=lambda kv: (-kv[1], kv[0]))[:6]
        names = [f"{games[gi]['title']} [{PLAT_META[games[gi]['plat_idx']][0]}:{w}]" for gi, w in top5]
        print(f"  Q='{q}' ({len(hits)} hits): " + " | ".join(names))

if __name__ == "__main__":
    main()
