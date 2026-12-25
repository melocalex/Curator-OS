"""Windows. Which pixels of a street picture are glass, and what each window does at night: lamp light, a television or nothing.

world/janelas.json holds the panes of every house, seen in its picture: [rule, x, y, w, h], the top left corner, across and
down; like all that faces us the top edge falls one pixel for every eight. The rule says which pixels in there are the pane."""
import json
import random
import struct
from functools import lru_cache

import numpy as np

import street

# v: the colour of glass; r: that and the pale reflections on it; n: what is dark behind bars, slats and curtains;
# vn: both; a: all, a room that can be seen; s: all, and it is a shop; g: a shop behind coloured glass.
SHOP, SEEN = "sg", "as"
GROUND = 64  # Where the number of an overlay goes: painted into the ground. CW_OVERLAYS in ui_world.h.
LOW = 44     # A window that ends this close to the foot of the wall throws light on the street.


@lru_cache(maxsize=None)
def book():
    return json.loads((street.ROOT/"world/janelas.json").read_text())


@lru_cache(maxsize=None)
def panes(name):
    """The windows of a house: rule, left edge, top edge and mask of each."""
    im = street.art(name)
    hue, strong, light = (np.asarray(c)/255 for c in im.convert("RGB").convert("HSV").split())
    solid = np.asarray(im.getchannel("A")) >= 128
    glass = (hue >= .46) & (hue <= .72) & (strong >= .15) & (light <= .92)
    fits = {"v": glass, "r": glass | (strong <= .15) & (light >= .3) & (light <= .72),
            "n": (light <= .5) & ~((hue < .12) & (strong > .42)) & ~((hue > .17) & (hue < .45) & (strong > .25))}
    found = []
    for rule, x, y, w, h in book().get(name, []):
        box = np.s_[y:y+h+w//street.S+1, x:x+w]
        down, across = np.indices(solid[box].shape)
        fall = down-across//street.S
        mask = (fall >= 0) & (fall < h) & solid[box]
        if rule[0] in fits:
            mask &= np.any([fits[c][box] for c in rule], axis=0)
            near = np.pad(mask, 1).astype(int)
            mask &= sum(np.roll(near, (i, j), (0, 1)) for i in (-1, 0, 1) for j in (-1, 0, 1))[1:-1, 1:-1] > 3  # No crumbs on frames and bars.
        found.append((rule, x, y, mask))
    return found


def nights(name, home):
    """What happens in each window of the house that stands at home: 0 a lamp behind glass, 1 a lit room, 2 a television, None
    nothing. Then in which eighth of the evening it goes on and in which of the night off, the last is never. A shop is one room,
    and so are the leaves of one window, side by side with a frame between."""
    rng = random.Random(repr(home))
    shop = rng.random() < .85, rng.randrange(8), rng.randrange(8)
    end = high = -99
    for rule, x, y, mask in panes(name):
        if not (0 <= x-end < 10 and abs(y-high) < 7):
            luck, on, off = rng.random(), rng.randrange(8), rng.randrange(8)
        kind, end, high = int(rule in SEEN), x+mask.shape[1], y+mask.shape[1]//street.S
        if rule in SHOP:
            yield (kind if shop[0] else None), *shop[1:]
        else:
            yield (kind if luck < .58 else 2 if luck < .71 and not kind else None), on, off


def strips(mask):
    """The mask in pieces of row, column, columns and rows, a byte each. A stretch that is the same in the next row goes on."""
    out, last = [], {}
    for y, row in enumerate(mask):
        edges = np.flatnonzero(np.diff(row, prepend=False, append=False)).tolist()
        now = {(a, b): last.get((a, b)) for a, b in zip(edges[::2], edges[1::2])}
        for a, b in now:
            if not now[a, b]:
                now[a, b] = [y, a, b-a, 0]
                out.append(now[a, b])
            now[a, b][3] += 1
        last = now
    return out


def lights(room, painted):
    """The windows of a street that can be lit, a record each for CwPane in ui_world.h: first those of houses the engine draws, then
    of those painted into the ground. What something that never moves hides is left out. Then the most pixels one view can show."""
    ground, props, near = np.asarray(room["bg"]), room["overlays"], room.get("near", {})
    v, u = np.indices(ground.shape[:2])
    ours, lit, out = np.ones(ground.shape[:2], bool), np.zeros(ground.shape[:2], int), []
    for side, inside in ("W", u >= (961-v) >> 1), ("S", u >= 8*v-7679), ("E", u < (3681-v) >> 1), ("N", u < 8*v+481):  # As cw_draw_ground cuts it.
        if side in near:
            ours &= inside
    for i, s in [*enumerate(props), *((-1, s) for s in painted)]:
        if not s.get("house"):
            continue
        name, left, top, home = s["house"]
        art, box = np.asarray(s["image"]), np.s_[s["y"]:s["y"]+s["h"], s["x"]:s["x"]+s["w"]]
        seen = ours[box] & (ground[box] == art[..., :3]).all(2) if i < 0 else np.ones(art.shape[:2], bool)
        for k in props[i+1:]:
            a, b, c, d = max(s["x"], k["x"]), max(s["y"], k["y"]), min(s["x"]+s["w"], k["x"]+k["w"]), min(s["y"]+s["h"], k["y"]+k["h"])
            if a < c and b < d and not k["sway"]:
                seen[b-s["y"]:d-s["y"], a-s["x"]:c-s["x"]] &= np.asarray(k["image"])[b-k["y"]:d-k["y"], a-k["x"]:c-k["x"], 3] < 128
        (ax, ay), across, down = street.book()[name]["at"], s["x"]-left, s["y"]-top
        for (_, x, y, mask), (kind, on, off) in zip(panes(name), nights(name, home)):
            whole = np.zeros(street.art(name).size[::-1], bool)
            whole[y:y+mask.shape[0], x:x+mask.shape[1]] = mask
            whole = whole[down:down+s["h"], across:across+s["w"]] & seen
            if kind is None or whole.sum() < max(12, mask.sum()/6):
                continue
            rows, columns = np.flatnonzero(whole.any(1)), np.flatnonzero(whole.any(0))
            x, y, w, h = columns[0], rows[0], columns[-1]-columns[0]+1, rows[-1]-rows[0]+1
            foot = ay+(across+x+w//2-ax)//street.S-down-y  # From its top down to the street.
            if foot-h > LOW or kind == 2 or whole.sum() < mask.sum()*.7:
                foot = 0
            cut = strips(whole[y:y+h, x:x+w])
            out.append(struct.pack("<3H6B", s["x"]+x, s["y"]+y, len(cut), w, h, foot, i if i >= 0 else GROUND, kind | on << 2 | off << 5, 0)
                       + b"".join(map(bytes, cut)))
            lit[box] += whole
    sums = np.pad(lit.cumsum(0).cumsum(1), ((1, 0), (1, 0)))
    return out, int((sums[480:, 640:]-sums[:-480, 640:]-sums[480:, :-640]+sums[:-480, :-640]).max())
