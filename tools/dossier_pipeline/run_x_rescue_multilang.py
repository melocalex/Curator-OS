"""
Wave 1E — Multi-Language Rescue (`lang:ja`, `lang:es`, `lang:fr`) for `empty` X games
that have verified Wikipedia/Wikidata records.

Uses each game's real `original_title` (e.g. Japanese Super Famicom / Famicom / Mega Drive title
already extracted in our 6,115 Anthropic dossiers!) + multi-language platform tokens
(`SFC`, `スーパーファミコン`, `ファミコン`, `メガドライブ`, `ゲームボーイ`, etc.).
Preserves exact `lang` (`ja`, `es`, `fr`) in `x_posts` so Claude Haiku 5.5 translates into
PT-BR & EN while preserving the original language badge!
"""
from __future__ import annotations

import argparse
import json
import re
import sqlite3
import sys
import time
from pathlib import Path
from typing import Any

from .identity import normalize_platform, utc_now_iso
from .run_x_production import get_cumulative_spend
from .x_harvester import (
    XHarvester,
    classify_post,
    load_x_bearer_token,
    redact_token,
    select_diverse_top_posts,
)

PLAT_TERMS_INTL: dict[str, str] = {
    "snes": '(SFC OR スーパーファミコン OR "Super Nintendo" OR SNES OR "Super Famicom")',
    "sega": '(メガドライブ OR "Mega Drive" OR "Sega Genesis" OR Genesis)',
    "gba": '(GBA OR ゲームボーイアドバンス OR "Game Boy Advance")',
    "gb": '(ゲームボーイ OR GBC OR "Game Boy")',
    "SMS": '(マスターシステム OR "Master System" OR TecToy OR "Sega Mark III")',
    "gg": '(ゲームギア OR "Game Gear")',
    "nes": '(ファミコン OR FC OR NES OR Famicom)',
    "32x": '(スーパー32X OR "32X" OR "Sega 32X")',
    "ngpc": '(ネオジオポケット OR NGPC OR "Neo Geo Pocket")',
    "ps1": '(PS1 OR プレイステーション OR PlayStation OR PSX)',
}

JA_GAME_PATTERNS = re.compile(
    r"(神ゲー|名作|隠れた名作|クリア|懐かしい|裏技|バグ|bgm|サントラ|音楽|ボス|レトロゲーム|当時|思い出|攻略)"
)
ES_FR_GAME_PATTERNS = re.compile(
    r"(?i)\b(juegazo|joya oculta|infravalorado|recuerdo|infancia|truco|secreto|jefe|m[uú]sica|banda sonora|"
    r"p[eé]pite|chef[- ]d'oeuvre|nostalgie|astuce|musique|souvenir|sous[- ]cot[eé]|incroyable)\b"
)


def build_multilang_rescue_query(title: str, original_title: str | None, platform: str) -> str:
    base = re.sub(r"\s*\([^)]*\)", "", title or "").replace('"', "").strip()
    if " - " in base:
        main_p = base.split(" - ", 1)[0].strip()
        if len(main_p) >= 4:
            base = main_p
    elif ": " in base:
        main_p = base.split(": ", 1)[0].strip()
        if len(main_p) >= 4:
            base = main_p

    orig = re.sub(r"\s*\([^)]*\)", "", (original_title or "")).replace('"', "").strip()
    # Prefer Japanese/non-ASCII or distinct regional original_title alongside base title
    if orig and orig.lower() != base.lower() and 2 <= len(orig) <= 45:
        title_clause = f'("{orig}" OR "{base}")'
    else:
        title_clause = f'"{base}"'

    plat_clause = PLAT_TERMS_INTL.get(platform, "")
    parts = [title_clause]
    if plat_clause:
        parts.append(plat_clause)
    parts.append("(lang:ja OR lang:es OR lang:fr)")
    parts.extend(["-is:retweet", "-is:reply", "-is:nullcast"])
    return " ".join(parts)[:500]


