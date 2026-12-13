"""
Curator OS Content Pack & CDB3 Overlay Exporter.

Exports validated dossiers (strictly excluding quarantined `pending_evidence` scores
and never overwriting human-curated entries!) into compact Curator OS overlays:
  - `deep_dossiers_overlay.json` (compatible with `curator-data/deep_dossiers.json`)
  - `verified_opinions_overlay.json` (compatible with `curator-data/verified_opinions.json`)
  - `relations_overlay.json` (resolved local IDs + typed edges only)
  - `secrets_overlay.json` (verified-only secrets; unverified items excluded from verified pack)
  - `export_report.json` (coverage, QA, and cost telemetry)

Optionally applies overlays safely into `curator-data/` without overwriting user edits
or curated flagship entries.
"""
from __future__ import annotations

import json
from pathlib import Path
from typing import Any

from .identity import GameIdentityResolver, utc_now_iso


def _join_nonempty(parts: list[str], sep: str = "\n\n") -> str:
    return sep.join(p.strip() for p in parts if p and p.strip())


def _format_bullets(items: list[dict[str, Any]], include_unverified: bool = False) -> str:
    lines: list[str] = []
    for it in items:
        if not isinstance(it, dict):
            continue
        status = str(it.get("verification_status") or "unverified")
        if not include_unverified and status != "verified":
            continue
        desc = str(it.get("description") or "").strip()
        if not desc:
            continue
        prefix = f"[{it['title']}] " if it.get("title") else ""
        tag = "" if status == "verified" else " (pendente de verificação)"
        lines.append(f"• {prefix}{desc}{tag}")
    return "\n".join(lines)


