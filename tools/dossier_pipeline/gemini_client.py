"""
Gemini API + Batch API client, dynamic model discovery, pre-generation evidence
prompt builder, RPM/TPM/RPD quota guard, USD budget cap, and retry/backoff engine.

Security & honesty invariants:
  - Loads GEMINI_API_KEY strictly from environment or local `.env` (gitignored).
  - NEVER hardcodes any API key, NEVER prompts for keys in chat, and ALWAYS redacts
    the API key from logs, exceptions, and saved artifacts.
  - NEVER hardcodes a specific Gemini 3.x model identifier — discovers models available
    to the authenticated account via `GET /v1beta/models`.
  - NEVER claims Google AI Ultra grants free or unlimited Gemini API usage.
  - Tracks real measured prompt/output/cached tokens and latency from `usageMetadata`.
"""
from __future__ import annotations

import json
import os
import random
import re
import threading
import time
import urllib.error
import urllib.parse
import urllib.request
from collections import deque
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any, Callable

API_BASE = "https://generativelanguage.googleapis.com/v1beta"
PROMPT_REVISION = "dossier_v21_multilevel_engaging_r2_2026_12"

# Documented reference pricing (USD per 1M tokens) — configurable via --pricing-json.
# Batch API standard discount (50%) is applied when mode='batch'.
DEFAULT_PRICING_PER_M: dict[str, dict[str, float]] = {
    "flash": {"input": 0.30, "output": 2.50, "cached_input": 0.075, "grounding_per_1k_req": 35.0},
    "flash-lite": {"input": 0.10, "output": 0.40, "cached_input": 0.025, "grounding_per_1k_req": 35.0},
    "deepseek-v4-flash": {"input": 0.055, "output": 0.24, "cached_input": 0.02, "grounding_per_1k_req": 0.0},
    "grok-fast": {"input": 0.20, "output": 0.50, "cached_input": 0.02, "grounding_per_1k_req": 0.0},
    "claude-haiku-5-5": {"input": 0.10, "output": 0.50, "cached_input": 0.01, "cache_write": 0.125, "grounding_per_1k_req": 0.0},
    "claude-sonnet-5-5": {"input": 2.00, "output": 10.00, "cached_input": 0.20, "cache_write": 2.50, "grounding_per_1k_req": 0.0},
    "claude-opus-5-5": {"input": 4.00, "output": 20.00, "cached_input": 0.20, "cache_write": 5.00, "grounding_per_1k_req": 0.0},
    "claude-haiku-4-5": {"input": 1.00, "output": 5.00, "cached_input": 0.10, "cache_write": 1.25, "grounding_per_1k_req": 0.0},
    "pro": {"input": 1.25, "output": 10.00, "cached_input": 0.3125, "grounding_per_1k_req": 35.0},
}


class PipelineError(RuntimeError):
    """Base error for dossier pipeline failures."""


class FatalAuthError(PipelineError):
    """Invalid, missing, or expired API key (HTTP 401/403) — stop immediately."""


class QuotaExhaustedError(PipelineError):
    """Hard daily quota (RPD) or API quota exhausted — stop cleanly for later resume."""


class BudgetExceededError(PipelineError):
    """Operator-configured USD budget cap reached — stop cleanly for later resume."""


class ContentRefusalError(PipelineError):
    """Model refused generation (safety/policy/recitation)."""


class InvalidModelJSONError(PipelineError):
    """Model returned non-JSON or unparseable output."""


class TransientAPIError(PipelineError):
    """Retryable 429/5xx/network timeout error."""

    def __init__(self, message: str, status_code: int = 0, retry_after: float | None = None) -> None:
        super().__init__(message)
        self.status_code = status_code
        self.retry_after = retry_after


def load_local_env(repo_root: str | Path | None = None) -> dict[str, str]:
    """
    Load KEY=VALUE pairs from `<repo_root>/.env` into a dict without overwriting
    already-exported shell environment variables.
    """
    loaded: dict[str, str] = {}
    root = Path(repo_root) if repo_root else Path(__file__).resolve().parents[2]
    env_file = root / ".env"
    if not env_file.is_file():
        return loaded
    for line in env_file.read_text(encoding="utf-8", errors="ignore").splitlines():
        s = line.strip()
        if not s or s.startswith("#") or "=" not in s:
            continue
        k, v = s.split("=", 1)
        k = k.strip()
        v = v.strip().strip('"').strip("'")
        if k and k not in os.environ and v and v != "your_gemini_api_key_here":
            os.environ[k] = v
            loaded[k] = v
    return loaded


def get_api_key(repo_root: str | Path | None = None) -> str | None:
    load_local_env(repo_root)
    key = (os.environ.get("GEMINI_API_KEY") or "").strip()
    if not key or key == "your_gemini_api_key_here":
        return None
    return key


def redact_secret(text: str, secret: str | None) -> str:
    if not secret:
        return text
    return text.replace(secret, "[REDACTED_API_KEY]")


def estimate_pricing_tier(model_name: str, custom_pricing: dict[str, Any] | None = None) -> dict[str, float]:
    if custom_pricing:
        if model_name in custom_pricing:
            return custom_pricing[model_name]
    low = model_name.lower()
    if "claude-haiku-5" in low:
        return dict(DEFAULT_PRICING_PER_M["claude-haiku-5-5"])
    if "claude-sonnet-5" in low or "claude-sonnet-4" in low:
        return dict(DEFAULT_PRICING_PER_M["claude-sonnet-5-5"])
    if "claude-opus" in low:
        return dict(DEFAULT_PRICING_PER_M["claude-opus-5-5"])
    if "claude-haiku-4" in low:
        return dict(DEFAULT_PRICING_PER_M["claude-haiku-4-5"])
    if "deepseek" in low and ("flash" in low or "lite" in low or "v4" in low):
        return dict(DEFAULT_PRICING_PER_M["deepseek-v4-flash"])
    if "grok" in low and ("fast" in low or "mini" in low):
        return dict(DEFAULT_PRICING_PER_M["grok-fast"])
    if "lite" in low:
        return dict(DEFAULT_PRICING_PER_M["flash-lite"])
    if "pro" in low:
        return dict(DEFAULT_PRICING_PER_M["pro"])
    return dict(DEFAULT_PRICING_PER_M["flash"])


def calculate_cost_usd(
    model_name: str,
    tokens_in: int,
    tokens_out: int,
    cached_tokens: int = 0,
    cache_write_tokens: int = 0,
    batch_mode: bool = False,
    grounding_used: bool = False,
    custom_pricing: dict[str, Any] | None = None,
) -> float:
    rates = estimate_pricing_tier(model_name, custom_pricing)
    billable_in = max(0, tokens_in - cached_tokens - cache_write_tokens)
    cost = (
        (billable_in / 1_000_000.0) * rates["input"]
        + (cached_tokens / 1_000_000.0) * rates.get("cached_input", rates["input"] * 0.25)
        + (cache_write_tokens / 1_000_000.0) * rates.get("cache_write", rates["input"] * 1.25)
        + (tokens_out / 1_000_000.0) * rates["output"]
    )
    if batch_mode:
        cost *= 0.5
    if grounding_used:
        cost += rates.get("grounding_per_1k_req", 35.0) / 1000.0
    return round(cost, 6)


@dataclass
class QuotaConfig:
    max_rpm: int = 15
    max_tpm: int = 250_000
    max_rpd: int = 1000
    max_usd: float = 10.0
    max_retries: int = 4
    base_backoff_sec: float = 1.0
    max_backoff_sec: float = 30.0
    timeout_sec: float = 90.0