def classify_intl_post(text: str, lang: str, title: str, original_title: str | None) -> tuple[str, float]:
    # Reuse spam & short checks from base classifier without English-only title stop-failure on Japanese text
    clean = re.sub(r"https?://\S+", "", text).strip()
    if len(clean) < 22:
        return "too_short", 0.0
    if clean.count("\n") >= 8:
        return "list_dump", 0.0
    low = clean.lower()
    if any(w in low for w in ("ebay", "buy now", "for sale", "mercari", "yahoo auction", "ヤフオク", "メルカリ", "giveaway", "sale!")):
        return "spam", 0.0

    cat = "player_opinion"
    score = min(50.0, len(clean) / 3.0)
    if lang == "ja":
        if any(w in clean for w in ("隠れた名作", "神ゲー", "名作")):
            cat = "hidden_gem"
            score += 20.0
        elif any(w in clean for w in ("裏技", "バグ", "攻略")):
            cat = "tip_secret"
            score += 18.0
        elif any(w in clean for w in ("開発", "作曲", "インタビュー", "試作")):
            cat = "dev_trivia"
            score += 18.0
        elif JA_GAME_PATTERNS.search(clean):
            score += 15.0
    else:
        base_cat, base_sc = classify_post(text, lang, game_title="")
        if base_cat in ("spam", "too_short", "list_dump"):
            return base_cat, 0.0
        cat = base_cat
        score = max(score, base_sc)
        if ES_FR_GAME_PATTERNS.search(clean):
            if any(w in low for w in ("joya oculta", "infravalorado", "pépite", "pepite", "sous-coté", "sous-cote")):
                cat = "hidden_gem"
            score += 15.0
    return cat, round(score, 1)


