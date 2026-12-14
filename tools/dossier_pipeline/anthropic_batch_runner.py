"""
Resumable, Checkpointed Anthropic Message Batches API Runner (50% OFF + Prompt Caching)
for Curator OS Production Enrichment:
  - Tier 1: 1,000 Classics -> `claude-sonnet-5-5` (thinking=between_tools, Batch 50% off + Prompt Cache)
  - Tier 2+3: 5,120 Remaining -> `claude-haiku-5-5` (thinking=disabled, Batch 50% off + Prompt Cache)

Resumability & Safety Guarantees:
  - Persists every submitted `batch_id` + `custom_id -> game_id` map in SQLite (`anthropic_batches`).
  - On restart/resume, ALWAYS polls & ingests any open/ended batches BEFORE submitting new chunks (zero duplicate billing!).
  - Skips games already `accepted` / `needs_review` / `user_edited=1`.
  - Runs the full strict v2.1 validator, structural repair, evidence auditor, and local identity graph resolver on every item.
  - Supports single-game instant `--reprocess-game-id <id>` (online) and `--retry-failed`.
  - NEVER writes to `curator-data/` — all outputs land in `cache/dossier_pipeline_prod/`.
"""
from __future__ import annotations

import argparse
import json
import re
import sqlite3
import sys
import time
import urllib.request
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from typing import Any

from .gemini_client import (
    AnthropicDossierClient,
    PROMPT_REVISION,
    QuotaConfig,
    QuotaGuard,
    build_dossier_prompt,
    load_provider_api_key,
)
from .identity import PLAT_DISPLAY, utc_now_iso
from .pipeline import DossierPipeline
from tools.batch_safety import (
    make_intent_id,
    reconcile_submitting_intents,
    submit_with_intent,
)
from studio.env_config import atomic_write_text


def ensure_batch_table(conn: sqlite3.Connection) -> None:
    with conn:
        conn.execute(
            """
            CREATE TABLE IF NOT EXISTS anthropic_batches (
                batch_id TEXT PRIMARY KEY,
                tier TEXT NOT NULL,
                model TEXT NOT NULL,
                chunk_index INTEGER NOT NULL,
                status TEXT NOT NULL,
                total_items INTEGER NOT NULL,
                succeeded_items INTEGER DEFAULT 0,
                failed_items INTEGER DEFAULT 0,
                est_cost_usd REAL DEFAULT 0.0,
                results_url TEXT,
                custom_id_map_json TEXT NOT NULL,
                created_at TEXT NOT NULL,
                updated_at TEXT NOT NULL
            )
            """
        )


def download_batch_results_jsonl(results_url: str, api_key: str) -> str:
    req = urllib.request.Request(
        results_url,
        headers={
            "x-api-key": api_key,
            "anthropic-version": AnthropicDossierClient.ANTHROPIC_VERSION,
            "Accept": "application/x-jsonl, text/plain, */*",
        },
    )
    with urllib.request.urlopen(req, timeout=180) as resp:
        return resp.read().decode("utf-8", errors="replace")


def cumulative_anthropic_spend(conn: sqlite3.Connection) -> float:
    row = conn.execute("SELECT COALESCE(SUM(cost_usd), 0.0) FROM dossier_jobs").fetchone()
    confirmed = float(row[0] or 0.0) if row else 0.0
    inflight = 0.0
    try:
        r2 = conn.execute(
            "SELECT COALESCE(SUM(est_cost_usd), 0.0) FROM anthropic_batches WHERE status IN ('submitting', 'in_progress')"
        ).fetchone()
        inflight = float(r2[0] or 0.0) if r2 else 0.0
    except sqlite3.OperationalError:
        pass
    return confirmed + inflight


