"""Paints the sections of a land plan (terra.py) for the slanted camera of the streets.

Every mask is read from the plan of the whole country at the world position of the pixel, so two sections that touch
show the same coast, wall and road along their common edge, and the corners of a picture show the true land beyond it.
Painted pictures take the place of the tinted ones as soon as they exist: assets/chao/terra_REGION_KIND.png (ground, repeats),
assets/chao/rocha_REGION.png (cliff wall, 68 high, repeats) and the plants named in world/terra/plantas.json.
python3 country.py NAME OUT.png ACROSS DOWN [ACROSS DOWN ..] lays finished sections together as the player sees them."""
import hashlib, json, os, pickle, sys
from functools import cached_property, lru_cache
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw
import street
from terra import (BEACH, BRIDGE, CITY, COLS, DESERT, DIRT, FARM, FIELD, FORD, FOREST, FRESH, ROWS, SCRUB, SEA, SNOW, SWAMP, WET, Land, dice, pieces, tree_spot)

ROOT = Path(__file__).resolve().parent
T, S = 32, 8
W, H = COLS*T, ROWS*T
SIZE = W+H//2, H+W//S
M = 96             # painted beyond the picture on every side and cut away, so that walls, banks and shadows know what lies outside
FULL = SIZE[0]+2*M, SIZE[1]+2*M
WALL = 68          # picture pixels from the top of a terrace to its foot: two tiles down and one across
PIECES = 60        # a room holds 64 things that can stand in front of somebody
LAPS = 1088, 544   # after so much the leaning ground pictures repeat
# Ground of each kind: picture and what is done to its colours (hue turn, saturation, light).
GROUND = {
    "br": dict(field=("grass", -.012, .78, .97), forest=("grass", .02, .8, .7), farm=("grass", -.07, .85, 1.08), desert=("areia", -.045, 1.35, .88), scrub=("areia", .012, 1.45, .82),
               swamp=("river_parnaiba", .02, 1.1, .8), snow=("laje", 0, .2, 1.1), rock=((168, 100, 78), (106, 58, 62), (216, 148, 106))),
    "jp": dict(field=("grass", .03, .68, .92), forest=("grass", .06, .66, .64), farm=("grass", -.03, .85, 1.04), desert=("areia", 0, .8, .95), scrub=("grass", -.05, .6, 1),
               swamp=("grass", .03, .5, .66), snow=("areia", .47, .22, .985), rock=((133, 127, 140), (82, 77, 104), (180, 174, 176))),
    "us": dict(field=("grass", -.06, .62, 1.04), forest=("grass", .04, .62, .66), farm=("grass", -.12, .7, 1.14), desert=("areia", -.05, 1.3, .9), scrub=("areia", .02, 1.3, .82),
               swamp=("grass", .03, .5, .6), snow=("areia", .47, .22, .985), rock=((173, 94, 70), (108, 56, 62), (222, 146, 100))),
}
# Trodden earth, eight flat tones: body, sunlit, wheel track and its soft edge, shaded border in two steps, sunlit border, gravel.
WIDE = {"road": 2.15, "dirt": 1.5, "trail": 1.05, "rail": 1.2}   # half the width of a deck, in tiles
EARTH = {
    "br": ((207, 131, 89), (219, 148, 104), (184, 106, 69), (196, 119, 79), (124, 67, 44), (154, 86, 56), (227, 166, 125), (190, 160, 140)),
    "jp": ((190, 162, 126), (203, 176, 140), (166, 136, 104), (178, 149, 115), (98, 74, 62), (130, 100, 80), (217, 193, 157), (176, 168, 160)),
    "us": ((208, 164, 116), (220, 180, 132), (182, 136, 94), (195, 150, 105), (118, 78, 56), (150, 104, 74), (230, 194, 148), (188, 172, 154)),
}
INKED, WOOD = (59, 45, 49), ((181, 122, 80), (168, 110, 70), (190, 131, 88))
SHADE = np.array((.74, .71, .84), "float32")   # what a shadow leaves of red, green and blue: it turns violet


@lru_cache(maxsize=None)
def cloth(name, hue=0, strong=1, light=1):
    im = street.paving(name)
    if (hue, strong, light) != (0, 1, 1):
        h, s, v = im.convert("HSV").split()
        im = Image.merge("HSV", (h.point(lambda c: int(c+hue*256) % 256), s.point(lambda c: min(255, int(c*strong))), v.point(lambda c: min(255, int(c*light))))).convert("RGB")
    return np.asarray(im)


@lru_cache(maxsize=None)
def grain():
    """Noise that repeats every 512 pixels, in steps of two so that edges look drawn, from -.5 to .5."""
    rng, out = np.random.default_rng(7), np.zeros((256, 256), "float32")
    for cell, weight in ((4, .5), (8, .3), (32, .2)):
        n = 256//cell
        g = rng.random((n, n)).astype("float32")
        im = Image.fromarray(np.pad(g, 2, mode="wrap")).resize(((n+4)*cell,)*2, Image.Resampling.BICUBIC)
        out += weight*np.asarray(im)[2*cell:2*cell+256, 2*cell:2*cell+256]
    return (out-out.mean())/(out.max()-out.min())


@lru_cache(maxsize=2)
def country(name):
    return Land(name)


def region(name, across=0, down=0):
    mixed = country(name).plan.get("regions")   # the sea map shows three countries: a row of codes for every row of sections
    return mixed[down][across] if mixed else country(name).plan.get("region") or {"japao": "jp", "estados_unidos": "us", "brasil": "br"}[name]


@lru_cache(maxsize=None)
def plants():
    """{region: {forest|field|scrub|desert|swamp|bush: [[name, weight], ..]}} without those that are not painted yet."""
    book = street.book()
    return {r: {k: [q for q in v if q[0] in book] for k, v in kinds.items()} for r, kinds in json.loads((ROOT/"world/terra/plantas.json").read_text()).items()}


@lru_cache(maxsize=None)
def small(name):
    return street.art(name)


def around(mask, r):
    """How many points of the mask lie within r of each point, going on past the edge as it ends there."""
    n = 2*r+1
    m = np.pad(np.pad(mask, r, "edge").astype("int32"), ((1, 0), (1, 0))).cumsum(0).cumsum(1)
    return m[n:, n:]-m[:-n, n:]-m[n:, :-n]+m[:-n, :-n]


