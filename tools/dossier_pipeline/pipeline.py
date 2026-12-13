"""
Resumable, Checkpoint-Backed Game Dossier Enrichment Pipeline for Curator OS.

Capabilities:
  - Durable SQLite job state (`dossier_jobs`, `pipeline_runs`, `work_research_cache`)
    co-located with the persistent Game Identity Resolver (`identity.py`).
  - Modes: `dry-run`, `pilot`, `incremental`, `full`, `retry-failed`, `validate-only`,
    and `reprocess` (single game or single field).
  - Pre-generation local evidence gathering from `catalog.tsv`, `multi_source_harvest.json`,
    `year_provenance.json`, `verified_opinions.json`, and `deep_dossiers.json`.
  - Work-level shared history cache reuse across same-work releases while keeping
    release-specific fields independent.
  - Bounded concurrency with atomic per-game checkpointing so interrupting mid-run
    (e.g., halfway through a 100-game pilot) resumes cleanly with zero lost state
    and zero duplicate API billing.
  - Clean halt on FatalAuthError (401/403), QuotaExhaustedError (RPD/daily 429),
    or BudgetExceededError (USD cap).
"""
from __future__ import annotations

import concurrent.futures
import csv
import hashlib
import json
import sqlite3
import threading
import urllib.parse
import urllib.request
import uuid
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any, Callable, Iterable

from .gemini_client import (
    PROMPT_REVISION,
    BudgetExceededError,
    FatalAuthError,
    GeminiDossierClient,
    GenerationResult,
    PipelineError,
    QuotaConfig,
    QuotaExhaustedError,
    QuotaGuard,
    build_dossier_prompt,
    calculate_cost_usd,
    estimate_prompt_tokens,
    get_api_key,
)
from .identity import PLAT_DISPLAY, GameIdentityResolver, normalize_platform, utc_now_iso
from .validator import (
    AuditReport,
    audit_and_quarantine_dossier,
    build_ingestion_envelope,
)


@dataclass
class RunReport:
    run_id: str
    mode: str
    model: str
    total_selected: int = 0
    processed: int = 0
    accepted: int = 0
    needs_review: int = 0
    failed: int = 0
    skipped_cached: int = 0
    halted_reason: str | None = None
    tokens_in: int = 0
    tokens_out: int = 0
    cached_tokens: int = 0
    api_calls: int = 0
    cost_usd: float = 0.0
    cost_per_accepted_usd: float | None = None
    projected_full_catalog_usd: float | None = None
    details: dict[str, Any] = field(default_factory=dict)


PLATFORM_ARTICLE_TOKENS: dict[str, tuple[str, ...]] = {
    "SMS": ("master system", "mark iii", "sega master", "tectoy"),
    "gg": ("game gear", "gamegear"),
    "gb": ("game boy", "gameboy"),
    "gba": ("game boy advance", "gba"),
    "snes": ("super nintendo", "super famicom", "snes"),
    "sega": ("mega drive", "sega genesis", "genesis"),
    "nes": ("nintendo entertainment system", "famicom", "nes"),
    "32x": ("32x", "sega 32x", "mega 32x"),
    "ngpc": ("neo geo pocket", "ngpc"),
    "ps1": ("playstation", "ps1", "psx"),
    "arcade": ("arcade",),
    "ports": ("port", "homebrew", "linux", "pc", "dos", "doom", "open-source", "open source"),
}

FORBIDDEN_CONSOLE_TITLES = frozenset({
    "master system", "sega master system", "game gear", "sega game gear",
    "game boy", "game boy color", "game boy advance", "super nintendo entertainment system",
    "super nintendo", "sega genesis", "mega drive", "nintendo entertainment system",
    "famicom", "32x", "sega 32x", "neo geo pocket", "neo geo pocket color", "playstation",
})


def is_platform_verified_article(
    game_title: str,
    platform: str,
    article_title: str,
    extract_text: str,
) -> bool:
    """
    Guard against wrong-game Wikipedia matches such as:
      - SMS_aladdin -> 'Master System' (console article)
      - gg_arena -> 'The Elder Scrolls: Arena' (PC DOS game, never mentions Game Gear)
    """
    at_low = (article_title or "").strip().lower()
    if not at_low or at_low in FORBIDDEN_CONSOLE_TITLES:
        return False
    if at_low.startswith(("list of ", "lista de ", "category:", "categoria:")):
        return False
    if "(console)" in at_low or "(hardware)" in at_low:
        return False

    # Check meaningful token overlap with the GAME title itself (not platform name!)
    stop = {"the", "of", "and", "in", "a", "an", "to", "for", "video", "game", "jogo", "eletronico", "de", "da", "do"}
    import re as _re
    g_toks = {t for t in _re.findall(r"[a-z0-9]+", game_title.lower()) if len(t) >= 2 and t not in stop}
    a_toks = {t for t in _re.findall(r"[a-z0-9]+", at_low) if len(t) >= 2 and t not in stop}
    if g_toks and not (g_toks & a_toks):
        return False

    # Require the article text (or title) to actually reference this platform (or arcade/ports)
    plat_kws = PLATFORM_ARTICLE_TOKENS.get(platform, ())
    if plat_kws:
        body_low = (article_title + " " + (extract_text or "")).lower()
        if not any(kw in body_low for kw in plat_kws):
            return False
    return True


