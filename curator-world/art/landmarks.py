"""Stand-ins for the shops and landmarks that have no picture on the new camera yet.

Takes the old front view, gives it a roof and a right side on the street's own slopes, and files it in
assets/cidade and world/cidade.json marked "old". A new picture of the same name replaces it for good.
Run from curator-world: python3 art/landmarks.py"""
import json
import sys
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT), str(ROOT/"art")]
from composer import cut, lean, load
from depth import INK, deepen, solid


def stand(im, eave, depth, foot, kind):
    """The roof recedes to the upper right, one across for two up, and the right wall shows. `foot` is its own width."""
    out = Image.new("RGBA", (max(im.width, foot)+depth//2+2, im.height))
    a = solid(im)

    def right_edge(y):
        span = a.crop((0, y, im.width, y+1)).getbbox()
        return span[2]-1 if span else 0

    if depth:
        low = max(eave+24, im.height*2//3)
        right = max((x for x in range(max(0, foot-40), min(foot, im.width)) if a.getpixel((x, min(low, im.height-8))) >= 128), default=foot-1)
        top = eave or a.crop((right-7, 0, right-6, im.height)).getbbox()[1]+depth+10
        wall = im.crop((right-7, top, right-6, im.height)).resize((1, im.height-top))
        r, g, b, m = wall.split()
        wall = Image.merge("RGBA", [c.point(lambda v, k=k: round(v*k)) for c, k in ((r, .6), (g, .57), (b, .66))]+[m])
        for j in range(depth//2, 0, -1):
            out.paste(wall, (right+j, top-2*j), wall)
        pen = ImageDraw.Draw(out)
        pen.line((right+1, im.height-1, right+depth//2, im.height-1-depth), fill=INK)
        pen.line((right+depth//2+1, top-depth, right+depth//2+1, im.height-1-depth), fill=INK)
    if kind == "slopes":  # A hipped roof: its right face lies in the shade, between the ridge and the back corner.
        ridge = a.getbbox()[1]
        back = min(depth, eave-ridge-2)
        corner, end = right_edge(eave-4), right_edge(ridge+3)+(eave-ridge)//2
        face = [(corner-1, eave-1), (corner+back//2+1, eave-1-back), (end, ridge)]
        mask = Image.new("L", out.size)
        ImageDraw.Draw(mask).polygon(face, fill=255)
        middle = im.crop((im.width//2-48, ridge+6, im.width//2+48, eave-8))
        tiles = Image.new("RGBA", out.size)
        for y in range(0, eave, middle.height):
            for x in range(0, out.width, 96):
                tiles.paste(middle, (x, y))
        r, g, b, m = tiles.split()
        tiles = Image.merge("RGBA", (r.point(lambda v: v*66//100), g.point(lambda v: v*58//100), b.point(lambda v: v*70//100), m.point(lambda v: 255)))
        out.paste(tiles, (0, 0), mask)
        ImageDraw.Draw(out).line(face+face[:1], fill=INK, width=2)
    roof = im.crop((0, 0, im.width, eave))
    for y in range(eave):
        row = roof.crop((0, y, im.width, y+1))
        out.paste(row, ((eave-y)//2, y), row)
    body = im.crop((0, eave, im.width, im.height))
    out.paste(body, (0, eave), body)
    if kind in ("slopes", "slab"):  # The eaves shade the top of the wall.
        shadow = Image.new("RGBA", out.size, (24, 14, 30, 0))
        fade = Image.new("L", out.size)
        for y in range(14):
            fade.paste(120-8*y, (0, eave+y, foot, eave+y+1))
        shadow.putalpha(ImageChops.multiply(fade, out.getchannel("A")))
        out.alpha_composite(shadow)
    return lean(out)


def file(book, name, im, spec):
    box = solid(im).getbbox()
    im = im.crop(box)
    im.putalpha(solid(im))
    im.save(ROOT/f"assets/cidade/{name}.png")
    book[name] = dict(at=[spec["at"][0]-box[0], spec["at"][1]-box[1]], wide=spec["wide"], size=list(im.size), kind=spec["kind"], old=1,
                      **({"door": spec["door"]} if "door" in spec else {}))


def main():
    path = ROOT/"world/cidade.json"
    book, props = json.loads(path.read_text()), load("assets.json")
    plain = {"azulejos", "turquesa", "rosa", "varanda", "azul", "muro_flor", "sobrado", "portao", "ocre", "cobogo", "vizinho"}
    streets = [room for room in (load(f"rooms/{key}.json") for key in load("index.json")) if not room["indoor"]]
    used = {o["prop_id"] for room in streets for o in room["objects"]}
    for name in sorted(used-plain):
        spec = props[name]
        roofed = spec.get("roof", ["box"])[0] != "box"
        if name in book and not book[name].get("old") or not (roofed or spec["size"][0] >= 160 and spec["solid_rects"][0][1] <= -2):
            continue
        im, eave, deep = deepen(name, spec, cut(spec), lambda n: cut(props[n]))
        wide = -(-spec["size"][0]//32)*32
        # Fronts drawn without a roof rule still need some body: the top edge serves as the ridge.
        im2 = stand(im, eave, deep, spec["size"][0], spec["roof"][0]) if roofed else lean(im)
        file(book, name, im2, dict(at=(0, im.height), wide=wide, kind="building",
             **({"door": (spec["door_trigger"][0]+spec["door_trigger"][2]/2)*32} if "door_trigger" in spec else {})))
    bus = Image.open(ROOT/"assets/props/bus_706_traffic.png").convert("RGBA")
    bus = bus.crop(solid(bus).getbbox()).resize((182, 82), Image.Resampling.LANCZOS)
    for way, im in (("l", bus), ("o", bus.transpose(Image.Transpose.FLIP_LEFT_RIGHT))):
        file(book, f"carro_onibus_706_{way}", lean(im), dict(at=(91, 82-2), wide=182, kind="car"))
    path.write_text(json.dumps(book, ensure_ascii=False, indent=0))
    print(sorted(n for n in book if book[n].get("old")))


if __name__ == "__main__":
    main()
