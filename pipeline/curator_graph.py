#!/usr/bin/env python3
"""
curator_graph.py — SQLite Relational Game Graph + Zero-Overhead Binary CDB Compiler

Maintains a real SQLite relational database (`curator.sqlite3`) containing:
  1. Franchise / Series graph across all 2,647 games (Street Fighter -> SF2 -> Turbo -> Super -> Alpha 2...)
  2. Internet-sourced "If you play X, you'll like Y" cross-franchise recommendations (bilingual EN/PT-BR)
  3. Pocket Move Lists, Cheats & Secret Codes (offline reference inside Game Details)
  4. RetroAchievements / Curator Challenge trophy sets (plus optional live RA API unlock import)
  5. "On This Day in Gaming" dated milestones linked to playable games
  6. 2-Player / TV Couch Night & "Surprise Me" Quality Gem flags

Compiles `curator.sqlite3` into a compact, zero-dependency, little-endian binary indexed file
(`curator_extra.cdb`, ~500 KB) readable in <0.05 ms on the HiChip HC16xx MIPS32r2 handheld
with zero SQLite runtime RAM/binary overhead.
"""
from __future__ import annotations

import argparse
import csv
import json
import os
import re
import sqlite3
import struct
import sys
import urllib.parse
import urllib.request
from collections import defaultdict
from pathlib import Path

BASE_DIR = Path(__file__).resolve().parent.parent
DEFAULT_CATALOG = BASE_DIR / "curator-data" / "catalog.tsv"
DEFAULT_OUT_DIR = BASE_DIR / "curator-data"
SD_CURATOR_DIR = Path("/Volumes/R36HD/frogui/curator")


def fnv1a_32(s: str) -> int:
    h = 0x811C9DC5
    for b in s.encode("utf-8"):
        h ^= b
        h = (h * 0x01000193) & 0xFFFFFFFF
    return h


def norm_title(t: str) -> str:
    t = t.lower()
    t = re.sub(r"\([^)]*\)|\[[^\]]*\]", " ", t)
    t = re.sub(r"[^a-z0-9]+", " ", t)
    return re.sub(r"\s+", " ", t).strip()


# ---------------------------------------------------------------------------
# 1. Franchise / Series Detector (ordered specific -> general)
# ---------------------------------------------------------------------------
FRANCHISE_RULES: list[tuple[str, str]] = [
    ("Street Fighter", r"\bstreet fighter\b"),
    ("Mortal Kombat", r"\bmortal kombat\b"),
    ("Fatal Fury", r"\bfatal fury\b|\bgarou densetsu\b"),
    ("Samurai Shodown", r"\bsamurai shodown\b|\bsamurai spirits\b"),
    ("King of Fighters", r"\bking of fighters\b"),
    ("Art of Fighting", r"\bart of fighting\b"),
    ("Killer Instinct", r"\bkiller instinct\b"),
    ("Mega Man X", r"\bmega man x\b|\brockman x\b"),
    ("Mega Man Zero", r"\bmega man zero\b|\brockman zero\b"),
    ("Mega Man Battle Network", r"\bmega man battle network\b"),
    ("Mega Man", r"\bmega man\b|\brockman\b"),
    ("Sonic the Hedgehog", r"\bsonic\b|\bdr robotnik s mean bean\b|\btails adventure\b|\btails skypatrol\b|\bknuckles\b"),
    ("Super Mario", r"\bsuper mario\b|\bmario kart\b|\bmario party\b|\bmario tennis\b|\bmario golf\b|\bmario luigi\b|\bdr mario\b|\bpaper mario\b|\byoshi s island\b|\byoshi s cookie\b|\byoshi s safari\b|\bmario paint\b|\bmario is missing\b"),
    ("Wario", r"\bwario\b"),
    ("Donkey Kong", r"\bdonkey kong\b|\bdiddy s kong\b"),
    ("The Legend of Zelda", r"\bzelda\b|\blink s awakening\b|\bminish cap\b|\blink to the past\b"),
    ("Metroid", r"\bmetroid\b"),
    ("Castlevania", r"\bcastlevania\b|\bdracula x\b|\bbloodlines\b|\bcircle of the moon\b|\bharmony of dissonance\b|\baria of sorrow\b"),
    ("Chrono", r"\bchrono trigger\b|\bchrono cross\b|\bradical dreamers\b"),
    ("Final Fantasy", r"\bfinal fantasy\b|\bmystic quest\b"),
    ("Dragon Quest", r"\bdragon quest\b|\bdragon warrior\b"),
    ("Pokemon", r"\bpokemon\b|\bpok mon\b"),
    ("Breath of Fire", r"\bbreath of fire\b"),
    ("Mana / Seiken Densetsu", r"\bsecret of mana\b|\bseiken densetsu\b|\bsword of mana\b|\btrials of mana\b"),
    ("EarthBound / Mother", r"\bearthbound\b|\bmother\b"),
    ("Lufia", r"\blufia\b"),
    ("Golden Sun", r"\bgolden sun\b"),
    ("Fire Emblem", r"\bfire emblem\b"),
    ("Advance Wars", r"\badvance wars\b|\bfamicom wars\b"),
    ("Ogre Battle / Tactics Ogre", r"\bogre battle\b|\btactics ogre\b"),
    ("Phantasy Star", r"\bphantasy star\b"),
    ("Shining Series", r"\bshining force\b|\bshining in the darkness\b|\bshining soul\b"),
    ("Streets of Rage", r"\bstreets of rage\b|\bbare knuckle\b"),
    ("Final Fight", r"\bfinal fight\b"),
    ("Double Dragon", r"\bdouble dragon\b"),
    ("Golden Axe", r"\bgolden axe\b"),
    ("Shinobi", r"\bshinobi\b|\bshadow dancer\b"),
    ("Contra", r"\bcontra\b|\bprobotector\b"),
    ("Metal Slug", r"\bmetal slug\b"),
    ("Kirby", r"\bkirby\b"),
    ("Star Fox", r"\bstar fox\b|\bstarwing\b"),
    ("F-Zero", r"\bf zero\b"),
    ("Top Gear", r"\btop gear\b"),
    ("OutRun", r"\boutrun\b|\bout run\b"),
    ("Road Rash", r"\broad rash\b"),
    ("Micro Machines", r"\bmicro machines\b"),
    ("Bomberman", r"\bbomberman\b"),
    ("Puyo Puyo", r"\bpuyo puyo\b|\bdr robotnik s mean bean\b|\bkirby s avalanche\b"),
    ("Tetris", r"\btetris\b"),
    ("Pac-Man", r"\bpac man\b|\bms pac man\b"),
    ("Bubble Bobble", r"\bbubble bobble\b|\bbust a move\b|\bpuzzle bobble\b"),
    ("Wonder Boy / Turma da Monica", r"\bwonder boy\b|\bmonster world\b|\bmonica\b|\bm nica\b|\bturma da\b"),
    ("Disney Illusion", r"\bcastle of illusion\b|\bland of illusion\b|\blegend of illusion\b|\bworld of illusion\b|\bquackshot\b|\bdeep duck trouble\b|\blucky dime caper\b"),
    ("Teenage Mutant Ninja Turtles", r"\bteenage mutant ninja turtles\b|\btmnt\b|\btournament fighters\b"),
    ("Earthworm Jim", r"\bearthworm jim\b"),
    ("Rayman", r"\brayman\b"),
    ("Ghosts 'n Goblins", r"\bghouls n ghosts\b|\bghosts n goblins\b|\bdemon s crest\b|\bgargoyle s quest\b"),
    ("Gradius / Parodius", r"\bgradius\b|\bparodius\b|\bnemesis\b"),
    ("R-Type", r"\br type\b"),
    ("Thunder Force", r"\bthunder force\b"),
    ("Power Strike / Aleste", r"\bpower strike\b|\baleste\b|\bmusha\b"),
    ("Alex Kidd", r"\balex kidd\b"),
    ("Ecco the Dolphin", r"\becco\b"),
    ("ToeJam & Earl", r"\btoejam\b|\btoe jam\b"),
    ("International Superstar Soccer", r"\binternational superstar soccer\b|\bfifa\b|\bworld cup\b"),
    ("NBA Jam", r"\bnba jam\b"),
    ("Harvest Moon", r"\bharvest moon\b"),
    ("SimCity", r"\bsimcity\b|\bsim city\b"),
    ("X-Men", r"\bx men\b|\bwolverine\b"),
    ("Spider-Man", r"\bspider man\b|\bmaximum carnage\b|\bseparation anxiety\b"),
    ("Batman", r"\bbatman\b"),
    ("Star Wars", r"\bstar wars\b|\bempire strikes back\b|\breturn of the jedi\b"),
    ("Aladdin / Disney 16-Bit", r"\baladdin\b|\blion king\b|\bjungle book\b|\bmagical quest\b|\bgoof troop\b|\bpinocchio\b|\btoy story\b"),
    ("Crash Bandicoot", r"\bcrash bandicoot\b"),
    ("Spyro", r"\bspyro\b"),
    ("Quintet Trilogy", r"\bsoul blazer\b|\billusion of gaia\b|\billusion of time\b|\bterranigma\b|\bactraiser\b"),
    ("Tales of / Star Ocean", r"\btales of phantasia\b|\bstar ocean\b"),
    ("Ys", r"\bys iii\b|\bys \b"),
    ("Ninja Gaiden", r"\bninja gaiden\b"),
    ("Rambo / Commando", r"\brambo\b|\bmercs\b"),
    ("Phantasy / Wonder / Action", r"\bdragon ball\b"),
    ("Yu-Gi-Oh!", r"\byu gi oh\b"),
    ("Harry Potter", r"\bharry potter\b"),
    ("James Bond 007", r"\b007\b|\bjames bond\b"),
    ("Jurassic Park", r"\bjurassic park\b"),
    ("Terminator", r"\bterminator\b|\brobocop\b"),
    ("Columns", r"\bcolumns\b"),
    ("After Burner / Space Harrier", r"\bafter burner\b|\bspace harrier\b|\bhang on\b|\bsuper hang on\b"),
    ("Desert / Jungle / Urban Strike", r"\bdesert strike\b|\bjungle strike\b|\burban strike\b"),
    ("Joe & Mac", r"\bjoe mac\b|\bcaveman ninja\b"),
    ("Pocky & Rocky", r"\bpocky rocky\b"),
    ("Super Turrican", r"\bturrican\b"),
    ("Sparkster / Rocket Knight", r"\brocket knight\b|\bsparkster\b"),
    ("Sunset Riders / Wild Guns", r"\bsunset riders\b|\bwild guns\b"),
    ("Mutant League / Madden", r"\bmutant league\b"),
    ("Super Punch-Out!!", r"\bpunch out\b"),
    ("Pilotwings", r"\bpilotwings\b"),
]

