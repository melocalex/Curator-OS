"""
Curator OS v6 Unified Knowledge & Pack Compiler (`tools/build_v6_packs.py`)

Transforms our 6,115 bilingual Anthropic v2.1 dossiers, 14,404 resolved local relations,
6,300+ harvested X community posts, and 300 Wikidata/Wikimedia Studios & Creators into
fast, offline, low-memory Curator OS v6 assets:

  1. Backs up `curator-data/` JSONs safely before merging.
  2. Downloads & pre-bakes official Public Domain Studio Logos & CC Creator Portraits
     to native 72x72 RGB565 (`R565` magic) sprites (`r565_entities/*.r565`) with full
     licensing & attribution manifest (`entity_art_attribution.json`).
  3. Merges all 6,115 v2.1 dossiers into `curator-data/deep_dossiers.json` (protecting
     100% of human-curated prose while additively enriching audio/world/brazil/versions/
     anecdotes!), `curator-data/verified_opinions.json` (adding real X community voices),
     `curator-data/relations.json` (filtered 14,404 local edges + Brazil TecToy links),
     `curator-data/secrets_legends.json`, and 3 new v6 `curator_journeys.json` tracks.
  4. Compiles compact binary CSP1 packs for `640x480` R36HD MIPS32 & macOS Studio:
       - `v6_entities.bin` (CSP1 kind=4): Top Studios & Creators + O(1) game<->entity links
       - `v6_voices.bin`   (CSP1 kind=5): 4-tab "Voz do Sofá & Bastidores" (Golden Nuggets,
         Humor & Hot Takes, Memórias do Brasil, Bastidores & Causos Malucos)
  5. Syncs all compiled packs & entity RGB565 sprites to both `curator-data/` and SD mirror.
"""
from __future__ import annotations

import csv
import io
import json
import math
import os
import re
import shutil
import sqlite3
import struct
import urllib.request
import zlib
from collections import Counter, defaultdict
from pathlib import Path
from typing import Any

import sys
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from pipeline.curator_store_v3 import norm_ascii, run_r565_baker
from studio.env_config import atomic_write_bytes, atomic_write_text, compute_catalog_gen, safe_write_json_guarded

REPO = Path(__file__).resolve().parents[1]
DATA = REPO / "curator-data"
SD_CURATOR = Path("/tmp/r36hd_sd/frogui/curator")
SD_CLEAN_CURATOR = Path(os.environ.get("CURATOR_SD_ROOT", str(Path(__file__).resolve().parent.parent.parent / "r36s-gb350-backup" / "clean-games"))) / "frogui/curator"
PROD_DIR = REPO / "cache" / "dossier_pipeline_prod"
DOSSIERS_DIR = PROD_DIR / "dossiers_v1"
PROD_DB = PROD_DIR / "dossier_pipeline.sqlite3"
X_DB = REPO / "cache" / "x_harvester" / "x_production_2200.sqlite3"

# 10-Game Vertical Slice spotlight IDs (guaranteed top placement & complete cross-links)
VERTICAL_SLICE_IDS = [
    "SMS_monica_no_castelo_do_dragao",
    "SMS_chapolim_x_dracula_um_duelo_assustador",
    "sega_streets_of_rage_2",
    "snes_aladdin",
    "sega_aladdin",
    "sega_alien_soldier",
    "snes_chrono_trigger",
    "snes_top_gear",
    "snes_earthbound",
    "sega_arcus_odyssey",
    "nes_metal_storm",
]

# Extra iconic studios/creators guaranteed in v6_entities.bin even if ROM count < top-50
MUST_INCLUDE_STUDIOS = [
    "TecToy", "Sega", "Nintendo", "Capcom", "Konami", "Treasure", "Rare", "Square",
    "Hudson Soft", "Kemco", "Irem", "SNK", "Namco", "Taito", "Sunsoft", "Virgin Interactive",
    "Electronic Arts", "Westone", "Quintet", "HAL Laboratory", "Intelligent Systems",
    "Game Freak", "Wolf Team", "Natsume", "Technōs Japan", "Data East",
]
MUST_INCLUDE_CREATORS = [
    "Shigeru Miyamoto", "Yuzo Koshiro", "Shinji Mikami", "David Wise", "David Perry",
    "Yu Suzuki", "Keiji Inafune", "Koji Kondo", "Yuji Naka", "Gunpei Yokoi",
    "Nobuo Uematsu", "Tim Stamper", "Takashi Tezuka", "Tōru Iwatani",
    "Hideyuki Suganami", "Yasunori Mitsuda", "Shigesato Itoi", "Yoshio Sakamoto",
    "Tokuro Fujiwara", "Masahiro Sakurai", "Hironobu Sakaguchi", "Yuji Horii",
    "Barry Leitch", "Naoki Kodaka", "Ryuichi Nishizawa",
]

HEADERS = {"User-Agent": "CuratorOS-V6PackBuilder/1.0 (https://github.com/melocalex/Curator-OS)"}


class StrPool:
    def __init__(self) -> None:
        self.buf = bytearray(b"\x00")
        self.map: dict[str, int] = {"": 0}

    def add(self, s: str | None) -> int:
        s = (s or "").strip()
        if not s:
            return 0
        if s in self.map:
            return self.map[s]
        off = len(self.buf)
        self.buf.extend(s.encode("utf-8"))
        self.buf.append(0)
        self.map[s] = off
        return off


def build_csp1_pack(pack_kind: int, flags: int, entry_count: int, sub_count: int, body: bytes, strs: bytes) -> bytes:
    crc = zlib.crc32(body + strs) & 0xFFFFFFFF
    hdr = struct.pack(
        "<4sHHIIIII",
        b"CSP1", 1, pack_kind, flags, entry_count, sub_count, len(strs), crc
    )
    assert len(hdr) == 28
    return hdr + body + strs


def download_entity_src(url: str, src_cache: Path) -> Path | None:
    if src_cache.is_file() and src_cache.stat().st_size > 200:
        return src_cache
    if not url or url.lower().endswith(".svg"):
        return None
    try:
        req = urllib.request.Request(url, headers=HEADERS)
        with urllib.request.urlopen(req, timeout=10) as resp:
            raw = resp.read()
        if len(raw) < 200:
            return None
        src_cache.parent.mkdir(parents=True, exist_ok=True)
        src_cache.write_bytes(raw)
        return src_cache
    except Exception:
        return None


def _clean_role(s: str | None) -> str:
    if not s:
        return "creator"
    s = re.sub(r"\s*\([^)]*\)", "", str(s)).strip()
    s = re.split(r"[/,;]", s)[0].strip().lower()
    return s or "creator"


