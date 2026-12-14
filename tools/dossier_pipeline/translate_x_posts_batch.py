#!/usr/bin/env python3
"""
tools/dossier_pipeline/translate_x_posts_batch.py

Translates & cleans ALL Curator OS X community posts (JA/ES/FR + EN/PT top-3 per game)
into natural Brazilian Portuguese (`text_pt`) AND English (`text_en`), preserving original
language attribution (`orig_lang`), stripping emojis/URLs/non-Latin glyphs incompatible
with the handheld Chakra Petch font, and filtering out off-topic non-gaming false positives
(e.g., football clubs, unrelated movies, Genshin spam).

Uses Anthropic Message Batches API (`claude-haiku-5-5`, 50% off, thinking disabled)
packed 20 posts per request (~240 requests total, <$1.00 USD!).
Resumable via `x_post_translations` table in `cache/x_harvester/x_production_2200.sqlite3`.
"""
from __future__ import annotations

import argparse
import json
import os
import re
import sqlite3
import sys
import time
from collections import defaultdict
from pathlib import Path
from typing import Any

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO))

from studio.env_config import atomic_write_text, calculate_unified_cost_usd
from tools.batch_safety import find_orphan_batch, make_intent_id, submit_with_intent
from tools.dossier_pipeline.anthropic_batch_runner import download_batch_results_jsonl
from tools.dossier_pipeline.gemini_client import AnthropicDossierClient, load_provider_api_key

X_DB = REPO / "cache" / "x_harvester" / "x_production_2200.sqlite3"
BATCH_STATE = REPO / "cache" / "x_harvester" / "x_translate_batch_state.json"

SYSTEM_PROMPT = """You are a meticulous retro video game archival translator and content filter for Curator OS (a 640x480 handheld retro museum).
You receive a JSON array of social media posts matched to retro video games (1980s-2000s consoles: NES, SNES, Mega Drive, Master System, Game Gear, Game Boy, GBA, Sega 32X, Neo Geo Pocket).

For EVERY item in the input array, return one object in the output JSON array with EXACT keys:
- "id": exact same integer index from input
- "ok": boolean — true ONLY if the post is genuinely about that video game, its series, console port, soundtrack, developer, or retro gaming memory. Set false for off-topic noise (real-world football/sports news, unrelated modern movies/bands, Genshin/modern gacha spam, politics, generic link-only/promo spam with zero gaming substance).
- "pt": natural, engaging Brazilian Portuguese translation/cleanup (max 250 chars). If original is already PT-BR, polish lightly.
- "en": natural, engaging English translation/cleanup (max 250 chars). If original is already EN, polish lightly.

CRITICAL FONT & CLEANLINESS RULES (handheld RGB565 Latin font):
1. Remove ALL URLs (http/https/t.co), RT prefixes, excessive hashtags, and @mention clutter.
2. Remove ALL emojis, Japanese/Chinese/Korean characters (translate names/titles into Latin script!), fancy math Unicode bold/italic letters, and box-drawing symbols. Output ONLY clean standard Latin + Portuguese accented UTF-8 characters (a-z, A-Z, 0-9, áéíóúâêôãõçÁÉÍÓÚÂÊÔÃÕÇ, standard punctuation).
3. Be faithful to the player's actual opinion/memory/trivia — NEVER invent facts not present in the post.
4. If "ok" is false, set "pt": "" and "en": "".
5. Return ONLY a raw JSON array (no markdown fences, no commentary)."""


def _scrub_latin(s: str) -> str:
    """Guarantee zero emojis, CJK, box-drawing, or fancy Unicode math letters remain for Chakra Petch."""
    s = re.sub(r"https?://\S+", "", s or "")
    s = s.replace("\n", " ").replace("\r", " ")
    # Keep printable ASCII + Latin-1 Supplement (Portuguese accents, punctuation) + common smart quotes/dashes mapped cleanly
    s = (
        s.replace("“", '"').replace("”", '"').replace("‘", "'").replace("’", "'")
        .replace("—", " - ").replace("–", " - ").replace("…", "...")
    )
    out = []
    for ch in s:
        cp = ord(ch)
        if 32 <= cp <= 126 or 0x00A0 <= cp <= 0x00FF:
            out.append(ch)
        else:
            out.append(" ")
    cleaned = re.sub(r"\s+", " ", "".join(out)).strip()
    return cleaned[:260]


