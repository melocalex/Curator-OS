"""
Persistent Game Identity Resolver, Deterministic Title Normalizer, Alias Registry,
and Bidirectional Relationship Graph for Curator OS.

Design invariants:
  - Uses existing string catalog IDs (`catalog.tsv` primary IDs + `id_migration.json`).
  - NEVER replaces existing IDs or fabricates speculative local release IDs.
  - Separates canonical conceptual `work_id` from platform-specific `release_id` (`game_id`).
  - NEVER auto-merges cross-platform homonyms (e.g., NES Adventure Island II vs.
    GB Adventure Island II: Aliens in Paradise) based solely on title similarity.
  - AI-suggested aliases are stored with `verified = 0` and NEVER auto-promoted.
  - Confirmed aliases (`verified = 1`) survive catalog & search index rebuilds.
  - Unresolved symbolic references persist durably and re-resolve automatically when
    matching games are later imported into the catalog.
"""
from __future__ import annotations

import csv
import difflib
import hashlib
import json
import re
import sqlite3
import unicodedata
from dataclasses import dataclass, field
from datetime import datetime, timezone
from pathlib import Path
from typing import Any, Iterable

SCHEMA_VERSION = 1

# Platform canonicalization matching curator_store_v3.py
PLAT_CANON: dict[str, str] = {
    "snes": "snes",
    "super nintendo": "snes",
    "super nintendo entertainment system": "snes",
    "super famicom": "snes",
    "sfc": "snes",
    "sega": "sega",
    "mega drive": "sega",
    "sega mega drive": "sega",
    "genesis": "sega",
    "sega genesis": "sega",
    "md": "sega",
    "megadrive": "sega",
    "gba": "gba",
    "game boy advance": "gba",
    "gb": "gb",
    "gbc": "gb",
    "game boy": "gb",
    "game boy color": "gb",
    "game boy / color": "gb",
    "game boy e color": "gb",
    "sms": "SMS",
    "master system": "SMS",
    "sega master system": "SMS",
    "ms": "SMS",
    "mastersystem": "SMS",
    "gg": "gg",
    "game gear": "gg",
    "sega game gear": "gg",
    "gamegear": "gg",
    "nes": "nes",
    "nintendo": "nes",
    "nintendo (nes)": "nes",
    "nintendinho": "nes",
    "nintendinho (nes)": "nes",
    "nintendo entertainment system": "nes",
    "famicom": "nes",
    "fc": "nes",
    "32x": "32x",
    "sega 32x": "32x",
    "sega32x": "32x",
    "ngpc": "ngpc",
    "ngp": "ngpc",
    "neo geo pocket": "ngpc",
    "neo geo pocket color": "ngpc",
    "ps1": "ps1",
    "psx": "ps1",
    "playstation": "ps1",
    "sony playstation": "ps1",
    "arcade": "arcade",
    "mame": "arcade",
    "neogeo": "arcade",
    "neo geo": "arcade",
    "ports": "ports",
}

PLAT_DISPLAY: dict[str, str] = {
    "snes": "Super Nintendo",
    "sega": "Mega Drive",
    "gba": "Game Boy Advance",
    "gb": "Game Boy / Color",
    "SMS": "Master System",
    "gg": "Game Gear",
    "nes": "Nintendo (NES)",
    "32x": "Sega 32X",
    "ngpc": "Neo Geo Pocket Color",
    "ps1": "PlayStation",
    "arcade": "Arcade",
    "ports": "Ports",
}

# Plausible commercial release year ranges per platform (for validation/tie-break)
PLAT_YEAR_RANGE: dict[str, tuple[int, int]] = {
    "nes": (1983, 2000),
    "SMS": (1985, 2002),
    "gb": (1989, 2005),
    "sega": (1988, 2002),
    "gg": (1990, 2000),
    "snes": (1990, 2003),
    "32x": (1994, 1998),
    "ps1": (1994, 2007),
    "ngpc": (1998, 2003),
    "gba": (2001, 2010),
    "arcade": (1975, 2015),
    "ports": (1980, 2026),
}

ROM_EXTENSIONS = (
    ".nes", ".sfc", ".smc", ".gb", ".gbc", ".gba", ".gen", ".smd", ".md",
    ".sms", ".gg", ".32x", ".ngp", ".ngc", ".pce", ".chd", ".pbp", ".iso",
    ".bin", ".cue", ".zip", ".7z", ".rar", ".rom", ".n64", ".z64", ".v64",
)

# Only strip well-known ROM metadata tags inside () or [], preserving meaningful subtitles
_ROM_TAG_RE = re.compile(
    r"^(?:"
    r"usa|u|us|europe|eur|e|eu|japan|jpn|jp|j|world|w|brazil|br|korea|kr|asia|france|germany|spain|italy|australia|canada|uk|gb|nes|snes|gba|sms|gg|md|gen|psx|ps1"
    r"|en|fr|de|es|it|pt|pt-br|pt_br|nl|sv|ja|zh|ko"
    r"|rev\s*[a-z0-9.]+|v\d+(?:\.\d+)*|beta(?:\s*\d+)?|proto(?:\s*\d+)?|sample|demo|unl|pirate|hack|alt(?:\s*\d+)?"
    r"|sgb\s*enhanced|gb\s*compatible|rumble\s*version|virtual\s*console|switch\s*online|np|famicombox|playchoice-10"
    r"|trad(?:ucao|uzido)?(?:\s*pt(?:-?br)?)?|br\s*games|trans(?:\s*br)?"
    r"|[!]|b\d*|a\d*|f\d*|h\d*|o\d*|p\d*|t\d*|cr\d*|fixed|verified"
    r")(?:\s*[,/+&-]\s*(?:usa|u|europe|e|eu|japan|jp|j|world|w|brazil|br|en|fr|de|es|it|pt|pt-br|nl|sv|ja|rev\s*[a-z0-9.]+|v\d+(?:\.\d+)*|sgb\s*enhanced|gb\s*compatible))*$",
    re.IGNORECASE,
)

# Roman numeral conversion table (II..XV; deliberately excludes bare "I" and "X"
# because "I" is a word/pronoun and "X" is a series/edition marker like Mega Man X, DX, EX!)
_ROMAN_MAP: dict[str, str] = {
    "ii": "2",
    "iii": "3",
    "iv": "4",
    "v": "5",
    "vi": "6",
    "vii": "7",
    "viii": "8",
    "ix": "9",
    "xi": "11",
    "xii": "12",
    "xiii": "13",
    "xiv": "14",
    "xv": "15",
}

