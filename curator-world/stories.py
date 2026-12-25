"""A story for everybody: what happened to them, what they cannot decide, and how it went after the player's advice.
Authored in world/historias.json, read by the engine in world_stories.h. "who" writes one for a character of the cast;
the others say whom they suit, and each passer-by gets one of those. Texts are filled in as in sayings.py. IDs are append-only."""
import re
import struct

from composer import check, load
from sayings import ACTS, WORDS, key

STORIES = 320
SUITS = "kid adult old man woman br jp us pair sibling job house".split()
# Words that only make sense for some people.
NEEDS = {"job": "job", "work": "job"}


def table(identities, pair):
    stories, out = load("historias.json"), b""
    seen = {key(line["id"]): line["id"] for line in load("falas.json")}
    owners = set()
    check(len(stories) <= STORIES, f"historias.json: {len(stories)} stories, limit {STORIES}")
    for s in stories:
        name, suits = s["id"], set(s.get("if", []))
        check(set(s) <= {"id", "who", "if", "past", "ask", "a", "b", "kin"}, name)
        check(key(name) not in seen, f"{name}: same key as {seen.get(key(name))}")
        seen[key(name)] = name
        check(("who" in s) != ("kin" in s) and suits <= set(SUITS), f"{name}: who tells it")
        check(s.get("who") not in owners, f"{name}: a second story for {s.get('who')}")
        if "who" in s:
            owners.add(s["who"])
        texts = [(s["past"], 230), (s["ask"], 230)]+[(s[x][field], room) for field, room in (("pick", 44), ("reply", 230), ("later", 230)) for x in "ab"]
        labels = []
        for text, room in texts+([(s["kin"], 200)] if "kin" in s else []):
            parts = text.split(" || ")
            check(len(parts) == 2 and all(p.strip() for p in parts), f"{name}: needs both languages: {text[:60]}")
            words = [sorted(set(re.findall(r"{(\w+)}", p))) for p in parts]
            check(words[0] == words[1] and set(words[0]) <= set(WORDS), f"{name}: words {words}")
            check(not ("who" in s and (words[0] or "[" in text)), f"{name}: nothing is filled in for the cast")
            check(all(NEEDS[w] in suits for w in words[0] if w in NEEDS and text != s.get("kin")), f"{name}: not everybody has a job")
            check(all(len(p.encode()) <= room for p in parts), f"{name}: too long ({[len(p.encode()) for p in parts]}, limit {room})")
            labels.append(pair(*parts))
        out += struct.pack("<HH4B", key(name), sum(1 << SUITS.index(x) for x in suits),
                           identities[s["who"]] if "who" in s else 0, *(ACTS.index(s[x].get("act", "")) for x in "ab"), 0)+b"".join(labels).ljust(36, b"\0")
    print(f"stories: {len(owners)} of the cast, {len(stories)-len(owners)} to go round")
    return out.ljust(STORIES*44, b"\0")
