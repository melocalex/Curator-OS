"""
Strict v1 Dossier Schema Validator, Deterministic Structural Repairer,
and Evidence/Claim Auditor for Curator OS.

Core principles:
  - Raw model output is ALWAYS untrusted and preserved immutably in the ingestion envelope.
  - Deterministic repair fixes ONLY structural shape deviations (flat references array,
    Markdown [label](url) links, `source` -> `publication`, `user` -> `users`, bare strings
    in evidence arrays). It NEVER fabricates evidence or promotes claims to `verified`.
  - Unverified print-magazine scores, generic homepage URLs, exact YYYY-MM-01 dates without
    day-level proof, creator credits, passwords/cheats, and technical claims lacking
    item-level `source_ids` are quarantined (`unverified` / `pending_evidence`).
  - Public v1 dossier preserves the exact 11 required top-level keys with zero extra keys.
"""
from __future__ import annotations

import copy
import re
from dataclasses import dataclass, field
from typing import Any
from urllib.parse import urlparse

from .identity import PLAT_CANON, PLAT_YEAR_RANGE, VALID_RELATIONSHIPS, normalize_platform, utc_now_iso

REQUIRED_TOP_LEVEL_KEYS = (
    "schema_version",
    "language",
    "identity",
    "editorial",
    "development",
    "reception",
    "museum",
    "media",
    "related_games",
    "references",
    "quality",
)

V2_OPTIONAL_TOP_LEVEL_KEYS = (
    "localization_en",
    "ecosystem",
)

V21_REQUIRED_TOP_LEVEL_KEYS = (
    "schema_version",
    "identity",
    "entities",
    "discovery",
    "hardware_audio",
    "scores",
    "media",
    "related_games",
    "references",
    "quality",
    "locales",
)

V21_REQUIRED_LOCALES = ("pt-BR", "en")

V21_LOCALE_REQUIRED_KEYS = (
    "editorial",
    "development",
    "reception",
    "museum",
    "mystery_clues",
    "magazine_hooks",
    "brazil_context",
    "version_comparison",
)

REQUIRED_LOCALIZATION_EN_KEYS = (
    "headline",
    "short_description",
    "historical_narrative",
    "story_and_setting",
    "gameplay_analysis",
    "development_history",
    "technical_analysis",
    "critical_reception",
    "public_reception",
    "legacy",
    "historical_significance",
    "commonly_praised",
    "commonly_criticized",
    "trivia_en",
    "verified_facts_en",
)

REQUIRED_ECOSYSTEM_KEYS = (
    "entities",
    "discovery",
    "hardware_audio",
    "brazil_context",
    "version_comparison",
    "magazine_hooks",
)

REQUIRED_EDITORIAL_KEYS = (
    "headline",
    "short_description",
    "historical_narrative",
    "story_and_setting",
    "gameplay_analysis",
    "development_history",
    "technical_analysis",
    "critical_reception",
    "public_reception",
    "legacy",
)

REQUIRED_IDENTITY_KEYS = (
    "title",
    "original_title",
    "platform",
    "release_year",
    "region",
    "franchise",
    "alternate_titles",
    "genre",
    "developers",
    "publishers",
    "release_dates",
    "players_min",
    "players_max",
    "gameplay_modes",
)

REQUIRED_DEVELOPMENT_KEYS = (
    "historical_context",
    "known_creators",
    "technical_constraints",
    "design_decisions",
    "development_anecdotes",
    "regional_differences",
    "platform_differences",
)

REQUIRED_RECEPTION_KEYS = (
    "editorial_scores",
    "user_scores",
    "commonly_praised",
    "commonly_criticized",
    "contemporary_reception",
    "retrospective_reception",
    "community_sentiment",
    "overall_consensus",
)

REQUIRED_MUSEUM_KEYS = (
    "historical_significance",
    "historical_context",
    "timeline_events",
    "verified_facts",
    "trivia",
    "secrets_and_easter_eggs",
    "notable_technical_features",
    "suggested_exhibitions",
    "curator_journey_topics",
)

REQUIRED_MEDIA_KEYS = (
    "suggested_screenshots",
    "suggested_artwork",
    "official_trailer_urls",
    "interview_urls",
)

REQUIRED_REFERENCES_KEYS = (
    "sources",
    "editorial_source_ids",
    "development_source_ids",
    "reception_source_ids",
    "museum_source_ids",
)

REQUIRED_QUALITY_KEYS = (
    "research_completeness",
    "unverified_claims",
    "missing_information",
    "disputed_facts",
    "requires_manual_review",
)

VALID_VERIFICATION_STATUSES = frozenset(
    {"verified", "disputed", "unverified", "editorial_interpretation", "pending_evidence", "reported", "debunked"}
)

_MD_LINK_RE = re.compile(r"^\s*\[([^\]]+)\]\((https?://[^)\s]+)\)\s*$")
_MD_LINK_EMBED_RE = re.compile(r"\[([^\]]+)\]\((https?://[^)\s]+)\)")
_ISO_DATE_RE = re.compile(r"^(\d{4})(?:-(\d{2})(?:-(\d{2}))?)?$")


@dataclass
class ValidationIssue:
    severity: str  # "error" | "warning"
    code: str
    path: str
    message: str


@dataclass
class RepairResult:
    dossier: dict[str, Any]
    repairs: list[dict[str, str]] = field(default_factory=list)


@dataclass
class AuditReport:
    valid_schema: bool
    schema_errors: list[ValidationIssue] = field(default_factory=list)
    schema_warnings: list[ValidationIssue] = field(default_factory=list)
    repairs: list[dict[str, str]] = field(default_factory=list)
    quarantined_scores: list[dict[str, Any]] = field(default_factory=list)
    published_scores: list[dict[str, Any]] = field(default_factory=list)
    generic_urls: list[dict[str, str]] = field(default_factory=list)
    suspicious_dates: list[dict[str, str]] = field(default_factory=list)
    evidence_summary: dict[str, int] = field(default_factory=dict)
    requires_manual_review: bool = False


def extract_markdown_url(raw: Any) -> tuple[str | None, bool]:
    """
    If `raw` contains a Markdown link `[label](https://...)`, return `(bare_url, True)`.
    Otherwise return `(raw_str_or_none, False)`.
    """
    if raw is None:
        return None, False
    s = str(raw).strip()
    if not s:
        return None, False
    m = _MD_LINK_RE.match(s)
    if m:
        return m.group(2).strip(), True
    m2 = _MD_LINK_EMBED_RE.search(s)
    if m2:
        return m2.group(2).strip(), True
    return s, False


def is_valid_http_url(url: str | None) -> bool:
    if not url or not isinstance(url, str):
        return False
    if _MD_LINK_EMBED_RE.search(url):
        return False
    try:
        parsed = urlparse(url.strip())
    except ValueError:
        return False
    return parsed.scheme in ("http", "https") and bool(parsed.netloc) and "." in parsed.netloc


def is_generic_homepage_url(url: str | None) -> bool:
    """Detect root/generic homepage URLs (e.g. https://www.vgdb.com.br) that prove nothing specific."""
    if not is_valid_http_url(url):
        return False
    parsed = urlparse(str(url).strip())
    path = (parsed.path or "").strip("/")
    return path == "" and not parsed.query and not parsed.fragment


def normalize_url_key(url: str) -> str:
    parsed = urlparse(url.strip())
    host = parsed.netloc.lower()
    if host.startswith("www."):
        host = host[4:]
    path = parsed.path.rstrip("/")
    return f"{host}{path}?{parsed.query}".rstrip("?")


def _infer_source_type(url: str, title: str) -> str:
    low = (url + " " + title).lower()
    if "wikipedia.org" in low or "wikidata.org" in low:
        return "encyclopedia"
    if any(k in low for k in ("nintendolife", "famitsu", "ign.com", "gamespot", "eurogamer", "total!", "magazine")):
        return "review"
    if any(k in low for k in ("manual", "instruction booklet")):
        return "manual"
    if "interview" in low:
        return "interview"
    return "database"


def _make_short_title(text: str, max_words: int = 7) -> str:
    words = re.sub(r"\s+", " ", text.strip()).split()
    if not words:
        return ""
    head = " ".join(words[:max_words]).rstrip(".,;:")
    return head + ("..." if len(words) > max_words else "")


def _normalize_date_str(raw: Any) -> tuple[str | None, bool]:
    """Normalize noisy model dates like '1995-Q4', '1993?', '1992-00-00' -> valid ISO YYYY / YYYY-MM / YYYY-MM-DD."""
    if raw is None:
        return None, False
    s = str(raw).strip()
    if not s or s.lower() in ("null", "none", "unknown", "tba", "n/a", "0"):
        return None, True
    if _ISO_DATE_RE.match(s):
        return s, False
    m_ym = re.match(r"^(\d{4})-(\d{2})(?:-00)?$", s)
    if m_ym and 1 <= int(m_ym.group(2)) <= 12:
        return f"{m_ym.group(1)}-{m_ym.group(2)}", True
    m_y = re.search(r"\b(19[7-9]\d|20[0-2]\d)\b", s)
    if m_y:
        return m_y.group(1), True
    return None, True