def ensure_table(conn: sqlite3.Connection) -> None:
    conn.execute(
        """
        CREATE TABLE IF NOT EXISTS x_post_translations (
            tweet_id TEXT PRIMARY KEY,
            game_id TEXT NOT NULL,
            orig_lang TEXT NOT NULL,
            is_game_related INTEGER NOT NULL,
            text_pt TEXT NOT NULL,
            text_en TEXT NOT NULL,
            model TEXT NOT NULL,
            updated_at TEXT NOT NULL
        )
        """
    )
    conn.commit()


def collect_target_posts(conn: sqlite3.Connection, only_non_en_pt: bool = False) -> list[dict[str, Any]]:
    conn.row_factory = sqlite3.Row
    done_ids = {r[0] for r in conn.execute("SELECT tweet_id FROM x_post_translations").fetchall()}

    # Pick ALL JA/ES/FR posts + top 4 EN/PT posts per game (covers every post used by build_v6_packs!)
    rows = conn.execute(
        """
        SELECT p.tweet_id, p.game_id, j.title, j.platform, p.lang, p.text, p.like_count, p.retweet_count, p.quality_score
        FROM x_posts p JOIN x_jobs j ON j.game_id = p.game_id
        ORDER BY (p.like_count * 2 + p.retweet_count * 3 + p.quality_score) DESC
        """
    ).fetchall()

    per_game = defaultdict(int)
    targets: list[dict[str, Any]] = []
    for r in rows:
        tid = r["tweet_id"]
        if tid in done_ids:
            continue
        lg = (r["lang"] or "en").lower()
        if only_non_en_pt and lg in ("en", "pt"):
            continue
        if lg in ("ja", "es", "fr") or per_game[r["game_id"]] < 4:
            per_game[r["game_id"]] += 1
            raw_txt = re.sub(r"https?://\S+", "", r["text"] or "").replace("\n", " ").strip()
            if len(raw_txt) < 18:
                continue
            targets.append({
                "tweet_id": tid,
                "game_id": r["game_id"],
                "title": r["title"],
                "platform": r["platform"],
                "lang": lg,
                "text": raw_txt[:360],
            })
    return targets


