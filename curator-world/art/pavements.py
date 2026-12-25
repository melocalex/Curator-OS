"""Ground materials, painted straight on the leaning grid: one screen pixel at a time, never resampled.

Every pattern repeats on the 32 px screen grid the engine stores, so a whole street of paving costs a handful of tiles."""
import math
import random
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent.parent/"build/world-deps")]
from PIL import Image  # noqa: E402


def mix(a, b, t):
    return tuple(round(p*(1-t)+q*t) for p, q in zip(a, b))


def flat(x, y):
    """Screen to map, for a map whose row 0 starts at the screen origin."""
    return (16*x+8*y)/17, (16*y-2*x)/17


def period(px, py):
    """The smallest upright rectangle after which a pattern of period (px, py) on the map repeats on the screen."""
    hits = [(i*px-j*py//2, i*px//8+j*py) for i in range(-70, 71) for j in range(-70, 71)]
    return min(a for a, b in hits if b == 0 and a > 0), min(b for a, b in hits if a == 0 and b > 0)


def swatch(px, py, ink, marks=()):
    """`ink(x, y, left, up)`: colour at a map point; left/up are the map points of the neighbouring pixels.
    `marks`: (map x, map y, stamp), each stamp a list of (dx, dy, colour) in screen pixels."""
    w, h = period(px, py)
    im = Image.new("RGB", (w, h))
    dst = im.load()
    for y in range(h):
        for x in range(w):
            dst[x, y] = ink(*flat(x, y), flat(x-1, y), flat(x, y-1))
    for mx, my, stamp in marks:
        for i in range(-14, 15):
            for j in range(-14, 15):
                u, v = mx+i*px, my+j*py
                sx, sy = round(u-v/2), round(v+u/8)
                if -20 <= sx < w+20 and -20 <= sy < h+20:
                    for dx, dy, c in stamp:
                        dst[(sx+dx) % w, (sy+dy) % h] = c
    return im


def joints(size_x, size_y, shift=0):
    def cell(p):
        row = math.floor(p[1]/size_y)
        return math.floor((p[0]+(row % 2)*shift)/size_x), row
    return cell


def paved(px, py, cell, tones, seam, glint=None, seed=0):
    rng = random.Random(seed)
    tint = {}
    nx, ny = {}, {}

    def ink(x, y, left, up):
        here = cell((x % px, y % py))
        if cell((left[0] % px, left[1] % py)) != here or cell((up[0] % px, up[1] % py)) != here:
            return seam
        if glint:
            a, b = (x-1.2, y), (x, y-1.2)
            if cell((a[0] % px, a[1] % py)) != here or cell((b[0] % px, b[1] % py)) != here:
                return glint
        return tint.setdefault(here, rng.choice(tones))
    return ink


def blob(rng, c, n, r=2):
    cells = {(0, 0)}
    while len(cells) < n:
        x, y = rng.choice(sorted(cells))
        cells.add((x+rng.choice((-1, 1, 0)), y+rng.choice((-1, 0, 0, 1))))
    return [(x, y, c) for x, y in cells]


def scatter(rng, n, px, py, shapes):
    return [(rng.randrange(px), rng.randrange(py), shapes()) for _ in range(n)]


def cement():
    rng = random.Random(3)
    tones = [(238, 200, 164), (238, 200, 164), (232, 192, 156), (242, 206, 172)]
    marks = scatter(rng, 26, 256, 128, lambda: blob(rng, rng.choice(((226, 184, 148), (246, 214, 182))), rng.randrange(3, 8)))
    for _ in range(4):  # A cracked slab here and there.
        turn = rng.randrange(4)
        marks.append((rng.randrange(256), rng.randrange(128), [(k, round(math.sin(k*.7+turn)*1.6+k*.3), (198, 156, 128)) for k in range(rng.randrange(6, 12))]))
    return swatch(256, 128, paved(256, 128, joints(32, 32), tones, (196, 154, 128), (248, 218, 188), 1), marks)


def road():
    rng = random.Random(5)
    marks = scatter(rng, 46, 256, 128, lambda: blob(rng, rng.choice(((82, 75, 87), (82, 75, 87), (98, 91, 102))), rng.randrange(2, 6)))
    return swatch(256, 128, lambda *_: (90, 83, 95), marks)


def grass():
    rng = random.Random(8)
    marks = scatter(rng, 18, 256, 128, lambda: blob(rng, (112, 158, 50), rng.randrange(10, 26)))
    marks += scatter(rng, 12, 256, 128, lambda: blob(rng, (140, 184, 60), rng.randrange(6, 14)))

    def tuft():
        a, b = rng.choice((((82, 126, 46), (166, 204, 74)), ((88, 134, 48), (178, 212, 84))))
        return [(0, 0, a), (1, 0, a), (2, 0, a), (3, 0, a), (0, -1, a), (2, -1, a), (0, -2, b), (2, -2, b), (1, -1, b), (3, -1, b), (2, -3, b)][:rng.randrange(7, 12)]
    marks += scatter(rng, 26, 256, 128, tuft)
    for c in ((250, 226, 110), (246, 240, 232), (240, 150, 170)):
        marks.append((rng.randrange(256), rng.randrange(128), [(0, 0, c), (1, 0, c), (0, 1, c), (1, 1, mix(c, (90, 60, 40), .3)), (0, 2, (82, 126, 46))]))
    return swatch(256, 128, lambda *_: (126, 172, 54), marks)


def dirt():
    rng = random.Random(11)
    marks = scatter(rng, 26, 256, 128, lambda: blob(rng, rng.choice(((194, 138, 94), (218, 166, 118))), rng.randrange(6, 18)))
    marks += scatter(rng, 7, 256, 128, lambda: [(0, 0, (232, 194, 152)), (1, 0, (232, 194, 152)), (2, 0, (232, 194, 152)), (0, 1, (158, 108, 84)), (1, 1, (158, 108, 84)), (2, 1, (158, 108, 84))])
    return swatch(256, 128, lambda *_: (207, 152, 106), marks)


def terra():
    tones = [(206, 96, 62), (206, 96, 62), (194, 86, 58), (216, 110, 74)]
    return swatch(256, 64, paved(256, 64, joints(16, 16), tones, (150, 62, 54), (230, 136, 98), 4))


def plaza():
    """Hexagonal concrete blocks with red flowers, the paving of a Teresina square."""
    def cell(p):
        best = None
        for row in range(math.floor(p[1]/32)-1, math.floor(p[1]/32)+3):
            for col in range(math.floor(p[0]/32)-1, math.floor(p[0]/32)+3):
                cx, cy = col*32+(row % 2)*16, row*32
                q = (p[0]-cx)**2+((p[1]-cy)*.92)**2
                if best is None or q < best[0]:
                    best = (q, col, row)
        return best[1] % 8, best[2] % 4
    petals = set()
    for c, r in ((1, 1), (5, 3)):
        side = -1 if r % 2 == 0 else 0
        petals |= {(c-1, r), (c+1, r), (c+side, r-1), (c+side+1, r-1), (c+side, r+1), (c+side+1, r+1)}
    grey, red = [(206, 188, 172), (198, 179, 163), (212, 196, 181)], [(208, 122, 92), (198, 112, 86)]
    rng, tint = random.Random(2), {}

    def ink(x, y, left, up):
        here = cell((x, y))
        if cell(left) != here or cell(up) != here:
            return (160, 134, 122)
        if cell((x-1.3, y)) != here or cell((x, y-1.3)) != here:
            return (230, 156, 122) if here in petals else (226, 212, 198)
        return tint.setdefault(here, rng.choice(red if here in petals else grey))
    return swatch(256, 128, ink)


def pedra():
    """Portuguese stone: small set stones, dark waves on pale ground."""
    rng, tint = random.Random(6), {}

    def ink(x, y, left, up):
        here = (math.floor(x/8) % 32, math.floor(y/8) % 16)
        if here not in tint:
            cx, cy = here[0]*8+4, here[1]*8+4
            dark = (cy-12*math.sin(6.2832*cx/128)) % 64 < 24
            tint[here] = rng.choice(((98, 84, 98), (88, 76, 90), (108, 94, 106)) if dark else ((240, 224, 202), (232, 215, 192), (246, 232, 212))), dark
        c, dark = tint[here]
        far = [(math.floor(p[0]/8) % 32, math.floor(p[1]/8) % 16) for p in (left, up)]
        return ((74, 62, 78) if dark else (208, 186, 166)) if any(f != here for f in far) else c
    return swatch(256, 128, ink)


def water(base, deep, light, foam, seed):
    rng = random.Random(seed)

    def ripple():
        n, c = rng.randrange(8, 22), rng.choice((deep, deep, light))
        return [(k, k//8+j, c) for k in range(n) for j in range(2 if c == deep else 1)]
    marks = scatter(rng, 30, 256, 128, ripple)
    marks += scatter(rng, 7, 256, 128, lambda: [(k, k//8, foam) for k in range(rng.randrange(4, 9))])
    return swatch(256, 128, lambda *_: base, marks)


def laje():
    """American sidewalk: big pale concrete slabs."""
    rng = random.Random(21)
    tones = [(208, 202, 196), (208, 202, 196), (202, 195, 190), (214, 208, 202)]
    marks = scatter(rng, 24, 256, 128, lambda: blob(rng, rng.choice(((196, 189, 185), (222, 217, 210))), rng.randrange(3, 8)))
    return swatch(256, 128, paved(256, 128, joints(64, 32), tones, (160, 150, 152), (226, 221, 214), 21), marks)


def bloco():
    """Japanese sidewalk: small grey blocks laid in rows, a few of them warmer."""
    tones = [(196, 188, 190), (196, 188, 190), (188, 180, 184), (204, 197, 197), (206, 188, 178)]
    return swatch(256, 128, paved(256, 128, joints(16, 16, 8), tones, (156, 146, 156), (216, 210, 208), 22))


def tatil():
    """The yellow guiding strip of Japanese pavements, on the same grey blocks. It runs along the row of tiles it is laid on."""
    grey, rng, tint = paved(256, 128, joints(16, 16, 8), [(196, 188, 190), (188, 180, 184), (204, 197, 197)], (156, 146, 156), (216, 210, 208), 22), random.Random(23), {}

    def ink(x, y, left, up):
        v = (y+13.2) % 32  # In line with the tiles of a map 768 high.
        if not 10 <= v < 22:
            return grey(x, y, left, up)
        if (up[1]+13.2) % 32 < 10 or v > 21 or math.floor(x/12) != math.floor(left[0]/12):
            return (190, 146, 52)
        return (250, 214, 104) if 4 <= x % 12 < 8 and 14 <= v < 18 else tint.setdefault(math.floor(x/12) % 64, rng.choice(((234, 188, 72), (228, 180, 66))))
    return swatch(768, 128, ink)


def lajeado():
    """Kyoto: long worn stone slabs, laid like bricks."""
    tones = [(186, 176, 172), (176, 166, 166), (194, 186, 178), (182, 170, 162), (170, 162, 164)]
    rng = random.Random(24)
    marks = scatter(rng, 14, 256, 128, lambda: blob(rng, (142, 158, 104), rng.randrange(3, 7)))
    return swatch(256, 128, paved(256, 128, joints(64, 16, 32), tones, (128, 116, 128), (210, 202, 194), 24), marks)


def areia():
    rng = random.Random(25)
    marks = scatter(rng, 34, 256, 128, lambda: [(k, k//8+(k*k % 3 == 1), rng.choice(((234, 196, 134), (252, 226, 174)))) for k in range(rng.randrange(6, 20))])
    marks += scatter(rng, 6, 256, 128, lambda: [(0, 0, (255, 246, 226)), (1, 0, (255, 246, 226)), (0, 1, (206, 160, 118)), (1, 1, (206, 160, 118))])
    return swatch(256, 128, lambda *_: (244, 212, 152), marks)


def deck():
    """Boardwalk: planks across the way, nails at their ends."""
    tones = [(190, 124, 78), (182, 116, 74), (200, 134, 86), (174, 110, 72), (194, 130, 84)]
    return swatch(256, 128, paved(256, 128, joints(16, 128), tones, (118, 70, 58), (216, 152, 102), 26))


ALL = {"cement": cement, "road": road, "grass": grass, "dirt": dirt, "terra": terra, "plaza": plaza, "pedra": pedra,
       "river_poti": lambda: water((44, 128, 152), (36, 108, 138), (96, 180, 194), (206, 238, 240), 1),
       "river_parnaiba": lambda: water((128, 132, 104), (110, 114, 94), (164, 164, 128), (222, 218, 186), 2),
       "river_mar": lambda: water((38, 150, 182), (28, 126, 166), (104, 204, 214), (226, 248, 246), 7),
       "laje": laje, "bloco": bloco, "tatil": tatil, "lajeado": lajeado, "areia": areia, "deck": deck}

if __name__ == "__main__":
    out = HERE.parent/"assets/chao"
    out.mkdir(exist_ok=True)
    for name in sys.argv[1:] or ALL:
        im = ALL[name]()
        im.save(out/f"{name}.png", optimize=True)
        tiles = {im.crop((x, y, x+32, y+32)).tobytes() for y in range(0, im.height, 32) for x in range(0, im.width, 32)}
        assert im.width % 32 == im.height % 32 == 0
        print(name, im.size, len(tiles), "tiles")
