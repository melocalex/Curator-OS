#!/usr/bin/env python3
"""
tools/distill_fable_missing_starts.py — Fill ALL missing <START> reactions across
all 6,120 Curator OS games using Claude Fable 5.2 Batch API (50% off + Prompt Caching).

Wave 1 (Priority): ALL ~3,331 games missing PT-BR <START> (~$7.86) -> 100.0% PT-BR coverage!
Wave 2:            ALL ~3,333 games missing EN    <START> (~$7.86) -> 100.0% EN coverage!
Hard USD budget cap: --max-usd 16.00 (safely inside remaining Anthropic credits).
Appends directly into cache/couch_fable_distill/distill.sqlite3 + exports fable_distilled_pairs.jsonl
and immediately rebuilds build/curator_fable_pack.bin + curator-data/curator_fable_pack.bin!
"""
from __future__ import annotations

import argparse
import json
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))

from tools.build_fable_pack import norm_key, parse_prompt_parts  # noqa: E402
from tools.batch_safety import (  # noqa: E402
    make_intent_id,
    reconcile_submitting_intents,
    submit_with_intent,
)
from tools.distill_couch_fable import (  # noqa: E402
    EXPORT_PATH,
    SYSTEM_PROMPT,
    api_request,
    effective_spend_usd,
    ensure_db,
    export_jsonl,
    format_user_batch_prompt,
    ingest_batch_results,
    load_catalog_and_sources,
    load_provider_api_key,
)


