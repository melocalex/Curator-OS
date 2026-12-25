"""Author the two square pavings as seamless PNGs. Every distance wraps, so the edges meet by construction."""
import math, random, sys
from PIL import Image
OUT = sys.argv[1]
def mix(c, k): return tuple(max(0, min(255, round(v + k))) for v in c)

def voronoi(P, step, seed, jitter=.34):
    r = random.Random(seed); n = P // step
    pts = {(i, j): ((i + .5 + (j % 2) * .5 + r.uniform(-jitter, jitter)) * step, (j + .5 + r.uniform(-jitter, jitter)) * step) for i in range(n) for j in range(n)}
    def near(x, y):
        i0, j0 = int(x // step), int(y // step); best = []
        for dj in range(-2, 3):
            for di in range(-2, 3):
                k = ((i0 + di) % n, (j0 + dj) % n); px, py = pts[k]
                dx = (px - x + P / 2) % P - P / 2; dy = (py - y + P / 2) % P - P / 2
                best.append((dx * dx + dy * dy, k, dx, dy))
        best.sort(); return best[0], best[1]
    return near, pts

def sextavado(P=192, w=32, pitch=24):
    """Hexagonal concrete blocks, warm and sun-bleached, with a few clay-red ones forming flowers."""
    r = random.Random(1996); im = Image.new("RGB", (P, P)); px = im.load()
    cols, rows = P // w, P // pitch
    base, clay, joint = (194, 184, 166), (182, 136, 112), (128, 116, 100)
    tone = {(c, q): r.choice((-7, -4, -2, 0, 0, 2, 5)) for c in range(cols) for q in range(rows)}
    def ring(c, q):  # six neighbours of a block on an offset grid
        s = q % 2
        return [((c + a) % cols, (q + b) % rows) for a, b in ((-1, 0), (1, 0), (s - 1, -1), (s, -1), (s - 1, 1), (s, 1))]
    red = {(1, 1), (4, 5)}; petals = {k for c in red for k in ring(*c)}
    slant = pitch / 3
    def cell(x, y):
        best = None
        for q in range(-1, rows + 1):
            cy = q * pitch + pitch / 2
            if abs(y - cy) > pitch: continue
            for c in range(-1, cols + 1):
                cx = c * w + w / 2 + (q % 2) * w / 2
                dx, dy = abs(x - cx), abs(y - cy)
                d = max(dx / (w / 2), (dy + dx * (2 * slant / w)) / ((pitch + slant) / 2))
                if best is None or d < best[0]: best = (d, c % cols, q % rows, x - cx, y - cy)
        return best
    for y in range(P):
        for x in range(P):
            d, c, q, dx, dy = cell(x + .5, y + .5); k = (c, q)
            col = mix(clay if k in petals else base, tone[k])
            if d > .925: col = joint
            elif d > .80: col = mix(col, 13 if dx + 1.6 * dy < 0 else -15)
            else:
                g = r.random()
                if g < .035: col = mix(col, -13)
                elif g > .975: col = mix(col, 10)
            px[x, y] = col
    return im

def ondas(P=128, step=8):
    """Portuguese stone: small limestone and basalt pieces laid as sea waves."""
    near, pts = voronoi(P, step, 1950); r = random.Random(3); im = Image.new("RGB", (P, P)); px = im.load()
    light, dark = (222, 213, 194), (92, 88, 94)
    def wave(x, y):
        a = 2 * math.pi * x / P
        return ((y + 15 * math.sin(a)) / 64) % 1 < .46 + .09 * math.cos(a)
    stone = {k: mix(dark if wave(*p) else light, r.choice((-12, -7, -3, 0, 3, 7, 10))) for k, p in pts.items()}
    for y in range(P):
        for x in range(P):
            (d0, k, dx, dy), (d1, *_), = near(x + .5, y + .5)
            gap = math.sqrt(d1) - math.sqrt(d0); col = stone[k]
            if gap < 1.0: col = mix(tuple(v * .5 + j * .5 for v, j in zip(col, (150, 140, 124))), -16)
            elif dx + dy > 2.4: col = mix(col, 8)
            elif dx + dy < -2.6: col = mix(col, -9)
            px[x, y] = col
    return im

for name, im in (("piso_sextavado", sextavado()), ("piso_pedra_portuguesa", ondas())):
    im.save(f"{OUT}/{name}.png"); P = im.width
    # Seam check: the step across the wrap must look like any other step inside the tile.
    p = im.load(); step = lambda a, b: sum(abs(u - v) for u, v in zip(a, b))
    inner = [sum(step(p[x, y], p[x + 1, y]) for y in range(P)) / P for x in range(P - 1)]
    wrap = sum(step(p[P - 1, y], p[0, y]) for y in range(P)) / P
    rows = [sum(step(p[x, y], p[x, y + 1]) for x in range(P)) / P for y in range(P - 1)]; wr = sum(step(p[x, P - 1], p[x, 0]) for x in range(P)) / P
    print(name, im.size, "x seam %.1f (inside %.1f-%.1f)" % (wrap, min(inner), max(inner)), "y seam %.1f (inside %.1f-%.1f)" % (wr, min(rows), max(rows)))
