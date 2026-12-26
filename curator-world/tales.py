"""Compile side stories and conditional small talk into dialogue nodes plus two small tables."""
import heapq
import struct
from composer import WORLD, check, load, room_id, seam

TALES, STEPS, TALK = 32, 8, 512
TALE = 12 + STEPS*22
ANYWHERE = 255
NOWHERE = 65535  # CW_NOWHERE in ui_world.h.
NEEDS = {"rain": 1, "dry": 2, "bike": 4, "car": 8, "weekend": 16}
# Facts a resident can notice, in the order of CW_F_RAIN.. in world_tales.h.
WHEN = {name: 1 << i for i, name in enumerate((
    "rain", "hot", "night", "morning", "weekend", "indoor", "outdoor", "noon", "late_night", "crowd", "came",
    "bike", "car", "broke", "rich", "tape", "tape_due", "tape_late", "first", "friend", "away", "japan", "usa",
    "played", "errand", "delivery", "alone", "wet", "badges", "detective"))}
# Words filled in while playing, and the fact that guarantees each one has a value.
WORDS = {"{game}": "played", "{neighbor}": "crowd", "{place}": "came"}
REGIONS = {"teresina": 1, "japan": 2, "usa": 3}
# First letter decision: the address was hidden or sent. The second one is stored in bit 7.
ANSWERS = {"hidden": 1, "sent": 2, "second_yes": 4, "second_no": 8}
# A fork can also read a letter decision. Each one is only known after its letter.
LETTER_FORKS = {"address": (STEPS+1, 4), "tapes": (STEPS+2, 16)}
PAGE, HINT = 230, 64


def bits(table, names, where):
    check(isinstance(names, list) and len(set(names)) == len(names) and set(names) <= set(table), f"{where}: {names}")
    return sum(table[n] for n in names)


def text(entry, limit, where):
    for lang in ("pt", "en"):
        value = entry.get(lang)
        check(isinstance(value, str) and value.strip() and len(value) <= limit, f"{where}.{lang}: 1..{limit} characters")
    return entry


def tales():
    """Stories by save slot. A slot never changes owner once published."""
    found = {}
    from missions import identifier
    for path in sorted((WORLD/"tales").glob("*.json")):
        spec = load("tales/"+path.name)
        name = identifier(path.stem)
        check(set(spec) - {"letters", "after", "friend"} == {"slot", "pt", "en", "reais", "steps"}, f"{name}: fields")
        check(type(spec["slot"]) is int and 1 <= spec["slot"] <= TALES and spec["slot"] not in found, f"{name}: slot")
        check(2 <= len(spec["steps"]) <= STEPS, f"{name}: 2..{STEPS} steps")
        found[spec["slot"]] = (name, text(spec, 40, name))
    return found


def pages(name, say, last):
    """Turn [speaker, pt, en] rows into linked nodes. A null speaker shows whoever the hero faces."""
    check(isinstance(say, list) and say, f"{name}: empty dialogue")
    nodes = {}
    for i, (who, pt, en) in enumerate(say):
        text(dict(pt=pt, en=en), PAGE, f"{name}[{i}]")
        node = dict(who=who, pt=pt, en=en, options=[["Continuar", "Continue", f"{name}_{i+1}"]])
        if i == len(say)-1:
            node.update(last)
        nodes[f"{name}_{i}"] = node
    return nodes


def install(nodes, games):
    """Add the dialogue of every tale and every small-talk line to the shared node table."""
    fresh = {}
    for slot, (name, spec) in tales().items():
        for i, step in enumerate(spec["steps"]):
            base = f"t_{name}_{i+1}"
            check(set(step) - {"at", "or", "hours", "needs", "minutes", "answers", "fork", "otherwise", "game", "play"} in
                  ({"room", "say", "hint"}, {"who", "say", "hint"}), f"{base}: fields")
            check(("fork" in step or "or" in step) == ("otherwise" in step), f"{base}: fork or second place needs otherwise")
            check("who" not in step or not {"at", "or", "needs"} & set(step), f"{base}: a person has no fixed place")
            check("or" not in step or "answers" not in step, f"{base}: the place is already an answer")
            check("play" not in step or i and step["play"] in games, f"{base}: unknown game to play first")
            if "answers" in step:
                check(len(step["answers"]) == 2 and "game" not in step, f"{base}: two answers and no game")
                options = []
                for pick, answer in enumerate(step["answers"]):
                    text(answer, 40, base)
                    reply = ""
                    if "reply" in answer:
                        reply = f"{base}_r{pick}_0"
                        fresh.update(pages(f"{base}_r{pick}", answer["reply"], dict(options=[])))
                    options.append([answer["pt"], answer["en"], f"@tale:{slot}:{pick}:{reply}"])
                last = dict(options=options)
            else:
                check("game" not in step or step["game"] in games, f"{base}: unknown game")
                last = dict(tale=slot, options=[["Jogar", "Play", "!"+step["game"]]] if "game" in step else [])
            fresh.update(pages(base, step["say"], last))
            if "otherwise" in step:
                # Going to the second place is the second answer.
                fresh.update(pages(base+"_b", step["otherwise"], last if "fork" in step else last | dict(tale=slot | 128)))
    seen = set()
    for line in load("talk.json"):
        key = "l_"+line["id"]
        check(key not in seen, f"Duplicate {key}")
        seen.add(key)
        text(line, PAGE, key)
        fresh[key] = dict(who=None, pt=line["pt"], en=line["en"], options=[])
    check(not set(fresh) & set(nodes), "Dialogue key already in use")
    nodes.update(fresh)