def find_missing_start_specs(conn) -> tuple[list[dict], list[dict]]:
    games, _, _ = load_catalog_and_sources()
    rows = conn.execute("SELECT prompt FROM distilled_pairs WHERE cat='START'").fetchall()
    have_pt, have_en = set(), set()
    for (p,) in rows:
        lg, tag, g, _ = parse_prompt_parts(p)
        if tag == "START":
            nk = norm_key(g)
            if lg == "PT":
                have_pt.add(nk)
            elif lg == "EN":
                have_en.add(nk)

    pt_specs, en_specs = [], []
    seen_pt, seen_en = set(), set()
    for g in games:
        title, plat = g["title"], g["plat"]
        nk = norm_key(title)
        if not nk:
            continue
        if nk not in have_pt and nk not in seen_pt:
            seen_pt.add(nk)
            h_pt = g["hook_pt"] or g["play_pt"]
            prompt = f"<PT> {title} | {plat} | <START> | {h_pt} <OUT>" if h_pt else f"<PT> {title} | {plat} | <START> <OUT>"
            pt_specs.append({"pid": f"SPT_{g['id']}", "cat": "START", "lang": "PT", "prompt": prompt, "refs": [title], "variant": 0})
        if nk not in have_en and nk not in seen_en:
            seen_en.add(nk)
            h_en = g["hook_en"] or g["play_en"]
            prompt = f"<EN> {title} | {plat} | <START> | {h_en} <OUT>" if h_en else f"<EN> {title} | {plat} | <START> <OUT>"
            en_specs.append({"pid": f"SEN_{g['id']}", "cat": "START", "lang": "EN", "prompt": prompt, "refs": [title], "variant": 0})
    return pt_specs, en_specs


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--model", default="claude-fable-5-2")
    ap.add_argument("--max-usd", type=float, default=16.0)
    ap.add_argument("--items-per-req", type=int, default=25)
    args = ap.parse_args()

    api_key = load_provider_api_key("anthropic")
    if not api_key:
        print("ERROR: Missing ANTHROPIC_API_KEY", file=sys.stderr)
        return 1

    conn = ensure_db()
    baseline_spend = float(conn.execute("SELECT COALESCE(SUM(cost_usd), 0.0) FROM batches").fetchone()[0])

    def poll_open() -> float:
        sub_rows = conn.execute("SELECT batch_id, n_reqs, created_at FROM batches WHERE status='submitting'").fetchall()
        if sub_rows:
            tracked = {r[0] for r in conn.execute("SELECT batch_id FROM batches WHERE status != 'submitting'").fetchall()}
            intents = [{"intent_id": r["batch_id"], "n_reqs": r["n_reqs"], "created_at": r["created_at"]} for r in sub_rows]
            reconcile_submitting_intents(
                intents,
                list_remote_batches=lambda: (api_request("GET", "/messages/batches?limit=50", api_key) or {}).get("data", []),
                tracked_batch_ids=tracked,
                adopt_intent=lambda iid, rid: conn.execute(
                    "UPDATE batches SET batch_id=?, status='in_progress', updated_at=? WHERE batch_id=?",
                    (rid, time.time(), iid),
                ),
                abandon_intent=lambda iid: conn.execute(
                    "UPDATE batches SET status='failed', updated_at=? WHERE batch_id=?",
                    (time.time(), iid),
                ),
            )
            conn.commit()
        while True:
            open_rows = conn.execute("SELECT * FROM batches WHERE status NOT IN ('ingested', 'failed', 'canceled')").fetchall()
            if not open_rows:
                break
            any_running = False
            for r in open_rows:
                bid = r["batch_id"]
                info = api_request("GET", f"/messages/batches/{bid}", api_key)
                st = info.get("processing_status", "in_progress")
                if st == "ended":
                    with conn:
                        conn.execute(
                            "UPDATE batches SET status='ended', results_url=?, updated_at=? WHERE batch_id=?",
                            (info.get("results_url"), time.time(), bid),
                        )
                    rf = conn.execute("SELECT * FROM batches WHERE batch_id=?", (bid,)).fetchone()
                    added, bcost = ingest_batch_results(conn, rf, api_key)
                    tot_now = float(conn.execute("SELECT COALESCE(SUM(cost_usd), 0.0) FROM batches").fetchone()[0])
                    delta = tot_now - baseline_spend
                    print(f"[INGESTED {bid}] +{added} START pairs | batch=${bcost:.2f} | run_spend=${delta:.2f}/${args.max_usd:.2f}", flush=True)
                else:
                    any_running = True
                    print(f"[POLL {bid}] status={st} counts={info.get('request_counts')}", flush=True)
            if any_running:
                time.sleep(25)
        tot_now = float(conn.execute("SELECT COALESCE(SUM(cost_usd), 0.0) FROM batches").fetchone()[0])
        return tot_now - baseline_spend

    run_spent = poll_open()
    pt_specs, en_specs = find_missing_start_specs(conn)
    print(f"Missing unique START titles: PT={len(pt_specs)}, EN={len(en_specs)} | run_spent=${run_spent:.2f} / cap=${args.max_usd:.2f}", flush=True)

    waves = [("PT_STARTS", pt_specs), ("EN_STARTS", en_specs)]
    wave_num = int(conn.execute("SELECT COALESCE(MAX(wave), 0) FROM batches").fetchone()[0])

    for label, specs in waves:
        if not specs:
            print(f"[{label}] 0 missing — skipping!", flush=True)
            continue
        run_spent = effective_spend_usd(conn) - baseline_spend
        rem_usd = args.max_usd - run_spent
        if rem_usd < 0.50:
            print(f"[{label}] Budget cap reached (run_spent=${run_spent:.2f} >= ${args.max_usd:.2f}) — stopping cleanly!", flush=True)
            break
        # Trim specs if estimated cost ($2.36/1k) would exceed remaining budget
        max_items_budget = int((rem_usd / 2.40) * 1000)
        if len(specs) > max_items_budget:
            print(f"[{label}] Trimming {len(specs)} -> {max_items_budget} items to stay under ${rem_usd:.2f} remaining budget", flush=True)
            specs = specs[:max_items_budget]
        if not specs:
            break

        chunks = [specs[i : i + args.items_per_req] for i in range(0, len(specs), args.items_per_req)]
        wave_num += 1
        req_payload = []
        req_map = {}
        for rj, chunk in enumerate(chunks):
            cid = f"st_w{wave_num:02d}_r{rj:04d}"
            req_map[cid] = chunk
            req_payload.append({
                "custom_id": cid,
                "params": {
                    "model": args.model,
                    "max_tokens": max(3400, len(chunk) * 140),
                    "thinking": {"type": "adaptive"},
                    "output_config": {"effort": "low"},
                    "system": [{"type": "text", "text": SYSTEM_PROMPT, "cache_control": {"type": "ephemeral"}}],
                    "messages": [{"role": "user", "content": format_user_batch_prompt(chunk)}],
                },
            })

        est_wave_usd = round((len(specs) / 1000.0) * 2.40, 4)
        print(f"[SUBMIT {label}] Wave {wave_num}: {len(req_payload)} reqs ({len(specs)} reactions, est=${est_wave_usd:.2f}) to {args.model}...", flush=True)
        intent_id = make_intent_id(f"starts_w{wave_num:02d}")
        now_ts = time.time()

        def _rec_int(iid: str) -> None:
            with conn:
                conn.execute(
                    "INSERT INTO batches (batch_id, model, wave, status, n_reqs, n_items, cost_usd, est_cost_usd, results_url, req_map_json, created_at, updated_at) "
                    "VALUES (?, ?, ?, 'submitting', ?, ?, 0.0, ?, NULL, ?, ?, ?)",
                    (iid, args.model, wave_num, len(req_payload), len(specs), est_wave_usd, json.dumps(req_map), now_ts, now_ts),
                )

        def _fin_int(iid: str, real_bid: str) -> None:
            with conn:
                conn.execute(
                    "UPDATE batches SET batch_id=?, status='in_progress', updated_at=? WHERE batch_id=?",
                    (real_bid, time.time(), iid),
                )

        bid = submit_with_intent(
            intent_id=intent_id,
            record_intent=_rec_int,
            submit_remote=lambda: str(api_request("POST", "/messages/batches", api_key, {"requests": req_payload}, timeout=180)["id"]),
            finalize_intent=_fin_int,
        )
        print(f"[SUBMITTED {label}] batch_id={bid}", flush=True)
        poll_open()

    n_exp = export_jsonl(conn)
    run_spent = float(conn.execute("SELECT COALESCE(SUM(cost_usd), 0.0) FROM batches").fetchone()[0]) - baseline_spend
    print(f"=== START FILL DONE: {n_exp} total Fable 5.2 pairs | run_spend=${run_spent:.2f} | file={EXPORT_PATH} ===", flush=True)
    subprocess.run([sys.executable, str(ROOT / "tools" / "build_fable_pack.py")], check=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
