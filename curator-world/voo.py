"""What the pilot sees: the sea map laid out flat as numbered tiles in four sizes, three airfields painted finer, the
landmarks that stand upright on it, the clouds and the cockpit.
python3 voo.py paints the sections that are missing and shows the whole map in build/terra/carta.png."""
import hashlib, json, struct, zlib
from multiprocessing import Pool
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw
import country
from terra import COLS, ROWS, FOREST, FIELD, FARM, SCRUB, DESERT, SNOW, CITY, Land

ROOT = Path(__file__).resolve().parent
KEPT = ROOT/"../build/terra"
W, H, T = COLS*32, ROWS*32, 32
ACROSS, DOWN = 7, 4
LEVELS = 4                        # a texel is 2, 4, 8 and 16 floor pixels
FIELD_W, FIELD_H, FINE = 640, 256, 2   # an airfield in floor pixels, and texels to one of them
RUNWAY = 248, 30                  # half its length and half its width
CLEAR, LAMP, GLINT = 0, 255, (253, 254)   # colour numbers with a meaning: town lights and the glitter of the sea
AIRPORTS = 3
HEAD = 512+LEVELS*8+AIRPORTS*8+32

# name: height in floor pixels, whether its windows are lit at night
ART = dict(sol=(0, 0), lua=(0, 0), **{f"nuvem_{i}": (h, 0) for i, h in enumerate((40, 54, 104, 40, 56, 104))},
           torre=(66, 1), hangar=(40, 0), terminal=(30, 1), biruta=(24, 0), caminhao=(13, 0),
           br_igreja=(64, 1), br_casas=(46, 1), br_carnaubas=(58, 0), br_mangueira=(40, 0), br_mesa=(110, 0),
           jp_fuji=(260, 0), jp_cidade=(130, 1), jp_pagode=(74, 1), jp_cedros=(52, 0), jp_cerejeira=(36, 0),
           us_chicago=(150, 1), us_nova_york=(160, 1), us_butte=(150, 0), us_abetos=(52, 0), us_celeiro=(38, 0),
           br_bairro=(50, 1), br_predios=(56, 1), br_mercado=(40, 1), jp_casas=(42, 1), jp_predios=(62, 1), us_rua=(48, 1),
           us_palmeiras=(56, 1), us_praia=(80, 1), us_torres=(84, 1), jp_castelo=(84, 1),
           aviao_bimotor=(22, 0), aviao_jato=(30, 0), aviao_biplano=(16, 0))
# Beside every runway, from its middle.
APRON = [("terminal", -70, -84), ("torre", 6, -96), ("hangar", 104, -86), ("biruta", -190, -50), ("caminhao", 44, -66)]
PLANES = ["bimotor", "jato", "biplano"]   # Brazil's, Japan's, America's (cw_planes): what one sees out of each one, and the plane on the apron
CABINS = ["cabine", "jato", "biplano"]
PLACES = [("jp_cidade", 2500, 1730, 100), ("jp_fuji", 2000, 1900, 100), ("jp_pagode", 1000, 1776, 100), ("jp_castelo", 800, 2030, 100),
          ("jp_cerejeira", 940, 1810, 100), ("jp_cerejeira", 1060, 1800, 90), ("jp_pagode", 2300, 1560, 80),
          ("us_chicago", 6560, 740, 100), ("us_nova_york", 7520, 670, 100), ("us_torres", 4512, 540, 100), ("us_palmeiras", 4780, 1390, 100), ("us_praia", 6704, 1390, 100),
          ("us_butte", 5360, 1340, 100), ("us_butte", 5560, 1200, 70), ("us_butte", 5120, 1250, 85), ("us_celeiro", 5900, 820, 100), ("us_celeiro", 6900, 1180, 100),
          ("br_casas", 5960, 2880, 100), ("br_igreja", 6060, 2930, 100), ("br_casas", 6130, 2860, 90), ("br_casas", 5690, 2160, 80), ("br_casas", 5310, 2750, 80),
          ("br_mesa", 6800, 2600, 100), ("br_mesa", 6440, 3560, 70), ("br_mesa", 6830, 3000, 80)]
WOODS = dict(jp=dict(forest=["jp_cedros"], field=["jp_cerejeira", "jp_cedros"]), us=dict(forest=["us_abetos"], field=["us_abetos"]),
             br=dict(forest=["br_mangueira", "br_carnaubas"], field=["br_carnaubas", "br_mangueira"]))
TOWNS = dict(jp=["jp_casas", "jp_predios"], us=["us_rua", "us_torres", "us_praia", "us_palmeiras"], br=["br_casas", "br_bairro", "br_predios", "br_mercado"])


