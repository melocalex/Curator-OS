"""Cuts Antigravity's flight pictures: python3 art/voo_corte.py FOLDER, one PNG per thing in assets/voo.
The pictures stand on magenta; the names go from left to right, row by row."""
import sys
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

OUT = Path(__file__).resolve().parent.parent/"assets/voo"
SHEETS = dict(astros=["sol", "lua"], nuvens=[f"nuvem_{i}" for i in range(6)], aerodromo=["torre", "hangar", "terminal", "biruta", "caminhao"],
              marcos_br=["br_igreja", "br_casas", "br_carnaubas", "br_mangueira", "br_mesa"],
              marcos_jp=["jp_fuji", "jp_cidade", "jp_pagode", "jp_cedros", "jp_cerejeira"],
              marcos_us=["us_chicago", "us_nova_york", "us_butte", "us_abetos", "us_celeiro"],
              quarteiroes=["br_bairro", "br_predios", "br_mercado", "jp_casas", "jp_predios", "us_rua"], fuji=["jp_fuji"],
              cidades=["us_palmeiras", "us_praia", "us_torres", "jp_castelo"],
              avioes=["aviao_bimotor", "aviao_jato", "aviao_biplano"])   # the later sheet wins


def wider(mask, n):
    return np.asarray(Image.fromarray(mask).filter(ImageFilter.MaxFilter(2*n+1)))


def clear(im):
    """Magenta becomes nothing, and what it has tinged takes the colour of its clean neighbour."""
    p = np.asarray(im.convert("RGB")).astype(int)
    pink = np.minimum(p[..., 0], p[..., 2])-p[..., 1]
    gone = pink > 90
    dirty = gone | wider(gone, 3) & (pink > 28)
    tinged = dirty & ~gone
    for _ in range(6):
        for way, axis in ((1, 0), (-1, 0), (1, 1), (-1, 1)):
            q, d = np.roll(p, way, axis), np.roll(dirty, way, axis)
            take = tinged & dirty & ~d
            p[take], dirty[take] = q[take], False
    return Image.fromarray(np.dstack([p, np.where(gone, 0, 255)]).astype("uint8"))


def pieces(solid):
    """What hangs together, found at a quarter of the size, the largest first: its box and where it is."""
    small = Image.fromarray((wider(solid, 5)*255).astype("uint8")).reduce(4).point(lambda a: 255*(a > 0))
    out = []
    while True:
        q = np.asarray(small)
        ys, xs = np.nonzero(q == 255)
        if not len(ys):
            return [found[1:] for found in sorted(out, key=lambda f: -f[0])]
        ImageDraw.floodfill(small, (int(xs[0]), int(ys[0])), 100)
        own = np.asarray(small) == 100
        ys, xs = np.nonzero(own)
        out.append((len(ys), (int(xs.min())*4, int(ys.min())*4, int(xs.max())*4+4, int(ys.max())*4+4), own))
        small = small.point(lambda a: 0 if a == 100 else a)


def shrink(im, size):
    """Smaller with hard edges: colours are mixed without the clear pixels."""
    p = np.asarray(im).astype("float32")
    a = p[..., 3:]/255
    small = lambda q: np.asarray(Image.fromarray(q).resize(size, Image.Resampling.BOX))
    solid = small(a[..., 0])
    rgb = np.dstack([small(p[..., i]*a[..., 0]) for i in range(3)])/np.maximum(solid, 1e-3)[..., None]
    return Image.fromarray(np.dstack([rgb.clip(0, 255), 255*(solid >= .5)]).astype("uint8"))


def main(folder):
    OUT.mkdir(exist_ok=True)
    for name in ("cabine", "jato", "biplano"):
        if (folder/f"{name}.png").exists():
            shrink(clear(Image.open(folder/f"{name}.png")), (640, 480)).save(OUT/f"{name}.png")
    if (folder/"pista.png").exists():   # the block model: 5 pixels to a floor pixel, 42 of them on each side of the middle line
        im = Image.open(folder/"pista.png").convert("RGB").resize((1344, 756), Image.Resampling.LANCZOS)
        im.crop((1344-1300, 378-210, 1344, 378+210)).resize((520, 168), Image.Resampling.BOX).save(OUT/"pista.png")
    for sheet, names in SHEETS.items():
        if not (folder/f"{sheet}.png").exists():
            continue
        im = clear(Image.open(folder/f"{sheet}.png"))
        rows = []
        for box, own in sorted(pieces(np.asarray(im)[..., 3] > 0)[:len(names)], key=lambda f: f[0][3]):   # one row stands on one line
            if rows and box[1] < rows[-1][0][0][3]-10:
                rows[-1].append((box, own))
            else:
                rows.append([(box, own)])
        found = [f for row in rows for f in sorted(row, key=lambda f: f[0])]
        print(sheet, len(found), [(b[2]-b[0], b[3]-b[1]) for b, _ in found])
        for name, (box, own) in zip(names, found):
            alone = np.asarray(im).copy()
            alone[..., 3] *= np.kron(own, np.ones((4, 4), bool))[:im.height, :im.width]
            piece = Image.fromarray(alone).crop(box)
            piece = piece.crop(piece.getbbox())
            wide = (np.asarray(piece)[..., 3] > 0).sum(1)
            if len(wide) > 40 and wide[-2] > wide[-9]*1.04:   # a drawn ground line sticks out under the foot
                piece = piece.crop((0, 0, piece.width, piece.height-5))
                piece = piece.crop(piece.getbbox())
            k = 46/piece.height if sheet == "astros" else min(.5, 440/max(piece.size))
            shrink(piece, (max(1, round(piece.width*k)), max(1, round(piece.height*k)))).save(OUT/f"{name}.png")


if __name__ == "__main__":
    main(Path(sys.argv[1]))
