"""Phase 3 tests: crash-safe write-before-submit, orphan batch recovery, stable PIDs, spend caps & validator null safety."""
from __future__ import annotations

import json
import sys
import time
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parent.parent
if str(REPO) not in sys.path:
    sys.path.insert(0, str(REPO))

import tools.distill_couch_fable as dcf  # noqa: E402
from tools.batch_safety import stable_fable_pid  # noqa: E402
from tools.dossier_pipeline.validator import audit_and_quarantine_dossier  # noqa: E402


def test_crash_after_submit_recovers_orphan_with_zero_double_billing(tmp_path, monkeypatch):
    db_path = tmp_path / "distill.sqlite3"
    export_path = tmp_path / "out.jsonl"
    monkeypatch.setattr(dcf, "EXPORT_PATH", export_path)

    specs = [
        {
            "pid": stable_fable_pid("snes_chrono_trigger", "START", "PT", 0),
            "game_id": "snes_chrono_trigger",
            "cat": "START",
            "lang": "PT",
            "prompt": "<PT> Chrono Trigger | SNES | <START> | Viagem no tempo <OUT>",
            "refs": ["Chrono Trigger"],
            "variant": 0,
        },
        {
            "pid": stable_fable_pid("snes_super_metroid", "START", "EN", 0),
            "game_id": "snes_super_metroid",
            "cat": "START",
            "lang": "EN",
            "prompt": "<EN> Super Metroid | SNES | <START> | Sci-fi labyrinth <OUT>",
            "refs": ["Super Metroid"],
            "variant": 0,
        },
    ]

    remote_batches: dict[str, dict] = {}
    submit_count = {"post": 0}
    crash_on_first_submit = {"armed": True}

    def fake_api_request(method: str, path: str, api_key: str, payload=None, timeout: int = 120):
        if method == "POST" and path == "/messages/batches":
            submit_count["post"] += 1
            bid = f"msgbatch_fake_{submit_count['post']}"
            remote_batches[bid] = {
                "id": bid,
                "processing_status": "ended",
                "created_at": time.time(),
                "request_counts": {"succeeded": len(payload["requests"]), "processing": 0},
                "results_url": f"https://mock.local/results/{bid}",
                "requests": payload["requests"],
            }
            if crash_on_first_submit["armed"]:
                crash_on_first_submit["armed"] = False
                # Simulate abrupt crash RIGHT AFTER remote POST succeeded, before local DB commit!
                raise SystemExit("SIMULATED_CRASH_AFTER_POST")
            return {"id": bid}

        if method == "GET" and path.startswith("/messages/batches?"):
            return {"data": list(remote_batches.values())}

        if method == "GET" and path.startswith("/messages/batches/"):
            bid = path.rsplit("/", 1)[-1]
            return remote_batches[bid]

        if method == "GET" and path.startswith("https://mock.local/results/"):
            bid = path.rsplit("/", 1)[-1]
            lines = []
            for req in remote_batches[bid]["requests"]:
                cid = req["custom_id"]
                body_lines = [
                    "1|Chrono Trigger no SNES e viagem no tempo braba demais, segura o controle!",
                    "2|Super Metroid on SNES is pure sci-fi atmosphere, let's dive into Zebes!",
                ]
                lines.append(
                    json.dumps(
                        {
                            "custom_id": cid,
                            "result": {
                                "type": "succeeded",
                                "message": {
                                    "content": [{"type": "text", "text": "\n".join(body_lines)}],
                                    "usage": {"input_tokens": 200, "output_tokens": 80},
                                },
                            },
                        }
                    )
                )
            return "\n".join(lines) + "\n"
        raise AssertionError(f"Unexpected mock API call: {method} {path}")

    monkeypatch.setattr(dcf, "api_request", fake_api_request)

    # Run 1: crashes right after remote POST succeeds
    conn1 = dcf.ensure_db(db_path)
    with pytest.raises(SystemExit, match="SIMULATED_CRASH_AFTER_POST"):
        dcf.run_batch("claude-fable-5-2", "sk-test", 10.0, 25, 10, conn=conn1, specs=specs, poll_sleep_sec=0)
    assert submit_count["post"] == 1
    # Intent row MUST already exist on disk in status='submitting'
    st_row = conn1.execute("SELECT status FROM batches").fetchone()
    assert st_row["status"] == "submitting"
    conn1.close()

    # Run 2: resumes -> MUST adopt orphan batch and NEVER call POST again!
    conn2 = dcf.ensure_db(db_path)
    rc = dcf.run_batch("claude-fable-5-2", "sk-test", 10.0, 25, 10, conn=conn2, specs=specs, poll_sleep_sec=0)
    assert rc == 0
    assert submit_count["post"] == 1, "Double-submission detected on resume!"
    pairs = conn2.execute("SELECT pid, response FROM distilled_pairs").fetchall()
    assert len(pairs) == 2
    conn2.close()