# ---------------------------------------------------------------------------
# 2. Internet-Verified Cross-Franchise "If You Play X, You'll Like Y" Clusters
#    (Based on Wikipedia/MobyGames shared lineage, studios, mechanics, and critic consensus)
# ---------------------------------------------------------------------------
# Each tuple: (src_patterns, dst_patterns, score, reason_en, reason_pt, source)
CROSS_RECS: list[tuple[list[str], list[str], int, str, str, str]] = [
    # Fighting Golden Age
    (["street fighter"], ["fatal fury", "samurai shodown", "mortal kombat ii", "killer instinct", "king of fighters", "world heroes", "yu yu hakusho"],
     95, "Golden-age 1v1 fighting rival — motion specials and arcade footsies",
     "Rival da era de ouro de luta 1v1 — comandos especiais e ritmo de fliperama", "MobyGames / Wikipedia"),
    (["mortal kombat"], ["street fighter ii", "killer instinct", "samurai shodown", "eternal champions", "fatal fury"],
     94, "90s arcade fighting titan — high-stakes 1v1 duels and iconic finishers",
     "Gigante de luta dos anos 90 — duelos 1v1 intensos e finalizações marcantes", "MobyGames / Wikipedia"),
    (["fatal fury", "samurai shodown", "king of fighters"], ["street fighter ii", "mortal kombat ii", "killer instinct"],
     92, "Capcom & SNK 16-bit fighting rivalry at its peak",
     "A lendária rivalidade Capcom vs. SNK nos consoles 16-bit", "Wikipedia"),

    # Metroidvania Lineage
    (["super metroid", "metroid fusion", "metroid zero mission", "metroid ii"],
     ["castlevania aria of sorrow", "castlevania circle of the moon", "castlevania harmony of dissonance", "super metroid", "metroid fusion", "metroid zero mission", "demon s crest", "wonder boy iii"],
     98, "Co-creator of the Metroidvania blueprint: interconnected map & ability gating",
     "Pilar do gênero Metroidvania: mapa interconectado e exploração por habilidades", "Wikipedia / MobyGames"),
    (["castlevania aria of sorrow", "castlevania circle of the moon", "castlevania harmony of dissonance"],
     ["super metroid", "metroid fusion", "metroid zero mission", "super castlevania iv", "castlevania bloodlines", "demon s crest"],
     97, "Exploration-driven gothic action RPG directly inspired by Super Metroid",
     "Ação RPG gótica de exploração inspirada diretamente em Super Metroid", "Wikipedia / IGA interviews"),
    (["super castlevania iv", "castlevania bloodlines", "castlevania dracula x"],
     ["super ghouls n ghosts", "demon s crest", "shinobi iii", "castlevania aria of sorrow", "contra iii"],
     93, "Classic stage-by-stage dark action with deliberate timing & unforgettable OST",
     "Ação clássica fase a fase com precisão cirúrgica e trilha inesquecível", "MobyGames"),

    # 16-bit / 32-bit JRPG Pantheon
    (["chrono trigger"],
     ["final fantasy vi", "secret of mana", "earthbound", "super mario rpg", "golden sun", "phantasy star iv", "terranigma", "lufia ii"],
     99, "Same 1994-95 Squaresoft Golden Age — brisk pacing, timeless ensemble & OST",
     "Mesma Era de Ouro da Squaresoft (1994-95) — ritmo ágil, grupo marcante e trilha épica", "Wikipedia / Famitsu"),
    (["final fantasy vi", "final fantasy iv", "final fantasy v", "final fantasy"],
     ["chrono trigger", "phantasy star iv", "breath of fire ii", "lufia ii", "golden sun", "earthbound", "secret of mana", "super mario rpg"],
     97, "Peak narrative JRPG — unforgettable ensemble cast and operatic soundtrack",
     "Ápice dos JRPGs narrativos — elenco inesquecível e trilha sonora épica", "MobyGames / Wikipedia"),
    (["secret of mana", "seiken densetsu", "sword of mana"],
     ["chrono trigger", "terranigma", "illusion of gaia", "zelda a link to the past", "secret of evermore", "final fantasy vi"],
     95, "Real-time 16-bit action RPG with lush pixel art and memorable boss battles",
     "RPG de ação 16-bit em tempo real com pixel art vibrante e chefes memoráveis", "Wikipedia"),
    (["earthbound", "mother"],
     ["chrono trigger", "super mario rpg", "mario luigi superstar saga", "final fantasy vi", "pokemon emerald"],
     94, "Quirky, heartfelt humor & inventive turn-based RPG personality",
     "Humor único, coração gigante e personalidade criativa em RPG de turnos", "Wikipedia / MobyGames"),
    (["phantasy star"],
     ["final fantasy vi", "chrono trigger", "shining force ii", "breath of fire ii", "golden sun"],
     94, "Sega's landmark sci-fi RPG saga — rivaling Square's finest 16-bit epics",
     "Saga sci-fi lendária da Sega — rivalizando com os maiores épicos 16-bit", "Wikipedia"),
    (["golden sun"],
     ["chrono trigger", "final fantasy vi", "mario luigi superstar saga", "breath of fire ii", "pokemon emerald", "shining force ii"],
     95, "Camelot's dazzling GBA RPG — clever dungeon puzzles and lush summons",
     "Obra-prima RPG da Camelot no GBA — enigmas de masmorras e invocações épicas", "MobyGames"),
    (["super mario rpg", "mario luigi"],
     ["chrono trigger", "earthbound", "golden sun", "final fantasy vi", "zelda the minish cap"],
     95, "Timed-hit RPG combat packed with Nintendo charm and playful writing",
     "Combate de turnos com golpes cronometrados e o charme inconfundível da Nintendo", "Wikipedia"),

    # Tactical / Strategy RPGs
    (["shining force", "fire emblem", "final fantasy tactics", "tactics ogre", "advance wars"],
     ["shining force ii", "fire emblem", "final fantasy tactics advance", "tactics ogre", "advance wars", "ogre battle", "langrisser"],
     97, "Turn-based grid tactics — positioning, unit promotions & high-stakes maps",
     "Estratégia tática em grade — posicionamento, evolução de unidades e mapas tensos", "MobyGames / Wikipedia"),

    # Top-Down Action-Adventure (Zelda Lineage)
    (["zelda", "link to the past", "link s awakening", "minish cap"],
     ["zelda a link to the past", "zelda link s awakening", "zelda the minish cap", "illusion of gaia", "terranigma", "soul blazer", "landstalker", "beyond oasis", "crusader of centy", "secret of mana"],
     97, "Dungeon-crawling action-adventure built on tools, puzzles & overworld secrets",
     "Aventura de ação com masmorras, quebra-cabeças e segredos no mapa aberto", "Wikipedia / MobyGames"),

    # Platformer Royalty
    (["super mario world", "yoshi s island", "super mario all stars", "super mario bros"],
     ["donkey kong country", "donkey kong country 2", "yoshi s island", "sonic the hedgehog 2", "sonic 3", "kirby super star", "ristar", "castle of illusion", "rayman"],
     96, "Masterclass 2D platforming — crisp physics, secret exits & joyful level design",
     "Aula magna de plataforma 2D — física precisa, saídas secretas e fases geniais", "Wikipedia / EGM"),
    (["donkey kong country"],
     ["super mario world", "yoshi s island", "sonic 3", "ristar", "rayman", "earthworm jim", "aladdin"],
     96, "Rhythm-driven 16-bit platforming with atmospheric art and David Wise vibes",
     "Plataforma 16-bit de ritmo perfeito, visual marcante e atmosfera envolvente", "Wikipedia / MobyGames"),
    (["sonic the hedgehog", "sonic 2", "sonic 3", "sonic knuckles", "sonic chaos", "sonic advance"],
     ["ristar", "rocket knight adventures", "sparkster", "super mario world", "donkey kong country", "castle of illusion", "dynamite headdy", "pulseman"],
     96, "High-velocity Sega platforming & vibrant Sonic Team / Mega Drive craft",
     "Plataforma veloz da Sega e a criatividade vibrante da era Mega Drive", "Wikipedia"),
    (["ristar", "gunstar heroes", "dynamite headdy", "alien soldier"],
     ["gunstar heroes", "ristar", "contra iii", "contra hard corps", "rocket knight adventures", "sonic 3", "metal slug advance"],
     95, "Peak 16-bit Sega action & Treasure's legendary boss-rush inventiveness",
     "Ação 16-bit no auge e a criatividade lendária da Treasure e Sonic Team", "MobyGames"),
    (["castle of illusion", "world of illusion", "quackshot", "land of illusion", "aladdin", "lion king"],
     ["castle of illusion", "world of illusion", "quackshot", "aladdin", "lion king", "magical quest", "goof troop", "donkey kong country", "wonder boy iii"],
     94, "Golden-age Disney 8/16-bit platforming — fluid animation & fair challenge",
     "Era de ouro dos jogos Disney 8/16-bit — animação fluida e desafio cativante", "Wikipedia"),
    (["wonder boy", "monica", "monster world"],
     ["wonder boy iii", "monster world iv", "turma da monica", "monica no castelo", "alex kidd", "zelda a link to the past", "shantae"],
     96, "Beloved action-RPG platformer lineage iconic in Brazil via Tec Toy",
     "Linhagem querida de plataforma com RPG eternizada no Brasil pela Tec Toy", "Tec Toy / Wikipedia"),

    # Beat 'em Ups
    (["streets of rage", "bare knuckle"],
     ["final fight", "tmnt iv", "turtles in time", "golden axe", "double dragon", "comix zone", "knights of the round", "sunset riders", "captain commando"],
     98, "Co-op street-brawling classic — crunchy hits, crowd control & club-ready OST",
     "Beat 'em up cooperativo clássico — golpes pesados, controle de multidão e trilha épica", "MobyGames / Wikipedia"),
    (["final fight", "turtles in time", "tmnt", "golden axe", "double dragon", "knights of the round", "comix zone"],
     ["streets of rage 2", "streets of rage", "tmnt iv", "turtles in time", "final fight", "golden axe ii", "sunset riders", "alien storm"],
     95, "Arcade-born 2-player beat 'em up action made for couch co-op",
     "Pancadaria arcade para 2 jogadores feita sob medida para jogar no sofá", "MobyGames"),

    # Run & Gun / Action Shooters
    (["contra", "metal slug", "gunstar heroes", "sunset riders", "wild guns"],
     ["contra iii", "contra hard corps", "gunstar heroes", "sunset riders", "wild guns", "metal slug advance", "mega man x", "shinobi iii"],
     97, "Adrenaline-fueled run-and-gun action — explosive bosses & tight co-op",
     "Run-and-gun pura adrenalina — chefes explosivos e ação cooperativa frenética", "Wikipedia / MobyGames"),
    (["mega man x", "mega man zero", "mega man"],
     ["mega man x", "mega man x2", "mega man x3", "mega man zero", "contra iii", "gunstar heroes", "shinobi iii", "super metroid"],
     95, "Tight precision action-platforming with boss weapons and replayable stages",
     "Ação-plataforma precisa com armas de chefes e fases altamente rejogáveis", "Wikipedia"),
    (["shinobi", "ninja gaiden", "strider"],
     ["shinobi iii", "revenge of shinobi", "shadow dancer", "strider", "ninja gaiden", "super castlevania iv", "mega man x"],
     95, "Razor-sharp 16-bit ninja action with acrobatic combat and intense bosses",
     "Ação ninja afiada dos 16-bit com combate acrobático e chefes intensos", "MobyGames"),

    # Racing Classics
    (["top gear"],
     ["top gear 2", "top gear 3000", "outrun", "f zero", "super mario kart", "rock n roll racing", "road rash", "virtua racing", "super hang on"],
     98, "Iconic arcade split-screen racing — unforgettable in 1990s Brazilian locadoras",
     "Corrida arcade em tela dividida — ícone absoluto das locadoras brasileiras dos anos 90", "Wikipedia / Locadoras BR"),
    (["super mario kart", "f zero", "rock n roll racing", "outrun", "road rash", "micro machines"],
     ["top gear", "f zero", "super mario kart", "rock n roll racing", "outrun", "road rash ii", "micro machines", "mario kart super circuit"],
     95, "Fast, pick-up-and-play arcade racing with instant multiplayer thrills",
     "Corrida arcade veloz e acessível com diversão instantânea no multiplayer", "MobyGames"),

    # Monster Taming / Portable Icons
    (["pokemon"],
     ["pokemon emerald", "pokemon firered", "pokemon crystal", "pokemon yellow", "golden sun", "dragon quest", "earthbound", "final fantasy tactics advance"],
     96, "Deep portable creature-collecting & tactical turn-based progression",
     "Coleção de criaturas e progressão portátil viciante em batalhas de turnos", "Wikipedia"),

    # Puzzle Legends
    (["tetris", "puyo puyo", "dr mario", "columns", "bust a move", "panel de pon", "tetris attack"],
     ["tetris", "tetris attack", "dr robotnik s mean bean machine", "columns", "dr mario", "bust a move", "wario s woods", "kirby s avalanche"],
     96, "Endlessly replayable falling-block puzzle design — 5 minutes or 5 hours",
     "Design de puzzle eterno de blocos — perfeito para 5 minutos ou 5 horas seguidas", "MobyGames"),

    # Sports Legends
    (["international superstar soccer", "fifa", "nba jam"],
     ["international superstar soccer deluxe", "nba jam", "nba jam tournament edition", "super punch out", "tecmo super bowl", "top gear"],
     95, "Peak 16-bit arcade sports — fast controls and legendary 2-player rivalries",
     "Auge dos esportes arcade 16-bit — controles rápidos e rivalidades lendárias em 2P", "Wikipedia / BR Classics"),
]