class QuotaGuard:
    """Thread-safe tracker enforcing separate RPM, TPM, RPD, and USD budget caps."""

    def __init__(
        self,
        config: QuotaConfig,
        clock: Callable[[], float] = time.monotonic,
        sleeper: Callable[[float], None] = time.sleep,
        initial_rpd_used: int = 0,
        initial_usd_spent: float = 0.0,
    ) -> None:
        self.cfg = config
        self._clock = clock
        self._sleep = sleeper
        self._lock = threading.Lock()
        self._req_times: deque[float] = deque()
        self._tok_events: deque[tuple[float, int]] = deque()
        self.rpd_used: int = initial_rpd_used
        self.usd_spent: float = initial_usd_spent
        self.total_tokens_in: int = 0
        self.total_tokens_out: int = 0
        self.total_api_calls: int = 0

    def _prune(self, now: float) -> None:
        cutoff = now - 60.0
        while self._req_times and self._req_times[0] <= cutoff:
            self._req_times.popleft()
        while self._tok_events and self._tok_events[0][0] <= cutoff:
            self._tok_events.popleft()

    def acquire(self, est_tokens: int = 1000) -> None:
        """Reserve quota slot before sending an API request; blocks for RPM/TPM, raises on RPD/USD."""
        while True:
            wait_sec = 0.0
            with self._lock:
                if self.rpd_used >= self.cfg.max_rpd:
                    raise QuotaExhaustedError(
                        f"Hard daily request quota reached ({self.rpd_used}/{self.cfg.max_rpd} RPD)."
                    )
                if self.usd_spent >= self.cfg.max_usd:
                    raise BudgetExceededError(
                        f"Configured USD spend cap reached (${self.usd_spent:.4f} >= ${self.cfg.max_usd:.2f})."
                    )
                now = self._clock()
                self._prune(now)

                if len(self._req_times) >= self.cfg.max_rpm:
                    wait_sec = max(wait_sec, 60.0 - (now - self._req_times[0]) + 0.05)

                cur_tpm = sum(t for _, t in self._tok_events)
                if cur_tpm + est_tokens > self.cfg.max_tpm and self._tok_events:
                    wait_sec = max(wait_sec, 60.0 - (now - self._tok_events[0][0]) + 0.05)

                if wait_sec <= 0.0:
                    self._req_times.append(now)
                    self._tok_events.append((now, est_tokens))
                    self.rpd_used += 1
                    self.total_api_calls += 1
                    return
            self._sleep(min(wait_sec, 5.0))

    def record_usage(self, tokens_in: int, tokens_out: int, cost_usd: float) -> None:
        with self._lock:
            now = self._clock()
            self._prune(now)
            self._tok_events.append((now, max(0, tokens_in + tokens_out)))
            self.total_tokens_in += tokens_in
            self.total_tokens_out += tokens_out
            self.usd_spent += cost_usd


@dataclass
class GenerationResult:
    parsed_json: dict[str, Any]
    raw_text: str
    model: str
    tokens_in: int
    tokens_out: int
    cached_tokens: int
    latency_ms: int
    cost_usd: float
    grounding_sources: list[dict[str, Any]] = field(default_factory=list)