def ingest_completed_batch(
    pipe: DossierPipeline,
    client: AnthropicDossierClient,
    batch_row: sqlite3.Row,
    results_url: str,
) -> dict[str, Any]:
    bid = batch_row["batch_id"]
    model = batch_row["model"]
    id_map: dict[str, str] = json.loads(batch_row["custom_id_map_json"])

    print(f"[BATCH {bid}] Downloading results JSONL from Anthropic...", flush=True)
    jsonl_text = download_batch_results_jsonl(results_url, client._require_key())
    succeeded, failed = client.parse_batch_jsonl(jsonl_text, model=model, id_map=id_map)

    acc_cnt = 0
    rev_cnt = 0
    fail_cnt = len(failed)
    batch_cost = 0.0
    now = utc_now_iso()

    for gid, gen in succeeded.items():
        batch_cost += gen.cost_usd
        try:
            res = pipe.ingest_raw_output(
                game_id=gid,
                raw_model_output=gen.parsed_json,
                run_id=bid,
                model=model,
                usage={
                    "tokens_in": gen.tokens_in,
                    "tokens_out": gen.tokens_out,
                    "cached_tokens": gen.cached_tokens,
                },
                cost_usd=gen.cost_usd,
                latency_ms=gen.latency_ms,
                grounding_sources=[],
            )
            if res["status"] == "accepted":
                acc_cnt += 1
            elif res["status"] == "needs_review":
                rev_cnt += 1
            else:
                fail_cnt += 1
        except Exception as exc:
            # NEVER discard a paid generation or drop its cost on validation/ingest error!
            rev_cnt += 1
            raw_env = {
                "game_id": gid,
                "run_id": bid,
                "model": model,
                "status": "needs_review",
                "ingest_error": f"{exc}"[:400],
                "cost_usd": round(float(gen.cost_usd), 6),
                "raw_model_output": gen.parsed_json,
            }
            env_dir = pipe.work_dir / "envelopes"
            env_dir.mkdir(parents=True, exist_ok=True)
            atomic_write_text(env_dir / f"{gid}_raw_error.json", json.dumps(raw_env, ensure_ascii=False, indent=2))
            with pipe._db_lock:
                with pipe.resolver.conn:
                    pipe.resolver.conn.execute(
                        """
                        UPDATE dossier_jobs
                        SET status = 'needs_review', attempts = attempts + 1, last_error = ?,
                            model = ?, cost_usd = COALESCE(cost_usd, 0.0) + ?, updated_at = ?
                        WHERE game_id = ?
                        """,
                        (f"Validation/ingest error (raw preserved): {exc}"[:400], model, float(gen.cost_usd), now, gid),
                    )

    for gid, err_msg in failed.items():
        with pipe._db_lock:
            with pipe.resolver.conn:
                pipe.resolver.conn.execute(
                    """
                    UPDATE dossier_jobs
                    SET status = 'failed', attempts = attempts + 1, last_error = ?,
                        model = ?, updated_at = ?
                    WHERE game_id = ?
                    """,
                    (err_msg[:400], model, now, gid),
                )

    with pipe._db_lock:
        with pipe.resolver.conn:
            pipe.resolver.conn.execute(
                """
                UPDATE anthropic_batches
                SET status = 'ingested', succeeded_items = ?, failed_items = ?,
                    est_cost_usd = ?, results_url = ?, updated_at = ?
                WHERE batch_id = ?
                """,
                (acc_cnt + rev_cnt, fail_cnt, round(batch_cost, 6), results_url, utc_now_iso(), bid),
            )

    summary = {
        "batch_id": bid,
        "model": model,
        "accepted": acc_cnt,
        "needs_review": rev_cnt,
        "failed": fail_cnt,
        "batch_cost_usd": round(batch_cost, 4),
    }
    print(
        f"[BATCH {bid}] INGESTED | model={model} | accepted={acc_cnt} review={rev_cnt} failed={fail_cnt} | "
        f"cost=${batch_cost:.4f} | cum_spend=${cumulative_anthropic_spend(pipe.resolver.conn):.4f}",
        flush=True,
    )
    return summary