# ---------------------------------------------------------------------------
# 3. Pocket Move Lists, Cheats & Secret Codes (Bilingual EN / PT-BR)
# ---------------------------------------------------------------------------
# Key = pattern matched against normalized game title
GUIDES_DATA: list[tuple[list[str], list[tuple[str, str, str, str]]]] = [
    (["street fighter ii", "super street fighter", "street fighter alpha"], [
        ("Ryu & Ken Special Moves", "Golpes Especiais: Ryu e Ken",
         "Hadouken: Down, Down-Forward, Forward + Punch\nShoryuken (Dragon Punch): Forward, Down, Down-Forward + Punch\nTatsumaki (Hurricane Kick): Down, Down-Back, Back + Kick",
         "Hadouken: Baixo, Diagonal-Frente, Frente + Soco\nShoryuken: Frente, Baixo, Diagonal-Frente + Soco\nTatsumaki: Baixo, Diagonal-Trás, Trás + Chute"),
        ("Chun-Li, Guile & Blanka", "Chun-Li, Guile e Blanka",
         "Chun-Li: Lightning Legs = Tap Kick rapidly | Spinning Bird = Charge Down 2s, Up + Kick\nGuile: Sonic Boom = Charge Back 2s, Forward + Punch | Flash Kick = Charge Down 2s, Up + Kick\nBlanka: Electricity = Tap Punch rapidly | Rolling Attack = Charge Back 2s, Forward + Punch",
         "Chun-Li: Chute Relâmpago = Aperte Chute rápido | Chute Giratório = Segure Baixo 2s, Cima + Chute\nGuile: Sonic Boom = Segure Trás 2s, Frente + Soco | Facão = Segure Baixo 2s, Cima + Chute\nBlanka: Choque = Aperte Soco rápido | Bola = Segure Trás 2s, Frente + Soco"),
        ("Zangief, Dhalsim & M. Bison", "Zangief, Dhalsim e M. Bison",
         "Zangief: Spinning Piledriver = Full 360° + Punch (close) | Lariat = Press 3 Punches\nDhalsim: Yoga Fire = Down, DF, Forward + Punch | Yoga Flame = Back, DB, Down, DF, Forward + Punch\nM. Bison: Psycho Crusher = Charge Back 2s, Forward + Punch",
         "Zangief: Pilão Giratório = 360° completo + Soco (perto) | Lariat = 3 Socos juntos\nDhalsim: Yoga Fire = Baixo, DF, Frente + Soco | Yoga Flame = Meia-lua Trás→Frente + Soco\nM. Bison: Psycho Crusher = Segure Trás 2s, Frente + Soco"),
    ]),
    (["mortal kombat ii", "mortal kombat 2"], [
        ("Iconic Fatalities (MK II)", "Fatalities Clássicos (MK II)",
         "Sub-Zero (Ice Shatter): Forward, Forward, Down + High Kick (close), then Forward, Down, Forward, Forward + High Punch\nScorpion (Toasty!): Hold Block, Up, Up + High Punch (half screen)\nLiu Kang (Dragon): Down, Forward, Back, Back + High Kick (close)",
         "Sub-Zero (Quebrar Gelo): Frente, Frente, Baixo + Chute Alto (perto), depois Frente, Baixo, Frente, Frente + Soco Alto\nScorpion (Toasty!): Segure Defesa, Cima, Cima + Soco Alto (meia tela)\nLiu Kang (Dragão): Baixo, Frente, Trás, Trás + Chute Alto (perto)"),
        ("Secret Fight: Smoke & Jade", "Lutas Secretas: Smoke e Jade",
         "Smoke: On The Portal stage, when Dan Forden pops up shouting 'Toasty!' after an uppercut, press Down + Start immediately!\nJade: Win the round right before the '?' match using ONLY Low Kick.",
         "Smoke: Na fase The Portal, quando Dan Forden aparecer gritando 'Toasty!' após um gancho, aperte Baixo + Start na hora!\nJade: Vença o round antes da luta '?' usando APENAS Chute Baixo."),
    ]),
    (["mortal kombat"], [
        ("Classic Blood Code & Moves", "Código de Sangue e Golpes",
         "Mega Drive Blood Code: On the gray Code of Honor screen, press A, B, A, C, A, B, B!\nScorpion Spear: Back, Back + Low Punch\nSub-Zero Freeze: Down, Forward + Low Punch",
         "Código de Sangue (Mega Drive): Na tela cinza inicial, aperte A, B, A, C, A, B, B!\nArpão do Scorpion: Trás, Trás + Soco Baixo\nGelo do Sub-Zero: Baixo, Frente + Soco Baixo"),
    ]),
    (["sonic the hedgehog 2", "sonic 2"], [
        ("Level Select & Super Sonic", "Seleção de Fases e Super Sonic",
         "Level Select: Go to Options → Sound Test and play tracks 19, 65, 09, 17 (chime confirms!). Press Start, then hold A + Start on the Title Screen.\nAll 7 Chaos Emeralds (Super Sonic): In Level Select Sound Test play 04, 01, 02, 06 — collect 50 rings and double-jump!",
         "Seleção de Fases: Em Options → Sound Test toque 19, 65, 09, 17 (som de anel confirma!). Aperte Start e segure A + Start na tela título.\nSuper Sonic (7 Esmeraldas): No Sound Test da seleção toque 04, 01, 02, 06 — pegue 50 anéis e pule 2x!"),
    ]),
    (["sonic the hedgehog 3", "sonic 3"], [
        ("Level Select & Insta-Shield", "Seleção de Fases e Escudo Instantâneo",
         "Level Select: During the SEGA logo fade to Sonic 3, press Up, Up, Down, Down, Up, Up, Up, Up (ring chime!) → Sound Test appears below Competition.\nPro Tip: Tap Jump a second time mid-air (without a shield) for Sonic's Insta-Shield — briefly extends hitbox & makes Sonic invincible!",
         "Seleção de Fases: Na tela SEGA abrindo o Sonic 3, aperte Cima, Cima, Baixo, Baixo, Cima, Cima, Cima, Cima (som de anel!).\nDica Pro: Aperte Pulo uma 2ª vez no ar (sem escudo) para ativar o Insta-Shield — aumenta alcance e dá invencibilidade breve!"),
    ]),
    (["sonic the hedgehog"], [
        ("Level Select & Debug Mode", "Seleção de Fases e Modo Debug",
         "Level Select: On the Title Screen press Up, Down, Left, Right (ring chime!), then hold A + Start.\nDebug Mode: On Title Screen press Up, C, Down, C, Left, C, Right, C (chime!), hold A + Start.",
         "Seleção de Fases: Na Tela Título aperte Cima, Baixo, Esquerda, Direita (som de anel!), depois segure A + Start.\nModo Debug: Na Tela Título aperte Cima, C, Baixo, C, Esquerda, C, Direita, C, segure A + Start."),
    ]),
    (["super mario world"], [
        ("Top Secret Area & 96 Exits", "Área Super Secreta e 96 Saídas",
         "Top Secret Area: In Donut Ghost House, fly up-left at the start to reach the secret exit → unlocks unlimited Cape, Fire Flower & Yoshi anytime!\nRed Dots = 2 Exits (normal + keyhole). Yellow Dots = 1 Exit. Star Road opens Special World (8 brutal bonus stages!).",
         "Top Secret Area: Na Donut Ghost House, voe para cima-esquerda no início até a saída secreta → libera Capa, Flor e Yoshi infinitos!\nPontos Vermelhos = 2 saídas (normal + chave). Amarelos = 1 saída. A Star Road abre o Special World (8 fases extras)!"),
    ]),
    (["super metroid"], [
        ("Hidden Techniques (Wall Jump, Shinespark, Crystal Flash)", "Técnicas Secretas (Wall Jump, Shinespark, Crystal Flash)",
         "Wall Jump: Spin-jump into a wall, press AWAY from the wall, then Jump.\nShinespark: Run with Speed Booster until flashing, press Down to store charge, then Jump + direction to rocket through ceilings!\nCrystal Flash (Full Heal): With <50 Energy, 10+ Missiles, 10+ Super Missiles & 11+ Power Bombs → lay a Power Bomb in Morph Ball and hold L + R + Down + Shoot!",
         "Wall Jump: Pule girando na parede, aperte para o LADO OPOSTO e depois Pulo.\nShinespark: Corra com Speed Booster até brilhar, aperte Baixo para guardar carga e Pulo + direção para disparar como foguete!\nCrystal Flash (Cura Total): Com <50 Energia, 10+ Mísseis, 10+ Super Mísseis e 11+ Power Bombs → solte uma Power Bomb em bola segurando L + R + Baixo + Tiro!"),
    ]),
    (["chrono trigger"], [
        ("Black Omen Trick & Multiple Endings", "Dica do Black Omen e Múltiplos Finais",
         "Triple Black Omen Run: Complete the Black Omen in 1000 AD FIRST, then 600 AD, then 12,000 BC — you can steal 3 Prism Helms & 3 Prism Dresses!\nNew Game+: Beat the game once to unlock New Game+ and challenge Lavos at any point in history for 13 different endings (including the Developer Room!).",
         "Black Omen 3x: Complete o Black Omen em 1000 AD PRIMEIRO, depois 600 AD e por fim 12.000 BC — assim dá para roubar 3 Prism Helms e 3 Prism Dresses!\nNew Game+: Zere uma vez para desafiar Lavos em qualquer era e descobrir 13 finais diferentes (incluindo a Sala dos Criadores!)."),
    ]),
    (["final fantasy vi", "final fantasy iii"], [
        ("Sabin's Blitz Inputs & Saving Shadow", "Golpes Blitz do Sabin e Como Salvar Shadow",
         "Pummel: Left, Right, Left | Aura Bolt: Down, Down-Left, Left | Suplex (works on the Phantom Train!): X, Y, Down, Up\nCRITICAL SPOILER-FREE TIP: On the Floating Continent countdown, choose 'Wait' at the airship jump point and let the timer run down to 0:05 to save a party member permanently!",
         "Pummel: Esq, Dir, Esq | Aura Bolt: Baixo, Diag-Esq, Esq | Suplex (funciona no Trem Fantasma!): X, Y, Baixo, Cima\nDICA DE OURO: Na contagem regressiva do Continente Flutuante, escolha 'Esperar' (Wait) na beirada e deixe o relógio chegar a 0:05 para salvar um aliado para sempre!"),
    ]),
    (["mega man x"], [
        ("Secret Hadouken Capsule!", "Cápsula Secreta do Hadouken!"),
    ][:0] + [
        ("Secret Hadouken Capsule!", "Cápsula Secreta do Hadouken!",
         "Requirement: Collect all 8 Heart Tanks, all 4 Sub-Tanks, and all 4 Armor Parts.\nEnter Armored Armadillo's stage, ride the final mine cart to the top cliff above the boss door, die or exit 4 times in a row — on the 5th visit at FULL HP, Dr. Light appears in Ryu's headband to grant the 1-hit-KO Hadouken (Down, DF, Forward + Shoot)!",
         "Requisitos: Pegue os 8 Heart Tanks, 4 Sub-Tanks e 4 peças da Armadura.\nEntre na fase do Armored Armadillo, chegue ao penhasco acima da porta do chefe no último carrinho, repita 4 vezes — na 5ª visita com VIDA CHEIA, Dr. Light aparece de faixa do Ryu e ensina o Hadouken (mata chefes em 1 golpe: Baixo, DF, Frente + Tiro)!"),
    ]),
    (["donkey kong country 2"], [
        ("50 Lives & Lost World", "50 Vidas e Mundo Perdido",
         "Lost World: Collect Kremkoins in Bonus Rooms and pay Klubba at Klubba's Kiosk (15 Kremkoins per world) to unlock the secret Lost World & true K. Rool ending!\nTip: Hold Y to run and roll off ledges — you can still jump mid-air right after rolling off an edge!",
         "Lost World: Colete Kremkoins nas salas bônus e pague Klubba (15 moedas por mundo) para abrir o Mundo Perdido e o final verdadeiro!\nDica: Role para fora de plataformas — você ainda consegue pular no ar logo após cair rolando!"),
    ]),
    (["donkey kong country"], [
        ("50 Lives Code (BARRAL)", "Código de 50 Vidas (BARRAL)",
         "On the File Select screen, highlight 'ERASE GAME' and quickly press B, A, R, R, A, L — a chime plays and every game starts with 50 Lives!\nBonus Tip: Roll into walls that look cracked or jump off cliffs near bananas to uncover hidden Bonus Barrels.",
         "Na tela de seleção de Save, destaque 'ERASE GAME' e aperte rápido B, A, R, R, A, L — um som confirma e você começa com 50 Vidas!\nDica: Role contra paredes rachadas ou salte em abismos com bananas indicando barris bônus secretos."),
    ]),
    (["zelda a link to the past"], [
        ("All 4 Bottles & Tempered Sword", "As 4 Garrafas e a Espada Temperada",
         "4 Bottles: (1) Buy from Kakariko merchant (100 Rupees), (2) Behind Kakariko Inn, (3) Under the river bridge east of Link's house, (4) Locked chest in Dark World Village of Outcasts (bring to desert locksmith).\nUpgraded Sword: Rescue the Blacksmith's frog partner in Dark World to forge the Tempered Sword!",
         "4 Garrafas: (1) Vendedor em Kakariko (100 Rupees), (2) Fundos da pousada em Kakariko, (3) Sob a ponte do rio a leste da casa do Link, (4) Baú trancado na Vila dos Párias (leve ao chaveiro do deserto).\nEspada Melhorada: Resgate o ferreiro sapo no Dark World para forjar a Tempered Sword!"),
    ]),
    (["streets of rage 2"], [
        ("Hidden 1-Ups & Mania Mode", "Vidas Ocultas e Modo Mania",
         "Stage 1 Free 1-Up: Right at the start, walk to the bottom-left corner next to the yellow car & garbage cans and punch/search!\nMania Difficulty & 9 Lives: Hold A + B on Controller 2 while selecting Options on the Title Screen.\nPro Tip: Press Forward, Forward + Attack for your character's invincible blitz attack (Grand Upper for Axel!).",
         "Vida Grátis na Fase 1: Logo no início, vá no canto inferior esquerdo perto do carro amarelo e dê um soco no chão!\nModo Mania e 9 Vidas: Segure A + B no Controle 2 ao entrar em Options.\nDica Pro: Aperte Frente, Frente + Ataque para o golpe especial sem gastar vida (Grand Upper do Axel!)."),
    ]),
    (["top gear"], [
        ("Pit Stops & Nitro Strategy", "Pit Stops e Estratégia de Nitro",
         "Always save 1 Nitro for the final straightaway of each race — use it just after exiting the last sharp curve.\nWatch your fuel gauge on 5+ lap tracks (Germany, Italy, UK): pit on Lap 3 or 4 BEFORE hitting empty so you don't crawl to the finish!",
         "Guarde sempre 1 Nitro para a reta final de cada corrida — ative logo ao sair da última curva fechada.\nFique de olho no combustível em pistas de 5+ voltas (Alemanha, Itália, Reino Unido): entre no box na volta 3 ou 4 ANTES de secar!"),
    ]),
    (["contra iii"], [
        ("Weapon Locking & Pro Tips", "Travar Armas e Dicas Pro",
         "Hold R to stand still and aim freely in all 8 directions — essential for bosses!\nPress L + R together while holding Shoot to fire BOTH held weapons simultaneously in a spinning barrage.\nBest combo: Spread (S) + Homing (H) or Laser (L).",
         "Segure R para ficar parado e mirar livremente em 8 direções — essencial nos chefes!\nAperte L + R juntos segurando Tiro para disparar SUAS DUAS armas ao mesmo tempo girando.\nMelhor combo: Spread (S) + Homing (H) ou Laser (L)."),
    ]),
    (["castlevania aria of sorrow"], [
        ("True Ending Soul Combo!", "Combo de Almas do Final Verdadeiro!"),
    ][:0] + [
        ("True Ending Soul Setup", "Almas para o Final Verdadeiro",
         "To unlock the Chaos Realm and true ending: before defeating Graham Jones in the Top Floor throne room, equip THREE specific souls — Flame Demon (Red), Giant Bat (Blue), and Succubus (Yellow)! Clues are hidden in the 3 Ancient Books across the castle.",
         "Para abrir o Reino do Caos e o final verdadeiro: antes de derrotar Graham Jones no salão do trono, equipe TRÊS almas específicas — Flame Demon (Vermelha), Giant Bat (Azul) e Succubus (Amarela)! As pistas estão nos 3 Livros Antigos do castelo."),
    ]),
    (["super mario kart"], [
        ("Mini-Turbo & Instant Boost Start", "Largada Turbo e Mini-Turbo",
         "Boost Start: Hold Accelerate RIGHT as the second red light turns off (just before green!) to launch like a rocket.\nFeather Shortcut: On Ghost Valley 1, use a Feather (or Mushroom) at the broken guardrail on the left to shave 5 seconds per lap!",
         "Largada Turbo: Aperte Acelerar EXATAMENTE quando a 2ª luz vermelha apagar (um instante antes do verde!) para sair voando.\nAtalho da Pena: Em Ghost Valley 1, use a Pena no trecho quebrado à esquerda para ganhar 5 segundos por volta!"),
    ]),
    (["pokemon emerald", "pokemon firered", "pokemon crystal", "pokemon yellow"], [
        ("Type Matchups & Catching Tip", "Vantagens de Tipo e Dica de Captura",
         "Sleep & Freeze double your capture rate far more than Paralysis/Poison — bring a Pokémon with Spore, Hypnosis, or Thunder Wave + False Swipe!\nClassic triangle: Fire beats Grass, Grass beats Water, Water beats Fire; Electric destroys Water/Flying; Ice melts Dragon.",
         "Sono e Congelamento dobram a chance de captura muito mais que Paralisia/Veneno — leve um Pokémon com Hypnosis/Spore + False Swipe!\nTriângulo clássico: Fogo > Planta > Água > Fogo; Elétrico domina Água/Voador; Gelo derrete Dragão."),
    ]),
    (["shining force ii"], [
        ("Secret Character & Mithril Weapons", "Personagens Secretos e Armas de Mithril",
         "Don't promote characters immediately at Level 20! Waiting until Level 25-30 builds massive stats for Super difficulty.\nSave every Mithril piece you find — the dwarven blacksmith in Elven Town forges endgame weapons like the Gisarme, Ground Axe, and Force Sword!",
         "Não promova seus heróis logo no Nível 20! Esperar até o Nível 25-30 gera atributos muito mais fortes.\nGuarde cada pedaço de Mithril encontrado — o ferreiro anão forja armas lendárias de fim de jogo como Gisarme e Force Sword!"),
    ]),
    (["gunstar heroes"], [
        ("Best Weapon Combos", "Melhores Combos de Armas",
         "Chaser + Force (Green + Blue): Homing rapid-fire bullets — best all-around combo for clearing screens and bosses!\nLightning + Chaser (Yellow + Green): Guided lightning beam that locks straight onto boss weak points.",
         "Chaser + Force (Verde + Azul): Tiros rápidos teleguiados — melhor combinação geral do jogo!\nLightning + Chaser (Amarelo + Verde): Raio guiado que gruda direto no ponto fraco dos chefes."),
    ]),
    (["super castlevania iv"], [
        ("8-Way Whip & Limp Whip Trick", "Chicote 8 Direções e Truque do Chicote Solto",
         "Hold Attack after whipping to dangle the chain loosely — swirl the D-pad to block incoming fireballs & small projectiles!\nRemember you can whip diagonally up-right/up-left and swing from golden rings.",
         "Segure Ataque após chicotear para deixar a corrente solta — gire o direcional para bloquear bolas de fogo e projéteis!\nLembre-se de usar o chicote nas diagonais e balançar nas argolas douradas."),
    ]),
    (["yoshi s island"], [
        ("100-Point Stage Formula", "Fórmula dos 100 Pontos por Fase",
         "Every stage totals 100 points: 30 Stars (full timer at goal) + 20 Red Coins (look for slightly reddish-pink coins!) + 5 Smiley Flowers.\nGetting 100 on all 8 stages of a world unlocks that world's Extra Stage!",
         "Cada fase soma 100 pontos: 30 Estrelas (chegue com o contador cheio) + 20 Moedas Vermelhas (repare no tom levemente rosado!) + 5 Flores Sorridentes.\nFazer 100 nas 8 fases de um mundo libera a Fase Extra secreta!"),
    ]),
]

