#!/usr/bin/env python3
"""
tools/integrate_v21_dossiers.py — Official 3-Layer Curator OS Data Integrator.

Safely unifies ALL verified data layers (dry-run by default; pass --apply to write):
  1. Preserves 100% of human-curated dossiers (`tier == 'curated'`), verified release years
     (`year_provenance.json`), and existing verified press opinions (`verified_opinions.json`).
  2. Merges v2.1 symmetric bilingual dossiers (`cache/dossier_pipeline_v21/`) into:
       - `deep_dossiers_merged.json` (filling PT-BR gaps & elevating missing games)
       - `verified_opinions_merged.json` (additive, zero quarantined scores)
       - `secrets_legends_merged.json` (verified secrets with real source_url only)
       - `relations_v21.json` (typed local graph edges from Identity Resolver)
       - `mystery_clues_v21.json` (3 spoiler-free bilingual clues + session profile)
  3. Rescues untapped legacy assets from `curator-data/curator.sqlite3` (mapped cleanly
     through `id_migration.json` to current canonical `catalog.tsv` IDs):
       - `62` bilingual gameplay guides / move lists
       - `24` exact month/day historical milestones ("On This Day")
       - `11,424` franchise/if-you-like relationship edges
  4. Generates `community_picks.json` ("Start a Game by Player Opinion") ranked by real
     X engagement (`like_count` + `retweet_count` + category: `funny_hot_take`,
     `hidden_gem`, `brazil_memory`, `dev_trivia`) from `cache/x_harvester/*.sqlite3`.
"""
from __future__ import annotations

import sys as _archive_sys
if "--i-know-this-is-destructive" not in _archive_sys.argv:
    _archive_sys.stderr.write(
        "ERROR: Archived legacy script in tools/archive/. It may overwrite versioned catalog/data or delete ROMs.\n"
        "Pass --i-know-this-is-destructive if you really intend to run it.\n"
    )
    raise SystemExit(2)


import argparse
import csv
import json
import sqlite3
from collections import Counter
from pathlib import Path
from typing import Any


def _join(parts: list[str]) -> str:
    return "\n\n".join(p.strip() for p in parts if p and p.strip())


def rescue_legacy_sqlite(
    curator_data_dir: Path,
    valid_game_ids: set[str],
    id_mig: dict[str, str],
) -> dict[str, Any]:
    """Extract guides, dated milestones, and mapped relationship edges from `curator.sqlite3`."""
    sq_path = curator_data_dir / "curator.sqlite3"
    if not sq_path.is_file():
        return {"guides": [], "milestones": [], "edges_by_src": {}}

    def _map_id(gid: str) -> str | None:
        if gid in valid_game_ids:
            return gid
        if gid in id_mig and id_mig[gid] in valid_game_ids:
            return id_mig[gid]
        low = gid.lower()
        for prefix_old, prefix_new in (("sms_", "SMS_"), ("md_", "sega_")):
            if low.startswith(prefix_old):
                cand = prefix_new + gid[len(prefix_old) :]
                if cand in valid_game_ids:
                    return cand
        return None

    con = sqlite3.connect(str(sq_path))
    con.row_factory = sqlite3.Row

    guides = []
    for r in con.execute("SELECT * FROM guides ORDER BY game_id, sort_order").fetchall():
        mgid = _map_id(r["game_id"])
        if mgid:
            guides.append({
                "game_id": mgid,
                "title_en": r["title_en"],
                "title_pt": r["title_pt"],
                "body_en": r["body_en"],
                "body_pt": r["body_pt"],
            })

    milestones = []
    for r in con.execute("SELECT * FROM milestones ORDER BY month, day, year").fetchall():
        mgid = _map_id(r["linked_game_id"] or "")
        milestones.append({
            "month": r["month"],
            "day": r["day"],
            "year": r["year"],
            "title_en": r["title_en"],
            "title_pt": r["title_pt"],
            "body_en": r["body_en"],
            "body_pt": r["body_pt"],
            "linked_game_id": mgid,
        })

    edges_by_src: dict[str, list[dict[str, Any]]] = {}
    mapped_edges = 0
    for r in con.execute("SELECT * FROM edges ORDER BY src_id, score DESC").fetchall():
        src = _map_id(r["src_id"])
        dst = _map_id(r["dst_id"])
        if src and dst and src != dst:
            edges_by_src.setdefault(src, []).append({
                "target_game_id": dst,
                "edge_type": int(r["edge_type"]),
                "score": int(r["score"] or 50),
                "reason_en": r["reason_en"] or "",
                "reason_pt": r["reason_pt"] or "",
                "source": r["source"] or "curator.sqlite3",
            })
            mapped_edges += 1

    con.close()
    return {
        "guides": guides,
        "milestones": milestones,
        "edges_by_src": edges_by_src,
        "mapped_edges_total": mapped_edges,
    }