def main(argv: list[str] | None = None) -> int:
    repo = Path(__file__).resolve().parents[2]
    ap = argparse.ArgumentParser(prog="python3 -m tools.dossier_pipeline.run_x_rescue_multilang")
    ap.add_argument("--db-path", default=str(repo / "cache" / "x_harvester" / "x_production_2200.sqlite3"))
    ap.add_argument("--dossiers-dir", default=str(repo / "cache" / "dossier_pipeline_prod" / "dossiers_v1"))
    ap.add_argument("--data-dir", default=str(repo / "curator-data"))
    ap.add_argument("--key-file", default=None, help="Optional KEY=VALUE file containing X_BEARER_TOKEN=...")
    ap.add_argument("--max-usd", type=float, default=105.0, help="Global cumulative X USD cap (Wave 1A-1E combined)")
    ap.add_argument("--wait-for-total", type=int, default=6120, help="Wait until Wave 1D finishes N total x_jobs before starting")
    ap.add_argument("--limit", type=int, default=0, help="Optional max empty games to rescue (0 = all eligible)")
    args = ap.parse_args(argv)

    tok = load_x_bearer_token(args.key_file)
    if not tok:
        print("ERROR: X Bearer Token not found.", file=sys.stderr, flush=True)
        return 2

    db_path = Path(args.db_path)
    # Wait cleanly for Wave 1D to finish so we never fight over the 300 req / 15m X rate limit!
    if args.wait_for_total > 0:
        while True:
            cnt = 0
            if db_path.is_file():
                try:
                    c = sqlite3.connect(str(db_path))
                    cnt = int(c.execute("SELECT COUNT(*) FROM x_jobs").fetchone()[0])
                    c.close()
                except Exception:
                    pass
            if cnt >= args.wait_for_total:
                print(f"[WAVE 1E] Wave 1D complete ({cnt}/{args.wait_for_total}) — starting Multi-Language Rescue (JA/ES/FR)!", flush=True)
                break
            print(f"[WAVE 1E] Waiting for Wave 1D ({cnt}/{args.wait_for_total}) — sleeping 60s...", flush=True)
            time.sleep(60)

    # Load verified Wikipedia/Wikidata filter + original titles from generated dossiers
    msh = json.loads((Path(args.data_dir) / "multi_source_harvest.json").read_text("utf-8"))
    ddir = Path(args.dossiers_dir)

    with XHarvester(db_path, tok) as harv:
        # Ensure we track rescued attempts cleanly so Wave 1E is 100% resumable too!
        with harv.conn:
            harv.conn.execute(
                """
                CREATE TABLE IF NOT EXISTS x_rescue_jobs (
                    game_id TEXT PRIMARY KEY,
                    query TEXT NOT NULL,
                    status TEXT NOT NULL,
                    posts_fetched INTEGER DEFAULT 0,
                    useful_posts INTEGER DEFAULT 0,
                    est_cost_usd REAL DEFAULT 0.0,
                    updated_at TEXT NOT NULL
                )
                """
            )

        empty_rows = harv.conn.execute(
            """
            SELECT j.game_id, j.title, j.platform
            FROM x_jobs j
            LEFT JOIN x_rescue_jobs r ON r.game_id = j.game_id
            WHERE j.status = 'empty' AND r.game_id IS NULL
            ORDER BY j.game_id
            """
        ).fetchall()

        eligible: list[dict[str, Any]] = []
        for r in empty_rows:
            gid = r["game_id"]
            hm = msh.get(gid) or {}
            if not (hm.get("qid") or len(hm.get("extract_en") or "") > 200 or len(hm.get("extract_pt") or "") > 150):
                continue
            orig_title = None
            dp = ddir / f"{gid}.json"
            if dp.is_file():
                try:
                    doc = json.loads(dp.read_text("utf-8"))
                    orig_title = (doc.get("identity") or {}).get("original_title")
                except Exception:
                    pass
            eligible.append({
                "id": gid,
                "title": r["title"],
                "platform": normalize_platform(r["platform"]),
                "original_title": orig_title,
            })

        if args.limit and args.limit > 0:
            eligible = eligible[: args.limit]

        spent_base = get_cumulative_spend(db_path)
        rescue_spent = float(
            harv.conn.execute("SELECT COALESCE(SUM(est_cost_usd), 0.0) FROM x_rescue_jobs").fetchone()[0] or 0.0
        )
        cum_global = spent_base + rescue_spent
        print(
            f"================ Wave 1E — Multi-Language Rescue (JA/ES/FR + original_title) | "
            f"eligible={len(eligible)} | global_spent=${cum_global:.2f}/${args.max_usd:.2f} ================",
            flush=True,
        )

        rescued_games = 0
        rescued_posts = 0
        for idx, g in enumerate(eligible, 1):
            if cum_global >= args.max_usd:
                print(f"[WAVE 1E HALT] Global X cap reached (${cum_global:.2f} >= ${args.max_usd:.2f}).", flush=True)
                break

            gid = g["id"]
            q = build_multilang_rescue_query(g["title"], g["original_title"], g["platform"])
            params: dict[str, Any] = {
                "query": q,
                "max_results": 10,
                "tweet.fields": "created_at,public_metrics,lang,note_tweet,author_id",
                "sort_order": "relevancy",
            }
            status, hdrs, body = harv._api_get("tweets/search/all", params)
            if status == 429:
                reset_ts = int(hdrs.get("x-rate-limit-reset") or 0)
                wait_s = max(5, min(960, reset_ts - int(time.time()) + 5)) if reset_ts else 65
                print(f"[1E {idx:04d}/{len(eligible):04d}] 429 rate-limit — sleeping {wait_s}s until reset...", flush=True)
                time.sleep(wait_s)
                status, hdrs, body = harv._api_get("tweets/search/all", params)

            now = utc_now_iso()
            if status != 200:
                err_txt = redact_token(json.dumps(body, ensure_ascii=False)[:220], tok)
                print(f"[1E {idx:04d}/{len(eligible):04d}] FAIL   {gid} | HTTP {status}: {err_txt}", flush=True)
                if status in (401, 402, 403):
                    break
                continue

            data_posts = body.get("data") or []
            n_fetched = len(data_posts)
            est_cost = round(n_fetched * harv.usd_per_post, 5)
            cum_global = round(cum_global + est_cost, 5)

            cands: list[dict[str, Any]] = []
            for tw in data_posts:
                tid = str(tw.get("id") or "")
                note = (tw.get("note_tweet") or {}).get("text")
                txt = str(note or tw.get("text") or "").strip()
                lang = str(tw.get("lang") or "und")
                cat, qscore = classify_intl_post(txt, lang, g["title"], g["original_title"])
                if cat in ("spam", "too_short", "list_dump", "off_topic"):
                    continue
                pm = tw.get("public_metrics") or {}
                likes = int(pm.get("like_count") or 0)
                rts = int(pm.get("retweet_count") or 0)
                reps = int(pm.get("reply_count") or 0)
                qscore = round(qscore + min(30.0, likes * 0.5 + rts * 1.0), 1)
                aid = str(tw.get("author_id") or "")
                uname = f"id_{aid[-6:]}" if aid else "player"
                cands.append({
                    "tweet_id": tid,
                    "author_id": aid,
                    "author_username": uname,
                    "author_name": uname,
                    "created_at": tw.get("created_at"),
                    "lang": lang,
                    "text": txt,
                    "like_count": likes,
                    "retweet_count": rts,
                    "reply_count": reps,
                    "permalink": f"https://x.com/i/status/{tid}",
                    "category": cat,
                    "quality_score": qscore,
                })

            picked = select_diverse_top_posts(cands, max_keep=6)
            langs: dict[str, int] = {}
            with harv.conn:
                for p_item in picked:
                    harv.conn.execute(
                        """
                        INSERT OR REPLACE INTO x_posts (
                            tweet_id, game_id, author_id, author_username, author_name,
                            created_at, lang, text, like_count, retweet_count, reply_count,
                            permalink, category, quality_score, fetched_at
                        ) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
                        """,
                        (
                            p_item["tweet_id"], gid, p_item["author_id"], p_item["author_username"],
                            p_item["author_name"], p_item["created_at"], p_item["lang"], p_item["text"],
                            p_item["like_count"], p_item["retweet_count"], p_item["reply_count"],
                            p_item["permalink"], p_item["category"], p_item["quality_score"], now,
                        ),
                    )
                    langs[p_item["lang"]] = langs.get(p_item["lang"], 0) + 1
                r_status = "rescued" if picked else "still_empty"
                harv.conn.execute(
                    """
                    INSERT OR REPLACE INTO x_rescue_jobs
                      (game_id, query, status, posts_fetched, useful_posts, est_cost_usd, updated_at)
                    VALUES (?, ?, ?, ?, ?, ?, ?)
                    """,
                    (gid, q, r_status, n_fetched, len(picked), est_cost, now),
                )
                if picked:
                    harv.conn.execute(
                        "UPDATE x_jobs SET status='done', useful_posts=?, updated_at=? WHERE game_id=?",
                        (len(picked), now, gid),
                    )
                    rescued_games += 1
                    rescued_posts += len(picked)

            rem_hdr = hdrs.get("x-rate-limit-remaining", "?")
            if picked:
                sample = picked[0]["text"].replace("\n", " ")[:95]
                print(
                    f"[1E {idx:04d}/{len(eligible):04d}] RESCUED {gid} | {g['title']} ({g['platform']}) | "
                    f"orig={g['original_title']} | raw={n_fetched} kept={len(picked)} langs={langs} | "
                    f"global=${cum_global:.2f} | rl_rem={rem_hdr}",
                    flush=True,
                )
                print(f"                ↳ [{picked[0]['lang']}, ♥{picked[0]['like_count']}]: {sample}...", flush=True)
            elif idx % 25 == 0:
                print(
                    f"[1E {idx:04d}/{len(eligible):04d}] progress: rescued={rescued_games} games ({rescued_posts} posts) | "
                    f"global=${cum_global:.2f} | rl_rem={rem_hdr}",
                    flush=True,
                )
            time.sleep(0.2)

        print(
            f"\n================ WAVE 1E COMPLETE | rescued_games={rescued_games} | "
            f"rescued_posts={rescued_posts} | global_est_usd=${cum_global:.2f} ================",
            flush=True,
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