def flat(job):
    """One section without anything upright, straightened: two floor pixels are one picture pixel."""
    a, d, to = job
    s = country.Section("mundo", a, d)
    s.trees = lambda beyond=0: []   # nor shadows of what does not stand there
    p = np.asarray(s.paint())
    y, x = np.mgrid[0:H, 0:W]
    u, v = np.minimum(x+(H-y)//2, p.shape[1]-1), np.minimum(y+x//8, p.shape[0]-1)
    Image.fromarray(p[v, u]).reduce(2).save(to)
    print(a, d, flush=True)


def ground():
    KEPT.mkdir(parents=True, exist_ok=True)
    key = hashlib.sha256(country.stamp()+(ROOT/"world/terra/mundo.json").read_bytes()+b"flat 1").hexdigest()[:20]
    jobs = [(a, d, KEPT/f"carta_{a}_{d}_{key}.png") for d in range(DOWN) for a in range(ACROSS)]
    if missing := [job for job in jobs if not job[2].exists()]:
        with Pool(3) as pool:
            pool.map(flat, missing, chunksize=1)
    im = Image.new("RGB", (ACROSS*W//2, DOWN*H//2))
    for a, d, f in jobs:
        im.paste(Image.open(f), (a*W//2, d*H//2))
    return im


def airfields():
    return json.loads((ROOT/"world/airports.json").read_text())


def runway(port):
    """The middle of a runway in floor pixels."""
    return port["at"][0]*T, port["at"][1]*T+16


def field(port):
    """Grass, asphalt and markings, twice as fine as the floor; clear where the map goes on."""
    w, h = FIELD_W*FINE, FIELD_H*FINE
    region = country.region("mundo", port["at"][0]//COLS, port["at"][1]//ROWS)
    tone = lambda name, *q: np.tile(country.cloth(name, *q), (3, 5, 1))[:h, :w]
    y, x = np.mgrid[0:h, 0:w]
    u, v = abs(x/FINE-FIELD_W/2+.25), abs(y/FINE-FIELD_H/2+.25)
    rough = country.grain()[(y//4) % 256, (x//4) % 256]
    out = np.array(tone(country.GROUND[region]["field"][0], *country.GROUND[region]["field"][1:]))
    long, half = RUNWAY
    apron = (v+rough*2 < FIELD_H/2-34) & (y < h/2) & (x > w*.33) & (x < w*.74) & (v > half)
    out[apron] = tone("cement")[apron]
    strip = (u < long) & (v < half)
    out[(u < long+5+rough*3) & (v < half+4+rough*3)] = np.array((196, 170, 140))
    out[strip] = (tone("road")*.92)[strip]
    white = np.array((238, 234, 220))
    paint = strip & (abs(v-half+2.5) < .8)
    paint |= strip & (v < .9) & ((u % 34) < 19) & (u < long-46)
    paint |= strip & (u > long-26) & (u < long-6) & ((v % 6.5) > 2) & (v < half-4)
    paint |= strip & (u > long-86) & (u < long-62) & (v > 8) & (v < 14)
    paint &= rough < .3   # worn by wheels
    out[paint] = white
    if (end := ROOT/"assets/voo/pista.png").exists():   # painted: one half from the end to the middle, turned round for the other
        im = Image.open(end).convert("RGB")
        k = im.height/84
        half_way = np.asarray(im.crop((im.width-round(260*k), 0, im.width, im.height)).resize((260*FINE, 84*FINE), Image.Resampling.BOX))
        whole = np.hstack([half_way, half_way[::-1, ::-1]])
        top, left = h//2-42*FINE, w//2-260*FINE
        near = ((u < long+4+rough*4) & (v < half+4+rough*4))[top:top+84*FINE, left:left+520*FINE]
        out[top:top+84*FINE, left:left+520*FINE][near] = whole[near]
    solid = np.hypot(np.maximum(u-(FIELD_W/2-44), 0), np.maximum(v-(FIELD_H/2-44), 0))+rough*18 < 36
    return Image.fromarray(np.dstack([out, solid*255]).astype("uint8"))


def tiles(ids, known, sea=None, group=1):
    """The tile numbers of a picture of colour numbers; open water takes the tiles that repeat for ever."""
    rows, cols = ids.shape[0]//32, ids.shape[1]//32
    out = np.zeros((rows, cols), "<u2")
    cut = ids[:rows*32, :cols*32].reshape(rows, 32, cols, 32).swapaxes(1, 2)
    for r in range(rows):
        for c in range(cols):
            if sea is not None and np.isin(cut[r, c], sea[0]).all():
                out[r, c] = sea[1]+(r % group)*group+c % group
            else:
                out[r, c] = known.setdefault(cut[r, c].tobytes(), len(known))
    return out


def sprite(name):
    """Colour numbers of a thing, 0 clear and 1 a window that is lit at night, with its palette."""
    im = Image.open(ROOT/f"assets/voo/{name}.png").convert("RGBA")
    solid = np.asarray(im)[..., 3] >= 128
    rgb = im.convert("RGB")
    q = rgb.quantize(colors=94, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    p = np.asarray(q)+2
    colors = np.array(q.getpalette()[:94*3], int).reshape(-1, 3)
    colors = np.vstack([[0, 0, 0], [60, 66, 92], colors])
    if ART[name][1]:
        dark = np.asarray(rgb.convert("L")).astype(int)
        inside = solid.copy()
        for way, axis in ((3, 0), (-3, 0), (3, 1), (-3, 1)):
            inside &= np.roll(solid, way, axis)
        rng = np.random.default_rng(zlib.crc32(name.encode()))
        for y in range(4, p.shape[0]-3, 4):
            for x in range(3, p.shape[1]-3, 3):
                if inside[y, x] and dark[y, x] < 120 and rng.random() < .38:
                    p = p.copy() if not p.flags.writeable else p
                    p[y:y+2, x:x+2] = 1
    return np.where(solid, p, 0).astype("u1"), colors


def rgb565(colors):
    c = np.asarray(colors, int)
    return ((c[:, 0] >> 3 << 11) | (c[:, 1] >> 2 << 5) | c[:, 2] >> 3).astype("<u2").tobytes()


def things(names):
    """x, y, which picture and how large in percent, for everything that stands on the map."""
    land = Land("mundo")
    out = [(x, y, n, s) for n, x, y, s in PLACES]
    clear, beside = [(x, y, 150) for _, x, y, _ in PLACES], [(x, y, 74) for _, x, y, _ in PLACES]
    for i, port in enumerate(airfields()):
        x, y = runway(port)
        out += [(x+dx, y+dy, n, 100) for n, dx, dy in APRON]
        out += [(x+dx, y-52, "aviao_"+PLANES[(i+gate) % 3], 100) for gate, dx in enumerate((-124, 60))]   # those its two gates lead to
        clear += [(x+dx, y, 170) for dx in range(-600, 601, 100)]
        beside += [(x+dx, y, 130) for dx in range(-600, 601, 100)]
    dice = country.dice
    for b in range(land.h//3):
        for a in range(land.w//3):
            x, y = (a+dice(a, b, 11))*96, (b+dice(a, b, 12))*96
            i, j = min(int(x//T), land.w-1), min(int(y//T), land.h-1)
            if land.soil[j, i] == CITY and land.land[j, i] and not any(np.hypot(x-u, y-v) < r for u, v, r in beside):
                town = TOWNS[country.region("mundo", i//COLS, j//ROWS)]
                town = [n for n in town if y > 1100 or n not in ("us_praia", "us_palmeiras")]   # palms only in the south
                twin = {n: min([np.hypot(x-u, y-v) for u, v, m, _ in out if m == n], default=1e6) for n in town}
                out.append((x, y, max(town, key=twin.get), 78+int(dice(a, b, 15)*40)+128*(dice(a, b, 16) < .5)))
                beside.append((x, y, 66))
            kind = {FOREST: "forest", FIELD: "field", FARM: "field"}.get(land.soil[j, i])
            if not kind or not land.land[j, i] or dice(a, b, 13) > dict(forest=.8, field=.16)[kind] or any(np.hypot(x-u, y-v) < r for u, v, r in clear):
                continue
            wood = WOODS[country.region("mundo", i//COLS, j//ROWS)][kind]
            out.append((x, y, wood[int(dice(a, b, 14)*len(wood))], 75+int(dice(a, b, 15)*45)+128*(dice(a, b, 16) < .5)))
    return [(int(x), int(y), names.index(n), s) for x, y, n, s in out if n in names]


def chart(packed):
    """The blob of the flight and what the pack's table needs to know of it."""
    base = ground()
    ports = airfields()
    fields = [field(p) for p in ports]
    for port, im in zip(ports, fields):
        x, y = runway(port)
        small = im.reduce(2*FINE)
        small.putalpha(small.getchannel("A").point(lambda a: 255*(a > 127)))
        base.paste(small, ((x-FIELD_W//2)//2, (y-FIELD_H//2)//2), small)
    # One palette for land, sea and airfields. The rare bright paint gets its place by being shown again.
    sample = Image.new("RGB", (base.width//2, base.height//2+FIELD_H*2*len(fields)))
    sample.paste(base.resize((base.width//2, base.height//2), Image.Resampling.NEAREST))
    for n, im in enumerate(fields):
        sample.paste(im.convert("RGB"), (0, base.height//2+n*FIELD_H*2))
    pal = sample.quantize(colors=250, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    colors = np.zeros((256, 3), int)
    colors[1:251] = np.array((pal.getpalette()+[0]*750)[:750]).reshape(-1, 3)
    number = lambda im: np.asarray(im.convert("RGB").quantize(palette=pal, dither=Image.Dither.NONE)).astype("u1")+1
    known, level, sea = {}, [], []
    lights = np.zeros((base.height, base.width), bool)
    land = Land("mundo")
    town = np.kron(land.soil == CITY, np.ones((16, 16), bool))
    rng = np.random.default_rng(3)
    spots = rng.random((base.height//5, base.width//5)) < .34
    lights[2:2+spots.shape[0]*5:5, 2:2+spots.shape[1]*5:5] = spots
    lights &= town
    pictures = [number(base.reduce(2**k) if k else base) for k in range(LEVELS)]
    street = np.array([[206, 176, 140]])
    colors[LAMP] = street
    corner = pictures[0][:128, :128].copy()
    deep = np.unique(corner)
    plain = np.bincount(corner.ravel()).argmax()
    colors[list(GLINT)] = colors[plain]
    # The strokes on the open sea glitter in turns.
    stroke = corner != plain
    part = (np.add.outer(np.arange(128)//8*5, np.arange(128)//16*3) % 2).astype(bool)
    corner[stroke & part], corner[stroke & ~part] = GLINT
    group = [max(4 >> k, 1) for k in range(LEVELS)]
    for k, p in enumerate(pictures):
        own = p[:group[k]*32, :group[k]*32] if k else corner
        sea.append((np.unique(pictures[k][:128 >> min(k, 2), :128 >> min(k, 2)]), len(known)))
        for r in range(group[k]):
            for c in range(group[k]):
                known[own[r*32:r*32+32, c*32:c*32+32].tobytes()+bytes((k, r, c))] = len(known)
    for k, p in enumerate(pictures):
        lit = lights if not k else lights[:lights.shape[0]//2**k*2**k, :lights.shape[1]//2**k*2**k].reshape(lights.shape[0]//2**k, 2**k, -1, 2**k).any((1, 3))
        if k > 1:
            lit &= rng.random(lit.shape) < (.7, .5)[k-2]
        p[lit] = LAMP
        level.append(tiles(p, known, sea[k], group[k]))
    fine = []
    for im in fields:
        p = number(im)
        p[np.asarray(im)[..., 3] < 128] = CLEAR
        fine.append(tiles(p, known))
    names = list(ART)
    assert len(names) <= 44, "the engine holds 44 kinds of picture (CW_AIR_ART)"
    blob = bytearray(HEAD)
    def put(data):
        blob.extend(bytes(-len(blob) % 4))
        blob.extend(data)
        return len(blob)-len(data)
    head = rgb565(colors)
    for t in level:
        head += struct.pack("<I2H", put(t.tobytes()), t.shape[1], t.shape[0])
    for port, t in zip(ports, fine):
        x, y = runway(port)
        head += struct.pack("<I2H", put(t.tobytes()), x-FIELD_W//2, y-FIELD_H//2)
    table = []
    for n in names:
        p, c = sprite(n)
        table.append(struct.pack("<4H2I", p.shape[1], p.shape[0], ART[n][0], len(c), put(rgb565(c)), put(p.tobytes())))
    stand = things(names)
    art, where = put(b"".join(table)), put(b"".join(struct.pack("<2H2B", *t) for t in stand))
    frames = []
    for name in CABINS:
        cabin = np.asarray(Image.open(ROOT/f"assets/voo/{name}.png").convert("RGBA"))
        open_ = cabin[..., 3] < 128
        pane = np.zeros((480, 2), "<u2")
        for y in range(480):
            xs = np.nonzero(open_[y])[0]
            if len(xs):
                pane[y] = xs[0], xs[-1]+1
        q = Image.fromarray(cabin[..., :3]).quantize(colors=255, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
        ink = np.array((q.getpalette()+[0]*765)[:765]).reshape(-1, 3)
        frames.append(put(pane.tobytes()+rgb565(np.vstack([[0, 0, 0], ink]))+packed(np.where(open_, 0, np.asarray(q)+1).astype("u1").tobytes(), 640)))
    frame = put(struct.pack(f"<{len(frames)}I", *frames))
    pool = put(b"".join(key[:1024] for key in known))
    head += struct.pack("<5I4H", pool, art, where, frame, len(blob)-pool, len(known), len(names), len(stand), len(PLANES)) + bytes(4)
    assert len(head) == HEAD and len(known) < 65536
    blob[:HEAD] = head
    print(f"flight: {len(known)} tiles, {len(names)} pictures, {len(stand)} things, {len(blob)/1e6:.1f} MB", flush=True)
    return bytes(blob)


if __name__ == "__main__":
    ground().save(KEPT/"carta.png")