def repair_dossier_structure(raw_dossier: dict[str, Any]) -> RepairResult:
    """
    Deterministic structural normalization for known LLM shape deviations.
    Supports v1.0, v2.0, and symmetric multi-level v2.1 (`locales["pt-BR"]` / `locales["en"]`).
    NEVER fabricates evidence, NEVER marks unverified claims as `verified`,
    and logs every repair explicitly.
    """
    doc = copy.deepcopy(raw_dossier) if isinstance(raw_dossier, dict) else {}
    repairs: list[dict[str, str]] = []

    def log(code: str, path: str, detail: str) -> None:
        repairs.append({"code": code, "path": path, "detail": detail})

    if str(doc.get("schema_version") or "") == "2.1" or ("locales" in doc and isinstance(doc.get("locales"), dict)):
        return _repair_v21_structure(doc, repairs, log)

    # Ensure top-level defaults without silently dropping unknown keys (validator will catch unknown keys)
    if "schema_version" not in doc:
        doc["schema_version"] = "1.0"
        log("missing_schema_version", "schema_version", "Defaulted missing schema_version to '1.0'")
    if "language" not in doc:
        doc["language"] = "pt-BR"
        log("missing_language", "language", "Defaulted missing language to 'pt-BR'")

    # 1. Repair `references`: flat array -> structured object
    raw_refs = doc.get("references")
    sources: list[dict[str, Any]] = []
    url_to_src_id: dict[str, str] = {}
    used_src_ids: set[str] = set()
    id_remap: dict[str, str] = {}

    def _remap_sids(sids: list[Any]) -> list[str]:
        return list(dict.fromkeys(id_remap.get(str(s), str(s)) for s in sids if s))

    def _register_source_obj(raw_s: dict[str, Any], idx: int, origin_path: str) -> str:
        sid = str(raw_s.get("id") or f"src_{idx + 1:03d}").strip()
        if sid in used_src_ids:
            base_sid = sid
            n = 2
            while f"{base_sid}_{n}" in used_src_ids:
                n += 1
            sid = f"{base_sid}_{n}"
            log("duplicate_source_id_renamed", origin_path, f"Renamed duplicate source id '{base_sid}' -> '{sid}'")

        raw_url = raw_s.get("url")
        clean_url, stripped = extract_markdown_url(raw_url)
        if stripped:
            log("markdown_link_stripped", f"{origin_path}.url", f"Extracted bare URL '{clean_url}' from Markdown link")

        title = str(raw_s.get("title") or raw_s.get("citation") or "").strip()
        publisher = str(raw_s.get("publisher") or "").strip()
        if not publisher and clean_url and is_valid_http_url(clean_url):
            publisher = urlparse(clean_url).netloc.replace("www.", "")
        pub_date = raw_s.get("publication_date")
        if pub_date is not None and not isinstance(pub_date, str):
            pub_date = str(pub_date)
        src_type = str(raw_s.get("source_type") or _infer_source_type(clean_url or "", title))

        src_obj = {
            "id": sid,
            "title": title,
            "publisher": publisher,
            "url": clean_url or "",
            "publication_date": pub_date,
            "source_type": src_type,
        }
        if raw_s.get("citation") and not raw_s.get("title"):
            log("reference_citation_to_title", origin_path, f"Mapped 'citation' to 'title' for source '{sid}'")
        sources.append(src_obj)
        used_src_ids.add(sid)
        if clean_url and is_valid_http_url(clean_url):
            url_to_src_id.setdefault(normalize_url_key(clean_url), sid)
        return sid

    if isinstance(raw_refs, list):
        log(
            "references_flat_array_to_object",
            "references",
            f"Converted flat references array ({len(raw_refs)} items) into structured v1 references object",
        )
        for i, item in enumerate(raw_refs):
            if isinstance(item, dict):
                _register_source_obj(item, i, f"references[{i}]")
            elif isinstance(item, str) and item.strip():
                clean_url, stripped = extract_markdown_url(item)
                _register_source_obj(
                    {"id": f"src_{i + 1:03d}", "title": item.strip(), "url": clean_url if is_valid_http_url(clean_url) else ""},
                    i,
                    f"references[{i}]",
                )
        doc["references"] = {
            "sources": sources,
            "editorial_source_ids": [],
            "development_source_ids": [],
            "reception_source_ids": [],
            "museum_source_ids": [],
        }
    elif isinstance(raw_refs, dict):
        raw_sources = raw_refs.get("sources")
        if isinstance(raw_sources, list):
            for i, item in enumerate(raw_sources):
                if isinstance(item, dict):
                    _register_source_obj(item, i, f"references.sources[{i}]")
        doc["references"] = {
            "sources": sources,
            "editorial_source_ids": list(raw_refs.get("editorial_source_ids") or []),
            "development_source_ids": list(raw_refs.get("development_source_ids") or []),
            "reception_source_ids": list(raw_refs.get("reception_source_ids") or []),
            "museum_source_ids": list(raw_refs.get("museum_source_ids") or []),
        }
    else:
        log("missing_references", "references", "Initialized empty structured references object")
        doc["references"] = {
            "sources": [],
            "editorial_source_ids": [],
            "development_source_ids": [],
            "reception_source_ids": [],
            "museum_source_ids": [],
        }

    # 2. Ensure identity defaults & preserve release_date precision
    ident = doc.get("identity")
    if not isinstance(ident, dict):
        ident = {}
        doc["identity"] = ident
        log("missing_identity", "identity", "Initialized empty identity object")
    # Strip explicit null internal-ID placeholders (non-null fabricated IDs remain caught by validator!)
    for null_id_key in ("game_id", "work_id", "release_id"):
        if null_id_key in ident and ident[null_id_key] is None:
            ident.pop(null_id_key, None)
            log("null_internal_id_removed", f"identity.{null_id_key}", f"Removed null placeholder '{null_id_key}'")
    # Map common LLM key synonyms without inventing values
    for old_k, new_k in (
        ("canonical_title", "title"),
        ("alternative_titles", "alternate_titles"),
        ("genres", "genre"),
        ("modes", "gameplay_modes"),
    ):
        if old_k in ident and not ident.get(new_k):
            ident[new_k] = ident.pop(old_k)
            log("identity_key_normalized", f"identity.{old_k}", f"Mapped '{old_k}' -> '{new_k}'")
    for k in ("alternate_titles", "genre", "developers", "publishers", "release_dates", "gameplay_modes"):
        if k not in ident or ident[k] is None:
            ident[k] = []
    for k in ("original_title", "release_year", "region", "franchise", "players_min", "players_max"):
        ident.setdefault(k, None)
    ident.setdefault("title", "")
    ident.setdefault("platform", "")
    # Normalize year 0 / non-int strings & noisy date formats
    if ident.get("release_year") in (0, "0", "", "unknown"):
        ident["release_year"] = None
        log("zero_year_normalized", "identity.release_year", "Normalized release_year 0/empty -> null")
    elif isinstance(ident.get("release_year"), str) and ident["release_year"].strip().isdigit():
        ident["release_year"] = int(ident["release_year"].strip())
    if isinstance(ident.get("release_dates"), list):
        for i, rd in enumerate(ident["release_dates"]):
            if isinstance(rd, dict) and "date" in rd:
                nd, chg = _normalize_date_str(rd.get("date"))
                if chg:
                    log("date_normalized", f"identity.release_dates[{i}].date", f"Normalized {rd.get('date')!r} -> {nd!r}")
                    rd["date"] = nd
    plat_label = str(ident.get("platform") or "")

    # 3. Ensure editorial keys exist (never pad text!)
    ed = doc.get("editorial")
    if not isinstance(ed, dict):
        ed = {}
        doc["editorial"] = ed
        log("missing_editorial", "editorial", "Initialized empty editorial object")
    for k in REQUIRED_EDITORIAL_KEYS:
        if k not in ed or ed[k] is None:
            ed[k] = ""

    # 4. Repair development arrays (bare strings -> evidence-aware objects, marked unverified!)
    dev = doc.get("development")
    if not isinstance(dev, dict):
        dev = {}
        doc["development"] = dev
        log("missing_development", "development", "Initialized empty development object")
    dev.setdefault("historical_context", "")

    # known_creators
    raw_creators = dev.get("known_creators")
    norm_creators: list[dict[str, Any]] = []
    if isinstance(raw_creators, list):
        for i, c in enumerate(raw_creators):
            if isinstance(c, dict):
                desc = str(c.get("description") or c.get("notes") or "").strip()
                if "notes" in c and "description" not in c:
                    log("creator_notes_to_description", f"development.known_creators[{i}]", "Mapped 'notes' to 'description'")
                sids = list(c.get("source_ids") or [])
                vstat = str(c.get("verification_status") or ("verified" if sids else "unverified"))
                norm_creators.append({
                    "name": str(c.get("name") or "").strip(),
                    "role": str(c.get("role") or "").strip(),
                    "description": desc,
                    "source_ids": sids,
                    "verification_status": vstat,
                })
            elif isinstance(c, str) and c.strip():
                log("bare_string_to_object", f"development.known_creators[{i}]", "Wrapped bare creator string as unverified object")
                norm_creators.append({
                    "name": c.strip(),
                    "role": "",
                    "description": "",
                    "source_ids": [],
                    "verification_status": "unverified",
                })
    dev["known_creators"] = norm_creators

    for arr_key in (
        "technical_constraints",
        "design_decisions",
        "development_anecdotes",
        "regional_differences",
        "platform_differences",
    ):
        raw_arr = dev.get(arr_key)
        out_arr: list[dict[str, Any]] = []
        if isinstance(raw_arr, list):
            for i, it in enumerate(raw_arr):
                if isinstance(it, dict):
                    sids = list(it.get("source_ids") or [])
                    out_arr.append({
                        "description": str(it.get("description") or it.get("text") or "").strip(),
                        "source_ids": sids,
                        "verification_status": str(it.get("verification_status") or ("verified" if sids else "unverified")),
                    })
                elif isinstance(it, str) and it.strip():
                    log(
                        "bare_string_to_object",
                        f"development.{arr_key}[{i}]",
                        f"Wrapped bare string in development.{arr_key} as unverified evidence object",
                    )
                    out_arr.append({
                        "description": it.strip(),
                        "source_ids": [],
                        "verification_status": "unverified",
                    })
        dev[arr_key] = out_arr

    # 5. Repair reception scores (`source` -> `publication`, `user` -> `users`, link URLs to `references.sources`)
    rec = doc.get("reception")
    if not isinstance(rec, dict):
        rec = {}
        doc["reception"] = rec
        log("missing_reception", "reception", "Initialized empty reception object")
    for k in ("commonly_praised", "commonly_criticized"):
        if not isinstance(rec.get(k), list):
            rec[k] = []
    for k in ("contemporary_reception", "retrospective_reception", "community_sentiment", "overall_consensus"):
        if rec.get(k) is None:
            rec[k] = ""

    def _repair_score_list(key: str, expected_review_type: str) -> list[dict[str, Any]]:
        raw_scores = rec.get(key)
        if not isinstance(raw_scores, list):
            return []
        repaired: list[dict[str, Any]] = []
        for i, sc in enumerate(raw_scores):
            if not isinstance(sc, dict):
                continue
            path = f"reception.{key}[{i}]"
            pub = str(sc.get("publication") or sc.get("source") or "").strip()
            if "source" in sc and "publication" not in sc:
                log("score_source_to_publication", path, f"Normalized 'source' -> 'publication' ({pub})")

            rtype = str(sc.get("review_type") or expected_review_type).strip().lower()
            if rtype == "user" and expected_review_type == "users":
                log("score_review_type_user_to_users", path, "Normalized review_type 'user' -> 'users'")
                rtype = "users"

            raw_url = sc.get("url")
            clean_url, stripped = extract_markdown_url(raw_url)
            if stripped:
                log("markdown_link_stripped", f"{path}.url", f"Extracted bare URL '{clean_url}' from Markdown link")

            sid = id_remap.get(str(sc.get("source_id") or "").strip(), str(sc.get("source_id") or "").strip())
            if not sid and clean_url and is_valid_http_url(clean_url):
                ukey = normalize_url_key(clean_url)
                if ukey in url_to_src_id:
                    sid = url_to_src_id[ukey]
                    log("score_url_linked_source_id", path, f"Linked score URL to existing source_id '{sid}'")
                else:
                    sid = _register_source_obj(
                        {
                            "id": f"src_score_{len(sources) + 1:03d}",
                            "title": f"{pub} ({ident.get('title', '')})",
                            "publisher": pub,
                            "url": clean_url,
                            "publication_date": sc.get("review_date"),
                            "source_type": "review" if expected_review_type == "editorial" else "community",
                        },
                        len(sources),
                        path,
                    )
                    log("score_url_promoted_to_source", path, f"Registered score URL as '{sid}' in references.sources")

            norm_sc: dict[str, Any] = {
                "publication": pub,
                "score": sc.get("score"),
                "scale": sc.get("scale"),
                "normalized_100": sc.get("normalized_100"),
                "review_type": rtype,
                "platform": str(sc.get("platform") or plat_label).strip(),
                "review_date": sc.get("review_date"),
                "source_id": sid,
            }
            if clean_url:
                norm_sc["url"] = clean_url
            if "rating_count" in sc:
                norm_sc["rating_count"] = sc.get("rating_count")
            if "edition" in sc:
                norm_sc["edition"] = sc.get("edition")
            repaired.append(norm_sc)
        return repaired

    rec["editorial_scores"] = _repair_score_list("editorial_scores", "editorial")
    rec["user_scores"] = _repair_score_list("user_scores", "users")

    # 6. Repair museum arrays
    mus = doc.get("museum")
    if not isinstance(mus, dict):
        mus = {}
        doc["museum"] = mus
        log("missing_museum", "museum", "Initialized empty museum object")
    mus.setdefault("historical_significance", "")
    mus.setdefault("historical_context", "")

    # timeline_events (`event` -> `title`/`description` + `date` + `source_ids`)
    raw_tl = mus.get("timeline_events")
    norm_tl: list[dict[str, Any]] = []
    if isinstance(raw_tl, list):
        for i, ev in enumerate(raw_tl):
            if isinstance(ev, dict):
                desc = str(ev.get("description") or ev.get("event") or "").strip()
                title = str(ev.get("title") or _make_short_title(desc)).strip()
                if "event" in ev and "description" not in ev:
                    log("timeline_event_key_normalized", f"museum.timeline_events[{i}]", "Mapped 'event' -> 'title'/'description'")
                sids = list(ev.get("source_ids") or [])
                norm_tl.append({
                    "date": ev.get("date"),
                    "year": ev.get("year"),
                    "title": title,
                    "description": desc,
                    "source_ids": sids,
                    "verification_status": str(ev.get("verification_status") or ("verified" if sids else "unverified")),
                })
    mus["timeline_events"] = norm_tl

    for arr_key in ("verified_facts", "trivia", "secrets_and_easter_eggs", "notable_technical_features"):
        raw_arr = mus.get(arr_key)
        out_arr = []
        if isinstance(raw_arr, list):
            for i, it in enumerate(raw_arr):
                if isinstance(it, dict):
                    sids = list(it.get("source_ids") or [])
                    desc = str(it.get("description") or "").strip()
                    title = str(it.get("title") or _make_short_title(desc)).strip()
                    entry_obj: dict[str, Any] = {
                        "title": title,
                        "description": desc,
                        "source_ids": sids,
                        "verification_status": str(it.get("verification_status") or ("verified" if sids else "unverified")),
                    }
                    if arr_key == "secrets_and_easter_eggs":
                        entry_obj["spoiler"] = bool(it.get("spoiler", True))
                        entry_obj["edition_scope"] = str(it.get("edition_scope") or plat_label).strip()
                    out_arr.append(entry_obj)
                elif isinstance(it, str) and it.strip():
                    log(
                        "bare_string_to_object",
                        f"museum.{arr_key}[{i}]",
                        f"Wrapped bare string in museum.{arr_key} as unverified object (never auto-verified)",
                    )
                    entry_obj = {
                        "title": _make_short_title(it.strip()),
                        "description": it.strip(),
                        "source_ids": [],
                        "verification_status": "unverified",
                    }
                    if arr_key == "secrets_and_easter_eggs":
                        entry_obj["spoiler"] = True
                        entry_obj["edition_scope"] = plat_label
                    out_arr.append(entry_obj)
        mus[arr_key] = out_arr

    for arr_key in ("suggested_exhibitions", "curator_journey_topics"):
        raw_arr = mus.get(arr_key)
        out_arr = []
        if isinstance(raw_arr, list):
            for i, it in enumerate(raw_arr):
                if isinstance(it, dict):
                    out_arr.append({
                        "title": str(it.get("title") or "").strip(),
                        "description": str(it.get("description") or "").strip(),
                    })
                elif isinstance(it, str) and it.strip():
                    log("bare_string_to_object", f"museum.{arr_key}[{i}]", f"Wrapped bare string in museum.{arr_key} as title/description object")
                    out_arr.append({"title": it.strip(), "description": ""})
        mus[arr_key] = out_arr

    # 7. Repair media arrays & strip Markdown links from URL lists
    med = doc.get("media")
    if not isinstance(med, dict):
        med = {}
        doc["media"] = med
        log("missing_media", "media", "Initialized empty media object")

    for arr_key in ("suggested_screenshots", "suggested_artwork"):
        raw_arr = med.get(arr_key)
        out_arr = []
        if isinstance(raw_arr, list):
            for i, it in enumerate(raw_arr):
                if isinstance(it, dict):
                    clean_url, stripped = extract_markdown_url(it.get("source_url"))
                    if stripped:
                        log("markdown_link_stripped", f"media.{arr_key}[{i}].source_url", f"Stripped Markdown link -> '{clean_url}'")
                    out_arr.append({
                        "description": str(it.get("description") or "").strip(),
                        "game_version": str(it.get("game_version") or plat_label).strip(),
                        "source_url": clean_url,
                    })
                elif isinstance(it, str) and it.strip():
                    log("bare_string_to_object", f"media.{arr_key}[{i}]", f"Wrapped bare media string in media.{arr_key}")
                    out_arr.append({
                        "description": it.strip(),
                        "game_version": plat_label,
                        "source_url": None,
                    })
        med[arr_key] = out_arr

    for url_arr_key in ("official_trailer_urls", "interview_urls"):
        raw_urls = med.get(url_arr_key)
        out_urls: list[str] = []
        if isinstance(raw_urls, list):
            for i, u in enumerate(raw_urls):
                clean_url, stripped = extract_markdown_url(u)
                if stripped:
                    log("markdown_link_stripped", f"media.{url_arr_key}[{i}]", f"Stripped Markdown link -> '{clean_url}'")
                if clean_url:
                    out_urls.append(clean_url)
        med[url_arr_key] = out_urls

    # 8. Ensure related_games is a list
    if not isinstance(doc.get("related_games"), list):
        doc["related_games"] = []
        log("missing_related_games", "related_games", "Initialized empty related_games list")

    # 9. Ensure quality object exists
    qual = doc.get("quality")
    if not isinstance(qual, dict):
        doc["quality"] = {
            "research_completeness": "partial",
            "unverified_claims": [],
            "missing_information": [],
            "disputed_facts": [],
            "requires_manual_review": True,
        }
        log("missing_quality_object", "quality", "Initialized missing quality block with requires_manual_review=True")
    else:
        qual.setdefault("research_completeness", "partial")
        for k in ("unverified_claims", "missing_information", "disputed_facts"):
            if not isinstance(qual.get(k), list):
                qual[k] = []
        qual.setdefault("requires_manual_review", False)

    # 10. Repair v2.0 bilingual localization_en & ecosystem blocks when present or schema_version == '2.0'
    if str(doc.get("schema_version")) == "2.0" or "localization_en" in doc or "ecosystem" in doc:
        loc_en = doc.get("localization_en")
        if not isinstance(loc_en, dict):
            loc_en = {}
            doc["localization_en"] = loc_en
        for lk in (
            "headline", "short_description", "historical_narrative", "story_and_setting",
            "gameplay_analysis", "development_history", "technical_analysis",
            "critical_reception", "public_reception", "legacy", "historical_significance",
        ):
            if loc_en.get(lk) is None:
                loc_en[lk] = ""
        for lk in ("commonly_praised", "commonly_criticized", "trivia_en", "verified_facts_en"):
            if not isinstance(loc_en.get(lk), list):
                loc_en[lk] = []

        eco = doc.get("ecosystem")
        if not isinstance(eco, dict):
            eco = {}
            doc["ecosystem"] = eco
        ent = eco.get("entities")
        if not isinstance(ent, dict):
            ent = {"studios": [], "creators": []}
        ent.setdefault("studios", [])
        ent.setdefault("creators", [])
        eco["entities"] = ent

        disc = eco.get("discovery")
        if not isinstance(disc, dict):
            disc = {}
        disc.setdefault("session_length", None)
        disc.setdefault("difficulty_curve", None)
        disc.setdefault("multiplayer_mode", None)
        disc.setdefault("mystery_clues_pt", [])
        disc.setdefault("mystery_clues_en", [])
        eco["discovery"] = disc

        hw = eco.get("hardware_audio")
        if not isinstance(hw, dict):
            hw = {}
        hw.setdefault("hardware_techniques", [])
        hw.setdefault("sound_chip", None)
        hw.setdefault("composers", [])
        hw.setdefault("audio_highlight_pt", "")
        hw.setdefault("audio_highlight_en", "")
        eco["hardware_audio"] = hw

        eco.setdefault("brazil_context", None)
        eco.setdefault("version_comparison", None)

        mag = eco.get("magazine_hooks")
        if not isinstance(mag, dict):
            mag = {}
        mag.setdefault("pull_quote_pt", "")
        mag.setdefault("pull_quote_en", "")
        mag.setdefault("era_tags", [])
        mag.setdefault("thematic_tags", [])
        eco["magazine_hooks"] = mag

    return RepairResult(dossier=doc, repairs=repairs)


