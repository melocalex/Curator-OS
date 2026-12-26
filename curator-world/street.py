"""Streets. The game keeps its square grid; the picture shows it from a high corner, in one fixed camera.

A map point (x, y) lands on the canvas at (x + (H-y)/2, y + x/8): a street falls one pixel for every eight,
a side wall runs two up for every one across, and what is upright stays upright. Every sprite is drawn for this
camera and placed by its anchor, the point where it touches the ground. Nothing is ever skewed or resized here."""
import colorsys
import json
import math
import random
from array import array
from functools import lru_cache
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw

ROOT = Path(__file__).resolve().parent
T, S = 32, 8
DEEP = 96  # How far a building reaches back from its front wall.
ROW = DEEP+190  # From one row of houses to the next: behind every house lies its yard.
WEST, NORTH = 18, 12  # Tiles of town drawn outside the map.
SHORE = ("areia", "deck")  # What lies between a town and its water.

SHADE = (38, 22, 54)
STONE, STONE_LIT, STONE_FACE, STONE_JOINT = (206, 194, 192), (232, 220, 212), (142, 128, 142), (104, 92, 110)
PAINT = (232, 224, 208)
INK = (44, 28, 38)


def place(x, y, h):
    return x+(h-y)/2, y+x/S


def canvas(w, h):
    up = lambda v: -(-v//T)*T
    return up(w+h//2), up(h+w//S)


@lru_cache(maxsize=None)
def book():
    found = json.loads((ROOT/"world/cidade.json").read_text())
    for base in EAVES:
        found.update({f"{base}/{wall}/{roof}": found[base] for wall in WALLS for roof in ROOFS})
    for model, paints in FLEET.items():
        found.update({f"carro_{model}_{way}/{paint}": found[f"carro_{model}_{way}"] for way in "ol" if f"carro_{model}_{way}" in found for paint in paints})
    return found


# How high the walls of a house go before its roof begins.
EAVES = {"casa_a": 77, "casa_a2": 75, "casa_b": 98, "casa_b2": 98, "casa_c": 86, "casa_c2": 89, "casa_d": 150, "casa_d2": 172, "casa_e": 80, "casa_e2": 80, "casa_h": 78,
         "casa_m1": 86, "casa_m2": 77, "casa_m3": 150, "casa_m4": 165, "casa_m5": 161, "casa_m6": 74, "casa_m7": 86, "casa_m8": 172, "casa_m9": 78, "casa_m10": 153,
         "casa_m11": 89, "casa_m12": 75,
         "jp_casa_a": 82, "jp_casa_b": 84, "jp_casa_c": 262, "jp_ramen": 84, "jp_konbini": 88, "jp_banho": 92,
         "us_casa_a": 80, "us_casa_b": 205, "us_casa_c": 90, "us_casa_d": 104, "us_gas": 96,
         "jp_casa_d": 92, "jp_casa_e": 96, "jp_casa_f": 150, "jp_casa_g": 86, "jp_casa_i": 92, "us_casa_e": 92, "us_casa_f": 150, "us_casa_g": 100, "us_casa_h": 88, "us_casa_i": 110}
# Terraces that end behind a parapet: their outline in the sprite, never painted with the walls. And houses whose roof keeps its own colour.
DECKS = {"us_casa_b": [(63, 10), (222, 31), (222, 40), (181, 112), (105, 103), (23, 92)]}
OWN_ROOF = {"us_casa_b", "us_casa_f", "us_casa_h"}
# Lit colour of every plaster in the drawings: hue from, hue to, strength from, strength to, darkest, and its strength and light in the sun.
PLASTER = {"a": (.075, .115, .5, 1, .5, .64, .99), "b": (.36, .585, .17, .62, .3, .2, .72), "c": (.54, .66, 0, .5, .5, .35, .91), "d": (.44, .54, .3, .6, .45, .4, .76),
           "e": (.88, 1.065, .44, .74, .28, .6, .9), "h": (.03, .1, .24, .4, .85, .31, .99), "i": (.8, 1, .14, .3, .55, .24, .96), "k": (.54, .66, 0, .62, .5, .35, .91),
           "A": (.08, .13, .16, .32, .55, .25, .95), "B": (.76, .92, .1, .2, .5, .2, .95), "C": (.03, .16, .05, .22, .5, .4, .84), "D": (.095, .125, .4, .7, .55, .55, .95),
           "E": (0, .085, .33, .62, .36, .5, .84), "G": (.93, 1.08, .26, .47, .4, .36, .96), "H": (.08, .12, .1, .22, .5, .15, .9),
           "J": (.06, .14, .1, .3, .5, .2, .84), "K": (.56, .66, .3, .55, .5, .42, .86), "L": (.05, .15, .03, .2, .55, .1, .98), "M": (.07, .14, .1, .32, .7, .2, .97), "N": (.47, .6, .08, .35, .45, .2, .86),
           "O": (.07, .13, .45, .75, .5, .62, .86), "P": (.06, .14, .08, .28, .7, .16, .98)}
MIXED = {"casa_h": "hi", "casa_c": "k", "casa_c2": "k", "casa_m4": "kd", "casa_m5": "acd", "casa_m8": "kd", "casa_m10": "acd", "casa_m9": "hc", "casa_m2": "ac", "casa_m12": "ac", "casa_m1": "k", "casa_m11": "k",
         "casa_m3": "dc", "casa_m6": "dc", "casa_m7": "dc",
         "jp_casa_a": "AB", "jp_casa_b": "", "jp_casa_c": "C", "jp_ramen": "A", "jp_konbini": "", "jp_banho": "A", "us_casa_a": "D", "us_casa_b": "E", "us_casa_c": "", "us_casa_d": "G", "us_gas": "H",
         "jp_casa_d": "J", "jp_casa_e": "K", "jp_casa_f": "L", "jp_casa_g": "", "jp_casa_i": "M", "us_casa_e": "N", "us_casa_f": "O", "us_casa_g": "P", "us_casa_h": "", "us_casa_i": ""}
WALLS = {"amarelo": (.115, .56, .98), "rosa": (.96, .34, .95), "azul": (.575, .40, .90), "verde": (.36, .32, .80), "branco": (.09, .10, .97), "salmao": (.035, .46, .96),
         "lilas": (.74, .26, .86), "tijolo": (.03, .58, .80), "turquesa": (.475, .42, .79), "creme": (.12, .30, .98), "ocre": (.09, .66, .88), "menta": (.43, .24, .92)}
# Houses that never wear every colour: brick, concrete and the quiet pastels of Japan.
PAINTS = {"us_casa_b": ("tijolo", "ocre", "creme", "salmao", "branco"), "jp_casa_a": ("branco", "creme", "menta", "salmao", "ocre", "azul"),
          "jp_casa_c": ("branco", "creme", "ocre", "menta"), "jp_ramen": ("branco", "creme", "ocre", "amarelo"), "jp_banho": ("branco", "creme", "menta"),
          "jp_casa_d": ("branco", "creme", "ocre", "menta"), "jp_casa_e": ("azul", "creme", "menta", "ocre", "branco"), "jp_casa_f": ("branco", "creme", "ocre"), "jp_casa_i": ("branco", "creme", "ocre", "menta"),
          "us_casa_f": ("tijolo", "ocre"), "us_casa_d": ("salmao", "rosa", "amarelo", "branco"), "us_casa_g": ("branco", "creme", "salmao", "rosa")}
# Cars: the body colour in the drawing, told like plaster, and the paints each model was sold in. The first car is the one the player drives.
BODY = {"corsa": (.54, .68, .58, 1, .2, .78, .82), "gol": (.54, .68, .58, 1, .2, .76, .8), "uno": (.54, .68, .58, 1, .2, .78, .78), "kombi": (.42, .56, .45, 1, .2, .72, .54),
        "onibus": (.53, .64, .45, 1, .3, .65, .66), "kei": (.41, .5, .2, .6, .35, .36, .75), "van_us": (.93, .995, .4, .7, .3, .56, .58), "picape_us": (.555, .64, .45, .75, .3, .65, .64)}
CAR_PAINTS = {"azul": (.6, .74, .8), "vermelho": (.99, .78, .88), "branco": (.1, .07, .97), "amarelo": (.125, .74, .97), "verde": (.4, .58, .6), "preto": (.66, .2, .34),
              "prata": (.6, .1, .84), "vinho": (.95, .66, .55), "laranja": (.06, .72, .93), "creme": (.11, .3, .94), "chumbo": (.6, .14, .52), "celeste": (.55, .4, .88), "petroleo": (.49, .72, .54)}
FLEET = {"corsa": ["prata", "vinho", "verde", "branco", "celeste"], "gol": ["branco", "azul", "vermelho", "amarelo", "chumbo", "petroleo"],
         "uno": ["vermelho", "branco", "verde", "preto", "azul", "laranja", "creme"], "kombi": ["petroleo", "laranja", "branco", "creme", "celeste", "vinho"],
         "ambulancia": ["branco"], "caminhao": ["vermelho"], "onibus": ["azul", "vermelho", "verde"],
         "kei": ["celeste", "branco", "vermelho", "prata"], "taxi_jp": ["amarelo"], "carga_jp": ["branco"], "onibus_jp": ["creme"],
         "taxi_us": ["amarelo"], "policia_us": ["branco"], "van_us": ["vinho", "branco", "petroleo"], "picape_us": ["azul", "vermelho", "preto"]}
ROOFS = {"barro": (0, 1, 1), "velho": (0, .86, .76), "palha": (.035, .66, 1), "vinho": (-.025, .92, .78), "cinza": (.05, .2, .86)}
GLAZED = {"barro": (0, 1, 1), "velho": (.03, .3, .95), "palha": (-.17, .8, .95), "vinho": (.42, .75, .95), "cinza": (0, .55, 1.12)}  # Japanese tiles are blue or grey.
# The dark old roofs of Japan take a colour of their own: hue, strength and how much lighter.
SOOTY = {"jp_casa_b", "jp_casa_e", "jp_casa_g", "jp_casa_i", "jp_ramen"}
SOOT = {"velho": (.585, .52, 1.3), "palha": (.41, .4, 1.25), "vinho": (.02, .5, 1.3), "cinza": (.075, .36, 1.35)}


def mix(paint, sun, lit, strong, light):
    """One paint in the light and shade of the drawing."""
    return paint[0], paint[1]*(strong/sun)**.7 if strong else paint[1], paint[2]*light/lit


def body(model, paint, r, g, b):
    """A colour of a car picture under another paint."""
    if model not in BODY:
        return r, g, b
    h0, h1, s0, s1, v0, sun, lit = BODY[model]
    hue, strong, light = colorsys.rgb_to_hsv(r/255, g/255, b/255)
    if not (h0 <= hue <= h1 and light >= v0 and (s0 <= strong <= s1 or model in ("corsa", "gol", "uno") and strong > .38 and light > .62)):
        return r, g, b
    hue, strong, light = mix(CAR_PAINTS[paint], sun, lit, max(strong, .03), light)
    return tuple(round(min(1, c)*255) for c in colorsys.hsv_to_rgb(hue, min(1, strong), min(1, light)))


def repaint(im, colour):
    """Every colour of a sprite through one function."""
    dots = array("I", im.tobytes())
    known = {}
    for dot in set(dots):
        r, g, b, a = array("I", [dot]).tobytes()
        known[dot] = array("I", bytes((*colour(r, g, b), a)))[0] if a else dot
    return Image.frombytes("RGBA", im.size, array("I", map(known.__getitem__, dots)).tobytes())


@lru_cache(maxsize=None)
def art(name):
    """A sprite, or a house with other plaster and other tiles: "casa_a/rosa/velho"."""
    base, *paint = name.split("/")
    im = Image.open(ROOT/f"assets/cidade/{base}.png").convert("RGBA")
    if not paint:
        return im
    if base.startswith("carro_"):
        return repaint(im, lambda *at: body(base[6:-2], paint[0], *at))
    (ax, ay), wide = book()[base]["at"], book()[base]["wide"]
    glazed = base.startswith("jp_")
    wall, roof = WALLS[paint[0]], (GLAZED if glazed else ROOFS)[paint[1]]
    plasters = [PLASTER[c] for c in MIXED.get(base, base[5])]

    def colour(r, g, b, up):
        hue, strong, light = colorsys.rgb_to_hsv(r/255, g/255, b/255)
        if up and base in SOOTY:
            if paint[1] not in SOOT or light > .72 or not (.48 < hue < .72 or strong < .15 or base == "jp_casa_e" and hue < .16 and strong < .36):
                return r, g, b
            hue, strong, light = SOOT[paint[1]][0], SOOT[paint[1]][1], light*SOOT[paint[1]][2]
        elif up:
            if base in OWN_ROOF or not (.5 < hue < .68 and strong > .3 if glazed else (hue < .08 or hue > .985) and strong >= .5):
                return r, g, b
            hue, strong, light = hue+roof[0], strong*roof[1], light*roof[2]
        else:
            for h0, h1, s0, s1, v0, sun, lit in plasters:
                if (h0 <= hue <= h1 or h0 <= hue+1 <= h1) and s0 <= strong <= s1 and light >= v0:
                    hue, strong, light = mix(wall, sun, lit, strong, light)
                    break
            else:
                return r, g, b
        return tuple(round(min(1, c)*255) for c in colorsys.hsv_to_rgb(hue % 1, min(1, strong), min(1, light)))

    walls, tiles = (repaint(im, lambda *at, up=up: colour(*at, up)) for up in (0, 1))
    above = Image.new("1", im.size)
    pen = ImageDraw.Draw(above)
    if base in DECKS:
        pen.polygon(DECKS[base], fill=1)
    for x in range(im.width if base not in DECKS else 0):
        eave = ay+(x-ax)/S-EAVES[base] if x <= ax+wide else ay+wide/S-(x-ax-wide)*1.9-EAVES[base]
        if eave > 0:
            pen.line((x, 0, x, math.ceil(eave)-1), fill=1)
    walls.paste(tiles, mask=above)
    return walls


@lru_cache(maxsize=None)
def paving(name):
    return Image.open(ROOT/f"assets/chao/{name}.png").convert("RGB")


class Ground:
    """The flat part of the picture. Everything is given in map pixels."""
    def __init__(self, w, h):
        self.h, self.size = h, canvas(w, h)
        self.im = Image.new("RGB", self.size)
        self.dark = Image.new("L", self.size)

    def corners(self, x0, y0, x1, y1):
        return [place(x, y, self.h) for x, y in ((x0, y0), (x1, y0), (x1, y1), (x0, y1))]

    def lay(self, name, x0, y0, x1, y1):
        """Cover a rectangle of the map with paving."""
        if x1 <= x0 or y1 <= y0:
            return
        mask = Image.new("1", self.size)
        ImageDraw.Draw(mask).polygon(self.corners(x0, y0, x1, y1), fill=1)
        box = mask.getbbox()
        if not box:
            return
        tile, sheet = paving(name), Image.new("RGB", self.size)
        for y in range(box[1]//tile.height*tile.height, box[3], tile.height):
            for x in range(box[0]//tile.width*tile.width, box[2], tile.width):
                sheet.paste(tile, (x, y))
        self.im.paste(sheet, mask=mask)

    def flat(self, colour, x0, y0, x1, y1):
        ImageDraw.Draw(self.im).polygon(self.corners(x0, y0, x1, y1), fill=colour)

    def cast(self, points):
        """Shade a patch of ground. Overlapping shadows do not add up."""
        ImageDraw.Draw(self.dark).polygon([place(x, y, self.h) for x, y in points], fill=92)

    def pool(self, x, y, rx, ry):
        from math import cos, sin
        self.cast([(x+rx*cos(i/3.82), y+ry*sin(i/3.82)) for i in range(24)])

    def wall(self, colour, x0, x1, y, low, high):
        """An upright face along the street, from low to high pixels above the ground."""
        (a, b), (c, d) = place(x0, y, self.h), place(x1, y, self.h)
        ImageDraw.Draw(self.im).polygon([(a, b-high), (c, d-high), (c, d-low), (a, b-low)], fill=colour)

    def parapet(self, x0, x1, y, near):
        """The rail of a bridge. The far one shows its inner side, the near one the edge of the deck above the water."""
        if near:
            self.wall((58, 66, 88), x0, x1, y, -30, 0)
            self.wall((112, 100, 118), x0, x1, y, -16, 0)
        self.wall(STONE_FACE, x0, x1, y, 0, 15)
        self.wall(STONE_LIT, x0, x1, y, 13, 18)
        self.wall(STONE_JOINT, x0, x1, y, 18, 19)
        for x in range(-(-x0//T)*T, x1, T):
            self.wall(STONE, x, x+7, y, 0, 21)
            self.wall(STONE_LIT, x-1, x+8, y, 20, 23)

    def mingle(self, name, x, y0, y1, rng):
        """Two rivers meet: tongues of one water run into the other."""
        for y in range(y0, y1, 5):
            self.lay(name, x, y, x+rng.choice((8, 14, 26, 44, 70)), y+rng.choice((3, 5)))

    def surf(self, x0, x1, y):
        """The sea washes up the sand."""
        from math import sin
        for x in range(x0, x1, 8):
            edge = y+round(9*sin(x/61)+5*sin(x/23))
            self.flat((222, 184, 130), x, edge-13, x+8, edge)
            for colour, a, b in (((104, 204, 214), 0, 26), ((240, 250, 246), 0, 5), ((160, 226, 228), 12, 15)):
                self.flat(colour, x, edge+a, x+8, edge+b)

    def shore(self, x, y0, y1):
        """The same where the beach lies to the east of the sea."""
        from math import sin
        for y in range(y0, y1, 8):
            edge = x+round(9*sin(y/61)+5*sin(y/23))
            for colour, a, b in (((222, 184, 130), 0, 13), ((104, 204, 214), -26, 0), ((240, 250, 246), -5, 0), ((160, 226, 228), -15, -12)):
                self.flat(colour, edge+a, y, edge+b, y+8)

    def quay(self, x, y0, y1):
        """The land ends in a stone wall; we look at its east face."""
        for colour, a, b in (((70, 62, 80), 14, 20), (STONE_FACE, 0, 16)):
            (p, q), (u, v) = place(x, y0, self.h), place(x, y1, self.h)
            ImageDraw.Draw(self.im).polygon([(p, q+a), (u, v+a), (u, v+b), (p, q+b)], fill=colour)
        for y in range(-(-y0//T)*T, y1, T):
            p, q = place(x, y, self.h)
            ImageDraw.Draw(self.im).line((p, q, p, q+15), fill=STONE_JOINT)
        self.flat(STONE, x-7, y0, x, y1)
        self.flat(STONE_LIT, x-7, y0, x-5, y1)

    def stilts(self, x0, y0, x1, y1):
        """What holds a wooden deck above the water, seen from the south and from the east."""
        pen = ImageDraw.Draw(self.im)
        beam, post = (92, 52, 40), (66, 38, 38)
        for x in range(x0+6, x1, 2*T):
            self.wall(post, x, x+8, y1, -34, 0)
        for y in range(y0+2*T, y1+1, 2*T):
            p, q = place(x1, y, self.h)
            pen.polygon([(p-8, q), (p, q), (p, q+30), (p-8, q+30)], fill=post)
        self.wall(beam, x0, x1, y1, -10, 0)
        (p, q), (u, v) = place(x1, y0, self.h), place(x1, y1, self.h)
        pen.polygon([(p, q), (u, v), (u, v+10), (p, q+10)], fill=beam)

    def canal(self, x0, y0, x1, y1, west, east):
        """The stone walls of a canal. We see the face of the north one and of the west one, and the tops of the others."""
        self.wall((70, 62, 80), x0, x1, y0, -20, 0)
        self.wall(STONE_FACE, x0, x1, y0, -16, 0)
        for x in range(-(-x0//T)*T, x1, T):
            self.wall(STONE_JOINT, x, x+1, y0, -16, 0)
        if west:
            self.quay(x0, y0, y1)
        if east:
            self.flat(STONE, x1, y0, x1+7, y1)
        a, b = x0-7*west, x1+7*east
        self.flat(STONE, a, y0-7, b, y0)
        self.flat(STONE_LIT, a, y0-7, b, y0-5)
        self.flat(STONE_LIT, a, y1, b, y1+3)
        self.flat(STONE, a, y1+3, b, y1+8)

    def rail(self, x, y0, y1):
        """The side of a small bridge, along the way it crosses."""
        pen = ImageDraw.Draw(self.im)
        (p, q), (u, v) = place(x, y0, self.h), place(x, y1, self.h)
        for colour, a, b in ((STONE_FACE, 0, 13), (STONE_LIT, 12, 16), (STONE_JOINT, 16, 17)):
            pen.polygon([(p, q-a), (u, v-a), (u, v-b), (p, q-b)], fill=colour)
        for y in range(y1, y0-1, -(y1-y0)//2):
            self.wall(STONE, x-5, x+5, y, 0, 20)
            self.wall(STONE_LIT, x-6, x+6, y, 19, 22)

    def stripe(self, x0, y0, x1, y1):
        """A painted line, five pixels wide, along the street or across it."""
        self.flat(PAINT, x0-(2 if x0 == x1 else 0), y0-(2 if y0 == y1 else 0), x1+(3 if x0 == x1 else 0), y1+(2 if y0 == y1 else 0))

    def court(self, x0, y0, x1, y1):
        """The lines of a street basketball court, the baskets to the west and to the east."""
        from math import cos, sin
        a, b, c, d, mid, key, deep = x0+14, y0+14, x1-14, y1-14, (y0+y1)//2, (y1-y0)//6, (x1-x0)//4
        for line in ((a, b, c, b), (a, d, c, d), (a, b, a, d), (c, b, c, d), ((a+c)//2, b, (a+c)//2, d),
                     (a, mid-key, a+deep, mid-key), (a, mid+key, a+deep, mid+key), (a+deep, mid-key, a+deep, mid+key),
                     (c-deep, mid-key, c, mid-key), (c-deep, mid+key, c, mid+key), (c-deep, mid-key, c-deep, mid+key)):
            self.stripe(*line)
        ring = [place((a+c)/2+key*.9*cos(i/8), mid+key*.9*sin(i/8), self.h) for i in range(51)]
        ImageDraw.Draw(self.im).line(ring, fill=PAINT, width=3)

    def bays(self, x0, y0, x1, y1):
        """Parking spaces along both sides of a lot, the way through in the middle."""
        for y, z in ((y0+8, y0+2*T), (y1-2*T, y1-8)) if y1-y0 >= 6*T else ((y0+8, y0+2*T),):
            for x in range(x0+T, x1, 5*T):
                self.stripe(x, y, x, z)

    def finish(self):
        return Image.composite(Image.new("RGB", self.size, SHADE), self.im, self.dark)


def free(a, b, holes):
    """What is left of the stretch a..b once the holes are taken out."""
    left = [(a, b)]
    for p, q in holes:
        left = [(u, v) for x, y in left for u, v in ((x, min(y, p)), (max(x, q), y)) if v > u]
    return left


def kerbs(g, roads):
    """Stone along every edge of the asphalt. We see the face of the kerbs across the road and on its left."""
    for i, (x0, y0, x1, y1) in enumerate(roads):
        others = [r for j, r in enumerate(roads) if j != i]
        rows = lambda y: [(r[0], r[2]) for r in others if r[1] <= y < r[3]]
        cols = lambda x: [(r[1], r[3]) for r in others if r[0] <= x < r[2]]
        for a, b in free(x0, x1, rows(y1+1)):  # near side: only its top
            g.flat(STONE_JOINT, a, y1-1, b, y1+1)
            g.flat(STONE_LIT, a, y1+1, b, y1+3)
            g.flat(STONE, a, y1+3, b, y1+7)
            g.flat((178, 140, 122), a, y1+7, b, y1+8)
            for x in range(-(-a//T)*T, b, T):
                g.flat(STONE_JOINT, x, y1+1, x+1, y1+7)
        for a, b in free(x0, x1, rows(y0-1)):  # far side: top and face
            g.flat((178, 140, 122), a, y0-7, b, y0-6)
            g.flat(STONE_LIT, a, y0-6, b, y0-1)
            g.flat(STONE_FACE, a, y0-1, b, y0+5)
            g.flat((70, 62, 80), a, y0+5, b, y0+8)
            for x in range(-(-a//T)*T, b, T):
                g.flat(STONE_JOINT, x, y0-6, x+1, y0+5)
        for a, b in free(y0, y1, cols(x0-1)):  # left side: top and face
            g.flat(STONE_LIT, x0-6, a, x0-1, b)
            g.flat(STONE_FACE, x0-1, a, x0+4, b)
            g.flat((70, 62, 80), x0+4, a, x0+7, b)
            for y in range(-(-a//T)*T, b, T):
                g.flat(STONE_JOINT, x0-6, y, x0+4, y+1)
        for a, b in free(y0, y1, cols(x1+1)):  # right side: only its top
            g.flat(STONE_JOINT, x1-1, a, x1+1, b)
            g.flat(STONE, x1+1, a, x1+6, b)
            for y in range(-(-a//T)*T, b, T):
                g.flat(STONE_JOINT, x1+1, y, x1+6, y+1)


def join(rects):
    """Pieces of the same street that touch side by side become one."""
    joined = []
    for r in sorted(rects):
        for i, s in enumerate(joined):
            if s[1] == r[1] and s[3] == r[3] and s[2] == r[0]:
                joined[i] = (s[0], s[1], r[2], s[3])
                break
        else:
            joined.append(r)
    return joined


def markings(g, roads, crossings):
    """Dashes along the middle, a thin line near the kerbs, drains, and crosswalks with bars along the street."""
    crossings = join(crossings)
    wide = [r for r in roads if r[2]-r[0] > r[3]-r[1]]
    tall = [r for r in roads if r[2]-r[0] <= r[3]-r[1]]
    for x0, y0, x1, y1 in wide:
        if y1-y0 < 3*T:
            continue
        cut = [(c[0]-20, c[2]+20) for c in crossings if c[1] < y1 and c[3] > y0]
        mouth = [(r[0]-8, r[2]+8) for r in tall if r[1] <= y1 and r[3] >= y0]
        for x in range(-(-x0//96)*96, x1, 96):
            if x+44 <= x1 and not any(a < x+44 and x < b for a, b in cut):
                g.flat(PAINT, x, (y0+y1)//2-2, x+44, (y0+y1)//2+3)
        for y in (y0+15, y1-9):
            for a, b in free(x0, x1, cut+mouth):
                g.flat((132, 124, 134), a, y, b, y+2)
        for x in range(-(-(x0+150)//320)*320+70, x1-60, 320):
            if not any(a-30 < x+44 and x < b+30 for a, b in cut+mouth):
                g.flat(INK, x, y0+4, x+44, y0+17)
                for i in range(x+3, x+42, 6):
                    g.flat((124, 114, 128), i, y0+6, i+3, y0+15)
    for x0, y0, x1, y1 in tall:
        if x1-x0 < 3*T:
            continue
        cut = [(c[1]-14, c[3]+14) for c in crossings if c[0] < x1 and c[2] > x0]+[(r[1]-6, r[3]+6) for r in wide if r[0] <= x0 and x1 <= r[2]]
        for y in range(-(-y0//72)*72, y1, 72):
            if not any(a < y+34 and y < b for a, b in cut):
                g.flat(PAINT, (x0+x1)//2-2, y, (x0+x1)//2+2, y+34)
    for x0, y0, x1, y1 in crossings:
        inside = next((r for r in roads if r[0] < x1 and x0 < r[2] and r[1] < y1 and y0 < r[3]), None)
        if not inside:  # Its road turned away before it came here.
            continue
        if x1-x0 < y1-y0:  # Across a street: bars along the street.
            for y in range(max(y0, inside[1])+13, min(y1, inside[3])-8, 19):
                g.flat(PAINT, x0+2, y, x1-2, y+10)
        elif y1-y0 >= 3*T and inside in wide:  # Wider than the street is deep: people cross from corner to corner too.
            band, a, b = 3*T//2, x0+2*T+8, x1-2*T-8
            way = lambda y: (b-a-band)*(y-y0)/(y1-y0)
            for y in range(max(y0, inside[1])+13, min(y1, inside[3])-8, 19):
                for p, q in ((x0+2, x0+2), (x1-2*T+2, x1-2*T+2), (a+way(y), a+way(y+10)), (b-band-way(y), b-band-way(y+10))):
                    long = band if p != q else 2*T-4
                    ImageDraw.Draw(g.im).polygon([place(u, v, g.h) for u, v in ((p, y), (p+long, y), (q+long, y+10), (q, y+10))], fill=PAINT)
        else:
            for x in range(max(x0, inside[0])+10, min(x1, inside[2])-8, 18):
                g.flat(PAINT, x, y0+3, x+9, y1-3)


def bed(g, x0, y0, x1, y1):
    """A lawn inside a low stone rim."""
    g.flat(STONE_FACE, x0, y0+2, x1, y1+5)
    g.flat(STONE_JOINT, x0, y1+5, x1, y1+7)
    g.flat(STONE, x0, y0, x1, y1)
    g.flat(STONE_LIT, x0, y0, x1, y0+2)
    g.flat((74, 104, 48), x0+6, y0+6, x1-6, y1-6)
    g.lay("grass", x0+7, y0+10, x1-7, y1-6)


def pit(g, x, y):
    """The square hole a street tree stands in."""
    g.flat(STONE_JOINT, x-25, y-19, x+25, y+17)
    g.flat(STONE, x-24, y-18, x+24, y+15)
    g.flat(STONE_LIT, x-24, y-18, x+24, y-16)
    g.flat((96, 60, 48), x-19, y-13, x+19, y+11)
    g.flat((126, 82, 58), x-17, y-9, x+19, y+11)


def mat(g, x, y):
    """A doormat marks every door that opens."""
    g.flat((92, 40, 40), x-23, y+3, x+23, y+19)
    g.flat((190, 74, 52), x-21, y+5, x+21, y+17)
    g.flat((236, 176, 92), x-17, y+8, x+17, y+9)
    g.flat((236, 176, 92), x-17, y+13, x+17, y+14)


# What stands in for each old prop. Generic houses are dealt by width.
HOUSES = {5: ["casa_h", "casa_m9"], 7: ["casa_e", "casa_e2"], 8: ["casa_b2", "casa_b"],
          6: ["casa_a", "casa_a2", "casa_c", "casa_c2", "casa_d", "casa_d2", *(f"casa_m{i}" for i in (1, 2, 3, 4, 5, 6, 7, 8, 10, 11, 12))]}
PLAIN = {"azulejos", "turquesa", "rosa", "varanda", "azul", "muro_flor", "sobrado", "portao", "ocre", "cobogo", "vizinho"}
STREET_TREES = ["oiti", "ipe_rosa", "ipe_amarelo", "flamboyant", "ipe_roxo", "cajueiro", "ipe_branco"]
TREES = {"mango_tree": ["mangueira"], "faveira_tree": STREET_TREES, "palm": ["coqueiro", "carnauba"], "banana": ["bananeira"]}
PLANTS = ["hibisco", "hibisco_vermelho", "arbusto_amarelo", "hibisco_roxo", "arbusto_misto", "arbusto"]
THINGS = {"streetlamp": "poste_ferro", "utility_pole": "poste_luz", "bench_blue": "banco", "bus_stop": "parada", "shrubs": "canteiro", "bougainvillea": "hibisco"}
# A parked "corsa_96" is the one the player can take. The others are whatever the neighbours own.
CARS = {"uno": [(m, p) for m in ("uno", "gol", "corsa", "kombi") for p in FLEET[m]], "corsa_96": [("corsa", FLEET["corsa"][0])], "pickup": [("kombi", p) for p in FLEET["kombi"]]}

# How each land builds, plants, paves and drives. A street that names none is in Brazil.
LANDS = {
    "br": dict(houses=HOUSES, trees=TREES, behind=["mangueira", "coqueiro", "oiti", "bananeira", "carnauba", "cajueiro"], between=["mangueira", "oiti", "coqueiro", "bananeira"],
               yard=["mangueira", "oiti", "bananeira"], things=THINGS, cars=CARS, paving="cement"),
    "jp": dict(houses={5: ["jp_casa_b", "jp_casa_c", "jp_casa_d", "jp_casa_f"], 6: ["jp_casa_a", "jp_ramen", "jp_casa_e", "jp_casa_i"], 7: ["jp_konbini", "jp_banho", "jp_casa_g"]},
               trees={"faveira_tree": ["sakura", "sakura", "oiti"], "mango_tree": ["pinheiro_jp"], "palm": ["bambu"]},
               behind=["sakura", "oiti", "pinheiro_jp", "bambu"], between=["pinheiro_jp", "bambu"], yard=["sakura", "oiti", "pinheiro_jp"],
               things={**THINGS, "utility_pole": "jp_poste"}, cars={"uno": [("kei", p) for p in FLEET["kei"]], "pickup": [("carga_jp", "branco")]}, paving="bloco", left=True),
    "us": dict(houses={5: ["us_casa_b", "us_casa_e"], 6: ["us_casa_c", "us_casa_f"], 7: ["us_casa_a", "us_casa_h"]},
               trees={"faveira_tree": ["bordo", "oiti"], "mango_tree": ["oiti"], "palm": ["palmeira_us"]},
               behind=["bordo", "oiti", "abeto"], between=["bordo", "oiti"], yard=["bordo", "oiti"],
               things={**THINGS, "streetlamp": "us_poste", "bench_blue": "us_banco"}, paving="laje",
               cars={"uno": [(m, p) for m in ("van_us", "picape_us", "taxi_us") for p in FLEET[m]], "pickup": [("picape_us", p) for p in FLEET["picape_us"]]}),
}
# The middle of Tokyo: blocks of flats, offices and shops on paved ground. An empty name leaves a place free.
LANDS["tokyo"] = dict(LANDS["jp"], houses={5: ["jp_casa_c", "jp_casa_f"], 6: ["jp_ramen"], 7: ["jp_konbini"]}, ground="laje", hedge=["canteiro", "canteiro", ""],
                      behind=["", "", "", "", "jp_poste", "oiti"], between=["", "oiti"], yard=["", "oiti", "jp_bebidas"])
LANDS["kyoto"] = dict(LANDS["jp"], houses={5: ["jp_casa_b", "jp_casa_d"], 6: ["jp_casa_a", "jp_ramen", "jp_casa_e"], 7: ["jp_banho", "jp_casa_g"]}, paving="lajeado",
                      trees={"faveira_tree": ["sakura"], "mango_tree": ["pinheiro_jp"], "palm": ["bambu"]})
LANDS["bambuzal"] = dict(LANDS["kyoto"], houses={}, behind=["bambu"]*5+["pinheiro_jp"], yard=["bambu"]*4+["pinheiro_jp"])
LANDS["california"] = dict(LANDS["us"], houses={5: ["us_casa_e"], 6: ["us_casa_g", "us_casa_c"], 7: ["us_casa_d", "us_casa_a", "us_casa_h"]}, trees={"faveira_tree": ["palmeira_us"], "mango_tree": ["oiti"], "palm": ["palmeira_us"]},
                           behind=["palmeira_us", "oiti", "coqueiro"], between=["palmeira_us", "oiti"], yard=["palmeira_us", "oiti"])
LANDS["seattle"] = dict(LANDS["us"], houses={5: ["us_casa_e", "us_casa_b"], 6: ["us_casa_i", "us_casa_c"], 7: ["us_casa_a", "us_casa_h"]}, trees={"faveira_tree": ["bordo", "abeto"], "mango_tree": ["abeto"], "palm": ["abeto"]},
                        behind=["abeto", "abeto", "bordo", "oiti"], between=["abeto", "bordo"], yard=["abeto", "bordo", "oiti"])


# Homes behind the doors of a street, and the houses that are small shops. Few interiors serve every door in the
# world: the engine remembers the doorstep and gives each address a family of its own.
HOMES = {"br": ["lar_sala", "lar_cozinha", "lar_taipa", "lar_moderna", "lar_avos", "lar_costura", "lar_games", "lar_musica"],
         "jp": ["lar_tatami", "lar_apto_jp", "lar_kotatsu"], "us": ["lar_us_sala", "lar_us_cozinha", "lar_us_porao"]}
SHOPS = {"jp_ramen": "loja_ramen", "jp_konbini": "loja_konbini", "us_diner": "loja_diner", "us_gas": "loja_esquina", "us_venice": "loja_esquina"}


@lru_cache(maxsize=None)
def lent(region):
    """The homes of a country that are in world/index.json; doors stay shut while there is none."""
    index = json.loads((ROOT/"world/index.json").read_text())
    return [key for key in HOMES[region] if key in index]


def opens(room, name):
    """A plain house or a small shop, open to whoever knocks."""
    base = name.split("/")[0]
    return bool(lent(room.get("region", "br"))) and (base in SHOPS or any(base in row for row in land(room)["houses"].values()))


def homes(room, floor):
    """Doors of the houses that lead nowhere else: (x, y, width, home). Neighbours never open onto the same room."""
    rng, look, out = random.Random(room["key"]+"homes"), looks(room["key"]), []
    order = lent(room.get("region", "br"))
    order = rng.sample(order, len(order))
    for i, o in sorted(enumerate(room["objects"]), key=lambda t: t[1]["x"]):
        base = look[i].split("/")[0]
        if "link" in o or not opens(room, base):
            continue
        at = o["x"]*T+book()[base]["door"]
        a, b = int(at-9)//T, int(at+9)//T
        y = o["y"]
        if y+1 < len(floor) and all(floor[y+1][x] and not floor[y][x] for x in (a, b)):
            home = SHOPS.get(base) or order[0]
            if base not in SHOPS:
                order.append(order.pop(0))
            out.append((a, y, b-a+1, home))
    return out


def land(room):
    return LANDS[room.get("land", "br")]


@lru_cache(maxsize=None)
def record(key):
    return json.loads((ROOT/f"world/rooms/{key}.json").read_text())


@lru_cache(maxsize=None)
def props():
    return json.loads((ROOT/"world/assets.json").read_text())


def exits(room):
    """The street that goes on past each side, and how many tiles away its map begins."""
    found = {}
    for d in room["doors"]:
        area, to, (tx, ty, way) = d["area"], d["to"], d["arrival"]
        if way > 3 or record(to)["indoor"] or any(g[0].startswith("floor_") for g in record(to)["ground"]):
            continue
        side = "SNEW"[way]
        if side == "E":
            found.setdefault(side, []).append((to, room["w"]//T, area[1]-ty))
        elif side == "W":
            found.setdefault(side, []).append((to, -record(to)["w"]//T, area[1]-ty))
        elif side == "S":
            found.setdefault(side, []).append((to, area[0]-tx, area[1]+1-record(to)["bounds"][1]))
        else:
            found.setdefault(side, []).append((to, area[0]-tx, area[1]-sum(record(to)["bounds"][1::2])))
    return found


def deal(rng, room, x, line, placed, houses):
    """A house for a gap this many tiles wide. No house near it has the same shape or the same colour."""
    close = [n.split("/") for n, a, b in placed if abs(a-x) < 780 and abs(b-line) < 280]
    beside = {n.split("/")[2] for n, a, b in placed if abs(a-x) < 9*T and abs(b-line) < 60 and n.count("/") == 2}
    shapes, walls = {n[0].rstrip("2") for n in close}, [n[1] for n in close if len(n) > 1]
    fits = [n for k in houses if room-1 <= k <= room for n in houses[k]] or [n for k in houses if k <= room for n in houses[k]]
    base = rng.choice([n for n in fits if n.rstrip("2") not in shapes] or fits)
    paints = PAINTS.get(base, WALLS)
    wall = rng.choice([n for n in paints if n not in walls[-9:]] or list(paints))
    name = f"{base}/{wall}/{rng.choices(list(ROOFS), [k*(n not in beside) for n, k in zip(ROOFS, (25, 25, 20, 20, 10) if base in SOOTY else (40, 25, 20, 10, 5))])[0]}"
    placed.append((name, x, line))
    return name


@lru_cache(maxsize=None)
def looks(key):
    """Which house, tree or car stands for each object. It depends on the street alone, so its neighbours see the same."""
    room, rng, near, out = record(key), random.Random(key), [], {}
    here = land(room)
    for i, o in sorted(enumerate(room["objects"]), key=lambda t: (t[1]["y"], t[1]["x"])):
        name = o["prop_id"]
        if name in PLAIN and "link" not in o or name == "player_house" and "link" not in o:
            wide = -(-props()[name]["size"][0]//T)
            out[i] = deal(rng, max(5, wide), o["x"]*T, (o["y"]+1)*T, near, here["houses"])
        elif name.startswith("us_casa_") and "link" not in o:
            wide = book()[name]["wide"]//T
            out[i] = deal(rng, wide, o["x"]*T, (o["y"]+1)*T, near, {wide: [name]})
        elif name in TREES:
            out[i] = rng.choice(here["trees"][name])
        elif name in CARS:
            model, paint = rng.choice([c for c in here["cars"][name] if not any(c[0] in n and c[0] != "corsa" for n in out.values())] or here["cars"][name])
            road = min(((y+h/2) for n, x, y, w, h in room["ground"] if n == "road" and w > h), key=lambda mid: abs(mid-o["y"]-.5), default=0)
            west = (o["y"]+.5 < road) != here.get("left", False)  # Parked the way its side of the street drives.
            out[i] = f"carro_{model}_{'o' if west else 'l'}/{paint}"
        else:
            out[i] = here["things"].get(name, name)
    return dict(sorted(out.items()))


@lru_cache(maxsize=None)
def crown(name):
    """Half the width of a tree's crown and how high it begins, in pixels."""
    im = art(name)
    solid = im.getchannel("A").point(lambda a: 255 if a >= 128 else 0)
    rows = [solid.crop((0, y, im.width, y+1)).histogram()[255] for y in range(im.height)]
    return im.width*.42, im.height-1-max(y for y in range(im.height) if rows[y] >= max(rows)*.45)


def plot(name, x, foot):
    """The ground a building takes, and its height."""
    wide = book()[name]["wide"]
    return x, x+wide, foot, art(name).height-DEEP-wide//S


def roomy(name, x, y, built):
    """A tree needs ground for its trunk and air for its crown. Only a palm may lift the crown above the roofs beside it."""
    if not name:
        return True
    wide, bare = crown(name)
    for a, b, foot, high in built:
        r = 10 if bare >= high else wide
        if a-r < x < b+r and foot-DEEP-r < y < foot+r:
            return False
    return True


class Lot:
    """What one street owns: its ground and all that stands on it, in its own map pixels."""
    def __init__(self, room, props):
        self.room, self.props = room, props
        self.w, self.h = room["w"], room["h"]
        x0, y0, cols, rows = room["bounds"]
        self.top, self.south = y0*T, (y0+rows)*T
        self.layers = [(n, (x*T, y*T, (x+lw)*T, (y+lh)*T)) for n, x, y, lw, lh in room["ground"]]
        self.roads = [r for n, r in self.layers if n == "road"]
        self.crossings = [r for n, r in self.layers if n == "cross"]
        self.tall = [r for r in self.roads if r[2]-r[0] <= 4*T and (0 < r[0] and r[2] < self.w or r[1] <= self.top or r[3] >= self.south)]
        # A paved alley runs north or south between two houses. One that no door closes ends in a corner of its own.
        doors = lambda way: [(d["area"][0]*T, (d["area"][0]+d["area"][2])*T) for d in room["doors"] if d["arrival"][2] == way and not record(d["to"])["indoor"]]
        self.alleys = [r for n, r in self.layers if n == "beco"]
        self.nooks = [r for r in self.alleys if r[1] <= self.top and not any(a < r[2] and r[0] < b for a, b in doors(1))]
        self.tall += self.alleys
        # Abroad, a footpath may leave north or south between the houses too.
        ways = exits(room) if room.get("land") else {}
        self.paths = [r for n, r in self.layers if n == "lajeado" and r[2]-r[0] <= 4*T and ("N" in ways and r[1] <= self.top or "S" in ways and r[3] >= self.south)]
        # Abroad, water may take only part of a map: the town goes on beside it.
        self.lakes = [r for n, r in self.layers if n.startswith("river") and room.get("land") and (r[0] > 0 or r[2] < self.w)]
        self.items = []  # (kind, name, x, y, object)
        look = looks(room["key"])
        for i, o in enumerate(room["objects"]):
            name, spec = o["prop_id"], props[o["prop_id"]]
            x, foot = o["x"]*T, (o["y"]+1)*T
            cell = spec["solid_rects"][0] if spec["solid_rects"] else [0, 0, 1, 1]
            cx, cy = x+(cell[0]+cell[2]/2)*T, foot-10
            new = look[i]
            kind = "car" if name in CARS else "tree" if name in TREES else "house" if new in book() and book()[new]["kind"] == "building" else "thing" if new in book() else "old"
            if kind == "house" and foot >= self.south and "link" not in o:
                kind = "south"
            if kind == "car":
                cx, cy = x+-(-spec["size"][0]//T)*T/2, foot
            if kind == "old":
                cx, cy = x+spec["size"][0]/2, foot-4
            if kind == "thing" and spec["size"][0] > 3*T:  # A gate stands on two feet.
                cx = x+spec["size"][0]/2
            self.items.append((kind, new, x if kind in ("house", "south") else cx, foot if kind in ("house", "south") else cy, o))
        self.houses = [i for i in self.items if i[0] == "house"]
        line = [y for _, _, _, y, _ in self.houses if y <= self.top+T]
        self.line = max(set(line), key=line.count) if line else self.top

    def rows(self):
        """The town behind this street: (house, x, line) row after row, the same from wherever it is seen."""
        rng, placed, out = random.Random(self.room["key"]+"rows"), [(n, x, y) for _, n, x, y, _ in self.houses], []
        built, spaces = self.built(), []
        north, style = "N" in exits(self.room), land(self.room)
        if not style["houses"]:  # No town but a wood.
            return [(rng.choice(style["behind"]), x+rng.randrange(30), self.line-i*52-rng.randrange(24)-14) for i in range(24) for x in range(12, self.w-20, 56)]
        for i in range(16):
            line = self.line-i*ROW
            taken = [(r[0]-T, r[2]+T) for r in self.tall+self.paths if north and r[1] <= self.top and r not in self.nooks or not i and r[1] < line < r[3]+DEEP]
            lakes = [(r[0]-T, r[2]+T) for r in self.lakes if r[1] <= self.top]
            taken += lakes
            if not i:
                taken += [(x, x+book()[n]["wide"]) for _, n, x, y, _ in self.houses if abs(y-line) <= 4*T]
                taken += [(cx-self.props[n]["size"][0]/2-6, cx+self.props[n]["size"][0]/2+6) for k, n, cx, y, _ in self.items
                          if k == "old" and self.props[n]["size"][0] >= 3*T and self.props[n]["size"][1] >= 100 and y+4 <= line+T]
            at = 0
            for a, b in sorted(taken)+[(self.w, self.w)]:
                while a-at >= 5*T:
                    name = deal(rng, min((a-at)//T, rng.choice((5, 6, 6, 6, 6, 7, 8))), at, line, placed, style["houses"])
                    out.append((name, at, line))
                    built.append(plot(name, at, line))
                    at += book()[name]["wide"]+T
                if a-at >= 2*T:
                    spaces.append(((a+at)/2, line-24, style["between"]))
                at = max(at, b)
            for x in range(0, self.w, 118):
                x += rng.randrange(50)
                if not any(a-50 < x < b+50 for a, b in taken if i or b-a < 7*T or (a, b) in lakes):
                    spaces.append((x, line-DEEP-30, style["behind"]))
                    spaces.append((x+59, line-DEEP-70-rng.randrange(24), style["behind"]))
        for x, y, trees in spaces:
            fits = [n for n in trees if roomy(n, x, y, built)]
            out.append((rng.choice(fits or PLANTS), x, y))
        return [o for o in out if o[0]]

    def built(self):
        """The ground its own buildings take."""
        return [plot(n, x, y) for _, n, x, y, _ in self.houses]+[
            (cx-self.props[n]["size"][0]/2, cx+self.props[n]["size"][0]/2, y+4, 100) for k, n, cx, y, _ in self.items
            if k == "old" and self.props[n]["size"][0] >= 3*T and self.props[n]["size"][1] >= 100]


def compose(room, props, old):
    """Paint one street with the streets around it. Returns the ground picture, what people can walk behind, the lamps, and the houses in the ground."""
    raw = record(room["key"])
    w, h, key = raw["w"], raw["h"], raw["key"]
    rng = random.Random(key)
    here, around = Lot(raw, props), exits(raw)
    g = Ground(w, h)
    lots = [(here, 0, 0, None)]
    for side in "WE":
        for to, dx, dy in around.get(side, []):
            lots.append((Lot(record(to), props), dx*T, dy*T, side))
    west, east, north, bottom = -WEST*T, w+WEST*T, -NORTH*T, h+NORTH*T
    # A side street that leaves north or south goes on between the houses.
    def reach(lot, r):
        a, b, c, d = r
        leaves = {s for s in exits(lot.room)}
        if r in lot.tall+lot.paths:
            b = north-20*T if b <= lot.top and "N" in leaves and r not in lot.nooks else b
            d = bottom+20*T if d >= lot.south and "S" in leaves else d
        return a, b, c, d
    g.lay(land(raw).get("ground", "grass"), west, north, east, bottom)
    span = {None: (0, w), "W": (west, 0), "E": (w, east)}
    coast = [(n, r) for n, r in here.layers if raw.get("land") and (n.startswith("river") or n in SHORE)]
    # A river along the south side goes on past the next street when that street has no water there. Under a bridge it does not.
    wet = [r for n, r in here.layers if n.startswith("river")]
    touches = lambda r, wide, side: r[0] <= 0 if side == "W" else r[2] >= wide
    flood = {side: r[1] for side in "WE" if side in around and all(r[1] > here.top for r in wet) for r in wet if r[3] >= h and touches(r, w, side)
             and not any(touches(q, lot.w, "EW"[side == "E"]) for lot, _, _, s in lots if s == side for n, q in lot.layers if n.startswith("river"))}

    def on(r):
        """Water and beach of this map go on past a side where no street does."""
        return (west if r[0] <= 0 and ("W" not in around or "W" in flood) else r[0], north-20*T if r[1] <= 0 else r[1],
                east if r[2] >= w and ("E" not in around or "E" in flood) else r[2], bottom+20*T if r[3] >= h else r[3])

    def gate(a, b):
        """The rows of the doors that lead from one street to the other."""
        return [(d["area"][1]*T, (d["area"][1]+d["area"][3])*T) for d in a["doors"] if d["to"] == b["key"] and d["arrival"][2] > 1]

    def share(lot, dy, side):
        """Two streets can meet the same side one above the other: each keeps its own half, down to the end of its door at least."""
        up, down = north, flood.get(side, bottom)
        for other, _, oy, s in lots:
            if side and s == side and oy > dy:
                down = min(down, max([oy+other.top]+[b for _, b in gate(raw, lot.room)]))
            elif side and s == side and oy < dy:
                up = max([up, dy+lot.top]+[b for _, b in gate(raw, other.room)])
        return up, down
    part = {lot: share(lot, dy, side) for lot, _, dy, side in lots}

    def turned(lot, r, side):
        """Their road that leaves by our side for some other street turns at its last corner: that street is not this one."""
        ours = "EW"[side == "E"]
        if not side or r[2]-r[0] <= r[3]-r[1] or not touches(r, lot.w, ours) or any(a < r[3] and r[1] < b for a, b in gate(lot.room, raw)):
            return r
        corners = [s for s in lot.roads if s[2]-s[0] <= s[3]-s[1] and s[1] <= r[3] and r[1] <= s[3]]
        if ours == "E":
            return r[0], r[1], max((s[2] for s in corners), default=r[2]), r[3]
        return min((s[0] for s in corners), default=r[0]), r[1], r[2], r[3]
    roads, crossings, beds = [], [], []
    for lot, dx, dy, side in reversed(lots):
        p, q = span[side]
        up, down = part[lot]
        def cut(r):
            return max(p, r[0]+dx), max(up, r[1]+dy), min(q, r[2]+dx), min(down, r[3]+dy)
        for name, r in lot.layers:
            if name in ("sky", "road", "cross", "garden", "bridge_rail", "quadra", "estacionamento", "beco"):
                continue
            if side is None and ((name, r) in coast or flood and name.startswith("river")):
                g.lay(name, *on(r))
                continue
            if name == "cement":
                name, r = land(lot.room)["paving"], (r[0], lot.line, r[2], lot.south)
            if name.startswith("river") and r[1] <= 0:
                r = (r[0], north-20*T, r[2], r[3])
            if name.startswith("river") and r[3] >= lot.h:
                r = (r[0], r[1], r[2], bottom+20*T)
            g.lay(name, *cut(r))
        for r in lot.tall:
            a, b, c, d = reach(lot, r)
            g.lay(land(lot.room)["paving"], *cut((a-T, b, c+T, d)))
        for r in lot.paths:
            g.lay("lajeado", *cut(reach(lot, r)))
        roads += [r for r in (cut(reach(lot, turned(lot, r, side))) for r in lot.roads) if r[2] > r[0] and r[3] > r[1]]
        crossings += [r for r in map(cut, lot.crossings) if r[2] > r[0] and r[3] > r[1]]
        beds += [r for r in (cut(r) for n, r in lot.layers if n == "garden") if r[2] > r[0] and r[3] > r[1]]
    rivers, bends = [], []
    for lot, dx, dy, side in lots:
        for name, r in lot.layers:
            if name.startswith("river") and r[3] >= lot.h:
                if lot.room.get("land") and r[1] <= 0:  # No bank to the north: only a wall where the land ends.
                    if r[0] > 0:
                        g.quay(r[0]+dx, north-20*T, bottom+20*T)
                    continue
                a, _, b, _ = on(r) if side is None and (name, r) in coast else (max(r[0]+dx, span[side][0]), 0, min(r[2]+dx, span[side][1]), 0)
                rivers.append((a, b, r[1]+dy, name))
                if name == "river_mar" and b < span[side][1]:
                    bends.append((b, r[1]+dy))
    rivers.sort()
    for a, b, y, name in rivers:
        if name == "river_mar":
            g.surf(a, b, y)
        elif raw.get("land"):  # A canal between stone walls.
            g.wall((70, 62, 80), a, b, y, -20, 0)
            g.wall(STONE_FACE, a, b, y, -16, 0)
            for x in range(-(-a//T)*T, b, T):
                g.wall(STONE_JOINT, x, x+1, y, -16, 0)
            g.flat(STONE, a, y-7, b, y)
            g.flat(STONE_LIT, a, y-7, b, y-5)
    for (_, end, _, a), (x, _, y, b) in zip(rivers, rivers[1:]):
        if a != b and end >= x:
            g.mingle(a, x, y, h+NORTH*T, random.Random(5))
    rails = []
    for lot, dx, dy, side in lots:  # Water with land on both sides. Where it stops and starts again there is a bridge.
        canals = [(n, r) for n, r in lot.layers if n.startswith("river") and lot.room.get("land") and r[1] > lot.top and r[3] < lot.h]
        for name, r in canals:
            a, _, b, _ = on(r) if side is None else (max(r[0]+dx, span[side][0]), 0, min(r[2]+dx, span[side][1]), 0)
            if a < b:
                g.canal(a, r[1]+dy, b, r[3]+dy, r[0] > 0, r[2] < lot.w)
                rails += [(x+dx, r[1]+dy, r[3]+dy) for x, other in ((r[0], 2), (r[2], 0)) if span[side][0] < x+dx < span[side][1]
                          and any(q[1::2] == r[1::2] and 0 < abs(q[other]-x) <= 8*T for _, q in canals)]
    for x, y in bends:
        g.shore(x, y, bottom+20*T)
    piers = [on(r) for n, r in coast if n == "deck" and any(n_.startswith("river") and r[0] < q[2] and q[0] < r[2] and r[1] < q[3] and q[1] < r[3] for n_, q in coast)]
    for a, b, c, d in piers:
        for n, r in coast:
            u, v, x, y = on(r)
            if n.startswith("river") and a < x and u < c and b < y and v < d:
                g.stilts(max(a, u), max(b, v), min(c, x), min(d, y))
    for r in piers:
        g.lay("deck", *r)
    roads = join(roads)
    # Past a side with no street the town just closes: a garden strip and more houses.
    # Parking bays are cut into the sidewalk.
    bays, parked = [], []
    for lot, dx, dy, side in lots:
        p, q = span[side]
        bays += [(max(p, r[0]+dx), r[1]+dy, min(q, r[2]+dx), r[3]+dy) for n, r in lot.layers if n == "estacionamento" and r[2]+dx > p and r[0]+dx < q]
        for kind, name, x, foot, o in lot.items:
            if kind != "car":
                continue
            cx, y = x+dx, foot+dy
            if not span[side][0] <= cx < span[side][1] or not part[lot][0] <= y <= part[lot][1]:
                continue
            by = next((r for r in roads if r[0] <= cx < r[2] and r[1]-T <= y <= r[3]+2*T and r[2]-r[0] > r[3]-r[1]), None)
            if by and not r_inside(by, y):
                above = y <= by[1]+T
                bays.append((int(cx-72), int(by[1]-46), int(cx+72), by[1]) if above else (int(cx-72), by[3], int(cx+72), int(by[3]+46)))
                y = by[1]-22 if above else by[3]+26
            parked.append((name, cx, y))
    for r in roads+bays:
        g.lay("road", *r)
    kerbs(g, roads+bays)
    markings(g, roads, crossings)
    for lot, dx, dy, side in lots:
        for name, (a, b, c, d) in lot.layers:
            if name in ("quadra", "estacionamento") and span[side][0] <= a+dx and c+dx <= span[side][1]:
                if name == "quadra":
                    g.lay("road", a+dx, b+dy, c+dx, d+dy)
                (g.court if name == "quadra" else g.bays)(a+dx, b+dy, c+dx, d+dy)
    for r in beds:
        bed(g, *r)
    for r in rails:
        g.rail(*r)
    overlays, lamps, baked = [], [], []

    def put(name, x, y, sway=0, sort=None, back=False, house=None):
        """Stand a sprite on the ground at map point (x, y)."""
        if not name:
            return
        spec, im = book()[name], art(name)
        px, py = place(x, y, h)
        left, top = round(px)-spec["at"][0], round(py)-spec["at"][1]
        (baked if back else overlays).append(dict(image=im, x=left, y=top, w=im.width, h=im.height, sort_y=round(sort if sort is not None else y), sway=sway, always_over=0, east=x, house=house and (name.split("/")[0], left, top, house)))

    def building(name, x, foot, back, sort=None, home=None):
        """The windows of a house are lit by its place in its own street, home, so that the next street shows the same."""
        wide = book()[name]["wide"]
        g.cast([(x+wide, foot), (x+wide+30, foot-10), (x+wide+30, foot-DEEP), (x+wide, foot-DEEP)])
        g.cast([(x, foot), (x+wide, foot), (x+wide+4, foot+4), (x+3, foot+4)])
        put(name, x, foot, sort=sort, back=back, house=home or (name, x, foot))

    spans = []  # What the first line of houses already covers.
    for lot, dx, dy, side in lots:
        p, q = span[side]
        for kind, name, x, y, o in lot.items:
            x, y, mine = x+dx, y+dy, side is None
            if not p-6*T <= x < q or kind in ("car", "south") or not part[lot][0] <= y <= part[lot][1]:
                continue
            if kind == "house":
                wide = book()[name]["wide"]
                if x+wide <= p or x >= q:
                    continue
                building(name, x, y, not mine, home=(name, x-dx, y-dy))
                spans.append((x, x+wide, y))
                spec = lot.props[o["prop_id"]]
                if "link" in o and "door_trigger" in spec:
                    tx, _, tw, _ = spec["door_trigger"]
                    mat(g, x+book()[name].get("door", (tx+tw/2)*T), y)
                elif opens(lot.room, name):
                    mat(g, x+book()[name]["door"], y)
                if mine and "lamp_light" in spec:
                    px, py = place(x+book()[name].get("door", spec["lamp_light"][0]), y, h)
                    lamps.append([round(px), round(py)-46, spec["lamp_light"][2]])
                continue
            if not p <= x < q:
                continue
            if kind == "tree":
                soft = any(r[0] <= x-dx < r[2] and r[1] <= y-dy < r[3] for n, r in lot.layers if n in ("garden", "grass", "dirt", "areia"))
                if not soft:
                    pit(g, x, y)
                size = art(name).width
                g.pool(x+size*.22, y-6, size*.42, size*.2)
                put(name, x, y, sway=1, back=not mine)
            elif kind == "thing":
                g.pool(x+5, y, 9 if name.startswith("poste") else book()[name]["wide"]*.45, 6)
                put(name, x, y, sway=int(name in PLANTS), back=not mine)
                spec = lot.props[o["prop_id"]]
                if mine and "lamp_light" in spec:
                    px, py = place(x, y, h)
                    head = lot.props.get(name, {}).get("lamp_light")   # where the lamp hangs in its own picture
                    dx, dy = (head[0]-book()[name]["at"][0], head[1]) if head else (0, -94)
                    lamps.append([round(px)+dx, round(py)+dy, spec["lamp_light"][2]])
            else:  # Not redrawn yet: the old picture, upright on its anchor.
                im, spec = old[name], lot.props[name]
                px, py = place(x, y, h)
                if im.width >= 3*T and im.height >= 100 and y+4 <= lot.line+dy+T:  # A landmark takes its place in the row.
                    spans.append((round(x-im.width/2)-6, round(x+im.width/2)+6, lot.line+dy))
                (overlays if mine else baked).append(dict(image=im, x=round(px-im.width/2), y=round(py)-im.height, w=im.width, h=im.height, sort_y=round(y)+4+spec["y_sort_offset"], sway=spec.get("sway", 0), always_over=0, east=x))
    for lot, dx, dy, side in lots:
        for name, r in lot.layers:
            if name == "bridge_rail":
                p, _, q, _ = on(r) if side is None else (max(r[0]+dx, span[side][0]), 0, min(r[2]+dx, span[side][1]), 0)
                near = r[1] >= lot.south
                if p < q:
                    g.lay(next(n for n, _ in lot.layers if n.startswith("river")), p, (lot.south if near else r[1])+dy, q, r[3]+dy)
                    g.parapet(p, q, (lot.south if near else lot.top)+dy, near)
    for name, cx, y in parked:
        g.pool(cx+4, y+2, 58, 17)
        put(name, cx, y, sort=y+14, back=not 0 <= cx < w)
    for x, y, dw, dh, to, *_ in [(*d["area"], d["to"]) for d in raw["doors"]]:
        if dh == 1 and record(to)["indoor"] and not any(a <= (x+dw/2)*T < b for a, b, _ in spans):
            mat(g, (x+dw/2)*T, (y+dh)*T)
    gaps = [(r[0]-T, r[2]+T, r[1], r[3]) for r in roads if r[3]-r[1] >= r[2]-r[0]]
    for lot, dx, dy, side in lots:
        gaps += [(max(a+dx, span[side][0]), min(c+dx, span[side][1]), b+dy, d+dy) for a, b, c, d in (reach(lot, r) for r in lot.alleys) if a+dx < span[side][1] and c+dx > span[side][0]]

    def stand(things, dx, dy, p, q, near, far):
        """Put up those that stand between p and q across, and near and far up the map."""
        for name, x, line in things:
            wide = book()[name]["wide"] if book()[name]["kind"] == "building" else 0
            if far < line+dy <= near and p-wide < x+dx < q:
                building(name, x+dx, line+dy, True) if wide else put(name, x+dx, line+dy, back=True)

    for lot, dx, dy, side in lots:
        bank = [r[1]+dy for n, r in lot.layers if n.startswith("river") and r[1] <= lot.top and r not in lot.lakes]
        if bank and lot.room.get("land") and (bank[0] <= 0 or any(n in SHORE and r[1] <= 0 for n, r in lot.layers)):  # Nothing but water and beach.
            continue
        if bank:
            stand(lot.rows(), dx, dy+bank[0]-70-lot.line-dy, *span[side], bank[0], north-4*T)
            continue
        above = [oy+l.south+3*T for l, _, oy, s_ in lots if side and s_ == side and oy < dy]
        stand(lot.rows(), dx, dy, *span[side], lot.line+dy, max(above+[north-4*T]))
    def aside(things, dy):
        """East of open ground each row starts so far out that the wall of its first house does not rise over the last steps."""
        out = {}
        for name, x, line in things:
            if book()[name]["kind"] == "building" and line+dy > here.line:
                row = (here.line-line)//ROW
                out[row] = max(out.get(row, 0), EAVES[name.split("/")[0]]//2-T//2-x)
        return [(name, x+out.get((here.line-line)//ROW, 0), line) for name, x, line in things]

    for side in "WE":  # No street here: the block is closed by gardens and walls.
        shore = [(r[1] or north, r[3] if r[3] < h else bottom) for n, r in coast if touches(r, w, side)]
        for y0, y1 in free(north, bottom, shore):  # Not where water or beach goes on. Below a canal lies its far bank.
            y0, far = (here.line, north-4*T) if y0 == north else (y0, y0+DEEP)
            if side in around or wet and not raw.get("land") or y0 >= y1:
                continue
            p, q = (west, -12) if side == "W" else (w+12, east)
            g.lay(land(raw).get("ground", "grass"), p, y0, q, y1)
            stand(aside(here.rows(), 7*ROW) if side == "E" else [t for t in here.rows() if not raw.get("land") or t[1]+p+book()[t[0]]["wide"] <= 0], p if side == "W" else w, 7*ROW, p, q, y1, far)
            edge = -12 if side == "W" else w+12
            for y in range(y0+20, min(here.south+T, y1), 26):
                put(rng.choice(PLANTS+["arbusto"]), edge+(-14 if side == "W" else 14), y, back=True)
    # Across the last sidewalk: a garden strip, then the backs of the houses that face the next street down.
    for lot, dx, dy, side in lots:
        p, q = span[side]
        edge = lot.south+dy
        below = [oy+l.line-DEEP for l, _, oy, s in lots if side and s == side and oy > dy]
        stop = part[lot][1] if side in flood else bottom+20*T  # Where our river goes on: a green bank, no houses.
        if any(r[3] >= lot.h and r not in lot.lakes for n, r in lot.layers if n.startswith("river")) or below or edge >= stop:
            continue
        down = [(a, b) for a, b, c, d in gaps if d > edge and c < edge+T and a < q and b > p]
        down += [(r[0]+dx, r[2]+dx) for r in lot.paths if r[3] >= lot.south]
        down += [(r[0]+dx, r[2]+dx) for n, r in lot.layers if r[3] >= lot.h and (r in lot.lakes or lot.room.get("land") and n in SHORE)]
        for a, b in free(p, q, sorted(down)):
            g.lay(land(lot.room).get("ground", "grass"), a, edge, b, stop)
            g.flat(STONE, a, edge-1, b, edge+4)
            g.flat(STONE_LIT, a, edge-1, b, edge)
        taken, backs = [(p, q)] if side in flood else list(down), []

        def back_to_us(name, x, at):
            """The back of the house keeps to the garden strip, whatever its height. In the row, whoever stands further east is in front."""
            building(name, x, at+art(name).height-book()[name]["wide"]//S-28, side is not None, edge+5*T)
            taken.append((x, x+book()[name]["wide"]))
            backs.append((name, x, at))
        if not side:
            for to, ax, ay in around.get("S", []):
                next_ = Lot(record(to), props)
                for kind, name, x, y, o in next_.houses:
                    x, wide = x+ax*T, book()[name]["wide"]
                    if y <= next_.top+T and not any(a < x+wide and x < b for a, b in down):
                        back_to_us(name, x, edge+T)
        if side or "S" not in around:
            for kind, name, x, y, o in lot.items:
                x, wide = x+dx, book()[name]["wide"] if kind == "south" else 0
                if kind == "south" and p <= x and x+wide <= q and not any(a < x+wide and x < b for a, b in taken):
                    back_to_us(name, x, edge+T)
        at, near = p, [(n, a, edge) for n, a, _ in backs]
        for a, b in sorted(taken)+[(q, q)]:
            if not land(lot.room)["houses"]:
                for x in range(int(at)+20, int(a)-10, 58):
                    put(rng.choice(land(lot.room)["yard"]), x+rng.randrange(24), edge+5*T+rng.randrange(30), back=side is not None)
                at = max(at, b)
                continue
            while a-at >= 5*T:
                name = deal(rng, min((a-at)//T, rng.choice((5, 6, 6, 6, 7, 8))), at, edge, near, land(lot.room)["houses"])
                back_to_us(name, at, edge+T)
                at += book()[name]["wide"]+T  # An alley, so that no eave hangs over the next door.
            if a-at >= 2*T:
                backs_built = [plot(n, c, d+art(n).height-book()[n]["wide"]//S-28) for n, c, d in backs]
                fits = [n for n in land(lot.room)["yard"] if roomy(n, (a+at)/2, edge+5*T, backs_built)]
                put(rng.choice(fits or PLANTS), (a+at)/2, edge+5*T, back=side is not None)
            at = max(at, b)
        if side and side not in flood:
            stand(lot.rows(), dx, dy+edge+7*T+4*ROW-lot.line-dy, p, q, bottom+DEEP, edge+7*T)
        for x in range(p+30, q, 74):
            x += rng.randrange(-18, 18)
            if not any(a-20 < x < b+20 for a, b in down) and not any(abs(x-cx) < 90 and abs(y-edge) < 80 for _, cx, y in parked):
                put(rng.choice(land(lot.room).get("hedge", PLANTS+["arbusto", "canteiro"])), x, edge+18+rng.randrange(0, 12), sway=1, back=True)
    # Flowers at the foot of the walls, away from doors.
    for _, name, x, foot, o in here.houses:
        if "/" in name and foot <= here.top+T and rng.random() < .6:  # A shop keeps its front clear.
            free_ = [d for d in (26, book()[name]["wide"]-26) if abs(d-book()[name]["door"]) > 44]
            if free_:
                put(rng.choice(PLANTS), x+rng.choice(free_), foot+9, sway=1)
    ground = g.finish().convert("RGBA")
    # Of two neighbours on one line, the one to the east stands in front of the other's side wall.
    order = lambda s: (s["sort_y"], s["east"])
    baked.sort(key=order)
    own, hidden = len(overlays), []
    for i, s in enumerate(overlays):  # The list grows: what stands in front of something the engine draws has to be drawn by it too.
        if s["sway"] or s["w"] < 3*T and i < own:
            continue
        ahead = [k for k in baked if order(k) > order(s) and touch(s, k)]
        if s["w"] < 3*T:  # A slim tree brought forward would stand on the roof of a house painted in front of it: leave it out.
            hidden += [s]*any(k["w"] >= 3*T for k in ahead)
            continue
        for k in ahead:
            baked = [b for b in baked if b is not k]
            overlays.append(dict(k, sway=0))
    overlays = sorted((s for s in overlays if not any(s is k for k in hidden)), key=order)
    baked, overlays = ([s for s in (clip(s, g.size) for s in some) if s] for some in (baked, overlays))
    for s in baked:
        ground.alpha_composite(s["image"], (s["x"], s["y"]))
    return ground.convert("RGB"), overlays, lamps, baked


def touch(s, k):
    """Whether two sprites share a pixel of the picture."""
    a, b, c, d = max(s["x"], k["x"]), max(s["y"], k["y"]), min(s["x"]+s["w"], k["x"]+k["w"]), min(s["y"]+s["h"], k["y"]+k["h"])
    if a >= c or b >= d:
        return False
    one, two = (i["image"].getchannel("A").crop((a-i["x"], b-i["y"], c-i["x"], d-i["y"])).point(lambda v: 255*(v >= 128)) for i in (s, k))
    return ImageChops.multiply(one, two).getbbox() is not None


def settle(room):
    """Paint into the ground whatever nobody can ever stand or drive behind. The engine then neither keeps nor redraws it.
    Returns what that is."""
    h, tilted = room["h"], room["bg"].size != (room["w"], room["h"])
    at = (lambda x, y: (x+(h-y)//2, y+x//8)) if tilted else (lambda x, y: (x, y))
    steps = {(x, y) for y, row in enumerate(room["floor"]) for x, v in enumerate(row) if v}
    for x, y, dw, dh, to, *_ in room["doors"]:
        if to != "ceu" and not record(to)["indoor"]:
            steps |= {(i, j) for i in range(x-1, x+dw+1) for j in range(y-1, y+dh+1)}
    movers = []  # The earliest line each can stand on, and all the picture it can cover from there.
    for x, y in steps:
        for px, py in (at(x*T+a, y*T+b) for a in (0, T) for b in (14, 46)):
            movers.append((y*T+14, (px-70, py-84, px+70, py+30)))
    for y, *_ in room["lanes"]:
        for x in range(-220, room["w"]+221, 40):
            px, py = at(x, y)
            movers.append((y, (px-130, py-124, px+130, py+45)))

    def covers(s, box):
        a, b = max(box[0]-s["x"], 0), max(box[1]-s["y"], 0)
        c, d = min(box[2]-s["x"], s["w"]), min(box[3]-s["y"], s["h"])
        return a < c and b < d and s["image"].getchannel("A").crop((a, b, c, d)).getextrema()[1] >= 128

    stay, gone, ground = [], [], room["bg"].convert("RGBA")
    for s in sorted(room["overlays"], key=lambda s: s["sort_y"]):
        swing = lambda k: 40 if k["sway"] else 0
        if s["sway"] or s["always_over"] or any(line < s["sort_y"] and covers(s, box) for line, box in movers) or any(
                covers(s, (k["x"]-swing(k), k["y"], k["x"]+k["w"]+swing(k), k["y"]+k["h"]+swing(k)//2)) for k in stay):
            stay.append(s)
        else:
            ground.alpha_composite(s["image"], (s["x"], s["y"]))
            gone.append(s)
    room.update(bg=ground.convert("RGB"), overlays=stay)
    return gone


def r_inside(r, foot):
    return r[1]+T < foot <= r[3]-4


def clip(s, size):
    """Cut off what sticks out of the canvas."""
    left, top = max(0, -s["x"]), max(0, -s["y"])
    right, bottom = min(s["w"], size[0]-s["x"]), min(s["h"], size[1]-s["y"])
    if right <= left or bottom <= top:
        return None
    im = s["image"].crop((left, top, right, bottom))
    return dict(s, image=im, x=s["x"]+left, y=s["y"]+top, w=im.width, h=im.height)
