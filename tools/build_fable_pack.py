#!/usr/bin/env python3
"""
tools/build_fable_pack.py — Pack ~32,200 validated Claude Fable 5.2 reactions into
a zero-RAM, mmap-backed C99 binary pack (`curator_fable_pack.bin`, format `FBL1`).

Lookup latency on R36HD MIPS32r2: < 0.05 ms (O(log N) binary search over sorted 64-bit FNV-1a keys).
Fallback: any live event not in FBL1 seamlessly falls through to our clean 8.38M PLE TinyLM.
"""
from __future__ import annotations

import csv
import gzip
import json
import re
import struct
import sys
import unicodedata
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

from studio.env_config import atomic_write_bytes, atomic_write_text

IN_JSONL = ROOT / "cache" / "couch_fable_distill" / "fable_distilled_pairs.jsonl"
IN_JSONL_GZ = ROOT / "curator-data" / "fable_distilled_pairs.jsonl.gz"
REJECTED_OUT = ROOT / "cache" / "couch_fable_distill" / "rejected_for_requeue.jsonl"
CATALOG_TSV = ROOT / "curator-data" / "catalog.tsv"
OUT_BUILD = ROOT / "build" / "curator_fable_pack.bin"
OUT_DATA = ROOT / "curator-data" / "curator_fable_pack.bin"

PT_MARKERS = {
    "voce", "nao", "que", "esse", "essa", "isso", "aqui", "agora", "jogo", "fase",
    "chefe", "vida", "controle", "locadora", "fita", "cartucho", "bora", "caralho",
    "merda", "porra", "mano", "cara", "galera", "muito", "mais", "tambem", "com",
    "para", "uma", "dos", "das", "pelo", "pela", "quem", "tudo", "sempre",
}
EN_MARKERS = {
    "you", "your", "this", "that", "with", "from", "have", "just", "here", "now",
    "game", "boss", "level", "stage", "life", "lives", "dude", "bro", "holy",
    "shit", "fuck", "fucking", "clean", "clutch", "classic", "retro", "let",
    "dont", "cant", "wont", "its", "the", "and", "for", "into", "about",
}
CROSS_FRANCHISE_GUARD = (
    "chrono trigger", "super metroid", "streets of rage", "super mario world",
    "link to the past", "castlevania", "donkey kong country", "mega man x",
    "sonic the hedgehog", "final fantasy", "earthbound", "pokemon", "top gear",
)


def check_language_match(resp: str, expected_lang: str) -> bool:
    """Reject clear PT/EN language mismatch using high-frequency word counts."""
    words = re.findall(r"[a-z]{2,}", resp.lower())
    if len(words) < 4:
        return True
    pt_hits = sum(1 for w in words if w in PT_MARKERS)
    en_hits = sum(1 for w in words if w in EN_MARKERS)
    if expected_lang == "PT" and en_hits >= 3 and pt_hits == 0:
        return False
    if expected_lang == "EN" and pt_hits >= 3 and en_hits == 0:
        return False
    return True


def check_entity_reference(resp: str, prompt_game: str) -> bool:
    """Ensure the reaction does not hallucinate a completely different flagship franchise."""
    low = resp.lower()
    g_low = prompt_game.lower()
    for other in CROSS_FRANCHISE_GUARD:
        if other in low and other not in g_low:
            # Allow explicit comparison phrases ("like Castlevania", "tipo Metroid")
            if not re.search(rf"\b(like|tipo|vibe|estilo|clone|vs|versus)\b.{{0,24}}{re.escape(other)}", low):
                return False
    return True

BANNED_CORP = [
    r"\beita\b", r"\bjoga seguro\b", r"\brespira fundo\b", r"\baplausos do sofa\b",
    r"\bajeita a postura\b", r"\bmodo sofa\b", r"\btake a deep breath\b", r"\bplay it safe\b",
]
MISMATCH_PAT = re.compile(
    r"wrong cartridge|errou de cartucho|wrong game|out of his zone|jogo errado|"
    r"cartucho errado|wrong console|errou o jogo|nao e desse jogo|out of place",
    re.I,
)