class LocalEvidenceRetriever:
    """
    Retrieves existing verified local Curator OS evidence BEFORE any LLM generation
    so prompts are grounded in real catalog/Wikipedia/Wikidata/Libretro records.
    """

    def __init__(self, curator_data_dir: str | Path, wiki_cache_path: str | Path | None = None, live_wiki_fetch: bool = False) -> None:
        self.data_dir = Path(curator_data_dir)
        self.wiki_cache_path = Path(wiki_cache_path) if wiki_cache_path else None
        self.live_wiki_fetch = live_wiki_fetch
        self._catalog: dict[str, dict[str, str]] = {}
        self._harvest: dict[str, Any] = {}
        self._year_prov: dict[str, Any] = {}
        self._opinions: dict[str, Any] = {}
        self._deep_dossiers: dict[str, Any] = {}
        self._wiki_cache: dict[str, Any] = {}
        self._wiki_lock = threading.Lock()
        self._loaded = False

    def load(self) -> None:
        if self._loaded:
            return
        cat_path = self.data_dir / "catalog.tsv"
        if cat_path.is_file():
            with open(cat_path, encoding="utf-8", errors="ignore") as f:
                for r in csv.DictReader(f, delimiter="\t"):
                    gid = (r.get("id") or "").strip()
                    if gid:
                        self._catalog[gid] = r
        for attr, fname in (
            ("_harvest", "multi_source_harvest.json"),
            ("_year_prov", "year_provenance.json"),
            ("_opinions", "verified_opinions.json"),
            ("_deep_dossiers", "deep_dossiers.json"),
        ):
            p = self.data_dir / fname
            if p.is_file():
                try:
                    setattr(self, attr, json.loads(p.read_text(encoding="utf-8")))
                except Exception:
                    setattr(self, attr, {})
        if self.wiki_cache_path and self.wiki_cache_path.is_file():
            try:
                self._wiki_cache = json.loads(self.wiki_cache_path.read_text(encoding="utf-8"))
            except Exception:
                self._wiki_cache = {}
        self._loaded = True

    def _save_wiki_cache(self) -> None:
        if not self.wiki_cache_path:
            return
        self.wiki_cache_path.parent.mkdir(parents=True, exist_ok=True)
        tmp = self.wiki_cache_path.with_suffix(".json.tmp")
        tmp.write_text(json.dumps(self._wiki_cache, ensure_ascii=False, indent=2), encoding="utf-8")
        tmp.replace(self.wiki_cache_path)

    def _clean_search_title(self, title: str) -> str:
        import re as _re
        s = _re.sub(r"[-:/|]+", " ", title)
        return _re.sub(r"\s+", " ", s).strip()

    def _fetch_wiki_lang(self, lang: str, queries: list[str], game_title: str = "", platform: str = "") -> dict[str, Any] | None:
        """Query free Wikipedia MediaWiki API (CC BY-SA) with strict platform-verification guard + extlinks."""
        headers = {"User-Agent": "CuratorOS-DossierPipeline/1.0 (https://github.com/melocalex/Curator-OS)"}
        candidate_titles: list[str] = []
        seen_t: set[str] = set()
        for query in queries:
            if not query.strip():
                continue
            q_enc = urllib.parse.quote(query)
            search_url = (
                f"https://{lang}.wikipedia.org/w/api.php?action=query&list=search"
                f"&srsearch={q_enc}&srlimit=5&format=json"
            )
            try:
                req = urllib.request.Request(search_url, headers=headers)
                with urllib.request.urlopen(req, timeout=12) as resp:
                    sdata = json.loads(resp.read().decode("utf-8", errors="replace"))
            except Exception:
                continue
            hits = (sdata.get("query") or {}).get("search") or []
            q_toks = set(self._clean_search_title(game_title or query).lower().split())
            ranked: list[tuple[int, str]] = []
            for h in hits:
                t = h.get("title", "")
                if not t or t.lower() in FORBIDDEN_CONSOLE_TITLES or t in seen_t:
                    continue
                if t.lower().startswith(("list of ", "lista de ")):
                    continue
                snip = h.get("snippet", "")
                blob = (t + " " + snip).lower()
                is_vg = any(
                    k in blob
                    for k in ("video game", "jogo", "game boy", "nintendo", "sega", "hudson", "platform", "arcade", "console", "famicom", "snes", "nes", "mega drive", "master system", "capcom", "konami", "namco", "game gear", "32x", "neo geo")
                )
                if not is_vg:
                    continue
                t_toks = set(self._clean_search_title(t).lower().split())
                sc = len(q_toks & t_toks) * 4 + (2 if "video game" in t.lower() or "jogo" in t.lower() else 0)
                if sc > 0:
                    ranked.append((sc, t))
            ranked.sort(reverse=True)
            for _, t in ranked[:2]:
                if t not in seen_t:
                    seen_t.add(t)
                    candidate_titles.append(t)
            if len(candidate_titles) >= 3:
                break

        for page_title in candidate_titles[:3]:
            res = self._fetch_wiki_page_by_title(lang, page_title)
            if not res:
                continue
            if game_title and platform and not is_platform_verified_article(game_title, platform, res["title"], res["extract"]):
                continue
            return res
        return None

    def _fetch_wiki_page_by_title(self, lang: str, page_title: str) -> dict[str, Any] | None:
        headers = {"User-Agent": "CuratorOS-DossierPipeline/1.0 (https://github.com/melocalex/Curator-OS)"}
        t_enc = urllib.parse.quote(page_title)
        extract_url = (
            f"https://{lang}.wikipedia.org/w/api.php?action=query&prop=extracts|info|pageprops|extlinks"
            f"&explaintext=1&inprop=url&ellimit=20&redirects=1&titles={t_enc}&format=json"
        )
        try:
            req = urllib.request.Request(extract_url, headers=headers)
            with urllib.request.urlopen(req, timeout=15) as resp:
                edata = json.loads(resp.read().decode("utf-8", errors="replace"))
        except Exception:
            return None
        pages = (edata.get("query") or {}).get("pages") or {}
        for p in pages.values():
            if not isinstance(p, dict) or p.get("missing") is not None:
                continue
            ext = (p.get("extract") or "").strip()
            curl = (p.get("fullurl") or "").strip()
            qid = ((p.get("pageprops") or {}).get("wikibase_item") or "").strip()
            extlinks = [
                str(e.get("*") or e.get("url") or "")
                for e in (p.get("extlinks") or [])
                if isinstance(e, dict)
            ]
            useful_links = [
                u for u in extlinks
                if u.startswith(("http://", "https://"))
                and any(
                    d in u.lower()
                    for d in (
                        "mobygames", "nintendolife", "gamefaqs", "archive.org", "ign.com",
                        "eurogamer", "gamespot", "hardcoregaming101", "strategywiki",
                        "shmuplations", "sega-16", "segaretro", "allgame", "defunctgames",
                    )
                )
            ][:8]
            if len(ext) >= 120 and curl:
                return {
                    "title": p.get("title", page_title),
                    "url": curl,
                    "qid": qid,
                    "extract": ext[:7500],
                    "extlinks": useful_links,
                }
        return None

    def _fetch_mediawiki_external(self, api_base: str, site_name: str, game_title: str, platform: str) -> dict[str, Any] | None:
        """Query open retro MediaWiki APIs (Sega Retro, StrategyWiki) for genuine non-Wikipedia sources."""
        headers = {"User-Agent": "CuratorOS-DossierPipeline/1.0 (https://github.com/melocalex/Curator-OS)"}
        clean_t = self._clean_search_title(game_title)
        try:
            s_url = f"{api_base}?action=query&list=search&srsearch={urllib.parse.quote(clean_t)}&srlimit=3&format=json"
            with urllib.request.urlopen(urllib.request.Request(s_url, headers=headers), timeout=8) as resp:
                sdata = json.loads(resp.read().decode("utf-8", errors="replace"))
            hits = (sdata.get("query") or {}).get("search") or []
            if not hits:
                return None
            page_t = hits[0].get("title", "")
            if not page_t:
                return None
            p_url = f"{api_base}?action=query&prop=extracts|info&exintro=1&explaintext=1&inprop=url&redirects=1&titles={urllib.parse.quote(page_t)}&format=json"
            with urllib.request.urlopen(urllib.request.Request(p_url, headers=headers), timeout=8) as resp:
                pdata = json.loads(resp.read().decode("utf-8", errors="replace"))
            for p in ((pdata.get("query") or {}).get("pages") or {}).values():
                if isinstance(p, dict) and p.get("missing") is None:
                    ext = (p.get("extract") or "").strip()
                    curl = (p.get("fullurl") or "").strip()
                    if len(ext) >= 80 and curl and is_platform_verified_article(game_title, platform, p.get("title", page_t), ext):
                        return {"site": site_name, "title": p.get("title", page_t), "url": curl, "extract": ext[:2500]}
        except Exception:
            return None
        return None

    def _fetch_wikidata_entity(self, qid: str) -> dict[str, Any] | None:
        """Fetch verified Wikidata dates, external database IDs (MobyGames/GameFAQs/IGDB/Archive), AND creators (P86/P57/P287/P162)."""
        if not qid or not qid.startswith("Q"):
            return None
        headers = {"User-Agent": "CuratorOS-DossierPipeline/1.0 (https://github.com/melocalex/Curator-OS)"}
        url = f"https://www.wikidata.org/w/api.php?action=wbgetentities&ids={urllib.parse.quote(qid)}&props=labels|descriptions|claims|sitelinks&languages=en|pt&format=json"
        try:
            req = urllib.request.Request(url, headers=headers)
            with urllib.request.urlopen(req, timeout=12) as resp:
                data = json.loads(resp.read().decode("utf-8", errors="replace"))
        except Exception:
            return None
        ent = (data.get("entities") or {}).get(qid)
        if not isinstance(ent, dict):
            return None
        claims = ent.get("claims") or {}
        dates = []
        for c in claims.get("P577") or []:
            tv = (((c.get("mainsnak") or {}).get("datavalue") or {}).get("value") or {}).get("time")
            if isinstance(tv, str) and len(tv) >= 11:
                dates.append(tv[1:11].replace("-00", ""))

        def _first_val(prop: str) -> str:
            for c in claims.get(prop) or []:
                v = ((c.get("mainsnak") or {}).get("datavalue") or {}).get("value")
                if isinstance(v, str) and v.strip():
                    return v.strip()
            return ""

        # Collect creator QIDs (P86=composer, P57=director, P287=designer, P162=producer)
        creator_qids: list[tuple[str, str]] = []
        for prop, role in (("P86", "composer"), ("P57", "director"), ("P287", "designer"), ("P162", "producer")):
            for c in (claims.get(prop) or [])[:3]:
                cid = (((c.get("mainsnak") or {}).get("datavalue") or {}).get("value") or {}).get("id")
                if isinstance(cid, str) and cid.startswith("Q"):
                    creator_qids.append((cid, role))

        creators_resolved: list[dict[str, str]] = []
        if creator_qids:
            uniq_cids = list(dict.fromkeys(c for c, _ in creator_qids))
            try:
                c_url = f"https://www.wikidata.org/w/api.php?action=wbgetentities&ids={'|'.join(uniq_cids)}&props=labels&languages=en&format=json"
                with urllib.request.urlopen(urllib.request.Request(c_url, headers=headers), timeout=10) as resp:
                    cdata = json.loads(resp.read().decode("utf-8", errors="replace"))
                ents = cdata.get("entities") or {}
                for cid, role in creator_qids:
                    lbl = (((ents.get(cid) or {}).get("labels") or {}).get("en") or {}).get("value")
                    if lbl:
                        creators_resolved.append({"name": lbl, "role": role, "wikidata_qid": cid})
            except Exception:
                pass

        pt_title = ((ent.get("sitelinks") or {}).get("ptwiki") or {}).get("title") or ""
        return {
            "qid": qid,
            "url": f"https://www.wikidata.org/wiki/{qid}",
            "label_en": ((ent.get("labels") or {}).get("en") or {}).get("value", ""),
            "label_pt": ((ent.get("labels") or {}).get("pt") or {}).get("value", ""),
            "desc_pt": ((ent.get("descriptions") or {}).get("pt") or {}).get("value", ""),
            "release_dates": sorted(set(dates))[:5],
            "mobygames_id": _first_val("P1933"),
            "gamefaqs_id": _first_val("P4769"),
            "igdb_slug": _first_val("P5794"),
            "archive_id": _first_val("P724"),
            "creators": creators_resolved,
            "ptwiki_title": pt_title,
        }

    def _ensure_live_wiki(
        self,
        game_id: str,
        title: str,
        platform: str,
        existing_wiki_title: str = "",
        existing_qid: str = "",
    ) -> dict[str, Any]:
        with self._wiki_lock:
            cached = self._wiki_cache.get(game_id)
            if isinstance(cached, dict) and cached.get("v") == 2:
                return cached
        clean_t = self._clean_search_title(title)
        plat_short = {
            "gb": "Game Boy", "gba": "Game Boy Advance", "snes": "SNES",
            "sega": "Sega Genesis", "nes": "NES", "SMS": "Master System",
            "gg": "Game Gear", "32x": "32X", "ngpc": "Neo Geo Pocket",
        }.get(platform, platform)
        base_no_sub = title.split(" - ")[0].split(":")[0].strip()

        en = None
        if existing_wiki_title:
            cand = self._fetch_wiki_page_by_title("en", existing_wiki_title)
            if cand and is_platform_verified_article(title, platform, cand["title"], cand["extract"]):
                en = cand
        if en is None:
            en = self._fetch_wiki_lang(
                "en",
                [
                    f"{clean_t} {plat_short} video game",
                    f"{clean_t} video game",
                    f"{self._clean_search_title(base_no_sub)} {plat_short} video game",
                ],
                game_title=title,
                platform=platform,
            )

        qid = (en.get("qid") if isinstance(en, dict) else "") or existing_qid
        wd = self._fetch_wikidata_entity(qid) if qid else None

        pt_queries = [f"{clean_t} {plat_short} jogo", f"{clean_t} jogo"]
        if isinstance(wd, dict) and wd.get("ptwiki_title"):
            pt_queries.insert(0, wd["ptwiki_title"])
        pt = self._fetch_wiki_lang("pt", pt_queries, game_title=title, platform=platform)

        # Open non-Wikipedia retro wikis (Sega Retro for Sega platforms, StrategyWiki as general gaming wiki)
        sega_retro = None
        if platform in ("SMS", "sega", "gg", "32x"):
            sega_retro = self._fetch_mediawiki_external("https://segaretro.org/api.php", "Sega Retro", title, platform)
        strategy_wiki = self._fetch_mediawiki_external("https://strategywiki.org/w/api.php", "StrategyWiki", title, platform)

        entry = {"v": 2, "en": en, "pt": pt, "wikidata": wd, "sega_retro": sega_retro, "strategy_wiki": strategy_wiki}
        with self._wiki_lock:
            self._wiki_cache[game_id] = entry
            self._save_wiki_cache()
        return entry

    def get_evidence(self, game_id: str) -> dict[str, Any]:
        self.load()
        cat = self._catalog.get(game_id, {})
        raw_hm = self._harvest.get(game_id, {}) if isinstance(self._harvest.get(game_id), dict) else {}
        # Guard against poisoned local harvest entries (e.g. gg_arena -> The Elder Scrolls: Arena, SMS_aladdin -> Master System)
        hm = dict(raw_hm)
        if hm.get("wiki_title") and cat.get("title") and cat.get("platform"):
            if not is_platform_verified_article(
                cat["title"],
                cat["platform"],
                str(hm.get("wiki_title") or ""),
                str(hm.get("extract_en") or ""),
            ):
                for bad_k in ("wiki_title", "wiki_pt_title", "extract_en", "extract_pt", "qid"):
                    hm.pop(bad_k, None)
        yp = self._year_prov.get(game_id, {}) if isinstance(self._year_prov.get(game_id), dict) else {}
        ops = self._opinions.get(game_id, []) if isinstance(self._opinions.get(game_id), list) else []
        dd = self._deep_dossiers.get(game_id, {}) if isinstance(self._deep_dossiers.get(game_id), dict) else {}

        sources: list[dict[str, Any]] = []
        if hm.get("wiki_title"):
            wt = str(hm["wiki_title"]).replace(" ", "_")
            sources.append({
                "id": "src_enwiki",
                "title": f"{hm['wiki_title']} — Wikipedia (EN)",
                "publisher": "Wikipedia (CC BY-SA)",
                "url": f"https://en.wikipedia.org/wiki/{wt}",
                "source_type": "encyclopedia",
            })
        if hm.get("wiki_pt_title"):
            pt = str(hm["wiki_pt_title"]).replace(" ", "_")
            sources.append({
                "id": "src_ptwiki",
                "title": f"{hm['wiki_pt_title']} — Wikipédia (PT)",
                "publisher": "Wikipédia (CC BY-SA)",
                "url": f"https://pt.wikipedia.org/wiki/{pt}",
                "source_type": "encyclopedia",
            })
        if hm.get("qid"):
            sources.append({
                "id": "src_wikidata",
                "title": f"Wikidata item {hm['qid']}",
                "publisher": "Wikidata (CC0)",
                "url": f"https://www.wikidata.org/wiki/{hm['qid']}",
                "source_type": "database",
            })

        metadata = {
            "title": cat.get("title", ""),
            "platform": cat.get("platform", ""),
            "dev": cat.get("dev") or hm.get("dev") or "",
            "pub": cat.get("pub") or hm.get("pub") or "",
            "genre": cat.get("genre") or hm.get("genre") or "",
            "players": cat.get("players") or hm.get("players") or "",
            "verified_year": yp.get("year"),
            "year_source": yp.get("source"),
            "franchise": hm.get("franchise") or hm.get("series") or "",
            "edition_orig": cat.get("ed_orig", ""),
            "edition_ptbr": cat.get("ed_ptbr", ""),
        }
        ex_en = (hm.get("extract_en") or cat.get("story_en") or "")[:6500]
        ex_pt = (hm.get("extract_pt") or cat.get("story_pt") or "")[:6500]
        extra_excerpts: dict[str, str] = {}

        # ALWAYS enrich with non-Wikipedia external sources + Wikidata creators + platform-verified full articles!
        if self.live_wiki_fetch and cat.get("title"):
            live = self._ensure_live_wiki(
                game_id,
                cat["title"],
                cat.get("platform", ""),
                existing_wiki_title=str(hm.get("wiki_title") or ""),
                existing_qid=str(hm.get("qid") or ""),
            )
            if isinstance(live.get("en"), dict) and live["en"].get("extract"):
                if len(live["en"]["extract"]) > len(ex_en):
                    ex_en = live["en"]["extract"][:6500]
                if not any(s["id"] == "src_enwiki" for s in sources):
                    sources.append({
                        "id": "src_enwiki",
                        "title": f"{live['en']['title']} — Wikipedia (EN)",
                        "publisher": "Wikipedia (CC BY-SA)",
                        "url": live["en"]["url"],
                        "source_type": "encyclopedia",
                    })
                for idx_l, ext_u in enumerate(live["en"].get("extlinks") or []):
                    sources.append({
                        "id": f"src_ext_{idx_l + 1:02d}",
                        "title": f"Referenced page for {live['en']['title']}",
                        "publisher": urllib.parse.urlparse(ext_u).netloc.replace("www.", ""),
                        "url": ext_u,
                        "source_type": "review" if any(k in ext_u.lower() for k in ("review", "nintendolife", "eurogamer", "ign", "sega-16", "hardcoregaming101")) else "database",
                    })
            if isinstance(live.get("pt"), dict) and live["pt"].get("extract"):
                if len(live["pt"]["extract"]) > len(ex_pt):
                    ex_pt = live["pt"]["extract"][:6500]
                if not any(s["id"] == "src_ptwiki" for s in sources):
                    sources.append({
                        "id": "src_ptwiki",
                        "title": f"{live['pt']['title']} — Wikipédia (PT)",
                        "publisher": "Wikipédia (CC BY-SA)",
                        "url": live["pt"]["url"],
                        "source_type": "encyclopedia",
                    })
            if isinstance(live.get("sega_retro"), dict):
                sr = live["sega_retro"]
                extra_excerpts["sega_retro"] = sr["extract"]
                sources.append({
                    "id": "src_segaretro",
                    "title": f"{sr['title']} — Sega Retro",
                    "publisher": "Sega Retro",
                    "url": sr["url"],
                    "source_type": "database",
                })
            if isinstance(live.get("strategy_wiki"), dict):
                sw = live["strategy_wiki"]
                extra_excerpts["strategy_wiki"] = sw["extract"]
                sources.append({
                    "id": "src_strategywiki",
                    "title": f"{sw['title']} — StrategyWiki",
                    "publisher": "StrategyWiki",
                    "url": sw["url"],
                    "source_type": "database",
                })
            if isinstance(live.get("wikidata"), dict) and live["wikidata"].get("qid"):
                wd = live["wikidata"]
                metadata["wikidata_release_dates"] = wd.get("release_dates", [])
                if wd.get("creators"):
                    metadata["known_creators_wikidata"] = wd["creators"]
                if wd.get("mobygames_id"):
                    mg_id = wd["mobygames_id"]
                    mg_url = f"https://www.mobygames.com/game/{mg_id}/" if not mg_id.startswith("http") else mg_id
                    if not any(s["url"] == mg_url for s in sources):
                        sources.append({
                            "id": "src_mobygames",
                            "title": f"{wd.get('label_en') or cat['title']} — MobyGames",
                            "publisher": "MobyGames",
                            "url": mg_url,
                            "source_type": "database",
                        })
                if wd.get("gamefaqs_id"):
                    gf_url = f"https://gamefaqs.gamespot.com/games/{wd['gamefaqs_id']}"
                    if not any("gamefaqs" in s["url"] for s in sources):
                        sources.append({
                            "id": "src_gamefaqs",
                            "title": f"{wd.get('label_en') or cat['title']} — GameFAQs",
                            "publisher": "GameFAQs",
                            "url": gf_url,
                            "source_type": "database",
                        })
                if wd.get("igdb_slug"):
                    ig_url = f"https://www.igdb.com/games/{wd['igdb_slug']}"
                    if not any("igdb.com" in s["url"] for s in sources):
                        sources.append({
                            "id": "src_igdb",
                            "title": f"{wd.get('label_en') or cat['title']} — IGDB",
                            "publisher": "IGDB",
                            "url": ig_url,
                            "source_type": "database",
                        })
                if wd.get("archive_id"):
                    ar_url = f"https://archive.org/details/{wd['archive_id']}"
                    if not any(ar_url == s["url"] for s in sources):
                        sources.append({
                            "id": "src_archive",
                            "title": f"{wd.get('label_en') or cat['title']} — Internet Archive",
                            "publisher": "Internet Archive",
                            "url": ar_url,
                            "source_type": "archive",
                        })
                if not any(s["id"] == "src_wikidata" for s in sources):
                    sources.append({
                        "id": "src_wikidata",
                        "title": f"Wikidata item {wd['qid']}",
                        "publisher": "Wikidata (CC0)",
                        "url": wd["url"],
                        "source_type": "database",
                    })

        # Deduplicate sources by URL cleanly
        dedup_sources: list[dict[str, Any]] = []
        seen_urls: set[str] = set()
        for s in sources:
            u = (s.get("url") or "").strip()
            if u and u not in seen_urls:
                seen_urls.add(u)
                dedup_sources.append(s)
        sources = dedup_sources

        excerpts = {
            "extract_en": ex_en,
            "extract_pt": ex_pt,
            "existing_deep_dossier_tier": dd.get("tier"),
            **extra_excerpts,
        }
        # Attach any locally harvested real X community posts (from cache/x_harvester/*.sqlite3)
        x_posts_out: list[dict[str, Any]] = []
        seen_x_links: set[str] = set()
        x_dir = self.data_dir.parent / "cache" / "x_harvester"
        if x_dir.is_dir():
            for xdb in sorted(x_dir.glob("*.sqlite3")):
                try:
                    xc = sqlite3.connect(str(xdb))
                    xc.row_factory = sqlite3.Row
                    xrows = xc.execute(
                        """
                        SELECT author_username, created_at, lang, like_count, retweet_count, category, text, permalink, quality_score
                        FROM x_posts WHERE game_id = ?
                        ORDER BY (like_count * 2 + retweet_count * 3 + quality_score) DESC LIMIT 12
                        """,
                        (game_id,),
                    ).fetchall()
                    xc.close()
                    for xr in xrows:
                        d_xr = dict(xr)
                        link = str(d_xr.get("permalink") or "")
                        if link and link in seen_x_links:
                            continue
                        seen_x_links.add(link)
                        x_posts_out.append(d_xr)
                except Exception:
                    pass
            x_posts_out.sort(
                key=lambda x: (int(x.get("like_count") or 0) * 2 + int(x.get("retweet_count") or 0) * 3, float(x.get("quality_score") or 0)),
                reverse=True,
            )
            x_posts_out = x_posts_out[:10]

        return {
            "sources": sources,
            "metadata": metadata,
            "excerpts": excerpts,
            "opinions": ops[:10],
            "x_posts": x_posts_out[:5],
            "has_existing_curated_dossier": dd.get("tier") == "curated",
        }


