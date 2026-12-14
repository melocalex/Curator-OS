"""
Deterministic Tier Planner for Curator OS Hybrid Enrichment (Anthropic Batch + X API v2).

Splits the catalog cleanly into 3 transparent, inspectable tiers:
  - Tier 1 (`top_1000_sonnet`): Top 1,000 classics, franchises & rich-source titles
      -> Claude Sonnet 5.5 (Batch 50% off + Prompt Caching) + X dual PT/EN search
  - Tier 2 (`tier2_x_haiku`): Next notable / hidden-gem titles with verified encyclopedia articles
      -> Claude Haiku 5.5 (Batch 50% off + Prompt Caching) + X combined PT+EN search
  - Tier 3 (`tier3_haiku_only`): Obscure / annual sports / utility / low-source entries
      -> Claude Haiku 5.5 (Batch 50% off + Prompt Caching), skip X ($0)
"""
from __future__ import annotations

import argparse
import csv
import json
import re
from collections import Counter, defaultdict
from pathlib import Path
from typing import Any

ICONIC_FRANCHISE_RE = re.compile(
    r"(?i)\b("
    r"mario|luigi|yoshi|wario|zelda|metroid|castlevania|mega\s*man|rockman|sonic|knuckles|"
    r"pok[eé]mon|final fantasy|dragon quest|dragon warrior|chrono|street fighter|mortal kombat|"
    r"contra|probotector|gradius|nemesis|donkey kong|kirby|earthbound|mother\s*[123]|"
    r"fire emblem|shining force|shining in the|phantasy star|streets of rage|bare knuckle|"
    r"shinobi|golden axe|gunstar|ristar|alex kidd|wonder boy|monster world|metal slug|"
    r"king of fighters|fatal fury|samurai shodown|bomberman|punch-?out|ninja gaiden|"
    r"double dragon|battletoads|sunset riders|teenage mutant ninja|tmnt|top gear|f-zero|"
    r"star fox|starfox|advance wars|golden sun|breath of fire|lufia|terranigma|"
    r"secret of mana|seiken densetsu|trials of mana|illusion of gaia|soul blazer|"
    r"ogre battle|tactics ogre|harvest moon|pocky\s*&\s*rocky|snatcher|alien soldier|"
    r"comix zone|ecco|toejam|earthworm jim|vectorman|kid chameleon|beyond oasis|story of thor|"
    r"landstalker|gargoyle'?s quest|demon'?s crest|shantae|ghosts '?n goblins|ghouls '?n ghosts|"
    r"super ghouls|outrun|out run|after burner|space harrier|hang-?on|fantasy zone|"
    r"international superstar soccer|iss deluxe|winning eleven|nba jam|tecmo super bowl|"
    r"river city ransom|kunio|ducktales|chip '?n dale|aladdin|lion king|castle of illusion|"
    r"world of illusion|quackshot|goof troop|magical quest|tiny toon|batman|spider-man|"
    r"x-men|turtles in time|hyperstone heist|final fight|captain commando|knights of the round|"
    r"king of dragons|cadillacs|wild guns|metal warriors|axelay|r-type|thunder force|"
    r"musha|aleste|truxton|zero wing|gleylancer|elimina|contra hard corps|rocket knight|"
    r"sparkster|dynamite headdy|pulseman|ranger x|chakan|splatterhouse|strider|ghouls|"
    r"kid icarus|balloon fight|excitebike|ice climber|mike tyson|startropics|crystalis|"
    r"faxanadu|blaster master|bionic commando|rygar|little samson|shatterhand|duck hunt|"
    r"metal gear|tales of phantasia|star ocean|live a live|bahamut lagoon|front mission|"
    r"romancing saga|actraiser|pilotwings|simcity|tetris|dr\.\s*mario|puyo puyo|columns|"
    r"ayrton senna|super monaco|monaco gp|enduro racer|alex kidd|castle of illusion|"
    r"panel de pon|tetris attack|kirby'?s avalanche|magical drop|bust-a-move|puzzle bobble|"
    r"metal gear solid|resident evil|silent hill|crash bandicoot|spyro|gran turismo|"
    r"castlevania|boktai|drill dozer|rhythm tengoku|mother 3|astro boy|gunstar super|"
    r"minish cap|aria of sorrow|harmony of dissonance|circle of the moon|zero mission|"
    r"fusion|mario & luigi|mario kart|mario tennis|mario golf|pokemon|digimon|yu-gi-oh|"
    r"doom|wolfenstein|duke nukem|quake|prince of persia|flashback|another world|out of this world|"
    r"lemmings|worms|syndicate|theme park|populous|mega lo mania|desert strike|jungle strike|"
    r"urban strike|road rash|rock n'? roll racing|lost vikings|blackthorne|turrican|"
    r"shadowrun|uncharted waters|aerobiz|nobunaga|romance of the three kingdoms|ys\b|faselei|"
    r"snk vs|match of the millennium|card fighters|svc|biomotor|sonic pocket|metal slug|"
    r"guardian legend|kenseiden|psycho fox|zillion|golvellius|master of darkness|miracle warriors|"
    r"bubble bobble|rainbow islands|parasol stars|new zealand story|snow bros|pang|buster bros|"
    r"pac-?man|galaga|dig dug|xevious|rally-x|mappy|pole position|arkanoid|space invaders|"
    r"frogger|q\*bert|donkey kong|mario bros|adventure island|bonk|pc kid|joe & mac|caveman ninja|"
    r"zombies ate my neighbors|ghoul patrol|sunset riders|wild guns|pocky|knights of the round|"
    r"killer instinct|primal rage|clayfighter|eternal champions|virtua fighter|virtua racing|"
    r"star wars|super star wars|indiana jones|jurassic park|robocop|terminator|alien 3|aliens|"
    r"predator|simpsons|power rangers|sailor moon|dragon ball|saint seiya|yu yu hakusho|"
    r"captain tsubasa|ranma|lupin|akira|evangelion|gundam|super robot|medabots|megaman"
    r")\b"
)