def spot(room, target, where, first):
    """Resolve an actor, a dialogue key or an object label to its slot in the room."""
    rows = [i for i, s in enumerate(room["spots"]) if s[4] == target or (not s[4] and target in (s[8], s[8].split(" / ")[0])) or
            target in s[9]]
    check(len(rows) == 1, f"{where}: {target!r} matches {len(rows)} spots in {room['key']}")
    refs = room["spots"][rows[0]][9]
    # Later steps may borrow a mission contact for one conversation. An offer must not hide the mission.
    check(not first or not any(r.startswith("q_") for r in refs), f"{where}: {target} already carries a mission")
    return rows[0]


def chooses(step):
    return "answers" in step or "or" in step and "fork" not in step


def stands(rooms, spec, i, where):
    """Rooms and spots that can hold step i, each with the hours when it can happen."""
    step = spec["steps"][i]
    start, end = step.get("hours", [0, 24])
    casebook = load("cases.json")
    if "who" in step:
        found = [(r, n) for r in rooms if r["key"] not in casebook for n, s in enumerate(r["spots"]) if s[4] == step["who"]]
    else:
        by_key = {r["key"]: r for r in rooms}
        found = []
        for place in [step] + ([step["or"]] if "or" in step else []):
            room = by_key.get(room_id(place["room"]))
            check(room is not None, f"{where}: unknown room {place['room']}")
            check("at" not in place or room["key"] not in casebook, f"{where}: {room['key']} belongs to a district case")
            found.append((room, spot(room, place["at"], where, not i) if "at" in place else ANYWHERE))
    out = []
    for room, n in found:
        present = room["spots"][n][11:13] if n != ANYWHERE else (0, 24)
        out.append((room, n, [h for h in range(24) if inside(start, end, h) and inside(*present, h)]))
    return out