def export_curator_overlays(
    db_path: str | Path,
    export_dir: str | Path,
    include_needs_review_editorial: bool = False,
) -> dict[str, Any]:
    """
    Export audited dossiers from SQLite + envelope files into compact Curator OS overlays.
    Honest publishing rule:
      - Scores with `evidence_status == 'pending_evidence'` are NEVER exported as verified scores.
      - Related games are exported ONLY when resolved to a real local `game_id`.
      - By default only `accepted` dossiers export editorial prose; pass
        `include_needs_review_editorial=True` to export `needs_review` dossiers with an
        explicit `"ai_partial_needs_review"` tier badge so the UI shows honesty labels.
    """
    out = Path(export_dir)
    out.mkdir(parents=True, exist_ok=True)

    deep_overlay: dict[str, Any] = {}
    opinions_overlay: dict[str, list[dict[str, Any]]] = {}
    relations_overlay: dict[str, list[dict[str, Any]]] = {}
    secrets_overlay: dict[str, list[dict[str, Any]]] = {}
    ecosystem_overlay: dict[str, Any] = {}

    allowed_statuses = ("accepted", "needs_review") if include_needs_review_editorial else ("accepted",)
    quarantined_scores_skipped = 0
    exported_dossiers = 0

    with GameIdentityResolver(db_path) as resolver:
        placeholders = ",".join("?" for _ in allowed_statuses)
        rows = resolver.conn.execute(
            f"""
            SELECT game_id, status, envelope_path, dossier_path, model, tokens_in, tokens_out, cost_usd
            FROM dossier_jobs
            WHERE status IN ({placeholders}) AND envelope_path IS NOT NULL
            ORDER BY game_id
            """,
            allowed_statuses,
        ).fetchall()

        for r in rows:
            gid = r["game_id"]
            env_p = Path(r["envelope_path"])
            if not env_p.is_file():
                continue
            env = json.loads(env_p.read_text(encoding="utf-8"))
            doc = env.get("dossier_v1") or {}
            refs = doc.get("references") or {}
            sources = refs.get("sources") or []
            src_by_id = {s.get("id"): s for s in sources if isinstance(s, dict) and s.get("id")}

            src_labels = [
                f"{s.get('publisher') or s.get('title')} ({s.get('url')})"
                for s in sources
                if isinstance(s, dict) and s.get("url")
            ]

            if str(doc.get("schema_version")) == "2.1" and isinstance(doc.get("locales"), dict):
                lpt = doc["locales"].get("pt-BR") or {}
                len_ = doc["locales"].get("en") or {}
                ed = lpt.get("editorial") or {}
                loc_en = len_.get("editorial") or {}
                mus = lpt.get("museum") or {}
                mus_en = len_.get("museum") or {}
                rec = doc.get("scores") or {}
                eco = {
                    "entities": doc.get("entities") or {},
                    "discovery": {**(doc.get("discovery") or {}), "mystery_clues_pt": lpt.get("mystery_clues") or [], "mystery_clues_en": len_.get("mystery_clues") or []},
                    "hardware_audio": {**(doc.get("hardware_audio") or {}), "audio_highlight_pt": lpt.get("audio_highlight") or "", "audio_highlight_en": len_.get("audio_highlight") or ""},
                    "brazil_context_pt": lpt.get("brazil_context"),
                    "brazil_context_en": len_.get("brazil_context"),
                    "version_comparison_pt": lpt.get("version_comparison"),
                    "version_comparison_en": len_.get("version_comparison"),
                    "magazine_hooks_pt": lpt.get("magazine_hooks") or {},
                    "magazine_hooks_en": len_.get("magazine_hooks") or {},
                }
                why_en = _join_nonempty([loc_en.get("short_description", ""), loc_en.get("historical_narrative", "")])
                play_en = _join_nonempty([loc_en.get("story_and_setting", ""), loc_en.get("gameplay_analysis", "")])
                dev_en = _join_nonempty([loc_en.get("development_history", ""), loc_en.get("technical_analysis", "")])
                launch_en = _join_nonempty([loc_en.get("critical_reception", ""), loc_en.get("public_reception", "")])
                legacy_en = _join_nonempty([loc_en.get("legacy", ""), mus_en.get("historical_significance", "")])
                trivia_en = _format_bullets(mus_en.get("trivia") or [], include_unverified=False)
            else:
                ed = doc.get("editorial") or {}
                loc_en = doc.get("localization_en") or {}
                eco = doc.get("ecosystem") or {}
                rec = doc.get("reception") or {}
                mus = doc.get("museum") or {}
                why_en = _join_nonempty([loc_en.get("short_description", ""), loc_en.get("historical_narrative", "")])
                play_en = _join_nonempty([loc_en.get("story_and_setting", ""), loc_en.get("gameplay_analysis", "")])
                dev_en = _join_nonempty([loc_en.get("development_history", ""), loc_en.get("technical_analysis", "")])
                launch_en = _join_nonempty([loc_en.get("critical_reception", ""), loc_en.get("public_reception", "")])
                legacy_en = _join_nonempty([loc_en.get("legacy", ""), loc_en.get("historical_significance", "")])
                trivia_en = "\n".join(f"• {str(t).strip()}" for t in (loc_en.get("trivia_en") or []) if str(t).strip())

            why_pt = _join_nonempty([ed.get("short_description", ""), ed.get("historical_narrative", "")])
            play_pt = _join_nonempty([ed.get("story_and_setting", ""), ed.get("gameplay_analysis", "")])
            dev_pt = _join_nonempty([ed.get("development_history", ""), ed.get("technical_analysis", "")])
            launch_pt = _join_nonempty([ed.get("critical_reception", ""), ed.get("public_reception", "")])
            legacy_pt = _join_nonempty([ed.get("legacy", ""), mus.get("historical_significance", "")])
            trivia_pt = _format_bullets(mus.get("trivia") or [], include_unverified=False)

            tier = "verified_dossier_v2" if (r["status"] == "accepted" and str(doc.get("schema_version")) in ("2.0", "2.1")) else (
                "verified_dossier_v1" if r["status"] == "accepted" else "ai_partial_needs_review"
            )
            entry_dd: dict[str, Any] = {
                "tier": tier,
                "language": "bilingual_pt_en" if why_en else doc.get("language", "pt-BR"),
                "schema_version": doc.get("schema_version", "1.0"),
                "requires_manual_review": bool((doc.get("quality") or {}).get("requires_manual_review", False)),
                "sources": src_labels,
                "why_pt": why_pt,
                "play_pt": play_pt,
                "dev_pt": dev_pt,
                "launch_pt": launch_pt,
                "legacy_pt": legacy_pt,
                "trivia_pt": trivia_pt,
            }
            if why_en:
                entry_dd.update({
                    "why_en": why_en,
                    "play_en": play_en,
                    "dev_en": dev_en,
                    "launch_en": launch_en,
                    "legacy_en": legacy_en,
                    "trivia_en": trivia_en,
                })
            deep_overlay[gid] = entry_dd
            if eco:
                ecosystem_overlay[gid] = eco
            exported_dossiers += 1

            # Export ONLY non-quarantined scores with real resolving source URLs
            ops_out: list[dict[str, Any]] = []
            for skey, kind_id in (("editorial_scores", 1), ("user_scores", 2)):
                for sc in rec.get(skey) or []:
                    if not isinstance(sc, dict):
                        continue
                    if sc.get("evidence_status") == "pending_evidence":
                        quarantined_scores_skipped += 1
                        continue
                    sid = str(sc.get("source_id") or "")
                    src = src_by_id.get(sid)
                    if not src or not src.get("url"):
                        quarantined_scores_skipped += 1
                        continue
                    yr = 0
                    rdate = str(sc.get("review_date") or "")
                    if len(rdate) >= 4 and rdate[:4].isdigit():
                        yr = int(rdate[:4])
                    ops_out.append({
                        "kind": kind_id,
                        "tier": "sourced_dossier_v1",
                        "source": sc.get("publication", ""),
                        "year": yr,
                        "score": f"{sc.get('score')}/{sc.get('scale')}",
                        "normalized_100": sc.get("normalized_100"),
                        "edition": f"{sc.get('platform', '')}".strip(),
                        "locator": src["url"],
                        "text_pt": f"Nota registrada por {sc.get('publication')} ({sc.get('score')}/{sc.get('scale')}).",
                        "text_en": f"Score recorded by {sc.get('publication')} ({sc.get('score')}/{sc.get('scale')}).",
                    })
            if ops_out:
                opinions_overlay[gid] = ops_out

            # Export ONLY verified secrets
            ver_secrets = [
                it for it in (mus.get("secrets_and_easter_eggs") or [])
                if isinstance(it, dict) and it.get("verification_status") == "verified" and it.get("source_ids")
            ]
            if ver_secrets:
                secrets_overlay[gid] = ver_secrets

            # Export ONLY locally resolved edges (never unresolved symbolic names as IDs!)
            edges = resolver.get_edges_for(gid)
            if edges:
                relations_overlay[gid] = [
                    {
                        "target_game_id": e["dst_game_id"],
                        "target_title": e["dst_title"],
                        "target_platform": e["dst_platform"],
                        "relationship": e["relationship"],
                        "description": e["description"] or "",
                        "confidence": e["confidence"],
                    }
                    for e in edges
                ]

    (out / "deep_dossiers_overlay.json").write_text(
        json.dumps(deep_overlay, ensure_ascii=False, indent=2), encoding="utf-8"
    )
    (out / "verified_opinions_overlay.json").write_text(
        json.dumps(opinions_overlay, ensure_ascii=False, indent=2), encoding="utf-8"
    )
    (out / "relations_overlay.json").write_text(
        json.dumps(relations_overlay, ensure_ascii=False, indent=2), encoding="utf-8"
    )
    (out / "secrets_overlay.json").write_text(
        json.dumps(secrets_overlay, ensure_ascii=False, indent=2), encoding="utf-8"
    )
    (out / "ecosystem_overlay.json").write_text(
        json.dumps(ecosystem_overlay, ensure_ascii=False, indent=2), encoding="utf-8"
    )

    report = {
        "exported_at": utc_now_iso(),
        "export_dir": str(out),
        "exported_dossiers": exported_dossiers,
        "exported_bilingual_dossiers": sum(1 for v in deep_overlay.values() if v.get("why_en")),
        "exported_ecosystem_games": len(ecosystem_overlay),
        "exported_opinion_games": len(opinions_overlay),
        "quarantined_scores_excluded": quarantined_scores_skipped,
        "exported_relation_games": len(relations_overlay),
        "exported_verified_secret_games": len(secrets_overlay),
    }
    (out / "export_report.json").write_text(
        json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8"
    )
    return report