LOW_PRIORITY_RE = re.compile(
    r"(?i)\b(mahjong|pachinko|pachislot|shogi|hanafuda|igo|action replay|gameshark|pro action|"
    r"game genie|test cart|bios|demo|sample|prototype|barbie|mary-?kate|olsen|dora the|"
    r"bratz|cabela|jeopardy|wheel of fortune|family feud|solitaire|chessmaster|poker|"
    r"casino|bingo|crossword|scrabble|monopoly|clue|risk|battleship|yahtzee|trivial pursuit|"
    r"madden|ncaa|pga tour|tony la russa|john madden|bill walsh|troy aikman|emmitt smith|"
    r"frank thomas|ken griffey|cal ripken|roger clemens|nolan ryan|la russa|hardball|"
    r"nfl quarterback|college slam|nhlpa|nhl\s*9\d|nba live|fifa\s*9\d|fifa soccer|"
    r"weight|math blaster|mario is missing|mario'?s time machine|sesame street|elmo|barney|"
    r"rugrats|blues clues|teletubbies|my little pony|hello kitty|care bears|strawberry shortcake|"
    r"polly pocket|lizzie mcguire|hannah montana|high school musical|that'?s so raven|"
    r"cheetah girls|kim possible|lilo & stitch|finding nemo|cars|shrek|madagascar|ice age|"
    r"over the hedge|shark tale|chicken little|brother bear|open season|flushed away|"
    r"barnyard|happy feet|ratatouille|wall-e|kung fu panda|bolt|tangled|frozen)\b"
)

AMBIGUOUS_SINGLE_OR_MEDIA_RE = re.compile(
    r"(?i)^(aladdin|batman|superman|spider-man|x-men|tarzan|mulan|hercules|pinocchio|dumbo|"
    r"bambi|pocahontas|aladdin|lion king|the lion king|jungle book|the jungle book|"
    r"hook|jaws|alien|aliens|predator|robocop|terminator|rambo|rocky|godzilla|kong|"
    r"dracula|frankenstein|mummy|phantom|shadow|arena|quest|legend|hero|heroes|warrior|"
    r"warriors|knight|knights|dragon|dragons|empire|kingdom|battle|combat|strike|force|"
    r"storm|thunder|lightning|fire|ice|star|stars|space|galaxy|universe|world|earth|"
    r"planet|moon|sun|gold|silver|crystal|ruby|sapphire|emerald|diamond|pearl|"
    r"doom|quake|dune|tron|tetris|columns|chess|golf|tennis|soccer|football|baseball|"
    r"basketball|hockey|boxing|wrestling|racing|rally|drift|turbo|nitro|speed|"
    r"top gear|contra|outrun|strider|shinobi|altered beast|golden axe|after burner|"
    r"mortal kombat|street fighter|double dragon|ninja gaiden|final fight|star wars|"
    r"jurassic park|indiana jones|ghostbusters|simpsons|flintstones|jetsons|garfield|"
    r"snoopy|peanuts|smurfs|asterix|tintin|popeye|felix|mickey|donald|goofy|looney tunes|"
    r"bugs bunny|daffy duck|taz|tweety|tom and jerry|scooby-doo|power rangers|dragon ball|"
    r"sailor moon|saint seiya|yu-gi-oh|digimon|naruto|bleach|one piece|gundam|godzilla)$"
)