def _extract_json_array(text: str) -> list[dict[str, Any]]:
    s = text.strip()
    if s.startswith("```"):
        s = re.sub(r"^```(?:json)?\s*", "", s)
        s = re.sub(r"\s*```$", "", s)
    i = s.find("[")
    if i < 0:
        raise ValueError("No JSON array found")
    arr, _ = json.JSONDecoder().raw_decode(s, i)
    if not isinstance(arr, list):
        raise ValueError("Decoded JSON is not a list")
    return arr


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--model", default="claude-haiku-5-5")
    ap.add_argument("--chunk-size", type=int, default=20)
    ap.add_argument("--only-non-en-pt", action="store_true")
    ap.add_argument("--poll-seconds", type=int, default=15)
    ap.add_argument("--key-file", default=None, help="Optional KEY=VALUE file containing ANTHROPIC_API_KEY=...")
    ap.add_argument("--max-usd", type=float, default=3.0, help="Hard USD spend cap for X translation batch")
    args = ap.parse_args()

    api_key = load_provider_api_key("anthropic", key_file=args.key_file, repo_root=REPO)
    if not api_key:
        print("ERROR: ANTHROPIC_API_KEY not found in environment, .env, or --key-file.", file=sys.stderr)
        return 2

    conn = sqlite3.connect(str(X_DB))
    ensure_table(conn)

    # Check if we already have an in-flight batch saved in BATCH_STATE
    client = AnthropicDossierClient(api_key=api_key)
    batch_id = None
    chunks_map: dict[str, list[dict[str, Any]]] = {}

    if BATCH_STATE.is_file():
        st = json.loads(BATCH_STATE.read_text("utf-8"))
        if st.get("status") == "submitting":
            remote = (client._request_json("GET", "messages/batches?limit=30", count_against_quota=False) or {}).get("data", [])
            found = find_orphan_batch(
                remote,
                created_after_ts=float(st.get("created_at") or 0.0),
                expected_reqs=int(st.get("n_reqs") or len(st.get("chunks_map") or {})),
            )
            if found:
                batch_id = found
                chunks_map = st["chunks_map"]
                st["batch_id"] = found
                st["status"] = "submitted"
                atomic_write_text(BATCH_STATE, json.dumps(st, ensure_ascii=False))
                print(f"[RECOVERY] Adopted orphan X translation batch {batch_id}!", flush=True)
        elif st.get("status") != "ingested" and st.get("batch_id"):
            batch_id = st["batch_id"]
            chunks_map = st["chunks_map"]
            print(f"Resuming in-flight translation batch {batch_id} ({len(chunks_map)} chunks)...", flush=True)

    conn.execute("""
        CREATE TABLE IF NOT EXISTS x_translation_spend (
            batch_id TEXT PRIMARY KEY,
            cost_usd REAL NOT NULL,
            updated_at TEXT NOT NULL
        )
    """)
    conn.commit()
    cum_spent = float(conn.execute("SELECT COALESCE(SUM(cost_usd), 0.0) FROM x_translation_spend").fetchone()[0] or 0.0)

    if not batch_id:
        if cum_spent >= args.max_usd:
            print(f"BUDGET CAP REACHED (${cum_spent:.2f} >= ${args.max_usd:.2f}) — refusing to submit new X translation batch!", flush=True)
            conn.close()
            return 0
        targets = collect_target_posts(conn, only_non_en_pt=args.only_non_en_pt)
        if not targets:
            print("All target X posts are already translated!", flush=True)
            conn.close()
            return 0

        est_usd_batch = round((len(targets) / 1000.0) * 0.40, 4)
        if cum_spent + est_usd_batch > args.max_usd:
            max_targets = max(0, int(((args.max_usd - cum_spent) / 0.40) * 1000))
            if max_targets == 0:
                print(f"BUDGET CAP: remaining ${args.max_usd - cum_spent:.2f} too small for new batch.", flush=True)
                conn.close()
                return 0
            print(f"Trimming targets {len(targets)} -> {max_targets} to stay under --max-usd=${args.max_usd:.2f}", flush=True)
            targets = targets[:max_targets]

        print(f"Preparing Haiku 5.5 Batch for {len(targets)} X posts (chunk_size={args.chunk_size})...", flush=True)
        requests: list[dict[str, Any]] = []
        for idx in range(0, len(targets), args.chunk_size):
            chunk = targets[idx : idx + args.chunk_size]
            cid = f"xtr_{idx // args.chunk_size:04d}"
            chunks_map[cid] = chunk
            payload = [
                {
                    "id": j,
                    "game": f"{it['title']} ({it['platform']})",
                    "lang": it["lang"],
                    "text": it["text"],
                }
                for j, it in enumerate(chunk)
            ]
            params = {
                "model": args.model,
                "max_tokens": 4096,
                "thinking": {"type": "disabled"},
                "system": [
                    {
                        "type": "text",
                        "text": SYSTEM_PROMPT,
                        "cache_control": {"type": "ephemeral"},
                    }
                ],
                "messages": [
                    {
                        "role": "user",
                        "content": json.dumps(payload, ensure_ascii=False),
                    }
                ],
            }
            requests.append({"custom_id": cid, "params": params})

        intent_id = make_intent_id("xtr")
        now_ts = time.time()

        def _rec_x(iid: str) -> None:
            atomic_write_text(
                BATCH_STATE,
                json.dumps(
                    {
                        "intent_id": iid,
                        "batch_id": None,
                        "status": "submitting",
                        "model": args.model,
                        "n_reqs": len(requests),
                        "created_at": now_ts,
                        "chunks_map": chunks_map,
                    },
                    ensure_ascii=False,
                ),
            )

        def _fin_x(iid: str, real_bid: str) -> None:
            atomic_write_text(
                BATCH_STATE,
                json.dumps(
                    {
                        "intent_id": iid,
                        "batch_id": real_bid,
                        "status": "submitted",
                        "model": args.model,
                        "n_reqs": len(requests),
                        "created_at": now_ts,
                        "chunks_map": chunks_map,
                    },
                    ensure_ascii=False,
                ),
            )

        batch_id = submit_with_intent(
            intent_id=intent_id,
            record_intent=_rec_x,
            submit_remote=lambda: str((client._request_json("POST", "messages/batches", payload={"requests": requests}, count_against_quota=False) or {}).get("id") or ""),
            finalize_intent=_fin_x,
        )
        print(f"Submitted Anthropic Batch {batch_id}: {len(requests)} requests covering {len(targets)} X posts!", flush=True)

    # Poll until ended
    while True:
        info = client.poll_batch(batch_id)
        ps = info.get("processing_status")
        rc = info.get("request_counts") or {}
        print(f"  [batch {batch_id}] status={ps} counts={rc}", flush=True)
        if ps == "ended":
            break
        time.sleep(args.poll_seconds)

    # Stream & ingest results
    jsonl_text = download_batch_results_jsonl(info["results_url"], api_key)
    results = [json.loads(line) for line in jsonl_text.splitlines() if line.strip()]
    now = time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime())
    in_tok = out_tok = cache_read = cache_create = 0
    saved_ok = saved_noise = parse_errs = 0

    for item in results:
        cid = item.get("custom_id", "")
        chunk = chunks_map.get(cid)
        if not chunk:
            continue
        r = item.get("result") or {}
        if r.get("type") != "succeeded":
            parse_errs += 1
            continue
        msg = r.get("message") or {}
        u = msg.get("usage") or {}
        in_tok += int(u.get("input_tokens") or 0)
        out_tok += int(u.get("output_tokens") or 0)
        cache_read += int(u.get("cache_read_input_tokens") or 0)
        cache_create += int(u.get("cache_creation_input_tokens") or 0)

        txt = "".join(b.get("text", "") for b in (msg.get("content") or []) if b.get("type") == "text")
        try:
            arr = _extract_json_array(txt)
        except Exception as exc:
            print(f"  [WARN] Parse failed for {cid}: {exc}", flush=True)
            parse_errs += 1
            continue

        by_id = {int(o["id"]): o for o in arr if isinstance(o, dict) and "id" in o}
        for j, post in enumerate(chunk):
            o = by_id.get(j)
            if not o:
                continue
            ok = 1 if o.get("ok") else 0
            pt = _scrub_latin(str(o.get("pt") or "")) if ok else ""
            en = _scrub_latin(str(o.get("en") or "")) if ok else ""
            if ok and (len(pt) < 15 or len(en) < 15):
                ok = 0
                pt = ""
                en = ""
            conn.execute(
                """
                INSERT OR REPLACE INTO x_post_translations
                (tweet_id, game_id, orig_lang, is_game_related, text_pt, text_en, model, updated_at)
                VALUES (?, ?, ?, ?, ?, ?, ?, ?)
                """,
                (post["tweet_id"], post["game_id"], post["lang"], ok, pt, en, args.model, now),
            )
            if ok:
                saved_ok += 1
            else:
                saved_noise += 1
    est_usd = calculate_unified_cost_usd(
        args.model,
        tokens_in=in_tok + cache_read + cache_create,
        tokens_out=out_tok,
        cached_tokens_in=cache_read,
        cache_write_tokens=cache_create,
        batch=True,
    )
    conn.execute(
        "INSERT OR REPLACE INTO x_translation_spend (batch_id, cost_usd, updated_at) VALUES (?, ?, ?)",
        (batch_id, round(est_usd, 6), now),
    )
    conn.commit()
    conn.close()
    atomic_write_text(
        BATCH_STATE,
        json.dumps({
            "batch_id": batch_id, "status": "ingested", "model": args.model,
            "saved_ok": saved_ok, "saved_noise": saved_noise, "parse_errs": parse_errs,
            "in_tok": in_tok, "out_tok": out_tok, "cache_read": cache_read, "est_usd": round(est_usd, 4),
        }, indent=2),
    )
    print(
        f"\nDONE! Translated & cleaned {saved_ok} real gaming posts + filtered {saved_noise} off-topic noise "
        f"(parse_errs={parse_errs}) | tokens={in_tok:,}in+{out_tok:,}out (cache_read={cache_read:,}) | real_cost=${est_usd:.4f}",
        flush=True,
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
