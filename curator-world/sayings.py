"""What passers-by and the echoes say about themselves and the moment. Authored in world/falas.json, read by the engine in world_sayings.h.

Each text holds both languages, split by " || ". Words between braces are filled in while playing, and [he|she] keeps one side
according to who speaks. "if" names what must be true. IDs are append-only: saves remember answers by them."""
import re
import struct
import zlib

from composer import check, load
from tales import WHEN

SAYINGS = 512
KINDS = ["say", "pick", "ask", "call", "door", "hello"]
MINE = ("kid adult old man woman br jp us visitor local fan kin_here kin_out new known sent found works studies shops strolls prays "
        "buys rests bus kerb group run close family job back same rival own taste kin_met there kin_loose clue lia again said_pt said_jp said_en").split()
ACTS = ["", "play", "find", "coin"]
DOING = {"sleeps": 1, "cooks": 2, "eats": 3, "plays": 4, "watches": 5, "out": 15}
# Words, and the fact that makes sure each one has something to say.
WORDS = {"played": "played", "here": "", "other": "crowd", "me": "", "sur": "", "age": "", "since": "", "home": "", "origin": "", "job": "job", "work": "job",
         "game": "fan", "console": "", "taste": "", "kin": "family", "kinname": "family", "kindoing": "family", "kingame": "family", "kinsur": "", "last": "back"}


def key(name):
    return zlib.crc32(name.encode()) % 65535+1


def table(identities, game_keys, pair):
    lines, seen, out = load("falas.json"), {}, b""
    check(len(lines) <= SAYINGS, f"falas.json: {len(lines)} lines, limit {SAYINGS}")

    def two(text, where, room=250):
        parts = text.split(" || ")
        check(len(parts) == 2 and all(p.strip() for p in parts), f"{where}: needs both languages")
        for p in parts:
            check(len(p.encode()) <= room, f"{where}: {len(p.encode())} bytes, limit {room}")
        check(sorted(re.findall(r"{(\w+)}", parts[0])) == sorted(re.findall(r"{(\w+)}", parts[1])), f"{where}: the languages fill in different words")
        return pair(*parts)

    for line in lines:
        name, kind = line["id"], line["kind"]
        check(set(line) <= {"id", "kind", "if", "text", "a", "b", "who", "game", "doing"} and kind in KINDS, name)
        check(key(name) not in seen, f"{name}: same key as {seen.get(key(name))}")
        seen[key(name)] = name
        facts = set(line.get("if", []))
        answers = [line.get(k) for k in "ab"]
        check(all(answers) if kind in ("pick", "ask") else not any(answers), f"{name}: answers")
        words = set(re.findall(r"{(\w+)}", " ".join([line["text"]]+[t for a in answers if a for t in a.values()])))
        check(words <= set(WORDS), f"{name}: unknown words {words-set(WORDS)}")
        if kind != "door":
            facts |= {WORDS[w] for w in words}-{""}
        if any(a and a.get("act") == "find" for a in answers):
            facts |= {"kin_out"}-({"kin_out"} if "kin_loose" in facts else set())
        check(facts <= set(MINE) | set(WHEN), f"{name}: unknown facts {facts-set(MINE)-set(WHEN)}")
        when = sum(WHEN[f] for f in facts if f in WHEN)
        mine = sum(1 << MINE.index(f) for f in facts if f in MINE)
        labels = [two(line["text"], name)]
        for field, room in (("pick", 60), ("reply", 250), ("later", 230)):
            for a in answers:
                check(not a or set(a) <= {"pick", "reply", "later", "act"}, name)
                check(field != "later" or bool(a and "later" in a) == (kind == "ask"), f"{name}: only a question is remembered")
                labels.append(two(a[field], f"{name} {field}", room) if a and field in a else bytes(4))
        out += struct.pack("<3IH6B", when, mine & 0xffffffff, mine >> 32, key(name), KINDS.index(kind),
                           identities[line["who"]] if "who" in line else 0, *(ACTS.index(a.get("act", "")) if a else 0 for a in answers),
                           game_keys.index(line["game"])+1 if "game" in line else 0, DOING[line["doing"]] if "doing" in line else 0)+b"".join(labels)
    print(f"sayings: {len(lines)} of {SAYINGS}")
    return out.ljust(SAYINGS*48, b"\0")
