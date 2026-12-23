"""Four real sweeping poses for Vó Lia, from the one drawing whose broom handle is whole."""
import sys, math
from pathlib import Path
from PIL import Image, ImageDraw
A = str(Path(__file__).resolve().parent.parent/"assets")+"/"
s = Image.open(A + "seated.png").convert("RGBA"); C = 627
UP = 27                                         # the bun starts above the grid line
b = s.crop((C, C - UP, 2 * C, 2 * C - UP))
pivot = (301, 372 + UP)                         # lower hand
FLOOR = 619
mask = Image.new("L", b.size, 0)
ImageDraw.Draw(mask).polygon([(x, y + UP) for x, y in ((303, 392), (322, 378), (372, 440), (420, 462), (560, 600), (530, 627), (330, 627), (338, 470))], fill=255)
broom = Image.new("RGBA", b.size); broom.paste(b, (0, 0), mask)
body = b.copy(); body.paste((0, 0, 0, 0), (0, 0), mask)
out = Image.new("RGBA", (2 * C, 2 * C))
for i, (turn, lean) in enumerate(((-9, 0), (3, 5), (17, 12), (30, 18))):   # broom out, then pulled in to the feet
    pose = body.copy()
    swung = broom.rotate(-turn, Image.Resampling.BICUBIC, center=pivot)
    low = swung.getchannel("A").point(lambda a: 255 if a > 128 else 0).getbbox()[3]
    k = min(1, (FLOOR - pivot[1]) / (low - pivot[1]))   # seen from above, an upright broom looks shorter
    pose.alpha_composite(swung.transform(swung.size, Image.Transform.AFFINE, (1, 0, 0, 0, 1 / k, pivot[1] - pivot[1] / k), Image.Resampling.BICUBIC))
    foot = FLOOR
    pose = pose.transform(pose.size, Image.Transform.AFFINE, (1, lean / foot * -1, lean, 0, 1, 0), Image.Resampling.BICUBIC)
    out.paste(pose, (i % 2 * C, i // 2 * C))
out.save(A + "lia_varre.png")
v = Image.new("RGB", (C * 4, C), (128, 140, 128))
for i in range(4): p = out.crop((i % 2 * C, i // 2 * C, i % 2 * C + C, i // 2 * C + C)); v.paste(p, (i * C, 0), p)
v.resize((1200, 300)).save(Path(__file__).resolve().parents[2]/"build/lia.png")