class DossierPipeline:
    """
    End-to-end resumable Curator OS Game Dossier Pipeline backed by SQLite
    and file-based versioned ingestion envelopes.
    """

    def __init__(
        self,
        db_path: str | Path,
        out_dir: str | Path,
        curator_data_dir: str | Path,
        client: GeminiDossierClient | None = None,
        live_wiki_fetch: bool = False,
    ) -> None:
        self.db_path = Path(db_path)
        self.out_dir = Path(out_dir)
        self.envelopes_dir = self.out_dir / "envelopes"
        self.dossiers_dir = self.out_dir / "dossiers_v1"
        self.envelopes_dir.mkdir(parents=True, exist_ok=True)
        self.dossiers_dir.mkdir(parents=True, exist_ok=True)

        self.curator_data_dir = Path(curator_data_dir)
        self.resolver = GameIdentityResolver(self.db_path)
        self.evidence = LocalEvidenceRetriever(
            self.curator_data_dir,
            wiki_cache_path=self.out_dir / "wiki_evidence_cache.json",
            live_wiki_fetch=live_wiki_fetch,
        )
        self.client = client
        self._db_lock = threading.Lock()
        self._init_job_tables()

    def close(self) -> None:
        self.resolver.close()

    def __enter__(self) -> "DossierPipeline":
        return self

    def __exit__(self, exc_type: Any, exc: Any, tb: Any) -> None:
        self.close()

    def _init_job_tables(self) -> None:
        with self.resolver.conn:
            self.resolver.conn.executescript(
                """
                CREATE TABLE IF NOT EXISTS pipeline_runs (
                    run_id TEXT PRIMARY KEY,
                    mode TEXT NOT NULL,
                    model TEXT,
                    prompt_revision TEXT NOT NULL,
                    started_at TEXT NOT NULL,
                    finished_at TEXT,
                    halted_reason TEXT,
                    total_selected INTEGER DEFAULT 0,
                    processed INTEGER DEFAULT 0,
                    accepted INTEGER DEFAULT 0,
                    needs_review INTEGER DEFAULT 0,
                    failed INTEGER DEFAULT 0,
                    tokens_in INTEGER DEFAULT 0,
                    tokens_out INTEGER DEFAULT 0,
                    cost_usd REAL DEFAULT 0.0
                );

                CREATE TABLE IF NOT EXISTS dossier_jobs (
                    game_id TEXT PRIMARY KEY,
                    work_id TEXT NOT NULL,
                    status TEXT NOT NULL DEFAULT 'pending',
                    stage_checkpoint TEXT NOT NULL DEFAULT 'init',
                    user_edited INTEGER NOT NULL DEFAULT 0,
                    prompt_revision TEXT,
                    model TEXT,
                    content_hash TEXT,
                    attempts INTEGER NOT NULL DEFAULT 0,
                    tokens_in INTEGER NOT NULL DEFAULT 0,
                    tokens_out INTEGER NOT NULL DEFAULT 0,
                    cached_tokens INTEGER NOT NULL DEFAULT 0,
                    latency_ms INTEGER NOT NULL DEFAULT 0,
                    cost_usd REAL NOT NULL DEFAULT 0.0,
                    envelope_path TEXT,
                    dossier_path TEXT,
                    last_error TEXT,
                    updated_at TEXT NOT NULL,
                    FOREIGN KEY(game_id) REFERENCES catalog_releases(game_id)
                );

                CREATE INDEX IF NOT EXISTS idx_jobs_status ON dossier_jobs(status);

                CREATE TABLE IF NOT EXISTS work_research_cache (
                    work_id TEXT PRIMARY KEY,
                    shared_summary_pt TEXT NOT NULL,
                    source_game_id TEXT NOT NULL,
                    prompt_revision TEXT NOT NULL,
                    updated_at TEXT NOT NULL
                );
                """
            )

    # ------------------------------------------------------------------
    # Stage 1: Inventory & Catalog Sync
    # ------------------------------------------------------------------
    def sync_inventory(self) -> dict[str, Any]:
        cat_tsv = self.curator_data_dir / "catalog.tsv"
        harvest = self.curator_data_dir / "multi_source_harvest.json"
        yp = self.curator_data_dir / "year_provenance.json"
        mig = self.curator_data_dir / "id_migration.json"
        res = self.resolver.import_catalog(
            cat_tsv,
            harvest_json=harvest if harvest.is_file() else None,
            year_provenance_json=yp if yp.is_file() else None,
            id_migration_json=mig if mig.is_file() else None,
        )
        # Ensure every catalog release has a pending job row without clobbering existing job state
        now = utc_now_iso()
        with self.resolver.conn:
            self.resolver.conn.execute(
                """
                INSERT OR IGNORE INTO dossier_jobs (game_id, work_id, status, stage_checkpoint, updated_at)
                SELECT game_id, work_id, 'pending', 'inventory', ? FROM catalog_releases
                """,
                (now,),
            )
        summary = self.resolver.get_inventory_summary()
        summary["sync"] = res
        return summary

    def mark_user_edited(self, game_id: str) -> None:
        """Protect a user-created or manually curated dossier from ever being overwritten."""
        with self._db_lock, self.resolver.conn:
            self.resolver.conn.execute(
                "UPDATE dossier_jobs SET user_edited = 1, updated_at = ? WHERE game_id = ?",
                (utc_now_iso(), game_id),
            )

    # ------------------------------------------------------------------
    # Dry-Run Mode (Zero Paid Calls, Real Prompt-Measured Projections)
    # ------------------------------------------------------------------
    def dry_run(
        self,
        model_hint: str = "flash",
        sample_size: int = 100,
        batch_mode: bool = False,
    ) -> dict[str, Any]:
        """
        Inspect full catalog inventory, sample real prompt sizes (not assumed 5k tokens!),
        and project token volume & USD cost range with ZERO paid API calls.
        """
        inv = self.sync_inventory()
        rows = self.resolver.conn.execute(
            """
            SELECT r.game_id, r.work_id, r.platform_id, r.title, r.release_year, r.region, j.status, j.tokens_in, j.tokens_out, j.cost_usd
            FROM catalog_releases r
            JOIN dossier_jobs j ON j.game_id = r.game_id
            ORDER BY r.game_id
            """
        ).fetchall()

        total = len(rows)
        pending_rows = [r for r in rows if r["status"] in ("pending", "failed")]
        measured_rows = [r for r in rows if r["tokens_in"] > 0 and r["tokens_out"] > 0]

        # Sample real prompt sizes across evenly spaced pending games
        step = max(1, len(pending_rows) // max(1, min(sample_size, len(pending_rows))))
        sample = pending_rows[::step][:sample_size]
        sample_in_tokens: list[int] = []
        for r in sample:
            ev = self.evidence.get_evidence(r["game_id"])
            prompt = build_dossier_prompt(
                {
                    "title": r["title"],
                    "platform": r["platform_id"],
                    "platform_display": PLAT_DISPLAY.get(r["platform_id"], r["platform_id"]),
                    "release_year": r["release_year"],
                    "region": r["region"],
                },
                ev,
            )
            sample_in_tokens.append(estimate_prompt_tokens(prompt))

        avg_in_est = int(round(sum(sample_in_tokens) / max(1, len(sample_in_tokens)))) if sample_in_tokens else 0

        if measured_rows:
            avg_in = int(round(sum(r["tokens_in"] for r in measured_rows) / len(measured_rows)))
            avg_out = int(round(sum(r["tokens_out"] for r in measured_rows) / len(measured_rows)))
            basis = f"measured_pilot ({len(measured_rows)} completed games)"
        else:
            avg_in = avg_in_est
            # Honest pre-pilot output range rather than pretending a single fixed 5k output
            avg_out = 2200
            basis = f"pre_pilot_prompt_sample ({len(sample_in_tokens)} real prompts; output token count is pre-pilot estimate until pilot runs)"

        est_pending = len(pending_rows)
        proj_standard_usd = round(
            est_pending * calculate_cost_usd(model_hint, avg_in, avg_out, batch_mode=False), 2
        )
        proj_batch_usd = round(
            est_pending * calculate_cost_usd(model_hint, avg_in, avg_out, batch_mode=True), 2
        )
        # Account for typical ~10% retry/validation overhead
        proj_with_retries_usd = round((proj_batch_usd if batch_mode else proj_standard_usd) * 1.10, 2)

        return {
            "mode": "dry-run",
            "paid_api_calls_made": 0,
            "inventory": inv,
            "pending_games": est_pending,
            "already_completed_games": total - est_pending,
            "estimate_basis": basis,
            "avg_prompt_tokens_estimated": avg_in,
            "avg_output_tokens_assumed_or_measured": avg_out,
            "projected_total_tokens_in": avg_in * est_pending,
            "projected_total_tokens_out": avg_out * est_pending,
            "model_pricing_tier": model_hint,
            "projected_standard_api_usd": proj_standard_usd,
            "projected_batch_api_usd": proj_batch_usd,
            "projected_with_10pct_retry_buffer_usd": proj_with_retries_usd,
        }

    # ------------------------------------------------------------------
    # Validate-Only Mode (Offline Ingestion of Existing Raw Model Outputs)
    # ------------------------------------------------------------------
    def ingest_raw_output(
        self,
        game_id: str,
        raw_model_output: dict[str, Any],
        run_id: str = "validate-only",
        model: str = "offline-fixture",
        prompt_revision: str = PROMPT_REVISION,
        usage: dict[str, Any] | None = None,
        cost_usd: float = 0.0,
        latency_ms: int = 0,
        grounding_sources: list[dict[str, Any]] | None = None,
        respect_user_edits: bool = True,
    ) -> dict[str, Any]:
        """
        Ingest an untrusted raw model dossier output:
          1. Structural repair + strict schema validation + evidence/score quarantine
          2. Local related-game resolution & safe bidirectional graph edges (NO fake IDs!)
          3. Register AI alternate titles as UNVERIFIED aliases (`verified = 0`)
          4. Persist versioned ingestion envelope + clean public v1 dossier
          5. Checkpoint durable job state in SQLite
        """
        with self._db_lock:
            row = self.resolver.conn.execute(
                """
                SELECT r.game_id, r.work_id, r.platform_id, r.title, j.user_edited
                FROM catalog_releases r
                LEFT JOIN dossier_jobs j ON j.game_id = r.game_id
                WHERE r.game_id = ?
                """,
                (game_id,),
            ).fetchone()
        if not row:
            raise PipelineError(f"Unknown catalog game_id '{game_id}' — refusing to create speculative local release ID.")
        if respect_user_edits and row["user_edited"] == 1:
            return {"game_id": game_id, "status": "skipped_user_edited"}

        audited_doc, audit_report = audit_and_quarantine_dossier(raw_model_output)

        # Register alternate titles from AI output strictly as UNVERIFIED aliases
        ident = audited_doc.get("identity") or {}
        alt_titles = list(ident.get("alternate_titles") or [])
        if ident.get("original_title"):
            alt_titles.append(str(ident["original_title"]))
        with self._db_lock:
            for alt in alt_titles:
                self.resolver.register_alias(
                    game_id=game_id,
                    alias=str(alt),
                    platform=row["platform_id"],
                    source="ai_dossier_suggestion",
                    confidence=0.6,
                    verified=False,
                )
            rel_res = self.resolver.resolve_and_link_related_games(
                src_game_id=game_id,
                related_games=audited_doc.get("related_games") or [],
                evidence_source_ids=(audited_doc.get("references") or {}).get("editorial_source_ids") or [],
                origin="dossier_pipeline",
            )

        envelope = build_ingestion_envelope(
            game_id=game_id,
            work_id=row["work_id"],
            raw_model_output=raw_model_output,
            audited_dossier=audited_doc,
            audit_report=audit_report,
            related_resolution=rel_res,
            run_id=run_id,
            model=model,
            prompt_revision=prompt_revision,
            usage=usage,
            cost_usd=cost_usd,
            grounding_sources=grounding_sources,
        )

        safe_gid = "".join(c if (c.isalnum() or c in "_-.") else "_" for c in game_id)[:96]
        env_path = self.envelopes_dir / f"{safe_gid}.envelope.json"
        dos_path = self.dossiers_dir / f"{safe_gid}.json"
        env_path.write_text(json.dumps(envelope, ensure_ascii=False, indent=2), encoding="utf-8")
        dos_path.write_text(json.dumps(audited_doc, ensure_ascii=False, indent=2), encoding="utf-8")

        content_hash = hashlib.sha256(
            json.dumps(audited_doc, ensure_ascii=False, sort_keys=True).encode("utf-8")
        ).hexdigest()[:16]

        if not audit_report.valid_schema:
            final_status = "failed"
            last_err = "; ".join(f"{e.code}@{e.path}" for e in audit_report.schema_errors[:5])
        elif audit_report.requires_manual_review:
            final_status = "needs_review"
            last_err = None
        else:
            final_status = "accepted"
            last_err = None

        usage_d = usage or {}
        now = utc_now_iso()
        with self._db_lock, self.resolver.conn:
            self.resolver.conn.execute(
                """
                INSERT INTO dossier_jobs (
                    game_id, work_id, status, stage_checkpoint, prompt_revision, model,
                    content_hash, attempts, tokens_in, tokens_out, cached_tokens, latency_ms,
                    cost_usd, envelope_path, dossier_path, last_error, updated_at
                ) VALUES (?, ?, ?, 'ingested', ?, ?, ?, 1, ?, ?, ?, ?, ?, ?, ?, ?, ?)
                ON CONFLICT(game_id) DO UPDATE SET
                    status=excluded.status,
                    stage_checkpoint='ingested',
                    prompt_revision=excluded.prompt_revision,
                    model=excluded.model,
                    content_hash=excluded.content_hash,
                    attempts=dossier_jobs.attempts + 1,
                    tokens_in=dossier_jobs.tokens_in + excluded.tokens_in,
                    tokens_out=dossier_jobs.tokens_out + excluded.tokens_out,
                    cached_tokens=dossier_jobs.cached_tokens + excluded.cached_tokens,
                    latency_ms=excluded.latency_ms,
                    cost_usd=dossier_jobs.cost_usd + excluded.cost_usd,
                    envelope_path=excluded.envelope_path,
                    dossier_path=excluded.dossier_path,
                    last_error=excluded.last_error,
                    updated_at=excluded.updated_at
                """,
                (
                    game_id, row["work_id"], final_status, prompt_revision, model, content_hash,
                    int(usage_d.get("tokens_in") or 0),
                    int(usage_d.get("tokens_out") or 0),
                    int(usage_d.get("cached_tokens") or 0),
                    int(latency_ms),
                    float(cost_usd),
                    str(env_path), str(dos_path), last_err, now,
                ),
            )
            # Cache work-level shared summary when schema is valid (supports v1/v2.0 and v2.1 locales)
            if str(audited_doc.get("schema_version")) == "2.1":
                short_desc = (((audited_doc.get("locales") or {}).get("pt-BR") or {}).get("editorial") or {}).get("short_description") or ""
            else:
                short_desc = (audited_doc.get("editorial") or {}).get("short_description") or ""
            if audit_report.valid_schema and short_desc:
                self.resolver.conn.execute(
                    """
                    INSERT OR IGNORE INTO work_research_cache
                      (work_id, shared_summary_pt, source_game_id, prompt_revision, updated_at)
                    VALUES (?, ?, ?, ?, ?)
                    """,
                    (row["work_id"], short_desc, game_id, prompt_revision, now),
                )

        return {
            "game_id": game_id,
            "work_id": row["work_id"],
            "status": final_status,
            "valid_schema": audit_report.valid_schema,
            "repairs_count": len(audit_report.repairs),
            "quarantined_scores": len(audit_report.quarantined_scores),
            "resolved_related": len(rel_res["resolved"]),
            "unresolved_related": len(rel_res["unresolved"]),
            "envelope_path": str(env_path),
            "dossier_path": str(dos_path),
            "audit_report": audit_report,
            "related_resolution": rel_res,
        }

    # ------------------------------------------------------------------
    # Job Selection Helpers (Pilot / Incremental / Full / Retry-Failed)
    # ------------------------------------------------------------------
    def select_pilot_game_ids(
        self,
        limit: int = 10,
        include_ids: Iterable[str] = (),
        exclude_ids: Iterable[str] = (),
    ) -> list[str]:
        """Select a diverse multi-platform pilot set (optionally excluding previously tested IDs)."""
        picked: list[str] = []
        excluded = set(exclude_ids)
        seen: set[str] = set(excluded)
        priority = ([] if excluded else ["gb_adventure_island_ii_aliens_in_paradise"]) + list(include_ids)
        for gid in priority:
            row = self.resolver.conn.execute(
                "SELECT game_id FROM catalog_releases WHERE game_id = ?", (gid,)
            ).fetchone()
            if row and gid not in seen:
                picked.append(gid)
                seen.add(gid)

        # Round-robin across platforms for genuine diversity
        plats = [
            r["platform_id"]
            for r in self.resolver.conn.execute(
                "SELECT DISTINCT platform_id FROM catalog_releases ORDER BY platform_id"
            ).fetchall()
        ]
        by_plat: dict[str, list[str]] = {}
        for p in plats:
            by_plat[p] = [
                r["game_id"]
                for r in self.resolver.conn.execute(
                    """
                    SELECT r.game_id FROM catalog_releases r
                    JOIN dossier_jobs j ON j.game_id = r.game_id
                    WHERE r.platform_id = ? AND j.user_edited = 0
                    ORDER BY r.game_id
                    """,
                    (p,),
                ).fetchall()
                if r["game_id"] not in excluded
            ]
        idx = 0
        while len(picked) < limit:
            progressed = False
            for p in plats:
                plist = by_plat[p]
                if idx < len(plist):
                    gid = plist[idx]
                    if gid not in seen:
                        picked.append(gid)
                        seen.add(gid)
                        progressed = True
                        if len(picked) >= limit:
                            break
            if not progressed:
                break
            idx += 1
        return picked[:limit]

    def select_game_ids_for_mode(
        self,
        mode: str,
        limit: int | None = None,
        game_id: str | None = None,
        confirm_full: bool = False,
        exclude_ids: Iterable[str] = (),
    ) -> list[str]:
        if mode == "reprocess":
            if not game_id:
                raise PipelineError("reprocess mode requires --game-id")
            return [game_id]
        if mode == "pilot":
            return self.select_pilot_game_ids(limit=limit or 10, exclude_ids=exclude_ids)
        if mode == "retry-failed":
            rows = self.resolver.conn.execute(
                "SELECT game_id FROM dossier_jobs WHERE status = 'failed' AND user_edited = 0 ORDER BY game_id"
            ).fetchall()
            ids = [r["game_id"] for r in rows]
            return ids[:limit] if limit else ids
        if mode == "incremental":
            rows = self.resolver.conn.execute(
                """
                SELECT game_id FROM dossier_jobs
                WHERE status IN ('pending', 'failed') AND user_edited = 0
                ORDER BY game_id
                """
            ).fetchall()
            ids = [r["game_id"] for r in rows]
            return ids[:limit] if limit else ids
        if mode == "full":
            if not confirm_full:
                raise PipelineError("full mode across the entire catalog requires explicit confirm_full=True / --confirm-full")
            rows = self.resolver.conn.execute(
                "SELECT game_id FROM dossier_jobs WHERE status NOT IN ('accepted', 'needs_review') AND user_edited = 0 ORDER BY game_id"
            ).fetchall()
            ids = [r["game_id"] for r in rows]
            return ids[:limit] if limit else ids
        raise PipelineError(f"Unsupported execution mode: {mode!r}")

    # ------------------------------------------------------------------
    # Resumable Execution Engine (Bounded Concurrency + Per-Game Checkpoints)
    # ------------------------------------------------------------------
    def run(
        self,
        mode: str,
        model: str | None = None,
        limit: int | None = None,
        concurrency: int = 2,
        game_id: str | None = None,
        confirm_full: bool = False,
        use_google_search_grounding: bool = False,
        force_reprocess: bool = False,
        exclude_ids: Iterable[str] = (),
        on_after_game: Callable[[str, int], None] | None = None,
        progress_printer: Callable[[str], None] | None = None,
    ) -> RunReport:
        """
        Execute a resumable enrichment run.
        Already-ingested (`accepted`/`needs_review`) games are skipped automatically unless
        `force_reprocess=True`, guaranteeing resume after interruption makes ZERO duplicate API calls!
        """
        if self.client is None:
            raise FatalAuthError("No GeminiDossierClient configured for generation run.")

        self.sync_inventory()
        selected_ids = self.select_game_ids_for_mode(
            mode=mode, limit=limit, game_id=game_id, confirm_full=confirm_full, exclude_ids=exclude_ids
        )
        chosen_model = self.client.select_model(model)
        run_id = f"run_{uuid.uuid4().hex[:10]}"
        now = utc_now_iso()

        with self._db_lock, self.resolver.conn:
            self.resolver.conn.execute(
                """
                INSERT INTO pipeline_runs (run_id, mode, model, prompt_revision, started_at, total_selected)
                VALUES (?, ?, ?, ?, ?, ?)
                """,
                (run_id, mode, chosen_model, PROMPT_REVISION, now, len(selected_ids)),
            )

        report = RunReport(
            run_id=run_id,
            mode=mode,
            model=chosen_model,
            total_selected=len(selected_ids),
        )
        halt_event = threading.Event()
        halt_reason_box: list[str] = []
        stats_lock = threading.Lock()

        def _emit(line: str) -> None:
            if progress_printer:
                progress_printer(line)

        _emit(
            f"=== Curator OS Dossier Pipeline [{mode}] | model={chosen_model} | "
            f"selected={len(selected_ids)} | concurrency={concurrency} | run={run_id} ==="
        )

        def _process_one(gid: str) -> None:
            if halt_event.is_set():
                return
            with self._db_lock:
                jrow = self.resolver.conn.execute(
                    """
                    SELECT r.game_id, r.work_id, r.platform_id, r.title, r.release_year, r.region,
                           j.status, j.user_edited, j.prompt_revision
                    FROM catalog_releases r
                    JOIN dossier_jobs j ON j.game_id = r.game_id
                    WHERE r.game_id = ?
                    """,
                    (gid,),
                ).fetchone()
                if not jrow:
                    return
                if jrow["user_edited"] == 1:
                    with stats_lock:
                        report.skipped_cached += 1
                    return
                if not force_reprocess and jrow["status"] in ("accepted", "needs_review"):
                    with stats_lock:
                        report.skipped_cached += 1
                        done_n = report.processed + report.skipped_cached
                    _emit(
                        f"[{done_n:04d}/{len(selected_ids):04d}] SKIP(cached:{jrow['status']}) "
                        f"{gid} ({jrow['title']} · {jrow['platform_id']})"
                    )
                    return
                wcache = self.resolver.conn.execute(
                    "SELECT shared_summary_pt FROM work_research_cache WHERE work_id = ?",
                    (jrow["work_id"],),
                ).fetchone()
                shared_summary = wcache["shared_summary_pt"] if wcache else ""
                local_neighbors = self.resolver.get_local_neighborhood(gid, limit=10)

            ev = self.evidence.get_evidence(gid)
            prompt = build_dossier_prompt(
                {
                    "title": jrow["title"],
                    "platform": jrow["platform_id"],
                    "platform_display": PLAT_DISPLAY.get(jrow["platform_id"], jrow["platform_id"]),
                    "release_year": jrow["release_year"],
                    "region": jrow["region"],
                },
                ev,
                shared_work_summary=shared_summary,
                local_neighbors=local_neighbors,
            )

            try:
                gen: GenerationResult = self.client.generate_dossier(
                    model=chosen_model,
                    prompt=prompt,
                    use_google_search_grounding=use_google_search_grounding,
                )
            except (FatalAuthError, QuotaExhaustedError, BudgetExceededError) as exc:
                halt_event.set()
                with stats_lock:
                    if not halt_reason_box:
                        halt_reason_box.append(str(exc))
                with self._db_lock, self.resolver.conn:
                    self.resolver.conn.execute(
                        "UPDATE dossier_jobs SET last_error = ?, updated_at = ? WHERE game_id = ?",
                        (str(exc), utc_now_iso(), gid),
                    )
                _emit(f"[HALT] {gid} ({jrow['title']}): {exc}")
                return
            except PipelineError as exc:
                with self._db_lock, self.resolver.conn:
                    self.resolver.conn.execute(
                        """
                        UPDATE dossier_jobs
                        SET status = 'failed', attempts = attempts + 1, last_error = ?, updated_at = ?
                        WHERE game_id = ?
                        """,
                        (str(exc), utc_now_iso(), gid),
                    )
                with stats_lock:
                    report.processed += 1
                    report.failed += 1
                    done_n = report.processed + report.skipped_cached
                _emit(f"[{done_n:04d}/{len(selected_ids):04d}] FAIL {gid} ({jrow['title']}): {exc}")
                return

            ing = self.ingest_raw_output(
                game_id=gid,
                raw_model_output=gen.parsed_json,
                run_id=run_id,
                model=gen.model,
                prompt_revision=PROMPT_REVISION,
                usage={
                    "tokens_in": gen.tokens_in,
                    "tokens_out": gen.tokens_out,
                    "cached_tokens": gen.cached_tokens,
                },
                cost_usd=gen.cost_usd,
                latency_ms=gen.latency_ms,
                grounding_sources=gen.grounding_sources,
            )
            with stats_lock:
                report.processed += 1
                report.api_calls += 1
                report.tokens_in += gen.tokens_in
                report.tokens_out += gen.tokens_out
                report.cached_tokens += gen.cached_tokens
                report.cost_usd = round(report.cost_usd + gen.cost_usd, 6)
                if ing["status"] == "accepted":
                    report.accepted += 1
                elif ing["status"] == "needs_review":
                    report.needs_review += 1
                else:
                    report.failed += 1
                proc_count = report.processed
                done_n = report.processed + report.skipped_cached
                cum_cost = report.cost_usd
            icon = "OK" if ing["status"] == "accepted" else ("REVIEW" if ing["status"] == "needs_review" else "FAIL")
            _emit(
                f"[{done_n:04d}/{len(selected_ids):04d}] {icon:6s} {gid} | {jrow['title']} ({jrow['platform_id']}) | "
                f"rel={ing['resolved_related']}/{ing['resolved_related'] + ing['unresolved_related']} | "
                f"repairs={ing['repairs_count']} quar_scores={ing['quarantined_scores']} | "
                f"tok={gen.tokens_in}+{gen.tokens_out} | ${gen.cost_usd:.4f} (tot ${cum_cost:.4f}) | {gen.latency_ms/1000:.1f}s"
            )
            if on_after_game:
                on_after_game(gid, proc_count)

        # Use sequential loop when concurrency==1 (simplest deterministic interrupt behavior)
        workers = max(1, int(concurrency))
        if workers == 1:
            for gid in selected_ids:
                if halt_event.is_set():
                    break
                _process_one(gid)
        else:
            with concurrent.futures.ThreadPoolExecutor(max_workers=workers) as ex:
                futs = [ex.submit(_process_one, gid) for gid in selected_ids]
                for fut in concurrent.futures.as_completed(futs):
                    fut.result()

        if halt_reason_box:
            report.halted_reason = halt_reason_box[0]

        usable = report.accepted + report.needs_review
        if report.accepted > 0:
            report.cost_per_accepted_usd = round(report.cost_usd / report.accepted, 6)
        elif usable > 0:
            report.cost_per_accepted_usd = round(report.cost_usd / usable, 6)
        if report.processed > 0 and report.cost_usd > 0:
            total_cat = self.resolver.conn.execute("SELECT COUNT(*) FROM catalog_releases").fetchone()[0]
            report.projected_full_catalog_usd = round((report.cost_usd / report.processed) * total_cat, 2)

        with self._db_lock, self.resolver.conn:
            self.resolver.conn.execute(
                """
                UPDATE pipeline_runs
                SET finished_at = ?, halted_reason = ?, processed = ?, accepted = ?,
                    needs_review = ?, failed = ?, tokens_in = ?, tokens_out = ?, cost_usd = ?
                WHERE run_id = ?
                """,
                (
                    utc_now_iso(), report.halted_reason, report.processed, report.accepted,
                    report.needs_review, report.failed, report.tokens_in, report.tokens_out,
                    report.cost_usd, run_id,
                ),
            )
        return report

    def ingest_batch_result(
        self,
        batch_result: dict[str, Any],
        model: str,
        run_id: str = "batch-run",
    ) -> RunReport:
        """Ingest a Gemini Batch API response isolating partial failures cleanly."""
        if self.client is None:
            raise FatalAuthError("No GeminiDossierClient configured.")
        succeeded, failed = self.client.parse_batch_responses(batch_result, model=model)
        rep = RunReport(
            run_id=run_id,
            mode="batch-ingest",
            model=model,
            total_selected=len(succeeded) + len(failed),
        )
        for gid, gen in succeeded.items():
            ing = self.ingest_raw_output(
                game_id=gid,
                raw_model_output=gen.parsed_json,
                run_id=run_id,
                model=gen.model,
                usage={"tokens_in": gen.tokens_in, "tokens_out": gen.tokens_out, "cached_tokens": gen.cached_tokens},
                cost_usd=gen.cost_usd,
            )
            rep.processed += 1
            rep.tokens_in += gen.tokens_in
            rep.tokens_out += gen.tokens_out
            rep.cost_usd = round(rep.cost_usd + gen.cost_usd, 6)
            if ing["status"] == "accepted":
                rep.accepted += 1
            elif ing["status"] == "needs_review":
                rep.needs_review += 1
            else:
                rep.failed += 1
        for gid, err_msg in failed.items():
            with self._db_lock, self.resolver.conn:
                self.resolver.conn.execute(
                    """
                    UPDATE dossier_jobs
                    SET status = 'failed', attempts = attempts + 1, last_error = ?, updated_at = ?
                    WHERE game_id = ?
                    """,
                    (err_msg, utc_now_iso(), gid),
                )
            rep.processed += 1
            rep.failed += 1
        return rep

    def get_status_summary(self) -> dict[str, Any]:
        counts = {
            r["status"]: r["cnt"]
            for r in self.resolver.conn.execute(
                "SELECT status, COUNT(*) AS cnt FROM dossier_jobs GROUP BY status"
            ).fetchall()
        }
        totals = self.resolver.conn.execute(
            """
            SELECT COALESCE(SUM(tokens_in), 0), COALESCE(SUM(tokens_out), 0),
                   COALESCE(SUM(cost_usd), 0.0), COALESCE(SUM(attempts), 0)
            FROM dossier_jobs
            """
        ).fetchone()
        return {
            "jobs_by_status": counts,
            "total_tokens_in": totals[0],
            "total_tokens_out": totals[1],
            "total_cost_usd": round(float(totals[2]), 6),
            "total_attempts": totals[3],
            "inventory": self.resolver.get_inventory_summary(),
        }