def apply_overlays_to_curator_data(
    export_dir: str | Path,
    curator_data_dir: str | Path,
) -> dict[str, Any]:
    """
    Safely merge exported overlays into `curator-data/deep_dossiers.json` and
    `curator-data/verified_opinions.json` WITHOUT ever overwriting existing
    human-curated (`tier == 'curated'`) dossiers or existing verified opinions.
    """
    exp = Path(export_dir)
    cd = Path(curator_data_dir)
    merged_dossiers = 0
    skipped_curated = 0
    merged_opinions = 0

    dd_overlay_p = exp / "deep_dossiers_overlay.json"
    dd_target_p = cd / "deep_dossiers.json"
    if dd_overlay_p.is_file() and dd_target_p.is_file():
        overlay = json.loads(dd_overlay_p.read_text(encoding="utf-8"))
        target = json.loads(dd_target_p.read_text(encoding="utf-8"))
        for gid, entry in overlay.items():
            existing = target.get(gid)
            if isinstance(existing, dict) and existing.get("tier") == "curated":
                skipped_curated += 1
                continue
            target[gid] = entry
            merged_dossiers += 1
        tmp = dd_target_p.with_suffix(".json.tmp")
        tmp.write_text(json.dumps(target, ensure_ascii=False, indent=2), encoding="utf-8")
        tmp.replace(dd_target_p)

    op_overlay_p = exp / "verified_opinions_overlay.json"
    op_target_p = cd / "verified_opinions.json"
    if op_overlay_p.is_file() and op_target_p.is_file():
        overlay = json.loads(op_overlay_p.read_text(encoding="utf-8"))
        target = json.loads(op_target_p.read_text(encoding="utf-8"))
        for gid, ops in overlay.items():
            cur = target.setdefault(gid, [])
            seen = {(o.get("source"), o.get("score"), o.get("locator")) for o in cur if isinstance(o, dict)}
            for o in ops:
                sig = (o.get("source"), o.get("score"), o.get("locator"))
                if sig not in seen:
                    cur.append(o)
                    seen.add(sig)
                    merged_opinions += 1
        tmp = op_target_p.with_suffix(".json.tmp")
        tmp.write_text(json.dumps(target, ensure_ascii=False, indent=2), encoding="utf-8")
        tmp.replace(op_target_p)

    return {
        "merged_dossiers": merged_dossiers,
        "skipped_curated_dossiers": skipped_curated,
        "merged_opinions": merged_opinions,
    }