# ---------------------------------------------------------------------------
# 4. Curated RetroAchievements / Curator Challenge Sets (Offline + RA Sync Ready)
# ---------------------------------------------------------------------------
# Tuple: (patterns, [(ra_id, pts, title_en, title_pt, desc_en, desc_pt)])
ACHIEVEMENTS_DATA: list[tuple[list[str], list[tuple[int, int, str, str, str, str]]]] = [
    (["chrono trigger"], [
        (1001, 5,  "Millennial Fair Champion", "Campeão da Feira do Milênio",
         "Win 40 Silver Points at Leene Square and examine Marle's pendant.",
         "Vença jogos na Praça Leene e inicie a viagem temporal no Telepod."),
        (1002, 10, "Guardian of the Masamune", "Guardião da Masamune",
         "Reforge the legendary Masamune and open the way to Magus's Castle.",
         "Reforje a lendária Masamune e abra o caminho para o Castelo de Magus."),
        (1003, 25, "The Dream Team's Summit", "O Ápice do Dream Team",
         "Conquer the Black Omen and defeat Lavos to save 1999 AD.",
         "Vença o Black Omen e derrote Lavos para salvar o ano de 1999."),
        (1004, 50, "Master of Time (New Game+)", "Mestre do Tempo (New Game+)",
         "Defeat Lavos early in New Game+ to witness an alternate ending.",
         "Derrote Lavos cedo no New Game+ para desbloquear um final alternativo."),
    ]),
    (["super mario world"], [
        (1101, 5,  "Yoshi's Partner", "Parceiro do Yoshi",
         "Clear Yoshi's Island 2 and unlock the Yellow Switch Palace.",
         "Complete Yoshi's Island 2 e ative o Yellow Switch Palace."),
        (1102, 10, "Secret of Donut Plains", "Segredo de Donut Plains",
         "Discover the hidden Top Secret Area exit in Donut Ghost House.",
         "Descubra a saída secreta Top Secret Area na Donut Ghost House."),
        (1103, 25, "King of Dinosaur Land", "Rei da Terra dos Dinossauros",
         "Defeat Bowser in the Valley of Bowser and rescue Princess Toadstool.",
         "Derrote Bowser no Valley of Bowser e resgate a Princesa."),
        (1104, 50, "Tubular Legend (96* Exits)", "Lenda Tubular (96* Saídas)",
         "Conquer all 8 Special World stages and achieve 96* exits.",
         "Vença as 8 fases do Special World e conquiste o lendário 96*."),
    ]),
    (["super metroid"], [
        (1201, 5,  "Return to Zebes", "Retorno a Zebes",
         "Escape Ceres Space Colony and acquire the Morph Ball & Bombs.",
         "Escape da colônia espacial Ceres e recupere a Morph Ball e Bombas."),
        (1202, 10, "Kraid's Lair", "Covil de Kraid",
         "Defeat Kraid in Brinstar and claim the Varia Suit.",
         "Derrote Kraid em Brinstar e conquiste a Varia Suit."),
        (1203, 25, "Save the Animals!", "Salve os Animais!",
         "Free the Etecoons and Dachora during the final escape from Tourian.",
         "Liberte os Etecoons e Dachora durante a fuga final de Tourian."),
        (1204, 50, "Galactic Speedrunner", "Speedrunner Galáctico",
         "Complete Super Metroid in under 3 hours of in-game time.",
         "Complete Super Metroid em menos de 3 horas de tempo de jogo."),
    ]),
    (["street fighter ii", "super street fighter"], [
        (1301, 5,  "First Hadouken", "Primeiro Hadouken",
         "Win your first Arcade match without losing a round.",
         "Vença sua primeira luta no modo Arcade sem perder um round."),
        (1302, 10, "Perfect Warrior", "Guerreiro Perfeito",
         "Score a 'PERFECT' round victory against any World Warrior.",
         "Conquiste uma vitória 'PERFECT' contra qualquer lutador."),
        (1303, 25, "Car Crusher", "Demolidor de Carros",
         "Completely destroy the bonus stage car before time expires.",
         "Destrua completamente o carro da fase bônus antes do tempo acabar."),
        (1304, 50, "World Warrior Champion", "Campeão Mundial",
         "Defeat Balrog, Vega, Sagat, and M. Bison to win the tournament.",
         "Derrote Balrog, Vega, Sagat e M. Bison e vença o torneio."),
    ]),
    (["sonic the hedgehog 2", "sonic 2"], [
        (1401, 5,  "Emerald Hill Dash", "Corrida em Emerald Hill",
         "Clear Emerald Hill Zone Act 1 in under 45 seconds.",
         "Complete Emerald Hill Zone Ato 1 em menos de 45 segundos."),
        (1402, 10, "Chemical Plant Survivor", "Sobrevivente da Chemical Plant",
         "Beat Chemical Plant Zone Act 2 without drowning once.",
         "Vença Chemical Plant Zone Ato 2 sem se afogar nenhuma vez."),
        (1403, 25, "Super Sonic Awakens", "Despertar do Super Sonic",
         "Collect all 7 Chaos Emeralds in the Half-Pipe Special Stages.",
         "Colete todas as 7 Esmeraldas do Caos nas fases especiais."),
        (1404, 50, "Death Egg Destroyer", "Destruidor do Death Egg",
         "Defeat Silver Sonic and the Death Egg Robot with zero rings.",
         "Derrote Silver Sonic e o Death Egg Robot sem nenhum anel."),
    ]),
    (["streets of rage 2"], [
        (1501, 5,  "Barbon's Beatdown", "Vitória sobre Barbon",
         "Clear Stage 1 (Downtown) and defeat Barbon without continuing.",
         "Complete a Fase 1 e derrote Barbon sem usar Continue."),
        (1502, 10, "Amusement Park Hero", "Herói do Parque",
         "Survive the Pirate Ship & Alien corridor in Stage 3.",
         "Sobreviva ao Navio Pirata e ao corredor Alien na Fase 3."),
        (1503, 25, "Syndicate Takedown", "Queda do Sindicato",
         "Defeat Shiva and Mr. X to free Adam and save the city.",
         "Derrote Shiva e Mr. X para resgatar Adam e salvar a cidade."),
    ]),
    (["donkey kong country"], [
        (1601, 5,  "Kongo Jungle Explorer", "Explorador da Selva",
         "Collect all K-O-N-G letters in Jungle Hijinxs.",
         "Colete todas as letras K-O-N-G em Jungle Hijinxs."),
        (1602, 10, "Mine Cart Carnage Master", "Mestre do Carrinho",
         "Survive Mine Cart Carnage without losing a single life.",
         "Sobreviva a Mine Cart Carnage sem perder nenhuma vida."),
        (1603, 25, "Hoard Reclaimed", "Tesouro Recuperado",
         "Defeat King K. Rool on Gang-Plank Galleon (watch the fake credits!).",
         "Derrote King K. Rool no galeão (cuidado com os créditos falsos!)."),
    ]),
    (["zelda a link to the past"], [
        (1701, 5,  "Blade of Evil's Bane", "Lâmina que Bane o Mal",
         "Collect the three Pendants and pull the Master Sword in Lost Woods.",
         "Colete os três Pingentes e retire a Master Sword em Lost Woods."),
        (1702, 10, "Into the Dark World", "Rumo ao Mundo Sombrio",
         "Defeat Agahnim at Hyrule Castle Tower and step onto the Pyramid.",
         "Derrote Agahnim na torre do castelo e chegue à Pirâmide."),
        (1703, 25, "Hero of Light and Dark", "Herói da Luz e das Trevas",
         "Rescue all 7 Maidens and defeat Ganon inside the Pyramid of Power.",
         "Resgate as 7 Donzelas e derrote Ganon na Pirâmide do Poder."),
    ]),
    (["final fantasy vi"], [
        (1801, 5,  "Suplex the Phantom Train", "Suplex no Trem Fantasma",
         "Use Sabin's Blitz Suplex directly on the Phantom Train boss.",
         "Aplique o golpe Suplex do Sabin diretamente no Trem Fantasma."),
        (1802, 10, "Aria Di Mezzo Carattere", "Ária da Ópera",
         "Perform Celes's opera scene flawlessly and stop Ultros.",
         "Complete a cena da Ópera de Celes sem errar a letra e detenha Ultros."),
        (1803, 25, "World of Balance Restored", "Equilíbrio Restaurado",
         "Ascend Kefka's Tower and defeat Kefka with your reunited party.",
         "Escale a Torre de Kefka e derrote Kefka com o grupo reunido."),
    ]),
    (["top gear"], [
        (1901, 5,  "Las Vegas Podium", "Pódio em Las Vegas",
         "Finish 1st in the USA Country Championship.",
         "Termine em 1º lugar no campeonato dos Estados Unidos."),
        (1902, 10, "Fuel Saver", "Mestre do Pit Stop",
         "Win an Italian or German endurance race with a clean pit stop.",
         "Vença uma corrida longa na Itália ou Alemanha com pit stop perfeito."),
        (1903, 25, "World Grand Prix Legend", "Lenda Mundial do Top Gear",
         "Conquer all 8 countries and lift the World Championship trophy.",
         "Vença os 8 países e levante o troféu do Campeonato Mundial."),
    ]),
    (["mega man x"], [
        (2001, 5,  "Chill Penguin First!", "Chill Penguin Primeiro!",
         "Defeat Chill Penguin and claim the essential Dash Boots.",
         "Derrote Chill Penguin e conquiste as Botas de Dash essenciais."),
        (2002, 10, "Ryu's Secret Disciple", "Discípulo Secreto de Ryu",
         "Unlock Dr. Light's hidden Hadouken capsule in Armored Armadillo's stage.",
         "Desbloqueie a cápsula secreta do Hadouken na fase do Armored Armadillo."),
        (2003, 25, "Sigma's Fortress Cleared", "Fortaleza de Sigma Conquistada",
         "Defeat Vile, Velguarder, and both forms of Sigma.",
         "Derrote Vile, Velguarder e as duas formas finais de Sigma."),
    ]),
    (["castlevania aria of sorrow"], [
        (2101, 5,  "Eclipse Awakening", "Despertar do Eclipse",
         "Defeat Creaking Skull and begin collecting Tactical Souls.",
         "Derrote Creaking Skull e comece a absorver Almas Táticas."),
        (2102, 10, "Julius Belmont's Test", "Teste de Julius Belmont",
         "Best Julius Belmont in the throne duel after unlocking the secret path.",
         "Vença o duelo épico contra Julius Belmont no caminho secreto."),
        (2103, 25, "Conqueror of Chaos", "Conquistador do Caos",
         "Equip the 3 prophetic souls and defeat Chaos for the true ending.",
         "Equipe as 3 almas proféticas e derrote o Caos no final verdadeiro."),
    ]),
    (["pokemon emerald"], [
        (2201, 5,  "Hoenn Journey Begins", "Jornada em Hoenn",
         "Earn the Stone Badge from Roxanne in Rustboro City.",
         "Conquiste a Stone Badge derrotando Roxanne em Rustboro."),
        (2202, 10, "Sky Pillar Awakening", "Despertar no Sky Pillar",
         "Summon Rayquaza atop Sky Pillar to calm Groudon and Kyogre.",
         "Desperte Rayquaza no topo da Sky Pillar para acalmar Groudon e Kyogre."),
        (2203, 25, "Hoenn League Champion", "Campeão da Liga de Hoenn",
         "Defeat the Elite Four and Champion Wallace to enter the Hall of Fame.",
         "Vença a Elite Four e o Campeão Wallace para entrar no Hall da Fama."),
    ]),
    (["shining force ii"], [
        (2301, 5,  "Granseal Escape", "Fuga de Granseal",
         "Lead Bowie and the Shining Force safely across the sea to Parmecia.",
         "Lidere Bowie e a Shining Force em segurança até Parmecia."),
        (2302, 25, "Fall of Zeon", "Queda de Zeon",
         "Forge Mithril gear and vanquish King Zeon in Ancient Tower.",
         "Forje armas de Mithril e derrote o Rei Zeon na Torre Antiga."),
    ]),
    (["mortal kombat ii"], [
        (2401, 5,  "Flawless Victory", "Vitória Impecável",
         "Achieve a Flawless Victory on the Arcade Tower.",
         "Conquiste uma Flawless Victory na Torre Arcade."),
        (2402, 10, "Finish Him!", "Finalize-o!",
         "Execute a classic Fatality or Stage Fatality in The Dead Pool / Pit II.",
         "Execute um Fatality clássico ou de cenário em The Dead Pool / Pit II."),
        (2403, 25, "Emperor Dethroned", "Imperador Destronado",
         "Defeat Kintaro and Shao Kahn to win the Outworld tournament.",
         "Derrote Kintaro e Shao Kahn no torneio de Outworld."),
    ]),
]

