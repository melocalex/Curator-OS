"""
Studio, Publisher, Console & Creator Entity Harvester for Curator OS.

Harvests ONCE per unique canonical entity (instead of 6,120× per game!) using:
  1. Wikidata (`wbsearchentities` + `wbgetentities`) for canonical QIDs, founding/birth
     dates (`P571`/`P569`), dissolution (`P576`), country (`P17`), parent company (`P749`),
     logo filename (`P154`), portrait/image filename (`P18`), and EN/PT descriptions & Wikipedia links.
  2. Wikimedia Commons (`prop=imageinfo&iiprop=url|extmetadata`) for real, direct
     image URLs + exact license shortname (`CC BY-SA`, `Public Domain`, etc.) + author attribution.

NEVER fabricates image URLs and NEVER strips licensing/attribution metadata.
"""
from __future__ import annotations

import json
import re
import sqlite3
import urllib.parse
import urllib.request
from pathlib import Path
from typing import Any

from .identity import normalize_title, utc_now_iso

HEADERS = {"User-Agent": "CuratorOS-EntityHarvester/1.0 (https://github.com/melocalex/Curator-OS)"}


def _get_json(url: str, timeout: float = 15.0) -> dict[str, Any]:
    req = urllib.request.Request(url, headers=HEADERS)
    with urllib.request.urlopen(req, timeout=timeout) as resp:
        return json.loads(resp.read().decode("utf-8", errors="replace"))


def _clean_html(text: str) -> str:
    return re.sub(r"<[^>]+>", "", text or "").strip()


def fetch_commons_image_info(filename: str) -> dict[str, Any] | None:
    """Resolve a Wikidata P154/P18 Commons filename to real URL + license + attribution."""
    if not filename:
        return None
    title = filename if filename.startswith("File:") else f"File:{filename}"
    url = (
        "https://commons.wikimedia.org/w/api.php?action=query"
        f"&titles={urllib.parse.quote(title)}&prop=imageinfo"
        "&iiprop=url|mime|size|extmetadata&iiurlwidth=320&format=json"
    )
    try:
        data = _get_json(url)
    except Exception:
        return None
    pages = (data.get("query") or {}).get("pages") or {}
    for p in pages.values():
        if not isinstance(p, dict) or p.get("missing") is not None:
            continue
        iinfo = (p.get("imageinfo") or [None])[0]
        if not isinstance(iinfo, dict) or not iinfo.get("url"):
            continue
        meta = iinfo.get("extmetadata") or {}
        lic = _clean_html((meta.get("LicenseShortName") or {}).get("value", ""))
        artist = _clean_html((meta.get("Artist") or {}).get("value", ""))
        credit = _clean_html((meta.get("Credit") or {}).get("value", ""))
        return {
            "commons_file": title,
            "url": iinfo.get("url"),
            "thumb_url": iinfo.get("thumburl") or iinfo.get("url"),
            "mime": iinfo.get("mime", ""),
            "width": iinfo.get("width"),
            "height": iinfo.get("height"),
            "license": lic or "Unknown — verify before redistribution",
            "artist": artist[:180],
            "credit": credit[:180],
        }
    return None


