#!/usr/bin/env python3
"""Shared crash-safe batch submission, orphan recovery, and stable prompt ID helpers.

Used by all 4 paid Anthropic batch runners so a crash between HTTP POST and local DB commit
NEVER causes double billing on resume.
"""
from __future__ import annotations

import datetime as _dt
import hashlib
import time
import uuid
from typing import Any, Callable


def stable_fable_pid(game_id: str, cat: str, lang: str, variant: int = 0) -> str:
    """Deterministic prompt ID derived solely from (game_id, cat, lang, variant) — never list position."""
    key = f"{game_id}|{cat}|{lang}|{int(variant)}".encode("utf-8")
    return "H" + hashlib.sha1(key).hexdigest()[:12]


def make_intent_id(prefix: str = "intent") -> str:
    return f"{prefix}_{int(time.time())}_{uuid.uuid4().hex[:8]}"


def _parse_iso_ts(raw: Any) -> float | None:
    if isinstance(raw, (int, float)):
        return float(raw)
    if not isinstance(raw, str) or not raw.strip():
        return None
    s = raw.strip()
    if s.endswith("Z"):
        s = s[:-1] + "+00:00"
    try:
        return _dt.datetime.fromisoformat(s).timestamp()
    except ValueError:
        return None


def _remote_batch_total_reqs(b: dict[str, Any]) -> int:
    rc = b.get("request_counts") or {}
    if isinstance(rc, dict) and rc:
        return sum(int(rc.get(k) or 0) for k in ("processing", "succeeded", "errored", "canceled", "expired"))
    return int(b.get("n_reqs") or b.get("total_items") or 0)


def find_orphan_batch(
    remote_batches: list[dict[str, Any]],
    *,
    created_after_ts: float,
    expected_reqs: int,
    already_tracked_ids: set[str] | None = None,
    skew_sec: float = 30.0,
) -> str | None:
    """Locate a provider batch created during an interrupted submit so resume adopts it instead of resubmitting."""
    tracked = already_tracked_ids or set()
    best_id: str | None = None
    best_delta = float("inf")
    for b in remote_batches:
        bid = str(b.get("id") or "")
        if not bid or bid in tracked:
            continue
        if b.get("processing_status") in ("canceled", "canceling"):
            continue
        tot = _remote_batch_total_reqs(b)
        if expected_reqs > 0 and tot > 0 and tot != expected_reqs:
            continue
        cts = _parse_iso_ts(b.get("created_at"))
        if cts is not None:
            if cts < created_after_ts - skew_sec:
                continue
            delta = abs(cts - created_after_ts)
        else:
            delta = 0.0
        if delta < best_delta:
            best_delta = delta
            best_id = bid
    return best_id


def submit_with_intent(
    *,
    intent_id: str,
    record_intent: Callable[[str], None],
    submit_remote: Callable[[], str],
    finalize_intent: Callable[[str, str], None],
) -> str:
    """Write-before-submit protocol: persist local intent BEFORE sending HTTP POST."""
    record_intent(intent_id)
    remote_id = submit_remote()
    if not remote_id:
        raise RuntimeError(f"Remote batch submission returned empty batch_id for intent {intent_id}")
    finalize_intent(intent_id, remote_id)
    return remote_id


def reconcile_submitting_intents(
    intents: list[dict[str, Any]],
    *,
    list_remote_batches: Callable[[], list[dict[str, Any]]],
    tracked_batch_ids: set[str],
    adopt_intent: Callable[[str, str], None],
    abandon_intent: Callable[[str], None],
) -> dict[str, list[str]]:
    """Recover any local intents stuck in 'submitting' after a crash between POST and DB commit."""
    adopted: list[str] = []
    abandoned: list[str] = []
    if not intents:
        return {"adopted": adopted, "abandoned": abandoned}

    remote = list_remote_batches()
    used = set(tracked_batch_ids)
    for it in intents:
        iid = str(it["intent_id"])
        created_ts = _parse_iso_ts(it.get("created_at")) or 0.0
        n_reqs = int(it.get("n_reqs") or 0)
        match_id = find_orphan_batch(
            remote,
            created_after_ts=created_ts,
            expected_reqs=n_reqs,
            already_tracked_ids=used,
        )
        if match_id:
            adopt_intent(iid, match_id)
            used.add(match_id)
            adopted.append(f"{iid}->{match_id}")
        else:
            abandon_intent(iid)
            abandoned.append(iid)
    return {"adopted": adopted, "abandoned": abandoned}