def poll_and_ingest_open_batches(
    pipe: DossierPipeline,
    client: AnthropicDossierClient,
    poll_interval_sec: int = 30,
    wait_until_done: bool = True,
) -> list[dict[str, Any]]:
    # Reconcile any 'submitting' intent rows left behind by a prior crash between POST and DB commit!
    sub_rows = pipe.resolver.conn.execute(
        "SELECT batch_id, total_items, created_at FROM anthropic_batches WHERE status = 'submitting'"
    ).fetchall()
    if sub_rows:
        tracked = {
            r[0]
            for r in pipe.resolver.conn.execute(
                "SELECT batch_id FROM anthropic_batches WHERE status != 'submitting'"
            ).fetchall()
        }
        intents = [
            {"intent_id": r["batch_id"], "n_reqs": r["total_items"], "created_at": r["created_at"]}
            for r in sub_rows
        ]
        def _list_remote() -> list[dict[str, Any]]:
            res = client._request_json("GET", "messages/batches?limit=50", count_against_quota=False)
            return list((res or {}).get("data") or [])
        with pipe.resolver.conn:
            reconcile_submitting_intents(
                intents,
                list_remote_batches=_list_remote,
                tracked_batch_ids=tracked,
                adopt_intent=lambda iid, rid: pipe.resolver.conn.execute(
                    "UPDATE anthropic_batches SET batch_id = ?, status = 'in_progress', updated_at = ? WHERE batch_id = ?",
                    (rid, utc_now_iso(), iid),
                ),
                abandon_intent=lambda iid: pipe.resolver.conn.execute(
                    "UPDATE anthropic_batches SET status = 'failed', updated_at = ? WHERE batch_id = ?",
                    (utc_now_iso(), iid),
                ),
            )

    ingested: list[dict[str, Any]] = []
    while True:
        open_rows = pipe.resolver.conn.execute(
            "SELECT * FROM anthropic_batches WHERE status IN ('in_progress', 'ended') ORDER BY created_at ASC"
        ).fetchall()
        if not open_rows:
            break
        any_still_running = False
        for brow in open_rows:
            bid = brow["batch_id"]
            st_obj = client.poll_batch(bid)
            proc_status = st_obj.get("processing_status", "in_progress")
            rc = st_obj.get("request_counts") or {}
            rurl = st_obj.get("results_url")
            print(
                f"[POLL {bid}] tier={brow['tier']} model={brow['model']} status={proc_status} "
                f"counts={rc}",
                flush=True,
            )
            if proc_status == "ended" and rurl:
                ingested.append(ingest_completed_batch(pipe, client, brow, rurl))
            elif proc_status == "ended" and not rurl:
                with pipe.resolver.conn:
                    pipe.resolver.conn.execute(
                        "UPDATE anthropic_batches SET status = 'failed', updated_at = ? WHERE batch_id = ?",
                        (utc_now_iso(), bid),
                    )
            else:
                any_still_running = True
        if not any_still_running or not wait_until_done:
            break
        time.sleep(poll_interval_sec)
    return ingested