def walks(rooms, source):
    """Shortest walk in tiles from any point of a room to the entrance of every other one."""
    by_key = {r["key"]: r for r in rooms}
    best, queue = {}, []
    for x, y, w, h, key, tx, ty, *_ in source["doors"]:
        heapq.heappush(queue, (len(source["floor"][0])//2, key, tx, ty))
    for side, key in source.get("near", {}).items():
        for *_, tx, ty in seam(by_key, source["key"], side):
            heapq.heappush(queue, (len(source["floor"][0])//2, key, tx, ty))
    while queue:
        far, key, x, y = heapq.heappop(queue)
        if key in best or key == source["key"] or key not in by_key:   # nobody walks aboard the plane
            continue
        best[key] = far
        for dx, dy, w, h, target, tx, ty, *_ in by_key[key]["doors"]:
            heapq.heappush(queue, (far+abs(dx-x)+abs(dy-y), target, tx, ty))
        for side, target in by_key[key].get("near", {}).items():
            for dx, dy, tx, ty in seam(by_key, key, side):
                heapq.heappush(queue, (far+abs(dx-x)+abs(dy-y)+1, target, tx, ty))
    return best


def in_time(rooms, before, places, minutes, ticks, where):
    """Whatever hour the previous step ends, a runner who loses a third of the time must still get ten minutes there."""
    pace = load("tuning.json")["run_frames"] / ticks * 1.5
    for source, _, hours in before:
        far = walks(rooms, source) | {source["key"]: 0}
        for h in hours:
            for start in (h*60, h*60+59):
                check(any(sum(t//60%24 in there for t in range(start+int(far[room["key"]]*pace)+1, start+minutes+1)) >= 10
                          for room, _, there in places),
                      f"{where}: leaving {source['key']} at {h}h, {minutes} minutes are not enough")


def tale_table(rooms, node_keys, pair, identities, games, ticks):
    order = [r["key"] for r in rooms]
    slots = {name: slot for slot, (name, _) in tales().items()}
    blob = bytearray(TALES*TALE)
    for slot, (name, spec) in tales().items():
        rows = bytearray()
        letters = spec.get("letters", 0)
        before = []
        for i, step in enumerate(spec["steps"]):
            base = f"t_{name}_{i+1}"
            start, end = step.get("hours", [0, 24])
            check(0 <= start < 24 and 0 <= end <= 24 and start != end, f"{base}: hours")
            places = stands(rooms, spec, i, base)
            check(places and (any if "who" in step else all)(hours for _, _, hours in places), f"{base}: nobody there at that time")
            needs = bits(NEEDS, step.get("needs", []), base)
            check(needs & 3 != 3 and needs & 12 != 12, f"{base}: contradictory needs")
            check(not (needs & 15 and any(room["indoor"] for room, _, _ in places)), f"{base}: weather and rides need a street")
            check("at" in step or i, f"{base}: the first step needs someone or something to talk to")
            minutes = step.get("minutes", 0)
            check(type(minutes) is int and 0 <= minutes <= 240 and (i or not minutes), f"{base}: minutes")
            if minutes:
                # Only the player's own choice, or a person who moves, leaves more than one way to be on time.
                for group in [[p] for p in places] if "or" in step and "fork" in step else [places]:
                    in_time(rooms, before, group, minutes, ticks, base)
            before = places
            fork = step.get("fork", 0)
            if fork in LETTER_FORKS:
                fork, known = LETTER_FORKS[fork]
                check(letters >= known, f"{base}: that letter is not answered yet")
            else:
                check(type(fork) is int and 0 <= fork <= i and (not fork or chooses(spec["steps"][fork-1])), f"{base}: fork")
            node = node_keys.index(base+"_0")+1
            alt = node_keys.index(base+"_b_0")+1 if "otherwise" in step else 0
            hint = text(step["hint"], HINT, base+".hint")
            (room, where, _), (room2, where2, _) = places[0], places[1] if "or" in step else ({"key": None}, ANYWHERE, [])
            who = identities[step["who"]] if "who" in step else 0
            rows += struct.pack("<2H8B2H", order.index(room["key"]), order.index(room2["key"]) if room2["key"] else NOWHERE,
                                where, start, end, needs, minutes, fork, who, where2, node, alt)
            rows += pair(hint["pt"], hint["en"])
            rows += bytes([games.index(step["play"])+1 if "play" in step else 0, 0])
        friend, trust = spec.get("friend", [None, 0])
        check(friend is None or identities.get(friend, 0) and 0 < trust <= 100, f"{name}: friend")
        check(0 <= letters <= 31 and 0 <= spec["reais"] <= 40, f"{name}: letters or reward")
        after = spec.get("after")
        check(after is None or slots.get(after, 0) not in (0, slot), f"{name}: after")
        head = pair(spec["pt"], spec["en"]) + bytes([len(spec["steps"]), letters, slots[after] if after else 0,
                                                    spec["reais"], identities[friend] if friend else 0, trust, 0, 0])
        blob[(slot-1)*TALE:slot*TALE] = (head+rows).ljust(TALE, b"\0")
    return bytes(blob)


def inside(start, end, hour):
    return start <= hour < end if start < end else hour >= start or hour < end


def talk_table(node_keys, identities):
    styles = list(load("profiles.json")["styles"])
    slots = {name: slot for slot, (name, _) in tales().items()}
    lines = load("talk.json")
    check(len(lines) <= TALK, f"{len(lines)} small-talk lines, limit {TALK}")
    out = bytearray()
    for line in lines:
        key = "l_"+line["id"]
        check(set(line) - {"who", "style", "region", "when", "letters", "answer", "after", "near", "game"} == {"id", "pt", "en"}, f"{key}: fields")
        for person in ("who", "near"):
            check(person not in line or identities.get(line[person], 0), f"{key}: unknown person in {person}")
        check("who" in line or "after" not in line and "answer" not in line, f"{key}: reactions need a person")
        first, last = line.get("letters", [0, 31])
        check(0 <= first <= last <= 31, f"{key}: letters")
        check(0 <= line.get("game", 0) <= 20, f"{key}: game")
        when = bits(WHEN, line.get("when", []), key)
        for word, fact in WORDS.items():
            used = {word in line["pt"], word in line["en"]}
            check(used == {False} or used == {True} and (when & WHEN[fact] or word == "{neighbor}" and "near" in line),
                  f"{key}: {word} must appear in both languages and needs {fact!r}")
        check("{" not in "".join(line["pt"]+line["en"]).replace("{game}", "").replace("{neighbor}", "").replace("{place}", ""), f"{key}: unknown word")
        out += struct.pack("<10BHI", identities[line["who"]] if "who" in line else 0,
                           styles.index(line["style"])+1 if "style" in line else 0,
                           REGIONS[line["region"]] if "region" in line else 0, first, last,
                           bits(ANSWERS, line.get("answer", []), key),
                           slots[line["after"]] if "after" in line else 0,
                           identities[line["near"]] if "near" in line else 0, line.get("game", 0), 0,
                           node_keys.index(key)+1, when)
    return bytes(out.ljust(TALK*16, b"\0"))