def _repair_v21_structure(
    doc: dict[str, Any],
    repairs: list[dict[str, str]],
    log: Any,
) -> RepairResult:
    """Deterministic structural normalization for symmetric multi-level v2.1 dossiers."""
    doc["schema_version"] = "2.1"

    # References
    raw_refs = doc.get("references")
    sources: list[dict[str, Any]] = []
    used_ids: set[str] = set()
    url_to_id: dict[str, str] = {}
    id_remap: dict[str, str] = {}

    def _reg_src(raw_s: dict[str, Any], idx: int, p: str) -> str:
        sid = str(raw_s.get("id") or f"src_{idx + 1:03d}").strip()
        clean_url, stripped = extract_markdown_url(raw_s.get("url"))
        if stripped:
            log("markdown_link_stripped", f"{p}.url", f"Extracted bare URL '{clean_url}'")
        # Deduplicate identical normalized URLs cleanly without losing source_id mappings
        if clean_url and is_valid_http_url(clean_url):
            uk = normalize_url_key(clean_url)
            if uk in url_to_id:
                existing_sid = url_to_id[uk]
                if sid != existing_sid:
                    id_remap[sid] = existing_sid
                log("duplicate_source_url_deduped", f"{p}.url", f"Deduplicated URL '{clean_url}' -> '{existing_sid}'")
                return existing_sid
        if sid in used_ids:
            n = 2
            while f"{sid}_{n}" in used_ids:
                n += 1
            sid = f"{sid}_{n}"
            log("duplicate_source_id_renamed", p, f"Renamed duplicate source id -> '{sid}'")
        title = str(raw_s.get("title") or raw_s.get("citation") or "").strip()
        pub = str(raw_s.get("publisher") or "").strip()
        if not pub and clean_url and is_valid_http_url(clean_url):
            pub = urlparse(clean_url).netloc.replace("www.", "")
        sources.append({
            "id": sid,
            "title": title,
            "publisher": pub,
            "url": clean_url or "",
            "publication_date": raw_s.get("publication_date"),
            "source_type": str(raw_s.get("source_type") or _infer_source_type(clean_url or "", title)),
        })
        used_ids.add(sid)
        if clean_url and is_valid_http_url(clean_url):
            url_to_id[normalize_url_key(clean_url)] = sid
        return sid

    if isinstance(raw_refs, list):
        log("references_flat_array_to_object", "references", "Converted flat references array to object")
        for i, it in enumerate(raw_refs):
            if isinstance(it, dict):
                _reg_src(it, i, f"references[{i}]")
        doc["references"] = {
            "sources": sources,
            "editorial_source_ids": [],
            "development_source_ids": [],
            "reception_source_ids": [],
            "museum_source_ids": [],
        }
    elif isinstance(raw_refs, dict):
        for i, it in enumerate(raw_refs.get("sources") or []):
            if isinstance(it, dict):
                _reg_src(it, i, f"references.sources[{i}]")
        doc["references"] = {
            "sources": sources,
            "editorial_source_ids": list(raw_refs.get("editorial_source_ids") or []),
            "development_source_ids": list(raw_refs.get("development_source_ids") or []),
            "reception_source_ids": list(raw_refs.get("reception_source_ids") or []),
            "museum_source_ids": list(raw_refs.get("museum_source_ids") or []),
        }
    else:
        doc["references"] = {
            "sources": [],
            "editorial_source_ids": [],
            "development_source_ids": [],
            "reception_source_ids": [],
            "museum_source_ids": [],
        }

    def _remap_sids(sids: list[Any]) -> list[str]:
        return list(dict.fromkeys(id_remap.get(str(s), str(s)) for s in sids if s))

    for sec_k in ("editorial_source_ids", "development_source_ids", "reception_source_ids", "museum_source_ids"):
        doc["references"][sec_k] = _remap_sids(doc["references"].get(sec_k) or [])

    # Identity
    ident = doc.get("identity") if isinstance(doc.get("identity"), dict) else {}
    doc["identity"] = ident
    for null_id_key in ("game_id", "work_id", "release_id"):
        if null_id_key in ident and ident[null_id_key] is None:
            ident.pop(null_id_key, None)
    for k in ("alternate_titles", "genre", "developers", "publishers", "release_dates", "gameplay_modes"):
        if not isinstance(ident.get(k), list):
            ident[k] = []
    for k in ("original_title", "release_year", "region", "franchise", "players_min", "players_max"):
        ident.setdefault(k, None)
    ident.setdefault("title", "")
    ident.setdefault("platform", "")
    if ident.get("release_year") in (0, "0", "", "unknown"):
        ident["release_year"] = None
        log("zero_year_normalized", "identity.release_year", "Normalized release_year 0 -> null")
    elif isinstance(ident.get("release_year"), str) and ident["release_year"].strip().isdigit():
        ident["release_year"] = int(ident["release_year"].strip())
    for i, rd in enumerate(ident.get("release_dates") or []):
        if isinstance(rd, dict) and "date" in rd:
            nd, chg = _normalize_date_str(rd.get("date"))
            if chg:
                log("date_normalized", f"identity.release_dates[{i}].date", f"Normalized {rd.get('date')!r} -> {nd!r}")
                rd["date"] = nd
    plat_label = str(ident.get("platform") or "")

    # Language-neutral top-level blocks
    ent = doc.get("entities") if isinstance(doc.get("entities"), dict) else {}
    ent.setdefault("studios", [])
    ent.setdefault("creators", [])
    doc["entities"] = ent

    disc = doc.get("discovery") if isinstance(doc.get("discovery"), dict) else {}
    disc.setdefault("session_length", None)
    disc.setdefault("difficulty_curve", None)
    disc.setdefault("multiplayer_mode", None)
    doc["discovery"] = disc

    hw = doc.get("hardware_audio") if isinstance(doc.get("hardware_audio"), dict) else {}
    hw.setdefault("sound_chip", None)
    hw.setdefault("composers", [])
    hw.setdefault("hardware_techniques", [])
    doc["hardware_audio"] = hw

    # Language-neutral scores
    sc_blk = doc.get("scores") if isinstance(doc.get("scores"), dict) else {}
    for skey, exp_rt in (("editorial_scores", "editorial"), ("user_scores", "users")):
        repaired_sc = []
        for i, sc in enumerate(sc_blk.get(skey) or []):
            if not isinstance(sc, dict):
                continue
            pub = str(sc.get("publication") or sc.get("source") or "").strip()
            rtype = str(sc.get("review_type") or exp_rt).strip().lower()
            if rtype == "user" and exp_rt == "users":
                rtype = "users"
            clean_url, _ = extract_markdown_url(sc.get("url"))
            sid = id_remap.get(str(sc.get("source_id") or "").strip(), str(sc.get("source_id") or "").strip())
            if not sid and clean_url and is_valid_http_url(clean_url):
                uk = normalize_url_key(clean_url)
                sid = url_to_id.get(uk) or _reg_src(
                    {"id": f"src_score_{len(sources) + 1:03d}", "title": f"{pub} ({ident.get('title', '')})", "publisher": pub, "url": clean_url},
                    len(sources),
                    f"scores.{skey}[{i}]",
                )
            rdate, _ = _normalize_date_str(sc.get("review_date"))
            out_sc = {
                "publication": pub,
                "score": sc.get("score"),
                "scale": sc.get("scale"),
                "normalized_100": sc.get("normalized_100"),
                "review_type": rtype,
                "platform": str(sc.get("platform") or plat_label).strip(),
                "review_date": rdate,
                "source_id": sid,
            }
            if clean_url:
                out_sc["url"] = clean_url
            if "rating_count" in sc:
                out_sc["rating_count"] = sc.get("rating_count")
            repaired_sc.append(out_sc)
        sc_blk[skey] = repaired_sc
    doc["scores"] = sc_blk

    # Media
    med = doc.get("media") if isinstance(doc.get("media"), dict) else {}
    for k in REQUIRED_MEDIA_KEYS:
        if not isinstance(med.get(k), list):
            med[k] = []
    doc["media"] = med

    if not isinstance(doc.get("related_games"), list):
        doc["related_games"] = []

    qual = doc.get("quality") if isinstance(doc.get("quality"), dict) else {}
    qual.setdefault("research_completeness", "partial")
    for k in ("unverified_claims", "missing_information", "disputed_facts"):
        if not isinstance(qual.get(k), list):
            qual[k] = []
    qual.setdefault("requires_manual_review", False)
    doc["quality"] = qual

    # Symmetrical locales["pt-BR"] and locales["en"]
    locs = doc.get("locales") if isinstance(doc.get("locales"), dict) else {}
    doc["locales"] = locs
    for loc_code in V21_REQUIRED_LOCALES:
        lb = locs.get(loc_code) if isinstance(locs.get(loc_code), dict) else {}
        locs[loc_code] = lb

        ed = lb.get("editorial") if isinstance(lb.get("editorial"), dict) else {}
        for ek in REQUIRED_EDITORIAL_KEYS:
            if ed.get(ek) is None:
                ed[ek] = ""
        lb["editorial"] = ed

        dv = lb.get("development") if isinstance(lb.get("development"), dict) else {}
        dv.setdefault("historical_context", "")
        for ak in ("known_creators", "technical_constraints", "design_decisions", "development_anecdotes", "regional_differences", "platform_differences"):
            raw_a = dv.get(ak) if isinstance(dv.get(ak), list) else []
            norm_a = []
            for item in raw_a:
                if isinstance(item, dict):
                    sids = _remap_sids(list(item.get("source_ids") or []))
                    obj = dict(item)
                    obj.setdefault("description", str(item.get("notes") or "").strip())
                    obj["source_ids"] = sids
                    obj["verification_status"] = str(item.get("verification_status") or ("verified" if sids else "unverified"))
                    norm_a.append(obj)
                elif isinstance(item, str) and item.strip():
                    norm_a.append({"description": item.strip(), "source_ids": [], "verification_status": "unverified"})
            dv[ak] = norm_a
        lb["development"] = dv

        rc = lb.get("reception") if isinstance(lb.get("reception"), dict) else {}
        for k in ("commonly_praised", "commonly_criticized"):
            if not isinstance(rc.get(k), list):
                rc[k] = []
        for k in ("contemporary_reception", "retrospective_reception", "community_sentiment", "overall_consensus"):
            if rc.get(k) is None:
                rc[k] = ""
        lb["reception"] = rc

        ms = lb.get("museum") if isinstance(lb.get("museum"), dict) else {}
        ms.setdefault("historical_significance", "")
        ms.setdefault("historical_context", "")
        for ak in ("timeline_events", "verified_facts", "trivia", "secrets_and_easter_eggs", "notable_technical_features"):
            raw_a = ms.get(ak) if isinstance(ms.get(ak), list) else []
            norm_a = []
            for item in raw_a:
                if isinstance(item, dict):
                    sids = _remap_sids(list(item.get("source_ids") or []))
                    desc = str(item.get("description") or item.get("event") or "").strip()
                    obj = dict(item)
                    obj["title"] = str(item.get("title") or _make_short_title(desc)).strip()
                    obj["description"] = desc
                    obj["source_ids"] = sids
                    obj["verification_status"] = str(item.get("verification_status") or ("verified" if sids else "unverified"))
                    if ak == "secrets_and_easter_eggs":
                        obj["spoiler"] = bool(item.get("spoiler", True))
                        obj["edition_scope"] = str(item.get("edition_scope") or plat_label).strip()
                    norm_a.append(obj)
                elif isinstance(item, str) and item.strip():
                    obj = {"title": _make_short_title(item.strip()), "description": item.strip(), "source_ids": [], "verification_status": "unverified"}
                    if ak == "secrets_and_easter_eggs":
                        obj["spoiler"] = True
                        obj["edition_scope"] = plat_label
                    norm_a.append(obj)
            ms[ak] = norm_a
        for ak in ("suggested_exhibitions", "curator_journey_topics"):
            raw_a = ms.get(ak) if isinstance(ms.get(ak), list) else []
            ms[ak] = [
                it if isinstance(it, dict) else {"title": str(it).strip(), "description": ""}
                for it in raw_a if it
            ]
        lb["museum"] = ms

        if not isinstance(lb.get("mystery_clues"), list):
            lb["mystery_clues"] = []
        mh = lb.get("magazine_hooks") if isinstance(lb.get("magazine_hooks"), dict) else {}
        mh.setdefault("pull_quote", "")
        mh.setdefault("era_tags", [])
        mh.setdefault("thematic_tags", [])
        lb["magazine_hooks"] = mh
        lb.setdefault("brazil_context", None)
        lb.setdefault("version_comparison", None)
        lb.setdefault("audio_highlight", "")

    return RepairResult(dossier=doc, repairs=repairs)