def lookup_wikidata_entity(name: str, entity_kind: str = "studio") -> dict[str, Any] | None:
    """
    Search Wikidata for a video-game studio/publisher (`studio`) or creator (`creator`)
    and return verified metadata + Wikimedia Commons logo (`P154`) or portrait (`P18`).
    """
    if not name or len(name.strip()) < 2:
        return None
    q_enc = urllib.parse.quote(name.strip())
    search_url = (
        "https://www.wikidata.org/w/api.php?action=wbsearchentities"
        f"&search={q_enc}&language=en&limit=6&format=json"
    )
    try:
        sdata = _get_json(search_url)
    except Exception:
        return None
    hits = sdata.get("search") or []
    if not hits:
        return None

    kw = (
        ("video game", "software", "electronics", "entertainment", "publisher", "developer", "toy", "company", "corporation", "studio")
        if entity_kind == "studio"
        else ("video game", "composer", "programmer", "designer", "director", "producer", "artist", "musician", "developer")
    )
    picked_qid = ""
    for h in hits:
        desc = (h.get("description") or "").lower()
        if any(k in desc for k in kw):
            picked_qid = h.get("id", "")
            break
    if not picked_qid:
        picked_qid = hits[0].get("id", "")
    if not picked_qid:
        return None

    ent_url = (
        "https://www.wikidata.org/w/api.php?action=wbgetentities"
        f"&ids={urllib.parse.quote(picked_qid)}&props=labels|descriptions|claims|sitelinks&languages=en|pt&format=json"
    )
    try:
        edata = _get_json(ent_url)
    except Exception:
        return None
    ent = (edata.get("entities") or {}).get(picked_qid)
    if not isinstance(ent, dict):
        return None

    claims = ent.get("claims") or {}

    def _first_time(prop: str) -> str | None:
        for c in claims.get(prop) or []:
            tv = (((c.get("mainsnak") or {}).get("datavalue") or {}).get("value") or {}).get("time")
            if isinstance(tv, str) and len(tv) >= 11:
                return tv[1:11].replace("-00", "")
        return None

    def _first_str(prop: str) -> str | None:
        for c in claims.get(prop) or []:
            v = ((c.get("mainsnak") or {}).get("datavalue") or {}).get("value")
            if isinstance(v, str) and v.strip():
                return v.strip()
        return None

    logo_file = _first_str("P154")
    image_file = _first_str("P18")
    logo_info = fetch_commons_image_info(logo_file) if logo_file else None
    image_info = fetch_commons_image_info(image_file) if image_file else None

    sitelinks = ent.get("sitelinks") or {}
    en_wiki = (sitelinks.get("enwiki") or {}).get("title")
    pt_wiki = (sitelinks.get("ptwiki") or {}).get("title")

    return {
        "name": name.strip(),
        "normalized_name": normalize_title(name),
        "entity_kind": entity_kind,
        "wikidata_qid": picked_qid,
        "wikidata_url": f"https://www.wikidata.org/wiki/{picked_qid}",
        "label_en": ((ent.get("labels") or {}).get("en") or {}).get("value") or name.strip(),
        "label_pt": ((ent.get("labels") or {}).get("pt") or {}).get("value") or name.strip(),
        "description_en": ((ent.get("descriptions") or {}).get("en") or {}).get("value") or "",
        "description_pt": ((ent.get("descriptions") or {}).get("pt") or {}).get("value") or "",
        "founded_or_born": _first_time("P571") or _first_time("P569"),
        "dissolved_or_died": _first_time("P576") or _first_time("P570"),
        "enwiki_url": f"https://en.wikipedia.org/wiki/{en_wiki.replace(' ', '_')}" if en_wiki else None,
        "ptwiki_url": f"https://pt.wikipedia.org/wiki/{pt_wiki.replace(' ', '_')}" if pt_wiki else None,
        "logo_media": logo_info,
        "portrait_media": image_info,
        "harvested_at": utc_now_iso(),
    }


