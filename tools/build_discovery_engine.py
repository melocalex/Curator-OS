#!/usr/bin/env python3
"""
tools/build_discovery_engine.py — Curator OS v6.1 Community-Driven Discovery Engine

Deterministic, explainable offline discovery compiler (ZERO paid LLM calls — reuses
the already-translated 4,758 clean bilingual community insights + 6,120 dossiers +
14,339 local relations + verified press reviews):

1. Extracts structured player insights (`curator-data/community_insights.json`):
   - Exact resolved game_id, original language, real source_post_id & permalink
   - Sentiment, main topic, 14 controlled discoverable game qualities
   - Recommendation / personal memory / comparison / unverified claim flags
   - Public GitHub compliant: stores structured insights + original editorial summaries
     (never bulk-redistributes restricted raw third-party post bodies).
2. Assigns the 14 controlled discoverable game qualities with explicit separation
   between `community_evidenced` and `editorial_evidenced` (NEVER inferred solely from genre!).
3. Computes the Hidden Gems Discovery Engine separating:
   - Popularity / mainstream familiarity (`pop_score`, from real catalog/franchise/review signals)
   - Positive evidence quality (`pos_evidence`, with log-dampened anti-viral dominance cap so
     1 viral 5,000-like post CANNOT beat 5+ independent detailed recommendations!)
   - Obscurity signal (`obscurity_score`, gating out mega-blockbusters!)
   - Confidence tier (`high` / `medium` / `low` / `none`)
4. Builds:
   - Hidden Gems Radar (`Why should I play this?` + supporting evidence + confidence)
   - Per-game "Why People Love It" bilingual synthesis (community vs historical separated)
   - Per-game "If You Love This, Try..." algorithmic shared-quality adjacent recommendations
     (strictly local SD library games, explicitly separated from documented relations)
   - Gated Brazilian Memory Shelf (requires verified BR historical basis OR >=2 independent
     Brazilian memories — 1 stray PT tweet never qualifies!)
5. Compiles compact offline CSP1 binary `v6_discovery.bin` (`pack_kind = 6`, ~250 KiB)
   and writes versioned manifest `curator-data/discovery_manifest.json` with SHA-256 hashes.
"""
from __future__ import annotations

import csv
import hashlib
import json
import math
import re
import sqlite3
import struct
import sys
import time
import zlib
from collections import Counter, defaultdict
from pathlib import Path
from typing import Any

REPO_ROOT = Path(__file__).resolve().parents[1]
if str(REPO_ROOT) not in sys.path:
    sys.path.insert(0, str(REPO_ROOT))
from studio.env_config import atomic_write_bytes, atomic_write_text, compute_catalog_gen, safe_write_json_guarded

REPO = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(REPO))
from pipeline.curator_store_v3 import norm_ascii

DATA = REPO / "curator-data"
SD_CURATOR = Path("/tmp/r36hd_sd/frogui/curator")
X_DB = REPO / "cache" / "x_harvester" / "x_production_2200.sqlite3"
DOSSIERS_V1 = REPO / "cache" / "dossier_pipeline_prod" / "dossiers_v1"

# ---------------------------------------------------------------------------
# 14 Controlled Discoverable Game Qualities (bit index 0..13 -> uint16_t mask)
# ---------------------------------------------------------------------------
QUALITIES: list[dict[str, Any]] = [
    {
        "bit": 0, "id": "great_soundtrack",
        "pt": "Trilha marcante", "en": "Great soundtrack",
        "re": re.compile(r"(?i)\b(soundtrack|ost\b|trilha sonora|trilha marcante|banger|bangers|chiptune|theme song|melod(?:y|ies|ia)|music is (?:so )?(?:good|great|amazing|incredible|fantastic)|m[uú]sica (?:incr[ií]vel|marcante|[oó]tima|boa)|yuzo koshiro|barry leitch|david wise|tim follin|naoki kodaka|nobuo uematsu|yasunori mitsuda|motoi sakuraba|kinuyo yamashita)\b"),
    },
    {
        "bit": 1, "id": "beautiful_pixel_art",
        "pt": "Pixel art primorosa", "en": "Beautiful pixel art",
        "re": re.compile(r"(?i)\b(pixel art|gorgeous|stunning|beautiful (?:art|visuals|graphics|sprites|game)|great (?:art|visuals|graphics|animation|sprites)|amazing (?:art|visuals|graphics|animation)|smooth animation|detailed sprites|art style|gr[aá]ficos? (?:lind|incr[ií]v|maravilh|impression)|visuais? (?:lind|incr[ií]v|maravilh|impression)|arte (?:impec|incr[ií]v|lind)|anima[cç][aã]o fluida|colorido e vibrante)\b"),
    },
    {
        "bit": 2, "id": "underrated_platformer",
        "pt": "Plataforma subestimado", "en": "Underrated platformer",
        "re": re.compile(r"(?i)\b((underrated|overlooked|forgotten|subestimado|esquecido|hidden gem|joia|p[eé]rola).{0,45}(platform|plataforma|jump|pulo)|(platformer|plataforma).{0,45}(underrated|gem|subestimado|brilhante|excelente|tight|preciso|inventiv))\b"),
    },
    {
        "bit": 3, "id": "challenging_combat",
        "pt": "Combate desafiador", "en": "Challenging combat",
        "re": re.compile(r"(?i)\b(challenging|brutal|tough|hard as nails|desafiador|dif[ií]cil mas justo|combate (?:fren[eé]t|precis|afiado|[oó]timo|incr[ií]vel)|tight controls|fast[- ]paced|action[- ]packed|fren[eé]tic|intense action|bullet hell|hardcore|satisfying combat|run[- ]and[- ]gun)\b"),
    },
    {
        "bit": 4, "id": "excellent_coop",
        "pt": "Excelente cooperativo", "en": "Excellent co-op",
        "re": re.compile(r"(?i)\b(co[- ]?op|cooperative|cooperativo|2[- ]?player|two[- ]?player|couch co-?op|multiplayer (?:divert|excelente|incr[ií]vel|great|fun|blast)|dois jogadores|jogar junto|com amigos|with friends|split[- ]?screen)\b"),
    },
    {
        "bit": 5, "id": "unique_mechanics",
        "pt": "Mecânicas únicas", "en": "Unique mechanics",
        "re": re.compile(r"(?i)\b(unique mechanic|mec[aâ]nicas? ([uú]nic|criativ|inventiv|inovador|origina)|innovative mechanic|clever mechanic|ahead of its time|[aà] frente de seu tempo|inventive gameplay|unique gameplay|gimmick that works|grappling|shape[- ]?shift|time[- ]?travel mechanic|gravity flip|drill mechanic)\b"),
    },
    {
        "bit": 6, "id": "strong_atmosphere",
        "pt": "Atmosfera envolvente", "en": "Strong atmosphere",
        "re": re.compile(r"(?i)\b(atmosphere|atmosfera|atmospheric|eerie|immersive|imersiv|haunting|moody|cyberpunk|gothic|g[oó]tic|noir|sombrio e envolvente|clima (?:incr[ií]vel|sombrio|envolvente|[uú]nico)|ambienta[cç][aã]o (?:incr[ií]vel|impec|envolvente|sombria)|melanchol)\b"),
    },
    {
        "bit": 7, "id": "compelling_story",
        "pt": "História cativante", "en": "Compelling story",
        "re": re.compile(r"(?i)\b(storyline|enredo|narrativa|roteiro|great story|amazing story|compelling story|emotional story|touching story|incredible story|plot twist|memorable ending|final emocionante|final incr[ií]vel|hist[oó]ria (?:incr[ií]vel|emocionante|cativante|profunda|surpreendente|marcante)|great writing|rich lore|di[aá]logos? (?:brilhant|engra[cç]ad|[oó]tim))\b"),
    },
    {
        "bit": 8, "id": "innovative_level_design",
        "pt": "Level design criativo", "en": "Innovative level design",
        "re": re.compile(r"(?i)\b(level design|design de fases|stage design|fases criativ|creative levels|clever levels|great levels|non[- ]linear|metroidvania|explora[cç][aã]o (?:recompensadora|livre|excelente)|rewarding exploration|secret paths|caminhos secretos|smart dungeon|clever puzzles)\b"),
    },
    {
        "bit": 9, "id": "short_but_memorable",
        "pt": "Curto e memorável", "en": "Short & memorable",
        "re": re.compile(r"(?i)\b(short but|curto mas|curto e|quick playthrough|pick up and play|arcade feel|high replayab|rejogabilidade|one sitting|uma sentada|bite[- ]sized|short and sweet|compact and memorable)\b"),
    },
    {
        "bit": 10, "id": "excellent_boss_fights",
        "pt": "Chefes memoráveis", "en": "Excellent boss fights",
        "re": re.compile(r"(?i)\b(boss fight|boss fights|boss battle|boss battles|boss rush|giant boss|amazing boss|great boss|epic boss|batalhas? de chefe|chefes? (?:memor[aá]v|incr[ií]v|[eé]pic|criativ|gigant|marcantes)|chef[oõ]es)\b"),
    },
    {
        "bit": 11, "id": "cult_classic",
        "pt": "Clássico cult", "en": "Cult classic",
        "re": re.compile(r"(?i)\b(cult classic|cl[aá]ssico cult|hidden gem|joia escondida|joia oculta|p[eé]rola|underrated|subestimado|overlooked|slept on|deserves more love|merece mais|cult following|unsung|forgotten gem|gem of a game)\b"),
    },
    {
        "bit": 12, "id": "brazilian_nostalgia",
        "pt": "Memória brasileira", "en": "Brazilian nostalgia",
        "re": re.compile(r"(?i)\b(tectoy|tec toy|locadora|brasil|brazil|alugava|alugar fita|turma da m[oô]nica|chapolim|allejo|master system no brasil|s[ií]tio do picapau|show do milh[aã]o)\b"),
    },
    {
        "bit": 13, "id": "unusual_hardware_achievement",
        "pt": "Feito técnico", "en": "Hardware achievement",
        "re": re.compile(r"(?i)\b(mode 7|sa-1|super fx|fx chip|push(?:ed|ing) the hardware|limite do hardware|feito t[eé]cnico|technical marvel|impressive on|impossible port|60 ?fps|smooth scrolling|parallax scrolling|blast processing|voice synthesis|chip especial|expansion chip|hardware marvel|pushed the (?:nes|snes|genesis|mega drive|gba|sms|master system|game boy))\b"),
    },
    {
        "bit": 14, "id": "tight_arcade_feel",
        "pt": "Ação arcade afiada", "en": "Tight arcade feel",
        "re": re.compile(r"(?i)\b(arcade[- ]?perfect|pure fun|so much fun|holds up|addictive|viciante|responsive controls|tight gameplay|polished gameplay|pure arcade|high score|score attack|beat[- ]?'?em[- ]?up gem|shoot[- ]?'?em[- ]?up|shmup|super fun|divertid[ií]ssimo|jogabilidade (?:afiada|deliciosa|precisa|viciante|excelente|fren[eé]tica|fluida)|envelheceu (?:muito )?bem|muito gostoso de jogar)\b"),
    },
    {
        "bit": 15, "id": "standout_port",
        "pt": "Versão memorável", "en": "Standout edition",
        "re": re.compile(r"(?i)\b(best version|melhor vers[aã]o|great port|[oó]timo port|impressive port|surprisingly good port|better than the arcade|melhor que o arcade|portable gem|vers[aã]o (?:incr[ií]vel|surpreendente|superior|exclusiva|definitiva)|definitive version|superior version|conversion|convers[aã]o impressionante|adaptation|adapta[cç][aã]o (?:brasileira|oficial|incr[ií]vel))\b"),
    },
]