def validate_dossier_schema(doc: dict[str, Any]) -> tuple[list[ValidationIssue], list[ValidationIssue]]:
    """
    Strict v1 JSON schema validation.
    Returns `(errors, warnings)`.
    """
    errors: list[ValidationIssue] = []
    warnings: list[ValidationIssue] = []

    def err(code: str, path: str, msg: str) -> None:
        errors.append(ValidationIssue("error", code, path, msg))

    def warn(code: str, path: str, msg: str) -> None:
        warnings.append(ValidationIssue("warning", code, path, msg))

    if not isinstance(doc, dict):
        err("root_not_object", "$", "Dossier root must be a JSON object")
        return errors, warnings

    # Top-level key contract (v1.0 = exact 11 keys; v2.0 adds localization_en/ecosystem; v2.1 = symmetric locales)
    sv = str(doc.get("schema_version") or "")
    if sv == "2.1":
        return _validate_v21_schema(doc, errors, warnings, err, warn)
    allowed_top = set(REQUIRED_TOP_LEVEL_KEYS)
    if sv == "2.0":
        allowed_top.update(V2_OPTIONAL_TOP_LEVEL_KEYS)
    for k in REQUIRED_TOP_LEVEL_KEYS:
        if k not in doc:
            err("missing_required_key", k, f"Missing required top-level key '{k}'")
    for k in doc:
        if k not in allowed_top:
            err("extra_top_level_key", k, f"Unrequested top-level key '{k}' violates {sv or 'v1'} contract")

    if sv not in ("1.0", "1.1", "2.0", "2.1"):
        err("invalid_schema_version", "schema_version", f"Unsupported schema_version: {doc.get('schema_version')!r}")

    # References validation
    refs = doc.get("references")
    valid_src_ids: set[str] = set()
    seen_urls: dict[str, str] = {}
    if not isinstance(refs, dict):
        err("references_not_object", "references", "references must be an object with 'sources' and section source_id lists")
    else:
        for rk in REQUIRED_REFERENCES_KEYS:
            if rk not in refs:
                err("missing_references_key", f"references.{rk}", f"Missing references.{rk}")
            elif not isinstance(refs[rk], list):
                err("wrong_section_type", f"references.{rk}", f"references.{rk} must be an array")
        if isinstance(refs.get("sources"), list):
            for i, s in enumerate(refs["sources"]):
                spath = f"references.sources[{i}]"
                if not isinstance(s, dict):
                    err("wrong_section_type", spath, "Source entry must be an object")
                    continue
                sid = str(s.get("id") or "").strip()
                if not sid:
                    err("empty_source_id", f"{spath}.id", "Source id must be non-empty")
                elif sid in valid_src_ids:
                    err("duplicate_source_id", f"{spath}.id", f"Duplicate source id '{sid}'")
                else:
                    valid_src_ids.add(sid)

                url = s.get("url")
                if url:
                    if _MD_LINK_EMBED_RE.search(str(url)):
                        err("markdown_url_in_json", f"{spath}.url", "URL field contains Markdown link instead of bare URL")
                    elif not is_valid_http_url(str(url)):
                        err("invalid_url", f"{spath}.url", f"Invalid HTTP(S) URL: {url!r}")
                    else:
                        ukey = normalize_url_key(str(url))
                        if ukey in seen_urls:
                            err("duplicate_source_url", f"{spath}.url", f"Duplicate source URL already used by '{seen_urls[ukey]}'")
                        else:
                            seen_urls[ukey] = sid
                        if is_generic_homepage_url(str(url)):
                            warn("generic_homepage_url", f"{spath}.url", f"Generic root homepage URL '{url}' cannot verify specific claims")

        for sec_k in ("editorial_source_ids", "development_source_ids", "reception_source_ids", "museum_source_ids"):
            if isinstance(refs.get(sec_k), list):
                for j, sid in enumerate(refs[sec_k]):
                    if sid not in valid_src_ids:
                        err("unresolved_source_id", f"references.{sec_k}[{j}]", f"Source ID '{sid}' does not exist in references.sources")

    # Identity validation
    ident = doc.get("identity")
    plat_canon = ""
    if not isinstance(ident, dict):
        err("wrong_section_type", "identity", "identity must be an object")
    else:
        for ik in REQUIRED_IDENTITY_KEYS:
            if ik not in ident:
                err("missing_identity_key", f"identity.{ik}", f"Missing identity.{ik}")
        for forbidden in ("game_id", "work_id", "release_id"):
            if forbidden in ident and ident[forbidden] is not None:
                err("fabricated_internal_id", f"identity.{forbidden}", f"Model output must never fabricate '{forbidden}'")
        raw_plat = str(ident.get("platform") or "").strip()
        plat_canon = normalize_platform(raw_plat)
        if not raw_plat or plat_canon not in set(PLAT_CANON.values()):
            err("invalid_platform", "identity.platform", f"Unrecognized platform identity: {raw_plat!r}")

        yr = ident.get("release_year")
        if yr is not None:
            if not isinstance(yr, int) or yr < 1970 or yr > 2026:
                err("implausible_release_year", "identity.release_year", f"Implausible release_year: {yr!r}")
            elif plat_canon in PLAT_YEAR_RANGE:
                lo, hi = PLAT_YEAR_RANGE[plat_canon]
                if yr < lo or yr > hi:
                    err(
                        "implausible_platform_year",
                        "identity.release_year",
                        f"Release year {yr} outside commercial window {lo}-{hi} for platform '{plat_canon}'",
                    )

        if isinstance(ident.get("release_dates"), list):
            for i, rd in enumerate(ident["release_dates"]):
                if isinstance(rd, dict) and rd.get("date"):
                    dstr = str(rd["date"]).strip()
                    m = _ISO_DATE_RE.match(dstr)
                    if not m:
                        err("invalid_date_format", f"identity.release_dates[{i}].date", f"Invalid ISO date: {dstr!r}")
                    else:
                        dy = int(m.group(1))
                        dm = int(m.group(2)) if m.group(2) else None
                        dd = int(m.group(3)) if m.group(3) else None
                        if dy < 1970 or dy > 2026 or (dm and not 1 <= dm <= 12) or (dd and not 1 <= dd <= 31):
                            err("implausible_date", f"identity.release_dates[{i}].date", f"Implausible calendar date: {dstr!r}")
                        elif dd == 1:
                            warn(
                                "unverified_first_of_month_date",
                                f"identity.release_dates[{i}].date",
                                f"Date '{dstr}' uses day -01; verify exact day precision vs month-only source",
                            )

    # Editorial validation
    ed = doc.get("editorial")
    if not isinstance(ed, dict):
        err("wrong_section_type", "editorial", "editorial must be an object")
    else:
        for ek in REQUIRED_EDITORIAL_KEYS:
            if ek not in ed:
                err("missing_editorial_key", f"editorial.{ek}", f"Missing editorial.{ek}")
            elif not isinstance(ed[ek], str):
                err("wrong_section_type", f"editorial.{ek}", f"editorial.{ek} must be a string")

    # Development & Museum item-level source_ids and false-verified check
    def _check_evidence_array(parent: dict[str, Any], key: str, prefix: str) -> None:
        arr = parent.get(key)
        if not isinstance(arr, list):
            err("wrong_section_type", f"{prefix}.{key}", f"{prefix}.{key} must be an array")
            return
        for i, item in enumerate(arr):
            ipath = f"{prefix}.{key}[{i}]"
            if not isinstance(item, dict):
                err("bare_string_evidence_item", ipath, f"Evidence item in {prefix}.{key} must be a structured object")
                continue
            sids = item.get("source_ids")
            if not isinstance(sids, list):
                err("missing_source_ids", f"{ipath}.source_ids", "Evidence item missing source_ids list")
                sids = []
            for j, sid in enumerate(sids):
                if sid not in valid_src_ids:
                    err("unresolved_source_id", f"{ipath}.source_ids[{j}]", f"Unresolved source_id '{sid}'")
            vstat = item.get("verification_status")
            if vstat is not None and vstat not in VALID_VERIFICATION_STATUSES:
                err("invalid_verification_status", f"{ipath}.verification_status", f"Invalid verification_status: {vstat!r}")
            if vstat == "verified" and not sids:
                err(
                    "false_verified_label",
                    f"{ipath}.verification_status",
                    "Item cannot be labeled 'verified' without at least one resolving source_id",
                )

    dev = doc.get("development")
    if not isinstance(dev, dict):
        err("wrong_section_type", "development", "development must be an object")
    else:
        for dk in REQUIRED_DEVELOPMENT_KEYS:
            if dk not in dev:
                err("missing_development_key", f"development.{dk}", f"Missing development.{dk}")
        for ak in (
            "known_creators",
            "technical_constraints",
            "design_decisions",
            "development_anecdotes",
            "regional_differences",
            "platform_differences",
        ):
            if ak in dev:
                _check_evidence_array(dev, ak, "development")

    mus = doc.get("museum")
    if not isinstance(mus, dict):
        err("wrong_section_type", "museum", "museum must be an object")
    else:
        for mk in REQUIRED_MUSEUM_KEYS:
            if mk not in mus:
                err("missing_museum_key", f"museum.{mk}", f"Missing museum.{mk}")
        for ak in ("timeline_events", "verified_facts", "trivia", "secrets_and_easter_eggs", "notable_technical_features"):
            if ak in mus:
                _check_evidence_array(mus, ak, "museum")

    # Reception score validation
    rec = doc.get("reception")
    if not isinstance(rec, dict):
        err("wrong_section_type", "reception", "reception must be an object")
    else:
        for rk in REQUIRED_RECEPTION_KEYS:
            if rk not in rec:
                err("missing_reception_key", f"reception.{rk}", f"Missing reception.{rk}")
        for skey, exp_rt in (("editorial_scores", "editorial"), ("user_scores", "users")):
            slist = rec.get(skey)
            if not isinstance(slist, list):
                err("wrong_section_type", f"reception.{skey}", f"reception.{skey} must be an array")
                continue
            for i, sc in enumerate(slist):
                spath = f"reception.{skey}[{i}]"
                if not isinstance(sc, dict):
                    err("wrong_section_type", spath, "Score entry must be an object")
                    continue
                if not sc.get("publication"):
                    err("missing_publication", f"{spath}.publication", "Score must include 'publication'")
                if sc.get("review_type") != exp_rt:
                    err("invalid_review_type", f"{spath}.review_type", f"Expected review_type '{exp_rt}', got {sc.get('review_type')!r}")
                score_val = sc.get("score")
                scale_val = sc.get("scale")
                norm_val = sc.get("normalized_100")
                if score_val is not None or scale_val is not None:
                    if not isinstance(score_val, (int, float)) or not isinstance(scale_val, (int, float)):
                        err("invalid_score_unit", spath, f"Non-numeric score/scale: {score_val!r}/{scale_val!r}")
                    elif scale_val <= 0 or score_val < 0 or score_val > scale_val:
                        err("invalid_score_range", spath, f"Score {score_val} out of range for scale {scale_val}")
                    elif norm_val is not None:
                        expected_norm = round((float(score_val) / float(scale_val)) * 100.0)
                        if not isinstance(norm_val, (int, float)) or abs(float(norm_val) - expected_norm) > 1.5:
                            err(
                                "score_normalization_mismatch",
                                f"{spath}.normalized_100",
                                f"normalized_100={norm_val} does not match {score_val}/{scale_val} (~{expected_norm})",
                            )
                sid = str(sc.get("source_id") or "").strip()
                if sid and sid not in valid_src_ids:
                    err("unresolved_source_id", f"{spath}.source_id", f"Score source_id '{sid}' not found in references.sources")
                if sc.get("url") and _MD_LINK_EMBED_RE.search(str(sc["url"])):
                    err("markdown_url_in_json", f"{spath}.url", "Score URL contains Markdown link")

    # Media validation
    med = doc.get("media")
    if not isinstance(med, dict):
        err("wrong_section_type", "media", "media must be an object")
    else:
        for mk in REQUIRED_MEDIA_KEYS:
            if mk not in med:
                err("missing_media_key", f"media.{mk}", f"Missing media.{mk}")
        for uk in ("official_trailer_urls", "interview_urls"):
            if isinstance(med.get(uk), list):
                for i, u in enumerate(med[uk]):
                    if _MD_LINK_EMBED_RE.search(str(u)):
                        err("markdown_url_in_json", f"media.{uk}[{i}]", "Media URL contains Markdown link")
                    elif not is_valid_http_url(str(u)):
                        err("invalid_url", f"media.{uk}[{i}]", f"Invalid media URL: {u!r}")

    # Related games validation (must be symbolic references only — NO fabricated internal IDs!)
    rg = doc.get("related_games")
    if not isinstance(rg, list):
        err("wrong_section_type", "related_games", "related_games must be an array")
    else:
        for i, item in enumerate(rg):
            rpath = f"related_games[{i}]"
            if not isinstance(item, dict):
                err("wrong_section_type", rpath, "related_games entry must be an object")
                continue
            for forbidden in ("game_id", "work_id", "release_id", "local_id"):
                if forbidden in item:
                    err("fabricated_internal_id", f"{rpath}.{forbidden}", f"related_games must not fabricate '{forbidden}'")
            if not item.get("title"):
                err("missing_related_title", f"{rpath}.title", "related_games entry missing title")
            rel = str(item.get("relationship") or "").strip().lower()
            if rel not in VALID_RELATIONSHIPS:
                warn("unknown_relationship_type", f"{rpath}.relationship", f"Non-standard relationship type: {rel!r}")

    # Quality validation
    qual = doc.get("quality")
    if not isinstance(qual, dict):
        err("wrong_section_type", "quality", "quality must be an object")
    else:
        for qk in REQUIRED_QUALITY_KEYS:
            if qk not in qual:
                err("missing_quality_key", f"quality.{qk}", f"Missing quality.{qk}")

    # v2.0 bilingual & ecosystem validation
    if sv == "2.0":
        loc_en = doc.get("localization_en")
        if not isinstance(loc_en, dict):
            err("wrong_section_type", "localization_en", "v2.0 requires localization_en object")
        else:
            for lk in REQUIRED_LOCALIZATION_EN_KEYS:
                if lk not in loc_en:
                    err("missing_localization_en_key", f"localization_en.{lk}", f"Missing localization_en.{lk}")
        eco = doc.get("ecosystem")
        if not isinstance(eco, dict):
            err("wrong_section_type", "ecosystem", "v2.0 requires ecosystem object")
        else:
            for ek in REQUIRED_ECOSYSTEM_KEYS:
                if ek not in eco:
                    err("missing_ecosystem_key", f"ecosystem.{ek}", f"Missing ecosystem.{ek}")
            # Verify source_ids inside ecosystem evidence items
            hw_techs = (eco.get("hardware_audio") or {}).get("hardware_techniques") or []
            if isinstance(hw_techs, list):
                for i, t in enumerate(hw_techs):
                    if isinstance(t, dict):
                        sids = t.get("source_ids") or []
                        for sid in sids:
                            if sid not in valid_src_ids:
                                err("unresolved_source_id", f"ecosystem.hardware_audio.hardware_techniques[{i}].source_ids", f"Unresolved source_id '{sid}'")
                        if t.get("verification_status") == "verified" and not sids:
                            err("false_verified_label", f"ecosystem.hardware_audio.hardware_techniques[{i}]", "Cannot mark verified without source_ids")
            for opt_sec in ("brazil_context", "version_comparison"):
                sec_val = eco.get(opt_sec)
                if isinstance(sec_val, dict):
                    sids = sec_val.get("source_ids") or []
                    for sid in sids:
                        if sid not in valid_src_ids:
                            err("unresolved_source_id", f"ecosystem.{opt_sec}.source_ids", f"Unresolved source_id '{sid}'")
                    if sec_val.get("verification_status") == "verified" and not sids:
                        err("false_verified_label", f"ecosystem.{opt_sec}", "Cannot mark verified without source_ids")

    return errors, warnings