# Edition markers we explicitly preserve and never strip
PRESERVED_EDITION_MARKERS = frozenset({
    "dx", "64", "advance", "special", "championship", "turbo", "deluxe", "ex",
    "alpha", "zero", "pocket", "color", "remix", "3d", "hd", "plus", "ultra",
    "super", "hyper", "classic", "gold", "silver", "crystal", "emerald",
    "ruby", "sapphire", "red", "blue", "yellow", "black", "white", "gaiden",
})

# Safe typed relationship graph inverses (never fabricate a false symmetric inverse)
RELATIONSHIP_INVERSES: dict[str, str] = {
    "predecessor": "sequel",
    "sequel": "predecessor",
    "based_on": "adapted_into",
    "adapted_into": "based_on",
    "port_of": "has_port",
    "has_port": "port_of",
    "remake_of": "has_remake",
    "has_remake": "remake_of",
    "remaster_of": "has_remaster",
    "has_remaster": "remaster_of",
    "spiritual_successor": "spiritual_predecessor",
    "spiritual_predecessor": "spiritual_successor",
    "inspired_by": "influenced",
    "influenced": "inspired_by",
    "compilation_inclusion": "includes_game",
    "includes_game": "compilation_inclusion",
    "same_series": "same_series",
    "alternate_version": "alternate_version",
    "shared_developer": "shared_developer",
    "shared_universe": "shared_universe",
    "similar_game": "similar_game",
}

VALID_RELATIONSHIPS = frozenset(RELATIONSHIP_INVERSES.keys())


def utc_now_iso() -> str:
    return datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def normalize_platform(raw: str | None) -> str:
    if not raw:
        return ""
    s = raw.strip()
    if s in PLAT_DISPLAY:
        return s
    key = re.sub(r"\s+", " ", s.lower())
    return PLAT_CANON.get(key, key)


def strip_accents(text: str) -> str:
    nfkd = unicodedata.normalize("NFKD", text)
    return "".join(ch for ch in nfkd if not unicodedata.combining(ch))


def extract_rom_metadata(raw: str) -> tuple[str, list[str]]:
    """Strip known ROM file extensions and parenthesized/bracketed ROM metadata tags."""
    s = (raw or "").strip()
    low = s.lower()
    for ext in ROM_EXTENSIONS:
        if low.endswith(ext):
            s = s[: -len(ext)]
            break

    tags: list[str] = []

    def _repl(match: re.Match[str]) -> str:
        inner = match.group(1).strip()
        if _ROM_TAG_RE.match(inner):
            tags.append(inner)
            return " "
        return match.group(0)

    # Strip known ROM tags in () or [] while preserving meaningful parenthesized subtitles
    s = re.sub(r"\(([^()]*)\)", _repl, s)
    s = re.sub(r"\[([^\[\]]*)\]", _repl, s)
    return s.strip(), tags


def normalize_title(raw: str | None) -> str:
    """
    Deterministic title normalization pipeline:
      - Strips ROM extensions & known ROM tags ((USA), (Rev A), [!], etc.)
      - Unicode NFKD + accent removal + casefold
      - Punctuation & whitespace normalization (preserving meaningful edition markers)
      - Context-aware Roman numeral conversion (II -> 2, III -> 3, IV -> 4, etc.)
      - Preserves numbers, subtitles, and edition markers (DX, 64, Advance, Special, Championship...)
    """
    if not raw:
        return ""
    cleaned, _ = extract_rom_metadata(raw)
    s = strip_accents(cleaned).casefold()
    # Normalize '&' to 'and' only when standalone, keep apostrophes collapsed cleanly
    s = s.replace("’", "'").replace("`", "'").replace("´", "'")
    s = re.sub(r"\b&\b", " and ", s)
    # Remove apostrophes inside contractions/possessives ("link's" -> "links", "n'" -> "n")
    s = s.replace("'", "")
    # Replace remaining punctuation/separators with spaces
    s = re.sub(r"[^a-z0-9]+", " ", s).strip()
    tokens = s.split()
    out: list[str] = []
    for i, tok in enumerate(tokens):
        # Convert Roman numerals when not the first word OR when explicitly numeric suffix
        if tok in _ROMAN_MAP and i > 0:
            # Guard: do not convert standalone "v" if used as "vs" or after "street fighter"? Actually "V" at end of game title is 5 (e.g. Final Fantasy V).
            # Guard: avoid converting "v" right before a number like "v 1"
            if tok == "v" and i + 1 < len(tokens) and tokens[i + 1].isdigit():
                out.append(tok)
            else:
                out.append(_ROMAN_MAP[tok])
        else:
            out.append(tok)
    return " ".join(out)


def compute_release_fingerprint(
    normalized_title: str,
    platform: str,
    release_year: int | None = None,
    edition: str = "",
) -> str:
    payload = f"{platform}|{normalized_title}|{release_year or ''}|{normalize_title(edition)}"
    return hashlib.sha256(payload.encode("utf-8")).hexdigest()[:16]


def compute_work_fingerprint(
    normalized_title: str,
    platform: str,
    release_year: int | None = None,
    external_qid: str = "",
) -> str:
    """
    Separate work fingerprint:
    - If a verified external work ID (e.g., Wikidata QID) exists, anchor on it so true
      same-work ports can share work history safely.
    - Otherwise NEVER collapse two different platforms purely on homonym title; include
      platform + normalized title + year so NES Adventure Island II (1991) and
      GB Adventure Island II: Aliens in Paradise (1993) stay distinct works until verified!
    """
    if external_qid:
        payload = f"qid:{external_qid.strip().upper()}"
    else:
        payload = f"local:{platform}:{normalized_title}:{release_year or ''}"
    return "wk_" + hashlib.sha256(payload.encode("utf-8")).hexdigest()[:14]


@dataclass
class ResolutionResult:
    resolved_game_id: str | None
    strategy: str
    confidence: float
    matched_title: str | None = None
    matched_platform: str | None = None
    candidates: list[dict[str, Any]] = field(default_factory=list)
    notes: str = ""


