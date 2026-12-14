"""
Operator CLI for Curator OS — Game Dossier Pipeline & Identity Resolver.

Examples:
  python3 -m tools.dossier_pipeline dry-run
  python3 -m tools.dossier_pipeline models
  python3 -m tools.dossier_pipeline validate-only --game-id gb_adventure_island_ii_aliens_in_paradise --input tests/fixtures/adventure_island_ii_gb_gemini_verbatim.json
  python3 -m tools.dossier_pipeline pilot --limit 10 --max-usd 1.00
  python3 -m tools.dossier_pipeline incremental --limit 100 --concurrency 2
  python3 -m tools.dossier_pipeline retry-failed
  python3 -m tools.dossier_pipeline export --include-needs-review
"""
from __future__ import annotations

import argparse
import json
import os
import sys
from pathlib import Path
from typing import Any

from .entities import EntityHarvester
from .exporter import apply_overlays_to_curator_data, export_curator_overlays
from .gemini_client import (
    AnthropicDossierClient,
    GeminiDossierClient,
    OpenAICompatibleDossierClient,
    QuotaConfig,
    QuotaGuard,
    get_api_key,
    load_provider_api_key,
)
from .pipeline import DossierPipeline


def _default_repo_root() -> Path:
    return Path(__file__).resolve().parents[2]


def _build_client(args: argparse.Namespace, repo_root: Path) -> Any:
    provider = getattr(args, "provider", "gemini") or "gemini"
    cfg = QuotaConfig(
        max_rpm=int(getattr(args, "max_rpm", None) or os.environ.get("CURATOR_MAX_RPM") or 15),
        max_tpm=int(getattr(args, "max_tpm", None) or os.environ.get("CURATOR_MAX_TPM") or 250_000),
        max_rpd=int(getattr(args, "max_rpd", None) or os.environ.get("CURATOR_MAX_RPD") or 1000),
        max_usd=float(getattr(args, "max_usd", None) or os.environ.get("CURATOR_MAX_USD") or 10.0),
    )
    if provider == "gemini":
        api_key = get_api_key(repo_root)
        return GeminiDossierClient(api_key=api_key, quota_guard=QuotaGuard(cfg))
    if provider == "anthropic":
        api_key = load_provider_api_key("anthropic", key_file=getattr(args, "key_file", None), repo_root=repo_root)
        return AnthropicDossierClient(api_key=api_key, quota_guard=QuotaGuard(cfg))
    api_key = load_provider_api_key(provider, key_file=getattr(args, "key_file", None), repo_root=repo_root)
    return OpenAICompatibleDossierClient(provider=provider, api_key=api_key, quota_guard=QuotaGuard(cfg))