def _validate_v21_schema(
    doc: dict[str, Any],
    errors: list[ValidationIssue],
    warnings: list[ValidationIssue],
    err: Any,
    warn: Any,
) -> tuple[list[ValidationIssue], list[ValidationIssue]]:
    """Strict schema validator for symmetric multi-level v2.1 dossiers."""
    allowed_top = set(V21_REQUIRED_TOP_LEVEL_KEYS)
    for k in V21_REQUIRED_TOP_LEVEL_KEYS:
        if k not in doc:
            err("missing_required_key", k, f"Missing required v2.1 key '{k}'")
    for k in doc:
        if k not in allowed_top:
            err("extra_top_level_key", k, f"Unrequested top-level key '{k}' violates v2.1 contract")

    # References
    refs = doc.get("references")
    valid_src_ids: set[str] = set()
    seen_urls: dict[str, str] = {}
    if not isinstance(refs, dict):
        err("references_not_object", "references", "references must be an object")
    else:
        for i, s in enumerate(refs.get("sources") or []):
            spath = f"references.sources[{i}]"
            if not isinstance(s, dict):
                err("wrong_section_type", spath, "Source entry must be an object")
                continue
            sid = str(s.get("id") or "").strip()
            if not sid:
                err("empty_source_id", f"{spath}.id", "Empty source id")
            elif sid in valid_src_ids:
                err("duplicate_source_id", f"{spath}.id", f"Duplicate source id '{sid}'")
            else:
                valid_src_ids.add(sid)
            u = s.get("url")
            if u:
                if _MD_LINK_EMBED_RE.search(str(u)):
                    err("markdown_url_in_json", f"{spath}.url", "Markdown link in URL")
                elif not is_valid_http_url(str(u)):
                    err("invalid_url", f"{spath}.url", f"Invalid URL: {u!r}")
                else:
                    uk = normalize_url_key(str(u))
                    if uk in seen_urls:
                        err("duplicate_source_url", f"{spath}.url", f"Duplicate URL with '{seen_urls[uk]}'")
                    else:
                        seen_urls[uk] = sid
                    if is_generic_homepage_url(str(u)):
                        warn("generic_homepage_url", f"{spath}.url", f"Generic root homepage '{u}'")

    # Identity
    ident = doc.get("identity")
    if not isinstance(ident, dict):
        err("wrong_section_type", "identity", "identity must be an object")
    else:
        for forbidden in ("game_id", "work_id", "release_id"):
            if forbidden in ident and ident[forbidden] is not None:
                err("fabricated_internal_id", f"identity.{forbidden}", f"Must not fabricate '{forbidden}'")
        raw_plat = str(ident.get("platform") or "").strip()
        plat_canon = normalize_platform(raw_plat)
        if not raw_plat or plat_canon not in set(PLAT_CANON.values()):
            err("invalid_platform", "identity.platform", f"Unrecognized platform: {raw_plat!r}")
        yr = ident.get("release_year")
        if yr is not None:
            if not isinstance(yr, int) or yr < 1970 or yr > 2026:
                err("implausible_release_year", "identity.release_year", f"Implausible year: {yr!r}")
            elif plat_canon in PLAT_YEAR_RANGE and plat_canon != "ports":
                lo, hi = PLAT_YEAR_RANGE[plat_canon]
                # Allow slight +5y homebrew/re-release tolerance without blocking real late releases
                if yr < lo - 2 or yr > hi + 5:
                    err("implausible_platform_year", "identity.release_year", f"Year {yr} outside window for {plat_canon}")
        for i, rd in enumerate(ident.get("release_dates") or []):
            if isinstance(rd, dict) and rd.get("date"):
                dstr = str(rd["date"]).strip()
                if not _ISO_DATE_RE.match(dstr):
                    err("invalid_date_format", f"identity.release_dates[{i}].date", f"Invalid ISO date: {dstr!r}")

    # Language-neutral scores
    sc_blk = doc.get("scores")
    if isinstance(sc_blk, dict):
        for skey, exp_rt in (("editorial_scores", "editorial"), ("user_scores", "users")):
            for i, sc in enumerate(sc_blk.get(skey) or []):
                spath = f"scores.{skey}[{i}]"
                if not isinstance(sc, dict):
                    continue
                if sc.get("review_type") != exp_rt:
                    err("invalid_review_type", f"{spath}.review_type", f"Expected '{exp_rt}'")
                sv_num, sc_num, nm_num = sc.get("score"), sc.get("scale"), sc.get("normalized_100")
                if sv_num is not None or sc_num is not None:
                    if not isinstance(sv_num, (int, float)) or not isinstance(sc_num, (int, float)) or sc_num <= 0 or sv_num < 0 or sv_num > sc_num:
                        err("invalid_score_range", spath, f"Invalid score {sv_num}/{sc_num}")
                    elif nm_num is not None:
                        try:
                            nm_f = float(nm_num)
                        except (TypeError, ValueError):
                            err("invalid_score_range", f"{spath}.normalized_100", f"Non-numeric normalized_100 '{nm_num}'")
                        else:
                            if abs(nm_f - round((float(sv_num) / float(sc_num)) * 100.0)) > 1.5:
                                err("score_normalization_mismatch", f"{spath}.normalized_100", "Normalization mismatch")
                sid = str(sc.get("source_id") or "").strip()
                if sid and sid not in valid_src_ids:
                    err("unresolved_source_id", f"{spath}.source_id", f"Unresolved source_id '{sid}'")

    # Related games (symbolic only!)
    for i, item in enumerate(doc.get("related_games") or []):
        if isinstance(item, dict):
            for forbidden in ("game_id", "work_id", "release_id", "local_id"):
                if forbidden in item and item[forbidden] is not None:
                    err("fabricated_internal_id", f"related_games[{i}].{forbidden}", f"Must not fabricate '{forbidden}'")

    # Symmetrical locales["pt-BR"] and locales["en"]
    locs = doc.get("locales")
    if not isinstance(locs, dict):
        err("wrong_section_type", "locales", "locales must be an object with 'pt-BR' and 'en'")
    else:
        for lc in V21_REQUIRED_LOCALES:
            lb = locs.get(lc)
            if not isinstance(lb, dict):
                err("missing_locale", f"locales.{lc}", f"Missing required locale '{lc}'")
                continue
            for lk in V21_LOCALE_REQUIRED_KEYS:
                if lk not in lb:
                    err("missing_locale_section", f"locales.{lc}.{lk}", f"Missing locales.{lc}.{lk}")
            for sec, arr_keys in (
                ("development", ("known_creators", "technical_constraints", "design_decisions", "development_anecdotes", "regional_differences", "platform_differences")),
                ("museum", ("timeline_events", "verified_facts", "trivia", "secrets_and_easter_eggs", "notable_technical_features")),
            ):
                sec_d = lb.get(sec)
                if isinstance(sec_d, dict):
                    for ak in arr_keys:
                        for i, it in enumerate(sec_d.get(ak) or []):
                            if isinstance(it, dict):
                                sids = it.get("source_ids") or []
                                for sid in sids:
                                    if sid not in valid_src_ids:
                                        err("unresolved_source_id", f"locales.{lc}.{sec}.{ak}[{i}]", f"Unresolved '{sid}'")
                                if it.get("verification_status") == "verified" and not sids:
                                    err("false_verified_label", f"locales.{lc}.{sec}.{ak}[{i}]", "Verified without source_ids")

    return errors, warnings