class GameIdentityResolver:
    """
    SQLite-backed persistent Game Identity Resolver & Alias Registry.

    Adapts to Curator OS's actual string `game_id` primary keys (`catalog.tsv`).
    """

    def __init__(self, db_path: str | Path) -> None:
        self.db_path = Path(db_path)
        self.db_path.parent.mkdir(parents=True, exist_ok=True)
        self.conn = sqlite3.connect(str(self.db_path), check_same_thread=False)
        self.conn.row_factory = sqlite3.Row
        self.conn.execute("PRAGMA foreign_keys = ON;")
        self.conn.execute("PRAGMA journal_mode = WAL;")
        self._init_schema()

    def close(self) -> None:
        self.conn.close()

    def __enter__(self) -> "GameIdentityResolver":
        return self

    def __exit__(self, exc_type: Any, exc: Any, tb: Any) -> None:
        self.close()

    def _init_schema(self) -> None:
        with self.conn:
            self.conn.executescript(
                """
                CREATE TABLE IF NOT EXISTS schema_migrations (
                    version INTEGER PRIMARY KEY,
                    applied_at TEXT NOT NULL
                );

                CREATE TABLE IF NOT EXISTS canonical_works (
                    work_id TEXT PRIMARY KEY,
                    canonical_title TEXT NOT NULL,
                    normalized_title TEXT NOT NULL,
                    franchise TEXT,
                    external_qid TEXT,
                    created_at TEXT NOT NULL
                );

                CREATE TABLE IF NOT EXISTS catalog_releases (
                    game_id TEXT PRIMARY KEY,
                    work_id TEXT NOT NULL,
                    platform_id TEXT NOT NULL,
                    title TEXT NOT NULL,
                    normalized_title TEXT NOT NULL,
                    rom_stem TEXT,
                    normalized_rom_stem TEXT,
                    region TEXT,
                    revision TEXT,
                    release_year INTEGER,
                    franchise TEXT,
                    dev TEXT,
                    pub TEXT,
                    genre TEXT,
                    available INTEGER DEFAULT 1,
                    external_ids_json TEXT DEFAULT '{}',
                    fingerprint TEXT NOT NULL,
                    catalog_hash TEXT NOT NULL,
                    updated_at TEXT NOT NULL,
                    FOREIGN KEY(work_id) REFERENCES canonical_works(work_id)
                );

                CREATE INDEX IF NOT EXISTS idx_releases_norm_plat
                    ON catalog_releases(platform_id, normalized_title);
                CREATE INDEX IF NOT EXISTS idx_releases_rom_plat
                    ON catalog_releases(platform_id, normalized_rom_stem);
                CREATE INDEX IF NOT EXISTS idx_releases_work
                    ON catalog_releases(work_id);

                CREATE TABLE IF NOT EXISTS legacy_id_migrations (
                    old_game_id TEXT PRIMARY KEY,
                    game_id TEXT NOT NULL,
                    source TEXT NOT NULL
                );

                CREATE TABLE IF NOT EXISTS game_aliases (
                    alias_id INTEGER PRIMARY KEY AUTOINCREMENT,
                    game_id TEXT NOT NULL,
                    alias TEXT NOT NULL,
                    normalized_alias TEXT NOT NULL,
                    platform_id TEXT,
                    source TEXT NOT NULL,
                    confidence REAL NOT NULL,
                    verified INTEGER DEFAULT 0,
                    created_at TEXT NOT NULL,
                    UNIQUE(game_id, normalized_alias, platform_id),
                    FOREIGN KEY(game_id) REFERENCES catalog_releases(game_id)
                );

                CREATE INDEX IF NOT EXISTS idx_aliases_lookup
                    ON game_aliases(normalized_alias, platform_id, verified);

                CREATE TABLE IF NOT EXISTS related_edges (
                    edge_id INTEGER PRIMARY KEY AUTOINCREMENT,
                    src_game_id TEXT NOT NULL,
                    dst_game_id TEXT NOT NULL,
                    relationship TEXT NOT NULL,
                    description TEXT,
                    evidence_source_ids_json TEXT DEFAULT '[]',
                    confidence REAL NOT NULL,
                    verified INTEGER DEFAULT 0,
                    origin TEXT NOT NULL,
                    created_at TEXT NOT NULL,
                    UNIQUE(src_game_id, dst_game_id, relationship),
                    FOREIGN KEY(src_game_id) REFERENCES catalog_releases(game_id),
                    FOREIGN KEY(dst_game_id) REFERENCES catalog_releases(game_id)
                );

                CREATE TABLE IF NOT EXISTS unresolved_references (
                    ref_id INTEGER PRIMARY KEY AUTOINCREMENT,
                    src_game_id TEXT NOT NULL,
                    target_title TEXT NOT NULL,
                    normalized_target_title TEXT NOT NULL,
                    target_platform TEXT NOT NULL,
                    target_year INTEGER,
                    aliases_json TEXT DEFAULT '[]',
                    relationship TEXT NOT NULL,
                    relationship_description TEXT,
                    evidence_source_ids_json TEXT DEFAULT '[]',
                    status TEXT DEFAULT 'unresolved',
                    resolved_game_id TEXT,
                    created_at TEXT NOT NULL,
                    updated_at TEXT NOT NULL,
                    UNIQUE(src_game_id, normalized_target_title, target_platform, relationship)
                );

                CREATE TABLE IF NOT EXISTS review_candidates (
                    cand_id INTEGER PRIMARY KEY AUTOINCREMENT,
                    src_game_id TEXT,
                    query_title TEXT NOT NULL,
                    query_platform TEXT,
                    candidate_game_id TEXT NOT NULL,
                    score REAL NOT NULL,
                    reason TEXT NOT NULL,
                    status TEXT DEFAULT 'pending',
                    created_at TEXT NOT NULL
                );
                """
            )
            cur = self.conn.execute(
                "SELECT 1 FROM schema_migrations WHERE version = ?", (SCHEMA_VERSION,)
            ).fetchone()
            if not cur:
                self.conn.execute(
                    "INSERT INTO schema_migrations(version, applied_at) VALUES (?, ?)",
                    (SCHEMA_VERSION, utc_now_iso()),
                )

    # ------------------------------------------------------------------
    # Catalog Import & Fingerprinting
    # ------------------------------------------------------------------
    def import_catalog(
        self,
        catalog_tsv: str | Path,
        harvest_json: str | Path | None = None,
        year_provenance_json: str | Path | None = None,
        id_migration_json: str | Path | None = None,
    ) -> dict[str, Any]:
        """
        Import Curator OS's canonical `catalog.tsv` without ever altering game IDs
        or erasing verified aliases. Automatically retries unresolved symbolic references!
        """
        cat_path = Path(catalog_tsv)
        harvest: dict[str, Any] = {}
        if harvest_json and Path(harvest_json).is_file():
            harvest = json.loads(Path(harvest_json).read_text(encoding="utf-8"))
        year_prov: dict[str, Any] = {}
        if year_provenance_json and Path(year_provenance_json).is_file():
            year_prov = json.loads(Path(year_provenance_json).read_text(encoding="utf-8"))
        id_mig: dict[str, str] = {}
        if id_migration_json and Path(id_migration_json).is_file():
            raw_mig = json.loads(Path(id_migration_json).read_text(encoding="utf-8"))
            if isinstance(raw_mig, dict):
                id_mig = {str(k): str(v) for k, v in raw_mig.items() if isinstance(v, str)}

        imported = 0
        works_created = 0
        aliases_added = 0
        now = utc_now_iso()

        with open(cat_path, encoding="utf-8", errors="ignore") as f:
            rows = list(csv.DictReader(f, delimiter="\t"))

        with self.conn:
            for r in rows:
                gid = (r.get("id") or "").strip()
                if not gid:
                    continue
                plat = normalize_platform(r.get("platform", ""))
                title = (r.get("title") or gid).strip()
                norm_t = normalize_title(title)
                orig_path = (r.get("orig_path") or "").strip()
                rom_stem = Path(orig_path).stem if orig_path else ""
                norm_rom = normalize_title(rom_stem) if rom_stem else ""
                _, tags = extract_rom_metadata(rom_stem or title)
                region = self._extract_region(tags, r.get("ed_orig") or "")
                revision = self._extract_revision(tags)

                hm = harvest.get(gid, {}) if isinstance(harvest.get(gid), dict) else {}
                yp = year_prov.get(gid, {}) if isinstance(year_prov.get(gid), dict) else {}
                year: int | None = None
                if yp.get("year"):
                    try:
                        year = int(yp["year"])
                    except (TypeError, ValueError):
                        year = None
                elif (r.get("year") or "").strip().isdigit():
                    year = int(r["year"].strip())

                franchise = (hm.get("franchise") or hm.get("series") or "").strip()
                qid = (hm.get("qid") or "").strip()
                ext_ids: dict[str, str] = {}
                if qid:
                    ext_ids["wikidata_qid"] = qid
                if hm.get("wiki_title"):
                    ext_ids["enwiki"] = str(hm["wiki_title"])
                if hm.get("wiki_pt_title"):
                    ext_ids["ptwiki"] = str(hm["wiki_pt_title"])

                work_id = compute_work_fingerprint(norm_t, plat, year, external_qid=qid)
                fp = compute_release_fingerprint(norm_t, plat, year, r.get("ed_orig") or "")
                cat_hash = hashlib.sha256(
                    json.dumps(
                        [gid, plat, title, r.get("dev", ""), r.get("pub", ""), year, orig_path],
                        ensure_ascii=False,
                    ).encode("utf-8")
                ).hexdigest()[:16]

                cur_w = self.conn.execute(
                    "SELECT 1 FROM canonical_works WHERE work_id = ?", (work_id,)
                ).fetchone()
                if not cur_w:
                    self.conn.execute(
                        """
                        INSERT INTO canonical_works
                          (work_id, canonical_title, normalized_title, franchise, external_qid, created_at)
                        VALUES (?, ?, ?, ?, ?, ?)
                        """,
                        (work_id, title, norm_t, franchise or None, qid or None, now),
                    )
                    works_created += 1

                self.conn.execute(
                    """
                    INSERT INTO catalog_releases (
                        game_id, work_id, platform_id, title, normalized_title,
                        rom_stem, normalized_rom_stem, region, revision,
                        release_year, franchise, dev, pub, genre, available,
                        external_ids_json, fingerprint, catalog_hash, updated_at
                    ) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)
                    ON CONFLICT(game_id) DO UPDATE SET
                        work_id=excluded.work_id,
                        platform_id=excluded.platform_id,
                        title=excluded.title,
                        normalized_title=excluded.normalized_title,
                        rom_stem=excluded.rom_stem,
                        normalized_rom_stem=excluded.normalized_rom_stem,
                        region=excluded.region,
                        revision=excluded.revision,
                        release_year=COALESCE(excluded.release_year, catalog_releases.release_year),
                        franchise=COALESCE(NULLIF(excluded.franchise, ''), catalog_releases.franchise),
                        dev=COALESCE(NULLIF(excluded.dev, ''), catalog_releases.dev),
                        pub=COALESCE(NULLIF(excluded.pub, ''), catalog_releases.pub),
                        genre=COALESCE(NULLIF(excluded.genre, ''), catalog_releases.genre),
                        available=excluded.available,
                        external_ids_json=excluded.external_ids_json,
                        fingerprint=excluded.fingerprint,
                        catalog_hash=excluded.catalog_hash,
                        updated_at=excluded.updated_at
                    """,
                    (
                        gid, work_id, plat, title, norm_t,
                        rom_stem or None, norm_rom or None, region or None, revision or None,
                        year, franchise or None,
                        (r.get("dev") or hm.get("dev") or "").strip() or None,
                        (r.get("pub") or hm.get("pub") or "").strip() or None,
                        (r.get("genre") or hm.get("genre") or "").strip() or None,
                        1 if r.get("available", "1") == "1" else 0,
                        json.dumps(ext_ids, ensure_ascii=False, sort_keys=True),
                        fp, cat_hash, now,
                    ),
                )
                imported += 1

                # Register verified aliases from original catalog metadata & ROM stem
                raw_aliases = [a.strip() for a in re.split(r"[|;]", r.get("aliases") or "") if a.strip()]
                for al in raw_aliases:
                    if self.register_alias(gid, al, plat, source="catalog_metadata", confidence=0.95, verified=True, _commit=False):
                        aliases_added += 1
                if rom_stem and norm_rom and norm_rom != norm_t:
                    if self.register_alias(gid, rom_stem, plat, source="rom_filename", confidence=0.90, verified=True, _commit=False):
                        aliases_added += 1

            # Import legacy ID migrations
            for old_id, new_id in id_mig.items():
                self.conn.execute(
                    """
                    INSERT OR REPLACE INTO legacy_id_migrations(old_game_id, game_id, source)
                    VALUES (?, ?, 'id_migration.json')
                    """,
                    (old_id, new_id),
                )

        # Retry any previously unresolved symbolic references now that catalog may have new entries
        newly_resolved = self.retry_unresolved_references()

        return {
            "imported_releases": imported,
            "works_created": works_created,
            "aliases_added": aliases_added,
            "newly_resolved_references": newly_resolved,
        }

    def add_release_record(
        self,
        game_id: str,
        platform: str,
        title: str,
        release_year: int | None = None,
        aliases: Iterable[str] = (),
        external_qid: str = "",
        rom_stem: str = "",
        franchise: str = "",
    ) -> None:
        """Add or update a single release (useful for incremental catalog imports & tests)."""
        plat = normalize_platform(platform)
        norm_t = normalize_title(title)
        norm_rom = normalize_title(rom_stem) if rom_stem else ""
        work_id = compute_work_fingerprint(norm_t, plat, release_year, external_qid=external_qid)
        fp = compute_release_fingerprint(norm_t, plat, release_year)
        now = utc_now_iso()
        ext_ids = {"wikidata_qid": external_qid} if external_qid else {}

        with self.conn:
            self.conn.execute(
                """
                INSERT OR IGNORE INTO canonical_works
                  (work_id, canonical_title, normalized_title, franchise, external_qid, created_at)
                VALUES (?, ?, ?, ?, ?, ?)
                """,
                (work_id, title, norm_t, franchise or None, external_qid or None, now),
            )
            self.conn.execute(
                """
                INSERT OR REPLACE INTO catalog_releases (
                    game_id, work_id, platform_id, title, normalized_title,
                    rom_stem, normalized_rom_stem, region, revision,
                    release_year, franchise, dev, pub, genre, available,
                    external_ids_json, fingerprint, catalog_hash, updated_at
                ) VALUES (?, ?, ?, ?, ?, ?, ?, NULL, NULL, ?, ?, NULL, NULL, NULL, 1, ?, ?, ?, ?)
                """,
                (
                    game_id, work_id, plat, title, norm_t,
                    rom_stem or None, norm_rom or None, release_year,
                    franchise or None, json.dumps(ext_ids), fp, fp, now,
                ),
            )
            for al in aliases:
                self.register_alias(game_id, al, plat, source="catalog_metadata", confidence=0.95, verified=True, _commit=False)

        self.retry_unresolved_references()

    @staticmethod
    def _extract_region(tags: list[str], edition_str: str) -> str:
        blob = " ".join(tags) + " " + edition_str
        for code, pat in (
            ("BR", r"\b(?:brazil|pt-?br|br)\b"),
            ("USA", r"\b(?:usa|u|us)\b"),
            ("EU", r"\b(?:europe|eur|eu)\b"),
            ("JP", r"\b(?:japan|jpn|jp)\b"),
            ("WORLD", r"\b(?:world)\b"),
        ):
            if re.search(pat, blob, re.IGNORECASE):
                return code
        return ""

    @staticmethod
    def _extract_revision(tags: list[str]) -> str:
        for t in tags:
            if re.match(r"^(?:rev\s*[a-z0-9.]+|v\d+(?:\.\d+)*|beta|proto)", t, re.IGNORECASE):
                return t
        return ""

    # ------------------------------------------------------------------
    # Persistent Alias Registry
    # ------------------------------------------------------------------
    def register_alias(
        self,
        game_id: str,
        alias: str,
        platform: str | None,
        source: str,
        confidence: float = 0.7,
        verified: bool = False,
        _commit: bool = True,
    ) -> bool:
        """
        Register an alias for an existing catalog `game_id`.
        INVARIANT: AI suggestions (`source` starting with 'ai' or 'dossier') are NEVER
        automatically promoted to `verified = 1`, even if caller passes verified=True.
        Previously confirmed aliases (`verified = 1`) are NEVER downgraded.
        """
        norm_al = normalize_title(alias)
        if not norm_al:
            return False
        plat = normalize_platform(platform) if platform else ""
        # Enforce invariant: AI/dossier sources cannot auto-verify
        if source.lower().startswith(("ai", "gemini", "dossier", "llm")):
            verified = False

        ver_int = 1 if verified else 0
        now = utc_now_iso()

        def _do() -> bool:
            # Verify game exists
            exists = self.conn.execute(
                "SELECT 1 FROM catalog_releases WHERE game_id = ?", (game_id,)
            ).fetchone()
            if not exists:
                return False
            existing = self.conn.execute(
                """
                SELECT alias_id, verified, confidence FROM game_aliases
                WHERE game_id = ? AND normalized_alias = ? AND platform_id = ?
                """,
                (game_id, norm_al, plat),
            ).fetchone()
            if existing:
                # Preserve verified=1 forever; only upgrade confidence/verified when allowed
                new_ver = 1 if (existing["verified"] == 1 or ver_int == 1) else 0
                new_conf = max(float(existing["confidence"]), float(confidence))
                self.conn.execute(
                    """
                    UPDATE game_aliases SET verified = ?, confidence = ?
                    WHERE alias_id = ?
                    """,
                    (new_ver, new_conf, existing["alias_id"]),
                )
                return False
            self.conn.execute(
                """
                INSERT INTO game_aliases
                  (game_id, alias, normalized_alias, platform_id, source, confidence, verified, created_at)
                VALUES (?, ?, ?, ?, ?, ?, ?, ?)
                """,
                (game_id, alias.strip(), norm_al, plat, source, float(confidence), ver_int, now),
            )
            return True

        if _commit:
            with self.conn:
                return _do()
        return _do()

    def confirm_alias(self, game_id: str, alias: str, platform: str | None) -> bool:
        """Manual curator confirmation of an alias (`verified = 1`, survives rebuilds)."""
        norm_al = normalize_title(alias)
        plat = normalize_platform(platform) if platform else ""
        with self.conn:
            cur = self.conn.execute(
                """
                UPDATE game_aliases SET verified = 1, source = 'manual_confirmation', confidence = 1.0
                WHERE game_id = ? AND normalized_alias = ? AND platform_id = ?
                """,
                (game_id, norm_al, plat),
            )
            if cur.rowcount == 0:
                return self.register_alias(
                    game_id, alias, plat, source="manual_confirmation", confidence=1.0, verified=True, _commit=False
                )
            return True

    # ------------------------------------------------------------------
    # Multi-Level Game Resolution
    # ------------------------------------------------------------------
    def resolve(
        self,
        title: str,
        platform: str | None = None,
        release_year: int | None = None,
        aliases: Iterable[str] = (),
        exact_game_id: str | None = None,
        external_qid: str | None = None,
        src_game_id: str | None = None,
    ) -> ResolutionResult:
        """
        Multi-level resolution order:
          0. Exact catalog ID or legacy `id_migration.json` ID (if supplied by DB)
          0b. Verified external ID (Wikidata QID) + platform
          Level 1: Exact normalized canonical title + exact platform
          Level 2: Verified aliases (`game_aliases.verified = 1`) + platform
          Level 3: Supplied candidate aliases against exact normalized title + platform
                   (with year tie-break if unique)
          Level 4 (Review-only): Fuzzy candidates queued to `review_candidates` — NEVER auto-linked!

        NEVER invents a speculative game_id and NEVER auto-merges cross-platform homonyms.
        """
        plat = normalize_platform(platform) if platform else ""
        norm_t = normalize_title(title)

        # Level 0: Exact catalog ID or legacy migration
        if exact_game_id:
            row = self.conn.execute(
                "SELECT game_id, title, platform_id FROM catalog_releases WHERE game_id = ?",
                (exact_game_id,),
            ).fetchone()
            if row:
                return ResolutionResult(
                    row["game_id"], "exact_catalog_id", 1.0, row["title"], row["platform_id"]
                )
            mig = self.conn.execute(
                "SELECT game_id FROM legacy_id_migrations WHERE old_game_id = ?",
                (exact_game_id,),
            ).fetchone()
            if mig:
                row = self.conn.execute(
                    "SELECT game_id, title, platform_id FROM catalog_releases WHERE game_id = ?",
                    (mig["game_id"],),
                ).fetchone()
                if row:
                    return ResolutionResult(
                        row["game_id"], "legacy_id_migration", 0.99, row["title"], row["platform_id"]
                    )

        # Level 0b: Verified external ID (Wikidata QID) + platform
        if external_qid and plat:
            rows = self.conn.execute(
                """
                SELECT game_id, title, platform_id, release_year, external_ids_json
                FROM catalog_releases WHERE platform_id = ?
                """,
                (plat,),
            ).fetchall()
            qid_hits = [
                r for r in rows
                if json.loads(r["external_ids_json"] or "{}").get("wikidata_qid") == external_qid
            ]
            if len(qid_hits) == 1:
                h = qid_hits[0]
                return ResolutionResult(
                    h["game_id"], "verified_external_id", 0.98, h["title"], h["platform_id"]
                )

        if not norm_t:
            return ResolutionResult(None, "empty_query", 0.0, notes="Normalized title is empty")

        # Level 1: Exact normalized canonical title + exact platform
        if plat:
            rows = self.conn.execute(
                """
                SELECT game_id, title, platform_id, release_year
                FROM catalog_releases
                WHERE platform_id = ? AND (normalized_title = ? OR normalized_rom_stem = ?)
                """,
                (plat, norm_t, norm_t),
            ).fetchall()
            picked = self._disambiguate_same_platform(rows, release_year)
            if picked is not None:
                return ResolutionResult(
                    picked["game_id"], "level1_exact_title_platform", 0.97,
                    picked["title"], picked["platform_id"],
                )
            if len(rows) > 1:
                return self._queue_ambiguous(src_game_id, title, plat, rows, "ambiguous_exact_title")

        # Level 2: Verified aliases (`game_aliases WHERE verified = 1`) + platform
        alias_norms = [norm_t] + [normalize_title(a) for a in aliases if normalize_title(a)]
        alias_norms = list(dict.fromkeys(alias_norms))
        if plat:
            placeholders = ",".join("?" for _ in alias_norms)
            v_rows = self.conn.execute(
                f"""
                SELECT DISTINCT r.game_id, r.title, r.platform_id, r.release_year
                FROM game_aliases a
                JOIN catalog_releases r ON r.game_id = a.game_id
                WHERE a.verified = 1 AND r.platform_id = ? AND a.normalized_alias IN ({placeholders})
                """,
                (plat, *alias_norms),
            ).fetchall()
            picked = self._disambiguate_same_platform(v_rows, release_year)
            if picked is not None:
                return ResolutionResult(
                    picked["game_id"], "level2_verified_alias_platform", 0.94,
                    picked["title"], picked["platform_id"],
                )

        # Level 3: Supplied aliases matched against canonical title on same platform
        if plat and len(alias_norms) > 1:
            placeholders = ",".join("?" for _ in alias_norms[1:])
            a_rows = self.conn.execute(
                f"""
                SELECT game_id, title, platform_id, release_year
                FROM catalog_releases
                WHERE platform_id = ? AND (normalized_title IN ({placeholders}) OR normalized_rom_stem IN ({placeholders}))
                """,
                (plat, *alias_norms[1:], *alias_norms[1:]),
            ).fetchall()
            picked = self._disambiguate_same_platform(a_rows, release_year)
            if picked is not None:
                return ResolutionResult(
                    picked["game_id"], "level3_alias_title_platform", 0.88,
                    picked["title"], picked["platform_id"],
                )

        # Level 4: Fuzzy candidate search — REVIEW QUEUE ONLY, never auto-linked!
        fuzzy_cands = self._find_fuzzy_candidates(norm_t, plat, limit=3)
        if fuzzy_cands:
            now = utc_now_iso()
            with self.conn:
                for cand in fuzzy_cands:
                    self.conn.execute(
                        """
                        INSERT INTO review_candidates
                          (src_game_id, query_title, query_platform, candidate_game_id, score, reason, status, created_at)
                        VALUES (?, ?, ?, ?, ?, 'fuzzy_review_only', 'pending', ?)
                        """,
                        (src_game_id, title, plat or None, cand["game_id"], cand["score"], now),
                    )
        return ResolutionResult(
            None,
            "unresolved_review_only" if fuzzy_cands else "unresolved",
            0.0,
            candidates=fuzzy_cands,
            notes="No high-confidence unique match on target platform; fuzzy candidates queued for review only."
            if fuzzy_cands else "Not present in local catalog.",
        )

    @staticmethod
    def _disambiguate_same_platform(rows: list[sqlite3.Row], release_year: int | None) -> sqlite3.Row | None:
        if len(rows) == 1:
            return rows[0]
        if len(rows) > 1 and release_year:
            exact_yr = [r for r in rows if r["release_year"] == release_year]
            if len(exact_yr) == 1:
                return exact_yr[0]
        return None

    def _queue_ambiguous(
        self,
        src_game_id: str | None,
        title: str,
        plat: str,
        rows: list[sqlite3.Row],
        reason: str,
    ) -> ResolutionResult:
        cands = [
            {"game_id": r["game_id"], "title": r["title"], "platform": r["platform_id"], "score": 1.0}
            for r in rows
        ]
        now = utc_now_iso()
        with self.conn:
            for c in cands:
                self.conn.execute(
                    """
                    INSERT INTO review_candidates
                      (src_game_id, query_title, query_platform, candidate_game_id, score, reason, status, created_at)
                    VALUES (?, ?, ?, ?, 1.0, ?, 'pending', ?)
                    """,
                    (src_game_id, title, plat, c["game_id"], reason, now),
                )
        return ResolutionResult(None, reason, 0.0, candidates=cands, notes="Multiple local releases matched; queued for manual review.")

    def _find_fuzzy_candidates(self, norm_query: str, plat: str, limit: int = 3) -> list[dict[str, Any]]:
        if plat:
            rows = self.conn.execute(
                "SELECT game_id, title, normalized_title, platform_id, release_year FROM catalog_releases WHERE platform_id = ?",
                (plat,),
            ).fetchall()
        else:
            rows = self.conn.execute(
                "SELECT game_id, title, normalized_title, platform_id, release_year FROM catalog_releases"
            ).fetchall()
        q_tokens = set(norm_query.split())
        scored: list[tuple[float, sqlite3.Row]] = []
        for r in rows:
            nt = r["normalized_title"]
            if not nt:
                continue
            r_tokens = set(nt.split())
            inter = len(q_tokens & r_tokens)
            if inter == 0:
                continue
            ratio = difflib.SequenceMatcher(None, norm_query, nt).ratio()
            jacc = inter / max(1, len(q_tokens | r_tokens))
            score = round(0.65 * ratio + 0.35 * jacc, 3)
            if score >= 0.72:
                scored.append((score, r))
        scored.sort(key=lambda x: x[0], reverse=True)
        return [
            {
                "game_id": r["game_id"],
                "title": r["title"],
                "platform": r["platform_id"],
                "release_year": r["release_year"],
                "score": sc,
            }
            for sc, r in scored[:limit]
        ]

    # ------------------------------------------------------------------
    # Typed Bidirectional Relationship Graph & Unresolved Symbolic Refs
    # ------------------------------------------------------------------
    def resolve_and_link_related_games(
        self,
        src_game_id: str,
        related_games: list[dict[str, Any]],
        evidence_source_ids: list[str] | None = None,
        origin: str = "dossier",
    ) -> dict[str, Any]:
        """
        Resolve a list of symbolic `related_games` entries against the local catalog:
          - High-confidence unique local match -> persists typed edge + safe bidirectional inverse.
          - Missing / ambiguous -> persists durable `unresolved_references` row (NO fake ID!).
        """
        resolved: list[dict[str, Any]] = []
        unresolved: list[dict[str, Any]] = []
        ev_json = json.dumps(list(evidence_source_ids or []), ensure_ascii=False)
        now = utc_now_iso()

        for item in related_games:
            if not isinstance(item, dict):
                continue
            t_title = str(item.get("title") or "").strip()
            t_plat = normalize_platform(item.get("platform") or "")
            t_year = item.get("release_year")
            if isinstance(t_year, str) and t_year.isdigit():
                t_year = int(t_year)
            elif not isinstance(t_year, int):
                t_year = None
            t_aliases = [str(a).strip() for a in (item.get("aliases") or []) if str(a).strip()]
            rel = str(item.get("relationship") or "similar_game").strip().lower()
            if rel not in VALID_RELATIONSHIPS:
                rel = "similar_game"
            desc = str(item.get("relationship_description") or "").strip()

            res = self.resolve(
                title=t_title,
                platform=t_plat,
                release_year=t_year,
                aliases=t_aliases,
                src_game_id=src_game_id,
            )
            if res.resolved_game_id and res.resolved_game_id != src_game_id:
                inv = RELATIONSHIP_INVERSES[rel]
                with self.conn:
                    self.conn.execute(
                        """
                        INSERT INTO related_edges
                          (src_game_id, dst_game_id, relationship, description, evidence_source_ids_json, confidence, verified, origin, created_at)
                        VALUES (?, ?, ?, ?, ?, ?, 0, ?, ?)
                        ON CONFLICT(src_game_id, dst_game_id, relationship) DO UPDATE SET
                          description=excluded.description,
                          confidence=MAX(related_edges.confidence, excluded.confidence)
                        """,
                        (src_game_id, res.resolved_game_id, rel, desc, ev_json, res.confidence, origin, now),
                    )
                    # Bidirectional safe inverse edge
                    self.conn.execute(
                        """
                        INSERT INTO related_edges
                          (src_game_id, dst_game_id, relationship, description, evidence_source_ids_json, confidence, verified, origin, created_at)
                        VALUES (?, ?, ?, ?, ?, ?, 0, ?, ?)
                        ON CONFLICT(src_game_id, dst_game_id, relationship) DO NOTHING
                        """,
                        (
                            res.resolved_game_id,
                            src_game_id,
                            inv,
                            f"Inverse ({inv}) of {src_game_id} -> {rel}",
                            ev_json,
                            res.confidence,
                            f"{origin}_inverse",
                            now,
                        ),
                    )
                resolved.append({
                    "target_game_id": res.resolved_game_id,
                    "target_title": res.matched_title,
                    "target_platform": res.matched_platform,
                    "relationship": rel,
                    "inverse_relationship": inv,
                    "strategy": res.strategy,
                    "confidence": res.confidence,
                    "description": desc,
                })
            else:
                norm_t = normalize_title(t_title)
                if norm_t:
                    with self.conn:
                        self.conn.execute(
                            """
                            INSERT INTO unresolved_references (
                                src_game_id, target_title, normalized_target_title, target_platform,
                                target_year, aliases_json, relationship, relationship_description,
                                evidence_source_ids_json, status, resolved_game_id, created_at, updated_at
                            ) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, 'unresolved', NULL, ?, ?)
                            ON CONFLICT(src_game_id, normalized_target_title, target_platform, relationship) DO UPDATE SET
                                aliases_json=excluded.aliases_json,
                                relationship_description=excluded.relationship_description,
                                updated_at=excluded.updated_at
                            """,
                            (
                                src_game_id, t_title, norm_t, t_plat,
                                t_year, json.dumps(t_aliases, ensure_ascii=False),
                                rel, desc, ev_json, now, now,
                            ),
                        )
                unresolved.append({
                    "title": t_title,
                    "platform": t_plat,
                    "release_year": t_year,
                    "relationship": rel,
                    "strategy": res.strategy,
                    "review_candidates": res.candidates,
                })

        return {"resolved": resolved, "unresolved": unresolved}

    def retry_unresolved_references(self) -> int:
        """Attempt to resolve previously unresolved symbolic references after catalog updates."""
        rows = self.conn.execute(
            "SELECT * FROM unresolved_references WHERE status = 'unresolved'"
        ).fetchall()
        newly_resolved = 0
        now = utc_now_iso()
        for r in rows:
            aliases = json.loads(r["aliases_json"] or "[]")
            res = self.resolve(
                title=r["target_title"],
                platform=r["target_platform"],
                release_year=r["target_year"],
                aliases=aliases,
                src_game_id=r["src_game_id"],
            )
            if res.resolved_game_id and res.resolved_game_id != r["src_game_id"]:
                rel = r["relationship"]
                inv = RELATIONSHIP_INVERSES.get(rel, "similar_game")
                with self.conn:
                    self.conn.execute(
                        """
                        INSERT OR IGNORE INTO related_edges
                          (src_game_id, dst_game_id, relationship, description, evidence_source_ids_json, confidence, verified, origin, created_at)
                        VALUES (?, ?, ?, ?, ?, ?, 0, 'retry_unresolved', ?)
                        """,
                        (
                            r["src_game_id"], res.resolved_game_id, rel,
                            r["relationship_description"], r["evidence_source_ids_json"],
                            res.confidence, now,
                        ),
                    )
                    self.conn.execute(
                        """
                        INSERT OR IGNORE INTO related_edges
                          (src_game_id, dst_game_id, relationship, description, evidence_source_ids_json, confidence, verified, origin, created_at)
                        VALUES (?, ?, ?, ?, ?, ?, 0, 'retry_unresolved_inverse', ?)
                        """,
                        (
                            res.resolved_game_id, r["src_game_id"], inv,
                            f"Inverse ({inv}) of {r['src_game_id']} -> {rel}",
                            r["evidence_source_ids_json"], res.confidence, now,
                        ),
                    )
                    self.conn.execute(
                        """
                        UPDATE unresolved_references
                        SET status = 'resolved', resolved_game_id = ?, updated_at = ?
                        WHERE ref_id = ?
                        """,
                        (res.resolved_game_id, now, r["ref_id"]),
                    )
                newly_resolved += 1
        return newly_resolved

    def get_local_neighborhood(self, game_id: str, limit: int = 10) -> list[dict[str, Any]]:
        """
        Return a compact list (~8-12 games) of local catalog neighbors (same franchise,
        same normalized title on other platforms, or title-prefix siblings) so the LLM
        sees relevant local library siblings in ~120 tokens without loading 6,120 games!
        NEVER includes internal `game_id`s in the returned list (symbolic only!).
        """
        cur = self.conn.execute(
            "SELECT game_id, platform_id, title, normalized_title, franchise, dev FROM catalog_releases WHERE game_id = ?",
            (game_id,),
        ).fetchone()
        if not cur:
            return []
        neighbors: list[sqlite3.Row] = []
        seen = {game_id}

        def _add(rows: list[sqlite3.Row]) -> None:
            for r in rows:
                if r["game_id"] not in seen and len(neighbors) < limit:
                    seen.add(r["game_id"])
                    neighbors.append(r)

        # 1. Exact same franchise
        if cur["franchise"]:
            _add(
                self.conn.execute(
                    """
                    SELECT game_id, platform_id, title, release_year FROM catalog_releases
                    WHERE franchise = ? AND game_id != ?
                    ORDER BY COALESCE(release_year, 9999), platform_id, title
                    LIMIT ?
                    """,
                    (cur["franchise"], game_id, limit),
                ).fetchall()
            )
        # 2. Same normalized title across other platforms (ports/homonyms)
        if len(neighbors) < limit and cur["normalized_title"]:
            _add(
                self.conn.execute(
                    """
                    SELECT game_id, platform_id, title, release_year FROM catalog_releases
                    WHERE normalized_title = ? AND game_id != ?
                    LIMIT ?
                    """,
                    (cur["normalized_title"], game_id, limit),
                ).fetchall()
            )
        # 3. Leading 2-word title prefix siblings (catches series like "Adventure Island*" when franchise column is empty!)
        toks = (cur["normalized_title"] or "").split()
        if len(neighbors) < limit and len(toks) >= 2:
            prefix = f"{toks[0]} {toks[1]}%"
            _add(
                self.conn.execute(
                    """
                    SELECT game_id, platform_id, title, release_year FROM catalog_releases
                    WHERE normalized_title LIKE ? AND game_id != ?
                    ORDER BY COALESCE(release_year, 9999), platform_id, title
                    LIMIT ?
                    """,
                    (prefix, game_id, limit),
                ).fetchall()
            )
        return [
            {
                "title": r["title"],
                "platform": PLAT_DISPLAY.get(r["platform_id"], r["platform_id"]),
                "release_year": r["release_year"],
            }
            for r in neighbors
        ]

    # ------------------------------------------------------------------
    # Inventory & Inspection Queries
    # ------------------------------------------------------------------
    def get_inventory_summary(self) -> dict[str, Any]:
        total_releases = self.conn.execute("SELECT COUNT(*) FROM catalog_releases").fetchone()[0]
        total_works = self.conn.execute("SELECT COUNT(*) FROM canonical_works").fetchone()[0]
        shared_works = self.conn.execute(
            "SELECT COUNT(*) FROM (SELECT work_id FROM catalog_releases GROUP BY work_id HAVING COUNT(*) > 1)"
        ).fetchone()[0]
        undated = self.conn.execute(
            "SELECT COUNT(*) FROM catalog_releases WHERE release_year IS NULL OR release_year = 0"
        ).fetchone()[0]
        missing_dev = self.conn.execute(
            "SELECT COUNT(*) FROM catalog_releases WHERE dev IS NULL OR dev = ''"
        ).fetchone()[0]
        homonym_groups = self.conn.execute(
            """
            SELECT COUNT(*) FROM (
                SELECT normalized_title FROM catalog_releases
                GROUP BY normalized_title
                HAVING COUNT(DISTINCT platform_id) > 1
            )
            """
        ).fetchone()[0]
        dup_same_plat = self.conn.execute(
            """
            SELECT COUNT(*) FROM (
                SELECT platform_id, normalized_title FROM catalog_releases
                GROUP BY platform_id, normalized_title
                HAVING COUNT(*) > 1
            )
            """
        ).fetchone()[0]
        aliases_total = self.conn.execute("SELECT COUNT(*) FROM game_aliases").fetchone()[0]
        aliases_verified = self.conn.execute("SELECT COUNT(*) FROM game_aliases WHERE verified = 1").fetchone()[0]
        edges_total = self.conn.execute("SELECT COUNT(*) FROM related_edges").fetchone()[0]
        unresolved_total = self.conn.execute(
            "SELECT COUNT(*) FROM unresolved_references WHERE status = 'unresolved'"
        ).fetchone()[0]
        by_platform = {
            r["platform_id"]: r["cnt"]
            for r in self.conn.execute(
                "SELECT platform_id, COUNT(*) AS cnt FROM catalog_releases GROUP BY platform_id ORDER BY cnt DESC"
            ).fetchall()
        }
        return {
            "total_releases": total_releases,
            "total_canonical_works": total_works,
            "shared_works_multi_release": shared_works,
            "cross_platform_homonym_titles": homonym_groups,
            "same_platform_duplicate_titles": dup_same_plat,
            "undated_releases": undated,
            "missing_dev_releases": missing_dev,
            "aliases_total": aliases_total,
            "aliases_verified": aliases_verified,
            "resolved_edges": edges_total,
            "unresolved_references": unresolved_total,
            "by_platform": by_platform,
        }

    def get_edges_for(self, game_id: str) -> list[dict[str, Any]]:
        rows = self.conn.execute(
            """
            SELECT e.*, r.title AS dst_title, r.platform_id AS dst_platform
            FROM related_edges e
            JOIN catalog_releases r ON r.game_id = e.dst_game_id
            WHERE e.src_game_id = ?
            ORDER BY e.confidence DESC, e.relationship ASC
            """,
            (game_id,),
        ).fetchall()
        return [dict(r) for r in rows]

    def get_unresolved_for(self, game_id: str) -> list[dict[str, Any]]:
        rows = self.conn.execute(
            "SELECT * FROM unresolved_references WHERE src_game_id = ? AND status = 'unresolved'",
            (game_id,),
        ).fetchall()
        return [dict(r) for r in rows]