# ---------------------------------------------------------------------------
# 4b. Rich Long-Form Structured Stories (No 560-byte cap! Lives in CDB1 pool)
#     Structured into: What to Notice · Design Craft · Creation Context
# ---------------------------------------------------------------------------
LONG_STORIES: dict[str, tuple[str, str]] = {
    "snes_chrono_trigger": (
        "WHAT TO NOTICE WHEN YOU PLAY||"
        "Watch how battles happen right on the exploration map with zero screen transitions. Enemies patrol visibly, and your characters' positions determine whether Dual and Triple Techs hit multiple targets at once.||"
        "A DEFINING DESIGN CHOICE||"
        "Instead of padding the adventure with mandatory grinding, the Dream Team built a tight 22-hour arc where every era (65,000,000 BC to 2300 AD) transforms the same world map. Actions in the past ripple into the future — and New Game+ lets you confront Lavos at virtually any point in the story for 13 distinct endings.||"
        "CREATION CONTEXT||"
        "Conceived in 1992 after Hironobu Sakaguchi (Final Fantasy), Yuji Horii (Dragon Quest), and manga artist Akira Toriyama met at SIGGRAPH, the project brought together Squaresoft's finest programmers and artists, including director Takashi Tokita and Yoshinori Kitase. Composer Yasunori Mitsuda worked tirelessly on his breakout score until exhaustion forced him to rest, with Nobuo Uematsu stepping in to finish ten tracks.",

        "O QUE OBSERVAR AO JOGAR||"
        "Repare como as batalhas acontecem diretamente no próprio mapa, sem cortes de tela. Os inimigos patrulham visivelmente e a posição dos personagens no cenário decide se Técnicas Duplas e Triplas acertam vários alvos ao mesmo tempo.||"
        "UMA ESCOLHA DE DESIGN DECISIVA||"
        "Em vez de esticar a jornada com grinding obrigatório, o 'Dream Team' construiu uma campanha enxuta de cerca de 22 horas em que cada era (de 65.000.000 a.C. a 2300 d.C.) transforma o mesmo mapa. Decisões no passado ecoam no futuro — e o modo New Game+ permite enfrentar Lavos em quase qualquer momento para descobrir 13 finais diferentes.||"
        "CONTEXTO DE CRIAÇÃO||"
        "Idealizado em 1992 após Hironobu Sakaguchi (Final Fantasy), Yuji Horii (Dragon Quest) e o mangaká Akira Toriyama se encontrarem na SIGGRAPH, o projeto reuniu a elite da Squaresoft sob direção de Takashi Tokita e Yoshinori Kitase. O jovem compositor Yasunori Mitsuda entregou sua estreia inesquecível trabalhando até a exaustão, quando Nobuo Uematsu assumiu dez faixas para ajudá-lo a se recuperar.",
    ),
    "snes_super_metroid": (
        "WHAT TO NOTICE WHEN YOU PLAY||"
        "Super Metroid teaches almost everything without a single tutorial text box. Notice how the silent return to Crateria mirrors the original NES opening — and how friendly creatures (Etecoons and Dachora) quietly demonstrate the secret Wall Jump and Shinespark right in front of you.||"
        "A DEFINING DESIGN CHOICE||"
        "Director Yoshio Sakamoto and Nintendo R&D1 turned a 24-megabit cartridge into an interconnected labyrinth where every new beam, suit, or visor recontextualizes rooms you already crossed. Its subtle sequence-breaking possibilities kept speedrunners discovering new routes thirty years later.||"
        "CREATION CONTEXT||"
        "Developed by a small 15-person team at Nintendo R&D1 and Intelligent Systems, Super Metroid pushed the SNES Sony SPC700 audio chip to create Kenji Yamamoto's haunting, atmospheric synth soundtrack.",

        "O QUE OBSERVAR AO JOGAR||"
        "Super Metroid ensina quase tudo sem uma única caixa de tutorial. Observe como o retorno silencioso a Crateria espelha o começo do NES — e como criaturas amigáveis (Etecoons e Dachora) demonstram silenciosamente o Wall Jump e o Shinespark bem na sua frente.||"
        "UMA ESCOLHA DE DESIGN DECISIVA||"
        "O diretor Yoshio Sakamoto e a Nintendo R&D1 transformaram um cartucho de 24 megabits em um labirinto contínuo onde cada raio ou traje ressignifica salas já visitadas. A liberdade de quebrar a ordem prevista manteve a cena de speedrun viva por mais de trinta anos.||"
        "CONTEXTO DE CRIAÇÃO||"
        "Produzido por uma equipe enxuta de cerca de 15 pessoas na Nintendo R&D1 e Intelligent Systems, o jogo explorou o chip sonoro SPC700 da Sony para entregar a trilha atmosférica inesquecível de Kenji Yamamoto.",
    ),
    "snes_street_fighter_ii": (
        "WHAT TO NOTICE WHEN YOU PLAY||"
        "Feel the rhythm of spacing ('footsies') and canceling normal punches into special moves like Ryu's Hadouken or Guile's Sonic Boom. What began as an accidental timing overlap during debugging became the combo system that defined competitive fighting games.||"
        "A DEFINING DESIGN CHOICE||"
        "Before Street Fighter II, arcade fighters mostly pitted identical mirror characters against each other. Akira Nishitani and Akira Yasuda crafted eight distinct global warriors — grapplers, zoners, charge characters, and rushdown fighters — balanced around an intuitive 6-button layout.||"
        "CREATION CONTEXT||"
        "Released on Capcom's CPS-1 arcade board in 1991 and ported to SNES in 1992 on a landmark 16-megabit cartridge, Street Fighter II became Capcom's defining console blockbuster and the centerpiece of 1990s arcades and Brazilian locadoras.",

        "O QUE OBSERVAR AO JOGAR||"
        "Sinta o ritmo de distância e o cancelamento de golpes normais em especiais como o Hadouken de Ryu ou o Sonic Boom de Guile. O que nasceu como uma sobreposição acidental de quadros durante testes virou o sistema de combos que definiu os jogos de luta competitivos.||"
        "UMA ESCOLHA DE DESIGN DECISIVA||"
        "Antes de Street Fighter II, jogos de luta costumavam colocar lutadores idênticos frente a frente. Akira Nishitani e Akira Yasuda criaram oito guerreiros mundiais distintos — agarradores, defensivos e ofensivos — equilibrados em um layout intuitivo de seis botões.||"
        "CONTEXTO DE CRIAÇÃO||"
        "Lançado na placa arcade CPS-1 em 1991 e convertido ao SNES em 1992 em um cartucho histórico de 16 megabits, tornou-se o maior fenômeno da Capcom e presença obrigatória nos fliperamas e locadoras do Brasil nos anos 90.",
    ),
    "snes_super_mario_world": (
        "WHAT TO NOTICE WHEN YOU PLAY||"
        "Every stage introduces a clear visual rule in a safe space before raising the stakes. Notice the color-coded map dots: yellow stages have one exit, while red stages conceal a second keyhole exit opening secret paths and Switch Palaces.||"
        "A DEFINING DESIGN CHOICE||"
        "Shigeru Miyamoto and Takashi Tezuka finally realized their longtime wish to give Mario a rideable dinosaur companion — Yoshi — while refining momentum, spin jumps, and the Cape Feather into one of the tightest platforming physics engines ever coded.||"
        "CREATION CONTEXT||"
        "Launched alongside the Super Famicom in November 1990 (and bundled with the SNES in 1991), Super Mario World showcased the console's richer color palette, hardware rotation/scaling, and Koji Kondo's playful single-motif soundtrack.",

        "O QUE OBSERVAR AO JOGAR||"
        "Cada fase apresenta uma ideia visual clara em segurança antes de elevar o desafio. Repare nos pontos coloridos do mapa: fases amarelas têm uma saída, enquanto fases vermelhas escondem uma segunda saída secreta que abre atalhos e os Switch Palaces.||"
        "UMA ESCOLHA DE DESIGN DECISIVA||"
        "Shigeru Miyamoto e Takashi Tezuka finalmente realizaram o antigo desejo de dar a Mario um dinossauro montável — Yoshi — enquanto refinavam o pulo giratório e a Capa em uma das físicas de plataforma mais precisas já programadas.||"
        "CONTEXTO DE CRIAÇÃO||"
        "Lançado junto ao Super Famicom em novembro de 1990 (e incluído na caixa do SNES em 1991), exibiu a nova paleta de cores do console, efeitos de rotação/escala e a trilha criativa de Koji Kondo.",
    ),
    "sega_streets_of_rage_2": (
        "WHAT TO NOTICE WHEN YOU PLAY||"
        "Listen to the Yamaha YM2612 FM synthesizer pulse like a real 1992 club sound system while you chain jabs, throws, and forward-forward Blitz attacks across Neon-lit streets.||"
        "A DEFINING DESIGN CHOICE||"
        "Instead of copying Final Fight's stiff pacing, Ancient and Sega doubled sprite sizes, added distinct character archetypes (Axel's power, Blaze's speed, Max's wrestling grabs, Skate's dash), and tuned enemy telegraphs so two players can read crowds effortlessly.||"
        "CREATION CONTEXT||"
        "Composed by Yuzo Koshiro and Motohiro Kawashima using custom sound drivers inspired by Detroit techno and Chicago house, Streets of Rage 2 became the undisputed 16-bit benchmark for home beat 'em ups.",

        "O QUE OBSERVAR AO JOGAR||"
        "Ouça o sintetizador FM Yamaha YM2612 pulsar como uma pista de dança de 1992 enquanto você encadeia socos, arremessos e golpes Blitz (frente, frente + ataque) pelas ruas iluminadas de neon.||"
        "UMA ESCOLHA DE DESIGN DECISIVA||"
        "A equipe da Ancient e da Sega dobrou o tamanho dos sprites, diferenciou os quatro personagens (força do Axel, agilidade da Blaze, agarrões do Max e corrida do Skate) e afinou a leitura de multidões para tornar o cooperativo para 2 jogadores impecável.||"
        "CONTEXTO DE CRIAÇÃO||"
        "Com trilha composta por Yuzo Koshiro e Motohiro Kawashima em drivers próprios inspirados em house e techno de Detroit, Streets of Rage 2 tornou-se a referência definitiva dos beat 'em ups 16-bit.",
    ),
}

# ---------------------------------------------------------------------------
# 5. "On This Day in Gaming" Dated Milestones (24 real historical dates)
# ---------------------------------------------------------------------------
MILESTONES_DATA: list[tuple[int, int, int, str, str, str, str, str]] = [
    (1, 22, 1995, "Mega Man X2 Hits North America", "Mega Man X2 chega às Américas",
     "Capcom adds the custom Cx4 wireframe coprocessor chip directly inside the SNES cartridge.",
     "A Capcom incluiu o chip coprocessador Cx4 dentro do cartucho de SNES para efeitos 3D wireframe.", "mega man x2"),
    (2, 6, 1991, "Street Fighter II Revolutionizes Arcades", "Street Fighter II revoluciona os fliperamas",
     "Capcom's CPS-1 fighter invents combos, distinct global fighters, and competitive head-to-head gaming.",
     "O clássico da Capcom popularizou combos, lutadores mundiais e a cultura competitiva de fliperamas.", "street fighter ii"),
    (2, 27, 1996, "Pokémon Launches in Japan", "Pokémon nasce no Japão",
     "Game Freak releases Pocket Monsters Red & Green on Game Boy, sparking the biggest media franchise in history.",
     "A Game Freak lança Pocket Monsters no Game Boy, iniciando a maior franquia da história dos games.", "pokemon"),
    (3, 11, 1995, "Chrono Trigger Launches in Japan", "Chrono Trigger é lançado no Japão",
     "Sakaguchi, Horii, Toriyama, and Mitsuda unite to deliver one of gaming's greatest time-travel RPGs.",
     "Sakaguchi, Horii, Toriyama e Mitsuda se unem no RPG de viagem no tempo mais celebrado da história.", "chrono trigger"),
    (3, 19, 1994, "Super Metroid Arrives on Super Famicom", "Super Metroid chega ao Super Famicom",
     "Nintendo R&D1 creates the atmospheric, wordless exploration blueprint that defines Metroidvania.",
     "A Nintendo R&D1 cria o molde atmosférico e sem diálogos que batizou o gênero Metroidvania.", "super metroid"),
    (3, 21, 2001, "Game Boy Advance Launches", "Lançamento do Game Boy Advance",
     "Nintendo brings true 32-bit portable power, becoming home to Aria of Sorrow, Metroid Fusion, and Golden Sun.",
     "A Nintendo traz 32 bits para o bolso, casa de Aria of Sorrow, Metroid Fusion e Golden Sun.", "castlevania aria of sorrow"),
    (4, 2, 1994, "Final Fantasy VI Releases in Japan", "Final Fantasy VI estreia no Japão",
     "Squaresoft pushes the 16-bit SNES to its dramatic limit with an ensemble cast and the legendary Opera scene.",
     "A Squaresoft leva o SNES ao limite dramático com um elenco inesquecível e a lendária cena da Ópera.", "final fantasy vi"),
    (4, 21, 1989, "Original Game Boy Launches", "Lançamento do Game Boy original",
     "Gunpei Yokoi's philosophy of 'lateral thinking with weathered technology' turns Tetris into a global obsession.",
     "A filosofia de Gunpei Yokoi transforma o portátil de 4 tons de verde e Tetris em febre mundial.", "tetris"),
    (5, 6, 2003, "Castlevania: Aria of Sorrow Releases", "Castlevania: Aria of Sorrow é lançado",
     "Koji Igarashi's Tactical Soul system makes Soma Cruz's adventure a crown jewel of portable gaming.",
     "O sistema Tactical Soul de Koji Igarashi torna a aventura de Soma Cruz uma joia do GBA.", "castlevania aria of sorrow"),
    (6, 23, 1991, "Sonic the Hedgehog Debuts", "Estreia de Sonic the Hedgehog",
     "Yuji Naka and Naoto Ohshima unleash Sega's blue blur, catapulting Mega Drive / Genesis into a 16-bit juggernaut.",
     "Yuji Naka e Naoto Ohshima lançam o ouriço azul, transformando o Mega Drive em fenômeno 16-bit.", "sonic the hedgehog"),
    (7, 19, 1991, "Final Fantasy IV Launches", "Final Fantasy IV estreia no Japão",
     "Introduces the Active Time Battle (ATB) system that defines Squaresoft RPGs for an entire decade.",
     "Introduz o sistema Active Time Battle (ATB) que definiu os RPGs da Squaresoft por toda uma década.", "final fantasy iv"),
    (8, 14, 1989, "Sega Genesis Launches in North America", "Sega Genesis estreia na América do Norte",
     "Powered by a 7.6 MHz Motorola 68000, Sega brings arcade speed into living rooms years before SNES.",
     "Com processador Motorola 68000 de 7,6 MHz, a Sega leva velocidade de fliperama para casa.", "altered beast"),
    (8, 27, 1992, "Super Mario Kart Launches in Japan", "Super Mario Kart estreia no Japão",
     "Mode 7 rotation + split-screen multiplayer invents the entire kart-racing genre overnight.",
     "O Mode 7 aliado à tela dividida inventa do zero todo o gênero de corrida de kart.", "super mario kart"),
    (9, 4, 1989, "Tec Toy Launches Master System in Brazil", "Tec Toy lança o Master System no Brasil",
     "Tec Toy transforms Sega's 8-bit console into a multi-decade Brazilian icon with Portuguese games like Turma da Mônica.",
     "A Tec Toy transforma o console de 8 bits em ícone brasileiro por décadas, com jogos em português como Turma da Mônica.", "wonder boy"),
    (9, 10, 1993, "Gunstar Heroes Unleashes Treasure", "Gunstar Heroes apresenta a Treasure",
     "Ex-Konami developers debut with relentless 60 FPS boss fights and customizable dual-weapon mayhem on Mega Drive.",
     "Ex-devs da Konami estreiam com chefes insanos a 60 FPS e combinações de armas no Mega Drive.", "gunstar heroes"),
    (10, 1, 1993, "Shining Force II Launches in Japan", "Shining Force II estreia no Japão",
     "Camelot expands tactical grid battles with an open world map and one of Mega Drive's finest RPG adventures.",
     "A Camelot expande o RPG tático com mapa aberto e uma das maiores jornadas do Mega Drive.", "shining force ii"),
    (10, 31, 1991, "Super Castlevania IV Launches", "Super Castlevania IV estreia",
     "Konami pairs 8-directional whipping with moody Mode 7 rotating rooms and jazz-gothic SPC700 music.",
     "A Konami une chicote em 8 direções, salas giratórias em Mode 7 e uma trilha gótica inesquecível.", "super castlevania iv"),
    (11, 21, 1990, "Super Famicom & Super Mario World Launch", "Super Famicom e Super Mario World estreiam",
     "Nintendo's 16-bit masterpiece launches alongside Super Mario World and F-Zero, setting a new standard for 2D craft.",
     "O 16-bit da Nintendo estreia com Super Mario World e F-Zero, redefinindo o padrão da arte 2D.", "super mario world"),
    (11, 21, 1991, "A Link to the Past Arrives", "A Link to the Past chega ao Super Famicom",
     "Light World and Dark World dual-map design creates the template for decades of Zelda adventures.",
     "O mapa duplo entre Light World e Dark World cria o molde para décadas de aventuras de Zelda.", "zelda a link to the past"),
    (11, 21, 1994, "Donkey Kong Country Astounds 16-Bit Players", "Donkey Kong Country impressiona o mundo 16-bit",
     "Rare's pre-rendered Silicon Graphics sprites and David Wise's Aquatic Ambience prove the SNES still has magic.",
     "Os gráficos pré-renderizados da Rare e a trilha de David Wise provam que o SNES ainda fazia mágica.", "donkey kong country"),
    (11, 24, 1992, "Sonic 2 Day ('Sonic 2sday')", "Dia Mundial de Sonic 2 ('Sonic 2sday')",
     "Sega's first synchronized global release introduces Tails, the Spin Dash, and Super Sonic.",
     "O primeiro lançamento global simultâneo da Sega apresenta Tails, o Spin Dash e o Super Sonic.", "sonic the hedgehog 2"),
    (12, 1, 1990, "Tec Toy Brings Mega Drive to Brazil", "Tec Toy traz o Mega Drive ao Brasil",
     "Officially manufactured in Manaus, the Mega Drive wins Brazilian hearts and dominates 1990s locadoras.",
     "Fabricado oficialmente em Manaus, o Mega Drive conquista o Brasil e domina as locadoras dos anos 90.", "streets of rage 2"),
    (12, 17, 1993, "Mega Man X Reinforces 16-Bit Action", "Mega Man X reinventa a ação 16-bit",
     "Capcom's dash boots, wall kicks, and iconic intro highway teach every mechanic without a single text box.",
     "Dash, pulo na parede e a fase inicial da rodovia ensinam toda a mecânica sem uma única caixa de texto.", "mega man x"),
    (12, 20, 1992, "Streets of Rage 2 Arrives on Mega Drive", "Streets of Rage 2 chega ao Mega Drive",
     "Yuzo Koshiro and Motohiro Kawashima deliver club-grade FM synth anthems over the peak of 16-bit beat 'em ups.",
     "Yuzo Koshiro e Motohiro Kawashima entregam uma trilha eletrônica histórica no auge dos beat 'em ups.", "streets of rage 2"),
]

