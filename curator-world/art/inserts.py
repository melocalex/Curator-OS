"""Prepare the painted cartridge scenes for the game.

  python3 art/inserts.py FOLDER     FOLDER holds insert_NAME/insert_NAME.png, each sheet four frames, two by two

The painter redraws the whole table in every frame, so the room creeps by about a pixel and its texture crawls.
Each frame is fitted back onto the first one, and wherever nothing happened the first frame's own pixels are kept:
only the hand, the cartridge, the light and the screen change. The dark rule between the frames is removed."""
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageFilter

ROOT = Path(__file__).resolve().parents[1]
W, H, EDGE = 724, 543, 4
# The painted folder and the platform it is for.
NAMES = {"nes": "nes", "mega": "sega", "master": "sms", "32x": "32x", "gb": "gb", "gba": "gba", "gg": "gg", "ngpc": "ngpc", "pc": "ports"}
# Things that never move: curtain, books, cup, crochet, lace, plant, near edge of the table, left end of the pad.
STILL = [(20, 12, 180, 90), (8, 130, 76, 262), (72, 102, 138, 236), (8, 276, 104, 382), (142, 108, 200, 172),
         (590, 20, 712, 110), (640, 110, 712, 196), (200, 500, 440, 532), (8, 470, 150, 532)]


def frames(path):
    sheet = Image.open(path).convert("RGB")
    assert sheet.size == (2*W, 2*H), path
    return [sheet.crop((x*W, y*H, x*W+W, y*H+H)) for y in (0, 1) for x in (0, 1)]


def grey(im):
    return np.asarray(im.convert("L"), float)


def offset(a, b, box, reach=3):
    """How far this patch moved, to a fraction of a pixel."""
    x0, y0, x1, y1 = box
    cost = np.array([[np.abs(a[y0:y1, x0:x1]-b[y0+dy:y1+dy, x0+dx:x1+dx]).mean()
                      for dx in range(-reach, reach+1)] for dy in range(-reach, reach+1)])
    j, i = np.unravel_index(cost.argmin(), cost.shape)

    def fine(line, k):
        if not 0 < k < 2*reach:
            return k-reach
        l, m, r = line[k-1], line[k], line[k+1]
        return k-reach+.5*(l-r)/(l-2*m+r)
    return fine(cost[j], i), fine(cost[:, i], j)


def fit(first, im):
    """The scale and shift, on each axis, that put this frame back on the first."""
    a, b = grey(first), grey(im)
    moved = np.array([offset(a, b, box) for box in STILL])
    centre = np.array([((x0+x1)/2, (y0+y1)/2) for x0, y0, x1, y1 in STILL])
    line = []
    for axis in (0, 1):
        keep = np.abs(moved[:, axis]-np.median(moved[:, axis])) < 1.2
        line.append(np.polyfit(centre[keep, axis], moved[keep, axis], 1))
    (sx, tx), (sy, ty) = line
    return im.transform(im.size, Image.Transform.AFFINE, (1+sx, 0, tx, 0, 1+sy, ty), Image.Resampling.BICUBIC), line


def steady(first, im):
    """Keep the first frame's pixels wherever this frame only differs by the painter's grain."""
    gap = np.abs(np.asarray(first, float)-np.asarray(im, float)).max(2)
    near = Image.fromarray(np.clip(gap, 0, 255).astype("uint8")).filter(ImageFilter.GaussianBlur(5))
    amount = np.clip((np.asarray(near, float)-15)/11, 0, 1)
    mask = Image.fromarray((amount*255).astype("uint8")).filter(ImageFilter.MaxFilter(7)).filter(ImageFilter.GaussianBlur(3))
    return Image.composite(im, first, mask), np.asarray(mask).mean()/255


def rim(im):
    """Paint over the rule at the border with the pixels just inside it."""
    core = np.asarray(im)[EDGE:H-EDGE, EDGE:W-EDGE]
    return Image.fromarray(np.pad(core, ((EDGE, EDGE), (EDGE, EDGE), (0, 0)), "edge"))


def push_in(shots):
    """The painter emptied the bay in the last frame. Show the back end of the cartridge resting inside, in the shade."""
    x0, y0, x1, y1 = 188, 362, 404, 384  # The cartridge's near end in the third frame, below the fingers.
    end = np.asarray(shots[2].crop((x0, y0, x1, y1)), float)*.62
    last = np.asarray(shots[3]).copy()
    last[y0-12:y1-12, x0:x1] = end.astype("uint8")
    return shots[:3]+[Image.fromarray(last)]


def main(folder):
    out = ROOT/"assets/insert"
    out.mkdir(exist_ok=True)
    for name, platform in NAMES.items():
        shots = [rim(im) for im in frames(Path(folder)/f"insert_{name}/insert_{name}.png")]
        done, notes = [shots[0]], []
        for im in shots[1:]:
            placed, line = fit(shots[0], im)
            kept, moving = steady(shots[0], rim(placed))
            done.append(kept)
            notes.append("%+.1f..%+.1f/%d%%" % (np.polyval(line[1], 0), np.polyval(line[1], H), moving*100))
        if name == "nes":
            done = push_in(done)
        sheet = Image.new("RGB", (2*W, 2*H))
        for i, im in enumerate(done):
            sheet.paste(im, (i % 2*W, i//2*H))
        sheet.save(out/f"{platform}.png", optimize=True)
        print(f"{platform:6} crept (top..foot) / redrawn:", *notes)


if __name__ == "__main__":
    main(sys.argv[1])