# Heuristic weights (explicitly documented as uncalibrated heuristics!)
HEURISTIC_WEIGHTS = {
    "weights_status": "heuristic_uncalibrated",
    "positive_evidence_weight": 0.42,
    "independent_voices_weight": 0.24,
    "specificity_weight": 0.16,
    "editorial_and_press_weight": 0.10,
    "obscurity_weight": 0.08,
    "anti_viral_engagement_cap_share": 0.18,
    "certified_min_pos_evidence": 36.0,
    "certified_min_obscurity": 46.0,
    "certified_max_popularity": 56.0,
    "community_max_popularity": 64.0,
    "curious_max_popularity": 48.0,
    "max_negative_ratio": 0.40,
}

# Release-level canonical household blockbusters (NEVER blanket-ban an entire franchise!
# Obscure handheld/8-bit spin-offs like Donkey Kong '94 GB, Mario's Picross, Metroid II,
# Sonic Chaos SMS, Knuckles' Chaotix 32X, or Street Fighter II' SMS are evaluated individually!)
CANONICAL_BLOCKBUSTER_IDS = {
    "snes_super_mario_world", "snes_super_mario_all_stars", "snes_super_mario_all_stars_super_mario_world",
    "snes_super_mario_all_stars_and_super_mario_worl", "snes_super_mario_kart",
    "snes_super_mario_rpg", "snes_super_mario_rpg_legend_of_the_seven_stars",
    "snes_super_mario_world_2_yoshi_s_island", "snes_yoshis_island", "snes_mario_paint",
    "nes_mario_bros", "nes_super_mario_bros", "nes_super_mario_bros_2", "nes_super_mario_bros_3",
    "gb_super_mario_land", "gb_super_mario_land_2_6_golden_coins",
    "gba_mario_kart_super_circuit", "gba_super_mario_advance", "gba_super_mario_advance_2",
    "gba_super_mario_advance_2_super_mario_world", "gba_super_mario_advance_3", "gba_super_mario_advance_4",
    "gba_mario_luigi_superstar_saga",
    "snes_zelda_alttp", "snes_the_legend_of_zelda_a_link_to_the_past",
    "nes_the_legend_of_zelda", "nes_zelda_ii_the_adventure_of_link",
    "gb_zelda_links_awakening", "gb_the_legend_of_zelda_link_s_awakening", "gb_the_legend_of_zelda_link_s_awakening_dx",
    "gb_the_legend_of_zelda_oracle_of_ages", "gb_the_legend_of_zelda_oracle_of_seasons",
    "gba_the_legend_of_zelda_the_minish_cap",
    "snes_chrono_trigger", "nes_final_fantasy", "snes_final_fantasy_iii", "snes_final_fantasy_ii", "snes_secret_of_mana",
    "snes_earthbound", "snes_super_metroid", "gb_metroid_ii_return_of_samus", "gba_metroid_fusion", "gba_metroid_zero_mission",
    "gb_donkey_kong", "snes_donkey_kong_country", "snes_donkey_kong_country_2", "snes_donkey_kong_country_3",
    "gba_donkey_kong_country", "gba_donkey_kong_country_2", "gba_donkey_kong_country_3",
    "sega_sonic_the_hedgehog", "sega_sonic_2", "sega_sonic_the_hedgehog_2",
    "sega_sonic_3", "sega_sonic_the_hedgehog_3", "sega_sonic_knuckles", "gba_sonic_advance",
    "sega_streets_of_rage", "sega_streets_of_rage_2",
    "snes_street_fighter_ii", "snes_street_fighter_ii_turbo", "snes_super_street_fighter_ii",
    "snes_street_fighter_alpha_2", "sega_street_fighter_ii_special_champion_edition", "SMS_street_fighter_ii",
    "snes_mortal_kombat", "snes_mortal_kombat_ii", "sega_mortal_kombat", "sega_mortal_kombat_ii",
    "snes_ultimate_mortal_kombat_3", "sega_ultimate_mortal_kombat_3",
    "nes_mega_man_2", "nes_mega_man_3", "nes_mega_man_4", "nes_mega_man_6", "snes_mega_man_x", "snes_mega_man_x3",
    "gba_castlevania_aria_of_sorrow", "snes_super_castlevania_iv", "nes_castlevania", "nes_contra", "snes_contra_iii_the_alien_wars",
    "nes_metal_gear", "gb_tetris", "nes_tetris", "nes_pac_man", "gba_golden_sun", "gba_golden_sun_the_lost_age",
    "gba_fire_emblem", "gba_fire_emblem_the_sacred_stones", "gba_advance_wars",
    "snes_aladdin", "sega_aladdin", "snes_the_lion_king", "sega_the_lion_king",
    "snes_f_zero", "snes_star_fox", "snes_kirby_super_star", "nes_kirby_s_adventure",
    "gba_kirby_nightmare_in_dream_land", "gba_kirby_the_amazing_mirror",
    "snes_top_gear", "SMS_phantasy_star", "sms_alex_kidd",
}

# Only mass-market annual sports / licensed kids tie-ins (NEVER blanket-ban Nintendo/Sega/Capcom/Konami franchises!)
MASS_LICENSE_NOISE_RE = re.compile(
    r"(?i)\b(pok[eé]mon\s*[-:]?\s*(?:red|blue|yellow|gold|silver|crystal|ruby|sapphire|emerald|firered|leafgreen)|"
    r"fifa \d|madden|nba live|nhl \d|wwf |wwe |barbie|spongebob|bratz|dora the explorer|"
    r"mary[- ]kate|hannah montana|high school musical|lizzie mcguire|cheetah girls|"
    r"power rangers|yu-gi-oh|ben 10|scooby[- ]doo|harry potter|shrek|madagascar|cars \d|"
    r"finding nemo|incredibles|rugrats|rocket power|jimmy neutron|fairly oddparents|"
    r"cinderella|princess|polly pocket|my little pony|strawberry shortcake|care bears|"
    r"donkey kong jr\.? math|2 games in 1|2 in 1|3 in 1|4 in 1|action replay|game genie)\b"
)