def prepare_prompts_for_chunk(
    pipe: DossierPipeline,
    game_ids: list[str],
    prep_workers: int = 6,
) -> tuple[list[tuple[str, str]], dict[str, str]]:
    """Pre-retrieve multi-source + X evidence in parallel and build v2.1 prompts."""
    items_out: list[tuple[str, str]] = []
    id_map: dict[str, str] = {}

    def _build_one(idx_gid: tuple[int, str]) -> tuple[str, str, str] | None:
        idx, gid = idx_gid
        with pipe._db_lock:
            jrow = pipe.resolver.conn.execute(
                """
                SELECT r.game_id, r.work_id, r.platform_id, r.title, r.release_year, r.region
                FROM catalog_releases r WHERE r.game_id = ?
                """,
                (gid,),
            ).fetchone()
            if not jrow:
                return None
            jdict = dict(jrow)
            local_neighbors = pipe.resolver.get_local_neighborhood(gid, limit=10)
        ev = pipe.evidence.get_evidence(gid)
        prompt = build_dossier_prompt(
            {
                "title": jdict["title"],
                "platform": jdict["platform_id"],
                "platform_display": PLAT_DISPLAY.get(jdict["platform_id"], jdict["platform_id"]),
                "release_year": jdict["release_year"],
                "region": jdict["region"],
            },
            ev,
            local_neighbors=local_neighbors,
        )
        # Ensure custom_id is strictly <= 64 chars [A-Za-z0-9_-] and collision-free
        cid = f"g{idx:04d}_{re.sub(r'[^A-Za-z0-9_-]', '_', gid)}"[:64]
        return cid, gid, prompt

    t0 = time.monotonic()
    with ThreadPoolExecutor(max_workers=prep_workers) as ex:
        for res in ex.map(_build_one, enumerate(game_ids)):
            if res is None:
                continue
            cid, gid, prompt = res
            id_map[cid] = gid
            items_out.append((cid, prompt))
    print(f"  Prepared {len(items_out)} evidence-enriched prompts in {time.monotonic()-t0:.1f}s", flush=True)
    return items_out, id_map