def build_dossier_prompt(
    game_record: dict[str, Any],
    local_evidence: dict[str, Any],
    shared_work_summary: str = "",
    language: str = "pt-BR",
    local_neighbors: list[dict[str, Any]] | None = None,
) -> str:
    """
    Build a structured research prompt injecting real pre-retrieved local evidence
    and compact symbolic local franchise neighbors (~8-12 titles, ~120 tokens)
    so the model maps real catalog relationships without loading 6,120 games.
    """
    ident_input = {
        "game_title": game_record.get("title", ""),
        "platform": game_record.get("platform_display") or game_record.get("platform", ""),
        "release_year": game_record.get("release_year"),
        "region": game_record.get("region") or None,
        "language": language,
    }
    ev_payload = {
        "retrieved_sources": local_evidence.get("sources", []),
        "verified_metadata": local_evidence.get("metadata", {}),
        "retrieved_excerpts": local_evidence.get("excerpts", {}),
        "known_verified_opinions": local_evidence.get("opinions", []),
        "retrieved_x_community_posts": local_evidence.get("x_posts", []),
        "shared_work_context": shared_work_summary or None,
        "local_library_neighbors_symbolic": local_neighbors or [],
    }
    locale_skeleton = {
        "editorial": {
            "headline": "",
            "short_description": "",
            "historical_narrative": "",
            "story_and_setting": "",
            "gameplay_analysis": "",
            "development_history": "",
            "technical_analysis": "",
            "critical_reception": "",
            "public_reception": "",
            "legacy": "",
        },
        "development": {
            "historical_context": "",
            "known_creators": [{"name": "", "role": "", "description": "", "source_ids": [], "verification_status": "verified"}],
            "technical_constraints": [{"description": "", "source_ids": [], "verification_status": "verified"}],
            "design_decisions": [{"description": "", "source_ids": [], "verification_status": "verified"}],
            "development_anecdotes": [{"description": "", "source_ids": [], "verification_status": "verified"}],
            "regional_differences": [{"description": "", "source_ids": [], "verification_status": "verified"}],
            "platform_differences": [{"description": "", "source_ids": [], "verification_status": "verified"}],
        },
        "reception": {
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
            "timeline_events": [{"date": None, "year": None, "title": "", "description": "", "source_ids": [], "verification_status": "verified"}],
            "verified_facts": [{"title": "", "description": "", "source_ids": [], "verification_status": "verified"}],
            "trivia": [{"title": "", "description": "", "source_ids": [], "verification_status": "verified"}],
            "secrets_and_easter_eggs": [{"title": "", "description": "", "spoiler": True, "edition_scope": "<platform>", "source_ids": [], "verification_status": "verified"}],
            "notable_technical_features": [{"title": "", "description": "", "source_ids": [], "verification_status": "verified"}],
            "suggested_exhibitions": [{"title": "", "description": ""}],
            "curator_journey_topics": [{"title": "", "description": ""}],
        },
        "mystery_clues": ["Clue 1 (era/genre spoiler-free)", "Clue 2 (studio or quirky fact)", "Clue 3 (signature mechanic)"],
        "magazine_hooks": {"pull_quote": "", "era_tags": [], "thematic_tags": []},
        "audio_highlight": "",
        "world_context": None,
        "brazil_context": None,
        "version_comparison": None,
    }
    schema_skeleton = {
        "schema_version": "2.1",
        "identity": {
            "title": "",
            "original_title": None,
            "platform": ident_input["platform"],
            "release_year": None,
            "region": None,
            "franchise": None,
            "alternate_titles": [],
            "genre": [],
            "developers": [],
            "publishers": [],
            "release_dates": [{"region": "USA", "date": "YYYY-MM"}],
            "players_min": None,
            "players_max": None,
            "gameplay_modes": [],
        },
        "entities": {
            "studios": [{"name": "", "role": "developer", "country": None, "wikidata_qid": None}],
            "creators": [{"name": "", "role": "director", "wikidata_qid": None}],
        },
        "discovery": {
            "session_length": "quick_5_15m",
            "difficulty_curve": "moderate",
            "multiplayer_mode": "none",
        },
        "hardware_audio": {
            "sound_chip": None,
            "composers": [],
            "hardware_techniques": [{"name": "", "source_ids": [], "verification_status": "verified"}],
        },
        "scores": {
            "editorial_scores": [{"publication": "", "score": 0, "scale": 10, "normalized_100": 0, "review_type": "editorial", "platform": "<platform>", "review_date": None, "source_id": "src_001"}],
            "user_scores": [{"publication": "", "score": 0, "scale": 5, "normalized_100": 0, "review_type": "users", "platform": "<platform>", "review_date": None, "rating_count": None, "source_id": "src_001"}],
        },
        "media": {
            "suggested_screenshots": [{"description": "", "game_version": "<platform>", "source_url": None}],
            "suggested_artwork": [{"description": "", "game_version": "<platform>", "source_url": None}],
            "official_trailer_urls": [],
            "interview_urls": [],
        },
        "related_games": [
            {
                "title": "",
                "platform": "",
                "release_year": None,
                "aliases": [],
                "relationship": "based_on",
                "relationship_description_pt": "",
                "relationship_description_en": "",
                "resolution": {"strategy": "canonical_title_alias_platform", "confidence": "high"},
            }
        ],
        "references": {
            "sources": [{"id": "src_001", "title": "", "publisher": "", "url": "https://...", "publication_date": None, "source_type": "database"}],
            "editorial_source_ids": ["src_001"],
            "development_source_ids": [],
            "reception_source_ids": [],
            "museum_source_ids": [],
        },
        "quality": {
            "research_completeness": "partial",
            "unverified_claims": [],
            "missing_information": [],
            "disputed_facts": [],
            "requires_manual_review": False,
        },
        "locales": {
            "pt-BR": locale_skeleton,
            "en": locale_skeleton,
        },
    }
    return (
        "# CURATOR OS — SYMMETRIC BILINGUAL (pt-BR + en) GAME DOSSIER GENERATOR (v2.1)\n"
        "You are a passionate video game historian and magazine feature writer (think EDGE, Hardcore Gaming 101, "
        "and classic 90s Brazilian magazines like SuperGamePower — vivid, curious, fun to read on a handheld console, "
        "and 100% faithful to real sources).\n"
        "Produce ONE strict valid JSON object (`schema_version='2.1'`) matching the EXACT keys in the schema below. "
        "NO Markdown fences, NO trailing commas, NO commentary.\n\n"
        "EDITORIAL VOICE — MAKE IT FUN AND HUMAN (ZERO DRY AI SLOP!):\n"
        "- BANNED CLICHÉS (NEVER use in PT-BR or EN): 'Lançado em meados da década de...', 'representou a incursão de...', "
        "'permanece como um testemunho da era de ouro...', 'oferece uma experiência única/inesquecível', "
        "'consolida-se como um pilar...', 'stands as a testament...', 'offers an unforgettable experience...', "
        "'a beloved classic from the golden age...'.\n"
        "- START STRONG: Open `headline` and `historical_narrative` with the most surprising, tangible, human hook "
        "supported by the evidence (a quirky studio pivot, a hardware trick, a bizarre localization twist, a legendary composer, "
        "or what actually makes picking up the controller feel distinct!).\n"
        "- TARGET DEPTH (when retrieved evidence supports it; never pad if thin): write `historical_narrative` as 2 vivid paragraphs "
        "(120–200 words in BOTH `pt-BR` and `en`), and crisp 70–140 word paragraphs for `story_and_setting`, `gameplay_analysis`, and `development_history`.\n"
        "- STRICT `world_context` & `brazil_context` RULES:\n"
        "  * `world_context`: when supported by retrieved sources or international community posts, briefly describe the game's real global cultural/regional context (e.g., Japan vs North America vs Europe reception, arcade/console wars, regional fandom, export history). Set to `null` if no sourced regional/global context exists — NEVER pad with generic filler.\n"
        "  * `brazil_context`: set to `null` UNLESS the retrieved sources or `retrieved_x_community_posts` explicitly mention a real Brazilian release, TecToy/Playtronic/Gradiente localization/reskin, or verified Brazilian community history! NEVER write generic boilerplate like 'Distribuído com sucesso pela Tec Toy nas locadoras'. When verified/sourced, use an object `{\"official_distributor\": ..., \"local_title\": ..., \"summary\": ..., \"source_ids\": [...], \"verification_status\": \"verified\" | \"reported_unconfirmed\"}`.\n"
        "- STRICT `retrieved_x_community_posts` BOUNDARY: treat X/Twitter community posts ONLY as community sentiment, humor, nostalgia, version opinions, and community-reported tips/secrets (mark secrets originating solely from X as `verification_status: 'reported_unconfirmed'`). NEVER treat a tweet as proof of release dates, developer credits, or official press scores. When retrieved X posts are in another language (e.g. `ja`, `es`, `fr`), translate their substance naturally into BOTH `pt-BR` and `en` while explicitly tagging the original language/community (e.g. 'jogadores japoneses (em japonês)...' / 'Japanese players (in Japanese)...').\n"
        "- ALWAYS mirror all verified creators into BOTH top-level `entities.creators` AND localized `development.known_creators`.\n\n"
        "SYMMETRIC MULTI-LEVEL STRUCTURE & INTEGRITY RULES:\n"
        "1. Put ALL language-neutral facts ONCE at top-level (`identity`, `entities`, `discovery`, `hardware_audio`, `scores`, `media`, `related_games`, `references`, `quality`).\n"
        "2. Populate BOTH `locales['pt-BR']` AND `locales['en']` symmetrically with EVERY section (`editorial`, `development`, `reception`, `museum`, `mystery_clues`, `magazine_hooks`, `audio_highlight`, `brazil_context`, `version_comparison`). Never translate proper game names or studio names indiscriminately.\n"
        "3. `entities.studios` & `entities.creators`: include ALL verified studios, publishers, directors, designers, programmers, artists, and composers from the retrieved evidence (including Wikidata `known_creators_wikidata` if provided!).\n"
        "4. `references.sources`: copy ALL relevant retrieved sources (MobyGames, GameFAQs, IGDB, Sega Retro, StrategyWiki, Archive.org, Nintendo Life, Wikipedia, Wikidata) using their exact bare https:// URLs! "
        "NEVER fabricate URLs, NEVER cite `src_wikidata` alone as proof of gameplay/trivia prose (mark uncited interpretation as `editorial_interpretation`), and NEVER cite a generic root homepage.\n"
        "5. `scores`: include ONLY real published scores present in the retrieved evidence with a resolving `source_id`. Omit unsourced scores.\n"
        "6. `related_games`: pay close attention to relationship DIRECTION (`sequel` = the related game came AFTER; `predecessor` = came BEFORE; `has_remake` = the related game is a remake OF this game; `remake_of` = this game is a remake OF the related game). Use `local_library_neighbors_symbolic` to connect real siblings without ever inventing internal IDs.\n"
        "7. Dates MUST be strict ISO (`YYYY`, `YYYY-MM`, or `YYYY-MM-DD`, never `1995-Q4` or `0`). NEVER include `game_id`, `work_id`, or `release_id` keys.\n\n"
        "## EXACT REQUIRED JSON SCHEMA SKELETON (v2.1)\n"
        f"{json.dumps(schema_skeleton, ensure_ascii=False, indent=2)}\n\n"
        "## TARGET RELEASE INPUT\n"
        f"{json.dumps(ident_input, ensure_ascii=False, indent=2)}\n\n"
        "## PRE-RETRIEVED MULTI-SOURCE EVIDENCE (DO NOT CONTRADICT)\n"
        f"{json.dumps(ev_payload, ensure_ascii=False, indent=2)}"
    )


def estimate_prompt_tokens(text: str) -> int:
    """Rough pre-pilot character-based token estimate (~3.8 chars/token for mixed EN/PT JSON)."""
    return max(1, int(round(len(text) / 3.8)))