POS_RE = re.compile(
    r"(?i)\b(love|loved|loving|amazing|awesome|great|best|masterpiece|gem|underrated|overlooked|"
    r"fantastic|brilliant|incredible|favorite|favourite|recommend|must[- ]play|banger|peak|goated|"
    r"timeless|superb|enjoyed|impressive|polished|beloved|standout|top tier|so good|really good|"
    r"phenomenal|holds up|charming|gorgeous|stunning|outstanding|sublime|wonderful|terrific|"
    r"fun|addictive|classic|beat this|just beat|finished this|so much fun|pure gold|solid game|"
    r"worth playing|highly recommend|still great|still amazing|still good|blast to play|"
    r"amo|amava|adoro|incr[ií]vel|maravilhoso|excelente|obra[- ]prima|p[eé]rola|joia|recomendo|"
    r"joga[cç]o|bom demais|fant[aá]stico|divertido|perfeito|subestimado|sensacional|espetacular|"
    r"brilhante|primoroso|impec[aá]vel|[oó]timo|[oó]tima|vale muito|surpreendente|zerei|viciante|marcou)\b"
)
NEG_RE = re.compile(
    r"(?i)\b(terrible|awful|worst|trash|garbage|horrible|unplayable|broken|boring|frustrating|sucks|bad game|"
    r"hate|hated|disappointing|mediocre|janky|clunky|horr[ií]vel|p[eé]ssimo|lixo|injog[aá]vel|chato|frustrante|ruim|decepcionante)\b"
)
REC_RE = re.compile(
    r"(?i)\b(recommend|must[- ]play|should play|give it a try|check out|worth playing|play this|don't sleep on|slept on|"
    r"hidden gem|underrated|recomendo|vale muito|jogue|vale a pena|experimente|n[aã]o perca|p[eé]rola|joia escondida)\b"
)
MEM_RE = re.compile(
    r"(?i)\b(childhood|grew up|remember|back in|when i was|my first|rental|rented|played this with|nostalgia|"
    r"inf[aâ]ncia|lembro|saudade|locadora|alugava|zerei|meu primeiro|quando era crian[cç]a|joguei muito)\b"
)
CMP_RE = re.compile(
    r"(?i)\b(better than|worse than|superior to|compared to|vs\.?|versus|version|port|remake|snes vs|genesis vs|"
    r"melhor que|pior que|comparado|vers[aã]o de|no mega drive|no snes|no nes|no gba)\b"
)
CLAIM_RE = re.compile(
    r"(?i)\b(cheat|code|password|secret|easter egg|rumor|rumour|prototype|unreleased|cut content|unused|glitch|bug|supposedly|reportedly|"
    r"c[oó]digo|senha|segredo|boato|prot[oó]tipo|supostamente|dizem que)\b"
)
# Verified Brazilian historical game IDs (TecToy / Brazil icons with documented history)
VERIFIED_BR_HISTORY_IDS = {
    "SMS_monica_no_castelo_do_dragao",
    "SMS_chapolim_x_dracula_um_duelo_assustador",
    "SMS_turma_da_monica_em_o_resgate",
    "sega_turma_da_monica_na_terra_dos_monstros",
    "SMS_ferias_frustradas_do_pica_pau",
    "SMS_phantasy_star",
    "SMS_alex_kidd_in_miracle_world",
    "SMS_wonder_boy_in_monster_land",
    "SMS_geraldinho",
    "SMS_sapo_xule_vs_os_invasores_do_brejo",
    "SMS_sapo_xule_s_o_s_lagoa_poluida",
    "SMS_castelo_ra_tim_bum",
    "SMS_sitio_do_picapau_amarelo",
    "SMS_20_em_1",
    "SMS_super_futebol_ii",
    "snes_top_gear",
    "snes_top_gear_2",
    "snes_top_gear_3000",
    "snes_international_superstar_soccer_deluxe",
    "snes_international_superstar_soccer",
    "snes_rock_n_roll_racing",
    "sega_streets_of_rage_2",
    "sega_yu_yu_hakusho_sunset_fighters",
    "sega_show_do_milhao",
    "sega_show_do_milhao_volume_2",
}


class StrPool:
    def __init__(self) -> None:
        self.buf = bytearray(b"\x00")
        self.map: dict[str, int] = {"": 0}

    def add(self, s: str | None) -> int:
        if not s:
            return 0
        s = str(s).replace("\x00", "").strip()
        if not s:
            return 0
        if s in self.map:
            return self.map[s]
        off = len(self.buf)
        self.buf.extend(s.encode("utf-8") + b"\x00")
        self.map[s] = off
        return off


def build_csp1_pack(pack_kind: int, flags: int, entry_count: int, sub_count: int, body: bytes, strs: bytes, ver: int = 1) -> bytes:
    payload = body + strs
    crc = zlib.crc32(payload) & 0xFFFFFFFF
    hdr = struct.pack("<4sHHIIIII", b"CSP1", ver, pack_kind, flags, entry_count, sub_count, len(strs), crc)
    return hdr + payload