class EntityHarvester:
    """SQLite-cached Studio & Creator Entity Harvester linking entities to local `game_id`s."""

    def __init__(self, db_path: str | Path) -> None:
        self.db_path = Path(db_path)
        self.conn = sqlite3.connect(str(self.db_path), check_same_thread=False)
        self.conn.row_factory = sqlite3.Row
        self._init_schema()

    def close(self) -> None:
        self.conn.close()

    def __enter__(self) -> "EntityHarvester":
        return self

    def __exit__(self, exc_type: Any, exc: Any, tb: Any) -> None:
        self.close()

    def _init_schema(self) -> None:
        with self.conn:
            self.conn.executescript(
                """
                CREATE TABLE IF NOT EXISTS canonical_entities (
                    entity_id TEXT PRIMARY KEY,
                    entity_kind TEXT NOT NULL, -- 'studio' | 'creator'
                    name TEXT NOT NULL,
                    normalized_name TEXT NOT NULL,
                    wikidata_qid TEXT,
                    metadata_json TEXT NOT NULL,
                    updated_at TEXT NOT NULL
                );
                CREATE INDEX IF NOT EXISTS idx_entities_norm ON canonical_entities(entity_kind, normalized_name);

                CREATE TABLE IF NOT EXISTS game_entity_links (
                    game_id TEXT NOT NULL,
                    entity_id TEXT NOT NULL,
                    role TEXT NOT NULL,
                    source TEXT NOT NULL,
                    PRIMARY KEY (game_id, entity_id, role)
                );
                """
            )

    def harvest_top_studios_from_catalog(
        self,
        limit: int = 30,
        progress_printer: Any = None,
    ) -> dict[str, Any]:
        """Extract most-frequent studios/publishers from `catalog_releases` and enrich via Wikidata/Commons."""
        rows = self.conn.execute(
            """
            SELECT dev AS studio, COUNT(*) AS cnt FROM catalog_releases
            WHERE dev IS NOT NULL AND TRIM(dev) != ''
            GROUP BY dev
            ORDER BY cnt DESC
            LIMIT ?
            """,
            (limit,),
        ).fetchall()

        harvested = 0
        with_logos = 0
        cached_hits = 0
        results: list[dict[str, Any]] = []

        for idx, r in enumerate(rows, 1):
            raw_name = str(r["studio"]).split("/")[0].split(",")[0].strip()
            norm = normalize_title(raw_name)
            if not norm:
                continue
            eid = f"studio:{norm.replace(' ', '_')}"
            existing = self.conn.execute(
                "SELECT metadata_json FROM canonical_entities WHERE entity_id = ?", (eid,)
            ).fetchone()
            if existing:
                meta = json.loads(existing["metadata_json"])
                cached_hits += 1
            else:
                meta = lookup_wikidata_entity(raw_name, entity_kind="studio") or {
                    "name": raw_name,
                    "normalized_name": norm,
                    "entity_kind": "studio",
                    "wikidata_qid": None,
                    "logo_media": None,
                    "portrait_media": None,
                }
                with self.conn:
                    self.conn.execute(
                        """
                        INSERT OR REPLACE INTO canonical_entities
                          (entity_id, entity_kind, name, normalized_name, wikidata_qid, metadata_json, updated_at)
                        VALUES (?, 'studio', ?, ?, ?, ?, ?)
                        """,
                        (eid, raw_name, norm, meta.get("wikidata_qid"), json.dumps(meta, ensure_ascii=False), utc_now_iso()),
                    )
                harvested += 1

            # Link all local games by this studio
            gids = [
                g["game_id"]
                for g in self.conn.execute(
                    "SELECT game_id FROM catalog_releases WHERE dev = ?", (r["studio"],)
                ).fetchall()
            ]
            with self.conn:
                for gid in gids:
                    self.conn.execute(
                        "INSERT OR IGNORE INTO game_entity_links(game_id, entity_id, role, source) VALUES (?, ?, 'developer', 'catalog')",
                        (gid, eid),
                    )

            has_logo = bool(meta.get("logo_media"))
            if has_logo:
                with_logos += 1
            meta_summary = {
                "entity_id": eid,
                "name": raw_name,
                "games_in_library": len(gids),
                "wikidata_qid": meta.get("wikidata_qid"),
                "founded": meta.get("founded_or_born"),
                "logo_url": (meta.get("logo_media") or {}).get("thumb_url"),
                "logo_license": (meta.get("logo_media") or {}).get("license"),
            }
            results.append(meta_summary)
            if progress_printer:
                logo_tag = f"LOGO({meta_summary['logo_license']})" if has_logo else "no-logo"
                progress_printer(
                    f"[{idx:03d}/{len(rows):03d}] {raw_name:24s} | games={len(gids):3d} | "
                    f"qid={str(meta.get('wikidata_qid') or '-'):10s} | {logo_tag}"
                )

        return {
            "total_processed": len(results),
            "newly_harvested": harvested,
            "cached_hits": cached_hits,
            "with_wikimedia_logo": with_logos,
            "entities": results,
        }

    def harvest_from_dossiers(
        self,
        dossiers_dir: str | Path,
        top_studios: int = 150,
        top_creators: int = 150,
        export_dir: str | Path | None = None,
        progress_printer: Any = None,
    ) -> dict[str, Any]:
        """
        Scan all generated v2.1 dossiers, normalize & deduplicate studios/creators,
        link every local `game_id` in `game_entity_links`, and harvest Wikidata +
        Wikimedia Commons metadata (logos P154, portraits P18, licenses, founding/birth
        dates, EN/PT descriptions) for the Top N studios and Top N creators. 100% FREE.
        """
        import time as _time
        from collections import Counter, defaultdict

        ddir = Path(dossiers_dir)
        studio_games: dict[str, set[str]] = defaultdict(set)
        studio_display: dict[str, Counter[str]] = defaultdict(Counter)
        creator_games: dict[str, set[str]] = defaultdict(set)
        creator_display: dict[str, Counter[str]] = defaultdict(Counter)
        creator_roles: dict[str, Counter[str]] = defaultdict(Counter)

        for p in sorted(ddir.glob("*.json")):
            gid = p.stem
            try:
                d = json.loads(p.read_text("utf-8"))
            except Exception:
                continue
            ent = d.get("entities") or {}
            for s in (ent.get("studios") or []):
                nm = (s.get("name") or "").strip() if isinstance(s, dict) else ""
                norm = normalize_title(nm)
                if norm and len(norm) >= 2:
                    studio_games[norm].add(gid)
                    studio_display[norm][nm] += 1
            for c in (ent.get("creators") or []):
                nm = (c.get("name") or "").strip() if isinstance(c, dict) else ""
                rl = (c.get("role") or "creator").strip().lower() if isinstance(c, dict) else "creator"
                norm = normalize_title(nm)
                if norm and len(norm) >= 3 and " " in norm:
                    creator_games[norm].add(gid)
                    creator_display[norm][nm] += 1
                    creator_roles[norm][rl] += 1

        ranked_studios = sorted(studio_games.items(), key=lambda kv: len(kv[1]), reverse=True)[:top_studios]
        ranked_creators = sorted(creator_games.items(), key=lambda kv: len(kv[1]), reverse=True)[:top_creators]

        def _harvest_group(
            kind: str,
            ranked: list[tuple[str, set[str]]],
            display_map: dict[str, Counter[str]],
            roles_map: dict[str, Counter[str]] | None = None,
        ) -> list[dict[str, Any]]:
            out_list: list[dict[str, Any]] = []
            for idx, (norm, gids) in enumerate(ranked, 1):
                disp = display_map[norm].most_common(1)[0][0]
                eid = f"{kind}:{norm.replace(' ', '_')}"
                existing = self.conn.execute(
                    "SELECT metadata_json FROM canonical_entities WHERE entity_id = ?", (eid,)
                ).fetchone()
                if existing:
                    meta = json.loads(existing["metadata_json"])
                else:
                    meta = lookup_wikidata_entity(disp, entity_kind=kind) or {
                        "name": disp,
                        "normalized_name": norm,
                        "entity_kind": kind,
                        "wikidata_qid": None,
                        "logo_media": None,
                        "portrait_media": None,
                    }
                    with self.conn:
                        self.conn.execute(
                            """
                            INSERT OR REPLACE INTO canonical_entities
                              (entity_id, entity_kind, name, normalized_name, wikidata_qid, metadata_json, updated_at)
                            VALUES (?, ?, ?, ?, ?, ?, ?)
                            """,
                            (eid, kind, disp, norm, meta.get("wikidata_qid"), json.dumps(meta, ensure_ascii=False), utc_now_iso()),
                        )
                    _time.sleep(0.12)

                primary_role = roles_map[norm].most_common(1)[0][0] if roles_map and roles_map[norm] else "studio"
                with self.conn:
                    for gid in gids:
                        self.conn.execute(
                            "INSERT OR IGNORE INTO game_entity_links(game_id, entity_id, role, source) VALUES (?, ?, ?, 'dossiers_v21')",
                            (gid, eid, primary_role),
                        )

                media_obj = meta.get("logo_media") if kind == "studio" else meta.get("portrait_media")
                rec = {
                    "entity_id": eid,
                    "kind": kind,
                    "name": disp,
                    "primary_role": primary_role,
                    "games_count": len(gids),
                    "game_ids": sorted(gids),
                    "wikidata_qid": meta.get("wikidata_qid"),
                    "founded_or_born": meta.get("founded_or_born"),
                    "dissolved_or_died": meta.get("dissolved_or_died"),
                    "description_en": meta.get("description_en", ""),
                    "description_pt": meta.get("description_pt", ""),
                    "enwiki_url": meta.get("enwiki_url"),
                    "ptwiki_url": meta.get("ptwiki_url"),
                    "media": media_obj,
                }
                out_list.append(rec)
                if progress_printer:
                    mtag = f"MEDIA({media_obj.get('license')})" if media_obj else "no-media"
                    progress_printer(
                        f"[{kind.upper():7s} {idx:03d}/{len(ranked):03d}] {disp:28s} | games={len(gids):3d} | "
                        f"qid={str(meta.get('wikidata_qid') or '-'):10s} | {mtag}"
                    )
            return out_list

        studios_out = _harvest_group("studio", ranked_studios, studio_display)
        creators_out = _harvest_group("creator", ranked_creators, creator_display, creator_roles)

        if export_dir:
            edir = Path(export_dir)
            edir.mkdir(parents=True, exist_ok=True)
            (edir / "entities_studios.json").write_text(json.dumps(studios_out, ensure_ascii=False, indent=2), encoding="utf-8")
            (edir / "entities_creators.json").write_text(json.dumps(creators_out, ensure_ascii=False, indent=2), encoding="utf-8")

        return {
            "studios_total": len(studios_out),
            "studios_with_logo": sum(1 for x in studios_out if x.get("media")),
            "creators_total": len(creators_out),
            "creators_with_portrait": sum(1 for x in creators_out if x.get("media")),
        }


if __name__ == "__main__":
    import argparse as _ap
    _repo = Path(__file__).resolve().parents[2]
    _p = _ap.ArgumentParser(prog="python3 -m tools.dossier_pipeline.entities")
    _p.add_argument("--db-path", default=str(_repo / "cache" / "dossier_pipeline_prod" / "entities.sqlite3"))
    _p.add_argument("--dossiers-dir", default=str(_repo / "cache" / "dossier_pipeline_prod" / "dossiers_v1"))
    _p.add_argument("--export-dir", default=str(_repo / "cache" / "dossier_pipeline_prod"))
    _p.add_argument("--top-studios", type=int, default=150)
    _p.add_argument("--top-creators", type=int, default=150)
    _args = _p.parse_args()
    with EntityHarvester(_args.db_path) as _eh:
        _res = _eh.harvest_from_dossiers(
            _args.dossiers_dir,
            top_studios=_args.top_studios,
            top_creators=_args.top_creators,
            export_dir=_args.export_dir,
            progress_printer=lambda s: print(s, flush=True),
        )
    print("\n=== ENTITY HARVEST COMPLETE ===", flush=True)
    print(json.dumps(_res, ensure_ascii=False, indent=2), flush=True)
