"""
Production 3-Wave Resumable X API v2 Harvester for Curator OS (2,200 Games).

Waves:
  - Wave 1A: Top 250 Mega-Classics   -> split (15 PT + 15 EN), keep top 12 diverse/engaged
  - Wave 1B: Rank 251–1,000 Classics -> split (10 PT + 10 EN), keep top 8 diverse/engaged
  - Wave 1C: Rank 1,001–2,200 Gems   -> combined (10 PT+EN), keep top 6 diverse/engaged

Cost & Safety Guarantees:
  - NO `expansions=author_id` -> ~$0.005/post (60% cheaper than reading User objects!).
  - Global cumulative `--max-usd` cap (default $105.00) computed from SQLite history + current run.
  - 100% resumable: re-running skips already `done`/`empty` games automatically.
  - Supports `--reprocess-game-id <id>` to re-fetch any individual game cleanly.
"""
from __future__ import annotations

import argparse
import json
import sqlite3
import sys
from pathlib import Path

from .x_harvester import XHarvester, load_x_bearer_token


def get_cumulative_spend(db_path: Path) -> float:
    if not db_path.is_file():
        return 0.0
    con = sqlite3.connect(str(db_path))
    try:
        row = con.execute("SELECT COALESCE(SUM(est_cost_usd), 0.0) FROM x_jobs").fetchone()
        return float(row[0] or 0.0) if row else 0.0
    except Exception:
        return 0.0
    finally:
        con.close()


def main(argv: list[str] | None = None) -> int:
    repo = Path(__file__).resolve().parents[2]
    ap = argparse.ArgumentParser(prog="python3 -m tools.dossier_pipeline.run_x_production")
    ap.add_argument("--tier-dir", default=str(repo / "cache" / "tier_plan"))
    ap.add_argument("--db-path", default=str(repo / "cache" / "x_harvester" / "x_production_2200.sqlite3"))
    ap.add_argument("--key-file", default=None, help="Optional KEY=VALUE file containing X_BEARER_TOKEN=...")
    ap.add_argument("--max-usd", type=float, default=105.0, help="Global cumulative USD cap across all waves")
    ap.add_argument("--wave", default="all", choices=["all", "1a", "1b", "1c", "1d"], help="Run all waves or a specific wave")
    ap.add_argument("--reprocess-game-id", default=None, help="Force re-harvest a single game_id")
    args = ap.parse_args(argv)

    tok = load_x_bearer_token(args.key_file)
    if not tok:
        print("ERROR: X Bearer Token not found in X_BEARER_TOKEN or --key-file.", file=sys.stderr, flush=True)
        return 2

    tdir = Path(args.tier_dir)
    t1 = json.loads((tdir / "top_1000_sonnet.json").read_text(encoding="utf-8"))
    t2 = json.loads((tdir / "tier2_x_haiku.json").read_text(encoding="utf-8"))
    t3_path = tdir / "tier3_haiku_only.json"
    t3 = json.loads(t3_path.read_text(encoding="utf-8")) if t3_path.is_file() else []
    # Prioritize real Tier-3 games ahead of low_priority shovelware/utilities so Golden Nuggets land first!
    # Also enforce platform filter (`is_unique_title=False`) on obscure Tier-3 titles so generic English phrases
    # like "Silk Worm" or "Over Horizon" never pull off-topic non-gaming tweets!
    t3_ordered = [
        {**x, "is_unique_title": False} for x in t3 if "low_priority" not in (x.get("signals") or [])
    ] + [
        {**x, "is_unique_title": False} for x in t3 if "low_priority" in (x.get("signals") or [])
    ]
    db_path = Path(args.db_path)

    if args.reprocess_game_id:
        by_id = {x["id"]: x for x in (t1 + t2 + t3)}
        item = by_id.get(args.reprocess_game_id)
        if not item:
            print(f"ERROR: game_id '{args.reprocess_game_id}' not found in Tier 1/2 manifests.", file=sys.stderr, flush=True)
            return 2
        is_t1 = item["rank"] <= 1000
        mx = 15 if item["rank"] <= 250 else 10
        mk = 12 if item["rank"] <= 250 else (8 if is_t1 else 6)
        with XHarvester(db_path, tok) as harv:
            with harv.conn:
                harv.conn.execute("DELETE FROM x_posts WHERE game_id = ?", (item["id"],))
            res = harv.harvest_games(
                [item],
                endpoint="all",
                lang_mode="split" if is_t1 else "both",
                max_results=mx,
                max_keep=mk,
                max_usd=1.0,
                force=True,
                progress_printer=lambda s: print(s, flush=True),
            )
        print(json.dumps(res, ensure_ascii=False, indent=2), flush=True)
        return 0

    waves = [
        ("1a", "Wave 1A — Top 250 Mega-Classics (15 PT + 15 EN -> keep 12)", t1[:250], "split", 15, 12),
        ("1b", "Wave 1B — Rank 251–1,000 Classics (10 PT + 10 EN -> keep 8)", t1[250:1000], "split", 10, 8),
        ("1c", "Wave 1C — Rank 1,001–2,200 Notable & Gems (10 PT+EN -> keep 6)", t2[:1200], "both", 10, 6),
        ("1d", f"Wave 1D — Remaining {len(t3_ordered)} Tier-3 Catalog for Golden Nuggets (10 PT+EN -> keep 6)", t3_ordered, "both", 10, 6),
    ]

    all_summaries = {}
    with XHarvester(db_path, tok) as harv:
        for wkey, wlabel, items, lmode, mx, mk in waves:
            if args.wave != "all" and args.wave != wkey:
                continue
            spent_so_far = get_cumulative_spend(db_path)
            rem_usd = round(max(0.0, args.max_usd - spent_so_far), 4)
            print(f"\n================ {wlabel} | spent=${spent_so_far:.2f} / ${args.max_usd:.2f} (rem=${rem_usd:.2f}) ================", flush=True)
            if rem_usd <= 0.05:
                print(f"[HALT] Global budget cap reached (${spent_so_far:.2f} >= ${args.max_usd:.2f}). Stopping cleanly.", flush=True)
                break
            res = harv.harvest_games(
                items,
                endpoint="all",
                lang_mode=lmode,
                max_results=mx,
                max_keep=mk,
                max_usd=rem_usd,
                force=False,
                progress_printer=lambda s: print(s, flush=True),
            )
            all_summaries[wkey] = res
            if res.get("halted_reason"):
                print(f"[WAVE {wkey.upper()} HALTED]: {res['halted_reason']}", flush=True)
                break

    total_spent = get_cumulative_spend(db_path)
    print(f"\n================ X PRODUCTION COMPLETE | total_est_usd=${total_spent:.2f} ================", flush=True)
    print(json.dumps(all_summaries, ensure_ascii=False, indent=2), flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