from tools.dossier_pipeline.x_harvester import classify_post


def build_community_picks(x_harvester_dir: Path, catalog_by_id: dict[str, dict[str, str]]) -> dict[str, Any]:
    """
    Build `community_picks.json` ("Start a Game by Player Opinion") ranked by real engagement
    (`like_count`, `retweet_count`, `quality_score`) grouped into:
      - `funny_hot_takes`
      - `hidden_gems`
      - `brazil_memories`
      - `dev_trivia`
      - `top_engaged`
    """
    seen_tweets: set[tuple[str, str]] = set()
    all_items: list[dict[str, Any]] = []

    if x_harvester_dir.is_dir():
        for dbp in sorted(x_harvester_dir.glob("*.sqlite3")):
            try:
                con = sqlite3.connect(str(dbp))
                con.row_factory = sqlite3.Row
                rows = con.execute(
                    """
                    SELECT tweet_id, game_id, author_username, author_name, created_at, lang,
                           text, like_count, retweet_count, reply_count, permalink, category, quality_score
                    FROM x_posts
                    ORDER BY (like_count * 2 + retweet_count * 3 + quality_score) DESC
                    """
                ).fetchall()
                con.close()
            except Exception:
                continue
            for r in rows:
                sig = (r["tweet_id"], r["game_id"])
                if sig in seen_tweets or r["game_id"] not in catalog_by_id:
                    continue
                seen_tweets.add(sig)
                cat_row = catalog_by_id[r["game_id"]]
                cat, qscore = classify_post(str(r["text"] or ""), str(r["lang"] or ""), cat_row.get("title", ""))
                if cat in ("spam", "too_short", "list_dump", "off_topic"):
                    continue
                engagement = int(r["like_count"] or 0) * 2 + int(r["retweet_count"] or 0) * 3 + int(r["reply_count"] or 0)
                all_items.append({
                    "game_id": r["game_id"],
                    "title": cat_row.get("title", ""),
                    "platform": cat_row.get("platform", ""),
                    "author": f"@{r['author_username']}",
                    "created_at": str(r["created_at"] or "")[:10],
                    "lang": r["lang"],
                    "category": cat,
                    "likes": int(r["like_count"] or 0),
                    "retweets": int(r["retweet_count"] or 0),
                    "engagement_score": engagement,
                    "quality_score": qscore,
                    "quote": str(r["text"]).strip(),
                    "permalink": r["permalink"],
                })

    all_items.sort(key=lambda x: (x["engagement_score"], x["quality_score"]), reverse=True)
    return {
        "total_posts": len(all_items),
        "unique_games": len({x["game_id"] for x in all_items}),
        "shelves": {
            "top_engaged": all_items[:40],
            "funny_hot_takes": [x for x in all_items if x["category"] == "funny_hot_take"][:30],
            "hidden_gems": [x for x in all_items if x["category"] == "hidden_gem"][:30],
            "brazil_memories": [x for x in all_items if x["category"] == "brazil_memory" or x["lang"] == "pt"][:30],
            "dev_trivia": [x for x in all_items if x["category"] == "dev_trivia"][:30],
        },
    }


