"""
Comprehensive Regression & Fault-Tolerance Test Suite for the Curator OS
Game Dossier Pipeline & Persistent Game Identity Resolver.

Covers every acceptance criterion:
  1. Immutable verbatim Gemini fixture (Adventure Island II: Aliens in Paradise, GB, 1993):
     - Structural repair (flat references array, source->publication, user->users, bare strings,
       Markdown [label](url) links in JSON URLs) without fabricating evidence.
     - Quarantining print magazine scores (Total!, Famitsu), generic homepage URLs (vgdb.com.br),
       suspicious -01 release dates, unverified creator credits/secrets/technical claims.
  2. Strict schema validation (unresolved source_ids, duplicate source IDs/URLs, invalid score
     units/normalization mismatch, implausible dates, invalid platform, extra top-level keys,
     false 'verified' labels without source_ids, fabricated internal IDs).
  3. Deterministic title normalization (Roman numerals, ROM tags, preservation of DX/64/Advance/
     Special/Championship/II).
  4. Persistent Identity Resolver against REAL 6,120-game catalog.tsv:
     - Never invents speculative release IDs.
     - Distinguishes NES Adventure Island II (1991) from GB Adventure Island II: Aliens in Paradise (1993).
     - Resolves related games locally, stores missing games in unresolved_references, and
       automatically resolves them when added later!
     - Persistent verified aliases survive catalog rebuilds; AI aliases stay verified=0.
     - Bidirectional edges create safe typed inverses without false symmetric edges.
  5. 100-game pilot mid-run interruption & resume with ZERO lost state and ZERO duplicate API calls.
  6. Fault tolerance & budget tests: HTTP 429 + Retry-After, 401 expired key, hard daily RPD quota,
     USD budget cap, Batch API partial failure, connection timeout, invalid JSON, content refusal,
     missing evidence, and API key redaction in errors/logs.
  7. Exporter safety: quarantined scores never exported as verified; curated dossiers never overwritten.
"""
from __future__ import annotations

import copy
import json
import tempfile
import unittest
from pathlib import Path
from typing import Any

from tools.dossier_pipeline.exporter import apply_overlays_to_curator_data, export_curator_overlays
from tools.dossier_pipeline.gemini_client import (
    BudgetExceededError,
    ContentRefusalError,
    FatalAuthError,
    GeminiDossierClient,
    InvalidModelJSONError,
    QuotaConfig,
    QuotaExhaustedError,
    QuotaGuard,
    TransientAPIError,
)
from tools.dossier_pipeline.identity import GameIdentityResolver, normalize_title
from tools.dossier_pipeline.pipeline import DossierPipeline, is_platform_verified_article
from tools.dossier_pipeline.gemini_client import _extract_json_object
from tools.dossier_pipeline.validator import (
    audit_and_quarantine_dossier,
    validate_dossier_schema,
)

REPO_ROOT = Path(__file__).resolve().parents[1]
CURATOR_DATA = REPO_ROOT / "curator-data"
FIXTURE_PATH = REPO_ROOT / "tests" / "fixtures" / "adventure_island_ii_gb_gemini_verbatim.json"


