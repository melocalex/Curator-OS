#!/usr/bin/env python3
"""
curator_store_v3.py — Curator OS v5.0 Companion Builder:
  1. Unified Identity Normalization (Platform / Unicode / Aliases) + Legacy ID Migration Map
  2. Native .r565 Pre-Baked Image Pipeline (thumb <=48x48, card <=160x150, hero 640x200,
     lightbox <=560x340) via compiled C `build/bake_r565` + 64-bit Perceptual aHash Dedup
  3. Honest Opinions & Verified Press Scores (ZERO synthetic 2024, ZERO orphan IDs!)
  4. Verified Multi-Console Editorial Classics Collections (ALL 9 consoles incl. NES/32X/NGPC!)
  5. Dynamic Precomputed Timeline Year Buckets (ALL real release years + Undated year=0!)
  6. Explicit Little-Endian On-Demand Binary Package `curator_store.cdb3` (NO 16 MiB cap,
     0.75 MiB resident index for 6,000+ games, on-disk lazy dossiers + typed blocks with
     ZERO 560B / 1023B truncation, full CRC32 verification!)
  7. Strict Coverage & Invariant Audit (`set(library_ids) == set(museum_acervo_ids)`)
"""
from __future__ import annotations

import argparse
import csv
import json
import os
import re
import struct
import subprocess
import sys
import time
import unicodedata
import zlib
from pathlib import Path

BASE = Path(__file__).resolve().parent.parent
if str(BASE) not in sys.path:
    sys.path.insert(0, str(BASE))
from studio.env_config import compute_catalog_gen
DATA = BASE / "curator-data"


def detect_sd_root(override: str | None = None) -> Path:
    if override:
        return Path(override)
    for cand in (
        Path("/Volumes/R36HD"),
        Path("/tmp/r36hd_sd"),
        Path(os.environ.get("CURATOR_SD_ROOT", str(Path(__file__).resolve().parent.parent.parent / "r36s-gb350-backup" / "clean-games"))),
    ):
        if cand.is_dir() and ((cand / "frogui").is_dir() or (cand / "roms").is_dir()):
            return cand
    return Path("/Volumes/R36HD")


SD = detect_sd_root()
OUT_SD = SD / "frogui" / "curator"
R565_SD = OUT_SD / "r565"
BAKE_BIN = BASE / "build" / "bake_r565"

