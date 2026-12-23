"""The land of a country before anything stands on it: sea, rivers, hills, mountains, woods, fields and roads.

world/terra/NAME.json holds the plan, drawn by hand in tiles (one section of the world is 40 x 30 tiles):
  size      sections across and down
  land      outlines of islands and mainland; everything else is sea
  lakes     outlines filled with fresh water, bays cut the land back to sea
  rivers    [width, points]; a third word "canyon" keeps the walls steep, "falls" leaves the terraces as they are, so that the river drops
            over every cliff it crosses as a waterfall (nobody walks there)
  ridges    [height in terraces, tiles from the crest to the foot, points]
  mesas     [terraces, outline] flat tops with steep sides
  biomes    {forest, farm, desert, scrub, swamp, snow, beach, prairie: outlines}; prairie = grassland that is golden, not green; scrub = dry bushes, the belt between green and desert
  clearings outlines inside a forest where nothing dense grows
  rocky     outlines of headlands: no beach, a cliff straight into the sea
  fords     lines where water is so shallow that one walks through
  links     [ferry|tunnel, name, x1, y1, x2, y2] a way on foot between two places that do not touch
  spurs     roads once more, made by a tool: the short trails that lead to the landmarks
  things    [what, x, y] a landmark or small feature to be drawn there later: lighthouse, shrine, geyser, hot_spring, dock, windmill, cave ..
  builds    [picture, x, y, tiles wide, [room, x, y, facing]] a house whose front wall stands on the line y, from x to the east, and where its door leads
  summits   [picture, x, y] a painted mountain with the middle of its foot at this point; nobody walks on the ground it covers
  marks     [picture, x, y, what, x, y] a painted landmark with the front of its foot at this point, and the thing it stands for; one walks round and behind it
  roads     [kind, points] kind road (4 wide, paved), dirt (3 wide, earth with wheel tracks), trail (2 wide, climbs terraces by steps), rail (2 wide)
  chart     1 for the sea map under the plane (mundo.json, written by mundo.py)
  cities    [name, outline], places [name, x, y], ground kept free for streets
  closed    names of cities that are a map of their own: here one sees them from outside and walks only on the roads that lead in
  gates     [city, side N|E|S|W, x, y] the last tile of such a road, a few tiles inside the outline
python3 terra.py NAME OUT.png draws the plan and tells which places cannot be reached on foot."""
import json, random, sys
from functools import cached_property
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent
COLS, ROWS = 40, 30
SEA, SHALLOW, FRESH, BEACH, FIELD, FOREST, FARM, DESERT, SWAMP, SNOW, CITY, ROAD, TRAIL, RAIL, BRIDGE, CLIFF, STEPS, DIRT, SCRUB, FORD = range(20)
WET = (SEA, SHALLOW, FRESH)
INK = {SEA: (38, 84, 140), SHALLOW: (92, 170, 200), FRESH: (74, 148, 204), BEACH: (242, 220, 160), FIELD: (150, 196, 98), FOREST: (62, 124, 70), FARM: (206, 200, 96),
       DESERT: (222, 164, 98), SWAMP: (104, 138, 92), SNOW: (238, 244, 250), CITY: (196, 190, 196), ROAD: (74, 70, 82), TRAIL: (186, 138, 92), RAIL: (120, 60, 60),
       SCRUB: (190, 178, 98), FORD: (150, 204, 206), DIRT: (198, 104, 62), BRIDGE: (150, 96, 60), CLIFF: (128, 98, 84), STEPS: (250, 214, 120)}


def curve(points, closed):
    """A smooth line through the points (Catmull-Rom)."""
    p = [tuple(map(float, q)) for q in points]
    if len(p) < 3:
        return p
    ring = [p[-1], *p, p[0], p[1]] if closed else [p[0], *p, p[-1]]
    out = []
    for a, b, c, d in zip(ring, ring[1:], ring[2:], ring[3:]):
        for i in range(8):
            t = i/8
            out.append(tuple(.5*(2*b[k]+(c[k]-a[k])*t+(2*a[k]-5*b[k]+4*c[k]-d[k])*t*t+(3*b[k]-a[k]-3*c[k]+d[k])*t**3) for k in (0, 1)))
    return out if closed else out+[p[-1]]


def dice(x, y, salt=0):
    """The same number from 0 to 1 for a tile at every call, unlike that of its neighbours."""
    h = (x*374761393+y*668265263+salt*974634777) & 0xffffffff
    h = ((h ^ h >> 13)*1274126177) & 0xffffffff
    return ((h ^ h >> 16) & 0xffffff)/0x1000000


def tree_spot(a, b):
    """Where in its square of two tiles a tree may stand."""
    return 2*a+dice(a, b, 1)*1.5+.25, 2*b+dice(a, b, 2)*1.5+.25


def pieces(mask):
    """The parts of a mask that hang together, corners included, each as (rows, columns)."""
    left = set(zip(*(q.tolist() for q in np.nonzero(mask))))
    while left:
        piece = [left.pop()]
        for y, x in piece:
            for q in [(y+a, x+b) for a in (-1, 0, 1) for b in (-1, 0, 1)]:
                if q in left:
                    left.remove(q)
                    piece.append(q)
        yield tuple(np.array(piece).T)