def main(argv: list[str] | None = None) -> int:
    repo = Path(__file__).resolve().parents[2]
    ap = argparse.ArgumentParser(prog="python3 -m tools.dossier_pipeline.anthropic_batch_runner")
    ap.add_argument("--data-dir", default=str(repo / "curator-data"))
    ap.add_argument("--tier-dir", default=str(repo / "cache" / "tier_plan"))
    ap.add_argument("--work-dir", default=str(repo / "cache" / "dossier_pipeline_prod"))
    ap.add_argument("--key-file", default=None, help="Optional KEY=VALUE file containing ANTHROPIC_API_KEY=...")
    ap.add_argument("--tier", default="all", choices=["all", "sonnet", "haiku", "poll-only"])
    ap.add_argument("--sonnet-model", default="claude-sonnet-5-5")
    ap.add_argument("--haiku-model", default="claude-haiku-5-5")
    ap.add_argument("--sonnet-chunk", type=int, default=200, help="Games per Sonnet batch chunk")
    ap.add_argument("--haiku-chunk", type=int, default=400, help="Games per Haiku batch chunk")
    ap.add_argument("--max-usd", type=float, default=85.0, help="Cumulative USD spend cap across all batches")
    ap.add_argument("--poll-interval", type=int, default=30, help="Seconds between Anthropic batch status polls")
    ap.add_argument("--prep-workers", type=int, default=6, help="Parallel threads for free Wikipedia/Wikidata/X evidence prep")
    ap.add_argument("--wait-for-x-wave", default=None, help="Optional path to X SQLite DB; wait until >= N games processed before starting")
    ap.add_argument("--wait-for-x-count", type=int, default=0)
    ap.add_argument("--reprocess-game-id", default=None, help="Instantly reprocess a single game_id online")
    ap.add_argument("--reprocess-model", default=None, help="Model override for --reprocess-game-id")
    ap.add_argument("--retry-failed", action="store_true", help="Retry previously failed games in batch mode")
    args = ap.parse_args(argv)

    api_key = load_provider_api_key("anthropic", key_file=args.key_file, repo_root=repo)
    if not api_key:
        print("ERROR: Anthropic API key not found in ANTHROPIC_API_KEY or --key-file.", file=sys.stderr, flush=True)
        return 2

    work_dir = Path(args.work_dir)
    work_dir.mkdir(parents=True, exist_ok=True)
    db_path = work_dir / "dossier_pipeline.sqlite3"
    tdir = Path(args.tier_dir)

    client = AnthropicDossierClient(
        api_key=api_key,
        quota_guard=QuotaGuard(QuotaConfig(max_rpm=50, max_tpm=1_000_000, max_rpd=10_000, max_usd=args.max_usd, timeout_sec=120.0)),
    )

    with DossierPipeline(db_path, work_dir, args.data_dir, client=client, live_wiki_fetch=True) as pipe:
        pipe.sync_inventory()
        ensure_batch_table(pipe.resolver.conn)

        # Single-game instant online reprocess
        if args.reprocess_game_id:
            t1_ids = {x["id"] for x in json.loads((tdir / "top_1000_sonnet.json").read_text("utf-8"))}
            model = args.reprocess_model or (args.sonnet_model if args.reprocess_game_id in t1_ids else args.haiku_model)
            rep = pipe.run(
                mode="reprocess",
                model=model,
                game_id=args.reprocess_game_id,
                force_reprocess=True,
                concurrency=1,
                progress_printer=lambda s: print(s, flush=True),
            )
            print(json.dumps(vars(rep), ensure_ascii=False, indent=2), flush=True)
            return 0

        # Always finish polling/ingesting any already-submitted batches first (zero double billing!)
        poll_and_ingest_open_batches(pipe, client, poll_interval_sec=args.poll_interval, wait_until_done=True)
        if args.tier == "poll-only":
            return 0

        # Optional: wait cleanly for X harvester to reach target count before preparing evidence
        if args.wait_for_x_wave and args.wait_for_x_count > 0:
            xdb = Path(args.wait_for_x_wave)
            while True:
                cnt = 0
                if xdb.is_file():
                    try:
                        xc = sqlite3.connect(str(xdb))
                        cnt = int(xc.execute("SELECT COUNT(*) FROM x_jobs WHERE status IN ('done','empty')").fetchone()[0])
                        xc.close()
                    except Exception:
                        pass
                if cnt >= args.wait_for_x_count:
                    print(f"[WAIT-X] Reached {cnt}/{args.wait_for_x_count} X games — proceeding to Anthropic Batch!", flush=True)
                    break
                print(f"[WAIT-X] X progress {cnt}/{args.wait_for_x_count} — waiting 30s before submitting Batch...", flush=True)
                time.sleep(30)

        t1 = [x["id"] for x in json.loads((tdir / "top_1000_sonnet.json").read_text("utf-8"))]
        t2 = [x["id"] for x in json.loads((tdir / "tier2_x_haiku.json").read_text("utf-8"))]
        t3 = [x["id"] for x in json.loads((tdir / "tier3_haiku_only.json").read_text("utf-8"))]

        plan_tiers: list[tuple[str, str, list[str], int]] = []
        if args.tier in ("all", "sonnet"):
            plan_tiers.append(("sonnet_1000", args.sonnet_model, t1, args.sonnet_chunk))
        if args.tier in ("all", "haiku"):
            # Run Tier 3 (Haiku-only, no X dependency) BEFORE Tier 2 (1,200 X games) so X Wave 1C finishes first!
            plan_tiers.append(("haiku_tier3_3920", args.haiku_model, t3, args.haiku_chunk))
            plan_tiers.append(("haiku_tier2_1200_x", args.haiku_model, t2, args.haiku_chunk))

        for tier_name, model, candidate_ids, chunk_size in plan_tiers:
            # Before starting haiku_tier2_1200_x, wait cleanly if X Wave 1C is still running!
            if tier_name == "haiku_tier2_1200_x" and args.wait_for_x_wave:
                xdb = Path(args.wait_for_x_wave)
                target_t2 = 2200
                while True:
                    cnt = 0
                    if xdb.is_file():
                        try:
                            xc = sqlite3.connect(str(xdb))
                            cnt = int(xc.execute("SELECT COUNT(*) FROM x_jobs WHERE status IN ('done','empty','failed')").fetchone()[0])
                            xc.close()
                        except Exception:
                            pass
                    if cnt >= target_t2:
                        print(f"[WAIT-X-T2] Reached {cnt}/{target_t2} X games — starting haiku_tier2_1200_x with full X posts!", flush=True)
                        break
                    print(f"[WAIT-X-T2] X Wave 1C progress {cnt}/{target_t2} — waiting 45s...", flush=True)
                    time.sleep(45)
            # Filter out already-done / user-edited games (and unless --retry-failed, skip failed too? No, include pending + failed if retry-failed)
            allowed_statuses = ("pending", "failed") if args.retry_failed else ("pending",)
            placeholders = ",".join("?" for _ in allowed_statuses)
            todo_set = {
                r[0]
                for r in pipe.resolver.conn.execute(
                    f"SELECT game_id FROM dossier_jobs WHERE status IN ({placeholders}) AND user_edited = 0",
                    allowed_statuses,
                ).fetchall()
            }
            pending_ids = [gid for gid in candidate_ids if gid in todo_set]
            print(
                f"\n================ ANTHROPIC BATCH TIER [{tier_name}] | model={model} | "
                f"pending={len(pending_ids)}/{len(candidate_ids)} | chunk={chunk_size} ================",
                flush=True,
            )
            if not pending_ids:
                continue

            for c_idx in range(0, len(pending_ids), chunk_size):
                spent = cumulative_anthropic_spend(pipe.resolver.conn)
                if spent >= args.max_usd:
                    print(f"[HALT] Cumulative Anthropic spend ${spent:.2f} >= cap ${args.max_usd:.2f}. Stopping cleanly!", flush=True)
                    return 0

                chunk = pending_ids[c_idx : c_idx + chunk_size]
                chunk_no = (c_idx // chunk_size) + 1
                total_chunks = (len(pending_ids) + chunk_size - 1) // chunk_size
                print(
                    f"\n--- [{tier_name}] Chunk {chunk_no}/{total_chunks} ({len(chunk)} games) | cum_spend=${spent:.2f}/${args.max_usd:.2f} ---",
                    flush=True,
                )
                items, id_map = prepare_prompts_for_chunk(pipe, chunk, prep_workers=args.prep_workers)
                if not items:
                    continue

                intent_id = make_intent_id(f"dos_{tier_name}_{chunk_no}")
                now = utc_now_iso()
                est_chunk_usd = round(len(items) * (0.04 if "sonnet" in model else 0.012), 4)

                def _record_intent(iid: str) -> None:
                    with pipe.resolver.conn:
                        pipe.resolver.conn.execute(
                            """
                            INSERT INTO anthropic_batches
                              (batch_id, tier, model, chunk_index, status, total_items, est_cost_usd, custom_id_map_json, created_at, updated_at)
                            VALUES (?, ?, ?, ?, 'submitting', ?, ?, ?, ?, ?)
                            """,
                            (iid, tier_name, model, chunk_no, len(items), est_chunk_usd, json.dumps(id_map), now, now),
                        )

                def _finalize_intent(iid: str, real_bid: str) -> None:
                    with pipe.resolver.conn:
                        pipe.resolver.conn.execute(
                            "UPDATE anthropic_batches SET batch_id = ?, status = 'in_progress', updated_at = ? WHERE batch_id = ?",
                            (real_bid, utc_now_iso(), iid),
                        )

                bid = submit_with_intent(
                    intent_id=intent_id,
                    record_intent=_record_intent,
                    submit_remote=lambda: str((client.submit_batch(model=model, items=items) or {}).get("id") or ""),
                    finalize_intent=_finalize_intent,
                )
                print(f"[SUBMITTED] batch_id={bid} | items={len(items)} | model={model} | est=${est_chunk_usd:.2f}", flush=True)

                # Wait for this chunk to complete & ingest so progress streams steadily and budget cap is checked per chunk!
                poll_and_ingest_open_batches(pipe, client, poll_interval_sec=args.poll_interval, wait_until_done=True)

        # Final summary
        st = pipe.get_status_summary()
        print("\n================ ANTHROPIC BATCH RUN COMPLETE ================", flush=True)
        print(json.dumps(st, ensure_ascii=False, indent=2), flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