def audit_and_quarantine_dossier(raw_dossier: dict[str, Any]) -> tuple[dict[str, Any], AuditReport]:
    """
    Full ingestion gate:
      1. Structural repair (shape only, never manufactures evidence)
      2. Evidence audit:
         - Downgrades any factual claim without resolving non-generic `source_ids` from `verified` -> `unverified`
         - Quarantines scores lacking direct verifying non-generic source URL (`pending_evidence`)
         - Flags generic root homepage URLs & suspicious `-01` day-level dates
         - Populates `quality.unverified_claims` and `quality.requires_manual_review` honestly
      3. Strict schema validation on the audited dossier
    """
    repaired = repair_dossier_structure(raw_dossier)
    doc = repaired.dossier

    # Map source IDs to source metadata & identify generic homepage URLs
    sources_by_id: dict[str, dict[str, Any]] = {}
    generic_urls: list[dict[str, str]] = []
    for s in doc.get("references", {}).get("sources", []):
        sid = s.get("id", "")
        if sid:
            sources_by_id[sid] = s
        url = s.get("url", "")
        if url and is_generic_homepage_url(url):
            generic_urls.append({"source_id": sid, "url": url, "reason": "generic_root_homepage"})

    generic_src_ids = {g["source_id"] for g in generic_urls}
    unverified_notes: list[str] = list(doc.get("quality", {}).get("unverified_claims") or [])
    evidence_counts = {
        "verified": 0,
        "unverified": 0,
        "disputed": 0,
        "editorial_interpretation": 0,
        "pending_evidence": 0,
    }

    def _has_specific_source(sids: list[str]) -> bool:
        for sid in sids:
            src = sources_by_id.get(sid)
            if src and is_valid_http_url(src.get("url")) and sid not in generic_src_ids:
                return True
        return False

    # Audit release dates precision (-01 month-start dates without primary date evidence)
    suspicious_dates: list[dict[str, str]] = []
    for rd in doc.get("identity", {}).get("release_dates", []):
        if isinstance(rd, dict) and isinstance(rd.get("date"), str):
            m = _ISO_DATE_RE.match(rd["date"].strip())
            if m and m.group(3) == "01":
                suspicious_dates.append({
                    "region": str(rd.get("region") or ""),
                    "date": rd["date"],
                    "reason": "exact_first_of_month_precision_unverified",
                })
                unverified_notes.append(
                    f"Exact release day '{rd['date']}' ({rd.get('region', '?')}) uses -01; confirm whether source only establishes month/year."
                )

    # Audit development & museum factual arrays (both v1/v2.0 flat AND v2.1 locales["pt-BR"]/locales["en"])
    def _audit_sec_container(container: dict[str, Any], prefix: str) -> None:
        high_scrutiny_sections = [
            ("development", "known_creators"),
            ("development", "technical_constraints"),
            ("development", "design_decisions"),
            ("development", "development_anecdotes"),
            ("development", "regional_differences"),
            ("development", "platform_differences"),
            ("museum", "timeline_events"),
            ("museum", "verified_facts"),
            ("museum", "trivia"),
            ("museum", "secrets_and_easter_eggs"),
            ("museum", "notable_technical_features"),
        ]
        prose_only_arrays = {"design_decisions", "technical_constraints", "development_anecdotes", "trivia", "secrets_and_easter_eggs", "notable_technical_features"}
        for sec_name, arr_name in high_scrutiny_sections:
            arr = (container.get(sec_name) or {}).get(arr_name, [])
            if not isinstance(arr, list):
                continue
            for item in arr:
                if not isinstance(item, dict):
                    continue
                sids = [sid for sid in (item.get("source_ids") or []) if sid in sources_by_id]
                item["source_ids"] = sids
                cur_status = str(item.get("verification_status") or "unverified")
                # Prevent citation inflation: Wikidata alone does NOT prove gameplay/trivia/design prose!
                only_wikidata = bool(sids) and all(
                    "wikidata.org" in str((sources_by_id.get(sid) or {}).get("url") or "").lower()
                    for sid in sids
                )
                if only_wikidata and arr_name in prose_only_arrays and cur_status == "verified":
                    item["verification_status"] = "editorial_interpretation"
                    cur_status = "editorial_interpretation"
                if not _has_specific_source(sids):
                    if cur_status not in ("disputed", "editorial_interpretation", "reported", "debunked"):
                        item["verification_status"] = "unverified"
                    label = item.get("name") or item.get("title") or (str(item.get("description") or "")[:60])
                    if arr_name in ("known_creators", "secrets_and_easter_eggs", "verified_facts", "technical_constraints"):
                        unverified_notes.append(f"{prefix}{sec_name}.{arr_name}: '{label}' lacks item-level verifying source_ids.")
                stat = item["verification_status"]
                evidence_counts[stat] = evidence_counts.get(stat, 0) + 1

    if str(doc.get("schema_version")) == "2.1" and isinstance(doc.get("locales"), dict):
        for lc, lb in doc["locales"].items():
            if isinstance(lb, dict):
                _audit_sec_container(lb, f"locales.{lc}.")
    else:
        _audit_sec_container(doc, "")

    # Audit v2.0 ecosystem evidence objects too (never let unverified brazil_context/hardware claims stay 'verified')
    eco = doc.get("ecosystem")
    if isinstance(eco, dict):
        hw = eco.get("hardware_audio")
        if isinstance(hw, dict) and isinstance(hw.get("hardware_techniques"), list):
            for t in hw["hardware_techniques"]:
                if isinstance(t, dict):
                    sids = [sid for sid in (t.get("source_ids") or []) if sid in sources_by_id]
                    t["source_ids"] = sids
                    if not _has_specific_source(sids) and t.get("verification_status") == "verified":
                        t["verification_status"] = "unverified"
        for opt_sec in ("brazil_context", "version_comparison"):
            sec_val = eco.get(opt_sec)
            if isinstance(sec_val, dict):
                sids = [sid for sid in (sec_val.get("source_ids") or []) if sid in sources_by_id]
                sec_val["source_ids"] = sids
                if not _has_specific_source(sids) and sec_val.get("verification_status") == "verified":
                    sec_val["verification_status"] = "unverified"

    # Audit reception/scores — quarantine print magazine / unsourced scores!
    quarantined_scores: list[dict[str, Any]] = []
    published_scores: list[dict[str, Any]] = []
    score_container = doc.get("scores") if str(doc.get("schema_version")) == "2.1" else doc.get("reception")
    for skey in ("editorial_scores", "user_scores"):
        for sc in (score_container or {}).get(skey, []):
            if not isinstance(sc, dict):
                continue
            sid = str(sc.get("source_id") or "").strip()
            src = sources_by_id.get(sid) if sid else None
            has_direct_url = bool(src and is_valid_http_url(src.get("url")) and sid not in generic_src_ids)
            if not has_direct_url:
                sc["evidence_status"] = "pending_evidence"
                quarantined_scores.append(sc)
                evidence_counts["pending_evidence"] += 1
                unverified_notes.append(
                    f"Score from '{sc.get('publication')}' ({sc.get('score')}/{sc.get('scale')}) quarantined as pending_evidence (missing direct verifiable source URL)."
                )
            else:
                sc["evidence_status"] = "sourced_unverified_fetch"
                published_scores.append(sc)
                evidence_counts["unverified"] += 1

    # Deduplicate unverified_claims cleanly
    dedup_unverified = list(dict.fromkeys(unverified_notes))
    qual = doc["quality"]
    qual["unverified_claims"] = dedup_unverified
    if generic_urls:
        qual["missing_information"] = list(
            dict.fromkeys(
                list(qual.get("missing_information") or [])
                + [f"Specific page URL needed instead of generic homepage: {g['url']}" for g in generic_urls]
            )
        )

    requires_review = bool(
        repaired.repairs
        or quarantined_scores
        or generic_urls
        or suspicious_dates
        or evidence_counts["unverified"] > 0
    )
    qual["requires_manual_review"] = requires_review

    schema_errors, schema_warnings = validate_dossier_schema(doc)
    report = AuditReport(
        valid_schema=(len(schema_errors) == 0),
        schema_errors=schema_errors,
        schema_warnings=schema_warnings,
        repairs=repaired.repairs,
        quarantined_scores=quarantined_scores,
        published_scores=published_scores,
        generic_urls=generic_urls,
        suspicious_dates=suspicious_dates,
        evidence_summary=evidence_counts,
        requires_manual_review=requires_review,
    )
    return doc, report