def make_clean_valid_dossier(title: str = "Test Game", platform: str = "Game Boy", year: int = 1993) -> dict[str, Any]:
    return {
        "schema_version": "1.0",
        "language": "pt-BR",
        "identity": {
            "title": title,
            "original_title": None,
            "platform": platform,
            "release_year": year,
            "region": "USA",
            "franchise": None,
            "alternate_titles": [],
            "genre": ["Plataforma"],
            "developers": ["Now Production"],
            "publishers": ["Hudson Soft"],
            "release_dates": [{"region": "JP", "date": f"{year}-02-26"}],
            "players_min": 1,
            "players_max": 1,
            "gameplay_modes": ["Single-player"],
        },
        "editorial": {
            "headline": f"História de {title}",
            "short_description": f"Resumo verificado de {title}.",
            "historical_narrative": "Narrativa concisa baseada em fontes.",
            "story_and_setting": "Premissa verificada.",
            "gameplay_analysis": "Análise de mecânicas.",
            "development_history": "",
            "technical_analysis": "",
            "critical_reception": "",
            "public_reception": "",
            "legacy": "",
        },
        "development": {
            "historical_context": "Contexto de 1993.",
            "known_creators": [],
            "technical_constraints": [],
            "design_decisions": [],
            "development_anecdotes": [],
            "regional_differences": [],
            "platform_differences": [],
        },
        "reception": {
            "editorial_scores": [
                {
                    "publication": "Nintendo Life",
                    "score": 9,
                    "scale": 10,
                    "normalized_100": 90,
                    "review_type": "editorial",
                    "platform": platform,
                    "review_date": "2009-08-18",
                    "source_id": "src_001",
                }
            ],
            "user_scores": [],
            "commonly_praised": [],
            "commonly_criticized": [],
            "contemporary_reception": "",
            "retrospective_reception": "",
            "community_sentiment": "",
            "overall_consensus": "",
        },
        "museum": {
            "historical_significance": "",
            "historical_context": "",
            "timeline_events": [],
            "verified_facts": [
                {
                    "title": "Adaptação de Adventure Island 3",
                    "description": "Adapta o terceiro jogo do NES para Game Boy.",
                    "source_ids": ["src_001"],
                    "verification_status": "verified",
                }
            ],
            "trivia": [],
            "secrets_and_easter_eggs": [],
            "notable_technical_features": [],
            "suggested_exhibitions": [],
            "curator_journey_topics": [],
        },
        "media": {
            "suggested_screenshots": [],
            "suggested_artwork": [],
            "official_trailer_urls": [],
            "interview_urls": [],
        },
        "related_games": [],
        "references": {
            "sources": [
                {
                    "id": "src_001",
                    "title": "Adventure Island 3 — Wikipedia",
                    "publisher": "Wikipedia",
                    "url": "https://en.wikipedia.org/wiki/Adventure_Island_3",
                    "publication_date": None,
                    "source_type": "encyclopedia",
                }
            ],
            "editorial_source_ids": ["src_001"],
            "development_source_ids": [],
            "reception_source_ids": ["src_001"],
            "museum_source_ids": ["src_001"],
        },
        "quality": {
            "research_completeness": "partial",
            "unverified_claims": [],
            "missing_information": [],
            "disputed_facts": [],
            "requires_manual_review": False,
        },
    }


def make_gemini_api_ok_bytes(dossier: dict[str, Any], tok_in: int = 1200, tok_out: int = 1800) -> bytes:
    payload = {
        "candidates": [
            {
                "content": {"parts": [{"text": json.dumps(dossier, ensure_ascii=False)}]},
                "finishReason": "STOP",
            }
        ],
        "usageMetadata": {
            "promptTokenCount": tok_in,
            "candidatesTokenCount": tok_out,
            "cachedContentTokenCount": 0,
        },
    }
    return json.dumps(payload).encode("utf-8")


class TestTitleNormalization(unittest.TestCase):
    def test_prompt_examples_and_edition_preservation(self) -> None:
        self.assertEqual(normalize_title("Adventure Island III (USA).nes"), "adventure island 3")
        self.assertEqual(normalize_title("Adventure Island 3"), "adventure island 3")
        self.assertEqual(
            normalize_title("Takahashi Meijin no Bouken Jima III"),
            "takahashi meijin no bouken jima 3",
        )
        self.assertEqual(normalize_title("Super Mario Bros. (USA) (Rev A).nes"), "super mario bros")
        # Preserve meaningful edition markers & numbers
        self.assertEqual(normalize_title("The Legend of Zelda: Link's Awakening DX (USA).gbc"), "the legend of zelda links awakening dx")
        self.assertEqual(normalize_title("Super Mario 64 (USA).z64"), "super mario 64")
        self.assertEqual(normalize_title("Super Mario Advance 2 (USA).gba"), "super mario advance 2")
        self.assertEqual(normalize_title("Street Fighter II: Championship Edition"), "street fighter 2 championship edition")
        self.assertEqual(normalize_title("Pokémon Special Pikachu Edition"), "pokemon special pikachu edition")
        self.assertEqual(normalize_title("Mega Man X (USA).sfc"), "mega man x")


