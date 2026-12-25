"""Television stands with other consoles, repainted from the stand that is already in the game.

  python3 art/consoles.py     writes assets/props/tv_*.png

The consoles are cut out of the painted cartridge scenes and shrunk, so what is on the stand is what gets inserted."""
import colorsys
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from composer import cut, load

# Outline of each console in the first frame of its scene, then its width on the stand and the pad's colour.
CUT = {
    "nes": ([(164, 199), (432, 199), (459, 322), (459, 380), (448, 436), (143, 436), (132, 380), (132, 322)], 38, (188, 176, 172)),
    "sega": ([(172, 213), (250, 213), (300, 207), (390, 210), (455, 218), (486, 402), (476, 440), (124, 440), (114, 402)], 38, (52, 46, 58)),
    "sms": ([(194, 201), (416, 201), (477, 408), (470, 437), (133, 437), (127, 408)], 38, (52, 46, 58)),
    "32x": ([(230, 203), (400, 203), (444, 236), (444, 272), (398, 300), (446, 306), (468, 428), (458, 451), (164, 451), (153, 428), (176, 306), (228, 300), (180, 272), (180, 236)], 34, (52, 46, 58)),
    "gb": ([(214, 202), (404, 202), (418, 214), (446, 480), (436, 499), (196, 499), (186, 480), (202, 214)], 22, None),
    "gba": ([(188, 232), (440, 232), (478, 250), (510, 360), (506, 392), (420, 431), (206, 431), (116, 392), (110, 360), (146, 250)], 38, None),
}
SCREEN = (41, 16, 95, 60)  # The glass, and where the old console stood.
OLD = (106, 45, 143, 69)
PADS = [(85, 75, 104, 84), (109, 75, 129, 84)]


def console(name, turn=None):
    outline, wide, _ = CUT[name]
    scene = Image.open(ROOT/f"assets/insert/{name}.png").convert("RGB").crop((0, 0, 724, 543))
    mask = Image.new("L", scene.size)
    ImageDraw.Draw(mask).polygon(outline, fill=255)
    box = mask.getbbox()
    size = (wide, round((box[3]-box[1])*wide/(box[2]-box[0])))
    small = scene.crop(box).resize(size, Image.Resampling.LANCZOS).filter(ImageFilter.UnsharpMask(1, 60, 0))
    a = np.asarray(small, float)*(1.02, 1.16, 1.28)  # The scenes are lit by a sunset, the rooms are not.
    if turn is not None:  # Another shell colour.
        for p in a.reshape(-1, 3):
            h, s, v = colorsys.rgb_to_hsv(*(np.clip(p, 0, 255)/255))
            if .6 < h < .9 and s > .15:
                p[:] = np.array(colorsys.hsv_to_rgb(turn, min(1, s*1.15), v))*255
    small = Image.fromarray(np.clip(a, 0, 255).astype("uint8")).convert("RGBA")
    small.putalpha(mask.crop(box).resize(size, Image.Resampling.BOX).point(lambda v: 255 if v > 127 else 0))
    # The same dark outline as every other prop.
    big = Image.new("RGBA", (size[0]+2, size[1]+2))
    shape = Image.new("L", big.size)
    shape.paste(small.getchannel("A"), (1, 1))
    big.paste((34, 20, 34, 255), mask=shape.filter(ImageFilter.MaxFilter(3)))
    big.alpha_composite(small, (1, 1))
    return big


