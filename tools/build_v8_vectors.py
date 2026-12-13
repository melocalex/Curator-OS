#!/usr/bin/env python3
"""
tools/build_v8_vectors.py — Offline Semantic Vector Engine ("Cartridge Mashup" & "Console Swap")

Computes compact 64-dimensional L2-normalized int8 semantic embeddings for ALL 6,120 Curator OS
catalog games in exact CDB3 `gi` order using weighted TF-IDF + randomized Truncated SVD over:
  - Genre, platform era, developer, publisher, series
  - Deep historical dossiers (gameplay, mechanics, significance, hook, story)
  - Authentic community player insights & controlled discovery qualities

Output (~383 KiB):
  - curator-data/v8_vectors.bin
  - /Users/alex/.gemini/antigravity/scratch/r36s-gb350-backup/clean-games/frogui/curator/v8_vectors.bin

Binary Format ("CVEC" v1):
  Header (16 bytes, little-endian):
    char     magic[4]   = "CVEC"
    uint16_t version    = 1
    uint16_t dims       = 64
    uint32_t num_games  = N (exact CDB3 gm_count())
    uint32_t reserved   = 0
  Body:
    int8_t   vectors[N][64]  (unit-norm float * 127.0f, rounded & clamped to [-127, 127])
"""
from __future__ import annotations

import csv
import json
import math
import re
import struct
import sys
import time
from collections import Counter
from pathlib import Path

import numpy as np

REPO = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO))
from curator_store_v3 import norm_ascii

DATA = REPO / "curator-data"
CLEAN_SD = Path("/Users/alex/.gemini/antigravity/scratch/r36s-gb350-backup/clean-games/frogui/curator")
DIMS = 64

STOPWORDS = {
    "the", "and", "for", "with", "that", "this", "from", "are", "was", "were", "has", "have",
    "had", "its", "into", "their", "they", "them", "you", "your", "but", "not", "all", "can",
    "one", "two", "also", "more", "most", "very", "just", "than", "then", "when", "where",
    "which", "who", "what", "will", "about", "over", "after", "before", "between", "through",
    "game", "games", "player", "players", "released", "developed", "published", "version",
    "console", "system", "super", "nintendo", "sega", "mega", "drive", "snes", "nes", "gba",
    "gbc", "boy", "advance", "master", "gear", "genesis", "color", "video", "title", "series",
    "que", "com", "para", "uma", "por", "mais", "como", "mas", "dos", "das", "nos", "nas",
    "seu", "sua", "seus", "suas", "pelo", "pela", "jogo", "jogos", "jogador", "jogadores",
    "lancado", "desenvolvido", "publicado", "versao", "sobre", "entre", "ainda", "muito",
    "sem", "ter", "foi", "sao", "era", "esta", "este", "esse", "essa", "isso", "nao", "sim",
}

TOKEN_RE = re.compile(r"[a-z0-9]{3,}")


def tokenize(text: str) -> list[str]:
    if not text:
        return []
    s = norm_ascii(text).lower()
    return [w for w in TOKEN_RE.findall(s) if w not in STOPWORDS and not w.isdigit()]


