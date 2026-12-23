"""Compile music.json: phrases of four bars, eight steps each, into note bytes for the small synth."""
import re, struct
from composer import check
from tales import tales

SONGS = ("day", "night", "indoor", "rain", "japan", "usa", "forro")  # append only: the engine picks by position
PHRASES, SIZE = 6, 472
VOICES = ("reed", "viola", "koto", "organ", "chip", "bass", "flute")
QUALITY = {"": (0, 4, 7), "m": (0, 3, 7), "7": (0, 4, 10), "m7": (0, 3, 10), "5": (0, 7, 0)}
CLASSES = {n: i for i, n in enumerate("C C# D D# E F F# G G# A A# B".split())}
REST, HOLD = 0, 1
RATE = 22050  # the synth runs at half the output rate


def midi(name):
    found = re.fullmatch(r"([A-G]#?)([2-6])", name)
    check(found, f"Invalid pitch {name}")
    return 12 * (int(found[2]) + 1) + CLASSES[found[1]]


def chord(name):
    """Root, position in QUALITY and the pitch classes that belong to the chord."""
    found = re.fullmatch(r"([A-G]#?)(m7|m|7|5|)", name)
    check(found, f"Invalid chord {name}")
    root = CLASSES[found[1]]
    return root, list(QUALITY).index(found[2]), {(root + i) % 12 for i in QUALITY[found[2]]}


def phrase(spec, scale, where):
    chords = [chord(c) for bar in spec["chords"].split() for c in (bar.split("/") * 2)[:2]]
    check(len(chords) == 8 and len(spec["lead"]) == 4, f"{where}: four bars")
    lead = []
    for bar in spec["lead"]:
        steps = bar.split()
        check(len(steps) == 8, f"{where}: eight steps in {bar!r}")
        lead += [{".": REST, "-": HOLD}.get(s) if s in ".-" else midi(s) for s in steps]
    second = []
    for i, note in enumerate(lead):
        tones = chords[i // 4][2]
        if note <= HOLD:
            second.append(note)
            continue
        # A tune may lean on a note outside the scale only while the chord holds it.
        check(note % 12 in scale | tones, f"{where}: step {i} is outside the scale and the chord")
        below = range(note - 3, note - 10, -1)
        inside = [n for n in below if n % 12 in tones] if note % 12 in tones else []
        second.append(next(iter(inside), None) or next(n for n in below if n % 12 in scale))
    return bytes(lead + second + [root | kind << 4 for root, kind, _ in chords])


def compile_song(name, song):
    swing = song.get("swing", 0)
    # Eight steps fill a bar of 2/4 in sixteenths, or a slow bar of 4/4 in eighths.
    step = round(RATE * 60 / song["bpm"] / song["steps_per_beat"])
    check(1500 <= step <= 15000 and 0 <= swing <= 32, f"{name}: tempo")
    scale = {CLASSES[n] for n in song["scale"].split()}
    names = list(song["phrases"])
    order = [names.index(p) for p in song["order"].split()]
    check(1 <= len(names) <= PHRASES and 1 <= len(order) <= 16, f"{name}: phrases")
    bass, hand = song["bass"], song["chord"]
    low, stick, triangle = (song.get(k, "........") for k in ("zabumba", "stick", "triangle"))
    check(all(len(x) == 8 for x in (bass, hand, low, stick, triangle)), f"{name}: eight steps in every pattern")
    voices = [VOICES.index(v) for v in song["voices"]]
    check(len(voices) == 4, f"{name}: voices of the tune, second, chord and bass")
    out = struct.pack("<HBB4B", step, len(order), swing, *voices) + bytes(order).ljust(16, b"\0")
    out += bytes(".158".index(b) | ".x1234".index(h) << 4 for b, h in zip(bass, hand))
    out += bytes((l == "x") | (s == "x") << 1 | {".": 0, "c": 4, "o": 8}[t] for l, s, t in zip(low, stick, triangle))
    out += b"".join(phrase(song["phrases"][p], scale, f"{name} {p}") for p in names)
    return out.ljust(SIZE, b"\0")


def table(music, identities):
    """Every song, then who plays the last one in person and the tale that makes it possible."""
    check(tuple(music) == SONGS, "music.json: songs or their order")
    slots = {name: slot for slot, (name, _) in tales().items()}
    live = music["forro"]["live"]
    return b"".join(compile_song(n, s) for n, s in music.items()) + bytes((identities[live["who"]], slots[live["after"]], 0, 0))