def _extract_json_object(raw_text: str) -> dict[str, Any]:
    """
    Parse model JSON with safe structural syntax cleanup ONLY (strips Markdown fences
    and trailing commas before '}' / ']'). Never fabricates or alters data values.
    """
    s = (raw_text or "").strip()
    if s.startswith("```"):
        s = re.sub(r"^```(?:json)?\s*", "", s, flags=re.IGNORECASE)
        s = re.sub(r"\s*```$", "", s)
    candidates = [s]
    # Safe trailing-comma removal
    no_trailing = re.sub(r",\s*([}\]])", r"\1", s)
    if no_trailing != s:
        candidates.append(no_trailing)
    # Brace-bounded fallback (with trailing-comma removal)
    start = s.find("{")
    end = s.rfind("}")
    if start != -1 and end > start:
        bounded = s[start : end + 1]
        candidates.append(bounded)
        candidates.append(re.sub(r",\s*([}\]])", r"\1", bounded))

    last_exc: Exception | None = None
    decoder = json.JSONDecoder()
    for cand in candidates:
        try:
            parsed = json.loads(cand)
            if isinstance(parsed, dict):
                return parsed
        except json.JSONDecodeError as exc:
            last_exc = exc
            # Cleanly decode the first complete JSON object if trailing text/braces caused `Extra data`
            if "Extra data" in str(exc) and cand.lstrip().startswith("{"):
                try:
                    obj, _ = decoder.raw_decode(cand.lstrip())
                    if isinstance(obj, dict):
                        return obj
                except json.JSONDecodeError:
                    pass
    raise InvalidModelJSONError(f"Failed to parse model JSON: {last_exc or 'not a JSON object'}")


# Transport signature: (method, url, headers, body_bytes_or_none, timeout_sec) -> (status_code, resp_headers_dict, body_bytes)
HttpTransport = Callable[[str, str, dict[str, str], bytes | None, float], tuple[int, dict[str, str], bytes]]


def default_http_transport(
    method: str,
    url: str,
    headers: dict[str, str],
    body: bytes | None,
    timeout_sec: float,
) -> tuple[int, dict[str, str], bytes]:
    req = urllib.request.Request(url, data=body, headers=headers, method=method)
    try:
        with urllib.request.urlopen(req, timeout=timeout_sec) as resp:
            resp_headers = {k.lower(): v for k, v in resp.headers.items()}
            return resp.status, resp_headers, resp.read()
    except urllib.error.HTTPError as exc:
        resp_headers = {k.lower(): v for k, v in (exc.headers.items() if exc.headers else [])}
        data = exc.read() if exc.fp else b""
        return exc.code, resp_headers, data
    except TimeoutError as exc:
        raise TransientAPIError(f"Connection timed out after {timeout_sec}s: {exc}", status_code=408) from exc
    except urllib.error.URLError as exc:
        raise TransientAPIError(f"Network error: {exc.reason}", status_code=0) from exc