def main() -> None:
    t0 = time.time()
    # 1. Load catalog in EXACT CDB3 A-Z sorted order
    cat_rows = list(csv.DictReader((DATA / "catalog.tsv").open(encoding="utf-8", errors="ignore"), delimiter="\t"))
    cat_rows.sort(key=lambda r: (
        norm_ascii((r.get("sort_title") or r.get("title") or r.get("id") or "").strip()).lower(),
        (r.get("title") or "").strip().lower(),
    ))
    n_games = len(cat_rows)
    print(f"Loaded {n_games} catalog games in exact CDB3 gi order")

    # 2. Load dossiers & community insights
    dossiers: dict[str, dict] = {}
    dp = DATA / "deep_dossiers.json"
    if dp.exists():
        raw = json.loads(dp.read_text(encoding="utf-8", errors="ignore"))
        if isinstance(raw, dict):
            dossiers = raw.get("games", raw) if isinstance(raw.get("games"), dict) else raw

    insights_by_gid: dict[str, list[dict]] = {}
    ip = DATA / "community_insights.json"
    if ip.exists():
        raw = json.loads(ip.read_text(encoding="utf-8", errors="ignore"))
        items = raw.get("insights", raw) if isinstance(raw, dict) else raw
        if isinstance(items, list):
            for it in items:
                if isinstance(it, dict) and it.get("game_id"):
                    insights_by_gid.setdefault(str(it["game_id"]), []).append(it)

    # 3. Build weighted feature bag per game
    docs: list[Counter[str]] = []
    df: Counter[str] = Counter()

    for r in cat_rows:
        gid = (r.get("id") or "").strip()
        d = dossiers.get(gid) or {}
        bag: Counter[str] = Counter()

        # Genre tags (high semantic weight for gameplay similarity)
        genre_raw = (r.get("genre") or d.get("genre") or "").strip()
        for gtok in re.split(r"[,/&\-]+", norm_ascii(genre_raw).lower()):
            gtok = gtok.strip()
            if len(gtok) >= 3:
                bag[f"gen:{gtok}"] += 5.0
                for sub in tokenize(gtok):
                    bag[f"gen:{sub}"] += 3.0

        # Developer / Studio DNA (moderate weight so spiritual successors connect!)
        dev_raw = (r.get("dev") or d.get("developer") or "").strip()
        if dev_raw:
            dkey = re.sub(r"[^a-z0-9]+", "_", norm_ascii(dev_raw).lower()).strip("_")
            if len(dkey) >= 2:
                bag[f"dev:{dkey}"] += 2.5

        # Era bucket (gentle era affinity)
        yr_s = (r.get("year") or "").strip()
        if yr_s.isdigit():
            yr = int(yr_s)
            if 1978 <= yr <= 2010:
                era = (yr // 3) * 3
                bag[f"era:{era}"] += 1.2

        # Rich dossier gameplay, mechanics, themes, significance
        gameplay_txt = " ".join(str(x or "") for x in [
            d.get("gameplay_en"), d.get("gameplay_pt"),
            d.get("hook_en"), d.get("hook_pt"),
            r.get("hook_en"),
        ])
        for w in tokenize(gameplay_txt):
            bag[f"gp:{w}"] += 2.2

        story_txt = " ".join(str(x or "") for x in [
            d.get("significance_en"), d.get("history_en"),
            d.get("story_en"), r.get("story_en"),
        ])
        for w in tokenize(story_txt):
            bag[f"st:{w}"] += 1.0

        # Community qualities & player insights (goldmine for "vibe" matching!)
        for ins in insights_by_gid.get(gid, []):
            for attr in (ins.get("attributes") or []):
                a = re.sub(r"[^a-z0-9_]+", "", str(attr).lower())
                if a:
                    bag[f"qual:{a}"] += 3.5
            topic = re.sub(r"[^a-z0-9_]+", "", str(ins.get("main_topic") or "").lower())
            if topic:
                bag[f"top:{topic}"] += 1.5
            for w in tokenize(str(ins.get("summary_en") or "") + " " + str(ins.get("text_en") or "")):
                bag[f"vc:{w}"] += 1.2

        # Title tokens (low weight so sequels connect slightly without dominating mashups)
        for w in tokenize(r.get("title") or ""):
            bag[f"ti:{w}"] += 0.8

        docs.append(bag)
        for k in bag.keys():
            df[k] += 1

    # 4. Select top discriminative vocabulary (min_df=3, max_df=45% of catalog, cap 4096 features)
    max_df = int(n_games * 0.45)
    vocab_items = [(tok, cnt) for tok, cnt in df.items() if 3 <= cnt <= max_df]
    # Prioritize gen:/qual:/dev:/gp: then highest document frequency balance
    vocab_items.sort(key=lambda kv: (
        0 if kv[0].startswith(("gen:", "qual:", "dev:", "era:")) else 1,
        -kv[1],
    ))
    vocab_items = vocab_items[:4096]
    vocab = {tok: idx for idx, (tok, _) in enumerate(vocab_items)}
    idf = np.array([math.log((1.0 + n_games) / (1.0 + cnt)) + 1.0 for _, cnt in vocab_items], dtype=np.float32)
    n_feat = len(vocab)
    print(f"Selected {n_feat} semantic features across {n_games} games")

    # 5. Assemble dense TF-IDF matrix (6120 x 4096 float32 = ~95 MB RAM on Mac, fast BLAS!)
    X = np.zeros((n_games, n_feat), dtype=np.float32)
    for i, bag in enumerate(docs):
        for tok, tf in bag.items():
            j = vocab.get(tok)
            if j is not None:
                X[i, j] = (1.0 + math.log(tf)) * idf[j]
    # L2-normalize document rows before SVD
    norms = np.linalg.norm(X, axis=1, keepdims=True)
    norms = np.where(norms > 1e-8, norms, 1.0)
    X /= norms

    # 6. Randomized Truncated SVD (Halko-Martinsson-Tropp) -> 64-dim latent space
    rng = np.random.default_rng(42)
    k_over = DIMS + 24
    Omega = rng.standard_normal((n_feat, k_over), dtype=np.float32)
    Y = X @ Omega
    # 2 power iterations for sharp singular spectrum
    for _ in range(2):
        Y, _ = np.linalg.qr(Y)
        Y = X @ (X.T @ Y)
    Q, _ = np.linalg.qr(Y)
    B = Q.T @ X
    U_hat, S, _ = np.linalg.svd(B, full_matrices=False)
    U = Q @ U_hat[:, :DIMS]
    # Weight by sqrt(S) so top semantic axes carry clean balance without collapsing fine genres
    E = U * np.sqrt(np.maximum(S[:DIMS], 1e-6))[None, :]

    # L2-normalize final embeddings & quantize to int8 [-127, 127]
    enorms = np.linalg.norm(E, axis=1, keepdims=True)
    enorms = np.where(enorms > 1e-8, enorms, 1.0)
    E_unit = E / enorms
    E_i8 = np.clip(np.rint(E_unit * 127.0), -127, 127).astype(np.int8)

    # 7. Write binary pack "CVEC"
    header = struct.pack("<4sHHII", b"CVEC", 1, DIMS, n_games, 0)
    payload = header + E_i8.tobytes()

    out_paths = [DATA / "v8_vectors.bin"]
    if CLEAN_SD.is_dir():
        out_paths.append(CLEAN_SD / "v8_vectors.bin")
    for op in out_paths:
        op.write_bytes(payload)
        print(f"Wrote {op} ({len(payload):,} bytes)")

    # 8. Sanity checks: Console Swap & Cartridge Mashup!
    by_title = {}
    for i, r in enumerate(cat_rows):
        key = (r.get("title") or "").lower()
        by_title.setdefault(key, []).append(i)

    def find_gi(substr: str, plat: str | None = None) -> int | None:
        sub = substr.lower()
        for i, r in enumerate(cat_rows):
            if sub in (r.get("title") or "").lower():
                if plat is None or (r.get("platform") or "").lower() == plat.lower():
                    return i
        return None

    def show_mashup(a_name: str, a_plat: str, b_name: str, b_plat: str) -> None:
        ia = find_gi(a_name, a_plat)
        ib = find_gi(b_name, b_plat)
        if ia is None or ib is None:
            return
        q = E_i8[ia].astype(np.float32) + E_i8[ib].astype(np.float32)
        q /= (np.linalg.norm(q) + 1e-8)
        sims = (E_i8.astype(np.float32) @ q) / 127.0
        order = np.argsort(-sims)
        picks = []
        for idx in order:
            if idx in (ia, ib):
                continue
            r = cat_rows[idx]
            picks.append(f"{r['title']} ({r['platform']}, {sims[idx]:.2f})")
            if len(picks) >= 5:
                break
        print(f"\n[MASHUP] {cat_rows[ia]['title']} ({a_plat}) + {cat_rows[ib]['title']} ({b_plat}):")
        for p in picks:
            print(f"   -> {p}")

    def show_swap(a_name: str, a_plat: str) -> None:
        ia = find_gi(a_name, a_plat)
        if ia is None:
            return
        q = E_i8[ia].astype(np.float32)
        sims = (E_i8.astype(np.float32) @ q) / (127.0 * 127.0)
        order = np.argsort(-sims)
        picks = []
        for idx in order:
            if idx == ia or (cat_rows[idx].get("platform") or "").lower() == a_plat.lower():
                continue
            r = cat_rows[idx]
            picks.append(f"{r['title']} ({r['platform']}, {sims[idx]:.2f})")
            if len(picks) >= 5:
                break
        print(f"\n[CONSOLE SWAP] Like {cat_rows[ia]['title']} ({a_plat}), on OTHER consoles:")
        for p in picks:
            print(f"   -> {p}")

    show_mashup("Chrono Trigger", "snes", "Streets of Rage 2", "sega")
    show_mashup("Super Metroid", "snes", "Castlevania", "gba")
    show_swap("Super Metroid", "snes")
    show_swap("Breath of Fire II", "snes")
    show_swap("Sonic The Hedgehog 2", "sega")
    print(f"\nDone in {time.time() - t0:.2f}s!")


if __name__ == "__main__":
    main()