def build_ingestion_envelope(
    game_id: str,
    work_id: str,
    raw_model_output: Any,
    audited_dossier: dict[str, Any],
    audit_report: AuditReport,
    related_resolution: dict[str, Any] | None = None,
    run_id: str = "",
    model: str = "",
    prompt_revision: str = "v1.0",
    usage: dict[str, Any] | None = None,
    cost_usd: float = 0.0,
    grounding_sources: list[dict[str, Any]] | None = None,
) -> dict[str, Any]:
    """
    Versioned ingestion envelope kept OUTSIDE the public v1 dossier so v1 stays clean
    while preserving full lineage, raw untrusted model output, repairs, evidence audit,
    resolved local IDs, and measured API costs.
    """
    return {
        "envelope_version": "1.0",
        "created_at": utc_now_iso(),
        "run_id": run_id,
        "lineage": {
            "game_id": game_id,
            "work_id": work_id,
            "model": model,
            "prompt_revision": prompt_revision,
            "usage": usage or {},
            "cost_usd": round(float(cost_usd), 6),
        },
        "audit": {
            "valid_schema": audit_report.valid_schema,
            "requires_manual_review": audit_report.requires_manual_review,
            "schema_errors": [vars(i) for i in audit_report.schema_errors],
            "schema_warnings": [vars(i) for i in audit_report.schema_warnings],
            "repairs": audit_report.repairs,
            "quarantined_scores_count": len(audit_report.quarantined_scores),
            "generic_urls": audit_report.generic_urls,
            "suspicious_dates": audit_report.suspicious_dates,
            "evidence_summary": audit_report.evidence_summary,
        },
        "grounding_sources": grounding_sources or [],
        "related_resolution": related_resolution or {"resolved": [], "unresolved": []},
        "dossier_v1": audited_dossier,
        "raw_model_output": raw_model_output,
    }