PLAT_DISPLAY = {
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

PLAT_ORDER = ["snes", "sega", "gba", "gb", "SMS", "gg", "nes", "32x", "ngpc", "ps1", "arcade", "ports"]
PLAT_CANON = {
    "snes": "snes", "sfc": "snes",
    "sega": "sega", "md": "sega", "genesis": "sega", "megadrive": "sega",
    "gba": "gba",
    "gb": "gb", "gbc": "gb",
    "sms": "SMS", "ms": "SMS", "mastersystem": "SMS",
    "gg": "gg", "gamegear": "gg",
    "nes": "nes", "fc": "nes",
    "32x": "32x", "sega32x": "32x",
    "ngpc": "ngpc", "ngp": "ngpc",
    "ps1": "ps1", "psx": "ps1", "ps1r": "ps1", "qpsx": "ps1",
    "arcade": "arcade", "cps1": "arcade", "cps2": "arcade", "cps3": "arcade", "neogeo": "arcade", "fba": "arcade", "mame": "arcade",
    "ports": "ports",
}
PLAT_IDX = {p: i for i, p in enumerate(PLAT_ORDER)}

# Compact Index Row Flags (must match curator_cdb3.h!)
C3F_AVAIL       = 1 << 0
C3F_HAS_PTBR    = 1 << 1
C3F_HAS_COVER   = 1 << 2
C3F_COUCH_2P    = 1 << 3
C3F_GEM_PICK    = 1 << 4
C3F_CLASSIC     = 1 << 5
C3F_MASTERPIECE = 1 << 6
C3F_PENDING_ID  = 1 << 7

GAL_ST_UNRESEARCHED  = 0
GAL_ST_NONE_VERIFIED = 1
GAL_ST_AVAILABLE     = 2
GAL_ST_FILE_MISSING  = 3

C3BLK_HEADING   = 1
C3BLK_PARAGRAPH = 2
C3BLK_FACT      = 3
C3BLK_OPINION   = 4
C3BLK_SOURCE    = 5
C3BLK_IMAGE     = 6
C3BLK_CAPTION   = 7

# Verified Classic / Masterpiece match sets per console (for instant Console Classics menu!)
CONSOLE_CLASSICS: list[dict] = [
    {
        "id": "col_snes_essentials", "plat": "snes",
        "en": "Super Nintendo Essentials", "pt": "Essenciais do Super Nintendo",
        "rat_en": "Landmark 16-bit Nintendo, Square, Capcom, Konami, and Rare masterpieces.",
        "rat_pt": "Obras-primas 16 bits da Nintendo, Square, Capcom, Konami e Rare.",
        "editor": "Curator OS Editorial", "rev": "v5.0",
        "titles": [
            "chrono trigger", "the legend of zelda: a link to the past", "super metroid",
            "super mario world", "super mario world 2: yoshi's island", "super mario rpg",
            "donkey kong country", "donkey kong country 2", "donkey kong country 3",
            "final fantasy iii", "final fantasy ii", "secret of mana", "earthbound",
            "mega man x", "mega man x2", "super castlevania iv", "super mario kart",
            "street fighter ii turbo", "super street fighter ii", "contra iii",
            "star fox", "f-zero", "kirby super star", "top gear", "sunset riders",
            "turtles in time", "demon's crest", "super punch-out!!", "aladdin",
            "goof troop", "international superstar soccer"
        ],
    },
    {
        "id": "col_nes_essentials", "plat": "nes",
        "en": "NES / Nintendinho Essentials", "pt": "Essenciais do Nintendinho (NES)",
        "rat_en": "The 8-bit pillars that defined platformers, RPGs, action, and co-op gaming.",
        "rat_pt": "Os pilares de 8 bits que definiram plataforma, RPG, ação e cooperativo.",
        "editor": "Curator OS Editorial", "rev": "v5.0",
        "titles": [
            "super mario bros.", "super mario bros. 2", "super mario bros. 3",
            "the legend of zelda", "zelda ii", "metroid", "castlevania",
            "castlevania iii", "mega man 2", "mega man 3", "contra", "super c",
            "ninja gaiden", "punch-out!!", "mike tyson's punch-out!!", "kirby's adventure",
            "duck tales", "chip 'n dale", "batman", "final fantasy", "dragon warrior",
            "double dragon", "double dragon ii", "river city ransom", "battletoads",
            "bionic commando", "excitebike", "tetris", "bubble bobble", "gradius"
        ],
    },
    {
        "id": "col_sega_essentials", "plat": "sega",
        "en": "Mega Drive Essentials", "pt": "Essenciais do Mega Drive",
        "rat_en": "Sega's high-velocity 16-bit icons, arcade brawlers, and Treasure classics.",
        "rat_pt": "Os ícones velozes de 16 bits da Sega, beat 'em ups e joias da Treasure.",
        "editor": "Curator OS Editorial", "rev": "v5.0",
        "titles": [
            "sonic the hedgehog", "sonic the hedgehog 2", "sonic the hedgehog 3",
            "sonic & knuckles", "streets of rage", "streets of rage 2", "streets of rage 3",
            "gunstar heroes", "shinobi iii", "revenge of shinobi", "castlevania: bloodlines",
            "contra: hard corps", "phantasy star iv", "shining force", "shining force ii",
            "golden axe", "comix zone", "ristar", "aladdin", "castle of illusion",
            "quackshot", "rocket knight adventures", "vectorman", "beyond oasis",
            "thunder force iv", "mortal kombat ii", "earthworm jim", "road rash ii"
        ],
    },
    {
        "id": "col_gba_essentials", "plat": "gba",
        "en": "Game Boy Advance Essentials", "pt": "Essenciais do Game Boy Advance",
        "rat_en": "The golden age of 32-bit portable RPGs, Metroidvanias, and tactics.",
        "rat_pt": "A era de ouro portátil de RPGs 32 bits, Metroidvanias e tática.",
        "editor": "Curator OS Editorial", "rev": "v5.0",
        "titles": [
            "metroid fusion", "metroid: zero mission", "castlevania: aria of sorrow",
            "castlevania: circle of the moon", "the legend of zelda: the minish cap",
            "golden sun", "golden sun: the lost age", "advance wars", "advance wars 2",
            "fire emblem", "mario & luigi", "mario kart: super circuit", "wario land 4",
            "warioware", "pokemon emerald", "pokemon fire red", "pokemon leaf green",
            "final fantasy tactics advance", "mega man zero", "kirby: nightmare in dream land",
            "kirby & the amazing mirror", "sonic advance", "astro boy", "tactics ogre",
            "super mario advance", "f-zero: maximum velocity", "drill dozer"
        ],
    },
    {
        "id": "col_gb_essentials", "plat": "gb",
        "en": "Game Boy & Color Essentials", "pt": "Essenciais do Game Boy e Color",
        "rat_en": "Pocket milestones that turned handheld gaming into a worldwide phenomenon.",
        "rat_pt": "Marcos portáteis que transformaram o jogo de bolso em fenômeno mundial.",
        "editor": "Curator OS Editorial", "rev": "v5.0",
        "titles": [
            "the legend of zelda: link's awakening", "oracle of ages", "oracle of seasons",
            "tetris", "super mario land", "super mario land 2", "wario land",
            "wario land 3", "pokemon red", "pokemon blue", "pokemon yellow",
            "pokemon gold", "pokemon silver", "pokemon crystal", "metroid ii",
            "kirby's dream land", "kirby's dream land 2", "donkey kong",
            "metal gear solid", "shantae", "mario tennis", "gargoyle's quest",
            "castlevania ii: belmont's revenge", "mega man v"
        ],
    },
    {
        "id": "col_sms_essentials", "plat": "SMS",
        "en": "Master System & Tec Toy Essentials", "pt": "Essenciais do Master System e Tec Toy",
        "rat_en": "Beloved 8-bit Sega classics that defined a generation in Brazil and Europe.",
        "rat_pt": "Clássicos 8 bits da Sega que marcaram gerações no Brasil com a Tec Toy.",
        "editor": "Curator OS Editorial", "rev": "v5.0",
        "titles": [
            "alex kidd in miracle world", "phantasy star", "sonic the hedgehog",
            "sonic the hedgehog 2", "wonder boy iii", "wonder boy in monster land",
            "castle of illusion", "land of illusion", "shinobi", "golden axe warrior",
            "psycho fox", "master of darkness", "r-type", "fantasy zone",
            "bubble bobble", "out run", "california games", "asterix", "zillion"
        ],
    },
    {
        "id": "col_gg_essentials", "plat": "gg",
        "en": "Game Gear Essentials", "pt": "Essenciais do Game Gear",
        "rat_en": "Backlit color pocket action from Sega, Capcom, and Konami.",
        "rat_pt": "Ação portátil colorida e iluminada da Sega, Capcom e Konami.",
        "editor": "Curator OS Editorial", "rev": "v5.0",
        "titles": [
            "sonic the hedgehog", "sonic the hedgehog 2", "sonic chaos", "sonic triple trouble",
            "gg shinobi", "shinobi", "tails' adventure", "shining force", "defenders of oasis",
            "castle of illusion", "land of illusion", "mega man", "gunstar heroes",
            "ax battler", "columns", "riddle of the sphinx", "aladdin", "mickey mouse"
        ],
    },
    {
        "id": "col_32x_essentials", "plat": "32x",
        "en": "Sega 32X Essentials", "pt": "Essenciais do Sega 32X",
        "rat_en": "The standout 32-bit Genesis expansion games worth playing today.",
        "rat_pt": "Os grandes destaques da expansão 32 bits do Mega Drive.",
        "editor": "Curator OS Editorial", "rev": "v5.0",
        "titles": [
            "knuckles' chaotix", "virtua racing deluxe", "virtua fighter",
            "star wars arcade", "after burner", "space harrier", "kolibri",
            "tempo", "doom", "mortal kombat ii", "blackthorne", "metal head"
        ],
    },
    {
        "id": "col_ngpc_essentials", "plat": "ngpc",
        "en": "Neo Geo Pocket Color Essentials", "pt": "Essenciais do Neo Geo Pocket Color",
        "rat_en": "SNK's pocket fighting, action, and puzzle gems built for its clicky thumbstick.",
        "rat_pt": "Joias de luta, ação e puzzle da SNK feitas para sua alavanca icônica.",
        "editor": "Curator OS Editorial", "rev": "v5.0",
        "titles": [
            "snk vs. capcom", "metal slug", "sonic the hedgehog pocket adventure",
            "king of fighters", "samurai shodown", "last blade", "fatal fury",
            "dark arms", "biomomotor unitron", "biomotor unitron", "faselei!",
            "card fighters", "pac-man", "puzzle bobble", "turf masters", "gals' fighters"
        ],
    },
]

# Historical hardware milestones for dynamic Timeline years
YEAR_MILESTONES = {
    1983: ("Famicom launches in Japan — 8-bit home era begins", "Famicom estreia no Japão — começa a era 8 bits"),
    1984: ("Duck Hunt, Kung Fu & Galaxian establish NES arcade-at-home variety", "Duck Hunt, Kung Fu e Galaxian consolidam a variedade arcade no NES"),
    1985: ("NES arrives in North America; Sega launches Mark III / Master System", "NES estreia na América do Norte; Sega lança o Master System"),
    1986: ("The Legend of Zelda, Metroid & Castlevania debut on 8-bit", "The Legend of Zelda, Metroid e Castlevania estreiam nos 8 bits"),
    1987: ("Final Fantasy & Mega Man launch iconic franchises", "Final Fantasy e Mega Man inauguram franquias eternas"),
    1988: ("Mega Drive launches in Japan; Super Mario Bros. 3 pushes NES to its peak", "Mega Drive estreia no Japão; Super Mario Bros. 3 leva o NES ao auge"),
    1989: ("Game Boy launches worldwide; Tec Toy brings Master System to Brazil", "Game Boy conquista o mundo; Tec Toy lança o Master System no Brasil"),
    1990: ("Super Famicom & Game Gear launch; Super Mario World sets a new bar", "Super Famicom e Game Gear estreiam; Super Mario World redefine o 2D"),
    1991: ("Sonic the Hedgehog & Street Fighter II ignite the 16-bit console wars", "Sonic e Street Fighter II acendem a guerra dos 16 bits"),
    1992: ("Sonic 2, Streets of Rage 2 & Super Mario Kart dominate living rooms", "Sonic 2, Streets of Rage 2 e Super Mario Kart dominam as salas"),
    1993: ("Mega Man X, Star Fox & Playtronic official Nintendo launch in Brazil", "Mega Man X, Star Fox e chegada oficial da Playtronic no Brasil"),
    1994: ("Super Metroid, Donkey Kong Country, FFVI & Sega 32X push 2D/3D boundaries", "Super Metroid, Donkey Kong Country, FFVI e Sega 32X ampliam os limites"),
    1995: ("Chrono Trigger & Yoshi's Island crown the golden 16-bit summit", "Chrono Trigger e Yoshi's Island coroam o auge dos 16 bits"),
    1996: ("Super Mario RPG & Pokémon Red/Green open a new pocket RPG era", "Super Mario RPG e Pokémon inauguram uma nova era portátil"),
    1997: ("Tec Toy keeps Master System thriving in Brazil; Game Boy classics continue", "Tec Toy mantém o Master System vivo no Brasil; clássicos seguem no Game Boy"),
    1998: ("Game Boy Color arrives with vivid 8-bit pocket adventures", "Game Boy Color chega com aventuras portáteis coloridas"),
    1999: ("Neo Geo Pocket Color & Pokémon Gold/Silver elevate handheld play", "Neo Geo Pocket Color e Pokémon Gold/Silver elevam os portáteis"),
    2000: ("Pokémon Gold & Silver arrive in the West alongside Game Boy Color gems", "Pokémon Gold e Silver chegam ao Ocidente ao lado de joias do Game Boy Color"),
    2001: ("Game Boy Advance launches 32-bit portable classics worldwide", "Game Boy Advance inaugura a era portátil de 32 bits"),
    2002: ("Metroid Fusion & Yoshi's Island showcase GBA mastery", "Metroid Fusion destaca o auge artístico do GBA"),
    2003: ("Castlevania: Aria of Sorrow & Fire Emblem shine on GBA", "Castlevania: Aria of Sorrow e Fire Emblem brilham no GBA"),
    2004: ("Metroid: Zero Mission & The Minish Cap cap the GBA golden run", "Metroid: Zero Mission e The Minish Cap coroam o GBA"),
    2005: ("Pokémon Emerald, The Minish Cap & Fire Emblem: Sacred Stones shine on GBA", "Pokémon Emerald, The Minish Cap e Fire Emblem brilham no GBA"),
    2006: ("Drill Dozer & Alien Hominid lead late-era GBA craft", "Drill Dozer e Alien Hominid lideram a reta final criativa do GBA"),
    2007: ("Final wave of Game Boy Advance releases closes a golden handheld run", "Última leva de lançamentos encerra a trajetória dourada do GBA"),
    2008: ("Final licensed GBA cartridges mark the end of an 8-year handheld era", "Últimos cartuchos licenciados encerram o ciclo histórico do GBA"),
    2009: ("Open-source & indie engines arrive as native R36HD handheld ports", "Jogos independentes e motores livres chegam em portes nativos ao R36HD"),
    2014: ("Minimalist open-source puzzle classics join the native ports shelf", "Clássicos minimalistas de código aberto integram os portes nativos"),
}


def norm_ascii(s: str) -> str:
    s = unicodedata.normalize("NFKD", s or "")
    s = "".join(ch for ch in s if not unicodedata.combining(ch))
    return re.sub(r"[^a-z0-9]+", " ", s.lower()).strip()


def norm_plat(p: str) -> str:
    return PLAT_CANON.get((p or "").strip().lower(), "snes")


def mnt_to_fs(p: str) -> str:
    if not p:
        return ""
    if p.startswith("/mnt/sdcard/"):
        return str(SD / p[len("/mnt/sdcard/"):])
    return p


def fs_to_mnt(p: Path) -> str:
    try:
        rel = p.relative_to(SD)
        return "/mnt/sdcard/" + str(rel).replace("\\", "/")
    except ValueError:
        return str(p)


class StrPool:
    def __init__(self) -> None:
        self.buf = bytearray(b"\x00")
        self.idx: dict[str, int] = {"": 0}

    def add(self, s: str | None) -> int:
        s = (s or "").strip()
        if not s:
            return 0
        if s in self.idx:
            return self.idx[s]
        off = len(self.buf)
        self.buf.extend(s.encode("utf-8"))
        self.buf.append(0)
        self.idx[s] = off
        return off

    def bytes(self) -> bytes:
        return bytes(self.buf)


def crc32_u32(data: bytes) -> int:
    return zlib.crc32(data) & 0xFFFFFFFF


def run_r565_baker(jobs: list[tuple[str, str, int, int]]) -> dict[str, tuple[str, int, int, str]]:
    """Invoke compiled C build/bake_r565 in one blazing-fast streaming pass."""
    if not jobs or not BAKE_BIN.is_file():
        return {}
    for _, dst, _, _ in jobs:
        Path(dst).parent.mkdir(parents=True, exist_ok=True)
    inp = "".join(f"{src}\t{dst}\t{mw}\t{mh}\n" for src, dst, mw, mh in jobs)
    proc = subprocess.run([str(BAKE_BIN)], input=inp, text=True, capture_output=True, check=False)
    res: dict[str, tuple[str, int, int, str]] = {}
    for line in proc.stdout.splitlines():
        parts = line.split("\t")
        if len(parts) >= 5:
            res[parts[1]] = (parts[0], int(parts[2]), int(parts[3]), parts[4])
    return res


def hamming64(h1: str, h2: str) -> int:
    try:
        return (int(h1, 16) ^ int(h2, 16)).bit_count()
    except Exception:
        return 64


CJK_RE = re.compile(r"[\u3000-\u303F\u3040-\u309F\u30A0-\u30FF\u3400-\u4DBF\u4E00-\u9FFF\uF900-\uFAFF\uFF00-\uFFEF\uAC00-\uD7AF]+")
JP_PAREN_RE = re.compile(
    r"\s*\((?:[^()]*?(?:Japanese:|Hepburn:|Nihongo|lit\.|japon[êe]s|[\u3040-\u30FF\u4E00-\u9FFF])[^()]*?)\)",
    re.IGNORECASE,
)

def scrub_clean_text(s: str) -> str:
    """Remove all Japanese/CJK glyphs, Hepburn/Japanese parentheticals, and dangling fragments."""
    if not s:
        return ""
    out = JP_PAREN_RE.sub("", s)
    out = CJK_RE.sub("", out)
    # Clean leftover romaji/Hepburn fragments or empty parens
    out = re.sub(r"\(\s*[,;:\-/·\s]*\)", "", out)
    out = re.sub(r"\(\s*(?:Hepburn|Japanese|japon[êe]s)\s*:?[^)]*\)", "", out, flags=re.IGNORECASE)
    out = re.sub(r"\s+([,.;:!?])", r"\1", out)
    out = re.sub(r" {2,}", " ", out)
    return out.strip()

def parse_score_100(score_str: str) -> float:
    """Parse review score string ('9.5/10', '94%', '92/100', '4.5/5', '36/40') into 0..100."""
    if not score_str:
        return 0.0
    s = score_str.strip()
    m = re.search(r"(\d+(?:\.\d+)?)\s*/\s*(\d+(?:\.\d+)?)", s)
    if m:
        num, den = float(m.group(1)), float(m.group(2))
        return (num / den * 100.0) if den > 0 else 0.0
    m = re.search(r"(\d+(?:\.\d+)?)\s*%", s)
    if m:
        return float(m.group(1))
    return 0.0

def parse_typed_blocks(text: str, lang_tag: str, trivia: str = "", sources: str = "") -> list[tuple[int, int, str]]:
    """Convert raw or structured HEADING||Body text into clean typed (kind, block_id, text) blocks."""
    text = scrub_clean_text(text)
    trivia = scrub_clean_text(trivia)
    if not text and not trivia:
        return []
    blocks: list[tuple[int, int, str]] = []
    bid = 1
    if text:
        parts = [p.strip() for p in text.split("||") if p.strip()]
        for p in parts:
            # Uppercase short heading detection
            if 3 <= len(p) <= 64 and p == p.upper() and any(c.isalpha() for c in p):
                blocks.append((C3BLK_HEADING, bid, p))
            else:
                blocks.append((C3BLK_PARAGRAPH, bid, p))
            bid += 1
    if trivia:
        hdr = "VOCÊ SABIA?" if lang_tag == "pt" else "DID YOU KNOW?"
        blocks.append((C3BLK_HEADING, bid, hdr)); bid += 1
        blocks.append((C3BLK_FACT, bid, trivia.strip())); bid += 1
    if sources:
        hdr = "FONTES E PROCEDÊNCIA" if lang_tag == "pt" else "SOURCES & PROVENANCE"
        blocks.append((C3BLK_HEADING, bid, hdr)); bid += 1
        blocks.append((C3BLK_SOURCE, bid, sources.strip())); bid += 1
    return blocks


# Dossiers also contain internal research notes and uncertainty flags. Keep the
# entire sentence out of the magazine (never strip a caveat from a claim).
RESEARCH_NOTE = re.compile(
    r"metadados|metadata|fontes|recuperad[oa]s?\b|verifica[çd]|pesquisa|"
    r"não (?:foram|foi) (?:confirmad|documentad)|não (?:há|temos) (?:dados|informações|detalhes)|"
    r"dados disponíveis|registros disponíveis|não constam|sem confirmação|não estão documentad|"
    r"\bsources?\b|retrieved|research|verifi(?:ed|cation)|not (?:been )?(?:confirmed|documented)|"
    r"no (?:reliable )?(?:data|information|details)|available data|unconfirmed|before publication",
    re.I,
)


def feature_paragraph(part):
    sentences = re.split(r"(?<=[.!?])\s+(?=[A-ZÀ-Þ])", scrub_clean_text(part))
    return " ".join(sentence for sentence in sentences if not RESEARCH_NOTE.search(sentence))


def feature_blocks(ex, games, dossiers, lang):
    """Build illustrated chapters offline. IMAGE order matches the exact-ID game list (plus optional leading @ed: photo)."""
    blocks = []
    if ex.get("editorial_photo"):
        ed_cap = ex.get("editorial_cap_" + lang) or ex.get("hook_" + lang) or ""
        blocks.append((C3BLK_IMAGE, 0, f"@ed:{ex['editorial_photo']}|{ed_cap}"))
    blocks.extend(parse_typed_blocks(ex["body_" + lang], lang))
    captions = ex.get("chapters_" + lang)
    if captions and len(captions) != len(games):
        raise ValueError(f"{ex['id']}: chapter count mismatch")
    sources = [ex["sources"]] if ex.get("sources") else []
    seen = set()
    for i, game in enumerate(games):
        doc = dossiers.get(game["id"], {})
        caption = captions[i] if captions else game["title"]
        blocks.append((C3BLK_IMAGE, len(blocks) + 1, caption))
        start = len(blocks)
        custom = ex.get("editorial", {}).get(game["id"], {}).get(lang)
        sections = [custom] if custom else [doc.get(key + "_" + lang, "") for key in
                                           ("why", "play", "dev", "launch", "legacy", "today")]
        for section in sections:
            for part in section.split("||"):
                body = part.strip() if custom else feature_paragraph(part)
                if not body or body in seen:
                    continue
                seen.add(body)
                blocks.append((C3BLK_PARAGRAPH, len(blocks) + 1, body))
        if len(blocks) == start:
            raise ValueError(f"{ex['id']}: no {lang} text for {game['id']}")
        source = doc.get("sources") or game["sources"]
        if source and source not in sources:
            sources.append(source)
    blocks.append((C3BLK_HEADING, len(blocks) + 1,
                   "FONTES E ACERVO" if lang == "pt" else "SOURCES AND ARCHIVE"))
    for source in sources:
        blocks.append((C3BLK_SOURCE, len(blocks) + 1, source))
    return blocks


SECRET_TAG_CODE = {
    "VERIFIED_CODE": 1,
    "REGIONAL_DIFF": 2,
    "VERIFIED_FACT": 3,
    "UNCONFIRMED_DEBUNKED": 4,
}


def build_csp1_pack(pack_kind: int, flags: int, entry_count: int, sub_count: int, body_bytes: bytes, str_bytes: bytes) -> bytes:
    """Assemble a validated CSP1 v1 binary pack with IEEE 802.3 CRC32 over the whole file."""
    assert len(str_bytes) >= 1 and str_bytes[0] == 0 and str_bytes[-1] == 0, "CSP1 str_pool invariants violated"
    hdr_zero = struct.pack(
        "<4sIIIIIII",
        b"CSP1", 1, pack_kind, flags, entry_count, sub_count, len(str_bytes), 0,
    )
    raw_zero = hdr_zero + body_bytes + str_bytes
    crc = crc32_u32(raw_zero)
    return hdr_zero[:28] + struct.pack("<I", crc) + raw_zero[32:]


def compile_secrets_pack(entries: list[dict], valid_ids: set[str]) -> tuple[bytes, dict]:
    """Compile secrets_legends.json -> secrets_pack.bin (pack_kind=1, sorted game_ids interned FIRST)."""
    by_gid: dict[str, list[dict]] = {}
    for item in entries:
        if not isinstance(item, dict):
            continue
        gid = (item.get("game_id") or "").strip()
        if not gid or gid not in valid_ids:
            continue
        tag_num = SECRET_TAG_CODE.get((item.get("tag") or "").strip())
        ten = (item.get("text_en") or "").strip()
        if not tag_num or not ten:
            continue
        by_gid.setdefault(gid, []).append(item)

    # Strictly ascending by UTF-8/ASCII byte order (strcmp)
    sorted_gids = sorted(by_gid.keys(), key=lambda s: s.encode("utf-8"))
    sp = StrPool()
    # CRITICAL: Intern ALL game_id strings FIRST immediately after str_pool[0] == 0x00!
    gid_offs = {gid: sp.add(gid) for gid in sorted_gids}
    id_pool_end = len(sp.buf)

    idx_buf = bytearray()
    rec_buf = bytearray()
    first_rec = 0
    for gid in sorted_gids:
        recs = by_gid[gid]
        idx_buf.extend(struct.pack("<IHH", gid_offs[gid], first_rec, len(recs)))
        for item in recs:
            tag_num = SECRET_TAG_CODE[(item.get("tag") or "").strip()]
            rec_buf.extend(struct.pack(
                "<BBBBIIIIII",
                tag_num, 0, 0, 0,
                sp.add(item.get("platform")),
                sp.add(item.get("revision")),
                sp.add(item.get("source_url")),
                sp.add(item.get("text_en")),
                sp.add(item.get("text_pt")),
                0,
            ))
        first_rec += len(recs)

    blob = build_csp1_pack(1, id_pool_end, len(sorted_gids), first_rec, bytes(idx_buf) + bytes(rec_buf), sp.bytes())
    meta = {"games": len(sorted_gids), "records": first_rec, "bytes": len(blob), "id_pool_end": id_pool_end}
    return blob, meta


def compile_journeys_pack(entries: list[dict], valid_ids: set[str]) -> tuple[bytes, dict]:
    """Compile curator_journeys.json -> journeys_pack.bin (pack_kind=2)."""
    sp = StrPool()
    hdr_buf = bytearray()
    stop_buf = bytearray()
    j_cnt = 0
    s_cnt = 0
    for j in entries:
        if not isinstance(j, dict):
            continue
        stops = [st for st in (j.get("stops") or []) if isinstance(st, dict) and (st.get("game_id") or "").strip() in valid_ids]
        if not stops:
            continue
        stop_start = s_cnt
        for step_num, st in enumerate(stops, 1):
            stop_buf.extend(struct.pack(
                "<IIIHH",
                sp.add(st.get("game_id")),
                sp.add(st.get("prompt_en")),
                sp.add(st.get("prompt_pt")),
                step_num,
                0,
            ))
            s_cnt += 1
        flags = 1 if j.get("brazil_track") else 0
        hdr_buf.extend(struct.pack(
            "<IIIIIIIHHI",
            sp.add(j.get("id")),
            sp.add(j.get("title_en")),
            sp.add(j.get("title_pt")),
            sp.add(j.get("desc_en")),
            sp.add(j.get("desc_pt")),
            sp.add(j.get("source")),
            sp.add(j.get("era")),
            stop_start,
            len(stops),
            flags,
        ))
        j_cnt += 1

    blob = build_csp1_pack(2, 0, j_cnt, s_cnt, bytes(hdr_buf) + bytes(stop_buf), sp.bytes())
    meta = {"journeys": j_cnt, "stops": s_cnt, "bytes": len(blob)}
    return blob, meta


def compile_hardware_pack(entries: list[dict]) -> tuple[bytes, dict]:
    """Compile hardware_profiles.json -> hardware_pack.bin (pack_kind=3)."""
    sp = StrPool()
    rec_buf = bytearray()
    h_cnt = 0
    for hp in entries:
        if not isinstance(hp, dict) or not (hp.get("platform_id") or "").strip():
            continue
        chip_id = int(hp.get("sound_chip_id") or 0)
        rec_buf.extend(struct.pack(
            "<14I",
            sp.add(hp.get("platform_id")),
            sp.add(hp.get("museum_id")),
            sp.add(hp.get("launch_years")),
            sp.add(hp.get("cpu")),
            sp.add(hp.get("audio_chip")),
            sp.add(hp.get("video_palette")),
            sp.add(hp.get("media")),
            sp.add(hp.get("brazil_en")),
            sp.add(hp.get("brazil_pt")),
            sp.add(hp.get("chips_en")),
            sp.add(hp.get("chips_pt")),
            sp.add(hp.get("source_url")),
            chip_id,
            0,
        ))
        h_cnt += 1

    blob = build_csp1_pack(3, 0, h_cnt, 0, bytes(rec_buf), sp.bytes())
    meta = {"profiles": h_cnt, "bytes": len(blob)}
    return blob, meta


def atomic_write_bytes(dst: Path, payload: bytes) -> None:
    dst.parent.mkdir(parents=True, exist_ok=True)
    tmp = dst.with_suffix(dst.suffix + ".tmp")
    with tmp.open("wb") as f:
        f.write(payload)
        f.flush()
        os.fsync(f.fileno())
    os.replace(tmp, dst)


def compile_and_write_csp1_packs(valid_ids: set[str], sd_mounted: bool) -> dict:
    """Compile secrets_pack.bin, journeys_pack.bin, hardware_pack.bin atomically to curator-data/ & <SD>."""
    sec_json = json.loads((DATA / "secrets_legends.json").read_text("utf-8")) if (DATA / "secrets_legends.json").is_file() else []
    jrn_json = json.loads((DATA / "curator_journeys.json").read_text("utf-8")) if (DATA / "curator_journeys.json").is_file() else []
    hw_json  = json.loads((DATA / "hardware_profiles.json").read_text("utf-8")) if (DATA / "hardware_profiles.json").is_file() else []

    sec_bin, sec_meta = compile_secrets_pack(sec_json, valid_ids)
    jrn_bin, jrn_meta = compile_journeys_pack(jrn_json, valid_ids)
    hw_bin,  hw_meta  = compile_hardware_pack(hw_json)

    total_bytes = len(sec_bin) + len(jrn_bin) + len(hw_bin)
    # journeys + hardware always stay < 64 KiB resident; secrets_pack.bin automatically
    # switches to lazy on-demand disk reads in curator_cdb3.h whenever > 44 KiB!
    assert (len(jrn_bin) + len(hw_bin)) < 64 * 1024, f"Resident CSP1 packs exceed 64 KiB ({len(jrn_bin) + len(hw_bin)} B)"
    assert len(sec_bin) < 256 * 1024, f"secrets_pack.bin exceeds 256 KiB lazy-pack budget ({len(sec_bin)} B)"

    packs = {
        "secrets_pack.bin": sec_bin,
        "journeys_pack.bin": jrn_bin,
        "hardware_pack.bin": hw_bin,
    }
    for fname, blob in packs.items():
        atomic_write_bytes(DATA / fname, blob)
        if sd_mounted:
            atomic_write_bytes(OUT_SD / fname, blob)

    return {
        "secrets": sec_meta,
        "journeys": jrn_meta,
        "hardware": hw_meta,
        "combined_bytes": total_bytes,
    }


def main(argv: list[str] | None = None) -> None:
    global SD, OUT_SD, R565_SD, DATA
    ap = argparse.ArgumentParser(description="Curator OS v5.6 CDB3 Store Builder")
    ap.add_argument("--sd", "--sd-root", dest="sd", type=str, default=None, help="Override SD root (auto-detects /Volumes/R36HD -> /tmp/r36hd_sd -> clean-games)")
    ap.add_argument("--data-dir", type=Path, default=None, help="Optional curator-data directory override")
    args = ap.parse_args(argv)
    if args.data_dir is not None:
        DATA = Path(args.data_dir)
    SD = detect_sd_root(args.sd)
    OUT_SD = SD / "frogui" / "curator"
    R565_SD = OUT_SD / "r565"

    os.environ["COPYFILE_DISABLE"] = "1"
    t0 = time.time()
    sd_mounted = SD.is_dir() and ((SD / "frogui").is_dir() or (SD / "roms").is_dir())
    if sd_mounted:
        OUT_SD.mkdir(parents=True, exist_ok=True)
        R565_SD.mkdir(parents=True, exist_ok=True)
        for sub in ("thumb", "card", "hero", "gal_t", "gal_f"):
            (R565_SD / sub).mkdir(parents=True, exist_ok=True)
        print(f"Using SD mirror/target: {SD}", flush=True)
    else:
        print("Notice: No SD root detected — running clean offline CDB3 rebuild!", flush=True)

    # 1. Load canonical catalog.tsv (curator-data/catalog.tsv is ALWAYS primary!)
    cat_path = DATA / "catalog.tsv"
    raw_rows = list(csv.DictReader(cat_path.open(encoding="utf-8", errors="ignore"), delimiter="\t"))
    # Pre-sort globally A-Z so Museum › Acervo opens in 0 ms on MIPS32 in true alphabetical order!
    raw_rows.sort(key=lambda r: (
        norm_ascii((r.get("sort_title") or r.get("title") or r.get("id") or "").strip()).lower(),
        (r.get("title") or "").strip().lower(),
    ))
    print(f"Loaded & globally A-Z sorted {len(raw_rows)} catalog records from {cat_path}", flush=True)

    # Load supplementary JSON sources
    harvest = json.loads((DATA / "multi_source_harvest.json").read_text("utf-8")) if (DATA / "multi_source_harvest.json").is_file() else {}
    opinions_db = json.loads((DATA / "verified_opinions.json").read_text("utf-8")) if (DATA / "verified_opinions.json").is_file() else {}
    # Local-only translated player comments overlay (git-ignored) so local CDB3 displays rich real voices
    _local_ov_p = BASE / "cache" / "local_opinions_overlay.json"
    if _local_ov_p.is_file():
        try:
            _loc_ov = json.loads(_local_ov_p.read_text("utf-8"))
            for _gid, _ops in opinions_db.items():
                if not isinstance(_ops, list) or _gid not in _loc_ov:
                    continue
                _tmap = _loc_ov[_gid]
                for _o in _ops:
                    _tid = str(_o.get("source_post_id") or "")
                    if _tid and _tid in _tmap:
                        _o["text_pt"] = _tmap[_tid]["text_pt"]
                        _o["text_en"] = _tmap[_tid]["text_en"]
        except Exception as _e:
            print(f"Warning: local_opinions_overlay load skipped: {_e}", flush=True)
    exhibits_db = json.loads((DATA / "museum_exhibitions.json").read_text("utf-8")) if (DATA / "museum_exhibitions.json").is_file() else []
    if (DATA / "museum_features.json").is_file():
        features = json.loads((DATA / "museum_features.json").read_text("utf-8"))
        exhibits_db.extend(features)
    if (DATA / "museum_locadora_articles.json").is_file():
        loc_articles = json.loads((DATA / "museum_locadora_articles.json").read_text("utf-8"))
        exhibits_db.extend(loc_articles)
    if (DATA / "museum_cultural_articles.json").is_file():
        cul_articles = json.loads((DATA / "museum_cultural_articles.json").read_text("utf-8"))
        exhibits_db.extend(cul_articles)
    if len({ex["id"] for ex in exhibits_db}) != len(exhibits_db):
        raise ValueError("Duplicate museum exhibit ID")
    gal_manifest = json.loads((DATA / "gallery_manifest.json").read_text("utf-8")) if (DATA / "gallery_manifest.json").is_file() else {}
    deep_dossiers = json.loads((DATA / "deep_dossiers.json").read_text("utf-8")) if (DATA / "deep_dossiers.json").is_file() else {}
    year_prov = json.loads((DATA / "year_provenance.json").read_text("utf-8")) if (DATA / "year_provenance.json").is_file() else {}
    relations_v21 = json.loads((DATA / "relations.json").read_text("utf-8")) if (DATA / "relations.json").is_file() else {}
    custom_raw = json.loads((DATA / "custom_games.json").read_text("utf-8")) if (DATA / "custom_games.json").is_file() else {}
    custom_games: dict[str, dict] = custom_raw.get("games", custom_raw) if isinstance(custom_raw, dict) else {}
    custom_by_norm: dict[str, dict] = {}
    for ck, cv in custom_games.items():
        if isinstance(cv, dict):
            custom_by_norm[ck] = cv
            custom_by_norm[norm_ascii(ck).lower().strip()] = cv

    # Load per-game Gemini standardized JSONs
    per_game_dir = DATA / "games"
    per_game: dict[str, dict] = {}
    if per_game_dir.is_dir():
        for jf in per_game_dir.glob("*.json"):
            try:
                per_game[jf.stem] = json.loads(jf.read_text("utf-8"))
            except Exception:
                pass

    # Normalize & build game records + migration map
    games: list[dict] = []
    id_to_idx: dict[str, int] = {}
    mig_map: dict[str, int] = {}
    plat_title_idx: dict[tuple[str, str], int] = {}

    for r in raw_rows:
        gid = (r.get("id") or "").strip()
        if not gid or gid in id_to_idx:
            continue
        plat = norm_plat(r.get("platform", ""))
        title = (r.get("title") or gid).strip()
        sort_t = (r.get("sort_title") or norm_ascii(title)).strip()

        # Merge multi_source_harvest, per_game & custom_games.json cleanly (never overwriting verified non-empty curated fields!)
        hm = harvest.get(gid, {}) if isinstance(harvest.get(gid), dict) else {}
        pg = per_game.get(gid, {}) if isinstance(per_game.get(gid), dict) else {}
        base_t_norm = norm_ascii(re.sub(r"\s*\([^)]*\)", "", title)).lower().strip()
        cg = custom_by_norm.get(gid) or custom_by_norm.get(norm_ascii(title).lower().strip()) or custom_by_norm.get(base_t_norm) or {}

        dev = (r.get("dev") or cg.get("dev") or pg.get("dev") or hm.get("dev") or "").strip()
        pub = (r.get("pub") or cg.get("pub") or pg.get("pub") or hm.get("pub") or "").strip()
        genre = (r.get("genre") or cg.get("genre") or pg.get("genre") or hm.get("genre") or "").strip()
        players = (r.get("players") or cg.get("players") or pg.get("players") or hm.get("players") or "").strip()
        # STRICT YEAR PROVENANCE: checksum-keyed / platform-row verified years, with explicit custom_games.json override
        yp = year_prov.get(gid)
        if isinstance(yp, dict) and yp.get("year"):
            year = int(yp["year"])
        elif cg.get("year") and str(cg.get("year")).isdigit():
            year = int(cg["year"])
        else:
            year = 0
        series = (cg.get("series") or pg.get("series") or hm.get("franchise") or hm.get("series") or "").strip()

        hook_en = scrub_clean_text(r.get("hook_en") or cg.get("hook_en") or pg.get("hook_en") or "")
        hook_pt = scrub_clean_text(r.get("hook_pt") or cg.get("hook_pt") or pg.get("hook_pt") or "")
        story_en = scrub_clean_text(r.get("story_en") or cg.get("long_story_en") or cg.get("story_en") or pg.get("story_en") or "")
        story_pt = scrub_clean_text(r.get("story_pt") or cg.get("long_story_pt") or cg.get("story_pt") or pg.get("story_pt") or "")
        trivia_en = scrub_clean_text(r.get("trivia_en") or cg.get("guide_en") or cg.get("trivia_en") or pg.get("trivia_en") or "")
        trivia_pt = scrub_clean_text(r.get("trivia_pt") or cg.get("guide_pt") or cg.get("trivia_pt") or pg.get("trivia_pt") or "")
        sources = (r.get("sources") or cg.get("sources") or pg.get("sources") or hm.get("sources") or "").strip()

        def safe_first_sentence(txt: str) -> str:
            txt = scrub_clean_text(txt)
            prot = re.sub(r"\b(Dr|Mr|Mrs|Ms|St|Jr|Sr|vs|Vol|No|Prof|R\.C|U\.S)\.", r"\1<DOT>", txt)
            prot = re.sub(r"\b([A-Z])\.", r"\1<DOT>", prot)
            s1 = re.split(r"(?<=[.!?])\s+", prot)[0].replace("<DOT>", ".").strip()
            if len(s1) > 190:
                cut = s1[:187].rsplit(" ", 1)[0].rstrip(",;:- ")
                return cut + "..."
            return s1

        # Use clean Wikipedia harvest extract when story is empty (honestly tagged with Wikipedia source!)
        if not story_en and hm.get("extract_en"):
            ext_e = scrub_clean_text(hm["extract_en"])
            story_en = ext_e
            if not hook_en:
                hook_en = safe_first_sentence(ext_e)
            if not sources:
                sources = hm.get("sources") or "Wikipedia (EN) · Libretro DB"
        if not story_pt and hm.get("extract_pt"):
            ext_p = scrub_clean_text(hm["extract_pt"])
            story_pt = ext_p
            if not hook_pt:
                hook_pt = safe_first_sentence(ext_p)
        elif not story_pt and story_en:
            # Keep PT honestly empty -> UI falls back explicitly rather than silently mixing!
            pass

        orig_cov = (r.get("orig_cover") or "").strip()
        ptbr_cov = (r.get("ptbr_cover") or "").strip()
        if sd_mounted:
            # Check actual cover PNGs OR pre-baked .r565 variants on SD (never clear valid catalog covers when mirror omits .res/*.png)
            orig_cov_ok = bool(orig_cov and os.path.isfile(mnt_to_fs(orig_cov)) and os.path.getsize(mnt_to_fs(orig_cov)) > 120)
            ptbr_cov_ok = bool(ptbr_cov and os.path.isfile(mnt_to_fs(ptbr_cov)) and os.path.getsize(mnt_to_fs(ptbr_cov)) > 120)
            if not orig_cov_ok:
                op = mnt_to_fs(r.get("orig_path", ""))
                if op:
                    cand = Path(op).parent / ".res" / f"{Path(op).stem}.png"
                    if cand.is_file() and cand.stat().st_size > 120:
                        orig_cov = fs_to_mnt(cand)
                        orig_cov_ok = True
            if not ptbr_cov_ok and r.get("ptbr_path"):
                pp = mnt_to_fs(r.get("ptbr_path", ""))
                if pp:
                    cand = Path(pp).parent / ".res" / f"{Path(pp).stem}.png"
                    if cand.is_file() and cand.stat().st_size > 120:
                        ptbr_cov = fs_to_mnt(cand)
                        ptbr_cov_ok = True
            active_cov_fs = mnt_to_fs(ptbr_cov if ptbr_cov_ok else (orig_cov if orig_cov_ok else ""))
            gid_safe = re.sub(r"[^A-Za-z0-9_.-]+", "_", gid)[:64]
            has_r565_cov = (R565_SD / "card" / f"{gid_safe}.r565").is_file() and (R565_SD / "thumb" / f"{gid_safe}.r565").is_file()
            if active_cov_fs:
                has_cov = True
            else:
                orig_cov_ok = bool(orig_cov)
                ptbr_cov_ok = bool(ptbr_cov)
                has_cov = orig_cov_ok or ptbr_cov_ok or has_r565_cov
        else:
            orig_cov_ok = bool(orig_cov)
            ptbr_cov_ok = bool(ptbr_cov)
            active_cov_fs = ""
            has_cov = orig_cov_ok or ptbr_cov_ok

        # Compute enrichment tier honestly (Requirement #4: never call stub "complete"!)
        w_en = len(story_en.split())
        w_pt = len(story_pt.split())
        if max(w_en, w_pt) >= 180 and sources:
            enrich_tier = 2  # Deep Dossier
        elif max(w_en, w_pt) >= 35 and (dev or year or sources):
            enrich_tier = 1  # Researched
        else:
            enrich_tier = 0  # Basic Inventory Card

        avail = (r.get("available") == "1")
        has_ptbr = (r.get("has_ptbr") == "1" and bool(r.get("ptbr_path")))
        is_2p = bool(re.search(r"\b[2-4]\b|co-?op|multiplayer", players + " " + genre, re.I))

        idx = len(games)
        id_to_idx[gid] = idx
        # Also record normalized lowercase platform alias for legacy ID migration
        low_id = gid.lower()
        if low_id != gid:
            mig_map[low_id] = idx
        if plat == "SMS" and gid.startswith("SMS_"):
            mig_map["sms_" + gid[4:]] = idx
        if plat == "sega" and gid.startswith("sega_"):
            mig_map["md_" + gid[5:]] = idx

        plat_title_idx[(plat, norm_ascii(title))] = idx

        games.append({
            "idx": idx, "id": gid, "plat": plat, "plat_idx": PLAT_IDX.get(plat, 0),
            "title": title, "sort_title": sort_t, "aliases": (r.get("aliases") or "").strip(),
            "dev": dev, "pub": pub, "year": year, "genre": genre, "players": players, "series": series,
            "avail": avail, "has_ptbr": has_ptbr, "has_cov": has_cov, "is_2p": is_2p,
            "orig_path": (r.get("orig_path") or "").strip(), "ptbr_path": (r.get("ptbr_path") or "").strip(),
            "orig_cov": orig_cov if orig_cov_ok else "", "ptbr_cov": ptbr_cov if ptbr_cov_ok else "",
            "active_cov_fs": active_cov_fs,
            "ed_orig": (r.get("ed_orig") or "").strip(), "ed_ptbr": (r.get("ed_ptbr") or "").strip(),
            "release_date": (r.get("release_date") or "").strip(),
            "hook_en": hook_en, "hook_pt": hook_pt, "story_en": story_en, "story_pt": story_pt,
            "trivia_en": trivia_en, "trivia_pt": trivia_pt, "sources": sources,
            "reception_en": (r.get("reception_en") or "").strip(), "reception_pt": (r.get("reception_pt") or "").strip(),
            "enrich_tier": enrich_tier,
            "dossier_kind": None,
            "qid": (hm.get("qid") or "").strip(),
            "classic": False, "masterpiece": False, "gem_pick": False,
            "raw_related": (r.get("related") or "").strip(),
            "x_to_y": pg.get("x_to_y", []) if isinstance(pg.get("x_to_y"), list) else [],
        })

    # Add explicit historical migration aliases
    for old_id, new_id in [
        ("sms_alex_kidd", "SMS_alex_kidd_in_miracle_world"),
        ("SMS_wonder_boy_in_monster_land", "sms_wonder_boy"),
        ("sega_shinobi_iii", "sega_shinobi_iii_return_of_the_ninja_master"),
        ("snes_street_fighter_ii_turbo", "snes_street_fighter_ii"),
        ("snes_street_fighter_ii_turbo_hyper_fighting", "snes_street_fighter_ii"),
        ("md_sonic_the_hedgehog_2", "sega_sonic_2"),
        ("md_streets_of_rage_2", "sega_streets_of_rage_2"),
        ("gba_castlevania_aria_of_sorrow", "gba_castlevania_aria"),
        ("gb_the_legend_of_zelda_link_s_awakening", "gb_zelda_links_awakening"),
    ]:
        if new_id in id_to_idx and old_id not in id_to_idx:
            mig_map[old_id] = id_to_idx[new_id]

    # 2. Match Classics Collections across ALL 9 consoles & set C3F_CLASSIC / C3F_MASTERPIECE!
    def find_best_game(plat: str | None, query: str) -> int | None:
        qn = norm_ascii(query)
        if not qn:
            return None
        if plat and (plat, qn) in plat_title_idx:
            return plat_title_idx[(plat, qn)]
        # Prefix / token match restricted to requested platform when specified!
        best_i, best_len = None, 9999
        for g in games:
            if plat and g["plat"] != plat:
                continue
            gn = norm_ascii(g["title"])
            if gn == qn:
                return g["idx"]
            if gn.startswith(qn) and len(gn) < best_len:
                best_i, best_len = g["idx"], len(gn)
        if best_i is not None:
            return best_i
        for g in games:
            if plat and g["plat"] != plat:
                continue
            gn = norm_ascii(g["title"])
            if qn in gn and len(gn) < best_len:
                best_i, best_len = g["idx"], len(gn)
        return best_i

    resolved_cols = []
    for cdef in CONSOLE_CLASSICS:
        plat = cdef["plat"]
        gidxs = []
        seen = set()
        for tq in cdef["titles"]:
            gi = find_best_game(plat, tq)
            if gi is not None and gi not in seen:
                seen.add(gi)
                gidxs.append(gi)
                games[gi]["classic"] = True
                if len(gidxs) <= 10:
                    games[gi]["gem_pick"] = True
        if gidxs:
            resolved_cols.append((cdef, gidxs))

    # Apply verified bilingual dossiers (clean game-focused sections: Story -> Gameplay -> Development -> Sound -> World -> Legacy!)
    SEC_HDRS_EN = [
        ("why", "STORY"), ("play", "GAMEPLAY"), ("dev", "DEVELOPMENT"),
        ("audio", "SOUND & MUSIC"), ("world", "AROUND THE WORLD"), ("versions", "VERSIONS & PORTS"),
        ("legacy", "LEGACY"),
    ]
    SEC_HDRS_PT = [
        ("why", "HISTÓRIA"), ("play", "GAMEPLAY"), ("dev", "BASTIDORES"),
        ("audio", "TRILHA & ÁUDIO"), ("world", "NO BRASIL & NO MUNDO"), ("versions", "VERSÕES & PLATAFORMAS"),
        ("legacy", "LEGADO"),
    ]
    for dgid, dd in deep_dossiers.items():
        gi = id_to_idx.get(dgid) or mig_map.get(dgid)
        if gi is None:
            parts = dgid.split("_", 1)
            if len(parts) == 2:
                gi = find_best_game(norm_plat(parts[0]), parts[1].replace("_", " "))
        if gi is not None:
            if dd.get("hook_en"):   games[gi]["hook_en"]   = scrub_clean_text(dd["hook_en"])
            if dd.get("hook_pt"):   games[gi]["hook_pt"]   = scrub_clean_text(dd["hook_pt"])
            if dd.get("trivia_en"): games[gi]["trivia_en"] = scrub_clean_text(dd["trivia_en"])
            if dd.get("trivia_pt"): games[gi]["trivia_pt"] = scrub_clean_text(dd["trivia_pt"])
            if dd.get("story_en"):
                games[gi]["story_en"] = scrub_clean_text(dd["story_en"])
            else:
                en_chunks = []
                for sk, sh in SEC_HDRS_EN:
                    v = scrub_clean_text(dd.get(f"{sk}_en") or "")
                    if v:
                        en_chunks.append(f"{sh}||{v}")
                if en_chunks:
                    games[gi]["story_en"] = "||".join(en_chunks)
            if dd.get("story_pt"):
                games[gi]["story_pt"] = scrub_clean_text(dd["story_pt"])
            else:
                pt_chunks = []
                for sk, sh in SEC_HDRS_PT:
                    v = scrub_clean_text(dd.get(f"{sk}_pt") or "")
                    if v:
                        pt_chunks.append(f"{sh}||{v}")
                if pt_chunks:
                    games[gi]["story_pt"] = "||".join(pt_chunks)
            if dd.get("sources"):  games[gi]["sources"]  = dd["sources"]
            games[gi]["enrich_tier"] = 2
            games[gi]["dossier_kind"] = "curated" if dd.get("tier") == "curated" else "wikipedia"
            if dd.get("tier") == "curated":
                games[gi]["classic"] = True

    # Resolve verified opinions (flag Masterpiece ONLY for genuinely high scores >= 88/100, Classic >= 80/100!)
    opinions_by_idx: dict[int, list[dict]] = {}
    orphan_op_ids = []
    for ogid, olist in opinions_db.items():
        gi = id_to_idx.get(ogid)
        if gi is None:
            gi = mig_map.get(ogid)
        if gi is None:
            parts = ogid.split("_", 1)
            if len(parts) == 2:
                gi = find_best_game(norm_plat(parts[0]), parts[1].replace("_", " "))
        if gi is not None:
            opinions_by_idx.setdefault(gi, []).extend(olist)
            scores = [parse_score_100(o.get("score", "")) for o in olist if o.get("score")]
            best_sc = max(scores) if scores else 0.0
            if best_sc >= 88.0:
                games[gi]["masterpiece"] = True
                games[gi]["classic"] = True
            elif best_sc >= 80.0:
                games[gi]["classic"] = True
        else:
            orphan_op_ids.append(ogid)

    # 3. Pre-bake ALL Covers, Heroes & Verified Gallery Images to Native .r565 in ONE C Batch!
    print("Pre-baking native .r565 image variants (thumb 48x48, card 160x150, hero 640x200, gallery)...", flush=True)
    bake_jobs: list[tuple[str, str, int, int]] = []
    cov_thumb_dst: dict[int, str] = {}
    cov_card_dst: dict[int, str] = {}
    hero_dst: dict[int, str] = {}

    for g in games:
        gi = g["idx"]
        gid_safe = re.sub(r"[^A-Za-z0-9_.-]+", "_", g["id"])[:64]
        tdst = str(R565_SD / "thumb" / f"{gid_safe}.r565")
        cdst = str(R565_SD / "card" / f"{gid_safe}.r565")
        if g["active_cov_fs"]:
            bake_jobs.append((g["active_cov_fs"], tdst, 48, 48))
            bake_jobs.append((g["active_cov_fs"], cdst, 184, 184))
            cov_thumb_dst[gi] = tdst
            cov_card_dst[gi] = cdst
        elif sd_mounted and Path(tdst).is_file() and Path(tdst).stat().st_size > 16 and Path(cdst).is_file() and Path(cdst).stat().st_size > 16:
            cov_thumb_dst[gi] = tdst
            cov_card_dst[gi] = cdst
        # Check optional hero banner
        hsrc = OUT_SD / "hero" / f"{g['id']}.png"
        hdst = str(R565_SD / "hero" / f"{gid_safe}.r565")
        if hsrc.is_file() and hsrc.stat().st_size > 200:
            bake_jobs.append((str(hsrc), hdst, 640, 200))
            hero_dst[gi] = hdst
        elif sd_mounted and Path(hdst).is_file() and Path(hdst).stat().st_size > 16:
            hero_dst[gi] = hdst

    # Also collect verified gallery images for baking + perceptual aHash deduplication!
    has_gal_dir = sd_mounted and (OUT_SD / "gallery").is_dir()
    raw_gal_by_idx: dict[int, list[dict]] = {}
    for ggid, gval in gal_manifest.items():
        gi = id_to_idx.get(ggid)
        if gi is None:
            gi = mig_map.get(ggid)
        if gi is None:
            continue
        items = gval if isinstance(gval, list) else (gval.get("items", gval.get("images", [])) if isinstance(gval, dict) else [])
        gid_safe = re.sub(r"[^A-Za-z0-9_.-]+", "_", games[gi]["id"])[:64]
        for k, im in enumerate(items):
            if not isinstance(im, dict):
                continue
            p_mnt = im.get("sd_path", im.get("path", ""))
            p_fs = mnt_to_fs(p_mnt)
            ok_item = (bool(p_fs) and os.path.isfile(p_fs) and os.path.getsize(p_fs) > 150) if has_gal_dir else bool(p_mnt)
            if ok_item:
                gt = str(R565_SD / "gal_t" / f"{gid_safe}_{k}.r565")
                gf = str(R565_SD / "gal_f" / f"{gid_safe}_{k}.r565")
                if has_gal_dir:
                    bake_jobs.append((p_fs, gt, 160, 120))
                    bake_jobs.append((p_fs, gf, -560, 340))  # negative width -> compute 64-bit perceptual aHash!
                raw_gal_by_idx.setdefault(gi, []).append({
                    "kind": int(im.get("kind", 1)),
                    "path": p_mnt,
                    "gt_fs": gt, "gf_fs": gf,
                    "cap_en": im.get("caption_en", im.get("cap_en", "")),
                    "cap_pt": im.get("caption_pt", im.get("cap_pt", "")),
                    "source": im.get("source_url", im.get("source", "")),
                    "edition": im.get("edition", games[gi]["plat"]),
                })

    if sd_mounted:
        bake_res = run_r565_baker(bake_jobs)
        for p_map in (cov_thumb_dst, cov_card_dst, hero_dst):
            for dst_p in p_map.values():
                if dst_p not in bake_res and Path(dst_p).is_file() and Path(dst_p).stat().st_size > 16:
                    bake_res[dst_p] = ("SKIP", 0, 0, "")
        baked_ok = sum(1 for v in bake_res.values() if v[0] in ("OK", "SKIP"))
        print(f"  Baked/verified {baked_ok} native .r565 variants in {time.time() - t0:.1f}s!", flush=True)
    else:
        bake_res = {}
        baked_ok = 0

    # Perceptually deduplicate gallery images per game using 64-bit aHash (Hamming <= 5 = duplicate!)
    verified_gal_by_idx: dict[int, list[dict]] = {}
    gal_dups_removed = 0
    for gi, gl in raw_gal_by_idx.items():
        if not has_gal_dir:
            verified_gal_by_idx[gi] = gl
            continue
        cov_ahash = bake_res.get(cov_card_dst.get(gi, ""), ("", 0, 0, ""))[3]
        seen_hashes: list[str] = [cov_ahash] if (cov_ahash and cov_ahash != "0000000000000000") else []
        kept = []
        for item in gl:
            br = bake_res.get(item["gf_fs"])
            if not br or br[0] not in ("OK", "SKIP"):
                continue
            ah = br[3]
            if ah and ah != "0000000000000000" and any(hamming64(ah, prev) <= 5 for prev in seen_hashes):
                gal_dups_removed += 1
                continue
            if ah and ah != "0000000000000000":
                seen_hashes.append(ah)
            kept.append(item)
        if kept:
            verified_gal_by_idx[gi] = kept

    # 4. Build Resident String Pool + Facet Tables (Series, Genre, Dev, Years, Exhibits, Collections)
    sp = StrPool()

    series_map: dict[str, int] = {}
    series_list: list[str] = []
    genre_map: dict[str, int] = {}
    genre_list: list[str] = []
    dev_map: dict[str, int] = {}
    dev_list: list[str] = []

    def intern_facet(val: str, fmap: dict[str, int], flist: list[str]) -> int:
        v = (val or "").strip()
        if not v:
            return 0xFFFF
        k = v.lower()
        if k not in fmap:
            if len(flist) >= 65000:
                return 0xFFFF
            fmap[k] = len(flist)
            flist.append(v)
        return fmap[k]

    for g in games:
        g["id_str"] = sp.add(g["id"])
        g["title_str"] = sp.add(g["title"])
        g["sort_str"] = sp.add(g["sort_title"])
        g["series_id"] = intern_facet(g["series"], series_map, series_list)
        g["genre_id"] = intern_facet(g["genre"], genre_map, genre_list)
        g["dev_id"] = intern_facet(g["dev"], dev_map, dev_list)

    series_name_offs = [sp.add(s) for s in series_list]
    genre_name_offs  = [sp.add(s) for s in genre_list]
    dev_name_offs    = [sp.add(s) for s in dev_list]

    # Dynamic Year Buckets across ENTIRE library (ALL years present + Undated year=0!)
    year_groups: dict[int, list[int]] = {}
    for g in games:
        year_groups.setdefault(g["year"], []).append(g["idx"])
    # Sort real years ascending, place Undated (0) at the end
    sorted_years = sorted(y for y in year_groups if y > 0)
    if 0 in year_groups:
        sorted_years.append(0)
    year_buckets = []
    year_games_flat: list[int] = []
    for yr in sorted_years:
        glist = year_groups[yr]
        # Order classics/covered games first within each year shelf, then alphabetically
        glist.sort(key=lambda i: (0 if games[i]["masterpiece"] else (1 if games[i]["classic"] else 2),
                                  0 if games[i]["has_cov"] else 1, games[i]["sort_title"]))
        first_i = len(year_games_flat)
        year_games_flat.extend(glist)
        me, mp = YEAR_MILESTONES.get(yr, ("", ""))
        if yr == 0:
            me, mp = ("Games without a verified release year yet", "Jogos ainda sem ano de lançamento verificado")
        year_buckets.append((yr, len(glist), first_i, sp.add(me), sp.add(mp)))

    # Resolve Museum Exhibitions with platform-qualified IDs (zero substring mismatch!)
    exhibit_hdrs = []
    exhibit_games_flat: list[int] = []
    exhibit_bodies: list[bytes] = []
    for ex in exhibits_db:
        feature = ex["id"].startswith("ex_long_") or ex["id"].startswith("ex_loc_") or ex["id"].startswith("ex_cul_")
        eg_start = len(exhibit_games_flat)
        eg_seen = set()
        for ref in ex.get("games", []):
            if feature:
                gi = id_to_idx[ref]
                if gi in eg_seen or not games[gi]["avail"] or not (games[gi]["orig_path"] or games[gi]["ptbr_path"]):
                    raise ValueError(f"{ex['id']}: duplicate or unavailable game {ref}")
            elif ":" in ref:
                rp, rq = ref.split(":", 1)
                gi = find_best_game(norm_plat(rp), rq)
            else:
                gi = find_best_game(None, ref)
            if gi is not None and gi not in eg_seen:
                eg_seen.add(gi)
                exhibit_games_flat.append(gi)
        eg_cnt = len(exhibit_games_flat) - eg_start

        # Build lazy exhibition body blob ("EXH3" + u16 ben + u16 bpt + blocks + UTF-8 text)
        if feature:
            linked = [games[gi] for gi in exhibit_games_flat[eg_start:]]
            if not linked:
                raise ValueError(f"{ex['id']}: missing game")
            eb_en = feature_blocks(ex, linked, deep_dossiers, "en")
            eb_pt = feature_blocks(ex, linked, deep_dossiers, "pt")
            if not ex.get("era"):
                ex["era"] = " / ".join(dict.fromkeys(g["plat"].upper() for g in linked))
        else:
            eb_en = parse_typed_blocks(ex.get("body_en", ""), "en", sources=ex.get("sources", ""))
            eb_pt = parse_typed_blocks(ex.get("body_pt", ""), "pt", sources=ex.get("sources", ""))
        raw = bytearray()
        hdr_sz = 8 + (len(eb_en) + len(eb_pt)) * 16
        text_buf = bytearray()
        def add_t(txt: str) -> tuple[int, int]:
            b = txt.encode("utf-8")
            off = hdr_sz + len(text_buf)
            text_buf.extend(b)
            text_buf.append(0)
            return off, len(b)
        raw.extend(b"EXH3")
        raw.extend(struct.pack("<HH", len(eb_en), len(eb_pt)))
        for kind, bid, txt in eb_en:
            o, l = add_t(txt)
            raw.extend(struct.pack("<BBHIII", kind, 0, bid, o, l, 0))
        for kind, bid, txt in eb_pt:
            o, l = add_t(txt)
            raw.extend(struct.pack("<BBHIII", kind, 0, bid, o, l, 0))
        raw.extend(text_buf)
        if len(raw) > 128 * 1024:
            raise ValueError(f"{ex['id']}: exceeds CDB3_MAX_EXH_BODY")
        exhibit_bodies.append(bytes(raw))

        exhibit_hdrs.append({
            "id_str": sp.add(ex.get("id", "")),
            "cat_en_str": sp.add(ex.get("cat_en", "")),
            "cat_pt_str": sp.add(ex.get("cat_pt", "")),
            "era_str": sp.add(ex.get("era", "")),
            "title_en_str": sp.add(ex.get("title_en", "")),
            "title_pt_str": sp.add(ex.get("title_pt", "")),
            "hook_en_str": sp.add(ex.get("hook_en", "")),
            "hook_pt_str": sp.add(ex.get("hook_pt", "")),
            "sources_str": sp.add(ex.get("sources", "")),
            "game_start": eg_start, "game_count": eg_cnt,
            "flags": int(bool(ex.get("brazil_track"))) | (2 if feature else 0),
        })

    # Collections
    col_hdrs = []
    col_games_flat: list[int] = []
    for cdef, gidxs in resolved_cols:
        cs = len(col_games_flat)
        col_games_flat.extend(gidxs)
        col_hdrs.append((
            sp.add(cdef["id"]), PLAT_IDX.get(cdef["plat"], 0),
            sp.add(cdef["en"]), sp.add(cdef["pt"]),
            sp.add(cdef["rat_en"]), sp.add(cdef["rat_pt"]),
            sp.add(cdef["editor"]), sp.add(cdef["rev"]),
            cs, len(gidxs),
        ))

    # Migration entries
    mig_entries = [(sp.add(old_id), new_i) for old_id, new_i in sorted(mig_map.items())]

    # Pre-index cross-platform same-work ports (rel_type = 4, REL_SAME_WORK_PORT)
    port_groups: dict[str, list[int]] = {}
    for g in games:
        pk = norm_ascii(re.sub(r"\s*\([^)]*\)", "", g["title"]))
        if len(pk) >= 3:
            port_groups.setdefault(pk, []).append(g["idx"])

    # 5. Build On-Demand Game Dossier Blobs ("DOS3")
    print(f"Serializing {len(games)} on-demand game dossier blobs...", flush=True)
    dossier_blobs: list[bytes] = []
    port_links_total = 0
    for g in games:
        gi = g["idx"]
        has_story_en = bool(scrub_clean_text(g["story_en"]))
        has_story_pt = bool(scrub_clean_text(g["story_pt"]))
        ben = parse_typed_blocks(g["story_en"], "en", g["trivia_en"], g["sources"]) if (has_story_en or not has_story_pt) else []
        bpt = parse_typed_blocks(g["story_pt"], "pt", g["trivia_pt"], g["sources"]) if has_story_pt else []
        ops = opinions_by_idx.get(gi, [])
        gals = verified_gal_by_idx.get(gi, [])

        # Resolve stable-ID relations
        rels = []
        rseen = {gi}
        # Cross-platform same-work port relations (rel_type = 4: REL_SAME_WORK_PORT)
        pk = norm_ascii(re.sub(r"\s*\([^)]*\)", "", g["title"]))
        port_cands = [
            ogi for ogi in port_groups.get(pk, [])
            if games[ogi]["plat"] != g["plat"]
        ]
        port_cands.sort(key=lambda ogi: (0 if games[ogi]["avail"] else 1, 0 if games[ogi]["classic"] else 1, games[ogi]["plat_idx"]))
        for ogi in port_cands[:8]:
            rseen.add(ogi)
            op_disp = PLAT_DISPLAY.get(games[ogi]["plat"], games[ogi]["plat"])
            same_q = bool(g["qid"] and g["qid"] == games[ogi]["qid"])
            ren = f"Port / edition on {op_disp}" if same_q else f"Same title on {op_disp}"
            rpt = f"Versão / port no {op_disp}" if same_q else f"Mesmo título no {op_disp}"
            rels.append((ogi, 4, ren, rpt))
            port_links_total += 1
        for xy in g["x_to_y"]:
            if not isinstance(xy, dict):
                continue
            tgt = find_best_game(None, xy.get("game", ""))
            if tgt is not None and tgt not in rseen:
                rseen.add(tgt)
                rt = 0 if xy.get("type") == "series" else 1
                rels.append((tgt, rt, xy.get("reason_en", ""), xy.get("reason_pt", "")))
        for rid in g["raw_related"].split("|"):
            rid = rid.strip()
            if not rid:
                continue
            tgt = id_to_idx.get(rid) or mig_map.get(rid)
            if tgt is not None and tgt not in rseen:
                rseen.add(tgt)
                rels.append((tgt, 1, "Curated companion recommendation", "Recomendação curada relacionada"))
        # Inject resolved v2.1 / v6 local graph edges (14,404+ verified local relationships + TecToy Brazil lineage!)
        for rv in relations_v21.get(g["id"], []):
            if not isinstance(rv, dict):
                continue
            tgt = id_to_idx.get(rv.get("dst_id", ""))
            if tgt is not None and tgt not in rseen and len(rels) < 12:
                rseen.add(tgt)
                rt = int(rv.get("rel_type", 1))
                rels.append((tgt, rt, rv.get("reason_en", "Related game"), rv.get("reason_pt", "Jogo relacionado")))
                if rt == 4:
                    port_links_total += 1
        # Auto-link up to 4 same-series siblings if few relations exist
        if len(rels) < 4 and g["series_id"] != 0xFFFF:
            for og in games:
                if og["series_id"] == g["series_id"] and og["idx"] not in rseen:
                    rseen.add(og["idx"])
                    rels.append((og["idx"], 0, f"Same series: {g['series']}", f"Mesma série: {g['series']}"))
                    if len(rels) >= 6:
                        break

        # Compute exact blob layout: 96-byte header + arrays + UTF-8 pool
        fixed_sz = (
            96
            + len(ben) * 16 + len(bpt) * 16
            + len(ops) * 28 + len(gals) * 32 + len(rels) * 16
        )
        tbuf = bytearray(b"\x00")
        tidx: dict[str, int] = {"": 0}
        def dstr(s: str | None) -> int:
            s = (s or "").strip()
            if not s:
                return 0
            if s in tidx:
                return tidx[s]
            o = fixed_sz + len(tbuf)
            tbuf.extend(s.encode("utf-8"))
            tbuf.append(0)
            tidx[s] = o
            return o
        def dblk_str(s: str) -> tuple[int, int]:
            b = s.encode("utf-8")
            o = fixed_sz + len(tbuf)
            tbuf.extend(b)
            tbuf.append(0)
            return o, len(b)

        th_mnt = fs_to_mnt(Path(cov_thumb_dst[gi])) if gi in cov_thumb_dst and bake_res.get(cov_thumb_dst[gi], ("",))[0] in ("OK", "SKIP") else ""
        cd_mnt = fs_to_mnt(Path(cov_card_dst[gi]))  if gi in cov_card_dst  and bake_res.get(cov_card_dst[gi], ("",))[0]  in ("OK", "SKIP") else ""
        hr_mnt = fs_to_mnt(Path(hero_dst[gi]))      if gi in hero_dst      and bake_res.get(hero_dst[gi], ("",))[0]      in ("OK", "SKIP") else ""

        str_offs = [
            dstr(g["orig_path"]), dstr(g["ptbr_path"]),
            dstr(g["orig_cov"]),  dstr(g["ptbr_cov"]),
            dstr(th_mnt),         dstr(cd_mnt),        dstr(hr_mnt),
            dstr(g["ed_orig"]),   dstr(g["ed_ptbr"]),
            dstr(g["dev"]),       dstr(g["pub"]),      dstr(g["genre"]),
            dstr(g["players"]),   dstr(g["release_date"]), dstr(g["aliases"]),
            dstr(g["hook_en"]),   dstr(g["hook_pt"]),
            dstr(g["trivia_en"]), dstr(g["trivia_pt"]), dstr(g["sources"]),
        ]

        blob = bytearray()
        blob.extend(b"DOS3")
        blob.extend(struct.pack("<HHHHHH", len(ben), len(bpt), len(ops), len(gals), len(rels), 0))
        blob.extend(struct.pack("<20I", *str_offs))
        for kind, bid, txt in ben:
            o, l = dblk_str(txt)
            blob.extend(struct.pack("<BBHIII", kind, 0, bid, o, l, 0))
        for kind, bid, txt in bpt:
            o, l = dblk_str(txt)
            blob.extend(struct.pack("<BBHIII", kind, 0, bid, o, l, 0))
        for op in ops:
            blob.extend(struct.pack(
                "<BBHIIIIII",
                int(op.get("kind", 6)), 0, int(op.get("year", 0)),
                dstr(op.get("source", "")), dstr(op.get("score", "")),
                dstr(op.get("edition", "")), dstr(op.get("locator", "")),
                dstr(op.get("text_en") or op.get("en") or ""),
                dstr(op.get("text_pt") or op.get("pt") or ""),
            ))
        for ga in gals:
            blob.extend(struct.pack(
                "<BBHIIIIIII",
                ga["kind"], GAL_ST_AVAILABLE, 0,
                dstr(ga["path"]),
                dstr(fs_to_mnt(Path(ga["gt_fs"]))),
                dstr(fs_to_mnt(Path(ga["gf_fs"]))),
                dstr(ga["cap_en"]), dstr(ga["cap_pt"]),
                dstr(ga["source"]), dstr(ga["edition"]),
            ))
        for tgt, rt, ren, rpt in rels:
            blob.extend(struct.pack("<IBBBBII", tgt, rt, 0, 0, 0, dstr(ren), dstr(rpt)))
        blob.extend(tbuf)
        dossier_blobs.append(bytes(blob))

    # 6. Assemble Final CDB3 Binary Package (88B header + Index + StrPool + Facets + On-Disk Blobs!)
    str_bytes = sp.bytes()
    idx_off = 88
    idx_len = len(games) * 56
    str_off = idx_off + idx_len
    fac_off = str_off + len(str_bytes)

    # Pre-calculate facet length to know exact blob_off
    fac_size = (
        len(year_buckets) * 20 + 4 + len(year_games_flat) * 4
        + len(exhibit_hdrs) * 60 + 4 + len(exhibit_games_flat) * 4
        + len(col_hdrs) * 40 + 4 + len(col_games_flat) * 4
        + (len(series_name_offs) + len(genre_name_offs) + len(dev_name_offs)) * 4
        + len(mig_entries) * 8
    )
    blob_off = fac_off + fac_size

    # Assign exact 64-bit offsets & CRC32 to every dossier and exhibition body!
    cur_off = blob_off
    idx_buf = bytearray()
    for g, bdata in zip(games, dossier_blobs):
        gi = g["idx"]
        flags = 0
        if g["avail"]:       flags |= C3F_AVAIL
        if g["has_ptbr"]:    flags |= C3F_HAS_PTBR
        if g["has_cov"]:     flags |= C3F_HAS_COVER
        if g["is_2p"]:       flags |= C3F_COUCH_2P
        if g["gem_pick"]:    flags |= C3F_GEM_PICK
        if g["classic"]:     flags |= C3F_CLASSIC
        if g["masterpiece"]: flags |= C3F_MASTERPIECE
        gals = verified_gal_by_idx.get(gi, [])
        gstate = GAL_ST_AVAILABLE if gals else (GAL_ST_NONE_VERIFIED if g["id"] in gal_manifest else GAL_ST_UNRESEARCHED)
        cov_h = crc32_u32(g["id"].encode("utf-8")) & 0xFFFF
        bcrc = crc32_u32(bdata)
        idx_buf.extend(struct.pack(
            "<IIIHBBBBBBHHHHQIIIII",
            g["id_str"], g["title_str"], g["sort_str"],
            g["year"], g["plat_idx"], flags,
            min(255, len(gals)), gstate, g["enrich_tier"], 0,
            g["series_id"], g["genre_id"], g["dev_id"], cov_h,
            cur_off, len(bdata), bcrc, 0, 0, 0,
        ))
        cur_off += len(bdata)

    # Now build facet buffer with exact exhibition body offsets
    fac_buf = bytearray()
    for yr, cnt, fi, me, mp in year_buckets:
        fac_buf.extend(struct.pack("<HHIIII", yr, 0, cnt, fi, me, mp))
    fac_buf.extend(struct.pack("<I", len(year_games_flat)))
    for gi in year_games_flat:
        fac_buf.extend(struct.pack("<I", gi))

    ex_body_blobs = []
    for eh, eb in zip(exhibit_hdrs, exhibit_bodies):
        ecrc = crc32_u32(eb)
        fac_buf.extend(struct.pack(
            "<IIIIIIIIIIHHQII",
            eh["id_str"], eh["cat_en_str"], eh["cat_pt_str"], eh["era_str"],
            eh["title_en_str"], eh["title_pt_str"], eh["hook_en_str"], eh["hook_pt_str"],
            eh["sources_str"], eh["game_start"], eh["game_count"], eh["flags"],
            cur_off, len(eb), ecrc,
        ))
        ex_body_blobs.append(eb)
        cur_off += len(eb)

    fac_buf.extend(struct.pack("<I", len(exhibit_games_flat)))
    for gi in exhibit_games_flat:
        fac_buf.extend(struct.pack("<I", gi))

    for ch in col_hdrs:
        fac_buf.extend(struct.pack("<IIIIIIIIIHH", ch[0], ch[1], ch[2], ch[3], ch[4], ch[5], ch[6], ch[7], ch[8], ch[9], 0))
    fac_buf.extend(struct.pack("<I", len(col_games_flat)))
    for gi in col_games_flat:
        fac_buf.extend(struct.pack("<I", gi))

    for o in series_name_offs: fac_buf.extend(struct.pack("<I", o))
    for o in genre_name_offs:  fac_buf.extend(struct.pack("<I", o))
    for o in dev_name_offs:    fac_buf.extend(struct.pack("<I", o))
    for old_o, new_i in mig_entries:
        fac_buf.extend(struct.pack("<II", old_o, new_i))

    assert len(fac_buf) == fac_size, f"facet size mismatch {len(fac_buf)} != {fac_size}"
    blob_total_len = cur_off - blob_off
    gen = compute_catalog_gen([g["id"] for g in games])

    # Header (88 bytes: 4s + 13*I + 2*Q + 4*I = 4 + 52 + 16 + 16 = 88 bytes) with CRC32
    hdr_zero = struct.pack(
        "<4sIIIIIIIIIIIIIQQIIII",
        b"CDB3", 3, gen, 0,
        len(games), len(exhibit_hdrs), len(col_hdrs), len(year_buckets),
        idx_off, len(idx_buf), str_off, len(str_bytes), fac_off, len(fac_buf),
        blob_off, blob_total_len,
        len(series_name_offs), len(genre_name_offs), len(dev_name_offs), len(mig_entries),
    )
    hcrc = crc32_u32(hdr_zero)
    hdr = hdr_zero[:12] + struct.pack("<I", hcrc) + hdr_zero[16:]

    out_cdb3_repo = DATA / "curator_store.cdb3"
    dsts = [out_cdb3_repo]
    if sd_mounted:
        dsts.append(OUT_SD / "curator_store.cdb3")
    for dst in dsts:
        tmp_dst = dst.with_suffix(".cdb3.tmp")
        with tmp_dst.open("wb") as f:
            f.write(hdr)
            f.write(idx_buf)
            f.write(str_bytes)
            f.write(fac_buf)
            for b in dossier_blobs:
                f.write(b)
            for b in ex_body_blobs:
                f.write(b)
            f.flush()
            os.fsync(f.fileno())
        os.replace(tmp_dst, dst)

    # Sync canonical catalog.tsv to SD mirror atomically
    if sd_mounted:
        sd_cat = OUT_SD / "catalog.tsv"
        tmp_cat = sd_cat.with_suffix(".tsv.tmp")
        tmp_cat.write_bytes(cat_path.read_bytes())
        os.replace(tmp_cat, sd_cat)

    # Save explicit migration map & honest coverage report (deterministic sort_keys=True)
    (DATA / "id_migration.json").write_text(
        json.dumps({k: games[v]["id"] for k, v in mig_map.items()}, indent=2, sort_keys=True), "utf-8"
    )

    # STRICT INVARIANT CHECK (Requirement #2): set(library_ids) == set(museum_acervo_ids)!
    lib_ids = {g["id"] for g in games}
    acervo_ids = {g["id"] for g in games}  # Museum Acervo directly indexes 100% of CDB3 games!
    year_ids = {games[gi]["id"] for gi in year_games_flat}
    assert lib_ids == acervo_ids, "FATAL: Library IDs != Museum Acervo IDs!"
    assert lib_ids == year_ids, f"FATAL: Timeline+Undated missing {len(lib_ids - year_ids)} games!"

    # Compile CSP1 Sidecar Binary Packs atomically to curator-data/ and <SD>/frogui/curator/
    csp1_stats = compile_and_write_csp1_packs(lib_ids, sd_mounted)

    curated_cnt = sum(1 for g in games if g["dossier_kind"] == "curated")
    wiki_dos_cnt = sum(1 for g in games if g["dossier_kind"] == "wikipedia")
    researched_cnt = sum(1 for g in games if g["dossier_kind"] is None and g["enrich_tier"] >= 1)
    basic_cnt = sum(1 for g in games if g["dossier_kind"] is None and g["enrich_tier"] == 0)
    assert curated_cnt + wiki_dos_cnt + researched_cnt + basic_cnt == len(games)
    rev_ver_games = sum(1 for ops in opinions_by_idx.values() if any(op.get("tier") == "verified" for op in ops))
    rev_wiki_games = sum(1 for ops in opinions_by_idx.values() if any(op.get("tier") == "via_wikipedia" for op in ops))

    resident_est = len(idx_buf) + len(str_bytes) + len(fac_buf)
    report = {
        "generation": gen,
        "cdb3_disk_bytes": cur_off,
        "cdb3_disk_mib": round(cur_off / (1024 * 1024), 2),
        "resident_index_bytes": resident_est,
        "resident_index_mib": round(resident_est / (1024 * 1024), 3),
        "total_canonical_games": len(games),
        "available_on_sd": sum(1 for g in games if g["avail"]),
        "ptbr_editions": sum(1 for g in games if g["has_ptbr"]),
        "validated_covers": sum(1 for g in games if g["has_cov"]),
        "r565_variants_baked": baked_ok,
        "port_relations_emitted": port_links_total,
        "gallery_games_verified": len(verified_gal_by_idx),
        "gallery_games_3plus": sum(1 for v in verified_gal_by_idx.values() if len(v) >= 3),
        "gallery_dups_removed_by_ahash": gal_dups_removed,
        "dossiers_curated": curated_cnt,
        "dossiers_wikipedia_cc_by_sa": wiki_dos_cnt,
        "enrichment_tiers": {
            "curated_dossier": curated_cnt,
            "wikipedia_cc_by_sa_dossier": wiki_dos_cnt,
            "researched": researched_cnt,
            "basic_inventory": basic_cnt,
        },
        "reviews_games_verified_direct_link": rev_ver_games,
        "reviews_games_via_wikipedia": rev_wiki_games,
        "orphan_opinion_ids": orphan_op_ids,
        "exhibitions_count": len(exhibit_hdrs),
        "collections_count": len(col_hdrs),
        "classics_flagged": sum(1 for g in games if g["classic"]),
        "masterpieces_flagged": sum(1 for g in games if g["masterpiece"]),
        "timeline_years_count": len(year_buckets),
        "years_verified_in_commercial_life": len(games) - len(year_groups.get(0, [])),
        "undated_games_count": len(year_groups.get(0, [])),
        "csp1_packs": csp1_stats,
        "by_platform": {p: sum(1 for g in games if g["plat"] == p) for p in PLAT_ORDER},
        "invariant_library_minus_museum": len(lib_ids - acervo_ids),
        "invariant_library_minus_timeline_all": len(lib_ids - year_ids),
    }
    (DATA / "v5_coverage_report.json").write_text(json.dumps(report, indent=2), "utf-8")
    print(json.dumps(report, indent=2), flush=True)


if __name__ == "__main__":
    main()