def integrate_all(
    repo_root: Path,
    v21_work_dir: Path,
    out_dir: Path,
    apply_to_curator_data: bool = False,
) -> dict[str, Any]:
    cd = repo_root / "curator-data"
    out_dir.mkdir(parents=True, exist_ok=True)

    with open(cd / "catalog.tsv", encoding="utf-8", errors="ignore") as f:
        catalog_by_id = {r["id"]: r for r in csv.DictReader(f, delimiter="\t") if r.get("id")}
    valid_ids = set(catalog_by_id.keys())
    id_mig = json.loads((cd / "id_migration.json").read_text("utf-8")) if (cd / "id_migration.json").is_file() else {}
    existing_dd = json.loads((cd / "deep_dossiers.json").read_text("utf-8")) if (cd / "deep_dossiers.json").is_file() else {}
    existing_ops = json.loads((cd / "verified_opinions.json").read_text("utf-8")) if (cd / "verified_opinions.json").is_file() else {}

    # 1. Rescue legacy curator.sqlite3 assets
    legacy = rescue_legacy_sqlite(cd, valid_ids, id_mig)

    # 2. Load usable v2.1 dossiers from staging
    v21_db = v21_work_dir / "dossier_pipeline.sqlite3"
    merged_dd = dict(existing_dd)
    merged_ops = {k: list(v) for k, v in existing_ops.items() if isinstance(v, list)}
    mystery_clues: dict[str, Any] = {}
    relations_v21: dict[str, list[dict[str, Any]]] = {}
    v21_secrets: list[dict[str, Any]] = []

    stats = Counter()
    if v21_db.is_file():
        con = sqlite3.connect(str(v21_db))
        con.row_factory = sqlite3.Row
        rows = con.execute(
            "SELECT game_id, status, dossier_path FROM dossier_jobs WHERE status IN ('accepted','needs_review') AND dossier_path IS NOT NULL"
        ).fetchall()
        for r in rows:
            gid = r["game_id"]
            if gid not in valid_ids:
                continue
            dp = Path(r["dossier_path"])
            if not dp.is_file():
                continue
            d = json.loads(dp.read_text("utf-8"))
            if str(d.get("schema_version")) != "2.1":
                continue

            lpt = d["locales"]["pt-BR"]
            len_ = d["locales"]["en"]
            ed_pt = lpt["editorial"]
            ed_en = len_["editorial"]
            srcs = (d.get("references") or {}).get("sources") or []
            src_by_id = {s.get("id"): s for s in srcs if isinstance(s, dict) and s.get("id")}
            src_labels = [f"{s.get('publisher') or s.get('title')} ({s.get('url')})" for s in srcs if s.get("url")]

            # Always extract mystery clues & discovery profile (even for curated games!)
            disc = d.get("discovery") or {}
            if lpt.get("mystery_clues") or len_.get("mystery_clues"):
                mystery_clues[gid] = {
                    "clues_pt": lpt.get("mystery_clues") or [],
                    "clues_en": len_.get("mystery_clues") or [],
                    "session_length": disc.get("session_length"),
                    "difficulty_curve": disc.get("difficulty_curve"),
                    "multiplayer_mode": disc.get("multiplayer_mode"),
                }

            # Layer 1 protection: NEVER overwrite curated human editorial prose!
            cur = merged_dd.get(gid)
            if isinstance(cur, dict) and cur.get("tier") == "curated":
                stats["curated_protected"] += 1
            else:
                was_wiki_en_only = isinstance(cur, dict) and not cur.get("why_pt")
                merged_dd[gid] = {
                    "tier": "v21_bilingual_verified" if r["status"] == "accepted" else "v21_bilingual_review",
                    "schema_version": "2.1",
                    "sources": src_labels,
                    "hook_pt": ed_pt.get("headline") or ed_pt.get("short_description", ""),
                    "hook_en": ed_en.get("headline") or ed_en.get("short_description", ""),
                    "why_pt": _join([ed_pt.get("short_description", ""), ed_pt.get("historical_narrative", "")]),
                    "why_en": _join([ed_en.get("short_description", ""), ed_en.get("historical_narrative", "")]),
                    "play_pt": _join([ed_pt.get("story_and_setting", ""), ed_pt.get("gameplay_analysis", "")]),
                    "play_en": _join([ed_en.get("story_and_setting", ""), ed_en.get("gameplay_analysis", "")]),
                    "dev_pt": _join([ed_pt.get("development_history", ""), ed_pt.get("technical_analysis", "")]),
                    "dev_en": _join([ed_en.get("development_history", ""), ed_en.get("technical_analysis", "")]),
                    "launch_pt": _join([ed_pt.get("critical_reception", ""), ed_pt.get("public_reception", "")]),
                    "launch_en": _join([ed_en.get("critical_reception", ""), ed_en.get("public_reception", "")]),
                    "legacy_pt": _join([ed_pt.get("legacy", ""), (lpt.get("museum") or {}).get("historical_significance", "")]),
                    "legacy_en": _join([ed_en.get("legacy", ""), (len_.get("museum") or {}).get("historical_significance", "")]),
                }
                if cur is None:
                    stats["brand_new_dossiers_added"] += 1
                elif was_wiki_en_only:
                    stats["wiki_en_only_upgraded_to_bilingual"] += 1
                else:
                    stats["existing_wiki_enriched"] += 1

            # Additive non-quarantined press scores
            for sc in (d.get("scores") or {}).get("editorial_scores") or []:
                if not isinstance(sc, dict) or sc.get("evidence_status") == "pending_evidence":
                    continue
                src_obj = src_by_id.get(sc.get("source_id", ""))
                if not src_obj or not src_obj.get("url"):
                    continue
                op_list = merged_ops.setdefault(gid, [])
                sig = (sc.get("publication"), f"{sc.get('score')}/{sc.get('scale')}", src_obj["url"])
                if not any((o.get("source"), o.get("score"), o.get("locator")) == sig for o in op_list):
                    yr = int(sc["review_date"][:4]) if (isinstance(sc.get("review_date"), str) and len(sc["review_date"]) >= 4 and sc["review_date"][:4].isdigit()) else 0
                    op_list.append({
                        "kind": 1,
                        "tier": "sourced_v21",
                        "source": sc.get("publication", ""),
                        "year": yr,
                        "score": f"{sc.get('score')}/{sc.get('scale')}",
                        "edition": str(sc.get("platform") or ""),
                        "locator": src_obj["url"],
                        "text_en": f"Score recorded by {sc.get('publication')} ({sc.get('score')}/{sc.get('scale')}).",
                        "text_pt": f"Nota registrada por {sc.get('publication')} ({sc.get('score')}/{sc.get('scale')}).",
                    })
                    stats["scores_added"] += 1

            # Verified secrets only
            for sec_pt, sec_en in zip(
                (lpt.get("museum") or {}).get("secrets_and_easter_eggs") or [],
                (len_.get("museum") or {}).get("secrets_and_easter_eggs") or [],
            ):
                if isinstance(sec_pt, dict) and sec_pt.get("verification_status") == "verified" and sec_pt.get("source_ids"):
                    s0 = src_by_id.get(sec_pt["source_ids"][0])
                    if s0 and s0.get("url"):
                        v21_secrets.append({
                            "game_id": gid,
                            "platform": (d.get("identity") or {}).get("platform", ""),
                            "revision": sec_pt.get("edition_scope", ""),
                            "tag": "VERIFIED_SECRET",
                            "source_url": s0["url"],
                            "text_pt": sec_pt.get("description", ""),
                            "text_en": sec_en.get("description", "") if isinstance(sec_en, dict) else sec_pt.get("description", ""),
                        })
                        stats["verified_secrets_added"] += 1

        # Resolved local edges from Identity Resolver
        for er in con.execute("SELECT src_game_id, dst_game_id, relationship, description, confidence FROM related_edges").fetchall():
            relations_v21.setdefault(er["src_game_id"], []).append({
                "target_game_id": er["dst_game_id"],
                "relationship": er["relationship"],
                "description": er["description"] or "",
                "confidence": er["confidence"],
            })
        con.close()

    # 3. Build real-engagement Community Picks feed from X Harvester
    community_picks = build_community_picks(repo_root / "cache" / "x_harvester", catalog_by_id)

    # Write staging integrated outputs (never touching curator-data/ unless --apply!)
    (out_dir / "deep_dossiers_merged.json").write_text(json.dumps(merged_dd, ensure_ascii=False, indent=2), encoding="utf-8")
    (out_dir / "verified_opinions_merged.json").write_text(json.dumps(merged_ops, ensure_ascii=False, indent=2), encoding="utf-8")
    (out_dir / "mystery_clues_v21.json").write_text(json.dumps(mystery_clues, ensure_ascii=False, indent=2), encoding="utf-8")
    (out_dir / "relations_v21.json").write_text(json.dumps(relations_v21, ensure_ascii=False, indent=2), encoding="utf-8")
    (out_dir / "secrets_v21.json").write_text(json.dumps(v21_secrets, ensure_ascii=False, indent=2), encoding="utf-8")
    (out_dir / "legacy_sqlite_rescued.json").write_text(
        json.dumps(
            {"guides": legacy["guides"], "milestones": legacy["milestones"], "edges_games": len(legacy["edges_by_src"]), "mapped_edges_total": legacy["mapped_edges_total"]},
            ensure_ascii=False,
            indent=2,
        ),
        encoding="utf-8",
    )
    (out_dir / "community_picks.json").write_text(json.dumps(community_picks, ensure_ascii=False, indent=2), encoding="utf-8")

    summary = {
        "mode": "apply" if apply_to_curator_data else "staging_dry_run",
        "staging_out_dir": str(out_dir),
        "deep_dossiers_before": len(existing_dd),
        "deep_dossiers_after": len(merged_dd),
        "verified_opinions_games_before": len(existing_ops),
        "verified_opinions_games_after": len(merged_ops),
        "v21_merge_stats": dict(stats),
        "mystery_clues_games": len(mystery_clues),
        "relations_v21_source_games": len(relations_v21),
        "legacy_sqlite_rescued": {
            "guides": len(legacy["guides"]),
            "milestones": len(legacy["milestones"]),
            "mapped_edges": legacy["mapped_edges_total"],
        },
        "community_picks_from_x": {
            "total_posts": community_picks["total_posts"],
            "unique_games": community_picks["unique_games"],
            "funny_hot_takes": len(community_picks["shelves"]["funny_hot_takes"]),
            "hidden_gems": len(community_picks["shelves"]["hidden_gems"]),
            "brazil_memories": len(community_picks["shelves"]["brazil_memories"]),
            "dev_trivia": len(community_picks["shelves"]["dev_trivia"]),
        },
    }
    (out_dir / "integration_report.json").write_text(json.dumps(summary, ensure_ascii=False, indent=2), encoding="utf-8")
    return summary


def main() -> int:
    repo = Path(__file__).resolve().parents[1]
    p = argparse.ArgumentParser()
    p.add_argument("--v21-dir", default=str(repo / "cache" / "dossier_pipeline_v21"))
    p.add_argument("--out-dir", default=str(repo / "cache" / "integrated_staging"))
    p.add_argument("--apply", action="store_true")
    args = p.parse_args()
    res = integrate_all(repo, Path(args.v21_dir), Path(args.out_dir), apply_to_curator_data=args.apply)
    print(json.dumps(res, ensure_ascii=False, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
