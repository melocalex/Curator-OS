"""GBA-era 16x16 logical (32x32 screen) pixel-art tileset, animated sprites, and
portraits generator for Curator World CW03 — Praça da Faveira (Parque Piauí, Teresina).

Crafted with warm plum outlines, soft painterly grout/plaster, lush organic faveira
canopies, wall drop shadows, and ONE locked scale across every exterior & interior.
"""
from __future__ import annotations

import math
from PIL import Image, ImageDraw

# ── Master Palette (Mother 3 / Pokémon Emerald / Stardew Valley / Teresina 1996) ──
OUTLINE = (52, 28, 42, 255)      # Warm plum outline
OUT_DARK = (34, 16, 28, 255)
TRANSP = (0, 0, 0, 0)

# Exterior street & square
ASPHALT_0 = (76, 72, 86, 255)
ASPHALT_1 = (68, 64, 78, 255)
ASPHALT_2 = (86, 82, 96, 255)
STRIPE_W = (232, 224, 206, 255)

SIDEWALK_0 = (224, 209, 184, 255)
SIDEWALK_1 = (212, 196, 170, 255)
SIDEWALK_2 = (234, 222, 200, 255)
SIDEWALK_LINE = (182, 166, 144, 255)

PLAZA_0 = (216, 202, 178, 255)
PLAZA_1 = (202, 188, 164, 255)

BENCH_TOP = (122, 162, 190, 255)   # Iconic blue-grey concrete trim of Praça da Faveira
BENCH_HI = (162, 198, 222, 255)
BENCH_SIDE = (168, 160, 150, 255)
BENCH_DARK = (124, 116, 110, 255)

DIRT_0 = (164, 128, 92, 255)
DIRT_1 = (146, 112, 78, 255)
GRASS_0 = (104, 166, 78, 255)
GRASS_1 = (88, 146, 66, 255)
GRASS_HI = (142, 198, 98, 255)
GRASS_SH = (62, 108, 54, 255)

# Faveira / Castanhola trees
TRUNK_0 = (134, 86, 58, 255)
TRUNK_1 = (98, 58, 42, 255)
TRUNK_HI = (168, 116, 80, 255)
LEAF_DEEP = (38, 92, 54, 255)
LEAF_MID = (64, 142, 68, 255)
LEAF_LIT = (114, 186, 80, 255)
LEAF_HI = (168, 218, 102, 255)
BLOSSOM = (250, 218, 92, 255)

# Architecture (Teresina white chapisco, terracotta roof, turquoise Locadora)
WHITE_0 = (244, 238, 228, 255)
WHITE_1 = (232, 224, 212, 255)
WHITE_2 = (214, 204, 192, 255)
WHITE_HI = (252, 249, 244, 255)

TURQ_0 = (50, 186, 188, 255)
TURQ_1 = (38, 158, 164, 255)
TURQ_HI = (88, 212, 210, 255)

OCHRE_0 = (232, 188, 124, 255)
OCHRE_1 = (216, 170, 106, 255)
PINK_0 = (236, 174, 170, 255)
PINK_1 = (220, 154, 152, 255)
CREAM_0 = (242, 222, 188, 255)
CREAM_1 = (226, 202, 166, 255)

ROOF_0 = (212, 98, 54, 255)
ROOF_HI = (238, 136, 80, 255)
ROOF_1 = (172, 70, 40, 255)
ROOF_DARK = (118, 46, 34, 255)

GATE_0 = (214, 218, 222, 255)
GATE_1 = (176, 182, 190, 255)
GATE_DARK = (124, 132, 142, 255)

WOOD_0 = (172, 106, 60, 255)
WOOD_1 = (132, 78, 42, 255)
WOOD_HI = (208, 144, 86, 255)
WOOD_DARK = (86, 48, 30, 255)

AWNING_ORG = (236, 114, 46, 255)
AWNING_YEL = (246, 198, 58, 255)
AWNING_W = (248, 240, 224, 255)

# Cozy soft interior palette (no loud grid lines!)
TERRA_0 = (196, 104, 68, 255)
TERRA_1 = (186, 94, 60, 255)
TERRA_HI = (208, 118, 78, 255)
TERRA_GROUT = (164, 78, 52, 255)   # Soft warm terracotta grout!

SUN_TINT = (255, 228, 134, 255)
SAGE_WALL = (96, 168, 144, 255)
LILAC_WALL = (174, 138, 192, 255)
WARM_WALL = (244, 222, 196, 255)
WARM_WALL_D = (236, 210, 182, 255)

CRT_BODY = (86, 82, 98, 255)
CRT_HI = (128, 124, 144, 255)
CRT_DARK = (44, 40, 56, 255)

CAR_0 = (188, 194, 204, 255)
CAR_1 = (142, 148, 160, 255)
CAR_HI = (228, 232, 240, 255)
CAR_GLASS = (74, 112, 146, 255)


def new_tile(bg=TRANSP) -> Image.Image:
    return Image.new("RGBA", (16, 16), bg)


def blend_rgb(c1, c2, alpha: float):
    return (
        int(c1[0] * (1 - alpha) + c2[0] * alpha),
        int(c1[1] * (1 - alpha) + c2[1] * alpha),
        int(c1[2] * (1 - alpha) + c2[2] * alpha),
        255,
    )


def add_sunbeam(im: Image.Image, strength=0.34) -> Image.Image:
    out = im.copy()
    px = out.load()
    for y in range(16):
        for x in range(16):
            r, g, b, a = px[x, y]
            if a >= 128:
                px[x, y] = blend_rgb((r, g, b, 255), SUN_TINT, strength)
    return out


def add_shadow_overlay(im: Image.Image, strength=0.28, pattern="dapple") -> Image.Image:
    out = im.copy()
    px = out.load()
    for y in range(16):
        for x in range(16):
            r, g, b, a = px[x, y]
            if a < 128:
                continue
            if pattern == "dapple":
                in_sh = ((x * 3 + y * 5) % 11 < 7) and not ((x + y) % 7 == 0)
            elif pattern == "top":
                in_sh = y < 4
            else:
                in_sh = True
            if in_sh:
                s = strength * (1.0 - y * 0.16) if pattern == "top" else strength
                px[x, y] = blend_rgb((r, g, b, 255), (42, 28, 48, 255), max(0.0, s))
    return out


class TilesetBuilder:
    def __init__(self):
        self.tiles: list[Image.Image] = []
        self.flags: list[int] = []
        self.period: list[int] = []
        self.names: dict[str, int] = {}
        self.add("empty", new_tile(TRANSP), solid=False)

    def add(self, name: str, img: Image.Image, *, solid: bool = False,
            anim_frames: int = 1, period: int = 0, wind: bool = False) -> int:
        idx = len(self.tiles)
        flag = (1 if solid else 0) | (2 if anim_frames == 2 else 4 if anim_frames == 4 else 0) | (8 if wind else 0)
        self.tiles.append(img.convert("RGBA"))
        self.flags.append(flag)
        self.period.append(period)
        if name:
            self.names[name] = idx
        return idx

    def add_anim(self, name: str, frames: list[Image.Image], *, solid: bool = False,
                 period: int = 16, wind: bool = False) -> int:
        assert len(frames) in (2, 4)
        first = self.add(name, frames[0], solid=solid, anim_frames=len(frames), period=period, wind=wind)
        for k, fr in enumerate(frames[1:], start=1):
            self.add(f"{name}__f{k}", fr, solid=solid)
        return first

    def __getitem__(self, name: str) -> int:
        return self.names[name]


def _px_hash(x: int, y: int, seed: int = 0) -> int:
    v = (x * 73856093) ^ (y * 19349663) ^ (seed * 83492791)
    return (v ^ (v >> 13)) & 0xFF