class Land:
    def __init__(self, name):
        self.plan = p = json.loads((ROOT/f"world/terra/{name}.json").read_text())
        self.w, self.h = p["size"][0]*COLS, p["size"][1]*ROWS
        self.y, self.x = np.mgrid[0:self.h, 0:self.w]+.5
        self.seed = sum(map(ord, name))

    def inside(self, outlines):
        im = Image.new("L", (self.w*4, self.h*4))
        for o in outlines:
            ImageDraw.Draw(im).polygon([(x*4, y*4) for x, y in curve(o, True)], fill=255)
        return np.asarray(im.resize((self.w, self.h), Image.Resampling.BOX)) > 127

    def beside(self, line, r):
        """The tiles closer than r to a line."""
        out = np.zeros((self.h, self.w), bool)
        for (a, b), (c, d) in zip(line, line[1:]):
            at = np.s_[max(int(min(b, d)-r-1), 0):max(int(max(b, d)+r+2), 0), max(int(min(a, c)-r-1), 0):max(int(max(a, c)+r+2), 0)]
            x, y, u, v = self.x[at], self.y[at], c-a, d-b
            t = np.clip(((x-a)*u+(y-b)*v)/max(u*u+v*v, 1e-6), 0, 1)
            out[at] |= np.hypot(x-a-t*u, y-b-t*v) < r
        return out

    def far(self, points):
        """Tiles from every tile to a line."""
        best = np.full((self.h, self.w), 1e9)
        line = curve(points, False)
        for (a, b), (c, d) in zip(line, line[1:]):
            u, v = c-a, d-b
            t = np.clip(((self.x-a)*u+(self.y-b)*v)/max(u*u+v*v, 1e-6), 0, 1)
            best = np.minimum(best, np.hypot(self.x-a-t*u, self.y-b-t*v))
        return best

    def noise(self, cell, salt=0):
        rng = np.random.default_rng(self.seed+salt)
        grid = rng.random((self.h//cell+3, self.w//cell+3)).astype("float32")
        im = Image.fromarray(grid).resize((grid.shape[1]*cell, grid.shape[0]*cell), Image.Resampling.BICUBIC)
        return np.asarray(im)[cell:cell+self.h, cell:cell+self.w]-.5

    @staticmethod
    def spread(mask, r):
        """Everything within r tiles."""
        out = mask.copy()
        for _ in range(r):
            q = np.pad(out, 1, mode="edge")
            out = q[1:-1, 1:-1] | q[:-2, 1:-1] | q[2:, 1:-1] | q[1:-1, :-2] | q[1:-1, 2:]
        return out

    @staticmethod
    def moved(mask, dx, dy):
        out = np.zeros_like(mask)
        h, w = mask.shape
        out[max(dy, 0):h+min(dy, 0), max(dx, 0):w+min(dx, 0)] = mask[max(-dy, 0):h-max(dy, 0), max(-dx, 0):w-max(dx, 0)]
        return out

    def smooth(self, mask, turns=2):
        for _ in range(turns):
            q = np.pad(mask, 1, mode="edge").astype(int)
            mask = sum(q[1+a:q.shape[0]-1+a, 1+b:q.shape[1]-1+b] for a in (-1, 0, 1) for b in (-1, 0, 1)) >= 5
        return mask

    def wall(self, p):
        return 0 <= p[0] < self.w and 0 <= p[1] < self.h and self.faces[int(p[1]), int(p[0])]

    def clear(self, p, q):
        return not any(self.wall((p[0]+(q[0]-p[0])*t/16, p[1]+(q[1]-p[1])*t/16)) for t in range(17))

    def climb(self, line, stairs):
        """The line with every wall it goes down taken along the tiles, south or east, as people walk: that is where its steps are."""
        rest = [q for a, b in zip(line, line[1:]) for q in np.linspace(a, b, max(2, int(np.hypot(b[0]-a[0], b[1]-a[1])*4)), endpoint=False)]+[np.array(line[-1])]
        high = lambda p: self.level[min(int(p[1]), self.h-1), min(int(p[0]), self.w-1)]
        out, i, turns = [], 0, 0
        while i < len(rest):
            j = i
            while j < len(rest) and self.wall(rest[j]):
                j += 1
            if i == j or not out or j == len(rest) or high(out[-1]) <= high(rest[j]) or turns > 20:
                out += rest[i:max(j, i+1)]
                i = max(j, i+1)
                continue
            turns += 1
            x, y, heading, found = int(out[-1][0]), int(out[-1][1]), rest[j]-out[-1], []
            for dx, dy in ((0, 1), (1, 0)):
                k = 1
                while k < 3 and not self.wall((x+dx*k, y+dy*k)):
                    k += 1
                first = k
                while k < 9 and self.wall((x+dx*k, y+dy*k)):
                    k += 1
                if first < 3 and k < 9 and 0 <= x+dx*k < self.w and 0 <= y+dy*k < self.h:
                    found.append((k+(0 if heading[0]*dx+heading[1]*dy > 0 else 3), dx, dy, first, k))
            if not found:
                out += rest[i:j]
                i = j
                continue
            _, dx, dy, first, k = min(found)
            stairs.append((x+dx*first, y+dy*first, dx, dy, k-first))
            foot = np.array((x+dx*k+(.08 if dx else .5), y+dy*k+(.08 if dy else .5)))
            out += [np.array((x+.5, y+.5)), foot]
            m = next((m for m in range(j, min(j+28, len(rest))) if self.clear(foot, rest[m])), j)
            rest = list(np.linspace(foot, rest[m], max(2, int(np.hypot(*(rest[m]-foot))*4))))[1:]+rest[m+1:]
            i = 0
        return out

    def ashore(self, kind, line):
        """The parts of a way on dry land: a crossing longer than nine tiles is no bridge, there it ends at the water."""
        if kind in ("road", "rail"):
            return [(kind, line)]
        dense = [q for a, b in zip(line, line[1:]) for q in np.linspace(a, b, max(2, int(np.hypot(b[0]-a[0], b[1]-a[1])*2)), endpoint=False)]+[np.array(line[-1])]
        wet = [not (0 <= x < self.w and 0 <= y < self.h) or self.fresh[int(y), int(x)] or not self.land[int(y), int(x)] for x, y in dense]
        out, part, i = [], [], 0
        while i < len(dense):
            j = i
            while j < len(dense) and wet[j] == wet[i]:
                j += 1
            if wet[i] and j-i > 18:
                out.append(part[:-3])
                part, j = [], min(j+3, len(dense))
            else:
                part += dense[i:j]
            i = j
        return [(kind, [tuple(q) for q in p[::3]+p[-1:]]) for p in out+[part] if len(p) > 6]

    @cached_property
    def sights(self):
        """What a way may lead to."""
        return np.array([q[1:3] for q in self.plan.get("things", [])+self.plan["places"]+self.plan.get("marks", [])]+[z for q in self.plan.get("links", []) for z in (q[2:4], q[4:6])], float)

    def trimmed(self, ways):
        """A way that ends where there is nothing goes back to the last thing it came by."""
        town, out = self.spread(self.inside([o for _, o in self.plan.get("cities", [])]), 3), []
        for n, (kind, line) in enumerate(ways):
            if kind != "rail":
                line = [tuple(q) for a, b in zip(line, line[1:]) for q in np.linspace(a, b, max(2, int(np.hypot(b[0]-a[0], b[1]-a[1])*2)), endpoint=False)]+[line[-1]]
                stops = np.array([q for m, (k, there) in enumerate(ways) if m != n and k != "rail" for q in there]+[tuple(q) for q in self.sights], float)
                good = [town[min(max(int(y), 0), self.h-1), min(max(int(x), 0), self.w-1)] or np.hypot(*(stops-(x, y)).T).min() < 2.8 for x, y in line]
                if not any(good):
                    continue
                line = line[good.index(True):len(good)-good[::-1].index(True)]
            if len(line) > 1:
                out.append((kind, line))
        return out

    def pruned(self, ways):
        """Trails that leave a way and come back to it a few steps on: they end at what there is to see, or they are not made."""
        sights, out = self.sights, []
        for n, (kind, line) in enumerate(ways):
            p, gap = np.array(line), np.hypot(line[0][0]-line[-1][0], line[0][1]-line[-1][1])
            run = np.concatenate([[0], np.cumsum(np.hypot(*np.diff(p, axis=0).T))])
            others = np.array([q for m, (_, there) in enumerate(ways) if m != n for q in there]+[(-99, -99)])
            touch = lambda e: np.hypot(*(others-p[e]).T).min() < 4
            if kind != "trail" or gap > 20 or run[-1] < gap*1.7 or run[-1] > 110 or not (touch(0) and touch(-1)):
                out.append((kind, line))
                continue
            near = [np.hypot(*(p-s).T) for s in sights]
            stops = [d.argmin() for d in near if d.min() < 5 and 4 < run[d.argmin()] < run[-1]-4]
            if stops:
                k = min(stops, key=lambda k: abs(run[k]-run[-1]/2))
                part = line[:k+1] if run[k] <= run[-1]/2 else line[k:]
                if len(part) > 1:
                    out.append((kind, part))
        return out

    def shared(self, ways):
        """One bridge for every crossing: a way that would cross the water right beside a broader one takes that one's bridge."""
        half, wet = {"road": 2.15, "dirt": 1.5, "trail": 1.05}, self.fresh | ~self.land
        out, bridges = [q for q in ways if q[0] not in half], []
        for kind, line in sorted((q for q in ways if q[0] in half), key=lambda q: -half[q[0]]):
            line = [q for a, b in zip(line, line[1:]) for q in np.linspace(a, b, max(2, int(round(np.hypot(b[0]-a[0], b[1]-a[1])*2))+1))[:-1]]+[np.array(line[-1])]
            over = [0 <= x < self.w and 0 <= y < self.h and wet[int(y), int(x)] for x, y in line]
            over = [any(over[max(i-5, 0):i+6]) for i in range(len(line))]
            part, i = [], 0
            while i < len(line):
                j = i
                while j < len(line) and over[j] == over[i]:
                    j += 1
                if over[i]:
                    here, ends = np.array(line[i:j]), i == 0 or j == len(line)
                    for other, a, b in bridges:
                        there = np.array(other[1][a:b])
                        near = np.hypot(*(here[:, None]-there[None]).transpose(2, 0, 1)).min()
                        first, last = other[1][max(a-2, 0)], other[1][min(b+1, len(other[1])-1)]
                        if np.hypot(*(first-line[i])) > np.hypot(*(last-line[i])):
                            first, last = last, first
                        if near < half[kind]+half[other[0]]+6 and ends:   # what meets another way on the water meets it before its bridge
                            if i:
                                part = part[:-6]+[first]
                            else:
                                part = [min((first, last), key=lambda q: np.hypot(*(q-line[j-1])))]
                                j = min(j+6, len(line))
                            break
                        if near < half[kind]+half[other[0]]+6 and np.hypot(*(last-line[j-1])) < np.hypot(*(first-line[j-1])):
                            if len(part) > 7:
                                out.append((kind, [tuple(q) for q in part[:-6]+[first]]))
                            part, i, j = [last], j, min(j+6, len(line))
                            break
                    else:
                        if not ends:
                            bridges.append(((kind, line), i, j))
                        part += line[i:j]
                else:
                    part += line[i:j]
                i = j
            if len(part) > 1:
                out.append((kind, [tuple(q) for q in part]))
        return out

    @cached_property
    def network(self):
        """Every way as (kind, line, [first end, last end]) and the steps in the walls as (x, y, dx, dy, tiles).
        An end is "free", "meets" the end of another way, or "joins" one that passes there."""
        raw, out, stairs = [(kind, curve(points, False)) for kind, points in self.plan["roads"]+self.plan.get("spurs", [])], [], []
        ashore = ~self.spread(~self.land, 2)
        for _, line in raw:   # what led off the map ends at the coast
            for end in (0, -1):
                dry = lambda m, q: 0 <= q[0] < self.w and 0 <= q[1] < self.h and m[int(q[1]), int(q[0])]
                if not dry(self.land, line[end]):
                    while len(line) > 2 and not dry(ashore, line[end]):
                        line.pop(end)
        raw = self.trimmed(self.trimmed(self.shared(self.pruned([q for way in raw for q in self.ashore(*way)]))))
        damp = self.spread(self.fresh | ~self.land, 2)
        wet = lambda q, by=damp: by[min(max(int(q[1]), 0), self.h-1), min(max(int(q[0]), 0), self.w-1)]
        rail = self.spread(damp, 3)   # so far from the water the paved road has its railing
        parts = np.array([(m, k == 0, k == len(line)-2, *a, *b) for m, (_, line) in enumerate(raw) for k, (a, b) in enumerate(zip(line, line[1:]))])
        for n, (kind, line) in enumerate(raw):
            ends, q = [], parts[parts[:, 0] != n]
            a, way = q[:, 3:5], q[:, 5:7]-q[:, 3:5]
            for end in (0, -1):
                p = np.array(line[end])
                t = np.clip(((p-a)*way).sum(1)/np.maximum((way*way).sum(1), 1e-6), 0, 1)
                spots = a+way*t[:, None]
                far = np.hypot(*(spots-p).T)
                k = far.argmin() if len(far) else 0
                if not len(far) or far[k] >= 3:
                    ends.append("free")
                    continue
                broad, other = raw[int(q[k, 0])]
                if wet(spots[k], rail if broad == "road" else damp) and kind != "rail":   # two ways never meet on a bridge
                    dry = np.array([z for c, d in zip(other, other[1:]) for z in np.linspace(c, d, max(2, int(np.hypot(d[0]-c[0], d[1]-c[1])*2)), endpoint=False) if not wet(z, rail if broad == "road" else damp)] or [spots[k]])
                    own = list(line)
                    while len(own) > 4 and (wet(own[end]) or np.hypot(*(np.array(own[end])-spots[k])) < 2):
                        own.pop(end)
                    to = dry[np.hypot(*(dry-own[end]).T).argmin()]
                    if np.hypot(*(to-own[end])) < 16:
                        line = [tuple(to), *own] if end == 0 else [*own, tuple(to)]
                        ends.append("joins")
                        continue
                if far[k] > .05:
                    line = [tuple(spots[k]), *line] if end == 0 else [*line, tuple(spots[k])]
                ends.append("meets" if q[k, 1] and t[k] < .05 or q[k, 2] and t[k] > .95 else "joins")
            if kind == "trail":
                line = self.climb(self.climb(line, stairs)[::-1], stairs)[::-1]
            out.append((kind, line, ends))
        return out, stairs

    @cached_property
    def ways(self):
        out = {}
        for kind, line, _ in self.network[0]:
            near = self.beside(line, {"road": 2, "dirt": 1.5, "trail": 1.15, "rail": 1.05}[kind])
            out[kind] = out.get(kind, np.zeros_like(near)) | near
        return out

    @cached_property
    def land(self):
        ground = self.inside(self.plan["land"]) & ~self.inside(self.plan.get("bays", []))
        ragged = self.noise(5, 1)*.9+self.noise(11, 2)*.8
        edge = self.spread(ground, 1) & self.spread(~ground, 1)
        if self.plan.get("chart"):   # the sea map one flies over: its coasts are the real ones already
            return self.smooth(ground)
        # Every country is an island: only the plane leaves it.
        across, down = np.minimum(self.x, self.w-self.x), np.minimum(self.y, self.h-self.y)
        rim = 34-np.hypot(np.maximum(34-across, 0), np.maximum(34-down, 0))   # rounded corners
        bay = np.clip(17+self.noise(37, 12)*34+self.noise(15, 14)*12, 9, 28)
        for _, x, y in self.plan["places"]:   # no bay swallows a place
            bay = np.minimum(bay, 8+np.maximum(np.hypot(self.x-x, self.y-y)-9, 0)*.8)
        return self.smooth(np.where(edge, ground ^ (ragged > .33), ground) & (rim > bay+self.noise(6, 13)*4))

    @cached_property
    def fresh(self):
        water = self.inside(self.plan.get("lakes", []))
        for n, (width, points, *_) in enumerate(self.plan.get("rivers", [])):
            river = self.far(points) < width/2+self.noise(6, 3)*.7
            for x, y, line in self.springs.get(n, []):   # it begins thin and grows over twelve tiles
                at = np.s_[max(int(y)-17, 0):int(y)+18, max(int(x)-17, 0):int(x)+18]
                far = np.hypot(self.x[at][..., None]-line[:, 0], self.y[at][..., None]-line[:, 1])
                run, near = line[far.argmin(2), 2], far.min(2)
                river[at] &= (run >= 12) | (near < .8+(width/2-.8)*run/12)
                river[at] |= (run < 12) & (near < .8)
            water |= river
        return water & self.land

    @cached_property
    def springs(self):
        """For every river the ends that lie in open country, with the first stretch from there as (x, y, tiles from the end)."""
        out, rivers = {}, self.plan.get("rivers", [])
        lakes = self.spread(self.inside(self.plan.get("lakes", [])) | ~self.land, 2)
        for n, (width, points, *_) in enumerate(rivers):
            line = curve(points, False)
            for way in (line, line[::-1]):
                x, y = way[0]
                if not (4 < x < self.w-4 and 4 < y < self.h-4) or lakes[int(y), int(x)] or any(m != n and np.hypot(*(np.array(curve(q[1], False))-(x, y)).T).min() < q[0]/2+3 for m, q in enumerate(rivers)):
                    continue
                dense = np.array([q for a, b in zip(way, way[1:]) for q in np.linspace(a, b, max(2, int(np.hypot(b[0]-a[0], b[1]-a[1])*2)), endpoint=False)])
                run = np.concatenate([[0], np.cumsum(np.hypot(*np.diff(dense, axis=0).T))])
                keep = run < 15
                out.setdefault(n, []).append((x, y, np.column_stack([dense, run])[keep]))
        return out

    @cached_property
    def level(self):
        """Terraces above the sea."""
        rough = self.noise(7, 4)*1.1+self.noise(17, 5)*1.7+self.noise(3, 6)*.25
        high = np.zeros((self.h, self.w))
        for top, foot, points in self.plan.get("ridges", []):
            rise = 1-self.far(points)/foot
            high = np.maximum(high, np.where(rise > 0, top*np.maximum(rise, 0)**.85+rough*min(1.2, top/3), 0))
        for top, outline in self.plan.get("mesas", []):
            high = np.maximum(high, np.where(self.inside([outline]), top+.4, 0))
        for width, points, *kind in self.plan.get("rivers", []):
            if "falls" not in kind:
                high = np.minimum(high, np.maximum(0, (self.far(points)-width/2-1.5)*(3 if kind else .55)))
        for kind, points in self.plan["roads"]:
            if kind != "trail":
                high = np.minimum(high, np.maximum(0, (self.far(points)-3.5)*.8))
        calm = self.inside([o for _, o in self.plan.get("cities", [])]+self.plan.get("lakes", []))
        rocky = self.inside(self.plan.get("rocky", [])) & self.land
        high = np.where(rocky, np.maximum(high, 1.2), high)
        high[self.spread(calm, 3) | self.spread(~self.land, 2) & ~rocky] = 0
        out, below = np.zeros_like(high, int), self.land
        for k in range(1, int(high.max())+1):
            # Nothing narrower than five tiles stands up, and every terrace leaves a ledge before the next one.
            top = self.smooth(high >= k, 3) & ~self.spread(~below, 2 if k > 1 else 0)
            below = self.smooth(self.spread(~self.spread(~top, 2), 2) & top)
            out += below
        return out

    @cached_property
    def terraces(self):
        """For every height its walls, two tiles down and one to the right of the edge, as they are seen from the south-east, and its
        banks: an edge that runs north-east in small steps would show a splinter of rock at each, so one walks up there instead."""
        out = []
        for k in range(1, self.level.max()+1):
            top = self.level >= k
            east = top & ~self.moved(top, -1, 0)
            splinter = np.zeros_like(top)
            for x in np.nonzero(east.any(0))[0]:
                ys = np.nonzero(east[:, x])[0]
                for run in np.split(ys, np.nonzero(np.diff(ys) > 1)[0]+1):
                    below = run[-1]+1
                    if len(run) < 6 and below < self.h and x+1 < self.w and top[below, x] and top[below, x+1]:
                        splinter[run, x] = True
            swept = lambda m: (self.moved(m, 0, 1) | self.moved(m, 1, 1) | self.moved(m, 1, 2)) & ~top
            walls = swept(top & ~splinter)
            # A cliff faces us. Its sides run out within three tiles of the front; what only runs north is a slope.
            near = lambda a: np.logical_or.reduce([self.moved(walls, a, b) for b in (-2, -1, 0, 1, 2)])
            front = walls & near(2) & near(-2)
            for ys, xs in pieces(walls):
                if front[ys, xs].sum() < 9 or np.ptp(xs) < 6:
                    front[ys, xs] = False
            height, reach = front.astype("float32"), front
            for n in range(1, 4):
                further = self.spread(reach, 1) & walls
                height[further & ~reach] = 1-n/4
                reach = further
            out.append((reach, swept(top) & ~reach, height))
        return out

    @cached_property
    def sinking(self):
        """How much of its height every wall keeps: less at its sides, nothing where a way goes through."""
        cut, share = self.gaps, np.ones(self.land.shape, "float32")
        for n in (3, 2, 1):
            share[self.spread(cut, n)] = n/4
        share[cut] = 0
        return [height*share for _, _, height in self.terraces]

    @cached_property
    def gaps(self):
        """Where a trail crosses a wall from the side: the rock is cut away there, one walks through on the slope."""
        out = np.zeros_like(self.land)
        for x, y, dx, _, n in self.network[1]:
            if dx:
                out[max(y-2, 0):y+3, max(x-1, 0):x+n+1] = True
        return out

    @cached_property
    def red(self):
        """1 where the rock is red, 0 where it is grey: one colour for all walls that hang together, as most of the country round them is dry or not."""
        out = (self.arid > .3).astype("float32")
        for piece in pieces(self.spread(self.faces, 4)):
            out[piece] = self.arid[piece].mean() > .3
        return out

    @cached_property
    def faces(self):
        """Where a wall stands on the ground."""
        return np.logical_or.reduce([np.zeros_like(self.land)]+[walls for walls, *_ in self.terraces]) & self.land

    @cached_property
    def rise(self):
        """How high the ground lies, without the steps between the terraces."""
        out = np.pad(self.level.astype("float32"), 4, mode="edge")
        for axis in (0, 1):
            out = sum(np.roll(out, n, axis) for n in range(-3, 4))/7
        return out[4:-4, 4:-4]

    @cached_property
    def plots(self):
        """The fields as whole rectangles (x, y, wide, deep) in and round the outline that no way, water, wall or wood cuts into."""
        ways = {k: v for k, v in self.ways.items()}
        blocked = self.spread(self.fresh | self.faces | self.built, 1) | ways.pop("trail", np.zeros_like(self.land))
        for way in ways.values():
            blocked |= self.spread(way, 1)
        good = ((self.sown == FARM) | (self.sown == FIELD) & self.spread(self.sown == FARM, 6)) & ~blocked & (self.level == 0)
        out, todo = [], [(11*c-r*5 % 7, 7*r, 11, 7) for r in range(self.h//7+1) for c in range(self.w//11+2)]
        for x, y, w, d in todo:
            at = good[max(y, 0):y+d, max(x, 0):x+w]
            if at.size == w*d and at.all():
                out.append((x, y, w, d))
            elif at.any() and w*d > 24:
                half = w//2 if w > d else d//2
                todo += [(x, y, half, d), (x+half, y, w-half, d)] if w > d else [(x, y, w, half), (x, y+half, w, d-half)]
        return [q for q in out if q[2] > 3 and q[3] > 2]

    @cached_property
    def soil(self):
        """What grows or lies on the ground, also below water, walls and roads."""
        k = np.where(self.sown == FARM, FIELD, self.sown)
        for x, y, w, d in self.plots:
            k[y:y+d, x:x+w] = FARM
        return k

    @cached_property
    def sown(self):
        """The same before the farmland is laid out in plots."""
        p, b = self.plan, self.plan.get("biomes", {})
        k = np.where(self.land, FIELD, SEA)
        for name, code in (("farm", FARM), ("desert", DESERT), ("scrub", SCRUB), ("swamp", SWAMP), ("forest", FOREST), ("snow", SNOW)):
            area = self.inside(b.get(name, []))
            if name == "forest":
                area &= (self.noise(4, 7)+self.noise(9, 8)*.8 > -.32) & ~self.inside(p.get("clearings", []))
            k[area & self.land] = code
        for name, x, y in self.plan.get("summits", []):
            if name.startswith(("jp_fuji", "pico")):   # rubble all round its foot
                foot = np.zeros_like(self.land)
                self.shade(foot, name, x, y, .5)
                k[self.spread(foot, 3) & (self.noise(4, 7) > -.75) & self.land] = SNOW
        k[(self.level >= p.get("snowline", 9)) & self.land] = SNOW
        k[self.inside(b.get("beach", [])) & self.land & self.spread(~self.land, 3) & (self.level == 0)] = BEACH
        k[self.inside([o for _, o in p.get("cities", [])]) & self.land] = CITY
        k[~self.land & self.spread(self.land & ~self.inside(p.get("rocky", [])), 3)] = SHALLOW
        return k

    @cached_property
    def kind(self):
        k = self.soil.copy()
        k[self.fresh] = FRESH
        k[self.faces & ~self.fresh & ~self.gaps] = CLIFF
        wet, steps = np.isin(k, WET), np.zeros_like(self.faces)
        for x, y, dx, dy, n in self.network[1]:
            for q in range(n):
                steps[y+dy*q, x+dx*q] = True
        for name, code in (("rail", RAIL), ("trail", TRAIL), ("dirt", DIRT), ("road", ROAD)):
            way = self.ways.get(name)
            if way is not None:
                k = np.where(way, np.where(wet, BRIDGE, np.where(self.faces & ~self.gaps, np.where(steps, STEPS, CLIFF) if name == "trail" else code, code)), k)
        for points in self.plan.get("fords", []):
            if not (k[self.far(points) < 5] == BRIDGE).any():   # nobody wades beside a bridge
                k[(self.far(points) < 2) & wet] = FORD
        return k

    @cached_property
    def golden(self):
        return self.inside(self.plan.get("biomes", {}).get("prairie", []))

    @cached_property
    def arid(self):
        """From 0 to 1, how dry the country is round a tile."""
        dry = np.isin(self.soil, (DESERT, SCRUB)).astype("float32")
        for axis in (0, 1):
            total = np.cumsum(np.pad(dry, [(9, 8) if a == axis else (0, 0) for a in (0, 1)], mode="edge"), axis)
            dry = (np.take(total, range(16, 16+self.land.shape[axis]), axis)-np.take(total, range(self.land.shape[axis]), axis))/16
        return dry

    @cached_property
    def built(self):
        """The ground under the houses, three tiles deep, what a painted mountain covers and the foot of every landmark."""
        out = self.stands.copy()
        for name, x, y in self.plan.get("summits", []):
            self.shade(out, name, x, y)
        for _, x, y, wide, *_ in self.plan.get("builds", []):
            out[y-3:y, x:x+wide] = True
        return out

    @cached_property
    def stands(self):
        """The ground the landmarks stand on."""
        out = np.zeros((self.h, self.w), bool)
        for name, x, y, *_ in self.plan.get("marks", []):
            self.shade(out, name, x, y, .4)
        return out

    def shade(self, out, name, x, y, deep=9):
        """Mark the ground behind a picture; deep = how much of it from the foot up, in widths."""
        solid = np.asarray(Image.open(ROOT/f"assets/cidade/{name}.png").getchannel("A")) > 127
        solid = np.where(np.arange(len(solid))[:, None] > len(solid)-solid.shape[1]*deep, solid, False)
        ax, ay = json.loads((ROOT/"world/cidade.json").read_text())[name]["at"]
        v, u = np.nonzero(solid[::4, ::4])
        u, v = u*4-ax, v*4-ay
        dy = (v-u/8)*16/17   # back from the picture to the ground: u = dx-dy/2, v = dy+dx/8
        i, j = ((u+dy/2)/32+x).astype(int), (dy/32+y).astype(int)
        on = (i >= 0) & (j >= 0) & (i < self.w) & (j < self.h)
        out[j[on], i[on]] = True

    @cached_property
    def seen(self):
        """Where nothing tall may stand: before a bridge or steps, which it would hide, or on the brink and at the foot of a wall."""
        low = np.isin(self.kind, (BRIDGE, STEPS)) | self.stands
        low |= self.spread(low, 3) & np.isin(self.kind, (ROAD, DIRT, TRAIL))   # also the ends of a deck
        low |= self.kind == FARM
        out = self.spread(low, 2) | self.spread(self.faces, 1)
        for k in range(1, 6):
            for a in (-1, 0, 1, 2):
                out |= self.moved(low, k//2+a, k)
        return out

    @cached_property
    def dense(self):
        """Trees too close to walk between."""
        return (self.kind == FOREST) & (self.noise(3, 9)+self.noise(6, 10)*.9 > -.12) & ~self.spread(np.isin(self.kind, (*WET, ROAD, DIRT, RAIL, BRIDGE, FORD, TRAIL, STEPS, CITY)) | self.spread(self.built, 3), 1) & ~self.seen

    @cached_property
    def lone(self):
        """Single plants on open ground, more of them in some parts than in others; each takes the tile it stands on."""
        often = {DESERT: .13, SCRUB: .2, SWAMP: .22, FIELD: .05}
        near = np.isin(self.kind, (*WET, ROAD, DIRT, RAIL, BRIDGE, FORD, TRAIL, STEPS, CITY, CLIFF, FARM, BEACH)) | self.seen | self.spread(self.built, 2)
        for t in self.plan.get("things", [])+self.plan.get("places", []):
            near[max(int(t[2])-2, 0):int(t[2])+3, max(int(t[1])-2, 0):int(t[1])+3] = True
        open_ground, crowd = ~self.spread(near, 1), self.noise(7, 21)
        out = np.zeros_like(self.land)
        for b in range(self.h//2):
            for a in range(self.w//2):
                i, j = (int(v) for v in tree_spot(a, b))
                if open_ground[j, i] and dice(a, b, 9) < often.get(self.kind[j, i], 0)*(1+2.2*crowd[j, i]):
                    out[j, i] = True
        return out

    @cached_property
    def free(self):
        shut = self.inside([o for n, o in self.plan.get("cities", []) if n in self.plan.get("closed", [])]) & (self.kind == CITY)
        return ~np.isin(self.kind, (*WET, CLIFF, RAIL)) & ~self.dense & ~self.lone & ~self.built & ~shut & (self.level < self.plan.get("peak", 9))

    def reached(self, x, y):
        """Everything one can walk to from here."""
        seen = np.zeros_like(self.free)
        ys, xs = np.nonzero(self.free)
        i = np.argmin((xs-x)**2+(ys-y)**2)
        todo = [(int(xs[i]), int(ys[i]))]
        links = [((a, b), (c, d)) for _, _, *ends in self.plan.get("links", []) for a, b, c, d in (ends, ends[2:]+ends[:2])]
        seen[todo[0][1], todo[0][0]] = True
        for a, b in todo:
            for u, v in ((a+1, b), (a-1, b), (a, b+1), (a, b-1)):
                if 0 <= u < self.w and 0 <= v < self.h and self.free[v, u] and not seen[v, u]:
                    seen[v, u] = True
                    todo.append((u, v))
            for (x1, y1), (x2, y2) in links:
                if abs(a-x1) < 4 and abs(b-y1) < 4:
                    i = np.argmin((xs-x2)**2+(ys-y2)**2)
                    if not seen[ys[i], xs[i]]:
                        seen[ys[i], xs[i]] = True
                        todo.append((int(xs[i]), int(ys[i])))
        return seen

    def draw(self, to, k=4):
        ink = np.zeros((self.h, self.w, 3), "uint8")
        for code, rgb in INK.items():
            ink[self.kind == code] = rgb
        soft = (self.kind != CLIFF) & self.land & ~np.isin(self.kind, (*WET, ROAD, DIRT, TRAIL, RAIL, BRIDGE, STEPS))
        ink[soft] = np.clip(ink[soft]*(1+.07*np.minimum(self.level, 6)[soft])[:, None]+4*self.level[soft][:, None], 0, 255)
        ink[self.dense] = (44, 98, 58)
        im = Image.fromarray(ink).resize((self.w*k, self.h*k), Image.Resampling.NEAREST)
        d, font = ImageDraw.Draw(im, "RGBA"), ImageFont.load_default(size=15)
        for x in range(0, self.w, COLS):
            d.line((x*k, 0, x*k, self.h*k), fill=(255, 255, 255, 46))
        for y in range(0, self.h, ROWS):
            d.line((0, y*k, self.w*k, y*k), fill=(255, 255, 255, 46))
        for kind, name, *ends in self.plan.get("links", []):
            d.line([c*k for c in ends], fill=(255, 255, 255, 230) if kind == "ferry" else (30, 20, 30, 230), width=3)
        for what, x, y in self.plan.get("things", []):
            d.ellipse((x*k-6, y*k-6, x*k+6, y*k+6), fill=(230, 60, 90, 255), outline="white")
            d.text((x*k+9, y*k), what, font=font, fill=(255, 235, 170), anchor="lm", stroke_width=2, stroke_fill=(30, 20, 40))
        for name, x, y in [(n, *map(lambda c: sum(c)/len(c), zip(*o))) for n, o in self.plan.get("cities", [])]+self.plan.get("places", []):
            a, b, c, e = d.textbbox((x*k, y*k), name, font=font, anchor="mm")
            d.rectangle((a-4, b-3, c+4, e+3), fill=(20, 24, 40, 190))
            d.text((x*k, y*k), name, font=font, fill="white", anchor="mm")
        im.save(to)

    def report(self):
        n = self.land.sum()
        share = {t: round(100*float((self.kind == c).sum()/n)) for t, c in dict(field=FIELD, forest=FOREST, farm=FARM, desert=DESERT, scrub=SCRUB, snow=SNOW, city=CITY, beach=BEACH, fresh=FRESH, cliff=CLIFF).items()}
        seen = self.reached(*self.plan["places"][0][1:])
        lost = [q[0] for q in self.plan["places"] if not self.spread(seen, 4)[min(int(q[2]), self.h-1), min(int(q[1]), self.w-1)]]
        print(f"{self.w} x {self.h} tiles, land {100*n//self.land.size}%, on foot {int(seen.sum())} tiles = {100*seen.sum()//n}% of the land, highest terrace {self.level.max()}, {share}, cannot be reached: {lost}")


if __name__ == "__main__":
    land = Land(sys.argv[1])
    land.draw(sys.argv[2])
    land.report()