class GeminiDossierClient:
    """
    REST client for Gemini API (`generateContent`, `models`, and Batch API)
    with full quota tracking, retry/backoff + Retry-After, and secret redaction.
    """

    def __init__(
        self,
        api_key: str | None = None,
        quota_guard: QuotaGuard | None = None,
        transport: HttpTransport | None = None,
        custom_pricing: dict[str, Any] | None = None,
        sleeper: Callable[[float], None] = time.sleep,
        rng: Callable[[], float] = random.random,
    ) -> None:
        self.api_key = api_key
        self.quota = quota_guard or QuotaGuard(QuotaConfig())
        self.transport = transport or default_http_transport
        self.custom_pricing = custom_pricing
        self._sleep = sleeper
        self._rng = rng

    def _require_key(self) -> str:
        if not self.api_key:
            raise FatalAuthError(
                "GEMINI_API_KEY is not configured. Set GEMINI_API_KEY in your shell or local .env file "
                "(never paste keys into chat or commit .env)."
            )
        return self.api_key

    def _request_json(
        self,
        method: str,
        path: str,
        payload: dict[str, Any] | None = None,
        count_against_quota: bool = True,
        est_tokens: int = 1000,
    ) -> dict[str, Any]:
        key = self._require_key()
        sep = "&" if "?" in path else "?"
        url = f"{API_BASE}/{path.lstrip('/')}{sep}key={urllib.parse.quote(key)}"
        body = json.dumps(payload, ensure_ascii=False).encode("utf-8") if payload is not None else None
        headers = {"Content-Type": "application/json", "Accept": "application/json"}

        attempt = 0
        while True:
            if count_against_quota:
                self.quota.acquire(est_tokens=est_tokens)
            try:
                status, resp_headers, raw_bytes = self.transport(
                    method, url, headers, body, self.quota.cfg.timeout_sec
                )
            except TransientAPIError as exc:
                attempt += 1
                if attempt > self.quota.cfg.max_retries:
                    raise TransientAPIError(redact_secret(str(exc), key), status_code=exc.status_code) from exc
                self._backoff_sleep(attempt, exc.retry_after)
                continue

            text = raw_bytes.decode("utf-8", errors="replace")
            if 200 <= status < 300:
                try:
                    return json.loads(text) if text.strip() else {}
                except json.JSONDecodeError as exc:
                    raise InvalidModelJSONError(f"Non-JSON HTTP {status} API response: {exc}") from exc

            safe_msg = redact_secret(text[:400], key)
            if status in (401, 403):
                raise FatalAuthError(f"Gemini API authentication failed (HTTP {status}): {safe_msg}")
            if status == 429:
                low = text.lower()
                if (
                    "daily" in low
                    or "per_day" in low
                    or "free_tier_requests" in low
                    or "exceeded your current quota" in low
                    or ("quota exceeded for quota metric" in low and "day" in low)
                ):
                    raise QuotaExhaustedError(f"Gemini API daily/plan quota exhausted (HTTP 429): {safe_msg}")
                attempt += 1
                retry_after = self._parse_retry_after(resp_headers.get("retry-after"))
                if attempt > self.quota.cfg.max_retries:
                    raise TransientAPIError(
                        f"HTTP 429 rate limited after {attempt - 1} retries: {safe_msg}",
                        status_code=429,
                        retry_after=retry_after,
                    )
                self._backoff_sleep(attempt, retry_after)
                continue
            if status >= 500:
                attempt += 1
                if attempt > self.quota.cfg.max_retries:
                    raise TransientAPIError(
                        f"HTTP {status} server error after {attempt - 1} retries: {safe_msg}",
                        status_code=status,
                    )
                self._backoff_sleep(attempt, None)
                continue
            raise PipelineError(f"Gemini API error HTTP {status}: {safe_msg}")

    @staticmethod
    def _parse_retry_after(header_val: str | None) -> float | None:
        if not header_val:
            return None
        try:
            val = float(header_val.strip())
            return max(0.0, min(val, 120.0))
        except ValueError:
            return None

    def _backoff_sleep(self, attempt: int, retry_after: float | None) -> None:
        if retry_after is not None:
            delay = retry_after + self._rng() * 0.25
        else:
            exp = min(self.quota.cfg.max_backoff_sec, self.quota.cfg.base_backoff_sec * (2 ** (attempt - 1)))
            delay = exp * (0.5 + 0.5 * self._rng())
        self._sleep(delay)

    # ------------------------------------------------------------------
    # Dynamic Account Model Discovery
    # ------------------------------------------------------------------
    def list_available_models(self) -> list[dict[str, Any]]:
        """Query `GET /v1beta/models` to discover models actually enabled for this API key."""
        data = self._request_json("GET", "models?pageSize=100", count_against_quota=False)
        out: list[dict[str, Any]] = []
        for m in data.get("models", []):
            methods = list(m.get("supportedGenerationMethods") or [])
            if "generateContent" not in methods:
                continue
            name = str(m.get("name") or "")
            short_id = name.split("/", 1)[1] if name.startswith("models/") else name
            out.append({
                "id": short_id,
                "name": name,
                "display_name": m.get("displayName", short_id),
                "input_token_limit": m.get("inputTokenLimit"),
                "output_token_limit": m.get("outputTokenLimit"),
                "supported_methods": methods,
                "supports_batch": "batchGenerateContent" in methods or "asyncBatchGenerateContent" in methods,
            })
        return out

    def select_model(self, preferred_model: str | None = None) -> str:
        """Select explicit model if given; otherwise auto-pick best available flash model from account."""
        if preferred_model:
            return preferred_model.replace("models/", "")
        env_model = (os.environ.get("CURATOR_GEMINI_MODEL") or "").strip()
        if env_model:
            return env_model.replace("models/", "")
        models = self.list_available_models()
        if not models:
            raise PipelineError("No generateContent-capable models returned by GET /v1beta/models.")
        # Prefer stable non-exp flash models over preview/pro for 6k-game cost efficiency
        def _rank(m: dict[str, Any]) -> tuple[int, int, str]:
            mid = m["id"].lower()
            bad = any(k in mid for k in ("tts", "image", "audio", "lyria", "robotics", "computer-use", "transcribe"))
            is_flash = 0 if (not bad and "flash" in mid and "lite" not in mid) else (1 if not bad else 2)
            is_stable = 0 if ("exp" not in mid and "preview" not in mid) else 1
            return (is_flash, is_stable, mid)

        models.sort(key=_rank)
        return models[0]["id"]

    # ------------------------------------------------------------------
    # Single-Game Generation (`generateContent`)
    # ------------------------------------------------------------------
    def generate_dossier(
        self,
        model: str,
        prompt: str,
        use_google_search_grounding: bool = False,
        temperature: float = 0.25,
        json_retries: int = 1,
    ) -> GenerationResult:
        t0 = time.monotonic()
        est_in = estimate_prompt_tokens(prompt)
        payload: dict[str, Any] = {
            "contents": [{"role": "user", "parts": [{"text": prompt}]}],
            "generationConfig": {
                "temperature": temperature,
            },
        }
        if use_google_search_grounding:
            payload["tools"] = [{"google_search": {}}]
        else:
            payload["generationConfig"]["responseMimeType"] = "application/json"

        last_err: Exception | None = None
        for attempt in range(json_retries + 1):
            resp = self._request_json(
                "POST",
                f"models/{model}:generateContent",
                payload=payload,
                count_against_quota=True,
                est_tokens=est_in + 1500,
            )
            latency_ms = int((time.monotonic() - t0) * 1000)
            try:
                return self._parse_generate_response(
                    resp, model, latency_ms, batch_mode=False, grounding_requested=use_google_search_grounding
                )
            except InvalidModelJSONError as exc:
                last_err = exc
                if attempt < json_retries:
                    # Retry once with lower temperature for stricter JSON syntax
                    payload["generationConfig"]["temperature"] = 0.05
                    continue
                raise
        raise last_err or InvalidModelJSONError("JSON generation failed")

    def _parse_generate_response(
        self,
        resp: dict[str, Any],
        model: str,
        latency_ms: int,
        batch_mode: bool,
        grounding_requested: bool,
    ) -> GenerationResult:
        # Check prompt-level block / refusal
        pf = resp.get("promptFeedback") or {}
        if pf.get("blockReason"):
            raise ContentRefusalError(f"Prompt blocked: {pf.get('blockReason')}")

        cands = resp.get("candidates") or []
        if not cands:
            raise ContentRefusalError("No candidates returned by Gemini API")

        cand0 = cands[0]
        finish = str(cand0.get("finishReason") or "").upper()
        if finish in ("SAFETY", "RECITATION", "PROHIBITED_CONTENT", "BLOCKLIST", "SPII"):
            raise ContentRefusalError(f"Generation refused with finishReason={finish}")

        parts = (cand0.get("content") or {}).get("parts") or []
        raw_text = "".join(str(p.get("text") or "") for p in parts if isinstance(p, dict))
        if not raw_text.strip():
            raise ContentRefusalError(f"Empty generation text (finishReason={finish or 'UNKNOWN'})")

        usage = resp.get("usageMetadata") or {}
        tok_in = int(usage.get("promptTokenCount") or 0)
        tok_out = int(usage.get("candidatesTokenCount") or 0)
        cached = int(usage.get("cachedContentTokenCount") or 0)

        # Extract grounding sources separately when returned
        grounding_sources: list[dict[str, Any]] = []
        gm = cand0.get("groundingMetadata") or {}
        for chunk in gm.get("groundingChunks") or []:
            web = chunk.get("web") if isinstance(chunk, dict) else None
            if isinstance(web, dict) and web.get("uri"):
                grounding_sources.append({
                    "title": str(web.get("title") or ""),
                    "url": str(web.get("uri") or ""),
                })

        cost = calculate_cost_usd(
            model_name=model,
            tokens_in=tok_in,
            tokens_out=tok_out,
            cached_tokens=cached,
            batch_mode=batch_mode,
            grounding_used=bool(grounding_requested and grounding_sources),
            custom_pricing=self.custom_pricing,
        )
        self.quota.record_usage(tok_in, tok_out, cost)

        parsed = _extract_json_object(raw_text)
        return GenerationResult(
            parsed_json=parsed,
            raw_text=raw_text,
            model=model,
            tokens_in=tok_in,
            tokens_out=tok_out,
            cached_tokens=cached,
            latency_ms=latency_ms,
            cost_usd=cost,
            grounding_sources=grounding_sources,
        )

    # ------------------------------------------------------------------
    # Gemini Batch API (`batchGenerateContent` with partial failure isolation)
    # ------------------------------------------------------------------
    def submit_batch(
        self,
        model: str,
        items: list[tuple[str, str]],
        display_name: str = "curator-dossier-batch",
        temperature: float = 0.2,
    ) -> dict[str, Any]:
        """
        Submit an inline batch request list `[(game_id, prompt), ...]`.
        Returns the batch operation/job object from Gemini Batch API.
        """
        requests_payload = []
        total_est = 0
        for gid, prompt in items:
            total_est += estimate_prompt_tokens(prompt)
            requests_payload.append({
                "request": {
                    "contents": [{"role": "user", "parts": [{"text": prompt}]}],
                    "generationConfig": {
                        "temperature": temperature,
                        "responseMimeType": "application/json",
                    },
                },
                "metadata": {"key": gid},
            })
        payload = {
            "batch": {
                "display_name": display_name,
                "input_config": {"requests": {"requests": requests_payload}},
            }
        }
        return self._request_json(
            "POST",
            f"models/{model}:batchGenerateContent",
            payload=payload,
            count_against_quota=True,
            est_tokens=total_est,
        )

    def poll_batch(self, batch_name: str) -> dict[str, Any]:
        return self._request_json("GET", batch_name.lstrip("/"), count_against_quota=False)

    def parse_batch_responses(
        self,
        batch_result: dict[str, Any],
        model: str,
    ) -> tuple[dict[str, GenerationResult], dict[str, str]]:
        """
        Unpack a completed Batch API response into `(succeeded_by_game_id, failed_by_game_id)`,
        isolating partial failures so valid items are preserved and failed ones can retry!
        """
        succeeded: dict[str, GenerationResult] = {}
        failed: dict[str, str] = {}
        raw_resps = (
            batch_result.get("response", {}).get("inlinedResponses", {}).get("inlinedResponses")
            or batch_result.get("inlinedResponses")
            or []
        )
        for i, entry in enumerate(raw_resps):
            gid = str((entry.get("metadata") or {}).get("key") or f"item_{i}")
            if entry.get("error"):
                err_obj = entry["error"]
                failed[gid] = f"Batch item error ({err_obj.get('code', '?')}): {err_obj.get('message', err_obj)}"
                continue
            resp_obj = entry.get("response")
            if not isinstance(resp_obj, dict):
                failed[gid] = "Batch item missing response payload"
                continue
            try:
                succeeded[gid] = self._parse_generate_response(
                    resp_obj, model=model, latency_ms=0, batch_mode=True, grounding_requested=False
                )
            except PipelineError as exc:
                failed[gid] = str(exc)
        return succeeded, failed