def norm_key(s: str) -> str:
    """Lowercase alphanumeric-only normalization matching C99 fbl_norm_append() bit-for-bit."""
    s = unicodedata.normalize("NFKD", str(s))
    s = "".join(ch for ch in s if not unicodedata.combining(ch))
    out = []
    for ch in s.lower():
        if ("a" <= ch <= "z") or ("0" <= ch <= "9"):
            out.append(ch)
    return "".join(out)


def fnv1a_64(s: str) -> int:
    h = 0xCBF29CE484222325
    for b in s.encode("ascii", errors="ignore"):
        h ^= b
        h = (h * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


def clean_ascii(s: str) -> str:
    s = unicodedata.normalize("NFKD", str(s))
    s = "".join(ch for ch in s if not unicodedata.combining(ch))
    s = s.replace("\u2014", "-").replace("\u2013", "-").replace("\u201c", '"').replace("\u201d", '"')
    s = s.replace("\u2018", "'").replace("\u2019", "'").replace("\u2026", "...")
    s = re.sub(r"[^\x20-\x7e]", " ", s)
    s = re.sub(r"\s+", " ", s).strip()
    return s.replace("<", "").replace(">", "").strip()


def parse_prompt_parts(prompt: str) -> tuple[str, str, str, str]:
    """Parse '<PT> Game | PLAT | <TAG> | Detail <OUT>' -> (lang, tag, game, detail)."""
    p = prompt.strip()
    lang = "PT" if p.startswith("<PT>") else "EN"
    if p.startswith("<PT>") or p.startswith("<EN>"):
        p = p[4:].strip()
    if p.endswith("<OUT>"):
        p = p[:-5].strip()
    parts = [x.strip() for x in p.split("|")]
    game = parts[0] if len(parts) >= 1 else ""
    tag = ""
    detail = ""
    for idx, seg in enumerate(parts):
        if seg.startswith("<") and seg.endswith(">"):
            tag = seg[1:-1].upper()
            if idx + 1 < len(parts):
                detail = parts[idx + 1]
            break
    return lang, tag, game, detail


def trunc_ascii(s: str, max_len: int) -> str:
    s = clean_ascii(s)
    if len(s) > max_len:
        cut = s[:max_len].rsplit(" ", 1)[0]
        s = cut if len(cut) > 16 else s[:max_len]
    return s


def load_title_aliases() -> dict[str, set[str]]:
    """Map word-truncated distillation keys <-> exact C runtime %.40s and full catalog keys."""
    amap: dict[str, set[str]] = {}
    if not CATALOG_TSV.exists():
        return amap
    with open(CATALOG_TSV, "r", encoding="utf-8", errors="ignore") as f:
        for r in csv.DictReader(f, delimiter="\t"):
            t = r.get("title") or ""
            if not t:
                continue
            variants = {
                norm_key(t),
                norm_key(t[:40]),
                norm_key(trunc_ascii(t, 44)),
                norm_key(trunc_ascii(t, 40)),
            }
            variants.discard("")
            if len(variants) <= 1:
                continue
            for v in variants:
                amap.setdefault(v, set()).update(variants)
    return amap


def load_distilled_rows() -> list[dict]:
    if IN_JSONL.is_file():
        with open(IN_JSONL, "r", encoding="utf-8") as f:
            return [json.loads(l) for l in f if l.strip()]
    if IN_JSONL_GZ.is_file():
        with gzip.open(IN_JSONL_GZ, "rt", encoding="utf-8") as f:
            return [json.loads(l) for l in f if l.strip()]
    raise FileNotFoundError(
        f"Missing Fable distilled corpus at {IN_JSONL} or {IN_JSONL_GZ}. Refusing to build empty pack."
    )


def main() -> int:
    rows = load_distilled_rows()
    alias_map = load_title_aliases()
    entries: list[tuple[int, str]] = []
    skipped = {"trunc": 0, "short": 0, "corp": 0, "mismatch": 0, "bad_prompt": 0, "lang_bleed": 0, "wrong_entity": 0}
    rejected_rows: list[dict] = []
    kept_pairs = 0
    seen_exact = set()

    def _reject(row: dict, reason: str) -> None:
        skipped[reason] += 1
        rejected_rows.append({"pid": row.get("pid"), "reason": reason, "prompt": row.get("prompt"), "response": row.get("response")})

    for r in rows:
        resp = clean_ascii(r["response"])
        if len(resp) < 26 or len(resp) > 124:
            _reject(r, "short")
            continue
        if not resp.endswith((".", "!", "?", '"', "'")):
            _reject(r, "trunc")
            continue
        low = resp.lower()
        if any(re.search(pat, low) for pat in BANNED_CORP):
            _reject(r, "corp")
            continue
        if MISMATCH_PAT.search(resp):
            _reject(r, "mismatch")
            continue

        lang, tag, game, detail = parse_prompt_parts(r["prompt"])
        if not tag or not game:
            _reject(r, "bad_prompt")
            continue
        if not check_language_match(resp, lang):
            _reject(r, "lang_bleed")
            continue
        if tag != "NEXT" and not check_entity_reference(resp, game):
            _reject(r, "wrong_entity")
            continue

        ng = norm_key(game)
        nd = norm_key(detail)
        if not ng:
            _reject(r, "bad_prompt")
            continue

        kept_pairs += 1
        game_keys = {ng} | alias_map.get(ng, set())
        for gk in game_keys:
            # Exact detail key (used for ACH, BOSS, ZONE, and exact detail match)
            if nd:
                k1 = f"{lang}|{tag}|{gk}|{nd}"
                h1 = fnv1a_64(k1)
                if (h1, resp) not in seen_exact:
                    seen_exact.add((h1, resp))
                    entries.append((h1, resp))

            # Game+Category key for START, LIFE, QUIET, NEXT (where detail is generic hook or HP state;
            # for NEXT, `game` is already "SrcGame -> DstGame"!)
            if tag in ("START", "LIFE", "QUIET", "NEXT"):
                k2 = f"{lang}|{tag}|{gk}"
                h2 = fnv1a_64(k2)
                if (h2, resp) not in seen_exact:
                    seen_exact.add((h2, resp))
                    entries.append((h2, resp))

    # Deduplicate strings in string pool so shared K1/K2 entries pay zero duplicate bytes!
    entries.sort(key=lambda x: x[0])
    str_pool = bytearray()
    str_off_map: dict[str, int] = {}
    packed_idx = bytearray()
    for h, resp in entries:
        off = str_off_map.get(resp)
        if off is None:
            off = len(str_pool)
            str_off_map[resp] = off
            str_pool.extend(resp.encode("ascii") + b"\x00")
        packed_idx.extend(struct.pack("<QI", h, off))

    hdr = struct.pack("<4sIII", b"FBL1", 1, len(entries), len(str_pool))
    blob = hdr + packed_idx + str_pool

    atomic_write_bytes(OUT_BUILD, bytes(blob))
    atomic_write_bytes(OUT_DATA, bytes(blob))
    if rejected_rows and REJECTED_OUT.parent.is_dir():
        atomic_write_text(
            REJECTED_OUT,
            "\n".join(json.dumps(x, ensure_ascii=False) for x in rejected_rows) + "\n",
        )

    print(
        f"Built curator_fable_pack.bin (FBL1): {kept_pairs} clean Fable 5.2 lines -> "
        f"{len(entries)} indexed keys | {len(str_off_map)} unique strings | "
        f"{len(blob) / (1024 * 1024):.2f} MB (skipped={skipped})"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
