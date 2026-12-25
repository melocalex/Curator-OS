"""Lay patterned cement tiles on Grandma Lia's floor. Reads and rewrites assets/casa_lia.png; the painted light stays.

Run once from curator-world/ on the picture with the plain floor: python3 art/ladrilho.py"""
import numpy as np
from PIL import Image, ImageFilter
from pathlib import Path

PATH = Path(__file__).resolve().parent.parent/"assets/casa_lia.png"
CREAM, CLAY, SAGE, LINE = (222, 194, 152), (190, 116, 84), (138, 152, 120), (156, 116, 90)
BACK, FRONT, HALF_BACK, HALF_FRONT = 204, 457, 286, 309  # The floor on the 640x480 screen.
WIDE, DEEP = 36, 29  # One tile on the screen.

room = Image.open(PATH).convert("RGB")
w, h = room.size
s = w/640
y, x = np.mgrid[0:h*2, 0:w*2]/2/s
t = np.clip((y-BACK)/(FRONT-BACK), 0, 1)
half = HALF_BACK+(HALF_FRONT-HALF_BACK)*t
u, v = (x-320)/half*HALF_FRONT/WIDE, (y-BACK)/DEEP
a, b = np.abs((u % 1)-.5), np.abs((v % 1)-.5)
corner = np.hypot(.5-a, .5-b)
tone = np.zeros((*u.shape, 3))
tone[:] = CREAM
tone[corner < .34] = SAGE
tone[(corner < .34) & (corner > .27)] = LINE
tone[corner < .13] = CLAY
tone[a+b < .26] = CLAY
tone[(a+b < .26) & (a+b > .19)] = LINE
tone[a+b < .08] = CREAM
border = (np.abs(x-320) > half-22) | (y < BACK+14)  # A plain band runs round the walls.
tone[border] = CLAY
tone[(a > .485) | (b > .48)] = np.array(LINE)*1.1
inside = (y >= BACK) & (y < FRONT) & (np.abs(x-320) < half)
tiles = Image.fromarray(np.clip(tone, 0, 255).astype("uint8")).resize((w, h), Image.LANCZOS)
mask = np.asarray(Image.fromarray((inside*255).astype("uint8")).resize((w, h), Image.LANCZOS))[..., None]/255
light = np.asarray(room.filter(ImageFilter.GaussianBlur(5*s/2)), float)
base = np.median(light[int((BACK+30)*s):int((FRONT-10)*s), int(80*s):int(560*s)].reshape(-1, 3), 0)
laid = np.clip(np.asarray(tiles, float)*np.clip(light/base, .35, 1.7)*.92, 0, 255)
Image.fromarray((np.asarray(room, float)*(1-mask)+laid*mask).astype("uint8")).save(PATH, optimize=True)