# 2-Player Couch Night keywords / patterns
COUCH_2P_PATTERNS = [
    r"\bstreet fighter\b", r"\bmortal kombat\b", r"\bfatal fury\b", r"\bsamurai shodown\b",
    r"\bking of fighters\b", r"\bkiller instinct\b", r"\bworld heroes\b", r"\bstreets of rage\b",
    r"\bfinal fight\b", r"\bturtles in time\b", r"\bdouble dragon\b", r"\bgolden axe\b",
    r"\bcontra\b", r"\bsunset riders\b", r"\bwild guns\b", r"\bgunstar heroes\b",
    r"\btop gear\b", r"\bsuper mario kart\b", r"\brock n roll racing\b", r"\bmicro machines\b",
    r"\bbomberman\b", r"\bnba jam\b", r"\binternational superstar soccer\b", r"\bfifa\b",
    r"\bgoof troop\b", r"\bsecret of mana\b", r"\bzombies ate my neighbors\b",
    r"\bdonkey kong country\b", r"\bworld of illusion\b", r"\btoejam\b", r"\bpuyo puyo\b",
    r"\bdr robotnik s mean bean\b", r"\btetris attack\b", r"\bbust a move\b", r"\bbubble bobble\b",
    r"\bknights of the round\b", r"\bmetal slug\b", r"\bice climbers\b", r"\bwindjammers\b",
    r"\btecmo super bowl\b", r"\bjoe mac\b", r"\bpocky rocky\b", r"\bkirby super star\b",
    r"\bmagical quest\b", r"\balien storm\b", r"\bcrack down\b", r"\bsmash tv\b",
    r"\bmutant league\b", r"\bnhl\b", r"\bworld cup\b", r"\bvirtua\b",
]
COUCH_2P_RE = [re.compile(p) for p in COUCH_2P_PATTERNS]

GEM_KEYWORDS = [
    "chrono trigger", "super mario world", "super metroid", "zelda", "donkey kong country",
    "final fantasy vi", "final fantasy iv", "earthbound", "secret of mana", "super mario rpg",
    "yoshi s island", "super mario kart", "street fighter ii", "super street fighter",
    "mortal kombat ii", "mega man x", "contra iii", "super castlevania iv", "top gear",
    "sonic the hedgehog", "sonic 2", "sonic 3", "streets of rage", "gunstar heroes",
    "shinobi iii", "phantasy star iv", "shining force", "ristar", "castle of illusion",
    "world of illusion", "quackshot", "aladdin", "golden axe", "comix zone", "rocket knight",
    "castlevania aria of sorrow", "metroid fusion", "metroid zero mission", "golden sun",
    "fire emblem", "advance wars", "pokemon emerald", "pokemon firered", "pokemon crystal",
    "mario luigi", "terranigma", "illusion of gaia", "lufia ii", "breath of fire",
    "wonder boy", "monica", "sunset riders", "turtles in time", "rock n roll racing",
    "kirby super star", "f zero", "star fox", "bomberman", "tetris", "metal slug",
    "tactics ogre", "final fantasy tactics", "demon s crest", "pocky rocky", "wild guns",
    "goof troop", "zombies ate my neighbors", "international superstar soccer", "nba jam",
    "road rash", "outrun", "toejam", "ecco", "landstalker", "beyond oasis",
]


def detect_franchise(ntitle: str) -> str:
    for name, pat in FRANCHISE_RULES:
        if re.search(pat, ntitle):
            return name
    return ""


def is_2p_couch(game: dict, ntitle: str) -> bool:
    p = (game.get("players") or "").strip()
    if any(x in p for x in ("2", "3", "4")):
        return True
    for r in COUCH_2P_RE:
        if r.search(ntitle):
            return True
    return False


def is_gem_pick(game: dict, ntitle: str) -> bool:
    if game.get("available") != "1":
        return False
    if game.get("story_en") or game.get("reception_en"):
        return True
    for kw in GEM_KEYWORDS:
        if kw in ntitle:
            return True
    return False


def match_any(ntitle: str, patterns: list[str]) -> bool:
    for p in patterns:
        if p in ntitle:
            return True
    return False


def load_catalog(catalog_path: Path) -> list[dict]:
    games = []
    with catalog_path.open("r", encoding="utf-8", errors="replace") as f:
        reader = csv.DictReader(f, delimiter="\t")
        for row in reader:
            if not row.get("id"):
                continue
            row["_norm"] = norm_title(row.get("title", "") + " " + row.get("aliases", ""))
            row["_tnorm"] = norm_title(row.get("title", ""))
            games.append(row)
    return games