def build_tileset() -> TilesetBuilder:
    tb = TilesetBuilder()

    # ── 1. GROUND TILES ───────────────────────────────────────────────────────
    def make_asphalt(stripe=None, seed=1):
        im = new_tile(ASPHALT_0)
        p = im.load()
        for y in range(16):
            for x in range(16):
                h = _px_hash(x, y, seed)
                if h < 30:
                    p[x, y] = ASPHALT_1
                elif h > 230:
                    p[x, y] = ASPHALT_2
        if stripe == "h":
            for x in range(3, 13):
                p[x, 7] = STRIPE_W
                p[x, 8] = STRIPE_W
        elif stripe == "v":
            for y in range(3, 13):
                p[7, y] = STRIPE_W
                p[8, y] = STRIPE_W
        return im

    asphalt = make_asphalt(seed=1)
    tb.add("asphalt", asphalt)
    tb.add("asphalt_h", make_asphalt("h", seed=2))
    tb.add("asphalt_v", make_asphalt("v", seed=3))
    tb.add("asphalt_sh", add_shadow_overlay(asphalt, 0.30, "dapple"))

    def make_sidewalk(curb=None, ramp=False, top_shadow=False):
        im = new_tile(SIDEWALK_0)
        p = im.load()
        for y in range(16):
            for x in range(16):
                h = _px_hash(x, y, 11)
                if h < 26:
                    p[x, y] = SIDEWALK_1
                elif h > 235:
                    p[x, y] = SIDEWALK_2
        for i in range(16):
            p[i, 15] = SIDEWALK_LINE
            p[15, i] = SIDEWALK_LINE
        if curb == "bottom":
            for x in range(16):
                p[x, 13] = SIDEWALK_2
                p[x, 14] = SIDEWALK_LINE
                p[x, 15] = OUTLINE
        elif curb == "top":
            for x in range(16):
                p[x, 0] = OUTLINE
                p[x, 1] = SIDEWALK_2
                p[x, 2] = SIDEWALK_LINE
        elif curb == "left":
            for y in range(16):
                p[0, y] = OUTLINE
                p[1, y] = SIDEWALK_2
        elif curb == "right":
            for y in range(16):
                p[15, y] = OUTLINE
                p[14, y] = SIDEWALK_2
        if ramp:
            for y in range(5, 16):
                for x in range(1, 15):
                    p[x, y] = SIDEWALK_2 if y < 10 else SIDEWALK_1
                p[1, y] = SIDEWALK_LINE
                p[14, y] = SIDEWALK_LINE
            for x in range(1, 15):
                p[x, 15] = OUTLINE
        if top_shadow:
            im = add_shadow_overlay(im, 0.22, "top")
        return im

    sw = make_sidewalk()
    tb.add("sidewalk", sw)
    tb.add("sidewalk_b", make_sidewalk("bottom", top_shadow=True))
    tb.add("sidewalk_t", make_sidewalk("top"))
    tb.add("sidewalk_l", make_sidewalk("left"))
    tb.add("sidewalk_r", make_sidewalk("right"))
    tb.add("sidewalk_ramp", make_sidewalk("bottom", ramp=True, top_shadow=True))
    tb.add("sidewalk_sh", add_shadow_overlay(sw, 0.26, "dapple"))

    def make_plaza(shade=False):
        im = new_tile(PLAZA_0)
        p = im.load()
        for y in range(16):
            for x in range(16):
                if x % 8 == 0 or y % 8 == 0:
                    p[x, y] = PLAZA_1
                elif _px_hash(x, y, 22) < 22:
                    p[x, y] = SIDEWALK_2
        return add_shadow_overlay(im, 0.28, "dapple") if shade else im

    tb.add("plaza", make_plaza(False))
    tb.add("plaza_sh", make_plaza(True))

    def make_grass(phase=0, shade=False, dirt_mix=False):
        im = new_tile(DIRT_0 if dirt_mix else GRASS_0)
        p = im.load()
        for y in range(16):
            for x in range(16):
                h = _px_hash(x, y, 31)
                if dirt_mix:
                    if h < 60:
                        p[x, y] = DIRT_1
                    elif h > 205:
                        p[x, y] = GRASS_1
                else:
                    if h < 45:
                        p[x, y] = GRASS_1
                    elif h > 225:
                        p[x, y] = GRASS_HI
        for bx, by in ((3, 6), (10, 12), (12, 4)):
            dx = 1 if phase == 1 else 0
            p[bx, by] = GRASS_SH if not dirt_mix else DIRT_1
            if bx + dx < 16 and by - 1 >= 0:
                p[bx + dx, by - 1] = GRASS_HI
        if not dirt_mix and _px_hash(phase, 3, 9) >= 0:
            # Tiny yellow fallen faveira petals on the grass
            p[6, 9] = BLOSSOM
        return add_shadow_overlay(im, 0.26, "dapple") if shade else im

    tb.add_anim("grass", [make_grass(0), make_grass(1)], period=26, wind=True)
    tb.add_anim("grass_sh", [make_grass(0, True), make_grass(1, True)], period=26, wind=True)
    tb.add("dirt_bed", make_grass(0, shade=True, dirt_mix=True))

    # Warm soft terracotta tiles (pleasant Stardew Valley look, subtle grout + wall drop shadow!)
    def make_terra(sun=False, wall_sh=False):
        im = new_tile(TERRA_0)
        p = im.load()
        for y in range(16):
            for x in range(16):
                if x == 15 or y == 15:
                    p[x, y] = TERRA_GROUT
                elif _px_hash(x, y, 41) < 26:
                    p[x, y] = TERRA_1
                elif _px_hash(x, y, 42) > 236:
                    p[x, y] = TERRA_HI
        if wall_sh:
            im = add_shadow_overlay(im, 0.24, "top")
        return add_sunbeam(im, 0.30) if sun else im

    tb.add("terra", make_terra(False, False))
    tb.add("terra_sh", make_terra(False, True))
    tb.add("terra_sun", make_terra(True, False))

    def make_banca_floor(sun=False, wall_sh=False):
        im = new_tile((200, 184, 154, 255))
        p = im.load()
        for y in range(16):
            for x in range(16):
                if x == 15 or y == 15:
                    p[x, y] = (176, 160, 132, 255)
                elif _px_hash(x, y, 44) < 28:
                    p[x, y] = (190, 174, 144, 255)
        if wall_sh:
            im = add_shadow_overlay(im, 0.22, "top")
        return add_sunbeam(im, 0.28) if sun else im

    tb.add("banca_fl", make_banca_floor(False, False))
    tb.add("banca_fl_sh", make_banca_floor(False, True))
    tb.add("banca_fl_sun", make_banca_floor(True, False))

    # Soft crochet rug (Vó Lia's house)
    def make_crochet_tile(ring: int):
        im = make_terra(False)
        p = im.load()
        cols = [(236, 132, 152, 255), (244, 206, 108, 255), (128, 186, 132, 255), (244, 232, 206, 255)]
        c0 = cols[ring % 4]
        c1 = blend_rgb(c0, WHITE_HI, 0.18)
        c2 = blend_rgb(c0, OUTLINE, 0.14)
        for y in range(16):
            for x in range(16):
                if (x + y) % 4 == 0:
                    p[x, y] = c1
                elif (x * 3 + y) % 5 == 0:
                    p[x, y] = c2
                else:
                    p[x, y] = c0
        return im

    tb.add("rug_lia_c", make_crochet_tile(0))
    tb.add("rug_lia_m", make_crochet_tile(1))
    tb.add("rug_lia_o", make_crochet_tile(2))
    tb.add("rug_lia_e", make_crochet_tile(3))

    # Sunrise woven rug (Locadora Rebobina) with cozy fringes!
    def make_sunrise_rug(kind: str):
        base = (222, 114, 54, 255) if kind == "sun" else (62, 136, 158, 255) if kind == "wave" else (242, 224, 186, 255)
        im = new_tile(base)
        p = im.load()
        for y in range(16):
            for x in range(16):
                if kind == "sun" and (x + y) % 5 == 0:
                    p[x, y] = (244, 188, 78, 255)
                elif kind == "wave" and ((x // 4 + y // 4) % 2 == 0):
                    p[x, y] = (86, 162, 180, 255)
                elif kind == "cream" and y % 4 == 0:
                    p[x, y] = (228, 204, 164, 255)
        return im

    tb.add("rug_loja_sun", make_sunrise_rug("sun"))
    tb.add("rug_loja_wave", make_sunrise_rug("wave"))
    tb.add("rug_loja_cream", make_sunrise_rug("cream"))

    im = make_terra(False)
    d = ImageDraw.Draw(im)
    d.rectangle([2, 4, 13, 13], fill=(184, 132, 74, 255), outline=OUTLINE)
    d.line([4, 7, 11, 7], fill=(232, 186, 118, 255))
    d.line([4, 10, 11, 10], fill=(232, 186, 118, 255))
    tb.add("doormat", im)

    # ── 2. EXTERIOR ARCHITECTURE ──────────────────────────────────────────────
    def make_wall(base, shade, hi, kind="plain"):
        im = new_tile(base)
        p = im.load()
        for y in range(16):
            for x in range(16):
                h = _px_hash(x, y, 51)
                if h < 22:
                    p[x, y] = shade
                elif h > 240:
                    p[x, y] = hi
        if kind == "bottom":
            for x in range(16):
                p[x, 13] = shade
                p[x, 14] = blend_rgb(shade, OUTLINE, 0.25)
                p[x, 15] = OUTLINE
        elif kind == "parapet":
            for x in range(16):
                p[x, 0] = OUTLINE
                p[x, 1] = hi
                p[x, 2] = hi
                p[x, 3] = shade
                p[x, 4] = OUTLINE
        return im

    tb.add("wall_w_top", make_wall(WHITE_0, WHITE_1, WHITE_HI, "parapet"), solid=True)
    tb.add("wall_w_mid", make_wall(WHITE_0, WHITE_1, WHITE_HI, "plain"), solid=True)
    tb.add("wall_w_bot", make_wall(WHITE_0, WHITE_1, WHITE_HI, "bottom"), solid=True)
    tb.add("wall_t_mid", make_wall(TURQ_0, TURQ_1, TURQ_HI, "plain"), solid=True)
    tb.add("wall_t_bot", make_wall(TURQ_0, TURQ_1, TURQ_HI, "bottom"), solid=True)
    tb.add("wall_o_mid", make_wall(OCHRE_0, OCHRE_1, CREAM_0, "plain"), solid=True)
    tb.add("wall_o_bot", make_wall(OCHRE_0, OCHRE_1, CREAM_0, "bottom"), solid=True)
    tb.add("wall_p_mid", make_wall(PINK_0, PINK_1, WHITE_0, "plain"), solid=True)
    tb.add("wall_p_bot", make_wall(PINK_0, PINK_1, WHITE_0, "bottom"), solid=True)
    tb.add("wall_c_mid", make_wall(CREAM_0, CREAM_1, WHITE_0, "plain"), solid=True)
    tb.add("wall_c_bot", make_wall(CREAM_0, CREAM_1, WHITE_0, "bottom"), solid=True)

    def make_roof(edge=None):
        im = new_tile(ROOF_0)
        p = im.load()
        for y in range(16):
            for x in range(16):
                col = x % 4
                row = y % 8
                if col == 0:
                    p[x, y] = ROOF_DARK
                elif col == 1:
                    p[x, y] = ROOF_HI
                elif col == 3:
                    p[x, y] = ROOF_1
                if row == 7:
                    p[x, y] = ROOF_DARK
                elif row == 0 and col in (1, 2):
                    p[x, y] = ROOF_HI
        if edge == "top":
            for x in range(16):
                p[x, 0] = OUTLINE
                p[x, 1] = ROOF_HI
                p[x, 2] = ROOF_DARK
        elif edge == "eave":
            for x in range(16):
                p[x, 13] = ROOF_HI
                p[x, 14] = ROOF_DARK
                p[x, 15] = OUTLINE
        return im

    tb.add("roof_top", make_roof("top"), solid=True)
    tb.add("roof_mid", make_roof(None), solid=True)
    tb.add("roof_eave", make_roof("eave"), solid=True)

    def make_gate(side: str, top: bool):
        im = new_tile(GATE_0)
        p = im.load()
        for y in range(16):
            for x in range(16):
                if x % 3 == 0:
                    p[x, y] = GATE_1
                elif x % 3 == 1:
                    p[x, y] = WHITE_HI if y < 12 else GATE_0
                else:
                    p[x, y] = GATE_DARK if y in (7, 14) else GATE_0
        d = ImageDraw.Draw(im)
        if top:
            d.rectangle([0, 0, 15, 2], fill=WHITE_0)
            d.line([0, 2, 15, 2], fill=OUTLINE)
        if side == "L":
            d.line([0, 0, 0, 15], fill=OUTLINE)
            d.line([15, 3 if top else 0, 15, 15], fill=OUTLINE)
            if not top:
                d.rectangle([12, 5, 13, 8], fill=OUTLINE)
        else:
            d.line([15, 0, 15, 15], fill=OUTLINE)
            d.line([0, 3 if top else 0, 0, 15], fill=OUTLINE)
            if not top:
                d.rectangle([2, 5, 3, 8], fill=OUTLINE)
        if not top:
            d.line([0, 15, 15, 15], fill=OUTLINE)
        return im

    tb.add("gate_tl", make_gate("L", True), solid=True)
    tb.add("gate_tr", make_gate("R", True), solid=True)
    tb.add("gate_bl", make_gate("L", False), solid=False)
    tb.add("gate_br", make_gate("R", False), solid=False)

    def make_door(bg_wall, open_shop=False, side="L"):
        im = new_tile(bg_wall)
        d = ImageDraw.Draw(im)
        if open_shop:
            d.rectangle([1 if side == "L" else 0, 0, 15 if side == "L" else 14, 15], fill=(64, 46, 62, 255))
            d.rectangle([3 if side == "L" else 0, 2, 15 if side == "L" else 12, 15], fill=(118, 76, 68, 255))
            for y in range(10, 16, 2):
                for x in range(3 if side == "L" else 0, 15 if side == "L" else 12, 2):
                    if ((x + y) // 2) % 2 == 0:
                        d.rectangle([x, y, x + 1, y + 1], fill=(224, 168, 114, 255))
            if side == "L":
                d.line([1, 0, 1, 15], fill=OUTLINE)
                d.line([2, 0, 2, 15], fill=WOOD_HI)
            else:
                d.line([14, 0, 14, 15], fill=OUTLINE)
                d.line([13, 0, 13, 15], fill=WOOD_HI)
        else:
            x0, x1 = (2, 15) if side == "L" else (0, 13)
            d.rectangle([x0, 0, x1, 15], fill=WOOD_0, outline=OUTLINE)
            d.rectangle([x0 + 2, 2, x1 - 2, 13], fill=WOOD_1)
            if side == "R":
                d.point((x0 + 2, 9), fill=AWNING_YEL)
        return im

    tb.add("door_shop_l", make_door(TURQ_0, True, "L"), solid=False)
    tb.add("door_shop_r", make_door(TURQ_0, True, "R"), solid=False)
    tb.add("door_house_l", make_door(CREAM_0, False, "L"), solid=False)
    tb.add("door_house_r", make_door(CREAM_0, False, "R"), solid=False)
    tb.add("door_ochre", make_door(OCHRE_0, False, "L"), solid=True)

    def make_window(wall_c, shutter_c=(134, 96, 174, 255), shop_win=False):
        im = make_wall(wall_c, blend_rgb(wall_c, OUTLINE, 0.08), blend_rgb(wall_c, WHITE_HI, 0.15), "plain")
        d = ImageDraw.Draw(im)
        if shop_win:
            d.rectangle([1, 2, 14, 13], fill=(42, 46, 74, 255), outline=OUTLINE)
            d.rectangle([2, 3, 13, 12], fill=(66, 74, 112, 255))
            for i, col in enumerate([(238, 94, 78, 255), (246, 206, 74, 255), (86, 196, 224, 255), (126, 212, 108, 255)]):
                d.rectangle([3 + i * 2 + (i // 2), 6, 4 + i * 2 + (i // 2), 11], fill=col)
            d.line([2, 3, 13, 3], fill=(142, 212, 238, 255))
        else:
            d.rectangle([1, 2, 3, 13], fill=shutter_c, outline=OUTLINE)
            d.rectangle([12, 2, 14, 13], fill=shutter_c, outline=OUTLINE)
            d.rectangle([4, 2, 11, 13], fill=(74, 96, 132, 255), outline=OUTLINE)
            d.line([7, 3, 7, 12], fill=WHITE_0)
            d.line([5, 7, 10, 7], fill=WHITE_0)
            d.line([5, 4, 6, 5], fill=(154, 206, 236, 255))
        return im

    tb.add("win_white", make_window(WHITE_0, (82, 124, 142, 255)), solid=True)
    tb.add("win_ochre", make_window(OCHRE_0, (134, 96, 174, 255)), solid=True)
    tb.add("win_cream", make_window(CREAM_0, (78, 136, 108, 255)), solid=True)
    tb.add("win_pink", make_window(PINK_0, (112, 138, 182, 255)), solid=True)
    tb.add("win_shop", make_window(TURQ_0, shop_win=True), solid=True)

    def make_awning(col1, col2, over=True):
        im = new_tile(TRANSP if over else TURQ_0)
        d = ImageDraw.Draw(im)
        y0 = 2
        for x in range(0, 16, 4):
            c = col1 if (x // 4) % 2 == 0 else col2
            d.rectangle([x, y0, x + 3, 13], fill=c)
            d.rectangle([x, 13, x + 3, 14], fill=blend_rgb(c, OUTLINE, 0.25))
            d.point((x + 1, 15), fill=OUTLINE)
            d.point((x + 2, 15), fill=OUTLINE)
        d.line([0, y0, 15, y0], fill=OUTLINE)
        return im

    tb.add("awning_org", make_awning(AWNING_ORG, AWNING_W, over=True), solid=False)
    tb.add("awning_yel", make_awning(AWNING_YEL, AWNING_W, over=True), solid=False)
    tb.add("awning_grn", make_awning((74, 166, 98, 255), AWNING_W, over=True), solid=False)

    def make_sign_tile(part: int):
        im = make_wall(TURQ_0, TURQ_1, TURQ_HI, "plain")
        d = ImageDraw.Draw(im)
        x0 = 2 if part == 0 else 0
        x1 = 13 if part == 3 else 15
        d.rectangle([x0, 3, x1, 13], fill=(246, 236, 212, 255), outline=OUTLINE)
        d.rectangle([x0 + (1 if part == 0 else 0), 4, x1 - (1 if part == 3 else 0), 12],
                    outline=(184, 72, 46, 255))
        red = (176, 54, 42, 255)
        patterns = [
            [(5, 6, 5, 10), (5, 10, 8, 10), (10, 6, 13, 10)],
            [(1, 6, 4, 10), (7, 6, 10, 10), (12, 6, 14, 10)],
            [(1, 6, 4, 10), (6, 6, 9, 10), (11, 6, 14, 10)],
            [(1, 6, 4, 10), (6, 6, 10, 10)],
        ]
        for bx0, by0, bx1, by1 in patterns[part]:
            d.rectangle([bx0, by0, bx1, by1], fill=red)
            if bx1 - bx0 >= 3 and by1 - by0 >= 3:
                d.rectangle([bx0 + 1, by0 + 1, bx1 - 1, by1 - 1], fill=(246, 236, 212, 255))
        return im

    for k in range(4):
        tb.add(f"sign_{k}", make_sign_tile(k), solid=True)

    pole_base = new_tile(TRANSP)
    d = ImageDraw.Draw(pole_base)
    d.rectangle([6, 0, 10, 14], fill=(182, 176, 166, 255), outline=OUTLINE)
    d.rectangle([7, 2, 9, 4], fill=OUTLINE)
    d.rectangle([7, 7, 9, 9], fill=OUTLINE)
    d.rectangle([5, 13, 11, 15], fill=(142, 136, 128, 255), outline=OUTLINE)
    tb.add("pole_base", pole_base, solid=True)

    pole_top = new_tile(TRANSP)
    d = ImageDraw.Draw(pole_top)
    d.rectangle([6, 0, 10, 15], fill=(188, 182, 172, 255), outline=OUTLINE)
    d.rectangle([7, 3, 9, 5], fill=OUTLINE)
    d.rectangle([7, 9, 9, 11], fill=OUTLINE)
    d.rectangle([2, 2, 14, 4], fill=(142, 136, 128, 255), outline=OUTLINE)
    d.line([0, 3, 15, 3], fill=OUT_DARK)
    tb.add("pole_top", pole_top, solid=False)

    lamp_base = new_tile(TRANSP)
    d = ImageDraw.Draw(lamp_base)
    d.rectangle([7, 0, 8, 14], fill=(82, 86, 98, 255))
    d.rectangle([6, 12, 9, 15], fill=(64, 68, 80, 255), outline=OUTLINE)
    tb.add("lamp_base", lamp_base, solid=True)

    lamp_top = new_tile(TRANSP)
    d = ImageDraw.Draw(lamp_top)
    d.rectangle([7, 5, 8, 15], fill=(82, 86, 98, 255))
    d.rectangle([4, 2, 11, 6], fill=(246, 224, 134, 255), outline=OUTLINE)
    d.rectangle([5, 1, 10, 2], fill=(64, 68, 80, 255))
    tb.add("lamp_top", lamp_top, solid=False)

    # ── 3. PRAÇA DA FAVEIRA BENCHES & ORGANIC LUSH TREES ──────────────────────
    def make_bench(orient: str):
        im = new_tile(TRANSP)
        d = ImageDraw.Draw(im)
        if orient == "h":
            d.rectangle([0, 4, 15, 9], fill=BENCH_TOP)
            d.line([0, 4, 15, 4], fill=OUTLINE)
            d.line([0, 5, 15, 5], fill=BENCH_HI)
            d.line([0, 9, 15, 9], fill=OUTLINE)
            d.rectangle([0, 10, 15, 14], fill=BENCH_SIDE)
            d.line([0, 14, 15, 14], fill=BENCH_DARK)
            d.line([0, 15, 15, 15], fill=OUTLINE)
        elif orient == "v":
            d.rectangle([4, 0, 11, 15], fill=BENCH_TOP)
            d.line([4, 0, 4, 15], fill=OUTLINE)
            d.line([5, 0, 5, 15], fill=BENCH_HI)
            d.line([10, 0, 10, 15], fill=BENCH_SIDE)
            d.line([11, 0, 11, 15], fill=OUTLINE)
        else:
            d.rectangle([2, 3, 13, 13], fill=BENCH_TOP, outline=OUTLINE)
            d.rectangle([4, 5, 11, 10], fill=BENCH_HI)
            d.line([3, 13, 12, 13], fill=BENCH_DARK)
        return im

    tb.add("bench_h", make_bench("h"), solid=True)
    tb.add("bench_v", make_bench("v"), solid=True)
    tb.add("bench_c", make_bench("c"), solid=True)

    # Thick gnarly Faveira trunk (solid, visible clearly below the canopy!)
    trunk = new_tile(TRANSP)
    d = ImageDraw.Draw(trunk)
    d.polygon([(4, 0), (12, 0), (12, 9), (15, 14), (12, 15), (4, 15), (1, 14), (4, 9)],
              fill=TRUNK_0, outline=OUTLINE)
    d.line([6, 1, 6, 13], fill=TRUNK_HI)
    d.line([9, 1, 10, 13], fill=TRUNK_1)
    d.line([11, 2, 12, 12], fill=TRUNK_1)
    tb.add("tree_trunk", trunk, solid=True)

    # Organic, scalloped, multi-puff GBA Faveira canopy (48x48 logical = 3x3 tiles sliced cleanly!)
    def make_canopy_sheet(phase: int) -> list[list[Image.Image]]:
        # Render the full 48x48 organic tree crown with overlapping foliage puffs!
        crown = Image.new("RGBA", (48, 48), TRANSP)
        dx = [0, 1, 0, -1][phase]
        dy = [0, 0, 1, 0][phase]
        # Overlapping circular puffs for rich non-square organic silhouette!
        puffs = [
            (24 + dx, 14 + dy, 13),
            (13 + dx, 20 + dy, 11),
            (35 + dx, 20 + dy, 11),
            (18 + dx, 30 + dy, 12),
            (30 + dx, 30 + dy, 12),
            (24 + dx, 23 + dy, 14),
            (10 + dx, 28 + dy, 8),
            (38 + dx, 28 + dy, 8),
        ]
        p = crown.load()
        for y in range(48):
            for x in range(48):
                best = 999.0
                for cx, cy, r in puffs:
                    dist = math.hypot(x - cx, y - cy) / r
                    if dist < best:
                        best = dist
                if best > 1.0:
                    continue
                # Light from upper-left + scalloped leaf cluster texture!
                lum = (44 - y) * 0.015 + (32 - x) * 0.008 + (1.0 - best) * 0.55
                cl = ((x - dx) // 3) * 7 + ((y - dy) // 3) * 13
                h = _px_hash(x - dx, y - dy, 88 + (cl & 7))
                if y > 35 or lum < 0.36:
                    col = LEAF_DEEP
                elif lum < 0.62:
                    col = LEAF_DEEP if h < 64 else LEAF_MID
                elif lum < 0.88:
                    col = LEAF_MID if h < 92 else LEAF_LIT
                else:
                    col = BLOSSOM if h > 244 else (LEAF_HI if h > 150 else LEAF_LIT)
                p[x, y] = col
        # Add warm plum outline around organic silhouette
        outlined = crown.copy()
        op = outlined.load()
        for y in range(48):
            for x in range(48):
                if p[x, y][3] == 0:
                    for nx, ny in ((x - 1, y), (x + 1, y), (x, y - 1), (x, y + 1)):
                        if 0 <= nx < 48 and 0 <= ny < 48 and p[nx, ny][3] > 0:
                            op[x, y] = OUTLINE
                            break
        return [[outlined.crop((cx * 16, cy * 16, (cx + 1) * 16, (cy + 1) * 16))
                 for cx in range(3)] for cy in range(3)]

    canopy_frames = [make_canopy_sheet(ph) for ph in range(4)]
    names_3x3 = [["tl", "t", "tr"], ["l", "c", "r"], ["bl", "b", "br"]]
    for cy in range(3):
        for cx in range(3):
            tb.add_anim(f"canopy_{names_3x3[cy][cx]}",
                        [canopy_frames[ph][cy][cx] for ph in range(4)],
                        solid=False, period=20, wind=True)

    def make_clothesline(ph: int):
        im = new_tile(TRANSP)
        d = ImageDraw.Draw(im)
        d.line([0, 3, 15, 4], fill=OUTLINE)
        d.rectangle([2 + ph, 4, 6 + ph, 11], fill=(244, 240, 234, 255), outline=OUTLINE)
        d.rectangle([9 + ph, 5, 13 + ph, 12], fill=(242, 198, 72, 255), outline=OUTLINE)
        return im

    tb.add_anim("clothesline", [make_clothesline(0), make_clothesline(1)], solid=False, period=18, wind=True)

    def make_car_tile(col: int, row: int):
        im = new_tile(TRANSP)
        d = ImageDraw.Draw(im)
        if row == 0:
            if col == 0:
                d.polygon([(6, 15), (12, 6), (15, 6), (15, 15)], fill=CAR_0, outline=OUTLINE)
                d.polygon([(9, 14), (13, 8), (15, 8), (15, 14)], fill=CAR_GLASS)
            elif col in (1, 2):
                d.rectangle([0, 6, 15, 15], fill=CAR_HI)
                d.line([0, 6, 15, 6], fill=OUTLINE)
                d.rectangle([1, 8, 14, 14], fill=CAR_GLASS, outline=OUTLINE)
                d.line([2, 9, 13, 9], fill=(142, 186, 218, 255))
            else:
                d.polygon([(0, 6), (4, 6), (11, 15), (0, 15)], fill=CAR_0, outline=OUTLINE)
                d.polygon([(0, 8), (3, 8), (7, 14), (0, 14)], fill=CAR_GLASS)
        else:
            x0 = 1 if col == 0 else 0
            x1 = 14 if col == 3 else 15
            d.rectangle([x0, 0, x1, 11], fill=CAR_0, outline=OUTLINE)
            d.rectangle([x0 + 1, 1, x1 - 1, 5], fill=CAR_HI)
            d.rectangle([x0 + 1, 8, x1 - 1, 10], fill=CAR_1)
            if col == 0:
                d.rectangle([1, 3, 3, 6], fill=(246, 224, 126, 255))
                d.ellipse([6, 7, 13, 14], fill=OUT_DARK, outline=OUTLINE)
                d.ellipse([8, 9, 11, 12], fill=CAR_HI)
            elif col == 3:
                d.rectangle([12, 3, 14, 6], fill=(214, 62, 54, 255))
                d.ellipse([2, 7, 9, 14], fill=OUT_DARK, outline=OUTLINE)
                d.ellipse([4, 9, 7, 12], fill=CAR_HI)
        return im

    for r in range(2):
        for c in range(4):
            tb.add(f"car_{r}_{c}", make_car_tile(c, r), solid=(r == 1))

    bike = new_tile(TRANSP)
    d = ImageDraw.Draw(bike)
    d.ellipse([1, 8, 6, 14], outline=OUTLINE)
    d.ellipse([10, 8, 15, 14], outline=OUTLINE)
    d.line([3, 11, 8, 6], fill=(214, 58, 52, 255))
    d.line([8, 6, 12, 11], fill=(214, 58, 52, 255))
    d.line([6, 6, 10, 6], fill=OUTLINE)
    d.line([11, 4, 13, 11], fill=(214, 58, 52, 255))
    tb.add("bike", bike, solid=True)

    def make_plant(flowers=False):
        im = new_tile(TRANSP)
        d = ImageDraw.Draw(im)
        d.polygon([(4, 9), (12, 9), (11, 15), (5, 15)], fill=ROOF_0, outline=OUTLINE)
        d.ellipse([2, 2, 13, 10], fill=LEAF_MID, outline=OUTLINE)
        d.ellipse([4, 3, 11, 8], fill=LEAF_LIT)
        if flowers:
            for fx, fy in ((4, 4), (9, 3), (7, 7), (11, 6)):
                d.rectangle([fx, fy, fx + 1, fy + 1], fill=(234, 72, 142, 255))
        return im

    tb.add("plant_pot", make_plant(False), solid=True)
    tb.add("plant_flower", make_plant(True), solid=True)

    banca_shelf = new_tile((72, 124, 84, 255))
    d = ImageDraw.Draw(banca_shelf)
    d.rectangle([0, 0, 15, 15], outline=OUTLINE)
    for row in (2, 8):
        for col, c in enumerate([(236, 92, 74, 255), (246, 206, 66, 255), (78, 174, 224, 255)]):
            d.rectangle([2 + col * 4, row, 4 + col * 4, row + 4], fill=c, outline=OUTLINE)
    tb.add("banca_ext_shelf", banca_shelf, solid=True)

    tank = make_roof(None)
    d = ImageDraw.Draw(tank)
    d.rectangle([3, 3, 12, 12], fill=(46, 116, 198, 255), outline=OUTLINE)
    d.rectangle([2, 2, 13, 5], fill=(82, 154, 232, 255), outline=OUTLINE)
    tb.add("roof_tank", tank, solid=True)

    # ── 4. COZY INTERIORS (ZERO FLOATING BARS, SEAMLESS BED & FURNITURE!) ─────
    def make_int_wall(top_c, bot_c, split=8):
        im = new_tile(top_c)
        d = ImageDraw.Draw(im)
        d.rectangle([0, split, 15, 15], fill=bot_c)
        d.line([0, split, 15, split], fill=blend_rgb(bot_c, OUTLINE, 0.22))
        d.line([0, 14, 15, 14], fill=WOOD_1)   # Wooden baseboard trim!
        d.line([0, 15, 15, 15], fill=OUTLINE)
        return im

    tb.add("iw_lia_t", make_wall(WARM_WALL, WARM_WALL_D, WHITE_HI, "plain"), solid=True)
    tb.add("iw_lia_b", make_int_wall(WARM_WALL, SAGE_WALL, 4), solid=True)
    tb.add("iw_casa_t", make_wall(WARM_WALL, WARM_WALL_D, WHITE_HI, "plain"), solid=True)
    tb.add("iw_casa_b", make_int_wall(WARM_WALL, LILAC_WALL, 4), solid=True)
    tb.add("iw_loja_t", make_wall(TURQ_0, TURQ_1, TURQ_HI, "plain"), solid=True)
    tb.add("iw_loja_b", make_int_wall(TURQ_0, TURQ_1, 10), solid=True)
    tb.add("iw_banca_t", make_wall(CREAM_0, CREAM_1, WHITE_0, "plain"), solid=True)
    tb.add("iw_banca_b", make_int_wall(CREAM_0, (74, 138, 92, 255), 5), solid=True)

    def make_int_win(col: int, row: int, floral=False):
        im = new_tile(WARM_WALL)
        d = ImageDraw.Draw(im)
        d.rectangle([2 if col == 0 else 0, 2 if row == 0 else 0,
                     15 if col == 0 else 13, 15 if row == 0 else 13],
                    fill=(112, 188, 238, 255))
        d.rectangle([3 if col == 0 else 0, 8 if row == 0 else 0,
                     15 if col == 0 else 12, 15 if row == 0 else 12],
                    fill=LEAF_LIT)
        if col == 0:
            d.line([15, 2 if row == 0 else 0, 15, 15 if row == 0 else 13], fill=WOOD_0)
        if row == 0:
            d.line([2 if col == 0 else 0, 15, 15 if col == 0 else 13, 15], fill=WOOD_0)
        curt = (248, 238, 224, 255)
        cx0, cx1 = (1, 5) if col == 0 else (10, 14)
        d.rectangle([cx0, 2 if row == 0 else 0, cx1, 15 if row == 0 else 14], fill=curt, outline=OUTLINE)
        if floral:
            d.rectangle([cx0 + 1, 5, cx0 + 2, 6], fill=(228, 88, 76, 255))
            d.rectangle([cx0 + 2, 10, cx0 + 3, 11], fill=(242, 184, 62, 255))
        if row == 0:
            d.line([0, 1, 15, 1], fill=WOOD_1)
            d.line([0, 2, 15, 2], fill=OUTLINE)
        return im

    for r in range(2):
        for c in range(2):
            tb.add(f"iwin_f_{r}_{c}", make_int_win(c, r, True), solid=True)
            tb.add(f"iwin_p_{r}_{c}", make_int_win(c, r, False), solid=True)

    # Animated 16-bit CRT TV sitting proudly on its wooden stand!
    def make_crt_tile(side: str, mode: str, phase: int):
        im = new_tile(TRANSP)
        d = ImageDraw.Draw(im)
        x0, x1 = (1, 15) if side == "L" else (0, 14)
        d.rectangle([x0, 1, x1, 14], fill=CRT_BODY, outline=OUTLINE)
        d.line([x0 + 1, 2, x1 - 1, 2], fill=CRT_HI)
        sx0, sx1 = (3, 15) if side == "L" else (0, 12)
        d.rectangle([sx0, 3, sx1, 12], fill=CRT_DARK)
        if mode == "race":
            d.rectangle([sx0, 3, sx1, 6], fill=(78, 162, 238, 255))
            d.rectangle([sx0, 5, sx1, 6], fill=(102, 108, 122, 255))
            d.rectangle([sx0, 8, sx1, 12], fill=(82, 178, 92, 255))
            d.rectangle([sx0, 10, sx1, 12], fill=(102, 108, 122, 255))
            car_x = (12 if side == "L" else 2) + (phase % 2)
            if sx0 <= car_x <= sx1 - 2:
                d.rectangle([car_x, 5, car_x + 2, 6], fill=(236, 62, 54, 255))
                d.rectangle([car_x, 10, car_x + 2, 11], fill=(58, 126, 242, 255))
        else:
            d.rectangle([sx0, 3, sx1, 9], fill=(86, 184, 244, 255))
            d.rectangle([sx0, 10, sx1, 12], fill=(204, 104, 52, 255))
            d.line([sx0, 9, sx1, 9], fill=LEAF_LIT)
            if side == "L":
                d.rectangle([5 + (phase % 2), 6, 7 + (phase % 2), 8], fill=(248, 214, 68, 255))
            else:
                d.rectangle([2, 5, 5, 8], fill=LEAF_MID)
        return im

    for side in ("L", "R"):
        tb.add_anim(f"crt_race_{side}", [make_crt_tile(side, "race", ph) for ph in range(4)],
                    solid=True, period=12)
        tb.add_anim(f"crt_plat_{side}", [make_crt_tile(side, "plat", ph) for ph in range(4)],
                    solid=True, period=14)

    def make_wood_block(kind: str):
        im = new_tile(TRANSP)
        d = ImageDraw.Draw(im)
        if kind == "stand_top":
            d.rectangle([0, 3, 15, 15], fill=WOOD_0, outline=OUTLINE)
            d.rectangle([1, 4, 14, 7], fill=WOOD_HI)
            for x in range(1, 15, 2):
                d.rectangle([x, 8, x, 10], fill=WHITE_0)
        elif kind == "stand_console":
            d.rectangle([0, 3, 15, 15], fill=WOOD_0, outline=OUTLINE)
            d.rectangle([1, 4, 14, 7], fill=WOOD_HI)
            d.rectangle([3, 1, 12, 7], fill=(142, 138, 154, 255), outline=OUTLINE)
            d.rectangle([5, 2, 10, 4], fill=(64, 58, 76, 255))
            d.point((4, 6), fill=(238, 62, 54, 255))
        elif kind == "desk_top":
            d.rectangle([0, 3, 15, 15], fill=WOOD_0, outline=OUTLINE)
            d.rectangle([1, 4, 14, 9], fill=WOOD_HI)
            d.rectangle([2, 11, 13, 13], fill=WOOD_1)
        elif kind == "counter_mid":
            d.rectangle([0, 2, 15, 15], fill=WOOD_0)
            d.line([0, 2, 15, 2], fill=OUTLINE)
            d.rectangle([0, 3, 15, 7], fill=WOOD_HI)
            d.line([0, 8, 15, 8], fill=OUTLINE)
            for x in range(0, 16, 4):
                d.line([x, 9, x, 15], fill=WOOD_1)
            d.line([0, 15, 15, 15], fill=OUTLINE)
        elif kind == "counter_over":
            # Same cell as counter_mid! Drawn on OVER layer so Dito/Raimundo behind counter clip cleanly!
            d.rectangle([0, 2, 15, 8], fill=WOOD_HI)
            d.line([0, 2, 15, 2], fill=OUTLINE)
            d.line([0, 8, 15, 8], fill=OUTLINE)
        elif kind == "counter_reg":
            im = make_wood_block("counter_mid")
            d = ImageDraw.Draw(im)
            d.rectangle([3, 0, 12, 7], fill=(92, 88, 102, 255), outline=OUTLINE)
            d.rectangle([5, 1, 10, 3], fill=(134, 212, 148, 255))
        elif kind == "banca_desk":
            d.rectangle([0, 3, 15, 15], fill=(68, 136, 86, 255), outline=OUTLINE)
            d.rectangle([1, 4, 14, 7], fill=(178, 118, 66, 255))
            d.rectangle([2, 9, 13, 13], fill=(52, 106, 68, 255))
        elif kind == "banca_radio":
            im = make_wood_block("banca_desk")
            d = ImageDraw.Draw(im)
            d.rectangle([3, 0, 12, 6], fill=(146, 78, 44, 255), outline=OUTLINE)
            d.rectangle([5, 2, 10, 5], fill=(224, 184, 112, 255))
            d.line([11, 0, 14, 0], fill=WHITE_HI)
        return im

    for k in ("stand_top", "stand_console", "desk_top", "counter_mid", "counter_reg", "banca_desk", "banca_radio"):
        tb.add(k, make_wood_block(k), solid=True)
    tb.add("counter_over", make_wood_block("counter_over"), solid=False)

    # Seamless Wicker Chair (seat+legs on mid at y, upper wicker backrest seamlessly touching at y-1 bottom!)
    wicker = new_tile(TRANSP)
    d = ImageDraw.Draw(wicker)
    d.rectangle([2, 0, 13, 10], fill=(224, 168, 86, 255), outline=OUTLINE)
    for y in range(2, 10, 2):
        d.line([3, y, 12, y], fill=(176, 118, 52, 255))
    d.rectangle([3, 10, 5, 15], fill=WOOD_1, outline=OUTLINE)
    d.rectangle([10, 10, 12, 15], fill=WOOD_1, outline=OUTLINE)
    tb.add("wicker_chair", wicker, solid=True)

    wicker_back = new_tile(TRANSP)
    d = ImageDraw.Draw(wicker_back)
    d.rounded_rectangle([2, 10, 13, 15], radius=1, fill=(236, 184, 98, 255), outline=OUTLINE)
    d.line([3, 12, 12, 12], fill=(182, 124, 54, 255))
    d.line([3, 14, 12, 14], fill=(182, 124, 54, 255))
    tb.add("wicker_over", wicker_back, solid=False)

    stool = new_tile(TRANSP)
    d = ImageDraw.Draw(stool)
    d.ellipse([3, 3, 12, 8], fill=(78, 124, 212, 255), outline=OUTLINE)
    d.ellipse([5, 4, 10, 6], fill=(122, 166, 238, 255))
    d.rectangle([4, 8, 6, 15], fill=(54, 92, 174, 255), outline=OUTLINE)
    d.rectangle([9, 8, 11, 15], fill=(54, 92, 174, 255), outline=OUTLINE)
    tb.add("blue_stool", stool, solid=True)

    def make_sofa(row: int):
        im = new_tile(TRANSP)
        d = ImageDraw.Draw(im)
        c0, c1 = (146, 134, 58, 255), (108, 98, 42, 255)
        d.rectangle([1, 0 if row > 0 else 2, 14, 15 if row < 2 else 14], fill=c0, outline=OUTLINE)
        d.rectangle([2, 1 if row > 0 else 3, 5, 14], fill=c1)
        if row == 1:
            d.rectangle([6, 4, 12, 11], fill=(244, 232, 206, 255), outline=OUTLINE)
            d.rectangle([8, 6, 10, 9], fill=(224, 82, 74, 255))
        return im

    for r in range(3):
        tb.add(f"sofa_{r}", make_sofa(r), solid=True)

    sew = new_tile(TRANSP)
    d = ImageDraw.Draw(sew)
    d.rectangle([1, 7, 14, 15], fill=WOOD_0, outline=OUTLINE)
    d.rectangle([3, 2, 12, 7], fill=OUT_DARK, outline=OUTLINE)
    d.rectangle([5, 4, 9, 6], fill=WARM_WALL)
    d.point((11, 4), fill=AWNING_YEL)
    tb.add("sewing", sew, solid=True)

    basket = new_tile(TRANSP)
    d = ImageDraw.Draw(basket)
    d.ellipse([2, 4, 13, 14], fill=(198, 138, 68, 255), outline=OUTLINE)
    d.ellipse([4, 3, 11, 8], fill=(224, 96, 122, 255), outline=OUTLINE)
    d.ellipse([7, 4, 12, 8], fill=(92, 154, 218, 255))
    tb.add("basket", basket, solid=True)

    # Seamless single wide bed (2x3 tiles, NO dividing line down the middle!)
    def make_bed(col: int, row: int):
        im = new_tile(TRANSP)
        d = ImageDraw.Draw(im)
        x0, x1 = (2, 15) if col == 0 else (0, 13)
        if row == 0:
            d.rectangle([x0, 2, x1, 15], fill=WOOD_0)
            d.line([x0, 2, x1, 2], fill=OUTLINE)
            d.line([x0 if col == 0 else x1, 2, x0 if col == 0 else x1, 15], fill=OUTLINE)
            d.rectangle([x0 + (1 if col == 0 else 0), 6, x1 - (0 if col == 0 else 1), 15], fill=(242, 232, 218, 255))
            # Single centered blue-striped pillow across both tiles!
            px0, px1 = (6, 15) if col == 0 else (0, 9)
            d.rectangle([px0, 7, px1, 13], fill=(124, 168, 228, 255))
            d.line([px0, 7, px1, 7], fill=OUTLINE)
            d.line([px0, 13, px1, 13], fill=OUTLINE)
            d.line([px0 if col == 0 else px1, 7, px0 if col == 0 else px1, 13], fill=OUTLINE)
        elif row == 1:
            d.rectangle([x0, 0, x1, 15], fill=(84, 134, 206, 255))
            d.line([x0 if col == 0 else x1, 0, x0 if col == 0 else x1, 15], fill=OUTLINE)
            d.rectangle([x0 + (1 if col == 0 else 0), 4, x1 - (0 if col == 0 else 1), 7], fill=(242, 218, 156, 255))
            d.rectangle([x0 + (1 if col == 0 else 0), 10, x1 - (0 if col == 0 else 1), 12], fill=(124, 174, 232, 255))
        else:
            d.rectangle([x0, 0, x1, 11], fill=(84, 134, 206, 255))
            d.rectangle([x0, 11, x1, 15], fill=WOOD_0)
            d.line([x0, 11, x1, 11], fill=OUTLINE)
            d.line([x0, 15, x1, 15], fill=OUTLINE)
            d.line([x0 if col == 0 else x1, 0, x0 if col == 0 else x1, 15], fill=OUTLINE)
        return im

    for r in range(3):
        for c in range(2):
            tb.add(f"bed_{r}_{c}", make_bed(c, r), solid=True)

    def make_chest(col: int):
        im = new_tile(TRANSP)
        d = ImageDraw.Draw(im)
        x0, x1 = (2, 15) if col == 0 else (0, 13)
        d.rectangle([x0, 3, x1, 14], fill=(78, 86, 158, 255))
        d.line([x0, 3, x1, 3], fill=OUTLINE)
        d.line([x0, 14, x1, 14], fill=OUTLINE)
        d.line([x0 if col == 0 else x1, 3, x0 if col == 0 else x1, 14], fill=OUTLINE)
        d.rectangle([x0 + (1 if col == 0 else 0), 4, x1 - (0 if col == 0 else 1), 7], fill=(104, 114, 192, 255))
        d.line([x0, 8, x1, 8], fill=AWNING_YEL)
        d.point((x0 + 5, 11), fill=AWNING_YEL)
        d.point((x1 - 4, 5), fill=AWNING_YEL)
        return im

    tb.add("chest_l", make_chest(0), solid=True)
    tb.add("chest_r", make_chest(1), solid=True)

    # PROPERLY-SIZED SOCCER BALL (10x10 logical px = 20x20 screen px!)
    ball = new_tile(TRANSP)
    d = ImageDraw.Draw(ball)
    d.ellipse([3, 5, 12, 14], fill=WHITE_HI, outline=OUTLINE)
    d.rectangle([6, 8, 8, 10], fill=OUT_DARK)
    d.point((4, 7), fill=OUT_DARK)
    d.point((11, 8), fill=OUT_DARK)
    d.point((6, 13), fill=OUT_DARK)
    d.point((10, 12), fill=OUT_DARK)
    tb.add("soccer_ball", ball, solid=True)

    def make_bookshelf(top: bool, has_boombox: bool = False):
        im = new_tile(TRANSP)
        d = ImageDraw.Draw(im)
        if top:
            d.rectangle([1, 4, 14, 15], fill=WOOD_0, outline=OUTLINE)
            d.rectangle([2, 6, 13, 14], fill=WOOD_DARK)
            for i, c in enumerate([(228, 82, 74, 255), (242, 198, 64, 255), (84, 168, 224, 255), (104, 192, 112, 255)]):
                d.rectangle([3 + i * 3, 7, 4 + i * 3, 14], fill=c)
            if has_boombox:
                d.rectangle([2, 0, 13, 5], fill=(92, 178, 84, 255), outline=OUTLINE)
                d.rectangle([4, 2, 5, 4], fill=OUT_DARK)
                d.rectangle([10, 2, 11, 4], fill=OUT_DARK)
                d.rectangle([7, 2, 8, 3], fill=WHITE_0)
        else:
            d.rectangle([1, 0, 14, 15], fill=WOOD_0, outline=OUTLINE)
            d.rectangle([2, 2, 13, 12], fill=WOOD_DARK)
            for i, c in enumerate([(92, 148, 222, 255), (234, 114, 68, 255), (246, 212, 84, 255), (186, 102, 198, 255)]):
                d.rectangle([3 + i * 3, 3, 4 + i * 3, 12], fill=c)
        return im

    tb.add("bookshelf_t", make_bookshelf(True, False), solid=True)
    tb.add("bookshelf_tb", make_bookshelf(True, True), solid=True)
    tb.add("bookshelf_b", make_bookshelf(False, False), solid=True)

    poster = make_wall(WARM_WALL, WARM_WALL_D, WHITE_HI, "plain")
    d = ImageDraw.Draw(poster)
    d.rectangle([2, 1, 13, 14], fill=(38, 44, 88, 255), outline=WHITE_0)
    d.ellipse([4, 3, 9, 8], fill=(242, 186, 74, 255))
    d.line([3, 6, 11, 4], fill=(246, 224, 138, 255))
    d.ellipse([8, 9, 12, 13], fill=(72, 168, 218, 255))
    tb.add("poster_space", poster, solid=True)

    pinboard = make_wall(WARM_WALL, WARM_WALL_D, WHITE_HI, "plain")
    d = ImageDraw.Draw(pinboard)
    d.rectangle([1, 2, 14, 13], fill=(196, 136, 78, 255), outline=WOOD_1)
    d.rectangle([3, 4, 6, 8], fill=WHITE_0)
    d.rectangle([8, 5, 12, 10], fill=(172, 212, 242, 255))
    d.point((4, 4), fill=(228, 62, 54, 255))
    d.point((10, 5), fill=(228, 62, 54, 255))
    tb.add("pinboard", pinboard, solid=True)

    rio = make_wall(TURQ_0, TURQ_1, TURQ_HI, "plain")
    d = ImageDraw.Draw(rio)
    d.rectangle([2, 1, 13, 14], fill=(238, 122, 68, 255), outline=WHITE_0)
    d.rectangle([3, 2, 12, 7], fill=(246, 182, 74, 255))
    d.polygon([(3, 13), (7, 6), (12, 13)], fill=(74, 48, 86, 255))
    d.rectangle([3, 11, 12, 13], fill=(64, 118, 168, 255))
    tb.add("poster_rio", rio, solid=True)

    def make_shelf_side(is_banca=False):
        im = new_tile(TRANSP)
        d = ImageDraw.Draw(im)
        base = (68, 138, 84, 255) if is_banca else WOOD_0
        inner = (48, 96, 62, 255) if is_banca else WOOD_DARK
        d.rectangle([1, 0, 14, 15], fill=base, outline=OUTLINE)
        d.rectangle([3, 1, 12, 14], fill=inner)
        cols = [(236, 84, 72, 255), (246, 204, 68, 255), (76, 178, 232, 255), (124, 212, 98, 255)]
        for row in (2, 8):
            for i in range(3):
                d.rectangle([4 + i * 3, row, 5 + i * 3, row + 4], fill=cols[(i + row) % 4])
        return im

    tb.add("shelf_l", make_shelf_side(False), solid=True)
    tb.add("shelf_r", make_shelf_side(False), solid=True)
    tb.add("mag_l", make_shelf_side(True), solid=True)
    tb.add("mag_r", make_shelf_side(True), solid=True)

    skate = new_tile(TRANSP)
    d = ImageDraw.Draw(skate)
    d.rounded_rectangle([5, 2, 10, 14], radius=2, fill=(228, 72, 62, 255), outline=OUTLINE)
    d.line([6, 5, 9, 11], fill=AWNING_YEL)
    tb.add("skateboard", skate, solid=True)

    def make_fan(ph: int):
        im = new_tile(TRANSP)
        d = ImageDraw.Draw(im)
        d.ellipse([2, 2, 13, 13], fill=(196, 198, 208, 255), outline=OUTLINE)
        if ph == 0:
            d.line([7, 4, 7, 11], fill=OUT_DARK)
            d.line([4, 7, 11, 7], fill=OUT_DARK)
        else:
            d.line([4, 4, 11, 11], fill=OUT_DARK)
            d.line([11, 4, 4, 11], fill=OUT_DARK)
        return im

    tb.add_anim("wall_fan", [make_fan(0), make_fan(1)], solid=True, period=6)

    border = new_tile((72, 46, 58, 255))
    d = ImageDraw.Draw(border)
    d.line([0, 0, 15, 0], fill=OUTLINE)
    d.line([0, 1, 15, 1], fill=(122, 86, 98, 255))
    tb.add("room_border", border, solid=True)

    return tb


# ── ANIMATED SPRITE BUILDERS (48x64 screen px, unified 52-60px height!) ───────
def fit_sprite_48x64(img: Image.Image, target_h: int, offset_x: int = 0) -> Image.Image:
    src = img.convert("RGBA")
    mask = src.getchannel("A").point(lambda a: 255 if a >= 128 else 0)
    box = mask.getbbox()
    if box:
        src = src.crop(box)
    src.thumbnail((46, target_h), Image.Resampling.LANCZOS)
    canvas = Image.new("RGBA", (48, 64), TRANSP)
    x = max(0, min(48 - src.width, (48 - src.width) // 2 + offset_x))
    canvas.paste(src, (x, 64 - src.height), src)
    return canvas


def draw_pixel_person(
    *,
    skin=(214, 154, 112, 255),
    hair=(68, 42, 34, 255),
    shirt=(66, 156, 206, 255),
    shirt2=(48, 118, 168, 255),
    pants=(58, 76, 126, 255),
    shoes=(196, 66, 58, 255),
    dress: bool = False,
    cap=None,
    glasses: bool = False,
    mustache: bool = False,
    bun: bool = False,
    broom_phase: int | None = None,
    height_px: int = 56,
    facing: str = "down",
    stride: int = 0,
) -> Image.Image:
    im = Image.new("RGBA", (24, 32), TRANSP)
    d = ImageDraw.Draw(im)
    y_off = 32 - (height_px // 2)
    hair_hi = blend_rgb(hair, (255, 240, 210, 255), 0.22)

    bob = -1 if stride in (1, 2) else 0
    hy = y_off + 1 + bob

    if bun:
        d.ellipse([9, max(0, hy - 2), 14, hy + 2], fill=hair, outline=OUTLINE)

    d.rounded_rectangle([7, hy, 16, hy + 8], radius=3, fill=skin, outline=OUTLINE)
    if facing == "up":
        d.rounded_rectangle([7, hy, 16, hy + 6], radius=2, fill=hair, outline=OUTLINE)
        d.line([9, hy + 2, 14, hy + 2], fill=hair_hi)
    elif facing == "right":
        d.rectangle([7, hy, 15, hy + 3], fill=hair, outline=OUTLINE)
        d.rectangle([7, hy + 2, 10, hy + 6], fill=hair)
        d.point((14, hy + 5), fill=OUT_DARK)
        if glasses:
            d.rectangle([13, hy + 4, 15, hy + 6], outline=OUTLINE)
    else:
        d.rectangle([7, hy, 16, hy + 3], fill=hair, outline=OUTLINE)
        d.line([9, hy + 1, 14, hy + 1], fill=hair_hi)
        d.point((10, hy + 5), fill=OUT_DARK)
        d.point((13, hy + 5), fill=OUT_DARK)
        if glasses:
            d.rectangle([9, hy + 4, 11, hy + 6], outline=OUTLINE)
            d.rectangle([12, hy + 4, 14, hy + 6], outline=OUTLINE)
        if mustache:
            d.line([10, hy + 7, 13, hy + 7], fill=hair)
    if cap:
        d.rectangle([7, hy - 1, 16, hy + 2], fill=cap, outline=OUTLINE)
        if facing == "right":
            d.line([14, hy + 2, 18, hy + 2], fill=cap)

    ty = hy + 9
    torso_h = 10 if dress else 7
    if facing == "right":
        d.rounded_rectangle([8, ty, 15, ty + torso_h], radius=1, fill=shirt, outline=OUTLINE)
        d.line([9, ty + 2, 14, ty + 2], fill=shirt2)
        ax = 11 + (1 if stride == 1 else -1 if stride == 2 else 0)
        d.rectangle([ax, ty + 2, ax + 2, ty + 6], fill=skin, outline=OUTLINE)
    else:
        d.rounded_rectangle([7, ty, 16, ty + torso_h], radius=1, fill=shirt, outline=OUTLINE)
        d.line([8, ty + 3, 15, ty + 3], fill=shirt2)
        la_y = ty + 2 + (1 if stride == 1 else 0)
        ra_y = ty + 2 + (1 if stride == 2 else 0)
        d.rectangle([5, la_y, 7, la_y + 4], fill=skin, outline=OUTLINE)
        d.rectangle([16, ra_y, 18, ra_y + 4], fill=skin, outline=OUTLINE)

    ly = ty + torso_h
    if not dress:
        if facing == "right":
            l1 = 9 + (2 if stride == 1 else -1 if stride == 2 else 0)
            l2 = 12 + (-2 if stride == 1 else 1 if stride == 2 else 0)
            d.rectangle([l1, ly, l1 + 2, 29], fill=pants, outline=OUTLINE)
            d.rectangle([l2, ly, l2 + 2, 29], fill=pants, outline=OUTLINE)
            d.rectangle([l1, 29, l1 + 3, 31], fill=shoes, outline=OUTLINE)
            d.rectangle([l2, 29, l2 + 3, 31], fill=shoes, outline=OUTLINE)
        else:
            l1_y = 29 - (1 if stride == 1 else 0)
            l2_y = 29 - (1 if stride == 2 else 0)
            d.rectangle([8, ly, 11, l1_y], fill=pants, outline=OUTLINE)
            d.rectangle([12, ly, 15, l2_y], fill=pants, outline=OUTLINE)
            d.rectangle([8, l1_y, 11, l1_y + 2], fill=shoes, outline=OUTLINE)
            d.rectangle([12, l2_y, 15, l2_y + 2], fill=shoes, outline=OUTLINE)
    else:
        d.rectangle([8, 29, 11, 31], fill=shoes, outline=OUTLINE)
        d.rectangle([12, 29, 15, 31], fill=shoes, outline=OUTLINE)

    if broom_phase is not None:
        bx = [15, 17, 19, 17][broom_phase % 4]
        d.line([14, ty + 4, bx, 28], fill=WOOD_HI, width=1)
        d.line([13, ty + 4, bx - 1, 28], fill=OUTLINE, width=1)
        d.polygon([(bx - 2, 27), (bx + 2, 27), (bx + 3, 31), (bx - 3, 31)],
                  fill=(228, 194, 96, 255), outline=OUTLINE)

    return im.resize((48, 64), Image.Resampling.NEAREST)


def draw_portrait_80(
    *,
    bg=(66, 98, 118, 255),
    skin=(214, 154, 112, 255),
    hair=(68, 42, 34, 255),
    shirt=(66, 156, 206, 255),
    cap=None,
    glasses: bool = False,
    mustache: bool = False,
    bun: bool = False,
) -> Image.Image:
    im = Image.new("RGBA", (40, 40), TRANSP)
    d = ImageDraw.Draw(im)
    d.rounded_rectangle([1, 1, 38, 38], radius=5, fill=bg, outline=OUTLINE)
    d.rounded_rectangle([6, 27, 33, 38], radius=5, fill=shirt, outline=OUTLINE)
    d.rectangle([16, 23, 23, 29], fill=blend_rgb(skin, OUTLINE, 0.14), outline=OUTLINE)
    if bun:
        d.ellipse([15, 3, 25, 11], fill=hair, outline=OUTLINE)
    d.ellipse([11, 8, 29, 26], fill=skin, outline=OUTLINE)
    d.chord([10, 7, 30, 19], 180, 360, fill=hair, outline=OUTLINE)
    if cap:
        d.rectangle([10, 7, 30, 12], fill=cap, outline=OUTLINE)
        d.line([12, 12, 33, 12], fill=cap, width=2)
    d.rectangle([15, 16, 16, 18], fill=OUT_DARK)
    d.rectangle([23, 16, 24, 18], fill=OUT_DARK)
    if glasses:
        d.rectangle([13, 15, 18, 19], outline=OUTLINE)
        d.rectangle([21, 15, 26, 19], outline=OUTLINE)
        d.line([18, 17, 21, 17], fill=OUTLINE)
    if mustache:
        d.rounded_rectangle([16, 20, 24, 22], radius=1, fill=hair)
    d.arc([16, 20, 24, 24], 15, 165, fill=OUTLINE)
    return im.resize((80, 80), Image.Resampling.NEAREST)