def clean_base_title(title: str) -> str:
    s = re.sub(r"\s*\([^)]*\)", "", title or "")
    s = re.sub(r"\s*\[[^\]]*\]", "", s)
    return re.sub(r"\s+", " ", s).strip()


def build_tier_plan(
    data_dir: str | Path = "curator-data",
    out_dir: str | Path = "cache/tier_plan",
    sonnet_count: int = 1000,
    x_tier2_count: int = 1200,
) -> dict[str, Any]:
    ddir = Path(data_dir)
    odir = Path(out_dir)
    odir.mkdir(parents=True, exist_ok=True)

    catalog = list(csv.DictReader((ddir / "catalog.tsv").open(encoding="utf-8"), delimiter="\t"))
    dd = json.loads((ddir / "deep_dossiers.json").read_text("utf-8"))
    msh = json.loads((ddir / "multi_source_harvest.json").read_text("utf-8"))
    ops = json.loads((ddir / "verified_opinions.json").read_text("utf-8"))

    # Count how many platforms share each normalized base title
    title_plats: dict[str, set[str]] = defaultdict(set)
    for r in catalog:
        base = clean_base_title(r["title"]).lower()
        title_plats[base].add(r["platform"])

    scored: list[dict[str, Any]] = []
    for r in catalog:
        gid = r["id"]
        title = r["title"]
        plat = r["platform"]
        base = clean_base_title(title)
        h = msh.get(gid) or {}
        d = dd.get(gid) or {}

        score = 0
        signals: list[str] = []

        if d.get("tier") == "curated":
            score += 120
            signals.append("curated")
        if r.get("has_ptbr") in ("1", "true", "True") or r.get("pt_br") in ("1", "true", "True") or "PT-BR" in title:
            score += 30
            signals.append("pt_br_rom")
        if gid in ops and ops[gid]:
            score += 35
            signals.append("press_scores")
        if ICONIC_FRANCHISE_RE.search(base):
            score += 45
            signals.append("iconic_franchise")

        ex_en = len(h.get("extract_en") or "")
        ex_pt = len(h.get("extract_pt") or "")
        if ex_pt >= 600:
            score += 32
            signals.append("pt_wiki")
        elif ex_pt >= 150:
            score += 18
            signals.append("pt_wiki_short")
        if ex_en >= 1500:
            score += 24
            signals.append("en_wiki_rich")
        elif ex_en >= 400:
            score += 12
            signals.append("en_wiki")
        if h.get("qid"):
            score += 10
        if r.get("year") and str(r["year"]).isdigit():
            score += 5
        if plat in ("snes", "sega", "gba", "nes", "SMS", "ps1"):
            score += 10
        elif plat in ("gb", "gg", "32x", "ngpc"):
            score += 5
        if LOW_PRIORITY_RE.search(base):
            score -= 65
            signals.append("low_priority")

        # Determine X query uniqueness:
        # Unique = only 1 platform in catalog, >= 2 meaningful words, not a movie/generic media title
        words = [w for w in re.findall(r"[A-Za-z0-9]+", base) if len(w) >= 2]
        is_unique_title = (
            len(title_plats[base.lower()]) == 1
            and len(words) >= 2
            and not AMBIGUOUS_SINGLE_OR_MEDIA_RE.match(base.lower())
            and not re.match(r"(?i)^(the|super|disney'?s?)\s+\w+$", base)
        )

        scored.append({
            "id": gid,
            "title": title,
            "base_title": base,
            "platform": plat,
            "year": r.get("year", ""),
            "score": score,
            "wiki_chars": ex_pt + ex_en,
            "signals": signals,
            "is_unique_title": is_unique_title,
            "platform_count": len(title_plats[base.lower()]),
        })

    scored.sort(key=lambda x: (x["score"], x["wiki_chars"], x["id"]), reverse=True)

    # Deduplicate same base_title inside Top 1000? Keep distinct ports if BOTH have high score (e.g. SNES vs Mega Drive Aladdin/MKII),
    # because Version Explorer benefits from both!
    tier1 = scored[:sonnet_count]
    tier2 = scored[sonnet_count : sonnet_count + x_tier2_count]
    tier3 = scored[sonnet_count + x_tier2_count :]

    for idx, item in enumerate(tier1, 1):
        item["rank"] = idx
        item["llm_model"] = "claude-sonnet-5-5"
        item["x_mode"] = "split_pt_en"
    for idx, item in enumerate(tier2, sonnet_count + 1):
        item["rank"] = idx
        item["llm_model"] = "claude-haiku-5-5"
        item["x_mode"] = "combined_pt_en"
    for idx, item in enumerate(tier3, sonnet_count + x_tier2_count + 1):
        item["rank"] = idx
        item["llm_model"] = "claude-haiku-5-5"
        item["x_mode"] = "skip"

    (odir / "top_1000_sonnet.json").write_text(json.dumps(tier1, ensure_ascii=False, indent=2), encoding="utf-8")
    (odir / "tier2_x_haiku.json").write_text(json.dumps(tier2, ensure_ascii=False, indent=2), encoding="utf-8")
    (odir / "tier3_haiku_only.json").write_text(json.dumps(tier3, ensure_ascii=False, indent=2), encoding="utf-8")

    # Cost projections (Batch 50% off + Prompt Caching)
    # Sonnet 5.5 Batch+Cache: ~$0.03125/game (avg) to ~$0.0389/game (rich)
    # Haiku 5.5 Batch+Cache:  ~$0.00156/game (avg) to ~$0.00194/game (rich)
    haiku_n = max(0, len(catalog) - sonnet_count)
    summary = {
        "total_catalog": len(catalog),
        "tier1_sonnet_count": len(tier1),
        "tier2_x_haiku_count": len(tier2),
        "tier3_haiku_only_count": len(tier3),
        "tier1_platforms": dict(Counter(x["platform"] for x in tier1)),
        "tier2_platforms": dict(Counter(x["platform"] for x in tier2)),
        "tier1_unique_titles": sum(1 for x in tier1 if x["is_unique_title"]),
        "tier2_unique_titles": sum(1 for x in tier2 if x["is_unique_title"]),
        "tier1_cutoff_rank_990_to_1005": [
            {"rank": x["rank"], "platform": x["platform"], "title": x["title"], "year": x["year"], "score": x["score"], "signals": x["signals"]}
            for x in scored[max(0, sonnet_count - 10) : sonnet_count + 5]
        ],
        "estimated_anthropic_batch_usd": {
            "sonnet_1000_low_to_high": [round(sonnet_count * 0.03125, 2), round(sonnet_count * 0.0389, 2)],
            "haiku_rest_low_to_high": [round(haiku_n * 0.00156, 2), round(haiku_n * 0.00194, 2)],
            "total_low_to_high": [
                round(sonnet_count * 0.03125 + haiku_n * 0.00156, 2),
                round(sonnet_count * 0.0389 + haiku_n * 0.00194, 2),
            ],
        },
        "estimated_x_api_usd": {
            "tier1_1000_dual_pt_en": [round(sonnet_count * 0.06, 2), round(sonnet_count * 0.085, 2)],
            "tier2_1200_combined": [round(x_tier2_count * 0.015, 2), round(x_tier2_count * 0.025, 2)],
            "total_x_usd": [
                round(sonnet_count * 0.06 + x_tier2_count * 0.015, 2),
                round(sonnet_count * 0.085 + x_tier2_count * 0.025, 2),
            ],
            "note": "Tier 1 uses max_results=10 PT + 10 EN (~12-17 real posts avg); Tier 2 uses max_results=10 combined (~3-5 real posts avg; 0 posts = $0).",
        },
    }
    (odir / "tier_summary.json").write_text(json.dumps(summary, ensure_ascii=False, indent=2), encoding="utf-8")
    return summary


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--data-dir", default="curator-data")
    ap.add_argument("--out-dir", default="cache/tier_plan")
    ap.add_argument("--sonnet-count", type=int, default=1000)
    ap.add_argument("--x-tier2-count", type=int, default=1200)
    args = ap.parse_args()
    print(json.dumps(build_tier_plan(args.data_dir, args.out_dir, args.sonnet_count, args.x_tier2_count), ensure_ascii=False, indent=2))