def crumbs(mask, size=8, least=11):
    """Pieces of the mask shorter than the margin M both ways: what a neighbour section calls a crumb is one here too."""
    h, w = mask.shape
    out = np.zeros((h//size, w//size), bool)
    for ys, xs in pieces(mask.reshape(h//size, size, w//size, size).any((1, 3))):
        out[ys, xs] = np.ptp(ys) < least and np.ptp(xs) < least
    return out.repeat(size, 0).repeat(size, 1)


class Section:
    def __init__(self, name, across, down):
        self.land, self.region = country(name), region(name, across, down)
        self.at, self.look = (across, down), GROUND[self.region]
        v, u = np.mgrid[-M:SIZE[1]+M, -M:SIZE[0]+M].astype("float32")
        x = (u-H/2+v/2)*(16/17)
        self.x, self.y = x+across*W, v-x/S+down*H
        self.u, self.v = u.astype(int)+across*W-down*H//2, v.astype(int)+across*W//S+down*H
        self.rough = self.noise(2)

    def noise(self, cell, wide=1):
        return grain()[(self.y.astype(int)//cell) % 256, (self.x.astype(int)//(cell*wide)) % 256]

    def soft(self, cell, wide=1):
        """The same noise without steps: for patches with round outlines."""
        g, x, y = grain(), self.x/(cell*wide), self.y/cell
        i, j = np.floor(x).astype(int), np.floor(y).astype(int)
        a, b = x-i, y-j
        q = [g[(j+n) % 256, (i+m) % 256] for n in (0, 1) for m in (0, 1)]
        return (q[0]*(1-a)+q[1]*a)*(1-b)+(q[2]*(1-a)+q[3]*a)*b

    def read(self, plan):
        """The value of a tile plan at every pixel, smooth between the middles of the tiles."""
        fx, fy = np.clip(self.x/T-.5, 0, self.land.w-1.001), np.clip(self.y/T-.5, 0, self.land.h-1.001)
        i, j = fx.astype(int), fy.astype(int)
        a, b = (fx-i).astype("float32"), (fy-j).astype("float32")
        p = plan.astype("float32")
        return (p[j, i]*(1-a)+p[j, i+1]*a)*(1-b)+(p[j+1, i]*(1-a)+p[j+1, i+1]*a)*b

    def cover(self, im, mask, name, *tone):
        p = cloth(name, *tone)
        im[mask] = p[self.v[mask] % p.shape[0], self.u[mask] % p.shape[1]]

    @staticmethod
    def shrunk(mask, n):
        """The mask without its outermost n pixels."""
        for _ in range(n//3):
            mask = mask & np.roll(mask, 3, 0) & np.roll(mask, -3, 0) & np.roll(mask, 3, 1) & np.roll(mask, -3, 1)
        n %= 3
        return mask & np.roll(mask, n, 0) & np.roll(mask, -n, 0) & np.roll(mask, n, 1) & np.roll(mask, -n, 1) if n else mask

    def ground(self, im, mask, kind):
        painted = f"terra_{self.region}_{kind}"
        if (ROOT/f"assets/chao/{painted}.png").exists():
            self.cover(im, mask, painted)
        else:
            self.cover(im, mask, *self.look[kind])

    def paint(self):
        """The ground of the section with everything that lies flat, and the shadows of the trees."""
        kind = self.land.soil
        im = np.zeros((*FULL[::-1], 3), "uint8")
        everywhere = np.ones(im.shape[:2], bool)
        self.ground(im, everywhere, "field")
        if self.land.golden.any():
            self.ground(im, self.read(self.land.golden)+self.noise(9, 4)*.6+self.rough*.3 > .5, "prairie")
        tufts = self.noise(3) > .1
        for name, code in (("scrub", SCRUB), ("forest", FOREST), ("desert", DESERT), ("swamp", SWAMP), ("snow", SNOW)):
            if not (kind == code).any():
                continue
            near = self.read(kind == code)+self.rough*.5
            self.ground(im, near > .5, name)
            if name != "snow":   # loose tufts of the one ground stand in the other
                self.ground(im, (near > .22) & (near <= .5) & tufts, name)
            if name == "snow":
                self.scree(im, near > .5)
        # Broad patches a shade lighter or darker keep large plains from looking like one sheet of paper.
        wide = self.soft(14, 1.4)+self.rough*.05
        im[wide > .16] = im[wide > .16]*np.array((.93, .94, .95))
        im[wide < -.18] = np.minimum(im[wide < -.18]*np.array((1.05, 1.04, 1.0)), 255)
        self.paddy = None
        self.furrows(im)
        bare = im.copy()
        self.cover(im, self.read(kind == CITY)+self.rough*.5 > .5, "dirt", 0, .75, .98)
        sand = self.read(kind == BEACH)+self.rough*.5
        self.cover(im, sand > .5, "areia")
        self.cover(im, (sand > .25) & (sand <= .5) & tufts, "areia")
        self.water(im)
        self.walls, self.foam = np.zeros(im.shape[:2], bool), []
        self.terraces(im)
        for name, x, y in self.land.plan.get("summits", []):
            u, v = self.across(x, y)
            art, (ax, ay) = small(name), street.book()[name]["at"]
            if -art.width < u-ax < FULL[0] and -art.height < v-ay < FULL[1]:
                under = Image.fromarray(im)
                self.put(under, name, u, v)
                im = np.array(under)
        self.earth(im)
        self.stairs(im)
        self.tree_shadows(im)
        self.paved(im, ~self.bed)
        out = Image.fromarray(im)
        self.spray(out)
        if self.paddy is not None:
            self.plant(out, bare)
        self.bridges(out)
        return out.crop((M, M, M+SIZE[0], M+SIZE[1]))

    def furrows(self, im):
        """Fields lie in whole plots with a ridge of earth round each; every plot has its own crop."""
        area, ripe = np.zeros(im.shape[:2], bool), np.zeros(im.shape[:2], bool)
        for x, y, w, d in self.land.plots:
            if not (self.x.min()-w*T < x*T < self.x.max() and self.y.min()-d*T < y*T < self.y.max()):
                continue
            corners = [self.across(*q) for q in ((x, y), (x+w, y), (x, y+d), (x+w, y+d))]
            at = np.s_[max(int(min(q[1] for q in corners))-1, 0):max(int(max(q[1] for q in corners))+2, 0), max(int(min(q[0] for q in corners))-1, 0):max(int(max(q[0] for q in corners))+2, 0)]
            u, v = self.x[at], self.y[at]
            deep = np.minimum.reduce([u-x*T, (x+w)*T-u, v-y*T, (y+d)*T-v])
            whole, inside, line, n = np.zeros_like(area), np.zeros_like(area), v.astype(int) % 16 < 9, int(dice(x, y, 51)*4)
            whole[at], inside[at] = deep > 0, deep >= 7
            self.cover(im, whole, "dirt", 0, .8, .92)
            rows = np.zeros_like(area)
            rows[at] = line
            if self.region == "jp":
                if n == 0:
                    self.cover(im, inside, "dirt", 0, .8, .8)
                    ripe |= inside
                else:
                    self.cover(im, inside, "river_poti", -.02, .34, 1.32)
                    brink = np.zeros_like(area)   # the ridge behind throws its shade on the water
                    brink[at] = (deep >= 7) & (v-y*T < 13)
                    im[brink] = im[brink]*SHADE
                area |= inside
            elif n == 3:
                self.ground(im, inside, "farm")
                self.tufts(im, inside, .5, "farm")
            else:
                self.cover(im, inside & rows, "grass", *((-.05, .75, .86), (-.11, .85, 1.02), (0, .7, .72))[n])
                self.cover(im, inside & ~rows, "dirt", 0, .9, .82)
            dark = np.zeros_like(area)
            dark[at] = (deep >= 5) & (deep < 7) | (deep > 0) & (deep < 1.5)
            im[dark] = im[dark]*SHADE
        if self.region == "jp" and area.any():
            self.paddy, self.ripe = area, ripe

    def water(self, im):
        land, kind = self.land, self.land.kind
        fresh = self.read((kind == FRESH) | ((kind == BRIDGE) | (kind == FORD)) & land.land)+self.rough*.25
        sea = self.read(~land.land)+self.rough*.25
        both = self.read(~land.land | (kind == FRESH) | (kind == BRIDGE) & land.land)+self.rough*.25
        sea = np.where((both > .5) & (fresh <= .5), np.maximum(sea, .6), sea)   # where a river meets the sea no bank lies between them
        self.cover(im, sea > .36, "areia", 0, 1.1, .86)
        self.brim = sea > .36
        self.cover(im, sea > .5, "river_mar", -.02, .62, 1.18)
        for steps, tone in ((2, (0, .85, 1.02)), (5, (.01, .95, .84))):
            self.cover(im, self.read(~land.spread(land.land, steps))+self.rough*.5 > .5, "river_mar", *tone)
        for low, high in ((.5, .535), (.66, .685)):
            im[(sea > low) & (sea < high)] = (236, 250, 248)
        bed = fresh > .5
        brown = self.region == "br" and self.at[0] < 5
        self.cover(im, (fresh > .3) & ~bed & (sea < .36) & (self.rough > -.2), "dirt", 0, .8, .8)
        self.cover(im, bed, "river_parnaiba" if brown else "river_poti")
        if brown:
            im[bed] = im[bed]*np.array((.9, 1.14, 1.2))
        middle = self.read(~land.spread(~land.fresh, 1))+self.rough*.5 > .5
        im[middle & bed] = im[middle & bed]*np.array((.8, .84, .9))
        # We look onto the bank at the far side and the left one: the water starts below it.
        # The near bank hides its own foot; the sides show a bevel, light where it faces the morning, dark where it does not.
        wet = bed | (sea > .5)
        far, left, right = bed & ~np.roll(wet, 13, 0), bed & ~np.roll(wet, 5, 1), bed & ~np.roll(wet, -4, 1)
        tone = EARTH[self.region]
        im[right], im[left], im[far] = tone[4], tone[3], tone[5]
        im[far & ~np.roll(bed, 7, 0)] = tone[2]
        im[bed & ~np.roll(wet, 2, 0)] = tone[4]
        flow = bed & ~far & ~left & ~right
        shore = [self.shrunk(flow | (sea > .5), n) for n in (2, 3, 10)]
        shoal = flow & ~shore[2]
        im[shoal] = np.minimum(im[shoal]*1.1+8, 255)
        im[flow & ~shore[0]] = im[flow & ~shore[0]]*.68
        glint = shore[0] & ~shore[1] & (self.noise(5, 2) > -.12)
        im[glint] = im[glint]*.3+np.array((196, 222, 222))*.7
        self.bed = bed | (sea > .5)
        if (kind == FORD).any():
            ford = self.read(kind == FORD)+self.rough*.5
            sand = im.copy()
            self.cover(sand, ford > .2, "areia", .02, .8, .9)
            for least, share in ((.2, .22), (.5, .24)):   # the bottom shows through, more so in the middle
                shoal = (ford > least) & bed
                im[shoal] = im[shoal]*(1-share)+sand[shoal]*share
            glint = (ford > .3) & bed & (abs(self.noise(3, 3)-.1) < .035)
            im[glint] = im[glint]*.4+np.array((222, 240, 238))*.6

    def terraces(self, im):
        land = self.land
        # Where a river keeps its height it drops over the wall.
        river = self.read(land.fresh) > .5
        im[:] = np.clip(im*(1+.05*self.read(self.land.rise))[..., None], 0, 255)
        base, rows = im.copy(), np.arange(FULL[1])[:, None]
        mid, dark, lit = (np.array(c, "float32") for c in self.look["rock"])
        # Red rock belongs to the dry country, grey rock to the rest.
        painted = [ROOT/f"assets/chao/rocha_{n}.png" for n in {"jp": ("grey",), "us": ("grey", "red"), "br": ("ochre",)}[self.region]]
        strips = [np.asarray(Image.open(p).convert("RGB")) for p in painted if p.exists()]
        if len(strips) == 2:
            dry = (self.read(land.red) > .5)[..., None]
            mid, dark = (np.where(dry, c, np.array(g, "float32")) for c, g in zip((mid, dark), GROUND["jp"]["rock"]))
        for k in range(1, int(land.level.max())+1):
            top = self.read(land.level >= k)+self.rough*.3 > .5
            if not top.any():
                continue
            self.ground(base, top & self.brim, "field")   # high ground has no beach
            last = np.maximum.accumulate(np.where(top, rows, -9999), 0)
            deep = rows-last
            high = WALL*np.clip(self.read(land.sinking[k-1]), 0, 1)
            high = np.where(high < 14, 0, high)
            wall = (deep > 0) & (deep <= high)
            if land.terraces[k-1][1].any():
                bank = wall & (self.read(land.terraces[k-1][1])+self.rough*.2 > .4)
                wall &= ~bank
                bank &= ~self.bed
                im[bank] = im[bank]*(.93+.07*np.clip(deep[bank]/WALL*1.5, 0, 1))[:, None]
            wall &= around(around(wall, 5) == 121, 16) > 0   # no splinters where a wall runs out
            wall &= ~crumbs(wall)
            beside = around(wall, 9) > 0
            side = np.zeros(FULL[::-1], "float32")
            side[:, 6:-6] = last[:, 12:]-last[:, :-12]
            side = np.clip(-side/20, 0, 1)
            if strips:
                rock = [s[np.clip(deep-1, 0, WALL-1), self.u % s.shape[1]] for s in strips]
                rock = (np.where(dry, rock[1], rock[0]) if len(rock) == 2 else rock[0])*(1-.3*side[..., None])
            else:
                # Broad slabs, each with its own light, a few ledges, a dark foot.
                bend = self.u+(self.noise(9)*26).astype(int)
                slab = (bend//37)*7919 % 11/11
                edge = bend % 37
                ledge = (deep+(bend//37)*13) % 31
                tone = np.clip(.72-deep/WALL*.45+(slab-.5)*.24-side*.38+(edge < 5)*.14-(edge > 34)*.34-(ledge > 28)*.2, 0, 1)
                tone = np.round(tone*4)/4
                rock = np.where(tone[..., None] < .5, dark+(mid-dark)*tone[..., None]*2, mid+(lit-mid)*(tone[..., None]-.5)*2)
            at = np.maximum(last, 0), np.arange(FULL[0])[None, :].repeat(FULL[1], 0)
            fall = wall & river[at]
            self.walls = self.walls & ~top | wall
            im[wall] = np.clip(rock[wall], 0, 255)
            foot = (deep > high) & (deep <= high+(10+self.rough*8)*high/WALL) & ~top & ~river & beside
            im[foot] = im[foot]*SHADE
            rubble = (deep > high-5) & (deep <= high+4) & (high > 20) & ~top & (self.noise(4) > .16) & ~river[at] & ~river & beside
            shadow = rubble & (deep > high+1)
            im[rubble] = np.broadcast_to(mid, im.shape)[rubble]
            im[shadow] = np.broadcast_to(dark, im.shape)[shadow]
            im[top] = base[top]
            grass = wall & (deep < 4+self.noise(3)*18) & ~fall
            im[grass] = np.clip(base[at][grass]*.82, 0, 255)
            rim = top & ~np.roll(top, -3, 0) & ~river & beside
            im[rim] = np.clip(im[rim]*1.16+10, 0, 255)
            self.falls(im, base, fall, last, river)

    def falls(self, im, base, fall, last, river):
        """A river drops over a wall in one level sheet, however the wall runs there, with foam and wet stones at its foot."""
        sheet, left = np.asarray(Image.open(ROOT/"assets/chao/cachoeira.png").convert("RGB")), fall.copy()
        while left.any():
            y, x = np.unravel_index(left.argmax(), left.shape)
            one = np.zeros_like(left)
            one[y, x] = True
            while True:
                more = one.copy()
                for way, axis in ((9, 0), (-9, 0), (9, 1), (-9, 1)):
                    more |= np.roll(one, way, axis)
                more = np.roll(more, 4, 1) | np.roll(more, -4, 1) | more
                more = (more & left) | one
                if (more == one).all():
                    break
                one = more
            left &= ~one
            cols = np.nonzero(one.any(0))[0]
            u = np.arange(cols.min(), cols.max()+1)
            if len(u) < 20:
                im[one] = sheet[np.clip(np.nonzero(one)[0]-last[one], 0, WALL-1), self.u[one] % sheet.shape[1]]
                continue
            lip = np.where(one, last, -9999).max(0)[cols]
            mid = u.mean()
            level = int(np.max(lip-(cols-mid)/S))
            # The river above keeps its own width: the sheet hangs where the water reaches the edge.
            span = np.arange(max(0, u[0]-40), min(FULL[0], u[-1]+41))
            edge = np.clip(level+((span-mid)/S).astype(int), 0, FULL[1]-1)
            wet = river[np.clip(edge+WALL//2, 0, FULL[1]-1), span] | river[edge, span]
            run = span[wet]
            if not len(run):
                continue
            a, b = int(run.min()), int(run.max())
            foot = int(edge[a-span[0]])+WALL, int(edge[b-span[0]])+WALL
            # Two terraces that end at one place are one fall: the sheet reaches down to the lower foot.
            same = [f for f in self.foam if f[0] < b and a < f[1] and abs(f[2]-foot[0]) < WALL*.7]
            if (a, b, *foot) in same:
                continue
            more = max([0]+[f[2]-foot[0] for f in same])
            self.foam = [f for f in self.foam if f not in same]+[(a, b, foot[0]+more, foot[1]+more)]
            for c in range(a, b+1):
                top, low = edge[c-span[0]], min(FULL[1], edge[c-span[0]]+WALL+more)
                above = one[:top, c] | (last[:top, c] > top-90) & (np.arange(top) > last[:top, c]) & (np.arange(top) <= last[:top, c]+WALL)
                im[:top, c][above] = base[:top, c][above]
                im[top:low, c] = sheet[np.arange(low-top)*WALL//(WALL+more), self.u[0, c] % sheet.shape[1]]

    def spray(self, out):
        """Foam along the foot of every fall, a wet stone at either end."""
        for u0, u1, v0, v1 in self.foam:
            spots, u = [], u0+10
            while u < u1-4:
                n = dice(int(self.u[0, u]), v0, 31)
                name = ("espuma_larga", "espuma_media", "espuma_pequena")[int(n*3)]
                spots.append((name, u, v0+(v1-v0)*(u-u0)//max(1, u1-u0)+5+int(n*17) % 5))
                u += int(street.book()[name]["wide"]*.8)
            spots += [("pedra_molhada", u0-2, v0+7), ("pedra_molhada_baixa", u1+3, v1+8)]
            for name, x, y in sorted(spots, key=lambda q: q[2]):
                self.put(out, name, x, y)

    @staticmethod
    def put(out, name, x, y):
        """A small thing that lies flat enough to be part of the ground."""
        im, (ax, ay) = small(name), street.book()[name]["at"]
        x, y = int(x)-ax, int(y)-ay
        if x > -im.width and y > -im.height and x < out.width and y < out.height:
            out.paste(im, (x, y), im)

    def plant(self, out, bare):
        """Rice stands in the plots of Japan plant by plant: young in the water, ripe on the drained ones."""
        clear = (np.asarray(out) == bare).all(2)   # where no road, river or wall came over the field
        x0, y0 = float(self.x.min()), float(self.y.min())
        spots = []
        for j in range(int(y0//17)-1, int(self.y.max()//17)+2):
            for i in range(int(x0//19)-1, int(self.x.max()//19)+2):
                x, y = i*19+(j % 2)*4+dice(i, j, 41)*4, j*17+dice(i, j, 42)*3
                u, v = x-self.at[0]*W, y-self.at[1]*H
                px, py = int(u+(H-v)/2)+M, int(v+u/S)+M
                if not (12 <= px < FULL[0]-12 and 12 <= py < FULL[1]-6):
                    continue
                if not (self.paddy[py-5:py+4, px-9:px+10].all() and clear[py-5:py+4, px-9:px+10].all()):
                    continue
                if self.ripe[py, px]:
                    name = "arroz_maduro_%d" % (1+int(dice(i, j, 43)*3))
                else:
                    name = "arroz_novo_%d" % (1+int(dice(i, j, 43)*5))
                spots.append((py, px, name))
        for py, px, name in sorted(spots):
            self.put(out, name, px, py)

    @cached_property
    def lines(self):
        """The ways near this picture: kind, whether the ends are free, and for every pixel the tiles to the middle, along the way and on to its end."""
        out, x, y = [], self.x/T, self.y/T
        for kind, line, ends in self.land.network[0]:
            far = [float(np.hypot(b[0]-a[0], b[1]-a[1])) for a, b in zip(line, line[1:])]
            d, side, run = (np.full(x.shape, v, "float32") for v in (9, 0, 0))
            for i, (a, b) in enumerate(zip(line, line[1:])):
                spots = [self.across(*p) for p in (a, b)]
                u0, u1 = (int(f(p[0] for p in spots))+s for f, s in ((min, -190), (max, 190)))
                v0, v1 = (int(f(p[1] for p in spots))+s for f, s in ((min, -150), (max, 150)))
                if far[i] == 0 or u1 <= 0 or v1 <= 0 or u0 >= FULL[0] or v0 >= FULL[1]:
                    continue
                at = np.s_[max(v0, 0):v1, max(u0, 0):u1]
                u, v = b[0]-a[0], b[1]-a[1]
                t = ((x[at]-a[0])*u+(y[at]-a[1])*v)/far[i]**2
                near = np.hypot(x[at]-a[0]-np.clip(t, 0, 1)*u, y[at]-a[1]-np.clip(t, 0, 1)*v)
                if i == 0 and ends[0] == "joins":   # what joins another way stops at its middle
                    near[t < 0] = 9
                if i == len(far)-1 and ends[1] == "joins":
                    near[t > 1] = 9
                new = near < d[at]
                d[at][new], side[at][new], run[at][new] = near[new], np.sign((x[at]-a[0])*v-(y[at]-a[1])*u)[new], (sum(far[:i])+np.clip(t, 0, 1)*far[i])[new]
            if d.min() < 4:
                left = np.full_like(d, 9)   # tiles to an end that leads nowhere
                for end, to in zip(ends, (run, sum(far)-run)):
                    if end == "free":
                        left[d < 9] = np.minimum(left, to)[d < 9]
                out.append(dict(kind=kind, d=d, side=side, run=run, left=left, salt=len(line)+int(line[0][0]*7)))
        return out

    @staticmethod
    def union(fields, k):
        """The distance to several things at once, with a round fillet where two of them meet."""
        out = np.full(FULL[::-1], 9, "float32")
        for f in fields:
            h = np.clip(.5+.5*(out-f)/k, 0, 1)
            out = out*(1-h)+f*h-k*h*(1-h)
        return out

    @cached_property
    def ends(self):
        """Pixels where a bridge begins or ends, and how far every pixel is from the nearest, in tiles."""
        near = np.full(FULL[::-1], 9, "float32")
        for _, _, spans in self.spans:
            for q in (spans[0], spans[-1]):
                near = np.minimum(near, np.hypot(self.x/T-q[0][0], self.y/T-q[0][1]))
        return near

    def earth(self, im):
        """Earth roads and trails as one network: flat clean tones, a shaded border above, a sunlit one below, wheel tracks and a crown of grass."""
        roads, trails, streets = ([q for q in self.lines if q["kind"] == k] for k in ("dirt", "trail", "road"))
        if not roads and not trails:
            return
        body, lit, rut, soft, dark, shade, sand, gravel = EARTH[self.region]
        paved = self.union([q["d"] for q in streets], 1.4)
        mouth = np.clip(1-(paved-1.9)/1.7, 0, 1)**2
        taper = lambda q, n: np.sqrt(np.clip(q["left"]/n, 0, 1))
        fields = [q["d"]-(1.16+.95*mouth)*taper(q, .8) for q in roads]+[q["d"]-(.5+.5*mouth)*taper(q, .5) for q in trails]
        pads = []
        for kind, half, spans in self.spans:   # firm ground under both ends of a bridge
            for (c, n, w), out in ((spans[0], -1), (spans[-1], 1)):
                on, by = ((self.x/T-c[0])*w[0]+(self.y/T-c[1])*w[1])*out, abs((self.x/T-c[0])*n[0]+(self.y/T-c[1])*n[1])
                if kind in ("dirt", "trail"):
                    pads.append(np.where(on > -2.5, np.hypot(np.maximum(on+.5, 0), np.maximum(by-half+.6, 0))-1.05, 9))
        edge = np.minimum(self.union(fields, .8), self.union(pads, .5))+self.soft(8)*.22+self.noise(3)*.05
        whole = edge < 0
        on = whole & ~self.walls & ~self.bed
        im[on] = body
        self.track = np.full(FULL[::-1], 9, "float32")
        if roads:
            tracks = self.union([q["d"] for q in roads], 1)
            self.track = abs(tracks-.72-self.soft(16)*.08)
            im[on & (tracks < .46+self.soft(9)*.2)] = lit   # what no wheel touches between the tracks
            fade = np.clip((self.ends-1.4)/1.4, 0, 1)*np.clip((.7-mouth)*4, 0, 1)
            im[on & (self.track < .2*fade)] = soft
            im[on & (self.track < .2*fade-.07)] = rut
            for n, q in enumerate(roads):
                others = np.min([p["d"] for m, p in enumerate(roads+trails) if m != n] or [np.full_like(edge, 9)], 0)
                swell = np.clip((np.sin(q["run"]*.43+q["salt"])+np.sin(q["run"]*.19+q["salt"]*2)*.7+1.15)*1.3, 0, 1)
                wide = (.34+self.soft(7)*.16)*np.minimum.reduce([swell, np.clip((others-1.5)/1.1, 0, 1), np.clip((self.ends-2.7)/1.2, 0, 1), np.clip(1-mouth*4, 0, 1), np.clip((q["left"]-1)/1.2, 0, 1)])
                crown = on & (q["d"] < wide-.03)
                dry = self.read(self.land.arid)+self.rough*.2 > .35
                self.ground(im, crown & ~dry, "field")   # grass between the tracks, but not in the desert
                crown &= ~dry
                foot = crown & ~np.roll(crown, -1, 0)
                im[foot] = im[foot]*.78
        # Borders: the turf above and to the left throws its shade on the road, the lower one catches the light.
        above = np.roll(whole, 1, 0) & np.roll(whole, 1, 1)
        im[on & ~(above & np.roll(whole, 3, 0) & np.roll(whole, 2, 1))] = shade
        im[on & ~above] = dark
        im[on & ~(np.roll(whole, -2, 0) & np.roll(whole, -2, 1)) & (self.noise(5) > -.2)] = sand
        apron = on & (paved < 2.36+self.noise(5)*.2)
        im[apron] = gravel
        im[apron & (self.noise(2) > .16)] = np.minimum(np.array(gravel)*1.14, 255)
        im[apron & (self.noise(2, 2) < -.2)] = np.array(gravel)*.86
        self.mouth = whole
        self.tufts(im, (edge > .06) & (edge < .5) & ~self.walls & ~self.bed & (paved > 2.4), .2)

    def stairs(self, im):
        """Steps cut into the walls, one tile wide, down the tiles that people walk: treads in the light, risers in the shade, a cheek on both sides."""
        mid, _, lit = (np.array(c, "float32") for c in self.look["rock"])
        tread, edge, riser, seam, cheek, ink = (tuple(np.clip(c, 0, 255).astype(int).tolist()) for c in (lit*.94, lit*1.06, mid*.86, mid*.7, mid*.64, mid*.36))
        out = Image.fromarray(im)
        pen = ImageDraw.Draw(out)
        for x, y, dx, dy, n in self.land.network[1]:
            u, v = self.across(x, y)
            if dx:   # from the side one walks through a gap
                continue
            if not (-300 < u < FULL[0]+300 and -300 < v < FULL[1]+300):
                continue
            # From half a tile above the first tile of the wall to its foot; along = down the stair, side = across it.
            at = lambda along, side: self.across(x+(along if dx else side), y+(side if dx else along))
            first, last = -.55, n+.12
            shade = Image.new("1", FULL)
            ImageDraw.Draw(shade).polygon([at(first+.3, 1), at(first+.3, 1.24), at(last, 1.24), at(last+.1, 0), at(last, 0)], fill=1)
            out.paste(Image.fromarray((np.asarray(out)*SHADE).astype("uint8")), mask=shade)
            pen = ImageDraw.Draw(out)
            for out_, tone in ((.13, ink), (.09, cheek)):
                pen.polygon([at(first, -out_), at(first, 1+out_), at(last, 1+out_), at(last, -out_)], fill=tone)
            steps = max(int(round((last-first)*3.4)), 3)
            for k in range(steps):
                a, b = first+(last-first)*k/steps, first+(last-first)*(k+1)/steps
                c = a+(b-a)*.52
                pen.polygon([at(a, 0), at(a, 1), at(c, 1), at(c, 0)], fill=tread)
                pen.polygon([at(c, 0), at(c, 1), at(b, 1), at(b, 0)], fill=riser)
                pen.line((at(a, 0), at(a, 1)), fill=edge)
                pen.line((at(b, 0), at(b, 1)), fill=seam)
        im[:] = np.asarray(out)

    def tufts(self, im, area, share, kind="field"):
        """Small drawn tufts of three blades each."""
        cell = 14
        i, j = self.u//cell, self.v//cell
        draw = area & (dice(i, j, 21) < share)
        a, b = self.u % cell-(3+dice(i, j, 22)*4).astype(int), self.v % cell-(5+dice(i, j, 23)*4).astype(int)
        blade = ((a == 0) & (b >= -2) | (a == 2) & (b >= -4) | (a == 4) & (b >= -1) | (a >= 0) & (a <= 4) & (b >= 1)) & (b <= 2)
        painted = np.zeros_like(im)
        self.ground(painted, blade & draw, kind)
        im[blade & draw] = painted[blade & draw]*np.where(((b >= 1) | (a == 4))[blade & draw][:, None], .62, .88)

    def scree(self, im, area):
        """High ground: bare rock and gravel with moss in the hollows. Snow lies on the painted summits only."""
        if (ROOT/f"assets/chao/terra_{self.region}_snow.png").exists():
            return
        mid, dark, lit = (np.array(c, "float32") for c in self.look["rock"])
        lie = self.noise(9, 2)+self.noise(3)*.35
        im[area] = mid*.6+lit*.4
        im[area & (lie > .1)] = lit*.8+mid*.2
        im[area & (lie < -.14)] = mid
        moss = area & (lie < -.05) & (self.noise(5) > .06)
        self.ground(im, moss, "scrub")
        chip = area & (self.noise(2) > .24)
        im[chip] = dark*.4+mid*.6

    def tree_shadows(self, im):
        shade = Image.new("1", FULL)
        d = ImageDraw.Draw(shade)
        for name, x, y, *_ in self.trees(beyond=6):
            wide = street.book()[name]["wide"]
            if street.book()[name]["kind"] == "mark":   # it brings its own patch of ground
                continue
            if street.book()[name]["kind"] == "building":
                for sides in (((wide, 0), (wide+30, -10), (wide+30, -street.DEEP), (wide, -street.DEEP)), ((0, 0), (wide, 0), (wide+4, 4), (3, 4))):
                    d.polygon([(x+M+a-b/2, y+M+a/S+b) for a, b in sides], fill=1)
                continue
            r = street.book()[name]["wide"]*.36
            d.ellipse((x+M+r*.5-r, y+M-r*.52, x+M+r*.5+r, y+M+r*.42), fill=1)
        dark = np.asarray(shade)
        im[dark] = im[dark]*SHADE

    def across(self, x, y):
        u, v = street.place(x*T-self.at[0]*W, y*T-self.at[1]*H, H)
        return u+M, v+M

    def paved(self, im, where):
        """Paved roads: gravel verge, white edge line, asphalt with the lanes worn a little darker, broken middle line."""
        streets = [q for q in self.lines if q["kind"] == "road"]
        if not streets:
            return
        d = self.union([q["d"] for q in streets], 1.4)
        open_ = getattr(self, "mouth", np.zeros(FULL[::-1], bool))
        verge = where & (d < 2.17+self.noise(4)*.08) & ~open_
        im[verge] = (168, 154, 142)
        im[verge & (self.noise(2) > .16)] = (190, 176, 162)
        im[verge & (self.noise(2, 2) < -.2)] = (146, 132, 122)
        on = where & (d < 2)
        self.cover(im, on, "road")
        lane = abs(abs(abs(d-1)-.42)) < .13
        im[on & lane & (d < 1.8)] = im[on & lane & (d < 1.8)]*.94
        im[on & (d > 1.965)] = INKED
        line = on & (d > 1.8) & (d < 1.9) & ~(open_ & (self.noise(3) > -.2))
        im[line] = (214, 208, 210)
        for n, q in enumerate(streets):
            others = np.min([p["d"] for m, p in enumerate(streets) if m != n] or [np.full_like(d, 9)], 0)
            im[where & (q["d"] < .055) & (q["run"] % 3 < 1.5) & (others > 2.3)] = (230, 217, 181)

    @cached_property
    def spans(self):
        """Every stretch of a way over water: (kind, half its width, [(middle, sideways, onwards), ..]) in steps of half a tile, one and a half tiles longer than the water on both sides."""
        out, wet = [], np.isin(self.land.kind, (*WET, BRIDGE))
        for n, (kind, way, _) in enumerate(self.land.network[0]):
            line = [q for a, b in zip(way, way[1:]) for q in np.linspace(a, b, max(2, int(round(np.hypot(b[0]-a[0], b[1]-a[1])*2))+1))[:-1]]+[np.array(way[-1])]
            half, over, middle = WIDE[kind], [], []
            for k, c in enumerate(line):   # water under any part of its width, not only under the middle
                a, b = line[max(k-2, 0)], line[min(k+2, len(line)-1)]
                w = (b-a)/max(np.hypot(*(b-a)), 1e-6)*half*.8
                under = [0 <= x < self.land.w and 0 <= y < self.land.h and wet[int(y), int(x)] for x, y in ((c[0]-w[1]*r, c[1]+w[0]*r) for r in (-1, 0, 1))]
                over.append(any(under))
                middle.append(under[1])
            over = [any(over[max(i-3, 0):i+4]) for i in range(len(line))]
            for m, (other, there, _) in enumerate(self.land.network[0]):   # where it runs into a broader way that one has the deck
                if m != n and other != "rail" != kind and (WIDE[other], -m) > (WIDE[kind], -n):
                    a, b = np.array(there[:-1]), np.array(there[1:])
                    for k in (k for k in range(len(line)) if over[k]):
                        t = np.clip(((line[k]-a)*(b-a)).sum(1)/np.maximum(((b-a)**2).sum(1), 1e-6), 0, 1)
                        over[k] = np.hypot(*(a+(b-a)*t[:, None]-line[k]).T).min() > WIDE[other]*.9
            i = 0
            while i < len(line):
                j = i
                while j < len(line) and over[j]:
                    j += 1
                if j-i > 1 and any(middle[i:j]):   # a way along the shore needs no deck
                    x, y = zip(*(self.across(*c) for c in line[i:j]))
                    if max(x) > -120 and min(x) < FULL[0]+120 and max(y) > -120 and min(y) < FULL[1]+120:
                        part = []
                        for k in range(i, j):
                            a, b = line[max(k-2, 0)], line[min(k+2, len(line)-1)]
                            w = (b-a)/max(np.hypot(*(b-a)), 1e-6)
                            part.append((line[k], np.array((-w[1], w[0])), w))
                        out.append((kind, half, part))
                i = max(j, i+1)
        return out

    def bridges(self, im):
        """Rails on their bed, then the bridges: beams on piles, planks across the way, a cross beam at both ends, posts and two rails."""
        for kind, line, _ in self.land.network[0]:
            if kind == "rail":
                self.railway(im, line)
        for kind, line, _ in self.land.network[0]:
            if kind == "rail":   # once more over the planks that another line has laid
                self.railway(im, line, None)
        self.rails = []   # (which pixels, [(x in the picture, line on the floor), ..]) of the rail on the near side of every bridge
        for kind, half, spans in self.spans:
            pen, wood = ImageDraw.Draw(im), kind in ("dirt", "trail")
            at = lambda k, r, lift=0: (lambda p: (p[0], p[1]-lift))(self.across(*(spans[k][0]+spans[k][1]*r)))
            n = len(spans)
            near, far = sorted((half, -half), key=lambda r: -at(n//2, r)[1])
            deck = [at(k, far) for k in range(n)]+[at(k, near) for k in reversed(range(n))]
            shape = Image.new("1", im.size)
            ImageDraw.Draw(shape).polygon(deck, fill=1)
            water = self.bed & ~np.asarray(shape)
            shadow, strip = np.zeros_like(water), np.zeros_like(water)
            shadow[24:, 10:] = np.asarray(shape)[:-24, :-10]
            strip[19:, 3:] = np.asarray(shape)[:-19, :-3]
            dim = np.asarray(im).copy()
            shadow = shadow & water | strip & ~self.bed & (self.union([q["d"] for q in self.lines], .5) > 2.2)
            dim[shadow] = dim[shadow]*SHADE*.92
            im.paste(Image.fromarray(dim))
            pen = ImageDraw.Draw(im)
            face, foot = ((125, 77, 50), (89, 52, 36)) if wood else ((150, 144, 150), (104, 98, 108))
            for k in range(2, n-2, 7):   # piles stand in the water with a ring around them
                x, y = map(int, at(k, near))
                if 0 <= x < FULL[0] and 0 <= y+26 < FULL[1] and self.bed[y+26, x]:
                    pen.ellipse((x-7, y+25, x+7, y+31), outline=(185, 206, 208))
                    pen.rectangle((x-3, y+8, x+3, y+28), fill=(107, 66, 44) if wood else (128, 122, 130), outline=INKED)
                    pen.line((x-2, y+9, x-2, y+27), fill=face)
            front = [at(k, near) for k in range(n)]
            pen.polygon(front+[(x, y+13) for x, y in reversed(front)], fill=foot, outline=INKED)
            pen.polygon(front+[(x, y+7) for x, y in reversed(front)], fill=face)
            pen.polygon(deck, fill=WOOD[0] if wood else (186, 180, 182), outline=INKED)
            if wood:
                for k in range(n-1):
                    for part in range(2):
                        c = [spans[k][0]+(spans[k+1][0]-spans[k][0])*(part+e)/2 for e in (0, 1)]
                        s = [spans[k][1]+(spans[k+1][1]-spans[k][1])*(part+e)/2 for e in (0, 1)]
                        q = [self.across(*(c[e]+s[e]*r)) for e, r in ((0, far), (1, far), (1, near), (0, near))]
                        pen.polygon(q, fill=WOOD[(k*2+part)*5 % 7 % 3])
                        pen.line((q[0], q[3]), fill=(125, 78, 50))
                        if part:
                            pen.line([(x+1, y) for x, y in (q[0], q[3])], fill=(202, 146, 102))
                        if dice(k, part, 31) < .3:   # here and there a plank is made of two
                            e = .25+dice(k, part, 32)*.5
                            pen.line([(a[0]+(b[0]-a[0])*e, a[1]+(b[1]-a[1])*e) for a, b in ((q[0], q[3]), (q[1], q[2]))], fill=(125, 78, 50))
            elif kind == "road":
                flat = np.asarray(im).copy()
                self.paved(flat, np.asarray(shape))
                kerb = np.asarray(shape) & (self.union([q["d"] for q in self.lines if q["kind"] == "road"], 1.4) > 1.9)
                flat[kerb] = (198, 192, 192)
                im.paste(Image.fromarray(flat))
                pen = ImageDraw.Draw(im)
            else:   # the same rails once more, now on the deck and without their bed
                for other, line, _ in self.land.network[0]:
                    if other == "rail":
                        self.railway(im, line, False)
                pen = ImageDraw.Draw(im)
            if wood:   # the shade of the far rail, and the beams that carry the ends
                pen.line([(x+2, y+3) for x, y in (at(k, far) for k in range(n))], fill=(140, 90, 60), width=3)
                for k in (0, n-1):
                    a, b = at(k, far), at(k, near)
                    sill = [(a[0]-4, a[1]), (a[0]+4, a[1]), (b[0]+4, b[1]), (b[0]-4, b[1])]
                    pen.rectangle((b[0]-4, b[1], b[0]+4, b[1]+16), fill=(104, 66, 46), outline=INKED)
                    pen.polygon(sill, fill=(152, 104, 70), outline=INKED)
                    pen.line([(a[0]-2, a[1]+1), (b[0]-2, b[1]-1)], fill=(202, 146, 102))
            post, light = ((125, 77, 50), (196, 136, 91)) if wood else ((150, 144, 150), (226, 220, 218))
            for r in (far, near):
                if r == near:
                    before = np.asarray(im).copy()
                r = r*.97
                rail = [at(k, r) for k in range(n)]
                for lift in (10, 19):
                    for shift, tone, wide in ((0, INKED, 5), (0, post, 3), (-1, light, 1)):
                        pen.line([(x, y-lift+shift) for x, y in rail], fill=tone, width=wide)
                for k in sorted({0, n-1, *range(0, n-2, 4)}):
                    x, y = map(int, rail[k])
                    pen.rectangle((x-3, y-24, x+2, y+1), fill=post, outline=INKED)
                    pen.line((x-2, y-23, x-2, y), fill=light)
                    pen.line((x-2, y-23, x+1, y-23), fill=light)

            for x, y in self.lanterns(kind, half, spans):
                pen.rectangle((x-4, y-5, x+3, y+4), fill=(200, 210, 206), outline=INKED)
                pen.rectangle((x+1, y-4, x+2, y+3), fill=(157, 170, 166))
                pen.polygon([(x-6, y-5), (x-1, y-10), (x+5, y-5)], fill=INKED)
            self.rails.append(((np.asarray(im) != before).any(2)[M:-M, M:-M], [(at(k, near)[0]-M, (spans[k][0]+spans[k][1]*near)[1]*T-self.at[1]*H) for k in range(n)]))

    def lanterns(self, kind, half, spans):
        """A light on the first post of the far rail and the last of the near one."""
        near, far = sorted((half*.97, -half*.97), key=lambda r: -self.across(*(spans[0][0]+spans[0][1]*r))[1])
        out = []
        for (c, n, _), r in ((spans[0], far), (spans[-1], near)):
            at = c+n*r
            if [at[0]//COLS, at[1]//ROWS] == list(self.at):   # the neighbour lists its own
                x, y = self.across(*at)
                out.append((int(x), int(y)-29))
        return out

    def lamps(self):
        """Lights of the section for the hours of the night: [x, y, radius] in the picture."""
        spots = [self.across(x+street.book()[name]["door"]/T, y-1.8) for name, x, y, *_ in self.land.plan.get("builds", []) if (x//COLS, y//ROWS) == self.at]
        spots += [p for kind, half, spans in self.spans for p in self.lanterns(kind, half, spans)]
        return [[x-M, y-M, 92] for x, y in spots if 0 <= x-M < SIZE[0] and 0 <= y-M < SIZE[1]][:12]

    def railway(self, im, line, ballast=True):
        """Ballast, sleepers and two rails."""
        pen, line = ImageDraw.Draw(im), [np.array(p) for p in line]
        dense = [q for a, b in zip(line, line[1:]) for q in np.linspace(a, b, max(2, int(round(np.hypot(*(b-a))*2))+1))[:-1]]+[line[-1]]
        part = []
        for k, c in enumerate(dense):
            a, b = dense[max(k-2, 0)], dense[min(k+2, len(dense)-1)]
            w = (b-a)/max(np.hypot(*(b-a)), 1e-6)
            part.append((k, c, np.array((-w[1], w[0])), w))
        near = [q for q in part if -60 < self.across(*q[1])[0] < FULL[0]+60 and -60 < self.across(*q[1])[1] < FULL[1]+60]
        for (i, c, n, _), (j, e, m, _) in zip(near, near[1:]):
            if ballast and j == i+1 and not self.bed[tuple(np.clip(np.array(self.across(*c)[::-1], int), 0, (FULL[1]-1, FULL[0]-1)))]:
                pen.polygon([self.across(*z) for z in (c-n*1.05, e-m*1.05, e+m*1.05, c+n*1.05)], fill=(142, 128, 122))
        for _, c, n, w in near if ballast is not None else ():
            pen.polygon([self.across(*z) for z in (c-n*.8, c+w*.2-n*.8, c+w*.2+n*.8, c+n*.8)], fill=(96, 66, 58))
        # Where a road crosses, planks lie between the rails.
        rail = self.union([q["d"] for q in self.lines if q["kind"] == "rail"], .1)
        ways = np.min([q["d"]-(2.1 if q["kind"] == "road" else 1.3 if q["kind"] == "dirt" else .7) for q in self.lines if q["kind"] != "rail"] or [np.full_like(rail, 9)], 0)
        cross = (ways < 0) & (rail < 1.12) & ~self.bed
        if cross.any() and ballast is not None:
            flat, board = np.asarray(im).copy(), np.minimum((rail*5).astype(int), 5)
            flat[cross] = np.array(WOOD)[(board*2) % 3][cross]
            flat[cross & (rail*5 % 1 < .17)] = (125, 78, 50)
            flat[cross & ((ways > -.05) | (rail > 1.08))] = (107, 76, 53)
            im.paste(Image.fromarray(flat))
            pen = ImageDraw.Draw(im)
        for r in (-.5, .5):
            for (i, c, n, _), (j, e, m, _) in zip(near, near[1:]):
                if j == i+1:
                    a, b = self.across(*(c+n*r)), self.across(*(e+m*r))
                    pen.line((a, b), fill=INKED, width=4)
                    pen.line((a, b), fill=(206, 206, 214), width=2)

    def floor(self):
        x, y = self.at[0]*COLS, self.at[1]*ROWS
        return self.land.free[y:y+ROWS, x:x+COLS].astype(int)

    @staticmethod
    def pick(choice, chance):
        """One of [[name, weight], ..], the heavier the likelier."""
        chance *= sum(w for _, w in choice)
        for name, weight in choice:
            chance -= weight
            if chance < 0:
                break
        return name

    def trees(self, beyond=0):
        """(name, x, y, line) in picture pixels: one tree at most in a square of two tiles. The wood is one for the whole
        country, so a tree at an edge belongs to one section only; beyond = so many tiles further on every side."""
        land, out, sorts = self.land, [], plants()[self.region]
        names = {FOREST: "forest", FIELD: "field", SCRUB: "scrub", DESERT: "desert", SWAMP: "swamp"}
        x0, y0 = self.at[0]*COLS, self.at[1]*ROWS
        for b in range((y0-beyond)//2, (y0+ROWS+beyond+1)//2):
            for a in range((x0-beyond)//2, (x0+COLS+beyond+1)//2):
                x, y = tree_spot(a, b)
                i, j = int(x), int(y)
                if not (0 <= i < land.w and 0 <= j < land.h) or not (x0-beyond <= i < x0+COLS+beyond and y0-beyond <= j < y0+ROWS+beyond) or not (land.dense[j, i] or land.lone[j, i]):
                    continue
                choice = sorts[names.get(land.soil[j, i], "forest")] or sorts["forest"]
                # Stands: one kind leads in every part of a wood, the others stand in between.
                name = self.pick(choice, dice(a//6, b//5, 3) if dice(a, b, 4) < .35 else dice(a, b, 5))
                px, py = street.place(x*T-self.at[0]*W, y*T-self.at[1]*H, H)
                out.append((name, int(px), int(py), y*T-self.at[1]*H))
                rim = j+2 < land.h and not land.dense[j+2, i]
                if rim and sorts["bush"] and dice(a, b, 6) < .75:
                    name = self.pick(sorts["bush"], dice(a, b, 7))
                    px, py = street.place((x+dice(a, b, 8)*2-1)*T-self.at[0]*W, (y+.7)*T-self.at[1]*H, H)
                    out.append((name, int(px), int(py), (y+.7)*T-self.at[1]*H))
        for name, x, y, wide, *_ in land.plan.get("builds", []):
            if x0-beyond-wide <= x < x0+COLS+beyond and y0-beyond <= y < y0+ROWS+beyond+4:
                px, py = street.place(x*T-self.at[0]*W, y*T-self.at[1]*H, H)
                out.append((name, int(px), int(py), y*T-self.at[1]*H))
        rock = {"jp": ("jp_rock_moss_large", "jp_rock_grey_cluster"), "us": ("us_rock_ochre_boulder", "us_rock_grey_stones"), "br": ("br_rock_red_large", "br_rock_red_cluster")}[self.region]
        springs = [(name, x+a, y+b) for q in land.springs.values() for x, y, _ in q for name, a, b in ((rock[0], -.2, -.3), (rock[1], .9, .5))]
        for name, x, y, *_ in land.plan.get("marks", [])+springs:
            if x0-beyond-4 <= x < x0+COLS+beyond+4 and y0-beyond <= y < y0+ROWS+beyond+4:
                px, py = street.place(x*T-self.at[0]*W, y*T-self.at[1]*H, H)
                out.append((name, int(px), int(py), y*T-self.at[1]*H))
        return sorted(out, key=lambda q: q[3])


def free_tile(land, i, j):
    return 0 <= i < land.w and 0 <= j < land.h and land.free[j, i]


def picture(section):
    """The finished picture of a section and what of it hides somebody who walks behind: trees are painted in, and those a
    walker can stand behind are given once more as pieces of the picture itself, so nothing can end up in the wrong order."""
    land, (a, d) = section.land, section.at
    im, wood = section.paint(), section.trees(beyond=7)
    owner = np.full(SIZE[::-1], -1, "int32")
    solid = {}
    for n, (name, x, y, line) in enumerate(wood):
        art, (ax, ay) = street.art(name), street.book()[name]["at"]
        im.paste(art, (x-ax, y-ay), art)
        if name not in solid:
            solid[name] = np.asarray(art.getchannel("A")) >= 128
        s, u, v = solid[name], x-ax, y-ay
        u0, v0, u1, v1 = max(u, 0), max(v, 0), min(u+s.shape[1], SIZE[0]), min(v+s.shape[0], SIZE[1])
        if u0 < u1 and v0 < v1:
            owner[v0:v1, u0:u1][s[v0-v:v1-v, u0-u:u1-u]] = n
    # The lowest line a walker can stand on who would cover this pixel, tile by tile.
    pixels, slices = np.asarray(im), []
    for n, (name, x, y, line) in enumerate(wood):
        if not (0 <= x-(H-line)/2 < W+T*2 and 0 <= line < H):
            continue
        high = street.book()[name]["at"][1]
        half = street.book()[name]["wide"]//2//T if street.book()[name]["kind"] == "building" else 0
        i, j = int((x-(H-line)/2)//T)+a*COLS+half, int(line//T)+d*ROWS
        box, seen = [SIZE[0], SIZE[1], 0, 0], False
        for t in range(j-high//T-2, j+1):
            for s in range(i-6-half, i+7+half):
                if not free_tile(land, s, t) or (t-d*ROWS)*T+14 >= line:
                    continue
                px, py = street.place((s-a*COLS)*T+16, (t-d*ROWS)*T+30, H)
                u0, v0, u1, v1 = max(int(px)-34, 0), max(int(py)-76, 0), min(int(px)+34, SIZE[0]), min(int(py)+24, SIZE[1])
                if u0 < u1 and v0 < v1 and (owner[v0:v1, u0:u1] == n).any():
                    seen, box = True, [min(box[0], u0), min(box[1], v0), max(box[2], u1), max(box[3], v1)]
        if seen:
            slices.append(([n], line, box))
    rails = []
    for mask, line in section.rails:
        for k in range(0, len(line)-1, 8):   # four tiles of rail at a time
            part = line[k:k+9]
            x0, x1 = int(min(x for x, _ in part))-(4 if k == 0 else 0), int(max(x for x, _ in part))+(5 if k+9 >= len(line) else 0)
            cut = np.zeros_like(mask)
            cut[:, max(x0, 0):max(x1, 0)] = mask[:, max(x0, 0):max(x1, 0)]
            low, high = min(y for _, y in part), max(y for _, y in part)
            if cut.any() and high > 0 and low < H and high-low < 3*T:   # a rail that runs north stands beside people, not before them
                rails.append((cut, int(high)))
    # Trees that stand in a row share one piece until the room has few enough.
    while len(slices)+len(rails) > PIECES:
        slices.sort(key=lambda q: (int(q[1])//40, q[2][0]))
        best = min(range(len(slices)-1), key=lambda k: abs(slices[k][1]-slices[k+1][1])*3+max(slices[k+1][2][0]-slices[k][2][2], 0))
        (m, l, p), (n, o, q) = slices[best], slices.pop(best+1)
        slices[best] = m+n, (l+o)/2, [min(p[0], q[0]), min(p[1], q[1]), max(p[2], q[2]), max(p[3], q[3])]
    out = []
    for names, line, (u0, v0, u1, v1) in slices:
        mask = np.isin(owner[v0:v1, u0:u1], names)
        piece = Image.fromarray(np.dstack([pixels[v0:v1, u0:u1], np.where(mask, 255, 0).astype("uint8")]), "RGBA")
        cut = piece.getchannel("A").getbbox()
        piece = piece.crop(cut)
        out.append(dict(image=piece, x=u0+cut[0], y=v0+cut[1], w=piece.width, h=piece.height, sort_y=int(line), sway=0, always_over=0, east=0))
    for mask, line in rails:
        whole = Image.fromarray(np.dstack([pixels, np.where(mask & (owner < 0), 255, 0).astype("uint8")]), "RGBA")
        cut = whole.getchannel("A").getbbox()
        if cut:
            piece = whole.crop(cut)
            out.append(dict(image=piece, x=cut[0], y=cut[1], w=piece.width, h=piece.height, sort_y=line, sway=0, always_over=0, east=0))
    return im, out


@lru_cache(maxsize=1)
def stamp():
    """Changes with everything a section is made of, except the plan itself."""
    files = [ROOT/"country.py", ROOT/"terra.py", ROOT/"world/terra/plantas.json", *sorted((ROOT/"assets/chao").glob("*.png")),
             *(ROOT/f"assets/cidade/{n}.png" for n in sorted({q[0] for r in plants().values() for v in r.values() for q in v} | {n for n, v in street.book().items() if v["kind"] in ("rock", "mark")} | {"jp_narita", "jp_trem", "us_terminal", "us_chicago_l"}))]
    book = street.book()
    return hashlib.sha256(b"".join(f.read_bytes() for f in files if f.exists())+repr(sorted((n, book[n]["at"]) for r in plants().values() for v in r.values() for n, _ in v)).encode()).digest()


def room(name, across, down):
    """What the composer needs of a section: picture, pieces in front, floor, lamps. Kept in build/terra until something it is made of changes."""
    key = hashlib.sha256(stamp()+(ROOT/f"world/terra/{name}.json").read_bytes()+f"{across} {down}".encode()).hexdigest()[:24]
    kept = ROOT/f"../build/terra/{name}_{across}_{down}_{key}.pickle"
    if kept.exists():
        return pickle.loads(kept.read_bytes())
    section = Section(name, across, down)
    bg, overlays = picture(section)
    out = dict(bg=bg, overlays=overlays, floor=section.floor().tolist(), lamps=section.lamps())
    kept.parent.mkdir(parents=True, exist_ok=True)
    for old in kept.parent.glob(f"{name}_{across}_{down}_*.pickle"):
        old.unlink()
    part = kept.with_suffix(f".{os.getpid()}")
    part.write_bytes(pickle.dumps(out))
    part.rename(kept)
    return out


def sections(name):
    """The sections worth a room: all with ground to stand on, and the water one can see from there."""
    land = country(name)
    walk = np.pad(land.free | bool(land.plan.get("chart")), 11)
    out = []
    for d in range(land.h//ROWS):
        for a in range(land.w//COLS):
            if walk[d*ROWS:(d+1)*ROWS+22, a*COLS:(a+1)*COLS+22].any():
                out.append((a, d))
    return out


def landmark(name, mark):
    """The talk entry of a landmark, named after the thing in the plan and where it lies there."""
    return f"marco_{region(name)}_{mark[4]*10:.0f}_{mark[5]*10:.0f}"


def rooms(name):
    """Write one room file per section, joined to its neighbours, and add new ones to the index."""
    land, code, sky = country(name), region(name), country(name).plan.get("chart", 0)
    known, index = set(sections(name)), json.loads((ROOT/"world/index.json").read_text())
    key = lambda a, d: f"ceu_{a}_{d}" if sky else f"terra_{code}_{a}_{d}"
    told = json.loads(words.read_text()) if (words := ROOT/f"world/terra/textos_{name}.json").exists() else {}
    spots = land.plan["places"]+[[n, *np.mean(o, 0)] for n, o in land.plan["cities"]]
    for a, d in sorted(known, key=lambda q: (q[1], q[0])):
        middle = (a+.5)*COLS, (d+.5)*ROWS
        near = min(spots, key=lambda s: np.hypot(s[1]-middle[0], s[2]-middle[1]))
        title = near[0].split(" (")[0]
        title = title.title() if title.isupper() else title
        here = land.free[d*ROWS:(d+1)*ROWS, a*COLS:(a+1)*COLS] & (not sky)
        ys, xs = np.nonzero(here)
        made = dict(key=key(a, d), pt=land.plan.get("pt", {}).get(near[0], title), en=title, w=W, h=H, indoor=0, wind=1, terra=[name, a, d], bounds=[0, 0, COLS, ROWS],
                    ground=[], doors=[], objects=[], lanes=[], zones=[], spots=[], region=code,
                    near={way: key(a+x, d+y) for way, x, y in (("N", 0, -1), ("S", 0, 1), ("W", -1, 0), ("E", 1, 0)) if (a+x, d+y) in known})
        for house, x, y, _, to in land.plan.get("builds", []):
            door = x+int(street.book()[house]["door"]//T)-1
            if (door//COLS, y//ROWS) == (a, d):   # the door is in the wall, whoever leaves stands before it
                made["doors"].append(dict(area=[door-a*COLS, y-1-d*ROWS, 2, 1], to=to[0], arrival=to[1:]))
        for mark in land.plan.get("marks", []):
            foot = np.zeros_like(land.land)
            land.shade(foot, *mark[:3], .4)
            v, u = np.nonzero(foot[d*ROWS:(d+1)*ROWS, a*COLS:(a+1)*COLS])
            if len(u) and (mark[1]//COLS, mark[2]//ROWS) == (a, d):
                made["spots"].append(dict(x=int(u.min()), y=int(v.min()), w=int(np.ptp(u))+1, h=int(np.ptp(v))+1, label=told[f"{mark[3]} {mark[4]} {mark[5]}"]["label"], nodes=[landmark(name, mark)]))
        if len(xs):
            i = np.argmin(np.hypot(xs-COLS/2, ys-ROWS/2))
            made["spawn"] = [int(xs[i]), int(ys[i]), 0]
        if sky:
            made["sky"] = 1
        (ROOT/f"world/rooms/{key(a, d)}.json").write_text(json.dumps(made, ensure_ascii=False, indent=0)+"\n")
        if key(a, d) not in index:
            index.append(key(a, d))
    (ROOT/"world/index.json").write_text(json.dumps(index, ensure_ascii=False, indent=0)+"\n")
    return len(known)


def show(name, places, to):
    """Sections side by side, cut to their own slanted shape: what the camera shows when it crosses an edge."""
    xs, ys = [a for a, _ in places], [b for _, b in places]
    x0, y0 = min(xs), min(ys)
    off = {p: ((p[0]-x0)*W-(p[1]-y0)*H//2+(max(ys)-y0)*H//2, (p[0]-x0)*W//S+(p[1]-y0)*H) for p in places}
    big = Image.new("RGB", (max(a for a, _ in off.values())+SIZE[0], max(b for _, b in off.values())+SIZE[1]), (12, 14, 20))
    trees = []
    for p in places:
        s = Section(name, *p)
        shape = Image.new("1", SIZE)
        ImageDraw.Draw(shape).polygon([street.place(x, y, H) for x, y in ((0, 0), (W, 0), (W, H), (0, H))], fill=1)
        big.paste(s.paint(), off[p], shape)
        trees += [(p[1]*H+line, n, x+off[p][0], y+off[p][1]) for n, x, y, line in s.trees()]
    for _, n, x, y in sorted(trees):
        art, (ax, ay) = street.art(n), street.book()[n]["at"]
        big.paste(art, (x-ax, y-ay), art)
    big.save(to)
    return big.size


if __name__ == "__main__":
    if sys.argv[2] == "rooms":
        sys.exit(print(rooms(sys.argv[1]), "rooms"))
    n = list(map(int, sys.argv[3:]))
    print(show(sys.argv[1], list(zip(n[::2], n[1::2])), sys.argv[2]))
