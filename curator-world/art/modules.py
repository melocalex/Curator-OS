"""New houses out of approved ones. Every house shares one camera, so floors and roofs can be stacked.

Run from curator-world: python3 art/modules.py. It writes assets/cidade/casa_m*.png and their entries in world/cidade.json."""
import colorsys
import json
from pathlib import Path
from PIL import Image

HERE = Path(__file__).resolve().parents[1]
SHEETS = HERE/"assets/cidade"
# A part is a house and the heights, in pixels above the ground, where it is cut.
PARTS = {
    "a": ("casa_a", 0, 77), "a_roof": ("casa_a", 77, 999), "a2": ("casa_a2", 0, 75), "a2_roof": ("casa_a2", 75, 999),
    "c": ("casa_c", 0, 86), "c_roof": ("casa_c", 86, 999), "c2": ("casa_c2", 0, 89), "c2_roof": ("casa_c2", 89, 999),
    "d": ("casa_d", 0, 74), "d_up": ("casa_d", 74, 150), "d_roof": ("casa_d", 150, 999),
    "d2": ("casa_d2", 0, 86), "d2_up": ("casa_d2", 86, 172), "d2_roof": ("casa_d2", 172, 999),
    "h": ("casa_h", 0, 78), "p": ("player_house", 0, 78), "eletronica_roof": ("eletronica", 104, 999),
}
HOUSES = {
    "casa_m1": ("c", "a2_roof"), "casa_m2": ("a", "c_roof"), "casa_m3": ("d", "d_up", "c2_roof"), "casa_m4": ("c2", "d_up", "d_roof"),
    "casa_m5": ("a2", "d2_up", "c_roof"), "casa_m6": ("d", "a_roof"), "casa_m7": ("d2", "c2_roof"), "casa_m8": ("c", "d2_up", "c2_roof"),
    "casa_m9": ("h", "eletronica_roof"), "casa_m10": ("a", "d_up", "d2_roof"), "casa_m11": ("c2", "a_roof"), "casa_m12": ("a2", "c2_roof"),
}
SLOPE, SIDE = 1/8, -1.9
# Only casa_c has a plain side wall, so every stacked house borrows it, tinted like its own front.
TINT = {"casa_a": (.10, 1.75, 1.08), "casa_a2": (.10, 1.75, 1.08), "casa_d": (.47, 1.15, .87), "casa_d2": (.47, 1.3, .87), "casa_h": (.05, .5, 1.05)}


def tint(im, to):
    out, px = im.copy(), im.load()
    new = out.load()
    for y in range(im.height):
        for x in range(im.width):
            r, g, b, a = px[x, y]
            h, s, v = colorsys.rgb_to_hsv(r/255, g/255, b/255)
            if a and .54 < h < .66 and s < .5 and v > .45:
                new[x, y] = (*(round(c*255) for c in colorsys.hsv_to_rgb(to[0], min(1, s*to[1]), min(1, v*to[2]))), a)
    return out


def feet(im, at, wide):
    """Where the front wall meets the side wall on the ground."""
    a = im.getchannel("A").load()
    low = [next((y for y in range(im.height-1, -1, -1) if a[x, y] >= 128), None) for x in range(im.width)]
    corner = max(range(at[0]+wide-24, min(im.width, at[0]+wide+12)), key=lambda x: low[x] or 0)
    return corner, low[corner]


def stack(parts, book):
    house = {n: Image.open(SHEETS/f"{n}.png").convert("RGBA") for n in {PARTS[p][0] for p in parts}}
    wide = book[PARTS[parts[0]][0]]["wide"]
    plain = Image.open(SHEETS/"casa_c.png").convert("RGBA")
    out = Image.new("RGBA", (wide+140, 460))
    left, foot, up = 30, 400, 0
    for part in parts:
        name, low, high = PARTS[part]
        im, at = house[name], book[name]["at"]
        front = im, *feet(im, at, wide), low
        back = front if high == 999 else (tint(plain, TINT[name]) if name in TINT else plain, *feet(plain, book["casa_c"]["at"], 192), 0)
        room = min(high, 999)-low
        for x in range(out.width):
            # The corner is the fixed point; the front stretches a few columns so that every wall has the same width.
            u = x-left
            im, corner, floor, base = front if u <= wide else back
            sx = at[0]+u*(corner-at[0])/wide if 0 <= u <= wide else at[0]+u if u < 0 else corner+u-wide
            sx = round(sx)
            if not 0 <= sx < im.width:
                continue
            ground = floor+(sx-corner)*(SLOPE if sx <= corner else SIDE)
            here = foot+(u-wide)*(SLOPE if u <= wide else SIDE)
            top, bottom = round(ground)-room-base if high < 999 else 0, round(ground)-base+(4 if low == 0 else 0)
            top = max(0, top)
            if bottom > top:
                strip = im.crop((sx, top, sx+1, bottom))
                out.paste(strip, (x, round(here)-up-(round(ground)-base-top)), strip)
        up += room if high < 999 else 0
    box = out.getbbox()
    return out.crop(box), [left-box[0], round(foot-wide*SLOPE)-box[1]], wide


if __name__ == "__main__":
    path = HERE/"world/cidade.json"
    book = json.loads(path.read_text())
    for name, parts in HOUSES.items():
        im, at, wide = stack(parts, book)
        im.save(SHEETS/f"{name}.png", optimize=True)
        book[name] = dict(at=at, wide=wide, size=list(im.size), kind="building", door=book[PARTS[parts[0]][0]]["door"])
        print(name, parts, im.size, at)
    path.write_text(json.dumps(book, indent=0)+"\n")