def test_legacy_pid_migration_prevents_resubmission(tmp_path):
    conn = dcf.ensure_db(tmp_path / "mig.sqlite3")
    prompt = "<PT> Top Gear | SNES | <START> | Corrida classica <OUT>"
    new_pid = stable_fable_pid("snes_top_gear", "START", "PT", 0)
    with conn:
        conn.execute(
            "INSERT INTO distilled_pairs (pid, cat, lang, prompt, response, model, batch_id) VALUES (?, 'START', 'PT', ?, 'Top Gear no talo!', 'claude-fable-5-2', 'b1')",
            ("P000042", prompt),
        )
    migrated = dcf.migrate_legacy_pids(conn, [{"pid": new_pid, "prompt": prompt}])
    assert migrated == 1
    row = conn.execute("SELECT pid FROM distilled_pairs WHERE prompt=?", (prompt,)).fetchone()
    assert row["pid"] == new_pid
    conn.close()


def test_effective_spend_counts_inflight_estimates(tmp_path):
    conn = dcf.ensure_db(tmp_path / "spend.sqlite3")
    with conn:
        conn.execute(
            "INSERT INTO batches (batch_id, model, wave, status, n_reqs, n_items, cost_usd, est_cost_usd, req_map_json, created_at, updated_at) "
            "VALUES ('b_done', 'claude-fable-5-2', 1, 'ingested', 10, 250, 2.50, 2.50, '{}', 1.0, 1.0)"
        )
        conn.execute(
            "INSERT INTO batches (batch_id, model, wave, status, n_reqs, n_items, cost_usd, est_cost_usd, req_map_json, created_at, updated_at) "
            "VALUES ('b_live', 'claude-fable-5-2', 2, 'in_progress', 10, 250, 0.0, 3.00, '{}', 2.0, 2.0)"
        )
    assert dcf.effective_spend_usd(conn) == pytest.approx(5.50, rel=1e-4)
    conn.close()


def test_validator_survives_null_description_and_non_numeric_score():
    raw_doc = {
        "schema_version": "2.1",
        "identity": {"game_id": "snes_test", "canonical_title": "Test Game", "platform": "snes"},
        "scores": {
            "editorial_scores": [
                {"review_type": "editorial", "score": 8, "scale": 10, "normalized_100": "N/A", "source_id": "s1"}
            ],
            "user_scores": [],
        },
        "references": {"sources": [{"id": "s1", "title": "Review", "url": "https://example.org/test-review"}]},
        "locales": {
            "pt-BR": {
                "editorial": {},
                "development": {"known_creators": [{"name": None, "description": None, "source_ids": []}]},
                "reception": {},
                "museum": {"verified_facts": [{"title": None, "description": None, "source_ids": []}]},
            },
            "en": {
                "editorial": {},
                "development": {"known_creators": []},
                "reception": {},
                "museum": {"verified_facts": []},
            },
        },
    }
    # Must NEVER raise TypeError or ValueError!
    doc, report = audit_and_quarantine_dossier(raw_doc)
    assert isinstance(doc, dict)
    assert report is not None