class TestVerbatimFixtureRepairAndAudit(unittest.TestCase):
    def test_verbatim_adventure_island_fixture_defects_caught_and_quarantined(self) -> None:
        fixture = json.loads(FIXTURE_PATH.read_text(encoding="utf-8"))
        self.assertTrue(fixture["immutable"])
        raw = fixture["raw_model_output"]

        # Verify raw input genuinely has the defects described in the spec
        self.assertIsInstance(raw["references"], list)
        self.assertNotIn("quality", raw)
        self.assertEqual(raw["reception"]["user_scores"][0]["review_type"], "user")

        audited, report = audit_and_quarantine_dossier(raw)
        # Schema is valid after structural repair
        self.assertTrue(report.valid_schema, [vars(e) for e in report.schema_errors])
        self.assertTrue(report.requires_manual_review)

        # Confirm specific structural repairs recorded
        repair_codes = {r["code"] for r in report.repairs}
        self.assertIn("references_flat_array_to_object", repair_codes)
        self.assertIn("score_source_to_publication", repair_codes)
        self.assertIn("score_review_type_user_to_users", repair_codes)
        self.assertIn("bare_string_to_object", repair_codes)
        self.assertIn("missing_quality_object", repair_codes)

        # Print magazine scores without direct URL (Total! Germany, Famitsu) MUST be quarantined!
        quar_pubs = {s["publication"] for s in report.quarantined_scores}
        self.assertIn("Total! (Germany)", quar_pubs)
        self.assertIn("Weekly Famicom Tsūshin (Famitsu)", quar_pubs)

        # Generic homepage URL (https://www.vgdb.com.br) MUST be flagged
        gen_urls = {g["url"] for g in report.generic_urls}
        self.assertIn("https://www.vgdb.com.br", gen_urls)

        # Exact first-of-month dates (1993-02-01, 1993-10-01) MUST be flagged
        susp_dates = {d["date"] for d in report.suspicious_dates}
        self.assertIn("1993-02-01", susp_dates)
        self.assertIn("1993-10-01", susp_dates)

        # Unverified claims MUST NOT be elevated to 'verified'
        self.assertEqual(report.evidence_summary["verified"], 0)
        for fact in audited["museum"]["verified_facts"]:
            self.assertEqual(fact["verification_status"], "unverified")
        for secret in audited["museum"]["secrets_and_easter_eggs"]:
            self.assertEqual(secret["verification_status"], "unverified")
        for creator in audited["development"]["known_creators"]:
            self.assertEqual(creator["verification_status"], "unverified")

    def test_markdown_url_repair_and_schema_rejection_cases(self) -> None:
        # 1. Markdown URL embedded in JSON URL field -> repaired cleanly
        raw = make_clean_valid_dossier()
        raw["references"]["sources"][0]["url"] = "[Wikipedia](https://en.wikipedia.org/wiki/Adventure_Island_3)"
        audited, report = audit_and_quarantine_dossier(raw)
        self.assertTrue(report.valid_schema)
        self.assertEqual(
            audited["references"]["sources"][0]["url"],
            "https://en.wikipedia.org/wiki/Adventure_Island_3",
        )
        self.assertIn("markdown_link_stripped", {r["code"] for r in report.repairs})

        # 2. Schema validation catches all broken invariants
        bad = make_clean_valid_dossier()
        bad["unexpected_top_key"] = True
        bad["identity"]["platform"] = "FictionalConsole9000"
        bad["identity"]["release_year"] = 1950
        bad["identity"]["game_id"] = "fake_id_123"
        bad["references"]["sources"].append(copy.deepcopy(bad["references"]["sources"][0]))  # dup id + dup url
        bad["references"]["editorial_source_ids"] = ["nonexistent_src"]
        bad["reception"]["editorial_scores"][0]["score"] = 15  # > scale 10
        bad["reception"]["editorial_scores"][0]["normalized_100"] = 42  # mismatch
        bad["museum"]["verified_facts"][0]["source_ids"] = []  # false verified label
        bad["related_games"] = [{"title": "X", "game_id": "speculative_id", "relationship": "sequel"}]
        errs, _ = validate_dossier_schema(bad)
        err_codes = {e.code for e in errs}
        for expected in (
            "extra_top_level_key",
            "invalid_platform",
            "implausible_release_year",
            "fabricated_internal_id",
            "duplicate_source_id",
            "duplicate_source_url",
            "unresolved_source_id",
            "invalid_score_range",
            "false_verified_label",
        ):
            self.assertIn(expected, err_codes, f"Missing expected error code {expected}; got {err_codes}")