def main(argv: list[str] | None = None) -> int:
    repo_root = _default_repo_root()
    p = argparse.ArgumentParser(prog="python3 -m tools.dossier_pipeline")
    p.add_argument("--data-dir", default=str(repo_root / "curator-data"), help="Curator data directory")
    p.add_argument("--work-dir", default=str(repo_root / "cache" / "dossier_pipeline_prod"), help="Resumable SQLite & envelope output directory")
    p.add_argument("--provider", default="gemini", choices=["gemini", "anthropic", "openrouter", "xai", "openai"], help="LLM API provider")
    p.add_argument("--key-file", default=None, help="Optional local key file path (plain or .rtf)")

    sub = p.add_subparsers(dest="cmd", required=True)

    # dry-run
    sp_dry = sub.add_parser("dry-run", help="Inventory catalog, fingerprint works/releases, estimate tokens/USD (0 paid calls)")
    sp_dry.add_argument("--model-tier", default="flash", choices=["flash", "flash-lite", "pro"])
    sp_dry.add_argument("--sample-size", type=int, default=100)
    sp_dry.add_argument("--batch", action="store_true")

    # models
    sub.add_parser("models", help="List available Gemini models for GEMINI_API_KEY")

    # validate-only
    sp_val = sub.add_parser("validate-only", help="Repair, validate, audit, and resolve related games for an existing raw JSON dossier (0 API calls)")
    sp_val.add_argument("--game-id", required=True)
    sp_val.add_argument("--input", required=True, help="Path to raw JSON dossier or fixture with raw_model_output")

    # pilot / incremental / full / retry-failed / reprocess
    for name, hlp in (
        ("pilot", "Run diverse pilot (10 or 100 games, including Adventure Island II GB)"),
        ("incremental", "Process pending/failed games without touching verified/user-edited records"),
        ("full", "Run across full catalog (requires --confirm-full)"),
        ("retry-failed", "Idempotently retry previously failed jobs"),
        ("reprocess", "Reprocess a specific --game-id"),
    ):
        sp = sub.add_parser(name, help=hlp)
        sp.add_argument("--model", default=None, help="Explicit Gemini model ID (auto-discovered if omitted)")
        sp.add_argument("--limit", type=int, default=10 if name == "pilot" else None)
        sp.add_argument("--concurrency", type=int, default=int(os.environ.get("CURATOR_CONCURRENCY") or 2))
        sp.add_argument("--max-rpm", type=int, default=None)
        sp.add_argument("--max-tpm", type=int, default=None)
        sp.add_argument("--max-rpd", type=int, default=None)
        sp.add_argument("--max-usd", type=float, default=None)
        sp.add_argument("--grounding", action="store_true", help="Enable Google Search grounding if supported by model")
        sp.add_argument("--no-live-wiki", action="store_true", help="Disable free pre-generation Wikipedia EN/PT evidence retrieval")
        sp.add_argument("--exclude-from-db", default=None, help="Exclude game_ids already attempted in another pipeline SQLite DB")
        if name == "full":
            sp.add_argument("--confirm-full", action="store_true", help="Required explicit operator confirmation for full catalog run")
        if name == "reprocess":
            sp.add_argument("--game-id", required=True)
            sp.add_argument("--force", action="store_true", default=True)

    # status
    sub.add_parser("status", help="Inspect SQLite job counts, costs, and identity graph statistics")

    # harvest-entities
    sp_ent = sub.add_parser("harvest-entities", help="Harvest unique Studios/Publishers via Wikidata + Wikimedia Commons (logos, founding dates, licenses)")
    sp_ent.add_argument("--limit", type=int, default=30)

    # export
    sp_exp = sub.add_parser("export", help="Export validated dossiers to Curator OS CDB3-compatible overlays")
    sp_exp.add_argument("--export-dir", default=None)
    sp_exp.add_argument("--include-needs-review", action="store_true")
    sp_exp.add_argument("--apply-to-curator-data", action="store_true", help="Safely merge overlays into curator-data/ (never overwrites curated dossiers)")

    args = p.parse_args(argv)
    work_dir = Path(args.work_dir)
    work_dir.mkdir(parents=True, exist_ok=True)
    db_path = work_dir / "dossier_pipeline.sqlite3"

    if args.cmd == "models":
        client = _build_client(args, repo_root)
        models = client.list_available_models()
        print(json.dumps({"available_models": models}, ensure_ascii=False, indent=2))
        return 0

    if args.cmd == "dry-run":
        with DossierPipeline(db_path, work_dir, args.data_dir) as pipe:
            out = pipe.dry_run(model_hint=args.model_tier, sample_size=args.sample_size, batch_mode=args.batch)
        print(json.dumps(out, ensure_ascii=False, indent=2))
        return 0

    if args.cmd == "status":
        with DossierPipeline(db_path, work_dir, args.data_dir) as pipe:
            pipe.sync_inventory()
            out = pipe.get_status_summary()
        print(json.dumps(out, ensure_ascii=False, indent=2))
        return 0

    if args.cmd == "validate-only":
        raw_loaded = json.loads(Path(args.input).read_text(encoding="utf-8"))
        raw_doc = raw_loaded.get("raw_model_output", raw_loaded) if isinstance(raw_loaded, dict) else raw_loaded
        with DossierPipeline(db_path, work_dir, args.data_dir) as pipe:
            pipe.sync_inventory()
            res = pipe.ingest_raw_output(game_id=args.game_id, raw_model_output=raw_doc)
        summary: dict[str, Any] = {k: v for k, v in res.items() if k != "audit_report"}
        ar = res["audit_report"]
        summary["schema_errors"] = [vars(e) for e in ar.schema_errors]
        summary["schema_warnings"] = [vars(w) for w in ar.schema_warnings]
        summary["repairs"] = ar.repairs
        summary["generic_urls"] = ar.generic_urls
        summary["suspicious_dates"] = ar.suspicious_dates
        summary["evidence_summary"] = ar.evidence_summary
        print(json.dumps(summary, ensure_ascii=False, indent=2))
        return 0

    if args.cmd == "harvest-entities":
        with DossierPipeline(db_path, work_dir, args.data_dir) as pipe:
            pipe.sync_inventory()
        with EntityHarvester(db_path) as eh:
            out = eh.harvest_top_studios_from_catalog(
                limit=args.limit,
                progress_printer=lambda line: print(line, flush=True),
            )
        print("\n--- ENTITY HARVEST SUMMARY ---", flush=True)
        print(json.dumps({k: v for k, v in out.items() if k != "entities"}, ensure_ascii=False, indent=2), flush=True)
        return 0

    if args.cmd == "export":
        exp_dir = Path(args.export_dir) if args.export_dir else (work_dir / "exports")
        rep = export_curator_overlays(db_path, exp_dir, include_needs_review_editorial=args.include_needs_review)
        if args.apply_to_curator_data:
            rep["applied"] = apply_overlays_to_curator_data(exp_dir, args.data_dir)
        print(json.dumps(rep, ensure_ascii=False, indent=2))
        return 0

    # Paid generation modes
    exclude_ids: set[str] = set()
    if getattr(args, "exclude_from_db", None) and Path(args.exclude_from_db).is_file():
        import sqlite3 as _sq
        _c = _sq.connect(args.exclude_from_db)
        exclude_ids = {r[0] for r in _c.execute("SELECT game_id FROM dossier_jobs WHERE attempts > 0").fetchall()}
        _c.close()

    client = _build_client(args, repo_root)
    with DossierPipeline(db_path, work_dir, args.data_dir, client=client, live_wiki_fetch=not bool(args.no_live_wiki)) as pipe:
        rep = pipe.run(
            mode=args.cmd,
            model=args.model,
            limit=args.limit,
            concurrency=args.concurrency,
            game_id=getattr(args, "game_id", None),
            confirm_full=bool(getattr(args, "confirm_full", False)),
            use_google_search_grounding=bool(args.grounding),
            force_reprocess=bool(getattr(args, "force", False)),
            exclude_ids=exclude_ids,
            progress_printer=lambda line: print(line, flush=True),
        )
    print("\n--- RUN SUMMARY ---", flush=True)
    print(json.dumps(vars(rep), ensure_ascii=False, indent=2), flush=True)
    return 0 if not rep.halted_reason else 2


if __name__ == "__main__":
    sys.exit(main())