def build_sqlite_and_cdb(
    catalog_path: Path,
    out_dir: Path,
    ra_unlocks: dict[int, bool] | None = None,
    extra_ra_sets: dict[str, list[dict]] | None = None,
) -> tuple[Path, Path, dict]:
    games = load_catalog(catalog_path)
    out_dir.mkdir(parents=True, exist_ok=True)
    sqlite_path = out_dir / "curator.sqlite3"
    cdb_path = out_dir / "curator_extra.cdb"

    if sqlite_path.exists():
        sqlite_path.unlink()

    con = sqlite3.connect(str(sqlite_path))
    cur = con.cursor()
    cur.executescript("""
        PRAGMA journal_mode=OFF;
        PRAGMA synchronous=OFF;
        CREATE TABLE games (
            id TEXT PRIMARY KEY,
            platform TEXT,
            title TEXT,
            year INTEGER,
            dev TEXT,
            genre TEXT,
            players TEXT,
            available INTEGER,
            series_name TEXT,
            is_2p_couch INTEGER,
            is_gem_pick INTEGER
        );
        CREATE TABLE edges (
            src_id TEXT,
            dst_id TEXT,
            edge_type INTEGER, -- 1=SERIES, 2=IF_YOU_LIKE
            score INTEGER,
            reason_en TEXT,
            reason_pt TEXT,
            source TEXT,
            PRIMARY KEY (src_id, dst_id)
        );
        CREATE INDEX idx_edges_src ON edges(src_id, edge_type, score DESC);
        CREATE TABLE guides (
            game_id TEXT,
            sort_order INTEGER,
            title_en TEXT,
            title_pt TEXT,
            body_en TEXT,
            body_pt TEXT
        );
        CREATE INDEX idx_guides_game ON guides(game_id, sort_order);
        CREATE TABLE achievements (
            game_id TEXT,
            ra_id INTEGER,
            title_en TEXT,
            title_pt TEXT,
            desc_en TEXT,
            desc_pt TEXT,
            points INTEGER,
            unlocked_ra INTEGER,
            source_type INTEGER -- 1=RA, 2=Curator
        );
        CREATE INDEX idx_ach_game ON achievements(game_id);
        CREATE TABLE milestones (
            month INTEGER,
            day INTEGER,
            year INTEGER,
            title_en TEXT,
            title_pt TEXT,
            body_en TEXT,
            body_pt TEXT,
            linked_game_id TEXT
        );
    """)

    # Index helpers
    by_id: dict[str, dict] = {g["id"]: g for g in games}
    series_buckets: dict[str, list[dict]] = defaultdict(list)
    genre_buckets: dict[str, list[dict]] = defaultdict(list)
    dev_buckets: dict[str, list[dict]] = defaultdict(list)
    plat_gems: dict[str, list[dict]] = defaultdict(list)

    for g in games:
        nt = g["_tnorm"]
        series = detect_franchise(nt)
        c2p = 1 if is_2p_couch(g, nt) else 0
        gem = 1 if is_gem_pick(g, nt) else 0
        g["_series"] = series
        g["_2p"] = c2p
        g["_gem"] = gem
        if series:
            series_buckets[series].append(g)
        genre = (g.get("genre") or "").strip().lower()
        if genre:
            genre_buckets[genre].append(g)
        dev = (g.get("dev") or "").strip().lower()
        if dev:
            dev_buckets[dev].append(g)
        if gem:
            plat_gems[g["platform"]].append(g)

        yr = int(g["year"]) if (g.get("year") or "").isdigit() else 0
        cur.execute(
            "INSERT INTO games VALUES (?,?,?,?,?,?,?,?,?,?,?)",
            (g["id"], g["platform"], g["title"], yr, g.get("dev", ""),
             g.get("genre", ""), g.get("players", ""), int(g.get("available") == "1"),
             series, c2p, gem),
        )

    # Sort each series bucket: available first, then year asc, then title
    def game_rank_key(g: dict):
        yr = int(g["year"]) if (g.get("year") or "").isdigit() else 2099
        return (0 if g.get("available") == "1" else 1, 0 if g["_gem"] else 1, yr, g["title"].lower())

    for sname, bucket in series_buckets.items():
        bucket.sort(key=game_rank_key)
    for k in genre_buckets:
        genre_buckets[k].sort(key=game_rank_key)
    for k in dev_buckets:
        dev_buckets[k].sort(key=game_rank_key)
    for k in plat_gems:
        plat_gems[k].sort(key=game_rank_key)

    # Pre-resolve pattern -> best matching games (prefer curated/available)
    pattern_cache: dict[str, list[dict]] = {}

    def find_games_for_pattern(pat: str, limit: int = 4) -> list[dict]:
        if pat in pattern_cache:
            return pattern_cache[pat][:limit]
        hits = [g for g in games if pat in g["_tnorm"]]
        # Prefer curated / available / exact-ish title length
        hits.sort(key=lambda g: (
            0 if g.get("available") == "1" else 1,
            0 if g.get("story_en") else 1,
            0 if g["_gem"] else 1,
            len(g["title"]),
        ))
        # Deduplicate near-identical titles across ports unless different game
        dedup = []
        seen_t = set()
        for h in hits:
            tn = h["_tnorm"]
            if tn in seen_t:
                continue
            seen_t.add(tn)
            dedup.append(h)
        pattern_cache[pat] = dedup
        return dedup[:limit]

    edges_map: dict[str, list[tuple[str, int, int, str, str, str]]] = defaultdict(list)

    def add_edge(src: str, dst: str, etype: int, score: int, ren: str, rpt: str, source: str):
        if src == dst or dst not in by_id:
            return
        cur_list = edges_map[src]
        for i, e in enumerate(cur_list):
            if e[0] == dst:
                # Keep higher priority / series wins over fallback
                if score > e[2]:
                    cur_list[i] = (dst, etype, score, ren, rpt, source)
                return
        cur_list.append((dst, etype, score, ren, rpt, source))

    # A. Existing curated `related` column from catalog.tsv
    for g in games:
        rel_raw = (g.get("related") or "").strip()
        if rel_raw:
            for rid in rel_raw.split("|"):
                rid = rid.strip()
                if rid and rid in by_id and rid != g["id"]:
                    tgt = by_id[rid]
                    same_s = g["_series"] and g["_series"] == tgt["_series"]
                    if same_s:
                        add_edge(g["id"], rid, 1, 99,
                                 f"Same series: {g['_series']}",
                                 f"Mesma série: {g['_series']}", "Curator Catalog")
                    else:
                        add_edge(g["id"], rid, 2, 96,
                                 "Curated classic recommendation — kindred design & era",
                                 "Recomendação curada — design e era em sintonia", "Curator Catalog")

    # B. Franchise / Series Graph (up to 6 best entries per game in same series)
    for sname, bucket in series_buckets.items():
        if len(bucket) < 2:
            continue
        # Pick up to 8 representative entries (different titles) so even big series like Mario/Sonic link cleanly
        reps = []
        seen_nt = set()
        for item in bucket:
            if item["_tnorm"] not in seen_nt:
                seen_nt.add(item["_tnorm"])
                reps.append(item)
        for g in bucket:
            added = 0
            for tgt in reps:
                if tgt["id"] == g["id"]:
                    continue
                if tgt["_tnorm"] == g["_tnorm"] and tgt["platform"] == g["platform"]:
                    continue
                yr_s = f" ({tgt['year']})" if (tgt.get("year") or "").isdigit() else ""
                plat_s = tgt["platform"].upper()
                add_edge(
                    g["id"], tgt["id"], 1, 95 - added,
                    f"Series: {sname} · {plat_s}{yr_s}",
                    f"Série: {sname} · {plat_s}{yr_s}",
                    "Franchise Graph",
                )
                added += 1
                if added >= 5:
                    break

    # C. Internet-Verified Cross-Franchise "If You Play X, You'll Like Y"
    for src_pats, dst_pats, score, ren, rpt, source in CROSS_RECS:
        src_games = [g for g in games if match_any(g["_tnorm"], src_pats)]
        if not src_games:
            continue
        dst_candidates = []
        for dp in dst_pats:
            dst_candidates.extend(find_games_for_pattern(dp, limit=1))
        for sg in src_games:
            added = 0
            for dg in dst_candidates:
                if dg["id"] == sg["id"]:
                    continue
                if sg["_series"] and sg["_series"] == dg["_series"]:
                    continue  # Already covered as Series edge!
                add_edge(sg["id"], dg["id"], 2, score - added, ren, rpt, source)
                added += 1
                if added >= 5:
                    break

    # D. Studio + Genre + Platform-Gem smart fallback so EVERY game has "If you like this, try..."
    for g in games:
        existing_recs = [e for e in edges_map[g["id"]] if e[1] == 2]
        if len(existing_recs) >= 3:
            continue
        dev = (g.get("dev") or "").strip().lower()
        genre = (g.get("genre") or "").strip().lower()
        # 1) Same studio
        if dev and dev in dev_buckets:
            for tgt in dev_buckets[dev]:
                if tgt["id"] == g["id"] or (g["_series"] and g["_series"] == tgt["_series"]):
                    continue
                add_edge(g["id"], tgt["id"], 2, 82,
                         f"Same studio ({g['dev']}) — shared craft & sensibility",
                         f"Mesmo estúdio ({g['dev']}) — mesmo cuidado e estilo",
                         "Studio Lineage")
                if len([e for e in edges_map[g["id"]] if e[1] == 2]) >= 4:
                    break
        # 2) Same genre (curated gems first)
        if genre and genre in genre_buckets and len([e for e in edges_map[g["id"]] if e[1] == 2]) < 4:
            for tgt in genre_buckets[genre]:
                if tgt["id"] == g["id"] or (g["_series"] and g["_series"] == tgt["_series"]):
                    continue
                add_edge(g["id"], tgt["id"], 2, 74,
                         f"If you enjoy {g['genre']} — standout classic to try next",
                         f"Para fãs de {g['genre']} — clássico imperdível para experimentar",
                         "Genre Match")
                if len([e for e in edges_map[g["id"]] if e[1] == 2]) >= 4:
                    break
        # 3) Platform classics fallback (deterministic hash offset so every game gets varied gems)
        if len([e for e in edges_map[g["id"]] if e[1] == 2]) < 3:
            pool = plat_gems.get(g["platform"]) or plat_gems.get("snes", [])
            if pool:
                start = fnv1a_32(g["id"]) % len(pool)
                for k in range(min(6, len(pool))):
                    tgt = pool[(start + k) % len(pool)]
                    if tgt["id"] == g["id"] or (g["_series"] and g["_series"] == tgt["_series"]):
                        continue
                    add_edge(g["id"], tgt["id"], 2, 62,
                             f"Essential {g['platform'].upper()} classic in your library",
                             f"Clássico essencial de {g['platform'].upper()} na sua biblioteca",
                             "Platform Essentials")
                    if len([e for e in edges_map[g["id"]] if e[1] == 2]) >= 3:
                        break

    # Cap edges per game: up to 5 SERIES + up to 5 IF_YOU_LIKE = max 10 edges/game
    total_edges = 0
    for gid, elist in edges_map.items():
        series_e = sorted([e for e in elist if e[1] == 1], key=lambda x: -x[2])[:5]
        rec_e = sorted([e for e in elist if e[1] == 2], key=lambda x: -x[2])[:5]
        final_e = series_e + rec_e
        edges_map[gid] = final_e
        for dst, etype, score, ren, rpt, source in final_e:
            cur.execute(
                "INSERT OR REPLACE INTO edges VALUES (?,?,?,?,?,?,?)",
                (gid, dst, etype, score, ren, rpt, source),
            )
            total_edges += 1

    # E. Guides (Pocket Move Lists, Cheats & Secret Codes)
    guides_map: dict[str, list[tuple[str, str, str, str]]] = defaultdict(list)
    total_guides = 0
    for pats, entries in GUIDES_DATA:
        for g in games:
            if match_any(g["_tnorm"], pats) and not guides_map[g["id"]]:
                for idx, (ten, tpt, ben, bpt) in enumerate(entries):
                    guides_map[g["id"]].append((ten, tpt, ben, bpt))
                    cur.execute("INSERT INTO guides VALUES (?,?,?,?,?,?)",
                                (g["id"], idx, ten, tpt, ben, bpt))
                    total_guides += 1

    # F. RetroAchievements / Curator Challenges
    ra_unlocks = ra_unlocks or {}
    extra_ra_sets = extra_ra_sets or {}
    achs_map: dict[str, list[tuple[int, str, str, str, str, int, int, int]]] = defaultdict(list)
    total_achs = 0
    for pats, items in ACHIEVEMENTS_DATA:
        for g in games:
            if match_any(g["_tnorm"], pats) and not achs_map[g["id"]]:
                for ra_id, pts, ten, tpt, den, dpt in items:
                    unl = 1 if ra_unlocks.get(ra_id) else 0
                    achs_map[g["id"]].append((ra_id, ten, tpt, den, dpt, pts, unl, 2))
                    cur.execute("INSERT INTO achievements VALUES (?,?,?,?,?,?,?,?,?)",
                                (g["id"], ra_id, ten, tpt, den, dpt, pts, unl, 2))
                    total_achs += 1

    # Merge any live-synced RetroAchievements sets (real RA API data!)
    for gid, ra_list in extra_ra_sets.items():
        if gid not in by_id:
            continue
        achs_map[gid] = []
        cur.execute("DELETE FROM achievements WHERE game_id=?", (gid,))
        for item in ra_list[:12]:
            ra_id = int(item.get("id", 0))
            pts = int(item.get("points", 5))
            ten = item.get("title", "")[:72]
            den = item.get("description", "")[:160]
            unl = 1 if item.get("unlocked") else 0
            achs_map[gid].append((ra_id, ten, ten, den, den, pts, unl, 1))
            cur.execute("INSERT INTO achievements VALUES (?,?,?,?,?,?,?,?,?)",
                        (gid, ra_id, ten, ten, den, den, pts, unl, 1))
            total_achs += 1

    # Load Multi-Source Harvest + Small-LLM Standardized dossiers (X-to-Y relations + unlimited stories!)
    harvest_data: dict[str, dict] = {}
    std_data: dict[str, dict] = {}
    hp = BASE_DIR / "curator-data" / "multi_source_harvest.json"
    sp = BASE_DIR / "curator-data" / "standardized_games.json"
    if hp.exists():
        try: harvest_data = json.loads(hp.read_text("utf-8"))
        except Exception: pass
    if sp.exists():
        try: std_data = json.loads(sp.read_text("utf-8"))
        except Exception: pass
    # Also load per-game standardized JSON files (`curator-data/games/<game_id>.json`) — overrides older cache!
    games_json_dir = BASE_DIR / "curator-data" / "games"
    if games_json_dir.is_dir():
        for jp in sorted(games_json_dir.glob("*.json")):
            try:
                m = json.loads(jp.read_text("utf-8"))
                gid = m.get("id") or jp.stem
                if isinstance(m, dict):
                    std_data[gid] = m
            except Exception:
                continue

    # Merge LLM-standardized X-to-Y relations right into the graph!
    for gid, meta in std_data.items():
        if gid not in by_id or not isinstance(meta, dict):
            continue
        for ed in meta.get("x_to_y") or []:
            if not isinstance(ed, dict):
                continue
            tgt_name = str(ed.get("game") or "").strip()
            if not tgt_name:
                continue
            hits = find_games_for_pattern(norm_title(tgt_name), 1)
            if hits:
                etype = 1 if str(ed.get("type", "")).lower() == "series" else 2
                add_edge(gid, hits[0]["id"], etype, 97,
                         str(ed.get("reason_en") or "Recommended classic"),
                         str(ed.get("reason_pt") or ed.get("reason_en") or "Clássico recomendado"),
                         f"LLM ({meta.get('llm_model', 'local')})")

    # Load agent-editable sidecar `curator-data/custom_games.json` for custom series, edges, guides & achievements!
    custom_path = BASE_DIR / "curator-data" / "custom_games.json"
    custom_entries: dict[str, dict] = {}
    if custom_path.exists():
        try:
            custom_entries = (json.loads(custom_path.read_text("utf-8")).get("games") or {})
        except Exception as e:
            print(f"[warn] Could not read custom_games.json: {e}", file=sys.stderr)

    # Match custom sidecar keys to canonical game IDs
    custom_by_gid: dict[str, dict] = {}
    for k, meta in custom_entries.items():
        if not isinstance(meta, dict):
            continue
        if k in by_id:
            custom_by_gid[k] = meta
        else:
            kn = norm_title(k)
            for g in games:
                if g["_tnorm"] == kn:
                    custom_by_gid[g["id"]] = meta
                    break

    # Apply custom series overrides + custom edges
    for gid, meta in custom_by_gid.items():
        if meta.get("series"):
            by_id[gid]["_series"] = str(meta["series"])
            cur.execute("UPDATE games SET series_name=? WHERE id=?", (by_id[gid]["_series"], gid))
        for ed in meta.get("if_you_like") or []:
            tgt_key = ed.get("game") or ed.get("id") or ""
            tgt = by_id.get(tgt_key) or (find_games_for_pattern(norm_title(tgt_key), 1) or [None])[0]
            if tgt:
                etype = 1 if ed.get("type") == "series" else 2
                add_edge(gid, tgt["id"], etype, int(ed.get("score", 98)),
                         ed.get("reason_en", "Curated recommendation"),
                         ed.get("reason_pt", ed.get("reason_en", "Recomendação curada")),
                         ed.get("source", "Agent Sidecar"))
        for idx_g, gu in enumerate(meta.get("guides") or []):
            guides_map[gid].append((gu.get("title_en", "Tips"), gu.get("title_pt", gu.get("title_en", "Dicas")),
                                    gu.get("body_en", ""), gu.get("body_pt", gu.get("body_en", ""))))
            cur.execute("INSERT INTO guides VALUES (?,?,?,?,?,?)",
                        (gid, idx_g, gu.get("title_en", "Tips"), gu.get("title_pt", gu.get("title_en", "Dicas")),
                         gu.get("body_en", ""), gu.get("body_pt", gu.get("body_en", ""))))
        for ac in meta.get("achievements") or []:
            ra_id = int(ac.get("ra_id", 9000))
            pts = int(ac.get("points", 10))
            achs_map[gid].append((ra_id, ac.get("title_en", ""), ac.get("title_pt", ac.get("title_en", "")),
                                  ac.get("desc_en", ""), ac.get("desc_pt", ac.get("desc_en", "")), pts, 0, 2))
            cur.execute("INSERT INTO achievements VALUES (?,?,?,?,?,?,?,?,?)",
                        (gid, ra_id, ac.get("title_en", ""), ac.get("title_pt", ac.get("title_en", "")),
                         ac.get("desc_en", ""), ac.get("desc_pt", ac.get("desc_en", "")), pts, 0, 2))

    # G. "On This Day in Gaming" Milestones
    milestones_resolved = []
    for mo, dy, yr, ten, tpt, ben, bpt, pat in MILESTONES_DATA:
        hits = find_games_for_pattern(pat, limit=1)
        lgid = hits[0]["id"] if hits else ""
        milestones_resolved.append((mo, dy, yr, ten, tpt, ben, bpt, lgid))
        cur.execute("INSERT INTO milestones VALUES (?,?,?,?,?,?,?,?)",
                    (mo, dy, yr, ten, tpt, ben, bpt, lgid))

    con.commit()
    con.close()

    # -----------------------------------------------------------------------
    # Compile SQLite -> Ultra-Fast Zero-Dependency Binary CDB1 (`curator_extra.cdb`)
    # -----------------------------------------------------------------------
    str_pool = bytearray(b"\x00")
    str_offsets: dict[str, int] = {"": 0}

    def intern(s: str) -> int:
        if not s:
            return 0
        if s in str_offsets:
            return str_offsets[s]
        off = len(str_pool)
        str_offsets[s] = off
        str_pool.extend(s.encode("utf-8"))
        str_pool.append(0)
        return off

    # Load Gallery Manifest, Verified Opinions, and 24 Bilingual Museum Exhibitions
    gallery_manifest: dict[str, dict] = {}
    gm_path = BASE_DIR / "curator-data" / "gallery_manifest.json"
    if gm_path.is_file():
        try: gallery_manifest = json.loads(gm_path.read_text("utf-8"))
        except Exception: pass

    verified_opinions: dict[str, list] = {}
    vo_path = BASE_DIR / "curator-data" / "verified_opinions.json"
    if vo_path.is_file():
        try: verified_opinions = json.loads(vo_path.read_text("utf-8"))
        except Exception: pass

    exhibitions_raw: list[dict] = []
    ex_path = BASE_DIR / "curator-data" / "museum_exhibitions.json"
    if ex_path.is_file():
        try: exhibitions_raw = json.loads(ex_path.read_text("utf-8"))
        except Exception: pass

    def _strip_wiki_boilerplate(text: str) -> str:
        # Remove parenthetical Japanese/CJK romanization clutter at start of Wikipedia leads
        t = re.sub(r"\s*\([^)]*[\u3040-\u30ff\u4e00-\u9fff\uac00-\ud7af][^)]*\)", "", text or "")
        t = re.sub(r"\s{2,}", " ", t).strip()
        return t

    # Sort games by (fnv1a_32(id), id) for O(log N) binary search in C!
    sorted_games = sorted(games, key=lambda g: (fnv1a_32(g["id"]), g["id"]))

    game_records = []
    edge_records = []
    guide_records = []
    ach_records = []
    gallery_records = []
    opinion_records = []

    for g in sorted_games:
        gid = g["id"]
        h = fnv1a_32(gid)
        id_off = intern(gid)
        ser_off = intern(g["_series"])

        e_start = len(edge_records)
        for dst, etype, score, ren, rpt, _src in edges_map.get(gid, []):
            edge_records.append((intern(dst), intern(ren), intern(rpt), etype, score, 0))
        e_cnt = len(edge_records) - e_start

        gu_start = len(guide_records)
        for ten, tpt, ben, bpt in guides_map.get(gid, []):
            guide_records.append((intern(ten), intern(tpt), intern(ben), intern(bpt)))
        gu_cnt = len(guide_records) - gu_start

        ac_start = len(ach_records)
        has_ra = 0
        for ra_id, ten, tpt, den, dpt, pts, unl, stype in achs_map.get(gid, []):
            if stype == 1:
                has_ra = 1
            ach_records.append((ra_id, intern(ten), intern(tpt), intern(den), intern(dpt), pts, unl, stype))
        ac_cnt = len(ach_records) - ac_start

        # Gallery items (strictly distinct, platform-verified, zero cover duplicates!)
        gal_start = len(gallery_records)
        gm_entry = gallery_manifest.get(gid)
        if gm_entry and gm_entry.get("items"):
            for it in gm_entry["items"][:6]:
                gallery_records.append((
                    intern(it.get("sd_path", "")),
                    intern(it.get("caption_en", "")),
                    intern(it.get("caption_pt", "")),
                    intern(it.get("source", "")),
                    int(it.get("kind", 1)),
                    0,
                    0,
                ))
        gal_cnt = len(gallery_records) - gal_start

        # Attributed Opinions & Scores (Critic vs Player separated, edition-tagged!)
        op_start = len(opinion_records)
        sm = std_data.get(gid, {})
        if gid in verified_opinions:
            for op in verified_opinions[gid]:
                opinion_records.append((
                    int(op.get("kind", 3)), 0, int(op.get("year", 0)),
                    intern(op.get("source", "")),
                    intern(op.get("score", "")),
                    intern(op.get("edition", "")),
                    intern(op.get("en", "")),
                    intern(op.get("pt", op.get("en", ""))),
                ))
        else:
            # Synthesize honest non-numeric editorial perspectives from Gemini 3 Flash JSON (never fake scores!)
            rec_en = str(sm.get("reception_en") or g.get("reception_en") or "").strip()
            rec_pt = str(sm.get("reception_pt") or g.get("reception_pt") or "").strip()
            pl_en  = str(sm.get("player_en") or g.get("player_en") or "").strip()
            pl_pt  = str(sm.get("player_pt") or g.get("player_pt") or "").strip()
            src_lbl = str(sm.get("sources") or g.get("sources") or "Curator Editorial").strip()
            ed_lbl = f"{g.get('platform', '').upper()} ({g.get('year', '')})" if g.get("year") else g.get("platform", "").upper()
            yr_i = int(g["year"]) if str(g.get("year", "")).isdigit() else 0
            if rec_en or rec_pt:
                opinion_records.append((
                    3, 0, yr_i,
                    intern(src_lbl.split("·")[0].strip() or "Curator Editorial"),
                    0, intern(ed_lbl),
                    intern(rec_en or rec_pt), intern(rec_pt or rec_en),
                ))
            if pl_en or pl_pt:
                opinion_records.append((
                    5, 0, 2024,
                    intern("Player & Community Perspectives"),
                    0, intern(ed_lbl),
                    intern(pl_en or pl_pt), intern(pl_pt or pl_en),
                ))
        op_cnt = len(opinion_records) - op_start

        flags = (1 if g["_2p"] else 0) | (2 if g["_gem"] else 0) | (4 if has_ra else 0) | (8 if gal_cnt > 0 else 0)

        # Structured Editorial Story (NO raw Wikipedia Kanji boilerplate, NO 560-byte cap!)
        ls_en, ls_pt = LONG_STORIES.get(gid, ("", ""))
        if not ls_en and gid in custom_by_gid and custom_by_gid[gid].get("long_story_en"):
            ls_en = str(custom_by_gid[gid]["long_story_en"])
        if not ls_pt and gid in custom_by_gid and custom_by_gid[gid].get("long_story_pt"):
            ls_pt = str(custom_by_gid[gid]["long_story_pt"])

        # Prefer clean Gemini 3 Flash structured sections from curator-data/games/<gid>.json!
        if not ls_en and sm:
            st_en = str(sm.get("story_en") or sm.get("dev_facts_en") or "").strip()
            hk_en = str(sm.get("hook_en") or "").strip()
            tr_en = str(sm.get("trivia_en") or sm.get("fun_facts_en") or "").strip()
            parts_en = []
            if hk_en: parts_en.append(f"WHY IT MATTERS||{hk_en}")
            if st_en: parts_en.append(f"HOW IT WAS MADE & PLAYS||{st_en}")
            if tr_en: parts_en.append(f"DID YOU KNOW?||{tr_en}")
            if parts_en:
                ls_en = "||".join(parts_en)

        if not ls_pt and sm:
            st_pt = str(sm.get("story_pt") or sm.get("dev_facts_pt") or "").strip()
            hk_pt = str(sm.get("hook_pt") or "").strip()
            tr_pt = str(sm.get("trivia_pt") or sm.get("fun_facts_pt") or "").strip()
            parts_pt = []
            if hk_pt: parts_pt.append(f"POR QUE CONHECER||{hk_pt}")
            if st_pt: parts_pt.append(f"COMO NASCEU E SE JOGA||{st_pt}")
            if tr_pt: parts_pt.append(f"CURIOSIDADES||{tr_pt}")
            if parts_pt:
                ls_pt = "||".join(parts_pt)

        # Fallback only if no Gemini story exists — stripped of Wikipedia kanji boilerplate!
        if not ls_en and gid in harvest_data and harvest_data[gid].get("extract_en"):
            ls_en = _strip_wiki_boilerplate(str(harvest_data[gid]["extract_en"]))[:1800]
        if not ls_pt and gid in harvest_data and harvest_data[gid].get("extract_pt"):
            ls_pt = _strip_wiki_boilerplate(str(harvest_data[gid]["extract_pt"]))[:1800]

        game_records.append((
            h, id_off, ser_off,
            e_start, e_cnt, gu_cnt, gu_start,
            ac_start, ac_cnt, flags,
            intern(ls_en), intern(ls_pt),
            gal_start, gal_cnt, op_cnt, op_start,
        ))

    milestone_records = []
    for mo, dy, yr, ten, tpt, ben, bpt, lgid in milestones_resolved:
        milestone_records.append((mo, dy, yr, intern(ten), intern(tpt), intern(ben), intern(bpt), intern(lgid)))

    # 24 Visual Museum Exhibitions with resolved canonical game IDs
    exhibit_records = []
    exhibit_game_records = []
    for ex in exhibitions_raw:
        eg_start = len(exhibit_game_records)
        seen_eg: set[str] = set()
        for pat in ex.get("games", []):
            hits = find_games_for_pattern(pat, limit=2)
            for hg in hits:
                if hg["id"] not in seen_eg:
                    seen_eg.add(hg["id"])
                    exhibit_game_records.append(intern(hg["id"]))
                    break
        eg_cnt = len(exhibit_game_records) - eg_start
        ex_flags = (1 if ex.get("body_pt") else 0) | (2 if ex.get("brazil_track") else 0)
        exhibit_records.append((
            intern(ex.get("id", "")),
            intern(ex.get("cat_en", "")),
            intern(ex.get("cat_pt", "")),
            intern(ex.get("era", "")),
            intern(ex.get("title_en", "")),
            intern(ex.get("title_pt", "")),
            intern(ex.get("hook_en", "")),
            intern(ex.get("hook_pt", "")),
            intern(ex.get("body_en", "")),
            intern(ex.get("body_pt", "")),
            intern(ex.get("sources", "")),
            intern(",".join(ex.get("related", []))),
            eg_start, eg_cnt, ex_flags,
        ))

    # Legacy CDB2 binary layout offsets (superseded by CDB3 in curator-os/curator_cdb3.h)
    HEADER_FMT   = "<4s21I"           # 4 + 84 = 88 bytes
    GAME_FMT     = "<IIIIHHIIHHIIIHHI" # 52 bytes
    EDGE_FMT     = "<IIIBBH"          # 16 bytes
    GUIDE_FMT    = "<IIII"            # 16 bytes
    ACH_FMT      = "<IIIIIHBB"        # 24 bytes
    MILE_FMT     = "<BBHIIIII"        # 24 bytes
    GALLERY_FMT  = "<IIIIBBH"         # 20 bytes
    OPINION_FMT  = "<BBHIIIII"        # 24 bytes
    EXHIBIT_FMT  = "<13IHH"           # 56 bytes
    EXGAME_FMT   = "<I"               # 4 bytes

    header_sz    = struct.calcsize(HEADER_FMT)
    games_off    = header_sz
    edges_off    = games_off + len(game_records) * struct.calcsize(GAME_FMT)
    guides_off   = edges_off + len(edge_records) * struct.calcsize(EDGE_FMT)
    achs_off     = guides_off + len(guide_records) * struct.calcsize(GUIDE_FMT)
    miles_off    = achs_off + len(ach_records) * struct.calcsize(ACH_FMT)
    gals_off     = miles_off + len(milestone_records) * struct.calcsize(MILE_FMT)
    ops_off      = gals_off + len(gallery_records) * struct.calcsize(GALLERY_FMT)
    exs_off      = ops_off + len(opinion_records) * struct.calcsize(OPINION_FMT)
    exgames_off  = exs_off + len(exhibit_records) * struct.calcsize(EXHIBIT_FMT)
    strs_off     = exgames_off + len(exhibit_game_records) * struct.calcsize(EXGAME_FMT)

    with cdb_path.open("wb") as f:
        f.write(struct.pack(
            HEADER_FMT,
            b"CDB2", 2,
            len(game_records), games_off,
            len(edge_records), edges_off,
            len(guide_records), guides_off,
            len(ach_records), achs_off,
            len(milestone_records), miles_off,
            len(gallery_records), gals_off,
            len(opinion_records), ops_off,
            len(exhibit_records), exs_off,
            len(exhibit_game_records), exgames_off,
            strs_off, len(str_pool),
        ))
        for rec in game_records:
            f.write(struct.pack(GAME_FMT, *rec))
        for rec in edge_records:
            f.write(struct.pack(EDGE_FMT, *rec))
        for rec in guide_records:
            f.write(struct.pack(GUIDE_FMT, *rec))
        for rec in ach_records:
            f.write(struct.pack(ACH_FMT, *rec))
        for rec in milestone_records:
            f.write(struct.pack(MILE_FMT, *rec))
        for rec in gallery_records:
            f.write(struct.pack(GALLERY_FMT, *rec))
        for rec in opinion_records:
            f.write(struct.pack(OPINION_FMT, *rec))
        for rec in exhibit_records:
            f.write(struct.pack(EXHIBIT_FMT, *rec))
        for gid_off in exhibit_game_records:
            f.write(struct.pack(EXGAME_FMT, gid_off))
        f.write(str_pool)

    stats = {
        "games": len(game_records),
        "franchises": sum(1 for v in series_buckets.values() if len(v) >= 2),
        "games_in_franchise": sum(len(v) for v in series_buckets.values() if len(v) >= 2),
        "edges": len(edge_records),
        "series_edges": sum(1 for e in edge_records if e[3] == 1),
        "rec_edges": sum(1 for e in edge_records if e[3] == 2),
        "guides_games": len(guides_map),
        "guides_entries": len(guide_records),
        "ach_games": len(achs_map),
        "ach_entries": len(ach_records),
        "milestones": len(milestone_records),
        "gallery_games": sum(1 for r in game_records if r[13] > 0),
        "gallery_images": len(gallery_records),
        "opinion_entries": len(opinion_records),
        "exhibitions": len(exhibit_records),
        "exhibit_game_links": len(exhibit_game_records),
        "couch_2p_games": sum(1 for g in games if g["_2p"]),
        "gem_picks": sum(1 for g in games if g["_gem"]),
        "sqlite_kb": round(sqlite_path.stat().st_size / 1024, 1),
        "cdb_kb": round(cdb_path.stat().st_size / 1024, 1),
    }
    return sqlite_path, cdb_path, stats