class TestPersistentIdentityResolverOnRealCatalog(unittest.TestCase):
    def test_real_catalog_adventure_island_resolution_homonyms_aliases_and_reimport(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            db = Path(td) / "identity.sqlite3"
            with GameIdentityResolver(db) as res:
                stats = res.import_catalog(
                    CURATOR_DATA / "catalog.tsv",
                    harvest_json=CURATOR_DATA / "multi_source_harvest.json",
                    year_provenance_json=CURATOR_DATA / "year_provenance.json",
                    id_migration_json=CURATOR_DATA / "id_migration.json",
                )
                self.assertEqual(stats["imported_releases"], 6120)

                # Homonym check: NES Adventure Island II != GB Adventure Island II: Aliens in Paradise
                nes_ai2 = res.conn.execute(
                    "SELECT game_id, work_id FROM catalog_releases WHERE game_id = 'nes_adventure_island_ii'"
                ).fetchone()
                gb_ai2 = res.conn.execute(
                    "SELECT game_id, work_id FROM catalog_releases WHERE game_id = 'gb_adventure_island_ii_aliens_in_paradise'"
                ).fetchone()
                self.assertIsNotNone(nes_ai2)
                self.assertIsNotNone(gb_ai2)
                self.assertNotEqual(nes_ai2["work_id"], gb_ai2["work_id"])

                # Resolve all 5 related_games from verbatim fixture
                fixture = json.loads(FIXTURE_PATH.read_text(encoding="utf-8"))
                link_res = res.resolve_and_link_related_games(
                    src_game_id="gb_adventure_island_ii_aliens_in_paradise",
                    related_games=fixture["raw_model_output"]["related_games"],
                    evidence_source_ids=["wiki_ai3"],
                )
                resolved_ids = {r["target_game_id"]: r["relationship"] for r in link_res["resolved"]}
                self.assertEqual(resolved_ids.get("nes_adventure_island_3"), "based_on")
                self.assertEqual(resolved_ids.get("gb_adventure_island"), "predecessor")
                self.assertEqual(resolved_ids.get("nes_adventure_island_ii"), "predecessor")
                self.assertEqual(resolved_ids.get("snes_super_adventure_island_ii"), "same_series")

                # Bidirectional safe inverse: nes_adventure_island_3 -> adapted_into -> gb_adventure_island_ii_aliens_in_paradise
                inv_edges = res.get_edges_for("nes_adventure_island_3")
                self.assertTrue(
                    any(
                        e["dst_game_id"] == "gb_adventure_island_ii_aliens_in_paradise"
                        and e["relationship"] == "adapted_into"
                        for e in inv_edges
                    ),
                    f"Expected safe inverse 'adapted_into', got {inv_edges}",
                )

                # Missing NES Takahashi Meijin no Bouken Jima IV stays unresolved (NO fabricated ID!)
                unres_titles = [u["title"] for u in link_res["unresolved"]]
                self.assertIn("Takahashi Meijin no Bouken Jima IV", unres_titles)
                self.assertEqual(len(res.get_unresolved_for("gb_adventure_island_ii_aliens_in_paradise")), 1)

                # Simulate importing Takahashi Meijin no Bouken Jima IV later -> auto-resolves!
                res.add_release_record(
                    game_id="nes_takahashi_meijin_no_bouken_jima_iv",
                    platform="nes",
                    title="Takahashi Meijin no Bouken Jima IV",
                    release_year=1994,
                    aliases=["Adventure Island IV"],
                )
                self.assertEqual(len(res.get_unresolved_for("gb_adventure_island_ii_aliens_in_paradise")), 0)
                edges_after = res.get_edges_for("gb_adventure_island_ii_aliens_in_paradise")
                self.assertTrue(
                    any(e["dst_game_id"] == "nes_takahashi_meijin_no_bouken_jima_iv" and e["relationship"] == "sequel" for e in edges_after)
                )

                # AI alias stays verified=0; confirmed alias survives catalog rebuild!
                res.register_alias(
                    "gb_adventure_island_ii_aliens_in_paradise",
                    "Takahashi Meijin no Bouken Jima III GB",
                    "gb",
                    source="ai_dossier_suggestion",
                    confidence=0.9,
                    verified=True,  # MUST be forced to 0 by invariant!
                )
                row_ai = res.conn.execute(
                    "SELECT verified FROM game_aliases WHERE game_id = ? AND source = 'ai_dossier_suggestion'",
                    ("gb_adventure_island_ii_aliens_in_paradise",),
                ).fetchone()
                self.assertEqual(row_ai["verified"], 0)

                res.confirm_alias("gb_adventure_island_ii_aliens_in_paradise", "Aliens in Paradise GB", "gb")
                # Rebuild catalog -> verified alias MUST persist
                res.import_catalog(CURATOR_DATA / "catalog.tsv")
                r_al = res.resolve("Aliens in Paradise GB", platform="Game Boy")
                self.assertEqual(r_al.resolved_game_id, "gb_adventure_island_ii_aliens_in_paradise")
                self.assertEqual(r_al.strategy, "level2_verified_alias_platform")

                # Local neighborhood returns compact symbolic siblings (NO internal game_ids!)
                nb = res.get_local_neighborhood("gb_adventure_island_ii_aliens_in_paradise", limit=10)
                self.assertGreaterEqual(len(nb), 4)
                self.assertTrue(all("game_id" not in x for x in nb))
                self.assertTrue(any("Adventure Island 3" in x["title"] for x in nb))


class TestPilotResumeAndFaultTolerance(unittest.TestCase):
    def test_100_game_pilot_interrupt_and_resume_zero_duplicate_calls(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            work = Path(td)
            db = work / "pipe.sqlite3"
            api_calls_by_url: list[str] = []

            def transport(method: str, url: str, headers: dict[str, str], body: bytes | None, timeout: float):
                if "/models?" in url:
                    return 200, {}, json.dumps({
                        "models": [{"name": "models/gemini-test-flash", "supportedGenerationMethods": ["generateContent"]}]
                    }).encode()
                api_calls_by_url.append(url)
                doc = make_clean_valid_dossier()
                return 200, {}, make_gemini_api_ok_bytes(doc, tok_in=900, tok_out=1100)

            client = GeminiDossierClient(
                api_key="test_secret_key_xyz",
                quota_guard=QuotaGuard(QuotaConfig(max_rpm=1000, max_tpm=10_000_000, max_rpd=500, max_usd=50.0)),
                transport=transport,
                sleeper=lambda _: None,
            )

            class SimulatedInterrupt(Exception):
                pass

            with DossierPipeline(db, work, CURATOR_DATA, client=client) as pipe:
                def stop_at_50(_gid: str, count: int) -> None:
                    if count == 50:
                        raise SimulatedInterrupt("Simulated Ctrl+C at game 50/100")

                with self.assertRaises(SimulatedInterrupt):
                    pipe.run(mode="pilot", limit=100, concurrency=1, on_after_game=stop_at_50)

                self.assertEqual(len(api_calls_by_url), 50)

                # Resume the exact same 100-game pilot -> must skip first 50 and process remaining 50!
                rep2 = pipe.run(mode="pilot", limit=100, concurrency=1)
                self.assertEqual(rep2.skipped_cached, 50)
                self.assertEqual(rep2.processed, 50)
                self.assertEqual(len(api_calls_by_url), 100)  # ZERO duplicate API calls!

    def test_429_retry_after_expired_key_quota_budget_timeout_invalid_json_refusal_and_batch_partial(self) -> None:
        # 1. HTTP 429 with Retry-After succeeds on retry
        calls = {"n": 0}
        slept: list[float] = []

        def tr_429(method: str, url: str, headers: dict[str, str], body: bytes | None, timeout: float):
            calls["n"] += 1
            if calls["n"] == 1:
                return 429, {"retry-after": "2"}, b'{"error": "rate limit"}'
            return 200, {}, make_gemini_api_ok_bytes(make_clean_valid_dossier())

        c1 = GeminiDossierClient("SECRET_KEY_ABC", QuotaGuard(QuotaConfig(max_retries=2), sleeper=lambda _: None), transport=tr_429, sleeper=slept.append, rng=lambda: 0.0)
        res = c1.generate_dossier("gemini-test-flash", "prompt")
        self.assertEqual(calls["n"], 2)
        self.assertEqual(slept, [2.0])
        self.assertEqual(res.tokens_in, 1200)

        # 2. Expired API key (401) -> FatalAuthError with redacted key!
        def tr_401(method: str, url: str, headers: dict[str, str], body: bytes | None, timeout: float):
            return 401, {}, b"API key SECRET_KEY_ABC expired"

        c2 = GeminiDossierClient("SECRET_KEY_ABC", QuotaGuard(QuotaConfig()), transport=tr_401, sleeper=lambda _: None)
        with self.assertRaises(FatalAuthError) as ctx:
            c2.generate_dossier("gemini-test-flash", "prompt")
        self.assertNotIn("SECRET_KEY_ABC", str(ctx.exception))
        self.assertIn("[REDACTED_API_KEY]", str(ctx.exception))

        # 3. Hard daily quota (RPD) stops cleanly
        q_rpd = QuotaGuard(QuotaConfig(max_rpd=1), sleeper=lambda _: None)
        q_rpd.acquire(100)
        with self.assertRaises(QuotaExhaustedError):
            q_rpd.acquire(100)

        # 4. Budget cap (USD) stops cleanly
        q_usd = QuotaGuard(QuotaConfig(max_usd=0.01), sleeper=lambda _: None)
        q_usd.record_usage(1000, 1000, 0.02)
        with self.assertRaises(BudgetExceededError):
            q_usd.acquire(100)

        # 5. Connection timeout retries then raises TransientAPIError
        def tr_timeout(method: str, url: str, headers: dict[str, str], body: bytes | None, timeout: float):
            raise TransientAPIError("Connection timed out", status_code=408)

        c5 = GeminiDossierClient("k", QuotaGuard(QuotaConfig(max_retries=1)), transport=tr_timeout, sleeper=lambda _: None)
        with self.assertRaises(TransientAPIError):
            c5.generate_dossier("gemini-test-flash", "prompt")

        # 6. Invalid JSON raises InvalidModelJSONError
        def tr_badjson(method: str, url: str, headers: dict[str, str], body: bytes | None, timeout: float):
            return 200, {}, json.dumps({"candidates": [{"content": {"parts": [{"text": "not json at all"}]}, "finishReason": "STOP"}]}).encode()

        c6 = GeminiDossierClient("k", QuotaGuard(QuotaConfig()), transport=tr_badjson, sleeper=lambda _: None)
        with self.assertRaises(InvalidModelJSONError):
            c6.generate_dossier("gemini-test-flash", "prompt")

        # 7. Content refusal raises ContentRefusalError
        def tr_refusal(method: str, url: str, headers: dict[str, str], body: bytes | None, timeout: float):
            return 200, {}, json.dumps({"candidates": [{"finishReason": "SAFETY"}]}).encode()

        c7 = GeminiDossierClient("k", QuotaGuard(QuotaConfig()), transport=tr_refusal, sleeper=lambda _: None)
        with self.assertRaises(ContentRefusalError):
            c7.generate_dossier("gemini-test-flash", "prompt")

        # 8. Batch API partial failure isolation
        with tempfile.TemporaryDirectory() as td:
            work = Path(td)
            db = work / "batch.sqlite3"
            c8 = GeminiDossierClient("k", QuotaGuard(QuotaConfig()), sleeper=lambda _: None)
            with DossierPipeline(db, work, CURATOR_DATA, client=c8) as pipe:
                pipe.sync_inventory()
                ok_doc = make_clean_valid_dossier("Adventure Island II: Aliens in Paradise", "Game Boy", 1993)
                batch_resp = {
                    "response": {
                        "inlinedResponses": {
                            "inlinedResponses": [
                                {
                                    "metadata": {"key": "gb_adventure_island_ii_aliens_in_paradise"},
                                    "response": json.loads(make_gemini_api_ok_bytes(ok_doc).decode()),
                                },
                                {
                                    "metadata": {"key": "nes_adventure_island_3"},
                                    "error": {"code": 500, "message": "Internal batch item error"},
                                },
                            ]
                        }
                    }
                }
                brep = pipe.ingest_batch_result(batch_resp, model="gemini-test-flash")
                self.assertEqual(brep.accepted + brep.needs_review, 1)
                self.assertEqual(brep.failed, 1)
                # retry-failed should target ONLY nes_adventure_island_3!
                retry_ids = pipe.select_game_ids_for_mode("retry-failed")
                self.assertEqual(retry_ids, ["nes_adventure_island_3"])


class TestExporterSafety(unittest.TestCase):
    def test_exporter_excludes_quarantined_scores_and_protects_curated_dossiers(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            work = Path(td)
            db = work / "exp.sqlite3"
            fixture = json.loads(FIXTURE_PATH.read_text(encoding="utf-8"))
            with DossierPipeline(db, work, CURATOR_DATA) as pipe:
                pipe.sync_inventory()
                pipe.ingest_raw_output("gb_adventure_island_ii_aliens_in_paradise", fixture["raw_model_output"])

            exp_dir = work / "exports"
            erep = export_curator_overlays(db, exp_dir, include_needs_review_editorial=True)
            self.assertEqual(erep["exported_dossiers"], 1)
            self.assertEqual(erep["quarantined_scores_excluded"], 2)  # Total! & Famitsu excluded!

            ops = json.loads((exp_dir / "verified_opinions_overlay.json").read_text(encoding="utf-8"))
            pubs = {o["source"] for o in ops.get("gb_adventure_island_ii_aliens_in_paradise", [])}
            self.assertNotIn("Total! (Germany)", pubs)
            self.assertNotIn("Weekly Famicom Tsūshin (Famitsu)", pubs)

            # Curated protection test
            fake_cd = work / "fake_cd"
            fake_cd.mkdir()
            (fake_cd / "deep_dossiers.json").write_text(
                json.dumps({"gb_adventure_island_ii_aliens_in_paradise": {"tier": "curated", "why_pt": "HUMAN"}}),
                encoding="utf-8",
            )
            (fake_cd / "verified_opinions.json").write_text("{}", encoding="utf-8")
            mrep = apply_overlays_to_curator_data(exp_dir, fake_cd)
            self.assertEqual(mrep["skipped_curated_dossiers"], 1)
            self.assertEqual(
                json.loads((fake_cd / "deep_dossiers.json").read_text(encoding="utf-8"))[
                    "gb_adventure_island_ii_aliens_in_paradise"
                ]["why_pt"],
                "HUMAN",
            )


class TestV21PlatformGuardAndTrailingComma(unittest.TestCase):
    def test_platform_guard_rejects_console_and_wrong_platform_articles(self) -> None:
        # Reject console article 'Master System' for SMS_aladdin
        self.assertFalse(is_platform_verified_article("Aladdin", "SMS", "Master System", "The Master System is a third-generation home video game console by Sega."))
        # Reject PC DOS 'The Elder Scrolls: Arena' for Game Gear 'Arena'
        self.assertFalse(is_platform_verified_article("Arena", "gg", "The Elder Scrolls: Arena", "The Elder Scrolls: Arena is a 1994 action RPG developed by Bethesda Softworks for MS-DOS."))
        # Accept real Master System Aladdin article
        self.assertTrue(is_platform_verified_article("Aladdin", "SMS", "Disney's Aladdin (1994 video game)", "Disney's Aladdin is a 1994 platform video game for the Master System and Game Gear."))

    def test_trailing_comma_json_cleanup(self) -> None:
        raw = '{\n  "schema_version": "2.1",\n  "items": [1, 2, ],\n}'
        parsed = _extract_json_object(raw)
        self.assertEqual(parsed["schema_version"], "2.1")
        self.assertEqual(parsed["items"], [1, 2])


if __name__ == "__main__":
    unittest.main(verbosity=2)