def scene(kind):
    """What is running on the television: made up, never a frame of a real game."""
    w, h = SCREEN[2]-SCREEN[0], SCREEN[3]-SCREEN[1]
    im = Image.new("RGB", (w, h))
    d = ImageDraw.Draw(im)

    def rows(y0, y1, a, b):
        for y in range(y0, y1):
            t = (y-y0)//4*4/max(1, y1-y0)
            d.line((0, y, w, y), fill=tuple(round(p+(q-p)*t) for p, q in zip(a, b)))
    if kind == "castelo":  # A jumping game: hills, blocks, a small hero in yellow.
        rows(0, h, (92, 168, 236), (188, 226, 248))
        for x, y, r in ((6, 34, 11), (30, 36, 14), (50, 33, 10)):
            d.ellipse((x-r, y-r, x+r, y+r), fill=(70, 160, 92), outline=(38, 104, 70))
        for x, y in ((8, 6), (36, 9)):
            d.rounded_rectangle((x, y, x+11, y+4), 2, fill=(248, 250, 252))
        d.rectangle((0, 36, w, h), fill=(168, 92, 52))
        d.rectangle((0, 36, w, 37), fill=(106, 196, 84))
        for x in range(0, w, 6):
            d.line((x+(3 if x % 12 else 0), 39, x+(3 if x % 12 else 0), h), fill=(116, 58, 38))
        for x in (24, 29, 34):
            d.rectangle((x, 19, x+4, 23), fill=(238, 176, 62), outline=(132, 78, 30))
        d.rectangle((14, 29, 18, 35), fill=(250, 214, 70), outline=(60, 36, 40))
        d.rectangle((15, 26, 18, 29), fill=(186, 116, 74), outline=(60, 36, 40))
        d.rectangle((42, 31, 47, 35), fill=(200, 64, 70), outline=(60, 24, 40))
    elif kind == "pista":  # Running fast over checkered ground.
        rows(0, 28, (40, 88, 200), (140, 206, 250))
        d.polygon([(0, 26), (10, 14), (20, 24), (32, 10), (44, 24), (54, 17), (54, 30), (0, 30)], fill=(48, 128, 96))
        d.rectangle((0, 27, w, 30), fill=(96, 208, 74))
        for y in range(30, h, 5):
            for x in range(-5, w, 10):
                x0 = x+(5 if (y//5) % 2 else 0)
                d.rectangle((x0, y, x0+4, y+4), fill=(222, 142, 66))
                d.rectangle((x0+5, y, x0+9, y+4), fill=(138, 74, 42))
        d.ellipse((19, 17, 28, 26), fill=(230, 70, 60), outline=(70, 20, 40))
        d.line((8, 20, 16, 20), fill=(248, 250, 252))
        d.line((5, 24, 15, 24), fill=(248, 250, 252))
        for x in (36, 42, 48):
            d.ellipse((x, 20, x+4, 25), outline=(250, 214, 70))
    elif kind == "nave":  # Shooting between stars.
        rows(0, h, (16, 10, 40), (52, 24, 84))
        for i in range(26):
            d.point(((i*37) % w, (i*23) % h), fill=(210, 210, 250) if i % 3 else (250, 200, 120))
        d.polygon([(6, 18), (17, 22), (6, 26), (9, 22)], fill=(200, 214, 232), outline=(70, 80, 130))
        for x in (20, 27, 34):
            d.line((x, 22, x+3, 22), fill=(250, 226, 90))
        for x, y in ((42, 10), (45, 22), (41, 33)):
            d.ellipse((x, y, x+7, y+6), fill=(226, 70, 96), outline=(96, 20, 60))
        d.rectangle((2, 2, 16, 4), fill=(90, 220, 130))
    elif kind == "torre":  # A castle at night.
        rows(0, h, (34, 22, 74), (120, 60, 110))
        d.ellipse((36, 4, 47, 15), fill=(248, 236, 196))
        d.polygon([(3, h), (3, 17), (7, 12), (11, 17), (11, 23), (17, 23), (17, 13), (22, 6), (27, 13), (27, 27), (34, 27), (34, h)], fill=(26, 16, 42))
        for x, y in ((6, 20), (20, 16), (20, 28), (30, 32)):
            d.rectangle((x, y, x+2, y+3), fill=(250, 190, 84))
        d.rectangle((0, 38, w, h), fill=(62, 42, 72))
        d.rectangle((38, 30, 41, 37), fill=(214, 60, 60), outline=(40, 16, 34))
    else:  # A football match on the open channel, while someone plays on the handheld.
        rows(0, h, (56, 148, 74), (76, 176, 84))
        for y in range(0, h, 10):
            d.rectangle((0, y, w, y+4), fill=(66, 164, 80))
        d.line((26, 0, 26, h), fill=(226, 240, 220))
        d.ellipse((17, 13, 35, 31), outline=(226, 240, 220))
        for i, (x, y) in enumerate(((8, 10), (14, 28), (20, 18), (33, 8), (38, 26), (46, 15), (30, 34), (44, 36))):
            d.rectangle((x, y, x+1, y+3), fill=(250, 220, 70) if i % 2 else (236, 240, 250))
        d.point((29, 22), fill=(255, 255, 255))
        d.rectangle((2, 2, 14, 6), fill=(24, 36, 88))
    return im


def stand():
    """The stand with nothing on it but the television."""
    im = cut(load("assets.json")["tv_stand_lia"])
    clean = im.copy()
    clean.paste((0, 0, 0, 0), (OLD[0], OLD[1], im.width, 54))
    lace = im.crop((17, 56, 33, 69))
    for x in (106, 122, 138):
        part = lace if x != 138 else lace.crop((0, 0, 7, 13))
        clean.paste(part, (x, 56))
    clean.paste(im.crop((143, 54, 144, 56)).resize((37, 2)), (106, 54))
    # Under the pads: the same stretch of the left half, seen in a mirror.
    half = im.crop((17, 70, 75, 86)).transpose(Image.Transpose.FLIP_LEFT_RIGHT)
    clean.paste(half, (85, 70))
    clean.paste(half.crop((8, 0, 58, 2)), (93, 68))
    clean.paste(half.crop((0, 0, 11, 16)), (74, 70))
    return im, clean


def main():
    old, clean = stand()
    for out, name, show, turn in (("tv_nes", "nes", "castelo", None), ("tv_sega", "sega", "pista", None), ("tv_sms", "sms", "castelo", None),
                                  ("tv_32x", "32x", "nave", None), ("tv_gb", "gb", "jogo", None), ("tv_gba", "gba", "torre", None),
                                  ("tv_gba_rosa", "gba", "jogo", .93), ("tv_gba_azul", "gba", "nave", .55)):
        im = clean.copy()
        colour = CUT[name][2]
        if colour:  # Keep the two pads and their cables, in this console's colour.
            im.paste(old.crop((74, 66, 136, 86)), (74, 66))
            area = Image.new("L", im.size)
            for box in PADS:
                ImageDraw.Draw(area).rounded_rectangle(box, 4, fill=255)
            a = np.asarray(im, float).copy()
            light = a[..., :3].mean(2)/180
            tinted = np.dstack([np.clip(c*light, 0, 255) for c in colour]+[a[..., 3]])
            hit = (np.asarray(area) > 0) & (a[..., :3].max(2)-a[..., :3].min(2) < 45)  # Not the coloured buttons.
            im = Image.fromarray(np.where(hit[..., None], tinted, a).astype("uint8"), "RGBA")
        im.paste(scene(show), SCREEN[:2])
        glass = Image.new("RGBA", (SCREEN[2]-SCREEN[0], SCREEN[3]-SCREEN[1]))
        d = ImageDraw.Draw(glass)
        for y in range(0, glass.height, 2):
            d.line((0, y, glass.width, y), fill=(10, 8, 30, 34))
        d.polygon([(4, 0), (14, 0), (2, 20), (0, 20), (0, 8)], fill=(255, 255, 255, 34))
        for x, y in ((0, 0), (glass.width-1, 0), (0, glass.height-1), (glass.width-1, glass.height-1)):
            d.point((x, y), fill=(30, 22, 38, 255))
        im.alpha_composite(glass, SCREEN[:2])
        box = console(name, turn)
        im.alpha_composite(box, (125-box.width//2, 68-box.height))
        im.save(ROOT/f"assets/props/{out}.png")


if __name__ == "__main__":
    main()