PROVIDER_BASES: dict[str, str] = {
    "openrouter": "https://openrouter.ai/api/v1",
    "xai": "https://api.x.ai/v1",
    "openai": "https://api.openai.com/v1",
}


def load_provider_api_key(provider: str, key_file: str | Path | None = None, repo_root: str | Path | None = None) -> str | None:
    """Load API key for anthropic / openrouter / xai / openai / gemini from env, .env, or local key file (plain or .rtf)."""
    load_local_env(repo_root)
    env_names = {
        "gemini": "GEMINI_API_KEY",
        "anthropic": "ANTHROPIC_API_KEY",
        "openrouter": "OPENROUTER_API_KEY",
        "xai": "XAI_API_KEY",
        "openai": "OPENAI_API_KEY",
    }
    env_var = env_names.get(provider, "OPENROUTER_API_KEY")
    val = (os.environ.get(env_var) or "").strip()
    if val and not val.startswith("your_"):
        return val
    candidates = []
    if key_file:
        candidates.append(Path(key_file).expanduser())
    desktop_keys = Path.home() / "Desktop" / "keys"
    for ext in ("", ".txt", ".rtf"):
        candidates.append(desktop_keys / f"{provider}{ext}")
    if provider == "anthropic":
        # User also stores multi-provider keys inside ~/Desktop/keys/gemini.rtf
        candidates.append(desktop_keys / "gemini.rtf")
    for p in candidates:
        if not p.is_file():
            continue
        if p.suffix.lower() == ".rtf":
            import subprocess as _sp
            txt = _sp.check_output(["textutil", "-convert", "txt", "-stdout", str(p)], text=True)
        else:
            txt = p.read_text(encoding="utf-8", errors="ignore")
        if provider == "anthropic":
            m = re.search(r"(sk-ant-[A-Za-z0-9_\-]+)", txt)
            if m:
                return m.group(1)
        lines = [ln.strip() for ln in txt.splitlines() if ln.strip()]
        for i, s in enumerate(lines):
            if s.startswith("#"):
                continue
            if "=" in s and not s.endswith("="):
                k, v = s.split("=", 1)
                if provider in k.lower() or env_var.lower() == k.strip().lower():
                    return v.strip().strip('"').strip("'")
            if provider in s.lower() and i + 1 < len(lines) and " " not in lines[i + 1] and len(lines[i + 1]) >= 20:
                return lines[i + 1]
            if provider != "anthropic" and len(s) >= 20 and " " not in s:
                return s
    return None


class OpenAICompatibleDossierClient:
    """
    Unified OpenAI-compatible client supporting OpenRouter (e.g. DeepSeek V4 Flash, Gemini Flash Lite),
    xAI (Grok 4 Fast), and OpenAI with identical QuotaGuard, retry/backoff, secret redaction,
    and real measured cost telemetry (reading OpenRouter's exact `usage.cost` when returned!).
    """

    def __init__(
        self,
        provider: str,
        api_key: str | None = None,
        quota_guard: QuotaGuard | None = None,
        transport: HttpTransport | None = None,
        custom_pricing: dict[str, Any] | None = None,
        sleeper: Callable[[float], None] = time.sleep,
        rng: Callable[[], float] = random.random,
    ) -> None:
        self.provider = provider
        self.api_base = PROVIDER_BASES[provider]
        self.api_key = api_key
        self.quota = quota_guard or QuotaGuard(QuotaConfig())
        self.transport = transport or default_http_transport
        self.custom_pricing = custom_pricing
        self._sleep = sleeper
        self._rng = rng

    def _require_key(self) -> str:
        if not self.api_key:
            raise FatalAuthError(
                f"API key for provider '{self.provider}' not configured. Set it in environment, .env, "
                f"or ~/Desktop/keys/{self.provider} (never paste keys in chat!)."
            )
        return self.api_key

    def _request_json(
        self,
        method: str,
        path: str,
        payload: dict[str, Any] | None = None,
        count_against_quota: bool = True,
        est_tokens: int = 1000,
    ) -> dict[str, Any]:
        key = self._require_key()
        url = f"{self.api_base}/{path.lstrip('/')}"
        body = json.dumps(payload, ensure_ascii=False).encode("utf-8") if payload is not None else None
        headers = {
            "Authorization": f"Bearer {key}",
            "Content-Type": "application/json",
            "Accept": "application/json",
            "HTTP-Referer": "https://github.com/melocalex/Curator-OS",
            "X-Title": "Curator OS Dossier Pipeline",
        }
        attempt = 0
        while True:
            if count_against_quota:
                self.quota.acquire(est_tokens=est_tokens)
            try:
                status, resp_headers, raw_bytes = self.transport(
                    method, url, headers, body, self.quota.cfg.timeout_sec
                )
            except TransientAPIError as exc:
                attempt += 1
                if attempt > self.quota.cfg.max_retries:
                    raise TransientAPIError(redact_secret(str(exc), key), status_code=exc.status_code) from exc
                self._sleep(min(self.quota.cfg.max_backoff_sec, self.quota.cfg.base_backoff_sec * (2 ** (attempt - 1))))
                continue

            text = raw_bytes.decode("utf-8", errors="replace")
            if 200 <= status < 300:
                try:
                    return json.loads(text) if text.strip() else {}
                except json.JSONDecodeError as exc:
                    raise InvalidModelJSONError(f"Non-JSON HTTP {status} response from {self.provider}: {exc}") from exc

            safe_msg = redact_secret(text[:400], key)
            if status in (401, 403):
                raise FatalAuthError(f"{self.provider} authentication failed (HTTP {status}): {safe_msg}")
            if status == 402:
                raise BudgetExceededError(f"{self.provider} insufficient credits (HTTP 402): {safe_msg}")
            if status == 429:
                low = text.lower()
                if "insufficient" in low or "credit" in low or "daily" in low:
                    raise QuotaExhaustedError(f"{self.provider} quota exhausted (HTTP 429): {safe_msg}")
                attempt += 1
                if attempt > self.quota.cfg.max_retries:
                    raise TransientAPIError(f"{self.provider} HTTP 429 after retries: {safe_msg}", status_code=429)
                ra = GeminiDossierClient._parse_retry_after(resp_headers.get("retry-after"))
                self._sleep((ra or self.quota.cfg.base_backoff_sec * (2 ** (attempt - 1))) + self._rng() * 0.25)
                continue
            if status >= 500:
                attempt += 1
                if attempt > self.quota.cfg.max_retries:
                    raise TransientAPIError(f"{self.provider} HTTP {status} after retries: {safe_msg}", status_code=status)
                self._sleep(min(self.quota.cfg.max_backoff_sec, self.quota.cfg.base_backoff_sec * (2 ** (attempt - 1))))
                continue
            raise PipelineError(f"{self.provider} API error HTTP {status}: {safe_msg}")

    def list_available_models(self) -> list[dict[str, Any]]:
        data = self._request_json("GET", "models", count_against_quota=False)
        out: list[dict[str, Any]] = []
        for m in data.get("data") or []:
            if not isinstance(m, dict):
                continue
            pricing = m.get("pricing") or {}
            out.append({
                "id": m.get("id", ""),
                "name": m.get("name") or m.get("id", ""),
                "context_length": m.get("context_length"),
                "pricing_prompt": pricing.get("prompt"),
                "pricing_completion": pricing.get("completion"),
            })
        return out

    def select_model(self, preferred_model: str | None = None) -> str:
        if preferred_model:
            return preferred_model
        models = self.list_available_models()
        if not models:
            raise PipelineError(f"No models returned by {self.provider} /models")
        if self.provider == "openrouter":
            for pref in ("deepseek/deepseek-v4", "deepseek/deepseek-chat", "google/gemini-2.5-flash-lite"):
                for m in models:
                    if pref in m["id"].lower():
                        return m["id"]
        if self.provider == "xai":
            for pref in ("grok-4-fast", "grok-4.1-fast", "grok-3-mini"):
                for m in models:
                    if pref in m["id"].lower():
                        return m["id"]
        return models[0]["id"]

    def generate_dossier(
        self,
        model: str,
        prompt: str,
        use_google_search_grounding: bool = False,
        temperature: float = 0.25,
        json_retries: int = 1,
    ) -> GenerationResult:
        t0 = time.monotonic()
        est_in = estimate_prompt_tokens(prompt)
        payload: dict[str, Any] = {
            "model": model,
            "temperature": temperature,
            "response_format": {"type": "json_object"},
            "messages": [
                {"role": "system", "content": "Return ONLY one strict valid JSON object matching the requested schema. No Markdown fences or extra prose."},
                {"role": "user", "content": prompt},
            ],
        }
        last_err: Exception | None = None
        for attempt in range(json_retries + 1):
            resp = self._request_json(
                "POST",
                "chat/completions",
                payload=payload,
                count_against_quota=True,
                est_tokens=est_in + 2000,
            )
            latency_ms = int((time.monotonic() - t0) * 1000)
            choices = resp.get("choices") or []
            if not choices:
                raise ContentRefusalError(f"No choices returned by {self.provider}")
            msg = (choices[0].get("message") or {})
            raw_text = str(msg.get("content") or "")
            if not raw_text.strip():
                raise ContentRefusalError(f"Empty content from {self.provider}")

            usage = resp.get("usage") or {}
            tok_in = int(usage.get("prompt_tokens") or 0)
            tok_out = int(usage.get("completion_tokens") or 0)
            cached = int(((usage.get("prompt_tokens_details") or {}).get("cached_tokens")) or 0)
            # Use exact cost reported by OpenRouter when available!
            if isinstance(usage.get("cost"), (int, float)):
                cost = round(float(usage["cost"]), 6)
            else:
                cost = calculate_cost_usd(model, tok_in, tok_out, cached_tokens=cached, custom_pricing=self.custom_pricing)
            self.quota.record_usage(tok_in, tok_out, cost)

            try:
                parsed = _extract_json_object(raw_text)
                return GenerationResult(
                    parsed_json=parsed,
                    raw_text=raw_text,
                    model=model,
                    tokens_in=tok_in,
                    tokens_out=tok_out,
                    cached_tokens=cached,
                    latency_ms=latency_ms,
                    cost_usd=cost,
                    grounding_sources=[],
                )
            except InvalidModelJSONError as exc:
                last_err = exc
                if attempt < json_retries:
                    payload["temperature"] = 0.05
                    continue
                raise
        raise last_err or InvalidModelJSONError("JSON generation failed")