def _sha256_file(p: Path) -> str:
    h = hashlib.sha256()
    with p.open("rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def _extract_attributes(text: str) -> list[str]:
    found = []
    for q in QUALITIES:
        if q["re"].search(text):
            found.append(q["id"])
    return found


def _qual_mask_from_ids(qids: list[str] | set[str]) -> int:
    by_id = {q["id"]: q["bit"] for q in QUALITIES}
    m = 0
    for qid in qids:
        if qid in by_id:
            m |= (1 << by_id[qid])
    return m


def _qual_labels(mask: int, lang: str, limit: int = 3) -> list[str]:
    out = []
    for q in QUALITIES:
        if mask & (1 << q["bit"]):
            out.append(q[lang])
            if len(out) >= limit:
                break
    return out


def _smart_trim(text: str, max_len: int = 215) -> str:
    s = re.sub(r"[\u3000-\u9fff\uf900-\ufaff\U0001f000-\U0001ffff]+", "", text or "")
    s = re.sub(r"\(\s*,\s*", "(", s)
    s = re.sub(r"\(\s*\)", "", s)
    s = re.sub(r"\s+", " ", s).strip()
    if len(s) <= max_len:
        return s
    # Try to cut cleanly at sentence end
    cut = s[:max_len]
    for sep in (". ", "! ", "? "):
        idx = cut.rfind(sep)
        if idx >= max_len // 2:
            return cut[: idx + 1].strip()
    # Otherwise cut cleanly at word boundary without dangling prepositions/connectors
    sp = cut.rfind(" ")
    base = cut[:sp].rstrip(",;:-– ") if sp >= max_len // 2 else cut[: max_len - 3].rstrip()
    dangling = {"de", "da", "do", "dos", "das", "em", "no", "na", "nos", "nas", "com", "para", "por", "e", "ou", "que", "um", "uma", "o", "a", "os", "as", "of", "in", "on", "to", "for", "with", "and", "or", "the", "a", "an"}
    for _ in range(3):
        parts = base.rsplit(" ", 1)
        if len(parts) == 2 and parts[1].lower().strip(",;:-") in dangling and len(parts[0]) >= max_len // 3:
            base = parts[0].rstrip(",;:-– ")
        else:
            break
    return base + "..."


def _classify_sentiment(text: str, category: str, attrs: list[str] | None = None) -> str:
    pos_hits = len(POS_RE.findall(text))
    neg_hits = len(NEG_RE.findall(text))
    if category in ("hidden_gem", "brazil_memory") and neg_hits == 0:
        pos_hits += 1
    # If post cites >=2 positive gameplay qualities with zero negative critique, treat as positive
    if attrs and neg_hits == 0:
        non_br = [a for a in attrs if a != "brazilian_nostalgia"]
        if len(non_br) >= 2:
            pos_hits += 1
    if pos_hits > 0 and neg_hits > 0:
        return "mixed" if neg_hits >= pos_hits else "positive"
    if pos_hits > 0:
        return "positive"
    if neg_hits > 0:
        return "negative"
    return "neutral"


def _classify_topic(text: str, category: str, attrs: list[str]) -> str:
    if category == "tip_secret" or CLAIM_RE.search(text):
        return "secret_claim"
    if category == "brazil_memory" or "brazilian_nostalgia" in attrs:
        return "nostalgia_memory"
    if category == "version_compare" or CMP_RE.search(text):
        return "version_comparison"
    if category == "dev_trivia":
        return "dev_trivia"
    if category == "hidden_gem" or REC_RE.search(text):
        return "recommendation"
    if "great_soundtrack" in attrs:
        return "soundtrack"
    if "beautiful_pixel_art" in attrs:
        return "visuals"
    if MEM_RE.search(text):
        return "nostalgia_memory"
    return "general_opinion"


def _parse_press_score(score_str: str) -> float | None:
    s = (score_str or "").strip()
    m = re.match(r"^(\d+(?:\.\d+)?)\s*/\s*(\d+(?:\.\d+)?)$", s)
    if m:
        num, den = float(m.group(1)), float(m.group(2))
        if den > 0 and num <= den:
            return round(100.0 * num / den, 1)
    m2 = re.match(r"^(\d+(?:\.\d+)?)%$", s)
    if m2:
        val = float(m2.group(1))
        if 0 <= val <= 100:
            return round(val, 1)
    return None


def _build_editorial_summary(title: str, lang: str, attrs: list[str], sentiment: str, topic: str, is_rec: bool, is_mem: bool) -> tuple[str, str]:
    """Generate a 100% original, compliant editorial summary of an insight (never verbatim redistribution)."""
    q_pt = [q["pt"].lower() for q in QUALITIES if q["id"] in attrs][:3]
    q_en = [q["en"].lower() for q in QUALITIES if q["id"] in attrs][:3]
    lg = lang.upper()
    if q_pt:
        join_pt = ", ".join(q_pt[:-1]) + (f" e {q_pt[-1]}" if len(q_pt) > 1 else q_pt[0])
        join_en = ", ".join(q_en[:-1]) + (f" and {q_en[-1]}" if len(q_en) > 1 else q_en[0])
        if is_rec:
            pt = f"Recomendação da comunidade ({lg}) destacando {join_pt}."
            en = f"Community recommendation ({lg}) highlighting {join_en}."
        elif is_mem:
            pt = f"Memória de jogador ({lg}) relembrando {join_pt}."
            en = f"Player memory ({lg}) recalling {join_en}."
        elif sentiment == "negative":
            pt = f"Crítica de jogador ({lg}) comentando {join_pt}."
            en = f"Player critique ({lg}) commenting on {join_en}."
        else:
            pt = f"Opinião da comunidade ({lg}) destacando {join_pt}."
            en = f"Community perspective ({lg}) noting {join_en}."
    else:
        if topic == "secret_claim":
            pt = f"Comentário da comunidade ({lg}) citando uma dica ou curiosidade sobre {title}."
            en = f"Community commentary ({lg}) sharing a gameplay tip or trivia about {title}."
        elif topic == "version_comparison":
            pt = f"Comparação da comunidade ({lg}) entre edições de plataformas diferentes."
            en = f"Community comparison ({lg}) across platform editions."
        elif is_mem:
            pt = f"Relato nostálgico de jogador ({lg}) sobre {title}."
            en = f"Nostalgic player memory ({lg}) about {title}."
        elif is_rec:
            pt = f"Indicação positiva da comunidade retrô ({lg}) para conhecer {title}."
            en = f"Positive retro community recommendation ({lg}) to try {title}."
        elif sentiment == "negative":
            pt = f"Relato crítico ou misto de jogador ({lg}) sobre {title}."
            en = f"Critical or mixed player feedback ({lg}) on {title}."
        else:
            pt = f"Comentário de jogador ({lg}) sobre {title}."
            en = f"Player commentary ({lg}) on {title}."
    return pt, en


def main() -> int:
    t0 = time.time()
    force = "--force" in sys.argv
    if not X_DB.is_file() and not force:
        print(
            f"ERROR: Missing required local cache DB {X_DB}. Refusing to overwrite versioned curator-data/*.json with empty data. "
            "Restore cache/ or pass --force.",
            file=sys.stderr,
        )
        return 2

    # 1. Load catalog in EXACT CDB3 globally A-Z sorted order!
    cat_rows = list(csv.DictReader((DATA / "catalog.tsv").open(encoding="utf-8", errors="ignore"), delimiter="\t"))
    cat_rows.sort(key=lambda r: (
        norm_ascii((r.get("sort_title") or r.get("title") or r.get("id") or "").strip()).lower(),
        (r.get("title") or "").strip().lower(),
    ))
    n_games = len(cat_rows)
    id_to_idx = {r["id"]: i for i, r in enumerate(cat_rows)}
    cat_by_id = {r["id"]: r for r in cat_rows}
    print(f"Loaded & A-Z sorted catalog: {n_games} games", flush=True)

    dd = json.loads((DATA / "deep_dossiers.json").read_text("utf-8"))
    ops = json.loads((DATA / "verified_opinions.json").read_text("utf-8"))
    rels = json.loads((DATA / "relations.json").read_text("utf-8"))

    # Fix secrets_legends.json tag case mismatch identified in Phase 1 audit!
    sec_path = DATA / "secrets_legends.json"
    if sec_path.is_file():
        secs = json.loads(sec_path.read_text("utf-8"))
        tag_fixed = 0
        for s in secs:
            tg = str(s.get("tag") or "")
            if tg == "verified":
                s["tag"] = "VERIFIED_FACT"
                tag_fixed += 1
            elif tg == "reported":
                s["tag"] = "UNCONFIRMED_DEBUNKED"
                tag_fixed += 1
        if tag_fixed:
            safe_write_json_guarded(sec_path, secs, force=force, indent=2)
            print(f"Normalized {tag_fixed} secrets_legends.json tags to uppercase CDB3 schema", flush=True)

    # 2. Extract structured insights from ALL 4,758 clean translated X posts (ZERO new LLM calls!)
    insights_by_game: dict[str, list[dict[str, Any]]] = defaultdict(list)
    all_insights: list[dict[str, Any]] = []
    seen_text_fp: dict[str, set[str]] = defaultdict(set)  # deduplicate near-identical retweets per game!

    if X_DB.is_file():
        xc = sqlite3.connect(str(X_DB))
        xc.row_factory = sqlite3.Row
        rows = xc.execute(
            """
            SELECT t.tweet_id, t.game_id, t.orig_lang, t.text_pt, t.text_en,
                   p.like_count, p.retweet_count, p.category, p.permalink, p.created_at
            FROM x_post_translations t
            JOIN x_posts p ON p.tweet_id = t.tweet_id
            WHERE t.is_game_related = 1
            ORDER BY p.like_count DESC
            """
        ).fetchall()
        xc.close()

        for r in rows:
            gid = r["game_id"]
            if gid not in id_to_idx:
                continue
            tpt = (r["text_pt"] or "").strip()
            ten = (r["text_en"] or "").strip()
            if len(tpt) < 18 or len(ten) < 18:
                continue
            # Near-duplicate suppression per game (first 48 alnum chars)
            fp = re.sub(r"[^a-z0-9]+", "", ten.lower())[:48]
            if fp in seen_text_fp[gid]:
                continue
            seen_text_fp[gid].add(fp)

            combined = f"{ten} {tpt}"
            cat = r["category"] or "player_opinion"
            lang = (r["orig_lang"] or "en").lower()
            attrs = _extract_attributes(combined)
            sentiment = _classify_sentiment(combined, cat, attrs)
            topic = _classify_topic(combined, cat, attrs)
            is_rec = bool(cat == "hidden_gem" or REC_RE.search(combined))
            is_mem = bool(cat == "brazil_memory" or MEM_RE.search(combined))
            compares = bool(cat == "version_compare" or CMP_RE.search(combined))
            unverified_claim = bool(cat == "tip_secret" or CLAIM_RE.search(combined))
            if lang == "pt" and (is_mem or "tectoy" in combined.lower() or "locadora" in combined.lower() or "brasil" in combined.lower()):
                if "brazilian_nostalgia" not in attrs:
                    attrs.append("brazilian_nostalgia")

            likes = int(r["like_count"] or 0)
            conf = "high" if (len(attrs) >= 2 and len(ten) >= 70) else ("medium" if (len(attrs) >= 1 or len(ten) >= 50) else "low")
            vstat = "reported_unconfirmed" if unverified_claim else "community_opinion"
            title = cat_by_id[gid]["title"]
            sum_pt, sum_en = _build_editorial_summary(title, lang, attrs, sentiment, topic, is_rec, is_mem)

            ins = {
                "game_id": gid,
                "game_title": title,
                "platform": cat_by_id[gid]["platform"],
                "insight_type": "positive_recommendation" if (is_rec and sentiment == "positive") else (
                    "reported_secret" if unverified_claim else (
                        "brazilian_memory" if (lang == "pt" and "brazilian_nostalgia" in attrs) else (
                            "version_comparison" if compares else f"{sentiment}_{topic}"
                        )
                    )
                ),
                "attributes": attrs,
                "sentiment": sentiment,
                "main_topic": topic,
                "is_recommendation": is_rec,
                "is_personal_memory": is_mem,
                "compares_other_game": compares,
                "has_unverified_claim": unverified_claim,
                "original_language": lang,
                "confidence": conf,
                "verification_status": vstat,
                "likes": likes,
                "source_platform": "x",
                "source_post_id": str(r["tweet_id"]),
                "source_permalink": str(r["permalink"] or ""),
                "created_at": str(r["created_at"] or "")[:10],
                "summary_pt": sum_pt,
                "summary_en": sum_en,
            }
            insights_by_game[gid].append(ins)
            all_insights.append(ins)

    print(f"Extracted {len(all_insights)} deduplicated structured insights across {len(insights_by_game)} games", flush=True)

    # 3. Extract verified press scores & editorial-evidenced qualities per game
    press_scores: dict[str, list[float]] = defaultdict(list)
    press_entries_by_game: dict[str, list[dict[str, Any]]] = defaultdict(list)
    for gid, lst in ops.items():
        if gid not in id_to_idx:
            continue
        for o in lst:
            src = str(o.get("source") or "")
            if src.startswith("X · "):
                continue
            press_entries_by_game[gid].append(o)
            sc = _parse_press_score(str(o.get("score") or ""))
            if sc is not None:
                press_scores[gid].append(sc)

    # Compute franchise frequency across catalog for objective familiarity/obscurity signals
    title_root_freq: Counter[str] = Counter()
    for r in cat_rows:
        root = re.split(r"[:\-–(]", (r.get("title") or "").lower())[0].strip()
        root = re.sub(r"\b(ii|iii|iv|v|vi|2|3|4|5|6|64|dx|advance|special|deluxe)\b", "", root).strip()
        if len(root) >= 4:
            title_root_freq[root] += 1

    # Load secrets count per game for Forgotten & Curious distinctiveness signal
    secrets_by_gid: Counter[str] = Counter()
    if sec_path.is_file():
        for _s in json.loads(sec_path.read_text("utf-8")):
            if isinstance(_s, dict) and _s.get("game_id"):
                secrets_by_gid[_s["game_id"]] += 1

    # 4. Score ALL 6,120 games: release-level popularity, positive evidence, obscurity, confidence, & 3 Discovery Categories!
    game_meta: list[dict[str, Any]] = []
    radar_candidates: list[dict[str, Any]] = []
    brazil_candidates: list[dict[str, Any]] = []
    research_opportunities: list[dict[str, Any]] = []

    for gi, r in enumerate(cat_rows):
        gid = r["id"]
        title = r["title"]
        plat = r["platform"]
        d = dd.get(gid) or {}
        ins_list = insights_by_game.get(gid) or []
        p_scores = press_scores.get(gid) or []
        avg_press = (sum(p_scores) / len(p_scores)) if p_scores else None
        rel_cnt = len(rels.get(gid) or [])

        # Community-evidenced qualities (ONLY from positive/neutral/mixed insights!)
        comm_q_counts: Counter[str] = Counter()
        pos_ins = [x for x in ins_list if x["sentiment"] == "positive"]
        neg_ins = [x for x in ins_list if x["sentiment"] == "negative"]
        mix_ins = [x for x in ins_list if x["sentiment"] == "mixed"]
        rec_ins = [x for x in ins_list if x["is_recommendation"] and x["sentiment"] != "negative"]
        hg_ins = [x for x in ins_list if "cult_classic" in x["attributes"] and x["sentiment"] != "negative"]
        unver_cnt = sum(1 for x in ins_list if x["has_unverified_claim"])
        pt_ins = [x for x in ins_list if x["original_language"] == "pt" and x["sentiment"] != "negative"]

        for x in ins_list:
            if x["sentiment"] in ("positive", "neutral", "mixed"):
                for a in x["attributes"]:
                    comm_q_counts[a] += 1
        comm_qual_mask = _qual_mask_from_ids(comm_q_counts.keys())

        # Editorial-evidenced qualities (strictly from explicit prose — NEVER inferred from genre!)
        edit_text = " ".join(str(d.get(k) or "") for k in ("audio_en", "audio_pt", "world_en", "world_pt", "why_en", "dev_en", "trivia_en", "legacy_en", "versions_en"))
        edit_attrs = _extract_attributes(edit_text)
        if gid in VERIFIED_BR_HISTORY_IDS and "brazilian_nostalgia" not in edit_attrs:
            edit_attrs.append("brazilian_nostalgia")
        elif gid not in VERIFIED_BR_HISTORY_IDS and "tectoy" not in edit_text.lower() and "locadora" not in edit_text.lower():
            edit_attrs = [a for a in edit_attrs if a != "brazilian_nostalgia"]
        edit_qual_mask = _qual_mask_from_ids(edit_attrs)
        all_qual_mask = comm_qual_mask | edit_qual_mask

        # A. Release-Level Popularity / Mainstream Familiarity (0..100 — evaluates INDIVIDUAL release, not entire publisher/franchise!)
        root = re.split(r"[:\-–(]", title.lower())[0].strip()
        root = re.sub(r"\b(ii|iii|iv|v|vi|2|3|4|5|6|64|dx|advance|special|deluxe)\b", "", root).strip()
        fam_count = title_root_freq.get(root, 1)
        is_blockbuster = (gid in CANONICAL_BLOCKBUSTER_IDS)
        is_noise_license = bool(MASS_LICENSE_NOISE_RE.search(title))
        pop_score = 0.0
        if is_blockbuster:
            pop_score += 78.0
        if is_noise_license:
            pop_score += 72.0
        # Moderate catalog-family signal (capped so spin-offs stay eligible!)
        pop_score += min(16.0, max(0, fam_count - 1) * 3.0)
        pop_score += min(14.0, len(p_scores) * 4.5)
        if d.get("tier") == "curated" and is_blockbuster:
            pop_score += 12.0
        if len(ins_list) >= 5 and sum(x["likes"] for x in ins_list) >= 2500:
            pop_score += 14.0
        pop_score = min(100.0, pop_score)

        # B. Positive Evidence Quality (0..100) — ANTI-VIRAL DOMINANCE!
        n_pos = len(pos_ins)
        n_tot = len(ins_list)
        neg_ratio = (len(neg_ins) / n_tot) if n_tot > 0 else 0.0
        voices_pts = min(46.0, 16.0 * math.log1p(n_pos * 1.6))  # 1->15.3, 2->23.0, 3->28.1, 4->32.0, 5->35.2
        rec_pts = min(18.0, len(rec_ins) * 8.0 + len(hg_ins) * 7.0)
        spec_pts = min(18.0, len(comm_q_counts) * 5.0)
        eng_pts = min(14.0, sum(min(7.0, 2.5 * math.log1p(x["likes"]) / math.log1p(50)) for x in pos_ins))
        press_pts = 0.0
        if avg_press is not None:
            if avg_press >= 82:
                press_pts = 14.0
            elif avg_press >= 72:
                press_pts = 8.0
            elif avg_press < 55:
                press_pts = -14.0
        pos_evidence = max(0.0, min(100.0, voices_pts + rec_pts + spec_pts + eng_pts + press_pts - (neg_ratio * 28.0)))

        # C. Obscurity Signal (0..100, release-specific!)
        obscurity = max(0.0, 92.0 - pop_score)
        if hg_ins:
            obscurity = min(100.0, obscurity + 12.0)
        if len(p_scores) == 0:
            obscurity = min(100.0, obscurity + 6.0)
        if plat in ("SMS", "gg", "32x", "ngpc", "sega", "nes", "gb"):
            obscurity = min(100.0, obscurity + 5.0)

        # D. Confidence Tier (0=none, 1=single-voice/editorial, 2=medium, 3=high)
        q_comm_n = len(comm_q_counts)
        q_all_n = all_qual_mask.bit_count()
        if n_pos >= 3 and (q_comm_n >= 1 or len(rec_ins) >= 1):
            gem_conf = 3
        elif n_pos >= 2 and (q_comm_n >= 1 or q_all_n >= 2 or (avg_press is not None and avg_press >= 74)):
            gem_conf = 3 if (n_pos >= 3 or q_comm_n >= 3) else 2
        elif n_pos >= 1 and (len(rec_ins) >= 1 or len(hg_ins) >= 1 or q_comm_n >= 2 or (avg_press is not None and avg_press >= 78)):
            gem_conf = 2 if (q_comm_n >= 2 or len(hg_ins) >= 1 or (avg_press is not None and avg_press >= 78)) else 1
        elif n_pos >= 1 and q_all_n >= 1:
            gem_conf = 1
        elif (d.get("tier") == "curated" or (avg_press is not None and avg_press >= 82)) and not is_blockbuster and not is_noise_license:
            gem_conf = 2 if (avg_press is not None and avg_press >= 84) else 1
        else:
            gem_conf = 0

        # E. THREE HONEST DISCOVERY CATEGORIES (bit0=Certified Hidden Gems, bit1=Community Discoveries, bit2=Forgotten & Curious)
        cat_mask = 0
        # Cat 0: Certified Hidden Gems (high-precision overlooked gems with strong multi-signal evidence!)
        is_certified = (
            not is_blockbuster
            and not is_noise_license
            and pop_score <= HEURISTIC_WEIGHTS["certified_max_popularity"]
            and obscurity >= HEURISTIC_WEIGHTS["certified_min_obscurity"]
            and neg_ratio <= 0.35
            and (
                (n_pos >= 2 and (q_comm_n >= 1 or q_all_n >= 2) and pos_evidence >= HEURISTIC_WEIGHTS["certified_min_pos_evidence"])
                or (n_pos >= 1 and avg_press is not None and avg_press >= 78 and q_all_n >= 1)
                or (n_pos >= 1 and len(hg_ins) >= 1 and q_comm_n >= 2 and pos_evidence >= 42.0)
                or (d.get("tier") == "curated" and edit_qual_mask.bit_count() >= 2)
                or (avg_press is not None and avg_press >= 85 and edit_qual_mask.bit_count() >= 2)
            )
        )
        if is_certified:
            cat_mask |= 1

        # Cat 1: Community Discoveries (specific player recommendations with transparent evidence strength!)
        is_comm_disc = (
            not is_blockbuster
            and not is_noise_license
            and pop_score <= HEURISTIC_WEIGHTS["community_max_popularity"]
            and neg_ratio <= HEURISTIC_WEIGHTS["max_negative_ratio"]
            and n_pos >= 1
            and (q_comm_n >= 1 or len(rec_ins) >= 1 or n_pos >= 2)
        )
        if is_comm_disc:
            cat_mask |= 2

        # Cat 2: Forgotten & Curious (distinctive overlooked games with unusual mechanics, hardware feats,
        # regional/Brazilian curiosities, standout ports, or verified dev anecdotes/secrets!)
        curious_bits = _qual_mask_from_ids(["unique_mechanics", "unusual_hardware_achievement", "brazilian_nostalgia", "standout_port", "strong_atmosphere", "cult_classic"])
        has_hook = bool((d.get("hook_en") or "").strip()) and len((d.get("hook_en") or "").strip()) >= 28
        has_trivia = bool((d.get("trivia_en") or "").strip()) and len((d.get("trivia_en") or "").strip()) >= 55
        has_secret = secrets_by_gid.get(gid, 0) > 0
        is_curious = (
            not is_blockbuster
            and not is_noise_license
            and pop_score <= HEURISTIC_WEIGHTS["curious_max_popularity"]
            and obscurity >= 52.0
            and neg_ratio <= 0.35
            and has_hook
            and (
                ((all_qual_mask & curious_bits).bit_count() >= 2 and (has_trivia or has_secret or n_pos >= 1 or (avg_press is not None and avg_press >= 72)))
                or (has_secret and all_qual_mask.bit_count() >= 2)
                or (gid in VERIFIED_BR_HISTORY_IDS and not is_blockbuster and all_qual_mask != 0)
            )
        )
        if is_curious:
            cat_mask |= 4
            if gem_conf == 0:
                gem_conf = 1

        qualifies_radar = (cat_mask != 0)
        gem_score = 0
        if qualifies_radar:
            eff_pos = pos_evidence if n_pos > 0 else (56.0 if (avg_press is not None and avg_press >= 82) else (44.0 if has_trivia or has_secret else 36.0))
            eff_conf = max(gem_conf, 2 if is_certified else 1)
            raw_score = (
                0.50 * eff_pos
                + 0.24 * obscurity
                + 0.14 * (eff_conf * 33.3)
                + 0.12 * min(100.0, max(q_comm_n, all_qual_mask.bit_count()) * 22.0)
            )
            if is_certified:
                raw_score = min(99.0, raw_score + 6.0)
            gem_score = max(1, min(99, int(round(raw_score))))

        # Collect high-leverage borderline games for the Ranked X Research Opportunity List (ZERO API calls spent!)
        if (not is_certified) and (not is_blockbuster) and (not is_noise_license) and pop_score <= 52.0:
            # High-leverage: has 1 positive voice w/ quality OR (0 voices + strong editorial/curious profile + high press/trivia)
            if (n_pos == 1 and (q_comm_n >= 1 or len(rec_ins) >= 1)) or (n_pos == 0 and ((avg_press is not None and avg_press >= 78) or (has_trivia and (all_qual_mask & curious_bits).bit_count() >= 2))):
                info_gain = (35 if n_pos == 1 else 20) + (20 if avg_press is not None and avg_press >= 78 else 0) + min(25, all_qual_mask.bit_count() * 6) + (15 if has_trivia else 0)
                research_opportunities.append({
                    "game_id": gid,
                    "title": title,
                    "platform": plat,
                    "year": int(r["year"]) if str(r.get("year") or "").isdigit() else 0,
                    "current_pos_voices": n_pos,
                    "current_total_posts": n_tot,
                    "avg_press": avg_press,
                    "qualities": [q["id"] for q in QUALITIES if all_qual_mask & (1 << q["bit"])][:4],
                    "info_gain_score": info_gain,
                    "reason": "1 detailed voice -> 1 more independent voice upgrades to Certified Hidden Gem" if n_pos == 1 else "Strong editorial/press profile with 0 X posts -> targeted multilingual/alias search",
                })

        # E. Brazilian Memory Gate (strictly prevents 1 random PT tweet from faking Brazilian popularity!)
        has_br_history = (gid in VERIFIED_BR_HISTORY_IDS) or ("tectoy" in str(r.get("dev") or "").lower()) or ("tectoy" in str(r.get("pub") or "").lower())
        br_mem_posts = [x for x in pt_ins if "brazilian_nostalgia" in x["attributes"] or x["is_personal_memory"] or x["is_recommendation"]]
        n_br_voices = len(pt_ins)
        if has_br_history and n_br_voices >= 1:
            br_conf = 3
        elif len(br_mem_posts) >= 2 or n_br_voices >= 3:
            br_conf = 3 if n_br_voices >= 3 else 2
        elif has_br_history:
            br_conf = 2
        elif n_br_voices == 1:
            br_conf = 1  # Explicitly NOT enough for the Brazilian Memory Shelf!
        else:
            br_conf = 0

        # F. Build concise "Why People Love It" bilingual synthesis (community-attributed, strictly separated from historical text!)
        top_comm_q = [qid for qid, _ in comm_q_counts.most_common(3)]
        top_edit_q = [q["id"] for q in QUALITIES if (edit_qual_mask & (1 << q["bit"])) and q["id"] not in top_comm_q][:2]
        why_pt = ""
        why_en = ""
        if n_pos > 0:
            ql_pt = [q["pt"].lower() for q in QUALITIES if q["id"] in top_comm_q]
            ql_en = [q["en"].lower() for q in QUALITIES if q["id"] in top_comm_q]
            langs_used = sorted({x["original_language"].upper() for x in pos_ins})
            lg_str = "/".join(langs_used[:3])
            v_word_pt = "voz" if n_pos == 1 else "vozes"
            v_word_en = "voice" if n_pos == 1 else "voices"
            if ql_pt:
                jpt = ", ".join(ql_pt[:-1]) + (f" e {ql_pt[-1]}" if len(ql_pt) > 1 else ql_pt[0])
                jen = ", ".join(ql_en[:-1]) + (f" and {ql_en[-1]}" if len(ql_en) > 1 else ql_en[0])
                why_pt = f"Comunidade ({n_pos} {v_word_pt} · {lg_str}): jogadores destacam {jpt}."
                why_en = f"Community ({n_pos} {v_word_en} · {lg_str}): players highlight {jen}."
            else:
                why_pt = f"Comunidade ({n_pos} {v_word_pt} · {lg_str}): relatos positivos recomendam conhecer este título."
                why_en = f"Community ({n_pos} {v_word_en} · {lg_str}): positive player reports recommend trying this title."
            if neg_ins:
                why_pt += f" ({len(neg_ins)} ressalva/crítica também registrada.)"
                why_en += f" ({len(neg_ins)} mixed/critical note also recorded.)"
        elif top_edit_q:
            ql_pt = [q["pt"].lower() for q in QUALITIES if q["id"] in top_edit_q]
            ql_en = [q["en"].lower() for q in QUALITIES if q["id"] in top_edit_q]
            jpt = " e ".join(ql_pt)
            jen = " and ".join(ql_en)
            why_pt = f"Base editorial (sem posts da comunidade): dossiê destaca {jpt}."
            why_en = f"Editorial basis (no community posts yet): dossier notes {jen}."

        flags_byte = 0
        if unver_cnt > 0:
            flags_byte |= 1
        if neg_ins and pos_ins:
            flags_byte |= 2
        if avg_press is not None:
            flags_byte |= 4

        meta = {
            "gi": gi,
            "game_id": gid,
            "title": title,
            "platform": plat,
            "genre": (r.get("genre") or "").strip(),
            "year": int(r["year"]) if str(r.get("year") or "").isdigit() else 0,
            "comm_qual_mask": comm_qual_mask,
            "edit_qual_mask": edit_qual_mask,
            "all_qual_mask": all_qual_mask,
            "pop_score": round(pop_score, 1),
            "pos_evidence": round(pos_evidence, 1),
            "obscurity": round(obscurity, 1),
            "gem_score": gem_score,
            "gem_conf": gem_conf,
            "cat_mask": cat_mask,
            "br_conf": br_conf,
            "pos_voices": min(255, n_pos),
            "neg_voices": len(neg_ins),
            "br_voices": min(255, n_br_voices),
            "avg_press": avg_press,
            "flags": flags_byte,
            "why_pt": why_pt,
            "why_en": why_en,
            "has_br_history": has_br_history,
        }
        game_meta.append(meta)

        if qualifies_radar:
            # Build concise Radar "Why should I play this?" + supporting evidence line!
            hook_pt = (d.get("hook_pt") or "").strip()
            hook_en = (d.get("hook_en") or "").strip()
            ql_pt = _qual_labels(all_qual_mask, "pt", 3)
            ql_en = _qual_labels(all_qual_mask, "en", 3)
            if hook_pt and len(hook_pt) >= 24:
                r_why_pt = _smart_trim(hook_pt, 185)
            elif ql_pt:
                r_why_pt = f"Joia pouco óbvia de {plat.upper()} elogiada por {', '.join(q.lower() for q in ql_pt)}."
            else:
                r_why_pt = why_pt
            if hook_en and len(hook_en) >= 24:
                r_why_en = _smart_trim(hook_en, 185)
            elif ql_en:
                r_why_en = f"Overlooked {plat.upper()} gem praised for {', '.join(q.lower() for q in ql_en)}."
            else:
                r_why_en = why_en

            ev_parts_pt = []
            ev_parts_en = []
            if n_pos >= 2:
                ev_parts_pt.append(f"{n_pos} vozes independentes")
                ev_parts_en.append(f"{n_pos} independent voices")
            elif n_pos == 1:
                ev_parts_pt.append("1 relato detalhado da comunidade")
                ev_parts_en.append("1 detailed player voice")
            else:
                ev_parts_pt.append("acervo histórico & editorial")
                ev_parts_en.append("historical & editorial record")
            if avg_press is not None:
                ev_parts_pt.append(f"crítica {int(round(avg_press))}/100")
                ev_parts_en.append(f"press {int(round(avg_press))}/100")
            if hg_ins:
                ev_parts_pt.append("citado como pérola")
                ev_parts_en.append("nominated as gem")
            elif has_secret:
                ev_parts_pt.append("segredos documentados")
                ev_parts_en.append("documented secrets")
            radar_candidates.append({
                **meta,
                "radar_why_pt": _smart_trim(r_why_pt, 210),
                "radar_why_en": _smart_trim(r_why_en, 210),
                "evid_pt": " · ".join(ev_parts_pt),
                "evid_en": " · ".join(ev_parts_en),
            })

        if br_conf >= 2:
            basis_pt = "História BR verificada + Comunidade" if (has_br_history and n_br_voices >= 1) else (
                "História BR verificada (TecToy / Brasil)" if has_br_history else f"Comunidade BR ({n_br_voices} relatos)"
            )
            basis_en = "Verified BR History + Community" if (has_br_history and n_br_voices >= 1) else (
                "Verified Brazilian History (TecToy / Brazil)" if has_br_history else f"Brazilian Community ({n_br_voices} voices)"
            )
            w_pt = (d.get("world_pt") or "").strip()
            w_en = (d.get("world_en") or "").strip()
            br_kw = re.compile(r"(?i)\b(brasil|brazil|tectoy|locadora|portugu[eê]s|m[oô]nica|chapolim|picapau|allejo|show do milh[aã]o|top gear)\b")
            if has_br_history and br_kw.search(w_pt):
                story_pt = _smart_trim(w_pt, 215)
                story_en = _smart_trim(w_en or (d.get("hook_en") or ""), 215)
            elif has_br_history:
                hp = (d.get("hook_pt") or "").strip()
                he = (d.get("hook_en") or "").strip()
                story_pt = _smart_trim(f"{hp} Clássico ligado à história dos games no Brasil.".strip(), 215)
                story_en = _smart_trim(f"{he} Classic tied to Brazilian gaming history.".strip(), 215)
            else:
                br_q_pt = [q["pt"].lower() for q in QUALITIES if (comm_qual_mask & (1 << q["bit"])) and q["id"] != "brazilian_nostalgia"][:2]
                br_q_en = [q["en"].lower() for q in QUALITIES if (comm_qual_mask & (1 << q["bit"])) and q["id"] != "brazilian_nostalgia"][:2]
                hp = (d.get("hook_pt") or "").strip()
                he = (d.get("hook_en") or "").strip()
                if br_q_pt:
                    story_pt = _smart_trim(f"Lembrado por {n_br_voices} jogadores brasileiros por {' e '.join(br_q_pt)}. {hp}", 215)
                    story_en = _smart_trim(f"Remembered by {n_br_voices} Brazilian players for {' and '.join(br_q_en)}. {he}", 215)
                else:
                    story_pt = _smart_trim(f"Lembrado por {n_br_voices} jogadores brasileiros em relatos de infância e nostalgia. {hp}", 215)
                    story_en = _smart_trim(f"Remembered by {n_br_voices} Brazilian players in childhood nostalgia posts. {he}", 215)
            brazil_candidates.append({
                **meta,
                "basis_pt": basis_pt,
                "basis_en": basis_en,
                "story_pt": story_pt,
                "story_en": story_en,
            })

    # Rank Discovery Vault candidates across ALL 3 honest categories (zero duplicate titles, balanced across platforms!)
    # Category order priority: Certified Hidden Gems (bit 0) -> Community Discoveries (bit 1) -> Forgotten & Curious (bit 2)
    radar_candidates.sort(
        key=lambda x: (1 if (x["cat_mask"] & 1) else 0, x["gem_conf"], x["gem_score"], x["pos_voices"], x["obscurity"]),
        reverse=True,
    )
    radar_final: list[dict[str, Any]] = []
    seen_titles: set[str] = set()
    cat_caps = {1: 220, 2: 320, 4: 260}
    cat_taken = {1: 0, 2: 0, 4: 0}
    for rc in radar_candidates:
        tkey = norm_ascii(rc["title"]).lower()
        if tkey in seen_titles:
            continue
        cm = rc["cat_mask"]
        # Check if at least one of its categories still has room
        fits = any((cm & bit) and cat_taken[bit] < cat_caps[bit] for bit in (1, 2, 4))
        if not fits:
            continue
        seen_titles.add(tkey)
        for bit in (1, 2, 4):
            if cm & bit:
                cat_taken[bit] += 1
        radar_final.append(rc)
        if len(radar_final) >= 600:
            break

    # Rank Brazilian Memory Shelf (verified BR history + multi-voice first!)
    brazil_candidates.sort(key=lambda x: (x["br_conf"], 1 if x["has_br_history"] else 0, x["br_voices"], x["pos_voices"]), reverse=True)
    brazil_final = brazil_candidates[:100]

    # Forgotten Masterpiece Session Adapter (bit 3 = 0x08 in cat_mask — reuses existing Discovery Engine!)
    # Strictly requires local availability, defensible obscurity, real artistic/editorial merit, and >=2 quality/voice signals.
    gal_manifest = {}
    gm_p = DATA / "gallery_manifest.json"
    if gm_p.is_file():
        gal_manifest = json.loads(gm_p.read_text("utf-8"))

    fm_pool: list[dict[str, Any]] = []
    for rc in radar_final:
        gid = rc["game_id"]
        d = dd.get(gid) or {}
        is_avail = (cat_rows[rc["gi"]].get("available", "1") == "1")
        has_gal = int((gal_manifest.get(gid) or {}).get("count") or 0) > 0
        has_hook = len((d.get("hook_en") or "").strip()) >= 30 and len((d.get("hook_pt") or "").strip()) >= 30
        has_merit = (
            (rc["cat_mask"] & 1) != 0
            or (rc["pos_voices"] >= 2 and rc["all_qual_mask"].bit_count() >= 2)
            or (rc["avg_press"] is not None and rc["avg_press"] >= 80 and rc["all_qual_mask"].bit_count() >= 2)
        )
        if is_avail and has_gal and has_hook and has_merit:
            fm_pool.append(rc)

    # Interleave across platforms for maximum Forgotten Masterpiece session variety (no 5 NES games in a row!)
    by_plat: dict[str, list[dict[str, Any]]] = defaultdict(list)
    for rc in fm_pool:
        by_plat[rc["platform"]].append(rc)
    for p_list in by_plat.values():
        p_list.sort(key=lambda x: (1 if (x["cat_mask"] & 1) else 0, x["gem_conf"], x["gem_score"], x["pos_voices"]), reverse=True)
    plat_order = ["sega", "snes", "nes", "gba", "SMS", "gb", "32x", "gg", "ngpc"]
    for p in by_plat:
        if p not in plat_order:
            plat_order.append(p)
    fm_selected_ids: list[str] = []
    while len(fm_selected_ids) < 90:
        progressed = False
        for p in plat_order:
            if by_plat.get(p):
                rc = by_plat[p].pop(0)
                rc["cat_mask"] |= 8  # bit 3 = Forgotten Masterpiece Session!
                fm_selected_ids.append(rc["game_id"])
                progressed = True
                if len(fm_selected_ids) >= 90:
                    break
        if not progressed:
            break

    n_cert = sum(1 for x in radar_final if x["cat_mask"] & 1)
    n_comm = sum(1 for x in radar_final if x["cat_mask"] & 2)
    n_cur  = sum(1 for x in radar_final if x["cat_mask"] & 4)
    n_fm   = sum(1 for x in radar_final if x["cat_mask"] & 8)
    print(f"Discovery Vault v7.2: {len(radar_final)} unique games (from {len(radar_candidates)} candidates) | Certified={n_cert} | Community={n_comm} | Forgotten&Curious={n_cur} | ForgottenMasterpiece={n_fm}", flush=True)
    print(f"Brazilian Memory Shelf: {len(brazil_final)} verified games (conf=3: {sum(1 for x in brazil_final if x['br_conf']==3)}, conf=2: {sum(1 for x in brazil_final if x['br_conf']==2)})", flush=True)

    # 5. Build "If You Love This, Try..." Algorithmic Shared-Quality Adjacent Recommendations!
    #    Strictly local library games, excluding documented relations (already shown separately!) and same title!
    #    Pool of recommendable targets: games with >=1 evidence-backed quality AND (pos_voices >= 1 or avg_press >= 74 or tier=='curated')
    target_pool = [
        m for m in game_meta
        if m["all_qual_mask"].bit_count() >= 1
        and (m["pos_voices"] >= 1 or (m["avg_press"] is not None and m["avg_press"] >= 74) or (dd.get(m["game_id"], {}).get("tier") == "curated"))
    ]
    # Pre-index target_pool by each quality bit for fast O(N * small) matching
    by_bit: dict[int, list[dict[str, Any]]] = defaultdict(list)
    for m in target_pool:
        for b in range(16):
            if m["all_qual_mask"] & (1 << b):
                by_bit[b].append(m)

    adj_flat: list[tuple[int, int, int, int]] = []  # (target_gi, shared_qual_mask, score, reason_code)
    adj_spans: list[tuple[int, int]] = []  # (start, count) per game_idx 0..n_games-1
    games_with_adj = 0

    for m in game_meta:
        qmask = m["all_qual_mask"]
        if qmask.bit_count() < 1:
            adj_spans.append((0, 0))
            continue
        gid = m["game_id"]
        doc_dsts = {e.get("dst_id") for e in (rels.get(gid) or [])}
        src_title_norm = norm_ascii(m["title"]).lower()
        src_genre = m["genre"].lower()

        cand_counts: Counter[int] = Counter()
        for b in range(16):
            if qmask & (1 << b):
                for tm in by_bit[b]:
                    if tm["gi"] != m["gi"]:
                        cand_counts[tm["gi"]] += 1

        scored: list[tuple[float, int, int, int]] = []
        for tgi, shared_n in cand_counts.most_common(60):
            tm = game_meta[tgi]
            if tm["game_id"] in doc_dsts:
                continue
            if norm_ascii(tm["title"]).lower() == src_title_norm:
                continue  # Don't suggest same-title port as "algorithmic"; ports are documented!
            shared_mask = qmask & tm["all_qual_mask"]
            same_gen = 1.0 if (src_genre and tm["genre"].lower() == src_genre) else 0.0
            if shared_mask.bit_count() < 2 and not (shared_mask.bit_count() == 1 and same_gen > 0 and tm["pos_voices"] >= 1):
                continue
            union_cnt = (qmask | tm["all_qual_mask"]).bit_count()
            jacc = shared_mask.bit_count() / max(1, union_cnt)
            same_era = 1.0 if (m["year"] > 0 and tm["year"] > 0 and abs(m["year"] - tm["year"]) <= 5) else 0.0
            gem_bonus = 0.25 if tm["gem_score"] > 0 else 0.0
            s_val = jacc * 55.0 + same_gen * 18.0 + same_era * 8.0 + min(14.0, tm["pos_voices"] * 3.5) + gem_bonus * 20.0
            reason_code = 2 if (tm["gem_score"] > 0) else (1 if same_gen > 0 else 0)
            scored.append((s_val, tgi, shared_mask, reason_code))

        scored.sort(key=lambda x: x[0], reverse=True)
        chosen = []
        seen_t = set()
        for s_val, tgi, smask, rcode in scored:
            tn = norm_ascii(game_meta[tgi]["title"]).lower()
            if tn in seen_t:
                continue
            seen_t.add(tn)
            chosen.append((tgi, smask, min(99, int(round(s_val))), rcode))
            if len(chosen) >= 4:
                break

        start = len(adj_flat)
        adj_flat.extend(chosen)
        adj_spans.append((start, len(chosen)))
        if chosen:
            games_with_adj += 1

    print(f"If You Love This, Try...: {len(adj_flat)} algorithmic shared-quality links across {games_with_adj} games", flush=True)

    # 6. Serialize compact offline `v6_discovery.bin` (CSP1 pack_kind = 6)
    sp = StrPool()
    body = bytearray()
    body.extend(struct.pack("<IIII", n_games, len(radar_final), len(brazil_final), len(adj_flat)))

    # Section 1: GameDiscRec[n_games] (24 bytes each: <HHBBBBBBHIII)
    for gi, m in enumerate(game_meta):
        a_start, a_cnt = adj_spans[gi]
        body.extend(struct.pack(
            "<HHBBBBBBHIII",
            m["comm_qual_mask"],
            m["edit_qual_mask"],
            m["gem_score"],
            m["gem_conf"],
            m["br_conf"],
            m["pos_voices"],
            a_cnt,
            m["flags"],
            0,
            a_start,
            sp.add(m["why_pt"]),
            sp.add(m["why_en"]),
        ))

    # Section 2: RadarRec[radar_cnt] (28 bytes each: <HHBBBBBBHIIII — v7 3-category Discovery Vault!)
    for rc in radar_final:
        body.extend(struct.pack(
            "<HHBBBBBBHIIII",
            rc["gi"],
            rc["all_qual_mask"],
            rc["gem_score"],
            rc["gem_conf"],
            rc["pos_voices"],
            min(100, int(round(rc["obscurity"]))),
            rc["cat_mask"],
            0,
            0,
            sp.add(rc["radar_why_pt"]),
            sp.add(rc["radar_why_en"]),
            sp.add(rc["evid_pt"]),
            sp.add(rc["evid_en"]),
        ))

    # Section 3: BrazilRec[brazil_cnt] (20 bytes each: <HBBIIII)
    for bc in brazil_final:
        body.extend(struct.pack(
            "<HBBIIII",
            bc["gi"],
            bc["br_conf"],
            bc["br_voices"],
            sp.add(bc["basis_pt"]),
            sp.add(bc["basis_en"]),
            sp.add(bc["story_pt"]),
            sp.add(bc["story_en"]),
        ))

    # Section 4: AdjRec[adj_cnt] (8 bytes each: <HHBBH) + CGEN catalog generation trailer
    for tgi, smask, sc, rcode in adj_flat:
        body.extend(struct.pack("<HHBBH", tgi, smask, sc, rcode, 0))
    catalog_gen = compute_catalog_gen([r["id"] for r in cat_rows])
    body.extend(b"CGEN" + struct.pack("<I", catalog_gen))

    disc_bin = build_csp1_pack(6, n_games, len(radar_final), len(brazil_final), bytes(body), bytes(sp.buf), ver=2)
    atomic_write_bytes(DATA / "v6_discovery.bin", disc_bin)
    if SD_CURATOR.is_dir():
        atomic_write_bytes(SD_CURATOR / "v6_discovery.bin", disc_bin)
    print(f"Wrote v6_discovery.bin: {len(disc_bin):,} bytes ({len(disc_bin)/1024:.1f} KiB) in {time.time()-t0:.2f}s", flush=True)

    # 7. Write GitHub-compliant open JSON datasets (`community_insights.json`, `hidden_gems_radar.json`, `brazil_memory_shelf.json`)
    #    AND sanitize public `verified_opinions.json` / `voices.json` compliance!
    safe_write_json_guarded(
        DATA / "community_insights.json",
        {
            "schema_version": "1.0",
            "generated_at": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
            "redistribution_policy": "Derived structured insights, controlled quality vocabulary, original editorial summaries, and source identifiers only (no bulk verbatim redistribution of restricted third-party social posts).",
            "controlled_qualities": [{"bit": q["bit"], "id": q["id"], "pt": q["pt"], "en": q["en"]} for q in QUALITIES],
            "total_insights": len(all_insights),
            "games_covered": len(insights_by_game),
            "insights": all_insights,
        },
        force=force,
        indent=None,
    )
    safe_write_json_guarded(
        DATA / "hidden_gems_radar.json",
        {
            "schema_version": "2.0",
            "weights": HEURISTIC_WEIGHTS,
            "total_qualified": len(radar_final),
            "category_counts": {
                "certified_hidden_gems": n_cert,
                "community_discoveries": n_comm,
                "forgotten_and_curious": n_cur,
                "forgotten_masterpieces": n_fm,
            },
            "items": [
                {
                    "game_id": x["game_id"],
                    "title": x["title"],
                    "platform": x["platform"],
                    "year": x["year"],
                    "gem_score": x["gem_score"],
                    "confidence": ["none", "single_voice_or_editorial", "medium", "high"][x["gem_conf"]],
                    "categories": [
                        c for bit, c in ((1, "certified_hidden_gems"), (2, "community_discoveries"), (4, "forgotten_and_curious"), (8, "forgotten_masterpiece"))
                        if x["cat_mask"] & bit
                    ],
                    "popularity_signal": x["pop_score"],
                    "positive_evidence": x["pos_evidence"],
                    "obscurity_signal": x["obscurity"],
                    "positive_voices": x["pos_voices"],
                    "qualities": [q["id"] for q in QUALITIES if x["all_qual_mask"] & (1 << q["bit"])],
                    "why_play_pt": x["radar_why_pt"],
                    "why_play_en": x["radar_why_en"],
                    "evidence_pt": x["evid_pt"],
                    "evidence_en": x["evid_en"],
                }
                for x in radar_final
            ],
        },
        force=force,
        indent=2,
    )

    # Export Ranked X Research Opportunities (full borderline list!)
    research_opportunities.sort(key=lambda x: (x["info_gain_score"], x["current_pos_voices"]), reverse=True)
    atomic_write_text(
        REPO / "cache" / "v7_x_research_plan.json",
        json.dumps(
            {
                "total_borderline_candidates": len(research_opportunities),
                "recommended_wave_size": len(research_opportunities),
                "estimated_x_api_requests": len(research_opportunities),
                "estimated_cost_usd_at_0_015_per_game": round(len(research_opportunities) * 0.015, 2),
                "api_credits_spent_during_audit": 0.0,
                "candidates": research_opportunities,
            },
            ensure_ascii=False,
            indent=2,
        ),
    )
    safe_write_json_guarded(
        DATA / "brazil_memory_shelf.json",
        {
            "schema_version": "1.0",
            "gating_rule": "Requires verified Brazilian historical context OR >=2 independent Brazilian player memories (1 isolated PT post never qualifies).",
            "total_games": len(brazil_final),
            "items": [
                {
                    "game_id": x["game_id"],
                    "title": x["title"],
                    "platform": x["platform"],
                    "year": x["year"],
                    "brazil_confidence": ["none", "low", "medium", "high"][x["br_conf"]],
                    "brazil_voices": x["br_voices"],
                    "has_verified_br_history": x["has_br_history"],
                    "basis_pt": x["basis_pt"],
                    "basis_en": x["basis_en"],
                    "story_pt": x["story_pt"],
                    "story_en": x["story_en"],
                }
                for x in brazil_final
            ],
        },
        force=force,
        indent=2,
    )

    # 8. Build versioned GitHub distribution manifest with SHA-256 integrity checks!
    dist_files = [
        "catalog.tsv", "deep_dossiers.json", "community_insights.json",
        "hidden_gems_radar.json", "brazil_memory_shelf.json",
        "verified_opinions.json", "voices.json", "gallery_manifest.json",
        "relations.json", "entities.json", "entity_art_attribution.json",
        "secrets_legends.json", "curator_journeys.json",
        "museum_exhibitions.json", "hardware_profiles.json",
        "year_provenance.json", "id_migration.json", "multi_source_harvest.json",
    ]
    manifest = {
        "schema_version": "7.2.0",
        "generated_at": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        "catalog_games": n_games,
        "hidden_gems_radar_count": len(radar_final),
        "discovery_category_counts": {
            "certified_hidden_gems": n_cert,
            "community_discoveries": n_comm,
            "forgotten_and_curious": n_cur,
            "forgotten_masterpieces": n_fm,
        },
        "brazil_memory_shelf_count": len(brazil_final),
        "structured_insights_count": len(all_insights),
        "algorithmic_adjacent_links": len(adj_flat),
        "weights": HEURISTIC_WEIGHTS,
        "compliance": {
            "contains_roms": False,
            "contains_bios": False,
            "contains_api_keys": False,
            "contains_verbatim_restricted_social_dumps": False,
        },
        "files": {},
    }
    for fn in dist_files:
        p = DATA / fn
        if p.is_file():
            manifest["files"][fn] = {
                "bytes": p.stat().st_size,
                "sha256": _sha256_file(p),
            }
    atomic_write_text(DATA / "discovery_manifest.json", json.dumps(manifest, ensure_ascii=False, indent=2))
    print("Wrote community_insights.json, hidden_gems_radar.json, brazil_memory_shelf.json & discovery_manifest.json!", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