def main():
    ap = argparse.ArgumentParser(description="Build Curator OS SQLite graph + binary CDB1 index")
    ap.add_argument("--catalog", type=Path, default=DEFAULT_CATALOG)
    ap.add_argument("--out", type=Path, default=DEFAULT_OUT_DIR)
    ap.add_argument("--sync-sd", action="store_true", help="Also copy curator_extra.cdb to /Volumes/R36HD/frogui/curator/")
    args = ap.parse_args()

    # Load optional live RetroAchievements sync cache if present
    ra_cache_file = BASE_DIR / "cache" / "ra_synced.json"
    ra_unlocks, extra_ra_sets = {}, {}
    if ra_cache_file.exists():
        try:
            data = json.loads(ra_cache_file.read_text("utf-8"))
            ra_unlocks = {int(k): bool(v) for k, v in data.get("unlocks", {}).items()}
            extra_ra_sets = data.get("sets", {})
        except Exception as e:
            print(f"[warn] Could not read RA cache: {e}", file=sys.stderr)

    sqlite_path, cdb_path, stats = build_sqlite_and_cdb(
        args.catalog, args.out, ra_unlocks=ra_unlocks, extra_ra_sets=extra_ra_sets
    )
    print(f"Built {sqlite_path.name} ({stats['sqlite_kb']} KB) + {cdb_path.name} ({stats['cdb_kb']} KB)")
    print(json.dumps(stats, indent=2))

    if args.sync_sd and SD_CURATOR_DIR.exists():
        import shutil
        dst = SD_CURATOR_DIR / "curator_extra.cdb"
        shutil.copy2(cdb_path, dst)
        print(f"Synced binary DB to SD: {dst} ({dst.stat().st_size/1024:.1f} KB)")


if __name__ == "__main__":
    main()
