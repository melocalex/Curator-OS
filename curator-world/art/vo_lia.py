"""Grandma Lia's extra hours and her dog, put together from drawings the game already has.

Run by hand after changing the sources: python3 art/vo_lia.py. Writes assets/lia_dia.png and assets/fuba.png."""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path[:0] = [str(ROOT.parent/"build/world-deps")]
from PIL import Image, ImageDraw

CELL, DOT = 627, 9  # One dot of the finished sprite is about nine pixels of the drawing.
INK, WHITE, SHADE = (24, 12, 20), (250, 248, 240), (206, 196, 200)


def cell(name, grid, i):
    im = Image.open(ROOT/"assets"/name).convert("RGBA")
    w, h = im.width//grid, im.height//grid
    return im.crop((i % grid*w, i//grid*h, i % grid*w+w, i//grid*h+h))


def dots(im, x, y, rows, colors):
    pen = ImageDraw.Draw(im)
    for j, row in enumerate(rows):
        for i, c in enumerate(row):
            if c != ".":
                pen.rectangle((x+i*DOT, y+j*DOT, x+i*DOT+DOT-1, y+j*DOT+DOT-1), fill=colors[c]+(255,))


CUP = ["#####..", "#www###", "#wws#.#", "#wws###", ".####.."]
STEAM = [["..s.", ".s..", "..s."], [".s..", "..s.", ".s.."]]
LACE = ["##############", "#wpwwpwwpwwpw#", "#pwppwppwppwp#", "#wpwwpwwpwwpw#", "#pwppwppwppwp#", "##############", ".#.#.#.#.#.#.#"]
NEEDLE = [["....y", "...y.", "..y..", ".y..."], ["y....", ".y...", "..y..", "...y."]]
CAN = ["....#####...", "...#.....#..", "##.########.", "#g##gGGGGg#.", ".#gggGGGGg#.", "..##gGGGGg#.", "...#gggggg#.", "...########."]
DROPS = [["b..", "...", ".b.", "...", "b.."], ["...", ".b.", "b..", "..b", ".b."]]


def lia():
    sheet = Image.new("RGBA", (4*CELL, 4*CELL))
    colors = {"#": INK, "w": WHITE, "s": SHADE, "p": (226, 120, 168), "y": (240, 206, 96), "g": (44, 128, 84), "G": (84, 180, 116), "b": (112, 190, 236)}
    sitting, standing = cell("lia.png", 2, 0), cell("lia.png", 2, 1)
    ImageDraw.Draw(standing).rectangle((400, 0, CELL, 118), fill=(0, 0, 0, 0))  # The greeting marks.
    out = []
    for i in range(2):
        im = sitting.copy()
        dots(im, 336, 306, CUP, colors)
        dots(im, 336, 270, STEAM[i], colors)
        out.append(im)
    for i in range(2):
        im = sitting.copy()
        dots(im, 292, 356, LACE, colors)
        dots(im, 330 if i else 372, 326, NEEDLE[i], colors)
        out.append(im)
    for i in range(2):
        im = standing.copy()
        dots(im, 82, 372, CAN, colors)
        dots(im, 64, 420, DROPS[i], colors)
        out.append(im)
    for i, im in enumerate(out):
        sheet.paste(im, (i % 4*CELL, i//4*CELL))
    sheet.save(ROOT/"assets/lia_dia.png", optimize=True)


def white(im, spots):
    """A white dog keeps the shading of the brown one and its colour only on a few patches."""
    px = im.load()
    for y in range(im.height):
        for x in range(im.width):
            r, g, b, a = px[x, y]
            tongue = r > 170 and g < 140 and b > 100
            if a < 128 or tongue or any((x-u)**2/w**2+(y-v)**2/h**2 < 1 for u, v, w, h in spots):
                continue
            l = (30*r+59*g+11*b)//100
            k = min(255, int(l*1.32)) if l > 60 else l
            px[x, y] = (k, int(k*.965), int(k*.9), 255)
    return im


def fuba():
    side = 200
    sheet = Image.new("RGBA", (2*side, 2*side))
    sit = white(cell("library/flora_fauna/vira_lata_caramelo.png", 1, 0), [(18, 16, 20, 18), (82, 20, 20, 24), (108, 108, 20, 16)])
    tail = sit.crop((126, 78, 156, 144))
    body = sit.copy()
    body.paste((0, 0, 0, 0), (128, 78, 156, 144))
    for i, turn in enumerate((0, 24)):
        im = Image.new("RGBA", (side, side))
        moved = Image.new("RGBA", (side, side))
        moved.paste(tail, (10+126, 10+78))
        moved = moved.rotate(turn, Image.Resampling.NEAREST, center=(10+127, 10+136))
        im.alpha_composite(moved)
        im.alpha_composite(body, (10, 10))
        sheet.paste(im, (i*side, 0))
    nap = white(cell("actors.png", 4, 15).crop((27, 141, 268, 241)), [(138, 42, 26, 34), (52, 30, 34, 22)])
    nap.thumbnail((side, side), Image.Resampling.NEAREST)
    sheet.paste(nap, (0, side))
    sheet.save(ROOT/"assets/fuba.png", optimize=True)


if __name__ == "__main__":
    lia()
    fuba()