def _trim_words(s: str, limit: int) -> str:
    s = _clean(s)
    if len(s) <= limit:
        return s
    cut = s[: limit - 1].rsplit(" ", 1)[0].rstrip(" ,;:-#")
    return (cut if len(cut) >= limit // 2 else s[: limit - 1]) + "…"


_CJK_RE = re.compile(r"[\u3040-\u30ff\u3400-\u9fff\uac00-\ud7af]+")
_EMOJI_RE = re.compile(r"[\U0001F300-\U0001FAFF\u2600-\u27BF\uFE0F\u200D]")


def _clean(s: str | None) -> str:
    if not s:
        return ""
    s = str(s)
    # Remove CJK terms (including surrounding empty parentheses like "mappo (マッポ)") and emojis
    s = _CJK_RE.sub("", s)
    s = _EMOJI_RE.sub("", s)
    s = re.sub(r"\(\s*[,;/\-–—]*\s*\)", "", s)
    s = re.sub(r"\s+", " ", s).strip()
    return s


def _join(parts: list[str]) -> str:
    out = []
    for p in parts:
        c = _clean(p)
        if c and c not in out:
            out.append(c)
    return "\n\n".join(out)


def _norm_key(s: str) -> str:
    return re.sub(r"[^a-z0-9]+", " ", (s or "").lower()).strip()


def main() -> int:
    force = "--force" in sys.argv
    if not force:
        missing = [str(p) for p in (PROD_DB, X_DB) if not p.is_file()]
        if missing:
            print(
                f"ERROR: Missing required local cache DB(s): {', '.join(missing)}. "
                "Refusing to overwrite versioned curator-data/*.json with empty data. "
                "Restore cache/ or pass --force.",
                file=sys.stderr,
            )
            return 2

    # 1. Backup existing curator-data JSONs once before v6 merge
    bk = REPO / "backups" / "curator_data_pre_v6"
    if not bk.exists():
        bk.mkdir(parents=True, exist_ok=True)
        for fn in ("deep_dossiers.json", "verified_opinions.json", "secrets_legends.json", "curator_journeys.json"):
            src = DATA / fn
            if src.is_file():
                shutil.copy2(src, bk / fn)
        print(f"Backed up pre-v6 curator-data JSONs to {bk}", flush=True)

    # Load catalog order (EXACT same A-Z sort key as curator_store_v3.py!)
    cat_rows = list(csv.DictReader((DATA / "catalog.tsv").open(encoding="utf-8", errors="ignore"), delimiter="\t"))
    cat_rows.sort(key=lambda r: (
        norm_ascii((r.get("sort_title") or r.get("title") or r.get("id") or "").strip()).lower(),
        (r.get("title") or "").strip().lower(),
    ))
    id_to_idx: dict[str, int] = {}
    cat_by_id: dict[str, dict[str, str]] = {}
    for r in cat_rows:
        gid = (r.get("id") or "").strip()
        if gid and gid not in id_to_idx:
            id_to_idx[gid] = len(id_to_idx)
            cat_by_id[gid] = r
    n_games = len(id_to_idx)
    print(f"Loaded & globally A-Z sorted catalog: {n_games} games", flush=True)

    # Load existing curated data (Layer 1 protection!)
    existing_dd = json.loads((DATA / "deep_dossiers.json").read_text("utf-8")) if (DATA / "deep_dossiers.json").is_file() else {}
    existing_ops = json.loads((DATA / "verified_opinions.json").read_text("utf-8")) if (DATA / "verified_opinions.json").is_file() else {}
    existing_sec = json.loads((DATA / "secrets_legends.json").read_text("utf-8")) if (DATA / "secrets_legends.json").is_file() else []
    existing_jrn = json.loads((DATA / "curator_journeys.json").read_text("utf-8")) if (DATA / "curator_journeys.json").is_file() else []

    # Load X posts + bilingual PT-BR/EN Haiku translations indexed by game_id
    x_by_game: dict[str, list[dict[str, Any]]] = defaultdict(list)
    x_all_posts: list[dict[str, Any]] = []
    x_trans: dict[str, tuple[int, str, str]] = {}
    if X_DB.is_file():
        xc = sqlite3.connect(str(X_DB))
        xc.row_factory = sqlite3.Row
        has_tr = xc.execute("SELECT name FROM sqlite_master WHERE type='table' AND name='x_post_translations'").fetchone()
        if has_tr:
            for tr in xc.execute("SELECT tweet_id, is_game_related, text_pt, text_en FROM x_post_translations").fetchall():
                x_trans[tr["tweet_id"]] = (int(tr["is_game_related"]), tr["text_pt"], tr["text_en"])
        for r in xc.execute(
            """
            SELECT p.tweet_id, p.game_id, j.title, j.platform, p.lang, p.text,
                   p.like_count, p.retweet_count, p.reply_count, p.category,
                   p.quality_score, p.permalink, p.created_at
            FROM x_posts p JOIN x_jobs j ON j.game_id = p.game_id
            ORDER BY (p.like_count * 2 + p.retweet_count * 3 + p.quality_score) DESC
            """
        ).fetchall():
            d = dict(r)
            if d["game_id"] not in id_to_idx:
                continue
            tr_row = x_trans.get(d["tweet_id"])
            if tr_row is not None:
                is_ok, tpt, ten = tr_row
                if not is_ok or len(tpt) < 15 or len(ten) < 15:
                    continue
                d["text_pt"] = tpt
                d["text_en"] = ten
                d["translated"] = True
            else:
                # Never leak raw untranslated CJK/non-Latin scripts to the handheld font
                if (d.get("lang") or "").lower() not in ("en", "pt"):
                    continue
                clean_raw = re.sub(r"https?://\S+", "", d["text"] or "").replace("\n", " ").strip()
                clean_raw = "".join(ch if (32 <= ord(ch) <= 126 or 0x00A0 <= ord(ch) <= 0x00FF) else " " for ch in clean_raw)
                clean_raw = re.sub(r"\s+", " ", clean_raw).strip()
                if len(clean_raw) < 25:
                    continue
                d["text_pt"] = clean_raw[:260]
                d["text_en"] = clean_raw[:260]
                d["translated"] = False
            x_by_game[d["game_id"]].append(d)
            x_all_posts.append(d)
        xc.close()
    print(f"Loaded X posts: {len(x_all_posts)} across {len(x_by_game)} games (translations loaded: {len(x_trans)})", flush=True)

    # 2. Merge all 6,115 v2.1 Anthropic dossiers -> deep_dossiers + opinions + secrets + anecdotes + clues
    merged_dd: dict[str, dict[str, Any]] = dict(existing_dd)
    merged_ops: dict[str, list[dict[str, Any]]] = {k: list(v) for k, v in existing_ops.items()}
    sec_seen = {(s.get("game_id"), s.get("text_en", "")[:60]) for s in existing_sec if isinstance(s, dict)}
    merged_sec: list[dict[str, Any]] = list(existing_sec)

    v6_anecdotes_pool: list[dict[str, Any]] = []
    v6_clues_by_gid: dict[str, dict[str, list[str]]] = {}
    studio_games_map: dict[str, set[int]] = defaultdict(set)
    studio_disp_map: dict[str, Counter[str]] = defaultdict(Counter)
    creator_games_map: dict[str, set[int]] = defaultdict(set)
    creator_disp_map: dict[str, Counter[str]] = defaultdict(Counter)
    creator_role_map: dict[str, Counter[str]] = defaultdict(Counter)

    # Load dossier approval statuses from PROD_DB so failed/unapproved dossiers are NEVER published blindly!
    include_needs_review = "--include-needs-review" in sys.argv
    allowed_statuses = {"accepted", "needs_review"} if include_needs_review else {"accepted"}
    dossier_status_by_gid: dict[str, str] = {}
    if PROD_DB.is_file():
        _pc_st = sqlite3.connect(str(PROD_DB))
        try:
            for _gid_s, _st_s in _pc_st.execute("SELECT game_id, status FROM dossier_jobs"):
                dossier_status_by_gid[str(_gid_s)] = str(_st_s)
        except sqlite3.OperationalError:
            pass
        finally:
            _pc_st.close()

    merge_counts = Counter()
    skipped_unapproved = 0
    skipped_identity_mismatch = 0
    for dp in sorted(DOSSIERS_DIR.glob("*.json")):
        gid = dp.stem
        if gid not in id_to_idx:
            continue
        if dossier_status_by_gid:
            st = dossier_status_by_gid.get(gid)
            if st not in allowed_statuses:
                skipped_unapproved += 1
                continue
        gi = id_to_idx[gid]
        try:
            d = json.loads(dp.read_text("utf-8"))
        except Exception:
            continue
        if str(d.get("schema_version")) != "2.1":
            continue
        # Verify dossier identity matches the catalog row (prevents misfiled dossier cross-contamination)
        ident = d.get("identity") or {}
        if isinstance(ident, dict):
            d_gid = (ident.get("game_id") or "").strip()
            if d_gid and d_gid != gid:
                skipped_identity_mismatch += 1
                continue
            d_title = _norm_key(str(ident.get("canonical_title") or ident.get("title") or ""))
            c_title = _norm_key(cat_by_id[gid].get("title") or "")
            if d_title and c_title and d_title[:4] != c_title[:4]:
                d_toks = {t for t in d_title.split() if len(t) >= 3}
                c_toks = {t for t in c_title.split() if len(t) >= 3}
                if d_toks and c_toks and not (d_toks & c_toks):
                    skipped_identity_mismatch += 1
                    continue

        lpt = (d.get("locales") or {}).get("pt-BR") or {}
        len_ = (d.get("locales") or {}).get("en") or {}
        ed_pt = lpt.get("editorial") or {}
        ed_en = len_.get("editorial") or {}
        dev_pt = lpt.get("development") or {}
        dev_en = len_.get("development") or {}
        rec_pt = lpt.get("reception") or {}
        rec_en = len_.get("reception") or {}
        mus_pt = lpt.get("museum") or {}
        mus_en = len_.get("museum") or {}
        srcs = (d.get("references") or {}).get("sources") or []
        src_by_id = {s.get("id"): s for s in srcs if isinstance(s, dict) and s.get("id")}
        src_str = " · ".join(
            list(dict.fromkeys((s.get("publisher") or s.get("title") or "").strip() for s in srcs if s.get("url")))[:5]
        )

        # Entities index for ALL 6,120 games
        ent = d.get("entities") or {}
        for s in (ent.get("studios") or []):
            nm = (s.get("name") or "").strip() if isinstance(s, dict) else ""
            nk = _norm_key(nm)
            if nk and len(nk) >= 2:
                studio_games_map[nk].add(gi)
                studio_disp_map[nk][nm] += 1
        # Also catch TecToy / dev from catalog for Brazilian SMS/Mega classics!
        cat_dev = (cat_by_id[gid].get("dev") or "").strip()
        if "tectoy" in cat_dev.lower() or "tec toy" in cat_dev.lower() or gid in (
            "SMS_monica_no_castelo_do_dragao", "SMS_chapolim_x_dracula_um_duelo_assustador",
            "SMS_ferias_frustradas_do_pica_pau", "SMS_turma_da_monica_em_o_resgate",
        ):
            studio_games_map["tectoy"].add(gi)
            studio_disp_map["tectoy"]["TecToy"] += 10
        for c in list(ent.get("creators") or []) + list(dev_en.get("known_creators") or []) + list(dev_pt.get("known_creators") or []):
            nm = (c.get("name") or "").strip() if isinstance(c, dict) else ""
            rl = (c.get("role") or "creator").strip().lower() if isinstance(c, dict) else "creator"
            nk = _norm_key(nm)
            if nk and " " in nk and len(nk) >= 4:
                creator_games_map[nk].add(gi)
                creator_disp_map[nk][nm] += 1
                creator_role_map[nk][rl] += 1

        # Mystery clues
        cl_pt = [c for c in (lpt.get("mystery_clues") or []) if isinstance(c, str) and len(c.strip()) > 10][:3]
        cl_en = [c for c in (len_.get("mystery_clues") or []) if isinstance(c, str) and len(c.strip()) > 10][:3]
        if cl_pt or cl_en:
            v6_clues_by_gid[gid] = {"pt": cl_pt, "en": cl_en}

        # Collect vivid development anecdotes for "Bastidores & Causos Malucos" feed
        an_pt = [x.get("description", "").strip() for x in (dev_pt.get("development_anecdotes") or []) if isinstance(x, dict) and len(x.get("description", "").strip()) >= 45]
        an_en = [x.get("description", "").strip() for x in (dev_en.get("development_anecdotes") or []) if isinstance(x, dict) and len(x.get("description", "").strip()) >= 45]
        pq_pt = _clean((lpt.get("magazine_hooks") or {}).get("pull_quote"))
        pq_en = _clean((len_.get("magazine_hooks") or {}).get("pull_quote"))
        hl_pt = _clean(ed_pt.get("headline"))
        hl_en = _clean(ed_en.get("headline"))

        if an_pt and an_en:
            v6_anecdotes_pool.append({
                "gi": gi,
                "gid": gid,
                "priority": 1000 if gid in VERTICAL_SLICE_IDS else (200 if len(x_by_game.get(gid, [])) > 0 else 50),
                "headline_pt": hl_pt or pq_pt or cat_by_id[gid]["title"],
                "headline_en": hl_en or pq_en or cat_by_id[gid]["title"],
                "quote_pt": an_pt[0][:260],
                "quote_en": an_en[0][:260],
            })

        # Compose rich multi-section blocks for deep_dossiers.json
        dd_pt = [x.get("description", "").strip() for x in (dev_pt.get("design_decisions") or []) if isinstance(x, dict) and x.get("description")]
        dd_en = [x.get("description", "").strip() for x in (dev_en.get("design_decisions") or []) if isinstance(x, dict) and x.get("description")]
        reg_pt = [x.get("description", "").strip() for x in (dev_pt.get("regional_differences") or []) if isinstance(x, dict) and x.get("description")]
        reg_en = [x.get("description", "").strip() for x in (dev_en.get("regional_differences") or []) if isinstance(x, dict) and x.get("description")]
        pld_pt = [x.get("description", "").strip() for x in (dev_pt.get("platform_differences") or []) if isinstance(x, dict) and x.get("description")]
        pld_en = [x.get("description", "").strip() for x in (dev_en.get("platform_differences") or []) if isinstance(x, dict) and x.get("description")]

        def _fmt_ctx(v: Any) -> str:
            if isinstance(v, str):
                return _clean(v)
            if isinstance(v, dict):
                return _clean(v.get("summary") or v.get("description") or "")
            return ""

        # ---- Deterministic Meta-AI Scrubber, Paragraph Formatter & Cross-Section Deduplicator ----
        _META_DROP_RE = re.compile(
            r"(?i)(este campo fica enxuto|nas fontes recuperadas|as fontes recuperadas n[aã]o|"
            r"os dados dispon[ií]veis n[aã]o|seu conte[uú]do n[aã]o foi recuperado|"
            r"sem notas ou consenso|n[aã]o h[aá] fontes recuperadas|n[aã]o h[aá] detalhes|"
            r"n[aã]o trazem informa[cç][oõ]es sobre|sem detalhes adicionais nas fontes|"
            r"dados dispon[ií]veis n[aã]o informam|fica enxuto de prop[oó]sito|"
            r"retrieved sources do not|available data does not|kept brief on purpose|"
            r"no retrieved sources|not retrieved in the|content was not retrieved|"
            r"no verified .* in the retrieved|no verified press)"
        )
        _META_INLINE_SUBS = [
            (re.compile(r"(?i),?\s*pelas datas registradas no wikidata"), ""),
            (re.compile(r"(?i),?\s*segundo o wikidata"), ""),
            (re.compile(r"(?i),?\s*de acordo com o wikidata"), ""),
            (re.compile(r"(?i),?\s*conforme o wikidata"), ""),
            (re.compile(r"(?i),?\s*according to wikidata"), ""),
            (re.compile(r"(?i),?\s*per wikidata dates?"), ""),
            (re.compile(r"(?i)\bAs fontes recuperadas listam\s+"), ""),
            (re.compile(r"(?i)\bRetrieved sources list\s+"), ""),
            (re.compile(r"(?i),?\s*e pouco mais sobre os bastidores\.?"), "."),
            (re.compile(r"(?i),?\s*and little else about development\.?"), "."),
            (re.compile(r"(?i)\bO que consta:\s*"), ""),
            (re.compile(r"(?i)\bWhat is documented:\s*"), ""),
        ]

        def _split_sents(text: str) -> list[str]:
            t = re.sub(r"\s+", " ", (text or "").replace("||", " ")).strip()
            if not t:
                return []
            parts = re.split(r"(?<=[.!?])\s+(?=[A-ZÁÉÍÓÚÂÊÔÃÕÇ“\"'0-9])", t)
            return [p.strip() for p in parts if p.strip()]

        def _sent_sig(sent: str) -> set[str]:
            toks = re.findall(r"[a-zà-ÿ0-9]{4,}", sent.lower())
            stop = {"jogo", "game", "para", "como", "mais", "tambem", "também", "entre", "sobre", "depois", "quando", "versao", "versão", "with", "that", "from", "this", "were", "have", "into", "their"}
            return {w for w in toks if w not in stop}

        def _clean_dedup_section(raw_parts: list[str], seen_sigs: list[set[str]], para_every: int = 3) -> str:
            kept: list[str] = []
            for part in raw_parts:
                if not part:
                    continue
                for s in _split_sents(part):
                    if _META_DROP_RE.search(s):
                        continue
                    for cre, rep in _META_INLINE_SUBS:
                        s = cre.sub(rep, s)
                    s = re.sub(r"\s+([,.;:!?])", r"\1", s)
                    s = re.sub(r"\.{2,}", ".", s).strip()
                    if len(s) < 18:
                        continue
                    if s[0].islower():
                        s = s[0].upper() + s[1:]
                    sig = _sent_sig(s)
                    # Skip sentence if >=62% of its meaningful words already appeared in an earlier sentence/section!
                    if len(sig) >= 4:
                        dup = False
                        for prev in seen_sigs:
                            if len(prev) >= 4:
                                ov = len(sig & prev) / float(min(len(sig), len(prev)))
                                if ov >= 0.62:
                                    dup = True
                                    break
                        if dup:
                            continue
                    seen_sigs.append(sig)
                    kept.append(s)
            if not kept:
                return ""
            # Group cleanly into readable 2-3 sentence paragraphs separated by "||" for 640x480 screens!
            paras = []
            for i in range(0, len(kept), para_every):
                paras.append(" ".join(kept[i:i + para_every]))
            return "||".join(paras)

        wc_pt, wc_en = _fmt_ctx(lpt.get("world_context")), _fmt_ctx(len_.get("world_context"))
        bc_pt, bc_en = _fmt_ctx(lpt.get("brazil_context")), _fmt_ctx(len_.get("brazil_context"))
        vc_pt, vc_en = _fmt_ctx(lpt.get("version_comparison")), _fmt_ctx(len_.get("version_comparison"))
        au_pt = _clean(lpt.get("audio_highlight")) if isinstance(lpt.get("audio_highlight"), str) else ""
        au_en = _clean(len_.get("audio_highlight")) if isinstance(len_.get("audio_highlight"), str) else ""
        if _META_DROP_RE.search(au_pt) or au_pt.lower().startswith(("não há", "nao ha", "sem destaque")):
            au_pt = ""
        if _META_DROP_RE.search(au_en) or au_en.lower().startswith(("no verified", "no audio", "there is no")):
            au_en = ""

        # Best single-paragraph "Você Sabia?" callout (prefer anecdote > trivia!)
        triv_list_pt = [x.get("description", "").strip() for x in (mus_pt.get("trivia") or []) if isinstance(x, dict) and x.get("description")]
        triv_list_en = [x.get("description", "").strip() for x in (mus_en.get("trivia") or []) if isinstance(x, dict) and x.get("description")]
        best_trivia_pt = an_pt[0] if an_pt else (triv_list_pt[0] if triv_list_pt else "")
        best_trivia_en = an_en[0] if an_en else (triv_list_en[0] if triv_list_en else "")

        # Separate & deduplicate sections cleanly in display order:
        #   1. HISTÓRIA (story_and_setting + opening hook of historical_narrative)
        #   2. GAMEPLAY (gameplay_analysis pure — NEVER mixed with story!)
        #   3. BASTIDORES (development_history + anecdotes — ZERO empty technical_analysis or repeated gameplay!)
        #   4. TRILHA & ÁUDIO (only when real info exists)
        #   5. NO BRASIL & NO MUNDO (Brazil context + non-duplicated regional context)
        #   6. LEGADO (legacy + version highlights, deduplicated!)
        seen_pt: list[set[str]] = []
        seen_en: list[set[str]] = []

        # Pull atmospheric opening from historical_narrative (first paragraph) + full story_and_setting into HISTÓRIA
        hn_pt_paras = [p.strip() for p in re.split(r"\n\s*\n", str(ed_pt.get("historical_narrative") or "")) if p.strip()]
        hn_en_paras = [p.strip() for p in re.split(r"\n\s*\n", str(ed_en.get("historical_narrative") or "")) if p.strip()]
        hist_open_pt = hn_pt_paras[0] if hn_pt_paras else ""
        hist_rest_pt = " ".join(hn_pt_paras[1:]) if len(hn_pt_paras) > 1 else ""
        hist_open_en = hn_en_paras[0] if hn_en_paras else ""
        hist_rest_en = " ".join(hn_en_paras[1:]) if len(hn_en_paras) > 1 else ""

        story_sec_pt = _clean_dedup_section([hist_open_pt, str(ed_pt.get("story_and_setting") or "")], seen_pt, para_every=3)
        if not story_sec_pt:
            story_sec_pt = _clean_dedup_section([str(ed_pt.get("short_description") or ""), hist_rest_pt], seen_pt, para_every=3)
        story_sec_en = _clean_dedup_section([hist_open_en, str(ed_en.get("story_and_setting") or "")], seen_en, para_every=3)
        if not story_sec_en:
            story_sec_en = _clean_dedup_section([str(ed_en.get("short_description") or ""), hist_rest_en], seen_en, para_every=3)

        game_sec_pt = _clean_dedup_section([str(ed_pt.get("gameplay_analysis") or "")], seen_pt, para_every=3)
        game_sec_en = _clean_dedup_section([str(ed_en.get("gameplay_analysis") or "")], seen_en, para_every=3)

        dev_sec_pt = _clean_dedup_section([hist_rest_pt, str(ed_pt.get("development_history") or ""), " ".join(an_pt[:2]) if an_pt else ""], seen_pt, para_every=3)
        dev_sec_en = _clean_dedup_section([hist_rest_en, str(ed_en.get("development_history") or ""), " ".join(an_en[:2]) if an_en else ""], seen_en, para_every=3)

        au_clean_pt = _clean_dedup_section([au_pt], seen_pt, para_every=3)
        au_clean_en = _clean_dedup_section([au_en], seen_en, para_every=3)

        br_lead_pt = f"No Brasil: {bc_pt}" if (bc_pt and not _META_DROP_RE.search(bc_pt)) else ""
        br_lead_en = f"In Brazil: {bc_en}" if (bc_en and not _META_DROP_RE.search(bc_en)) else ""
        world_sec_pt = _clean_dedup_section([br_lead_pt, wc_pt, " ".join(reg_pt[:2]) if reg_pt else ""], seen_pt, para_every=3)
        world_sec_en = _clean_dedup_section([br_lead_en, wc_en, " ".join(reg_en[:2]) if reg_en else ""], seen_en, para_every=3)

        legacy_sec_pt = _clean_dedup_section([str(ed_pt.get("legacy") or ""), vc_pt, " ".join(pld_pt[:1]) if pld_pt else ""], seen_pt, para_every=3)
        legacy_sec_en = _clean_dedup_section([str(ed_en.get("legacy") or ""), vc_en, " ".join(pld_en[:1]) if pld_en else ""], seen_en, para_every=3)

        cur = merged_dd.get(gid)
        if isinstance(cur, dict) and cur.get("tier") == "curated":
            # Protect 100% curated prose — ONLY enrich empty additive sections!
            if not cur.get("audio_pt") and au_clean_pt: cur["audio_pt"] = au_clean_pt
            if not cur.get("audio_en") and au_clean_en: cur["audio_en"] = au_clean_en
            if not cur.get("world_pt") and world_sec_pt: cur["world_pt"] = world_sec_pt
            if not cur.get("world_en") and world_sec_en: cur["world_en"] = world_sec_en
            if not cur.get("trivia_pt") and best_trivia_pt: cur["trivia_pt"] = best_trivia_pt
            if not cur.get("trivia_en") and best_trivia_en: cur["trivia_en"] = best_trivia_en
            merge_counts["curated_enriched"] += 1
        else:
            hook_pt = f"{hl_pt} — “{pq_pt}”" if (hl_pt and pq_pt and pq_pt.lower() not in hl_pt.lower() and len(hl_pt) + len(pq_pt) < 210) else (hl_pt or _clean(ed_pt.get("short_description")))
            hook_en = f"{hl_en} — “{pq_en}”" if (hl_en and pq_en and pq_en.lower() not in hl_en.lower() and len(hl_en) + len(pq_en) < 210) else (hl_en or _clean(ed_en.get("short_description")))
            merged_dd[gid] = {
                "tier": "v6_anthropic_bilingual",
                "sources": src_str or "Curator OS Research Archive",
                "hook_pt": hook_pt,
                "hook_en": hook_en,
                "trivia_pt": best_trivia_pt,
                "trivia_en": best_trivia_en,
                "why_pt": story_sec_pt,
                "why_en": story_sec_en,
                "play_pt": game_sec_pt,
                "play_en": game_sec_en,
                "dev_pt": dev_sec_pt,
                "dev_en": dev_sec_en,
                "audio_pt": au_clean_pt,
                "audio_en": au_clean_en,
                "world_pt": world_sec_pt,
                "world_en": world_sec_en,
                "versions_pt": "",
                "versions_en": "",
                "launch_pt": "",
                "launch_en": "",
                "legacy_pt": legacy_sec_pt,
                "legacy_en": legacy_sec_en,
            }
            merge_counts["v6_dossiers_merged"] += 1

        # Additive verified press scores (skip quarantined/pending)
        for sc in (d.get("scores") or {}).get("editorial_scores") or []:
            if not isinstance(sc, dict) or sc.get("evidence_status") == "pending_evidence":
                continue
            so = src_by_id.get(sc.get("source_id", ""))
            if not so or not so.get("url") or sc.get("score") is None or sc.get("scale") is None:
                continue
            opl = merged_ops.setdefault(gid, [])
            sc_str = f"{sc['score']}/{sc['scale']}"
            if not any(o.get("source") == sc.get("publication") and o.get("score") == sc_str for o in opl):
                yr = int(sc["review_date"][:4]) if isinstance(sc.get("review_date"), str) and sc["review_date"][:4].isdigit() else 0
                opl.append({
                    "kind": 1,
                    "source": sc.get("publication", ""),
                    "year": yr,
                    "score": sc_str,
                    "edition": str(sc.get("platform") or ""),
                    "locator": so["url"],
                    "text_en": f"Contemporary review score recorded by {sc.get('publication')} ({sc_str}).",
                    "text_pt": f"Nota registrada por {sc.get('publication')} ({sc_str}).",
                })
                merge_counts["scores_added"] += 1

        # Additive verified secrets
        for spt, sen in zip(mus_pt.get("secrets_and_easter_eggs") or [], mus_en.get("secrets_and_easter_eggs") or []):
            if not isinstance(spt, dict) or not isinstance(sen, dict):
                continue
            txt_en = _clean(f"{sen.get('title', '')}: {sen.get('description', '')}")
            txt_pt = _clean(f"{spt.get('title', '')}: {spt.get('description', '')}")
            if len(txt_en) < 20 or (gid, txt_en[:60]) in sec_seen:
                continue
            vstat = spt.get("verification_status", "reported_unconfirmed")
            s0 = src_by_id.get((spt.get("source_ids") or [""])[0]) if spt.get("source_ids") else None
            sec_seen.add((gid, txt_en[:60]))
            merged_sec.append({
                "game_id": gid,
                "platform": cat_by_id[gid]["platform"],
                "revision": str(spt.get("edition_scope") or ""),
                "tag": "VERIFIED_FACT" if (vstat == "verified" and s0 and s0.get("url")) else "UNCONFIRMED_DEBUNKED",
                "source_url": (s0 or {}).get("url", ""),
                "text_en": txt_en[:460],
                "text_pt": txt_pt[:460],
            })
            merge_counts["secrets_added"] += 1

    # ---- Ruthless Community Voice Quality Filter & Sentence-Boundary Trimmer ----
    # Guarantees ZERO empty/title-only image captions, ZERO poster/OnThisDay bots, ZERO reply-guy spam,
    # ZERO profanity/indie ads/non-gaming matches, ZERO wrong-console leaks, and ZERO mid-sentence cutoffs!
    _PT_ACCENT_FIXES = [
        (r"\bnao\b", "não"), (r"\bNao\b", "Não"),
        (r"\bOpiniao\b", "Opinião"), (r"\bopiniao\b", "opinião"),
        (r"\bpolemica\b", "polêmica"), (r"\bPolemica\b", "Polêmica"),
        (r"\blancado\b", "lançado"), (r"\blancada\b", "lançada"),
        (r"\bVoce\b", "Você"), (r"\bvoce\b", "você"),
        (r"\bclassico\b", "clássico"), (r"\bclassicos\b", "clássicos"),
        (r"\balienigena\b", "alienígena"), (r"\bfacil\b", "fácil"),
        (r"\btao\b", "tão"), (r"\btambem\b", "também"), (r"\bTambem\b", "Também"),
        (r"\bdificil\b", "difícil"), (r"\bversao\b", "versão"),
        (r"\bcolecao\b", "coleção"), (r"\btres\b", "três"),
        (r"\bhistoria\b", "história"), (r"\breferencia\b", "referência"),
        (r"\bpublico\b", "público"), (r"\btransmissao\b", "transmissão"),
        (r"\bmusica\b", "música"), (r"\bmusicas\b", "músicas"),
        (r"\bgrafico\b", "gráfico"), (r"\bgraficos\b", "gráficos"),
        (r"\bepoca\b", "época"), (r"\bcamera\b", "câmera"),
        (r"\bincrevel\b", "incrível"), (r"\bincrivel\b", "incrível"),
        (r"\bimpossivel\b", "impossível"), (r"\botimo\b", "ótimo"), (r"\botima\b", "ótima"),
        (r"\bunico\b", "único"), (r"\bunica\b", "única"),
        (r"\bnivel\b", "nível"), (r"\bjogavel\b", "jogável"),
        (r"\bja\b", "já"), (r"\bate\b", "até"), (r"\bso\b", "só"),
        (r"\bseculo\b", "século"), (r"\bseries\b", "séries"), (r"\bserie\b", "série"),
        (r"\bfas\b", "fãs"), (r"\bfa\b", "fã"), (r"\bsao\b", "são"), (r"\bestao\b", "estão"),
        (r"\bentao\b", "então"), (r"\bEntao\b", "Então"), (r"\batraves\b", "através"),
        (r"\bmemoria\b", "memória"), (r"\bmemorias\b", "memórias"),
        (r"\binfancia\b", "infância"), (r"\bproprio\b", "próprio"), (r"\bpropria\b", "própria"),
        (r"\btitulo\b", "título"), (r"\btitulos\b", "títulos"),
        (r"\bpadrao\b", "padrão"), (r"\bacoes\b", "ações"), (r"\bacao\b", "ação"),
        (r"\bdiversao\b", "diversão"), (r"\bgeracao\b", "geração"),
        (r"\bedicao\b", "edição"), (r"\bedicoes\b", "edições"),
        (r"\bjapao\b", "Japão"), (r"\bJapao\b", "Japão"),
        (r"\bAmerica\b", "América"), (r"\bamerica\b", "América"),
        (r"\bMonica\b", "Mônica"),
        (r"\baniversario\b", "aniversário"), (r"\bAniversario\b", "Aniversário"),
        (r"\bapos\b", "após"), (r"\bApos\b", "Após"),
        (r"\bversoes\b", "versões"), (r"\bdisponiveis\b", "disponíveis"),
        (r"\bvarios\b", "vários"), (r"\bpaises\b", "países"), (r"\bpais\b", "país"),
    ]
    _PT_ACCENT_COMPILED = [(re.compile(p), r) for p, r in _PT_ACCENT_FIXES]

    _VOICE_TRASH_RE = re.compile(
        r"(?i)(genshin|spider-man 5|dark knight|beavis|dragon city|avengers|doomsday|lasvegasgp|"
        r"dsciawards|paidpartnership|twitch|giveaway|alterium shift|wishlist|kickstarter|steam page|"
        r"puta merda|fuck|shit\b|bitch|lesbian|porn|nsfw|onlyfans|"
        r"novo p[oô]ster|new poster|nos arcades em \d|in arcades on |"
        r"onthisday|on this day|completa \d+ anos|turns \d+ today|happy \d+\w* anniversary|"
        r"foi lan[cç]ado na am[eé]rica|foi lan[cç]ado para o |was released in north america|^\d{1,2} de [a-zç]+ de (?:19|20)\d\d:|"
        r"tecnologia de armas|metralhadora|machine gun|richard roxburgh|gta 6|onimusha|re requiem|"
        r"campainha|doorbell|brinquedos \"r\" us|toys \"r\" us|fazendo live|em live|"
        r"bacon ilimitado|unlimited bacon|origens dos rabbids|rayman legends|"
        r"pokopia|mil e uma noites|arabian nights|disney sea|disneysea|switch 2|asmongold|"
        r"yuki iwai, yuko takehara|compartilhe sua opini[aã]o pol[eê]mica)"
    )
    _WRONG_MODERN_CONSOLE_RE = re.compile(
        r"(?i)\b(no ps1|no ps2|no ps3|no ps4|no ps5|on ps1|on ps2|on ps3|on ps4|on ps5|"
        r"playstation 1|playstation 2|playstation 5|xbox 360|xbox one|xbox series|steam deck|nintendo switch)\b"
    )
    _REPLY_GUY_RE = re.compile(r"^(?:@\w+|(?:[A-Z][a-z]{2,14}),\s*(?:por que|why|did you|você|voce|what|how|bro|man|dude))")
    _PLAT_STRIP_RE = re.compile(
        r"(?i)\b(super nintendo|snes|nintendinho|nes|mega drive|sega genesis|genesis|master system|"
        r"game gear|game boy advance|game boy color|game boy|gba|gbc|sega 32x|32x|neo geo pocket|"
        r"sega|nintendo|capcom|konami|disney|da disney|beat.?em.?up|platformer|rpg|arcade|19[789]\d|200\d)\b"
    )

    def _clean_voice_text(txt: str, is_pt: bool) -> str:
        s = re.sub(r"https?://\S+", "", txt or "")
        s = re.sub(r"#\w+", "", s)  # strip raw hashtags like #OnThisDay #RetroGaming #Kit
        s = re.sub(r"[\u3000-\u9fff\uf900-\ufaff\U0001f000-\U0001ffff]+", "", s)
        s = re.sub(r"\s+([,.;:!?])", r"\1", s)
        s = re.sub(r"\s+", " ", s).strip(" -–—·|:")
        if is_pt:
            for cre, rep in _PT_ACCENT_COMPILED:
                s = cre.sub(rep, s)
        s = s.strip()
        if s and s[0].islower():
            s = s[0].upper() + s[1:]
        return s

    _ABBREV_END_RE = re.compile(r"(?i)\b(?:bros|dr|mr|mrs|ms|st|jr|sr|vs|obs|etc|vol|no|cap|fig)\.$")

    def _trim_sentences(s: str, max_len: int = 410) -> str:
        s = (s or "").strip()
        if not s:
            return ""
        # Check if already within limit AND ends cleanly with terminal punctuation (not truncated by X API!)
        if len(s) <= max_len and re.search(r'[.!?…"”’\)]$', s) and not _ABBREV_END_RE.search(s.rstrip('"”’')):
            return s
        cut = s[:max_len]
        # Trim back to the last complete sentence boundary (. ! ?) ignoring abbreviations like "Bros." / "Vol."!
        best = -1
        for m in re.finditer(r'[.!?]["”’]?(?=\s|$)', cut):
            end_pos = m.end()
            prefix = cut[:end_pos].rstrip('"”’')
            if _ABBREV_END_RE.search(prefix):
                continue
            if end_pos > best:
                best = end_pos
        if best >= 72:
            return cut[:best].strip()
        return ""  # reject X-API-truncated posts that have no complete sentence!

    def _is_quality_voice(txt_pt: str, txt_en: str, title: str, platform: str) -> bool:
        if not txt_pt or len(txt_pt) < 72 or len(txt_pt.split()) < 12:
            return False
        if not txt_en or len(txt_en) < 60:
            return False
        combo = f"{txt_pt} {txt_en}"
        if _VOICE_TRASH_RE.search(combo) or _REPLY_GUY_RE.match(txt_pt) or _REPLY_GUY_RE.match(txt_en):
            return False
        if "@" in txt_pt or "@" in txt_en:
            return False
        # Reject wrong-console discussions on handheld/retro ports unless retro console is also named
        if _WRONG_MODERN_CONSOLE_RE.search(combo):
            retro_kw = re.compile(r"(?i)\b(gba|game boy|snes|super nintendo|nes|mega drive|genesis|master system|game gear|32x|neo geo)\b")
            if not retro_kw.search(combo):
                return False
        # Reject pure title + console + year image captions (e.g. "Aladdin da Disney, 1993, Sega Genesis.")
        rem = txt_pt.lower()
        t_low = title.lower()
        for tok in re.findall(r"[a-z0-9]{3,}", t_low):
            rem = re.sub(rf"\b{re.escape(tok)}\b", "", rem)
        rem = _PLAT_STRIP_RE.sub("", rem)
        rem = re.sub(r"[^a-zà-ÿ0-9]+", " ", rem).strip()
        if len(rem) < 42 or len(rem.split()) < 7:
            return False
        return True

    # Deduplicate existing press reviews per (source_norm, year) across verified_opinions.json
    for gid, opl in merged_ops.items():
        if not isinstance(opl, list):
            continue
        dedup_press: list[dict[str, Any]] = []
        seen_press: set[tuple[str, int]] = set()
        for o in opl:
            if str(o.get("source", "")).startswith("X · "):
                continue
            key = (re.sub(r"\s+", " ", str(o.get("source") or "").strip().lower()), int(o.get("year") or 0))
            if key in seen_press:
                continue
            seen_press.add(key)
            dedup_press.append(o)
        opl[:] = dedup_press

    # Add up to 3 quality-filtered community insights per game into verified_opinions.json
    # AND write real clean translated player quotes into git-ignored cache/local_opinions_overlay.json
    # for the user's local compiled curator_store.cdb3!
    ci_path = DATA / "community_insights.json"
    ci_by_tid: dict[str, dict[str, Any]] = {}
    if ci_path.is_file():
        try:
            for _ins in json.loads(ci_path.read_text("utf-8")).get("insights") or []:
                if _ins.get("source_post_id"):
                    ci_by_tid[str(_ins["source_post_id"])] = _ins
        except Exception:
            pass

    # Resolve canonical game owner for every shared tweet_id BEFORE assigning opinions!
    # Prevents "Breath of Fire" from stealing tweets explicitly about "Breath of Fire II" (and Sonic 1 stealing Sonic 2, etc.)!
    tid_candidates: dict[str, list[tuple[int, int, str]]] = defaultdict(list)
    for gid, plist in x_by_game.items():
        t_low = norm_ascii(cat_by_id[gid]["title"]).lower().strip()
        for xp in plist:
            tid = str(xp.get("tweet_id") or "")
            if not tid:
                continue
            txt_l = norm_ascii(f"{xp.get('text_en') or ''} {xp.get('text_pt') or ''}").lower()
            exact_in = 1 if (t_low and re.search(rf"\b{re.escape(t_low)}\b", txt_l)) else 0
            tid_candidates[tid].append((exact_in, len(t_low), gid))
    tid_owner: dict[str, str] = {}
    for tid, cands in tid_candidates.items():
        cands.sort(reverse=True)
        tid_owner[tid] = cands[0][2]

    local_op_overlay: dict[str, dict[str, dict[str, str]]] = {}
    x_ops_added = 0
    seen_op_tids: set[str] = set()
    for gid, plist in x_by_game.items():
        opl = merged_ops.setdefault(gid, [])
        title = cat_by_id[gid]["title"]
        plat = cat_by_id[gid]["platform"]
        added_here = 0
        for xp in plist:
            if added_here >= 3:
                break
            tid = str(xp.get("tweet_id") or "")
            if tid and tid_owner.get(tid) not in (None, gid):
                continue
            if tid and tid in seen_op_tids:
                continue
            q_pt = _trim_sentences(_clean_voice_text(xp.get("text_pt") or "", True), 340)
            q_en = _trim_sentences(_clean_voice_text(xp.get("text_en") or "", False), 340)
            if not _is_quality_voice(q_pt, q_en, title, plat):
                continue
            if tid:
                seen_op_tids.add(tid)
            ins_row = ci_by_tid.get(tid)
            lg = (xp.get("lang") or "en").upper()
            if ins_row and ins_row.get("summary_pt") and ins_row.get("summary_en"):
                sum_pt = ins_row["summary_pt"]
                sum_en = ins_row["summary_en"]
            else:
                sum_pt = f"Comentário da comunidade ({lg}) sobre a experiência jogando {title}."
                sum_en = f"Community commentary ({lg}) sharing impressions of playing {title}."
            # Never emit awkward robotic "segredo ou detalhe não verificado" phrasing
            sum_pt = sum_pt.replace("sobre segredo ou detalhe não verificado", f"citando uma dica ou curiosidade sobre {title}")
            sum_en = sum_en.replace("about an unverified secret or detail", f"sharing a gameplay tip or trivia about {title}")
            likes = int(xp.get("like_count") or 0)
            src_lbl = f"X · Original: {lg}"
            sc_lbl = f"{likes} likes" if likes > 0 else f"{lg}"
            yr = int(str(xp.get("created_at") or "0")[:4]) if str(xp.get("created_at") or "")[:4].isdigit() else 0
            opl.append({
                "kind": 5,
                "source": src_lbl,
                "source_post_id": tid,
                "year": yr,
                "score": sc_lbl,
                "edition": xp.get("category", "player_opinion"),
                "locator": xp.get("permalink", ""),
                "text_en": sum_en[:340],
                "text_pt": sum_pt[:340],
            })
            if tid:
                local_op_overlay.setdefault(gid, {})[tid] = {"text_pt": q_pt, "text_en": q_en}
            x_ops_added += 1
            added_here += 1

    atomic_write_text(
        REPO / "cache" / "local_opinions_overlay.json",
        json.dumps(local_op_overlay, ensure_ascii=False),
    )
    print(f"Wrote local_opinions_overlay.json: {sum(len(v) for v in local_op_overlay.values())} clean translated player opinions across {len(local_op_overlay)} games", flush=True)

    # 3. Export clean local relations.json (from prod SQLite + explicit Brazil/TecToy links, filtering 2-in-1 GBA noise!)
    rels_out: dict[str, list[dict[str, Any]]] = defaultdict(list)
    if PROD_DB.is_file():
        pc = sqlite3.connect(str(PROD_DB))
        pc.row_factory = sqlite3.Row
        REL_MAP_PT = {
            "sequel": "Sequência", "predecessor": "Antecessor", "port_of": "Port de",
            "has_port": "Tem port em", "remake_of": "Remake de", "has_remake": "Tem remake",
            "based_on": "Baseado em", "adapted_into": "Adaptado como",
            "alternate_version": "Versão alternativa", "same_series": "Mesma série",
            "similar_game": "Jogo parecido", "inspired_by": "Inspirado em",
        }
        REL_MAP_EN = {
            "sequel": "Sequel", "predecessor": "Predecessor", "port_of": "Port of",
            "has_port": "Ported to", "remake_of": "Remake of", "has_remake": "Remade as",
            "based_on": "Based on", "adapted_into": "Adapted into",
            "alternate_version": "Alternate version", "same_series": "Same series",
            "similar_game": "Similar game", "inspired_by": "Inspired by",
        }
        for r in pc.execute(
            "SELECT src_game_id, dst_game_id, relationship, confidence FROM related_edges ORDER BY confidence DESC"
        ).fetchall():
            sg, dg, rel = r["src_game_id"], r["dst_game_id"], r["relationship"]
            if sg not in id_to_idx or dg not in id_to_idx or sg == dg:
                continue
            dst_title = cat_by_id[dg]["title"]
            # Filter noisy GBA 2-Games-in-1 weak similar_game links
            if rel == "similar_game" and ("2 games in 1" in dst_title.lower() or "2 in 1" in dst_title.lower()):
                continue
            if len(rels_out[sg]) >= 10:
                continue
            rt_code = 4 if rel in ("port_of", "has_port", "alternate_version") else (0 if rel in ("sequel", "predecessor", "same_series", "remake_of", "has_remake", "based_on", "adapted_into") else 1)
            rels_out[sg].append({
                "dst_id": dg,
                "rel_type": rt_code,
                "reason_en": REL_MAP_EN.get(rel, rel),
                "reason_pt": REL_MAP_PT.get(rel, rel),
            })
        pc.close()

    # Guarantee canonical Brazilian TecToy & Vertical Slice connections!
    def _ensure_rel(a: str, b: str, rt: int, ren: str, rpt: str) -> None:
        if a in id_to_idx and b in id_to_idx:
            if not any(x["dst_id"] == b for x in rels_out[a]):
                rels_out[a].insert(0, {"dst_id": b, "rel_type": rt, "reason_en": ren, "reason_pt": rpt})

    _ensure_rel("SMS_monica_no_castelo_do_dragao", "SMS_wonder_boy_in_monster_land", 4, "Original Japanese/SEGA base (TecToy Brazil reskin)", "Base original da SEGA (adaptação brasileira TecToy)")
    _ensure_rel("SMS_wonder_boy_in_monster_land", "SMS_monica_no_castelo_do_dragao", 4, "Official TecToy Brazilian edition", "Adaptação oficial brasileira da TecToy")
    _ensure_rel("SMS_monica_no_castelo_do_dragao", "SMS_monster_world", 0, "Wonder Boy / Monster World lineage", "Linhagem Wonder Boy / Monster World")
    _ensure_rel("SMS_monica_no_castelo_do_dragao", "SMS_chapolim_x_dracula_um_duelo_assustador", 1, "TecToy Brazilian Master System localization", "Outra localização brasileira da TecToy")
    _ensure_rel("SMS_chapolim_x_dracula_um_duelo_assustador", "SMS_ghost_house", 4, "Original SEGA base (TecToy Brazil reskin)", "Base original da SEGA (adaptação brasileira TecToy)")
    _ensure_rel("SMS_ghost_house", "SMS_chapolim_x_dracula_um_duelo_assustador", 4, "Official TecToy Brazilian edition", "Adaptação oficial brasileira da TecToy")
    _ensure_rel("snes_aladdin", "sega_aladdin", 4, "16-bit console war rival (Virgin/Shiny vs Capcom)", "Rival dos 16 bits (Virgin/Mega Drive vs Capcom/SNES)")
    _ensure_rel("sega_aladdin", "snes_aladdin", 4, "16-bit console war rival (Capcom/SNES vs Virgin)", "Rival dos 16 bits (Capcom/SNES vs Virgin/Mega Drive)")
    _ensure_rel("snes_chrono_trigger", "snes_final_fantasy_iii", 1, "Square's 16-bit JRPG golden era", "Era de ouro dos JRPGs de 16 bits da Square")
    _ensure_rel("snes_chrono_trigger", "snes_secret_of_mana", 1, "Shared Square heritage & dream-team era", "Mesma era criativa da Square no SNES")
    _ensure_rel("snes_chrono_trigger", "snes_earthbound", 1, "1995 SNES RPG classic companion", "Companheiro de ouro dos RPGs de 1995 no SNES")
    _ensure_rel("sega_alien_soldier", "sega_gunstar_heroes", 0, "Same Treasure boss-designer lineage (Hideyuki Suganami)", "Mesma linhagem da Treasure (Hideyuki Suganami)")

    # 4. Add 3 brand-new v6 Curator Journeys (idempotent by id!)
    v6_new_journeys = [
        {
            "id": "jrn_brazil_memories",
            "title_en": "Memories of Brazil: TecToy, Rental Shops & Classics",
            "title_pt": "Memórias do Brasil: TecToy, Locadoras e Clássicos",
            "summary_en": "From official TecToy Brazilian adaptations on Master System to 16-bit legends that ruled 1990s Brazilian rental shops.",
            "summary_pt": "Das adaptações oficiais da TecToy no Master System aos clássicos de 16 bits que dominaram as locadoras brasileiras nos anos 90.",
            "stops": [
                {"game_id": "SMS_monica_no_castelo_do_dragao", "why_en": "TecToy's iconic 1991 Brazilian adaptation of Wonder Boy in Monster Land.", "why_pt": "A icônica adaptação brasileira de 1991 da TecToy sobre Wonder Boy in Monster Land."},
                {"game_id": "SMS_chapolim_x_dracula_um_duelo_assustador", "why_en": "Ghost House transformed into El Chapulín Colorado for Brazilian Master System fans.", "why_pt": "Ghost House transformado em Chapolim Colorado pela TecToy no Master System."},
                {"game_id": "snes_top_gear", "why_en": "Barry Leitch's soundtrack made Top Gear a national obsession in Brazil.", "why_pt": "A trilha de Barry Leitch transformou Top Gear em febre nacional nas locadoras."},
                {"game_id": "snes_international_superstar_soccer_deluxe", "why_en": "Allejo, Gómez and couch championships across every Brazilian neighborhood.", "why_pt": "Allejo, Gómez e campeonatos de sofá espalhados pelo Brasil inteiro."},
                {"game_id": "sega_streets_of_rage_2", "why_en": "Mega Drive beat 'em up royalty with Yuzo Koshiro's club-inspired soundtrack.", "why_pt": "O rei dos beat 'em ups do Mega Drive com a trilha lendária de Yuzo Koshiro."},
                {"game_id": "SMS_phantasy_star", "why_en": "Translated into Portuguese by TecToy in 1991 — Brazil's first localized console RPG.", "why_pt": "Traduzido para o português pela TecToy em 1991 — o primeiro RPG de console em PT-BR."},
            ],
        },
        {
            "id": "jrn_golden_nuggets",
            "title_en": "Community Golden Nuggets You Need to Play",
            "title_pt": "Golden Nuggets que a Comunidade Implora para Você Jogar",
            "summary_en": "Overlooked masterpieces and cult gems nominated by real retro players across the world.",
            "summary_pt": "Obras-primas esquecidas e joias cult indicadas por jogadores retrô reais do mundo inteiro.",
            "stops": [
                {"game_id": "sega_arcus_odyssey", "why_en": "Isometric co-op action-RPG on Mega Drive praised for pixel art and soundtrack.", "why_pt": "Ação isométrica cooperativa no Mega Drive elogiada pela arte e trilha sonora."},
                {"game_id": "nes_metal_storm", "why_en": "Irem's 1991 gravity-flipping mech action gem on NES.", "why_pt": "Obra-prima de ação da Irem no NES em que você inverte a gravidade a qualquer momento."},
                {"game_id": "sega_alien_soldier", "why_en": "Treasure's relentless boss-rush tour de force led by Hideyuki Suganami.", "why_pt": "A maratona frenética de chefes da Treasure comandada por Hideyuki Suganami."},
                {"game_id": "nes_journey_to_silius", "why_en": "Naoki Kodaka's explosive Sunsoft NES soundtrack paired with razor-sharp run-and-gun.", "why_pt": "Uma das trilhas mais lendárias do NES (Naoki Kodaka) num run-and-gun afiadíssimo."},
                {"game_id": "gba_dragon_ball_advanced_adventure", "why_en": "Gorgeous GBA pixel art beat 'em up capturing original Dragon Ball magic.", "why_pt": "Beat 'em up de GBA com pixel art impecável celebrando o Dragon Ball clássico."},
                {"game_id": "nes_startropics", "why_en": "Nintendo's eccentric yo-yo island adventure with Zelda-style dungeons.", "why_pt": "Aventura excêntrica da Nintendo com ioiô e masmorras no estilo Zelda."},
            ],
        },
        {
            "id": "jrn_16bit_versions",
            "title_en": "Same Box, Different Game: 16-Bit Version Wars",
            "title_pt": "Mesma Capa, Jogos Diferentes: A Guerra dos 16 Bits",
            "summary_en": "Compare totally different 16-bit editions released under the same title on SNES and Mega Drive.",
            "summary_pt": "Compare edições completamente diferentes lançadas com o mesmo nome no SNES e no Mega Drive.",
            "stops": [
                {"game_id": "snes_aladdin", "why_en": "Capcom's acrobatic platformer designed by Shinji Mikami — apples and precision jumps.", "why_pt": "A versão acrobática da Capcom desenhada por Shinji Mikami — maçãs e pulos precisos."},
                {"game_id": "sega_aladdin", "why_en": "Virgin/Shiny's sword-swinging showcase with Disney hand-drawn animation.", "why_pt": "A versão de espada da Virgin/Shiny com animação desenhada pelos artistas da Disney."},
                {"game_id": "snes_shadowrun", "why_en": "Beam Software's cyberpunk noir isometric RPG on SNES.", "why_pt": "O RPG cyberpunk noir isométrico da Beam Software no SNES."},
                {"game_id": "sega_shadowrun", "why_en": "BlueSky's open-ended sandbox RPG with cyberspace hacking on Mega Drive.", "why_pt": "O RPG sandbox aberto da BlueSky com invasão ao ciberespaço no Mega Drive."},
            ],
        },
    ]
    existing_jrn_ids = {j.get("id") for j in existing_jrn if isinstance(j, dict)}
    merged_jrn = list(existing_jrn)
    for nj in v6_new_journeys:
        valid_stops = [st for st in nj["stops"] if st["game_id"] in id_to_idx]
        if valid_stops and nj["id"] not in existing_jrn_ids:
            nj_copy = dict(nj)
            nj_copy["stops"] = valid_stops
            merged_jrn.append(nj_copy)

    # Clean residual CJK/emoji across ALL merged_dd and merged_ops + backfill empty hooks from Wikipedia harvest
    msh_path = DATA / "multi_source_harvest.json"
    msh_map = json.loads(msh_path.read_text("utf-8")) if msh_path.is_file() else {}
    backfilled_hooks = 0
    for gid, d_entry in merged_dd.items():
        if not isinstance(d_entry, dict):
            continue
        for k, v in list(d_entry.items()):
            if isinstance(v, str) and v:
                d_entry[k] = _clean(v)
        if not d_entry.get("hook_pt") and gid in msh_map:
            h = msh_map[gid]
            ex_pt = _clean(h.get("extract_pt") or "")
            ex_en = _clean(h.get("extract_en") or "")
            if ex_pt or ex_en:
                d_entry["hook_pt"] = _trim_words(ex_pt or ex_en, 240)
                d_entry["hook_en"] = _trim_words(ex_en or ex_pt, 240)
                if not d_entry.get("why_pt"):
                    d_entry["why_pt"] = (ex_pt or ex_en)[:900]
                    d_entry["why_en"] = (ex_en or ex_pt)[:900]
                backfilled_hooks += 1
    for gid, opl in merged_ops.items():
        for o in opl:
            if isinstance(o, dict):
                for k in ("text_pt", "text_en", "source", "score", "edition"):
                    if isinstance(o.get(k), str):
                        o[k] = _clean(o[k])
    if backfilled_hooks:
        print(f"Backfilled {backfilled_hooks} missing hooks from verified Wikipedia extracts", flush=True)

    # Save merged curator-data JSONs atomically with shrink-protection!
    safe_write_json_guarded(DATA / "deep_dossiers.json", merged_dd, force=force, indent=None)
    safe_write_json_guarded(DATA / "verified_opinions.json", merged_ops, force=force, indent=None)
    safe_write_json_guarded(DATA / "secrets_legends.json", merged_sec, force=force, indent=2)
    safe_write_json_guarded(DATA / "curator_journeys.json", merged_jrn, force=force, indent=2)
    safe_write_json_guarded(DATA / "relations.json", rels_out, force=force, indent=None)
    print(f"Merged JSONs: {dict(merge_counts)} | x_ops={x_ops_added} | rel_sources={len(rels_out)} | journeys={len(merged_jrn)}", flush=True)

    # 5. Build `v6_entities.bin` (CSP1 kind=4: Top 48 Studios + Top 48 Creators + pre-baked .r565 art!)
    raw_st = json.loads((PROD_DIR / "entities_studios.json").read_text("utf-8")) if (PROD_DIR / "entities_studios.json").is_file() else []
    raw_cr = json.loads((PROD_DIR / "entities_creators.json").read_text("utf-8")) if (PROD_DIR / "entities_creators.json").is_file() else []
    meta_st_by_norm = {_norm_key(x["name"]): x for x in raw_st}
    meta_cr_by_norm = {_norm_key(x["name"]): x for x in raw_cr}

    # Manual verified fallback bio for TecToy & Shinji Mikami & Hideyuki Suganami if missing from top-150
    MANUAL_ENTITY_BIOS = {
        "tectoy": {
            "name": "TecToy", "founded_or_born": "1987",
            "description_pt": "Representante oficial da SEGA no Brasil que transformou o Master System e o Mega Drive em ícones nacionais com traduções e adaptações brasileiras.",
            "description_en": "SEGA's official Brazilian partner that turned the Master System and Mega Drive into national icons with Portuguese translations and local adaptations.",
        },
        "shinji mikami": {
            "name": "Shinji Mikami", "founded_or_born": "1965", "primary_role": "director",
            "description_pt": "Designer e diretor japonês da Capcom (Aladdin de SNES, Goof Troop, Resident Evil).",
            "description_en": "Japanese game designer and director at Capcom (SNES Aladdin, Goof Troop, Resident Evil).",
        },
        "hideyuki suganami": {
            "name": "Hideyuki Suganami", "founded_or_born": "", "primary_role": "director",
            "description_pt": "Programador e diretor da Treasure responsável pelos chefes de Gunstar Heroes e pela criação de Alien Soldier.",
            "description_en": "Treasure programmer and director behind Gunstar Heroes' bosses and the relentless boss-rush Alien Soldier.",
        },
        "treasure": {
            "name": "Treasure", "founded_or_born": "1992",
            "description_pt": "Estúdio japonês fundado por ex-membros da Konami, célebre por Gunstar Heroes, Alien Soldier, Dynamite Headdy e Astro Boy.",
            "description_en": "Japanese studio founded by former Konami staff, renowned for Gunstar Heroes, Alien Soldier, Dynamite Headdy, and Astro Boy.",
        },
        "kemco": {
            "name": "Kemco", "founded_or_born": "1984",
            "description_pt": "Publicadora japonesa lembrada no Brasil pela série Top Gear no Super Nintendo e clássicos de aventura.",
            "description_en": "Japanese publisher fondly remembered in Brazil for publishing Gremlin's Top Gear series on SNES.",
        },
    }

    def _pick_entities(kind: str, must_names: list[str], games_map: dict[str, set[int]], disp_map: dict[str, Counter[str]], meta_map: dict[str, dict[str, Any]], role_map: dict[str, Counter[str]] | None, limit: int) -> list[dict[str, Any]]:
        chosen_norms: list[str] = []
        seen: set[str] = set()
        for mn in must_names:
            nk = _norm_key(mn)
            if nk in games_map and len(games_map[nk]) > 0 and nk not in seen:
                chosen_norms.append(nk)
                seen.add(nk)
        def _cand_rank(kv: tuple[str, set[int]]) -> tuple[int, int]:
            nk_c, gset_c = kv
            has_med = 1 if isinstance((meta_map.get(nk_c) or {}).get("media"), dict) and (meta_map[nk_c]["media"].get("thumb_url")) else 0
            return (has_med, len(gset_c))

        for nk, gset in sorted(games_map.items(), key=_cand_rank, reverse=True):
            if len(chosen_norms) >= limit:
                break
            if nk in seen or len(gset) < (2 if kind == "creator" else 4):
                continue
            chosen_norms.append(nk)
            seen.add(nk)

        out = []
        for nk in chosen_norms[:limit]:
            m_man = MANUAL_ENTITY_BIOS.get(nk) or {}
            m_wd = meta_map.get(nk) or {}
            m = {**m_man, **{k: v for k, v in m_wd.items() if v not in (None, "", [], {})}}
            disp = m.get("name") or (disp_map[nk].most_common(1)[0][0] if disp_map[nk] else nk.title())
            role = (role_map[nk].most_common(1)[0][0] if role_map and role_map[nk] else m.get("primary_role", "studio"))
            yr_raw = str(m.get("founded_or_born") or "")
            yr = int(yr_raw[:4]) if len(yr_raw) >= 4 and yr_raw[:4].isdigit() else 0
            bio_pt = _clean(m.get("description_pt") or m.get("description_en") or "")
            bio_en = _clean(m.get("description_en") or m.get("description_pt") or "")
            # Sort entity's playable games: Vertical Slice first, then classics/covered, then chronological!
            g_list = sorted(
                games_map[nk],
                key=lambda gi: (
                    0 if cat_rows[gi]["id"] in VERTICAL_SLICE_IDS else 1,
                    int(cat_rows[gi].get("year") or 9999) if str(cat_rows[gi].get("year") or "").isdigit() else 9999,
                    cat_rows[gi]["title"].lower(),
                ),
            )
            media = m.get("media") if isinstance(m.get("media"), dict) else None
            out.append({
                "kind": 0 if kind == "studio" else 1,
                "norm": nk,
                "name": disp,
                "role": role,
                "year": yr,
                "bio_pt": bio_pt[:240],
                "bio_en": bio_en[:240],
                "games": g_list[:48],
                "total_games": len(g_list),
                "media": media,
            })
        return out

    # Guarantee iconic creator links for vertical-slice classics (even when curated dossiers override v2.1 fields)
    for cname, gids_list, rlbl in (
        ("Shinji Mikami", ["snes_aladdin", "snes_goof_troop"], "director"),
        ("Hideyuki Suganami", ["sega_alien_soldier", "sega_gunstar_heroes"], "director"),
        ("Yuzo Koshiro", ["sega_streets_of_rage_2", "sega_streets_of_rage", "sega_the_revenge_of_shinobi"], "composer"),
    ):
        nk = _norm_key(cname)
        for _g in gids_list:
            if _g in id_to_idx:
                creator_games_map[nk].add(id_to_idx[_g])
                creator_disp_map[nk][cname] += 5
                creator_role_map[nk][rlbl] += 5

    top_studios = _pick_entities("studio", MUST_INCLUDE_STUDIOS, studio_games_map, studio_disp_map, meta_st_by_norm, None, 48)
    top_creators = _pick_entities("creator", MUST_INCLUDE_CREATORS, creator_games_map, creator_disp_map, meta_cr_by_norm, creator_role_map, 48)
    all_entities = top_studios + top_creators

    # Download & batch-bake official Wikimedia logos/portraits to .r565 using native C r565_baker!
    art_src_dir = PROD_DIR / "entity_art_src"
    art_dir_data = DATA / "r565_entities"
    art_dir_sd = SD_CURATOR / "r565_entities"
    art_dir_data.mkdir(parents=True, exist_ok=True)
    if SD_CURATOR.is_dir():
        art_dir_sd.mkdir(parents=True, exist_ok=True)

    bake_jobs: list[tuple[str, str, int, int]] = []
    pending_ents: list[tuple[dict[str, Any], Path, str, dict[str, Any]]] = []
    for ent in all_entities:
        media = ent.get("media")
        ent["art_mnt"] = ""
        if media and media.get("thumb_url"):
            safe = re.sub(r"[^a-z0-9_]+", "_", ent["norm"])[:40]
            fname = f"{'st' if ent['kind'] == 0 else 'cr'}_{safe}.r565"
            dst = art_dir_data / fname
            if dst.is_file() and dst.stat().st_size > 16:
                pending_ents.append((ent, dst, fname, media))
            else:
                ext = ".jpg" if ".jpg" in media["thumb_url"].lower() else ".png"
                src_p = download_entity_src(media["thumb_url"], art_src_dir / f"{'st' if ent['kind'] == 0 else 'cr'}_{safe}{ext}")
                if src_p:
                    bake_src = src_p
                    # Flatten transparent PNG studio logos onto crisp white via macOS CoreGraphics (sips)
                    # so dark/blue logos (TecToy, Konami, Square, Rare) NEVER show black alpha boxes!
                    if ent["kind"] == 0 and ext == ".png":
                        flat_p = art_src_dir / f"st_{safe}_flat.jpg"
                        if not flat_p.is_file() or flat_p.stat().st_size < 100:
                            import subprocess as _sp
                            _sp.run(["sips", "-s", "format", "jpeg", "-s", "formatOptions", "95", str(src_p), "--out", str(flat_p)],
                                    stdout=_sp.DEVNULL, stderr=_sp.DEVNULL, check=False)
                        if flat_p.is_file() and flat_p.stat().st_size > 100:
                            bake_src = flat_p
                    bake_jobs.append((str(bake_src), str(dst), 72, 72))
                    pending_ents.append((ent, dst, fname, media))
    if bake_jobs:
        run_r565_baker(bake_jobs)
    baked_art = 0
    attributions = []
    for ent, dst, fname, media in pending_ents:
        if dst.is_file() and dst.stat().st_size > 16:
            if SD_CURATOR.is_dir():
                shutil.copy2(dst, art_dir_sd / fname)
            ent["art_mnt"] = f"/mnt/sdcard/frogui/curator/r565_entities/{fname}"
            baked_art += 1
            attributions.append({
                "entity": ent["name"],
                "kind": "studio" if ent["kind"] == 0 else "creator",
                "commons_file": media.get("commons_file"),
                "license": media.get("license"),
                "artist": media.get("artist"),
                "url": media.get("url"),
            })
    safe_write_json_guarded(DATA / "entity_art_attribution.json", attributions, force=force, indent=2)
    print(f"Entities compiled: {len(top_studios)} studios + {len(top_creators)} creators | baked .r565 logos/portraits: {baked_art}", flush=True)

    # Serialize `v6_entities.bin` (CSP1 kind=4):
    #   [EntityRec * entity_count (40 bytes each)]:
    #     u8 kind (0=studio, 1=creator), u8 reserved, u16 year,
    #     u16 game_count, u16 total_games,
    #     u32 game_start (index into u16 game_indices[]),
    #     u32 name_off, u32 role_pt_off, u32 role_en_off,
    #     u32 bio_pt_off, u32 bio_en_off, u32 art_off, u32 reserved2
    #   [u16 game_indices * total_links]
    #   [u16 game_to_studio[n_games] (0xFFFF=none)] + [u16 game_to_creator[n_games] (0xFFFF=none)]
    ROLE_PT = {
        "studio": "Estúdio / Publicadora", "director": "Diretor", "producer": "Produtor",
        "composer": "Compositor", "designer": "Game Designer", "programmer": "Programador",
        "artist": "Artista", "writer": "Roteirista", "creator": "Criador",
    }
    ROLE_EN = {
        "studio": "Studio / Publisher", "director": "Director", "producer": "Producer",
        "composer": "Composer", "designer": "Game Designer", "programmer": "Programmer",
        "artist": "Artist", "writer": "Writer", "creator": "Creator",
    }
    sp_ent = StrPool()
    ent_body = bytearray()
    flat_gidx: list[int] = []
    game_to_st = [0xFFFF] * n_games
    game_to_cr = [0xFFFF] * n_games

    # Two-pass reverse map: specialized studios first (TecToy, Treasure, Rare, Capcom...),
    # then giant platform holders (Sega, Nintendo) as fallback so Alien Soldier -> Treasure & Mônica -> TecToy!
    PLATFORM_HOLDERS = {"sega", "nintendo"}
    for pass_idx in (0, 1):
        for ei, ent in enumerate(all_entities):
            if ent["kind"] != 0:
                continue
            is_holder = ent["norm"] in PLATFORM_HOLDERS
            if (pass_idx == 0 and is_holder) or (pass_idx == 1 and not is_holder):
                continue
            for gi in studio_games_map[ent["norm"]]:
                if game_to_st[gi] == 0xFFFF:
                    game_to_st[gi] = ei

    for ei, ent in enumerate(all_entities):
        gstart = len(flat_gidx)
        for gi in ent["games"]:
            flat_gidx.append(gi)
            if ent["kind"] == 1 and game_to_cr[gi] == 0xFFFF:
                game_to_cr[gi] = ei
        if ent["kind"] == 1:
            for gi in creator_games_map[ent["norm"]]:
                if game_to_cr[gi] == 0xFFFF:
                    game_to_cr[gi] = ei

        rk = _clean_role(ent["role"])
        ent_body.extend(struct.pack(
            "<BBHHHIIIIIIII",
            ent["kind"], 0, ent["year"],
            len(ent["games"]), min(65535, ent["total_games"]),
            gstart,
            sp_ent.add(ent["name"]),
            sp_ent.add(ROLE_PT.get(rk, rk.title())),
            sp_ent.add(ROLE_EN.get(rk, rk.title())),
            sp_ent.add(ent["bio_pt"]),
            sp_ent.add(ent["bio_en"]),
            sp_ent.add(ent["art_mnt"]),
            n_games,
        ))
    for gi in flat_gidx:
        ent_body.extend(struct.pack("<H", gi))
    for v in game_to_st:
        ent_body.extend(struct.pack("<H", v))
    for v in game_to_cr:
        ent_body.extend(struct.pack("<H", v))
    catalog_gen = compute_catalog_gen(list(id_to_idx.keys()))
    ent_body.extend(b"CGEN" + struct.pack("<I", catalog_gen))

    entities_bin = build_csp1_pack(4, n_games, len(all_entities), len(flat_gidx), bytes(ent_body), bytes(sp_ent.buf))

    # 6. Build `v6_voices.bin` (CSP1 kind=5: 4-tab "Voz do Sofá & Bastidores" — ~96 curated magnetic stories!)
    # Tabs: 0=Golden Nuggets, 1=Humor & Hot Takes, 2=Memórias do Brasil, 3=Bastidores & Causos
    GAME_WORD_RE = re.compile(
        r"(?i)\b(game|jogo|snes|nes|famicom|super nintendo|mega drive|genesis|gba|game boy|master system|"
        r"game gear|arcade|cartridge|fita|ost|soundtrack|trilha|boss|chefe|platformer|shooter|rpg|beat.?em|"
        r"pixel|16-bit|8-bit|retro|capcom|konami|sega|nintendo|tectoy|irem|treasure|taito|sunsoft|rare|"
        r"hudson|snk|namco|port|remake|zerar|zerei|joguei|locadora|underrated|hidden gem|masterpiece)\b"
    )
    NOISE_RE = re.compile(r"(?i)(genshin|spider-man 5|dark knight|beavis|dragon city|avengers|doomsday|lasvegasgp|dsciawards|paidpartnership|twitch|giveaway)")

    voices_items: list[dict[str, Any]] = []
    tab_caps = {0: 180, 1: 180, 2: 180, 3: 180}
    tab_seen: dict[int, set[str]] = {0: set(), 1: set(), 2: set(), 3: set()}
    global_seen_tids: set[str] = set()
    global_seen_texts: set[str] = set()
    tab_counts = Counter()

    # Curate X tabs with ruthless quality & reading-value scoring (ZERO empty captions, ZERO duplicates, ZERO mid-sentence cuts!):
    #   0 = Pérolas (substantive hidden gems, dev trivia, passionate player praise — likes>=3, len>=80)
    #   1 = Humor & Debates (genuine funny_hot_take ONLY — likes>=3, zero OnThisDay trivia!)
    #   2 = Memórias do Brasil (substantive PT-BR community memories)
    #   3 = Bastidores & Segredos (verified editorial dev anecdotes + substantive community tips)
    def _x_sort_key(xp: dict[str, Any]) -> tuple[float, int]:
        vboost = 180.0 if xp["game_id"] in VERTICAL_SLICE_IDS else 0.0
        cat_boost = 90.0 if xp.get("category") in ("hidden_gem", "funny_hot_take", "brazil_memory", "tip_secret", "dev_trivia") else 0.0
        lang_boost = 45.0 if (xp.get("lang") or "").lower() in ("ja", "es", "fr") else 0.0
        likes = int(xp.get("like_count") or 0)
        # Smooth log(likes) + length richness bonus so meaty player stories beat viral 6-word image captions!
        tlen = len((xp.get("text_pt") or "").strip())
        rich = min(140.0, max(0.0, (tlen - 70) * 0.65))
        eng = 30.0 * math.log1p(likes)
        return (vboost + cat_boost + lang_boost + rich + eng, int(xp.get("quality_score") or 0))

    for xp in sorted(x_all_posts, key=_x_sort_key, reverse=True):
        gid = xp["game_id"]
        tid = str(xp.get("tweet_id") or "")
        if tid and tid in global_seen_tids:
            continue
        title = cat_by_id[gid]["title"]
        plat = cat_by_id[gid]["platform"]
        txt_pt = _trim_sentences(_clean_voice_text(xp.get("text_pt") or "", True), 410)
        txt_en = _trim_sentences(_clean_voice_text(xp.get("text_en") or "", False), 410)
        if not _is_quality_voice(txt_pt, txt_en, title, plat):
            continue
        norm_key = re.sub(r"\W+", " ", txt_pt.lower()).strip()[:65]
        if norm_key in global_seen_texts:
            continue
        if not xp.get("translated") and not GAME_WORD_RE.search(f"{txt_pt} {txt_en}"):
            continue
        cat = xp["category"]
        lang = (xp.get("lang") or "en").lower()
        likes = int(xp.get("like_count") or 0)
        target_tab = None
        if lang == "pt":
            target_tab = 2
        elif cat == "funny_hot_take" and likes >= 3:
            target_tab = 1
        elif cat == "tip_secret" and likes >= 3:
            target_tab = 3
        elif cat in ("hidden_gem", "dev_trivia") and likes >= 3:
            target_tab = 0
        elif lang in ("ja", "es", "fr") and likes >= 5:
            target_tab = 0
        elif likes >= 15:
            target_tab = 0

        if target_tab is None or gid in tab_seen[target_tab] or tab_counts[target_tab] >= tab_caps[target_tab]:
            continue
        if tid:
            global_seen_tids.add(tid)
        global_seen_texts.add(norm_key)
        tab_seen[target_tab].add(gid)
        tab_counts[target_tab] += 1
        lg_tag = lang.upper()[:2]
        ins_row = ci_by_tid.get(tid) or {}
        voices_items.append({
            "gi": id_to_idx[gid],
            "tab": target_tab,
            "likes": min(65535, likes),
            "lang": lg_tag,
            "source_post_id": tid,
            "permalink": xp.get("permalink", ""),
            "headline_pt": title,
            "headline_en": title,
            "quote_pt": txt_pt,
            "quote_en": txt_en,
            "pub_summary_pt": ins_row.get("summary_pt") or f"Comentário da comunidade ({lg_tag}) sobre {title}.",
            "pub_summary_en": ins_row.get("summary_en") or f"Community commentary ({lg_tag}) on {title}.",
            "source": f"X · Original: {lg_tag}",
        })

    # Tab 3: Also fill with verified dev anecdotes from our 605 dossiers (prioritized, sentence-trimmed up to 410 chars!)
    v6_anecdotes_pool.sort(key=lambda a: (a["priority"], len(a["quote_pt"])), reverse=True)
    for an in v6_anecdotes_pool:
        if tab_counts[3] >= tab_caps[3]:
            break
        if an["gid"] in tab_seen[3]:
            continue
        q_pt = _trim_sentences(_clean_voice_text(an["quote_pt"], True), 410)
        q_en = _trim_sentences(_clean_voice_text(an["quote_en"], False), 410)
        if len(q_pt) < 60 or not q_en:
            continue
        tab_seen[3].add(an["gid"])
        tab_counts[3] += 1
        voices_items.append({
            "gi": an["gi"],
            "tab": 3,
            "likes": 0,
            "lang": "PT",
            "headline_pt": _trim_words(an["headline_pt"], 100),
            "headline_en": _trim_words(an["headline_en"], 100),
            "quote_pt": q_pt,
            "quote_en": q_en,
            "source": "Bastidores Verificados",
        })

    # Sort voices_items by (tab, vertical_slice_first, likes desc)
    voices_items.sort(key=lambda v: (v["tab"], 0 if cat_rows[v["gi"]]["id"] in VERTICAL_SLICE_IDS else 1, -v["likes"]))

    sp_v = StrPool()
    v_body = bytearray()
    for v in voices_items:
        # VoiceRec (32 bytes): u16 game_idx, u8 tab, u8 reserved, u16 likes, u16 reserved2,
        #                      u32 lang_off, u32 hl_pt_off, u32 hl_en_off, u32 q_pt_off, u32 q_en_off, u32 src_off
        v_body.extend(struct.pack(
            "<HBBHHIIIIII",
            v["gi"], v["tab"], 0, v["likes"], 0,
            sp_v.add(v["lang"]),
            sp_v.add(v["headline_pt"]),
            sp_v.add(v["headline_en"]),
            sp_v.add(v["quote_pt"]),
            sp_v.add(v["quote_en"]),
            sp_v.add(v["source"]),
        ))
    v_body.extend(b"CGEN" + struct.pack("<I", catalog_gen))
    voices_bin = build_csp1_pack(5, 0, len(voices_items), 4, bytes(v_body), bytes(sp_v.buf))

    # Export clean GitHub-versioned JSON snapshots of Entities & Voz do Sofá so 100% of v6 knowledge is open in curator-data/!
    entities_json = [
        {
            "kind": "studio" if e["kind"] == 0 else "creator",
            "name": e["name"],
            "role": _clean_role(e["role"]),
            "year": e["year"],
            "bio_pt": e["bio_pt"],
            "bio_en": e["bio_en"],
            "total_games": e["total_games"],
            "game_ids": [cat_rows[gi]["id"] for gi in e["games"]],
            "media": e.get("media"),
        }
        for e in all_entities
    ]
    # Public GitHub voices.json stores compliant editorial summaries + source_post_id/permalink
    # (Tab 3 verified editorial anecdotes are original Curator OS content; X tabs use compliant summaries).
    voices_json = [
        {
            "game_id": cat_rows[v["gi"]]["id"],
            "tab": v["tab"],
            "likes": v["likes"],
            "orig_lang": v["lang"],
            "source_post_id": v.get("source_post_id", ""),
            "source_permalink": v.get("permalink", ""),
            "headline_pt": v["headline_pt"],
            "headline_en": v["headline_en"],
            "summary_pt": v["quote_pt"] if v["source"] == "Bastidores Verificados" else v.get("pub_summary_pt", ""),
            "summary_en": v["quote_en"] if v["source"] == "Bastidores Verificados" else v.get("pub_summary_en", ""),
            "source": v["source"],
        }
        for v in voices_items
    ]
    safe_write_json_guarded(DATA / "entities.json", entities_json, force=force, indent=2)
    safe_write_json_guarded(DATA / "voices.json", voices_json, force=force, indent=2)

    # Write packs atomically to curator-data/ & BOTH SD mirrors (/tmp/r36hd_sd + SD_CLEAN)
    for fname, blob in (("v6_entities.bin", entities_bin), ("v6_voices.bin", voices_bin)):
        atomic_write_bytes(DATA / fname, blob)
        if SD_CURATOR.is_dir():
            atomic_write_bytes(SD_CURATOR / fname, blob)
        if SD_CLEAN_CURATOR.is_dir():
            atomic_write_bytes(SD_CLEAN_CURATOR / fname, blob)
        print(f"Wrote {fname}: {len(blob):,} bytes ({len(blob)/1024:.1f} KiB)", flush=True)

    print(f"Voz do Sofá tabs: {dict(tab_counts)} (total {len(voices_items)} cards)", flush=True)
    print(f"Reverse entity coverage: {sum(1 for x in game_to_st if x != 0xFFFF)} games linked to Studio | {sum(1 for x in game_to_cr if x != 0xFFFF)} games linked to Creator", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