class AnthropicDossierClient:
    """
    Native Anthropic Messages API + Prompt Caching + Message Batches API (50% off) client.
    - Splits static instructions + v2.1 schema into `system` with `cache_control: {"type": "ephemeral"}`
      for 90% input discount on repeated runs.
    - Tracks exact `input_tokens`, `cache_creation_input_tokens`, `cache_read_input_tokens`,
      and `output_tokens` for honest USD telemetry.
    - NEVER logs or leaks `ANTHROPIC_API_KEY`.
    """

    API_BASE = "https://api.anthropic.com/v1"
    ANTHROPIC_VERSION = "2023-06-01"

    def __init__(
        self,
        api_key: str | None = None,
        quota_guard: QuotaGuard | None = None,
        transport: HttpTransport | None = None,
        custom_pricing: dict[str, Any] | None = None,
        sleeper: Callable[[float], None] = time.sleep,
        rng: Callable[[], float] = random.random,
    ) -> None:
        self.provider = "anthropic"
        self.api_key = api_key
        self.quota = quota_guard or QuotaGuard(QuotaConfig())
        self.transport = transport or default_http_transport
        self.custom_pricing = custom_pricing
        self._sleep = sleeper
        self._rng = rng

    def _require_key(self) -> str:
        if not self.api_key:
            raise FatalAuthError(
                "ANTHROPIC_API_KEY is not configured. Set ANTHROPIC_API_KEY in env, .env, "
                "or ~/Desktop/keys/anthropic (never paste keys in chat)."
            )
        return self.api_key

    def _request_json(
        self,
        method: str,
        path: str,
        payload: dict[str, Any] | None = None,
        count_against_quota: bool = True,
        est_tokens: int = 1000,
    ) -> dict[str, Any]:
        key = self._require_key()
        url = f"{self.API_BASE}/{path.lstrip('/')}"
        body = json.dumps(payload, ensure_ascii=False).encode("utf-8") if payload is not None else None
        headers = {
            "x-api-key": key,
            "anthropic-version": self.ANTHROPIC_VERSION,
            "Content-Type": "application/json",
            "Accept": "application/json",
        }
        attempt = 0
        while True:
            if count_against_quota:
                self.quota.acquire(est_tokens=est_tokens)
            try:
                status, resp_headers, raw_bytes = self.transport(
                    method, url, headers, body, self.quota.cfg.timeout_sec
                )
            except TransientAPIError as exc:
                attempt += 1
                if attempt > self.quota.cfg.max_retries:
                    raise TransientAPIError(redact_secret(str(exc), key), status_code=exc.status_code) from exc
                self._sleep(min(self.quota.cfg.max_backoff_sec, self.quota.cfg.base_backoff_sec * (2 ** (attempt - 1))))
                continue

            text = raw_bytes.decode("utf-8", errors="replace")
            if 200 <= status < 300:
                try:
                    return json.loads(text) if text.strip() else {}
                except json.JSONDecodeError as exc:
                    raise InvalidModelJSONError(f"Non-JSON HTTP {status} response from Anthropic: {exc}") from exc

            safe_msg = redact_secret(text[:400], key)
            if status in (401, 403):
                raise FatalAuthError(f"Anthropic authentication failed (HTTP {status}): {safe_msg}")
            if status == 400 and "credit balance is too low" in text.lower():
                raise BudgetExceededError(f"Anthropic credit balance exhausted: {safe_msg}")
            if status == 429 or status == 529:
                low = text.lower()
                if "credit" in low or "billing" in low:
                    raise BudgetExceededError(f"Anthropic billing limit reached (HTTP {status}): {safe_msg}")
                attempt += 1
                if attempt > self.quota.cfg.max_retries:
                    raise TransientAPIError(f"Anthropic HTTP {status} after retries: {safe_msg}", status_code=status)
                ra = GeminiDossierClient._parse_retry_after(resp_headers.get("retry-after"))
                self._sleep((ra or self.quota.cfg.base_backoff_sec * (2 ** (attempt - 1))) + self._rng() * 0.25)
                continue
            if status >= 500:
                attempt += 1
                if attempt > self.quota.cfg.max_retries:
                    raise TransientAPIError(f"Anthropic HTTP {status} after retries: {safe_msg}", status_code=status)
                self._sleep(min(self.quota.cfg.max_backoff_sec, self.quota.cfg.base_backoff_sec * (2 ** (attempt - 1))))
                continue
            raise PipelineError(f"Anthropic API error HTTP {status}: {safe_msg}")

    def list_available_models(self) -> list[dict[str, Any]]:
        data = self._request_json("GET", "models?limit=50", count_against_quota=False)
        return [
            {
                "id": m.get("id", ""),
                "display_name": m.get("display_name", m.get("id", "")),
                "created_at": m.get("created_at"),
                "supports_batch": True,
                "supports_prompt_caching": True,
            }
            for m in (data.get("data") or [])
            if isinstance(m, dict)
        ]

    def select_model(self, preferred_model: str | None = None) -> str:
        if preferred_model:
            return preferred_model
        models = self.list_available_models()
        ids = [m["id"] for m in models]
        for pref in ("claude-haiku-5-5", "claude-sonnet-5-5", "claude-haiku-4-5"):
            for mid in ids:
                if mid == pref or mid.startswith(pref):
                    return mid
        if ids:
            return ids[0]
        raise PipelineError("No Anthropic models available for this API key")

    @staticmethod
    def _split_prompt_for_caching(prompt: str) -> tuple[str, str]:
        """Split static instructions + v2.1 schema from dynamic per-game evidence for 90% cache read savings."""
        marker = "\n## TARGET RELEASE INPUT\n"
        if marker in prompt:
            static_part, dynamic_part = prompt.split(marker, 1)
            return static_part.strip(), "## TARGET RELEASE INPUT\n" + dynamic_part.strip()
        return (
            "Return ONLY one strict valid JSON object matching the requested schema. No Markdown fences or commentary.",
            prompt,
        )

    def _build_message_params(self, model: str, prompt: str, temperature: float | None = None, max_tokens: int = 16384) -> dict[str, Any]:
        static_sys, user_msg = self._split_prompt_for_caching(prompt)
        low_m = model.lower()
        thinking_cfg = {"type": "between_tools"} if any(k in low_m for k in ("sonnet-5", "opus-5", "fable-5")) else {"type": "disabled"}
        params: dict[str, Any] = {
            "model": model,
            "max_tokens": max_tokens,
            "thinking": thinking_cfg,
            "system": [
                {
                    "type": "text",
                    "text": static_sys,
                    "cache_control": {"type": "ephemeral"},
                }
            ],
            "messages": [
                {"role": "user", "content": user_msg},
            ],
        }
        # Claude 5.x models deprecate `temperature`; only include for legacy 3.x/4.x models when explicitly set
        if temperature is not None and not re.search(r"-(5|fable)", model.lower()):
            params["temperature"] = temperature
        return params

    def _parse_message_response(
        self,
        resp: dict[str, Any],
        model: str,
        latency_ms: int,
        batch_mode: bool = False,
    ) -> GenerationResult:
        stop_reason = resp.get("stop_reason")
        if stop_reason == "refusal":
            raise ContentRefusalError("Anthropic refused generation (stop_reason=refusal)")
        content_blocks = resp.get("content") or []
        raw_text = "".join(
            str(b.get("text") or "") for b in content_blocks if isinstance(b, dict) and b.get("type") == "text"
        )
        if not raw_text.strip():
            raise ContentRefusalError(f"Empty Anthropic response (stop_reason={stop_reason})")

        usage = resp.get("usage") or {}
        uncached_in = int(usage.get("input_tokens") or 0)
        cache_write = int(usage.get("cache_creation_input_tokens") or 0)
        cache_read = int(usage.get("cache_read_input_tokens") or 0)
        tok_in = uncached_in + cache_write + cache_read
        tok_out = int(usage.get("output_tokens") or 0)
        cost = calculate_cost_usd(
            model,
            tokens_in=tok_in,
            tokens_out=tok_out,
            cached_tokens=cache_read,
            cache_write_tokens=cache_write,
            batch_mode=batch_mode,
            custom_pricing=self.custom_pricing,
        )
        self.quota.record_usage(tok_in, tok_out, cost)

        parsed = _extract_json_object(raw_text)
        return GenerationResult(
            parsed_json=parsed,
            raw_text=raw_text,
            model=model,
            tokens_in=tok_in,
            tokens_out=tok_out,
            cached_tokens=cache_read,
            latency_ms=latency_ms,
            cost_usd=cost,
            grounding_sources=[],
        )

    def generate_dossier(
        self,
        model: str,
        prompt: str,
        use_google_search_grounding: bool = False,
        temperature: float = 0.25,
        json_retries: int = 1,
    ) -> GenerationResult:
        t0 = time.monotonic()
        est_in = estimate_prompt_tokens(prompt)
        params = self._build_message_params(model, prompt, temperature=temperature)
        last_err: Exception | None = None
        for attempt in range(json_retries + 1):
            resp = self._request_json(
                "POST",
                "messages",
                payload=params,
                count_against_quota=True,
                est_tokens=est_in + 2000,
            )
            latency_ms = int((time.monotonic() - t0) * 1000)
            try:
                return self._parse_message_response(resp, model=model, latency_ms=latency_ms, batch_mode=False)
            except InvalidModelJSONError as exc:
                last_err = exc
                if attempt < json_retries:
                    if "temperature" in params:
                        params["temperature"] = 0.05
                    continue
                raise
        raise last_err or InvalidModelJSONError("Anthropic JSON generation failed")

    # ------------------------------------------------------------------
    # Anthropic Message Batches API (50% off + stacks with Prompt Caching!)
    # ------------------------------------------------------------------
    def submit_batch(self, model: str, items: list[tuple[str, str]], temperature: float = 0.25) -> dict[str, Any]:
        """Submit up to 10,000 `(game_id, prompt)` items to `/v1/messages/batches` (50% off)."""
        requests = [
            {
                "custom_id": re.sub(r"[^A-Za-z0-9_-]", "_", gid)[:64],
                "params": self._build_message_params(model, prompt, temperature=temperature),
            }
            for gid, prompt in items
        ]
        return self._request_json("POST", "messages/batches", payload={"requests": requests}, count_against_quota=False)

    def poll_batch(self, batch_id: str) -> dict[str, Any]:
        return self._request_json("GET", f"messages/batches/{batch_id}", count_against_quota=False)

    def parse_batch_jsonl(
        self,
        jsonl_text: str,
        model: str,
        id_map: dict[str, str] | None = None,
    ) -> tuple[dict[str, GenerationResult], dict[str, str]]:
        succeeded: dict[str, GenerationResult] = {}
        failed: dict[str, str] = {}
        for line in jsonl_text.splitlines():
            s = line.strip()
            if not s:
                continue
            row = json.loads(s)
            cid = str(row.get("custom_id") or "")
            gid = (id_map or {}).get(cid, cid)
            res = row.get("result") or {}
            if res.get("type") == "succeeded" and isinstance(res.get("message"), dict):
                try:
                    succeeded[gid] = self._parse_message_response(
                        res["message"], model=model, latency_ms=0, batch_mode=True
                    )
                except PipelineError as exc:
                    failed[gid] = str(exc)
            else:
                failed[gid] = f"Anthropic batch {res.get('type', 'error')}: {json.dumps(res)[:240]}"
        return succeeded, failed
