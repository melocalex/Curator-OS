"""Declarative 3-layer tilemaps (ground / mid / over) for Curator World CW03:
- vila  : Praça da Faveira (Parque Piauí, Teresina - PI), 40x32 scrolling block
          with Grandma's white house (@-5.1425654,-42.7869255), turquoise Locadora
          next door, R. Raimundo Lima, Q. Trinta, Q. Vinte e Sete, and living cast!
- lia   : Casa da Vó Lia (20x15, full clearance around chairs to CRT TV & sewing)
- loja  : Locadora Rebobina (20x15, locked scale, walkable up to counter & shelves)
- casa  : Meu Quarto (20x15, walkable bookshelf, knee-high soccer ball, clean bed)
- banca : Banca Ponto & Vírgula (20x15, Seu Raimundo jornaleiro + magazine aisles)
"""
from __future__ import annotations

from tileset_gen import TilesetBuilder


class RoomGrid:
    def __init__(self, w: int, h: int, fill_ground: int, *, indoor: bool = False, wind: int = 1):
        self.w = w
        self.h = h
        self.indoor = indoor
        self.wind = wind
        self.ground = [[fill_ground] * w for _ in range(h)]
        self.mid = [[0] * w for _ in range(h)]
        self.over = [[0] * w for _ in range(h)]

    def fill_g(self, x0: int, y0: int, x1: int, y1: int, t: int):
        for y in range(max(0, y0), min(self.h, y1 + 1)):
            for x in range(max(0, x0), min(self.w, x1 + 1)):
                self.ground[y][x] = t

    def fill_m(self, x0: int, y0: int, x1: int, y1: int, t: int):
        for y in range(max(0, y0), min(self.h, y1 + 1)):
            for x in range(max(0, x0), min(self.w, x1 + 1)):
                self.mid[y][x] = t

    def fill_o(self, x0: int, y0: int, x1: int, y1: int, t: int):
        for y in range(max(0, y0), min(self.h, y1 + 1)):
            for x in range(max(0, x0), min(self.w, x1 + 1)):
                self.over[y][x] = t

    def set_m(self, x: int, y: int, t: int):
        if 0 <= x < self.w and 0 <= y < self.h:
            self.mid[y][x] = t

    def set_o(self, x: int, y: int, t: int):
        if 0 <= x < self.w and 0 <= y < self.h:
            self.over[y][x] = t

    def set_g(self, x: int, y: int, t: int):
        if 0 <= x < self.w and 0 <= y < self.h:
            self.ground[y][x] = t

    def stamp_faveira_tree(self, tx: int, ty: int, tb: TilesetBuilder, *, shade_ground: bool = True):
        """Stamp a 1-tile solid trunk at (tx, ty) with a lush 3x3 animated overhead
        canopy on Layer 2 (over) so the player walks completely UNDERNEATH the leaves!
        """
        self.set_m(tx, ty, tb["tree_trunk"])
        # Dappled shade on ground tiles underneath canopy
        if shade_ground:
            for dy in (-1, 0, 1):
                for dx in (-1, 0, 1):
                    gx, gy = tx + dx, ty + dy
                    if 0 <= gx < self.w and 0 <= gy < self.h:
                        cur = self.ground[gy][gx]
                        if cur == tb["plaza"]:
                            self.ground[gy][gx] = tb["plaza_sh"]
                        elif cur == tb["grass"]:
                            self.ground[gy][gx] = tb["grass_sh"]
                        elif cur == tb["sidewalk"]:
                            self.ground[gy][gx] = tb["sidewalk_sh"]
                        elif cur == tb["asphalt"]:
                            self.ground[gy][gx] = tb["asphalt_sh"]
        # 3x3 lush wind-swaying canopy hovering right above trunk (ty-3..ty-1) so trunk shows cleanly!
        layout = [
            ["canopy_tl", "canopy_t", "canopy_tr"],
            ["canopy_l",  "canopy_c", "canopy_r"],
            ["canopy_bl", "canopy_b", "canopy_br"],
        ]
        for row_i, row in enumerate(layout):
            for col_i, name in enumerate(row):
                ox, oy = tx - 1 + col_i, ty - 3 + row_i
                self.set_o(ox, oy, tb[name])


def build_praca_da_faveira(tb: TilesetBuilder) -> dict:
    """40x32 scrolling neighborhood replicating Praça da Faveira (Parque Piauí, Teresina)."""
    W, H = 40, 32
    g = RoomGrid(W, H, tb["asphalt"], indoor=False, wind=2)

    # ── Streets: R. Raimundo Lima (y=8..10), Q. Vinte e Sete (x=4..6), Q. Trinta (x=33..35), South (y=26..27)
    g.fill_g(4, 8, 35, 27, tb["asphalt"])
    for x in range(6, 34, 3):
        g.set_g(x, 9, tb["asphalt_h"])
        g.set_g(x, 26, tb["asphalt_h"])
    for y in range(11, 25, 3):
        g.set_g(5, y, tb["asphalt_v"])
        g.set_g(34, y, tb["asphalt_v"])

    # North sidewalk along R. Raimundo Lima (y=7)
    g.fill_g(4, 7, 35, 7, tb["sidewalk_b"])
    # Concrete driveway ramp in front of Grandma's white metal gate!
    g.set_g(11, 7, tb["sidewalk_ramp"])
    g.set_g(12, 7, tb["sidewalk_ramp"])

    # ── NORTH ROW OF HOUSES (y=0..6) FACING R. RAIMUNDO LIMA & PRAÇA DA FAVEIRA ──
    # Fill base sidewalk under doorways so thresholds look crisp
    g.fill_g(0, 0, 39, 6, tb["sidewalk"])

    # 1) Far-left Ochre Neighbor House (x=0..5)
    g.fill_m(0, 0, 5, 0, tb["roof_top"])
    g.fill_m(0, 1, 5, 2, tb["roof_mid"])
    g.fill_m(0, 3, 5, 3, tb["roof_eave"])
    g.fill_m(0, 4, 5, 5, tb["wall_o_mid"])
    g.fill_m(0, 6, 5, 6, tb["wall_o_bot"])
    g.set_m(2, 5, tb["win_ochre"])
    g.set_m(4, 6, tb["door_ochre"])
    g.set_o(3, 1, tb["clothesline"])  # Fluttering clothesline!

    # 2) GRANDMA'S WHITE HOUSE (x=6..15, @-5.1425654,-42.7869255) — THE CENTERPIECE!
    # Left wing: tall white chapisco parapet wall (exact match to Photos 2 & 3!)
    g.fill_m(6, 0, 10, 1, tb["roof_mid"])
    g.set_m(8, 1, tb["roof_tank"])
    g.fill_m(6, 2, 10, 2, tb["wall_w_top"])
    g.fill_m(6, 3, 10, 5, tb["wall_w_mid"])
    g.fill_m(6, 6, 10, 6, tb["wall_w_bot"])
    g.set_m(8, 4, tb["win_white"])
    # Right wing: terracotta colonial tile roof + double white metal gate (x=11..12) + white wall!
    g.fill_m(11, 0, 15, 0, tb["roof_top"])
    g.fill_m(11, 1, 15, 2, tb["roof_mid"])
    g.fill_m(11, 3, 15, 3, tb["roof_eave"])
    g.fill_m(11, 4, 15, 5, tb["wall_w_mid"])
    g.fill_m(11, 6, 15, 6, tb["wall_w_bot"])
    # Iconic double metal gate (x=11..12, y=5..6) -> enters Casa da Vó Lia!
    g.set_m(11, 5, tb["gate_tl"])
    g.set_m(12, 5, tb["gate_tr"])
    g.set_m(11, 6, tb["gate_bl"])
    g.set_m(12, 6, tb["gate_br"])
    g.set_m(14, 5, tb["win_white"])
    # Slotted Brazilian concrete utility pole right beside Grandma's gate (exact Photo 2!)
    g.set_m(14, 7, tb["pole_base"])
    g.set_o(14, 6, tb["pole_top"])
    g.set_m(6, 7, tb["plant_flower"])

    # 3) TURQUOISE LOCADORA REBOBINA (x=16..24 — the real turquoise house next door!)
    g.fill_m(16, 0, 24, 0, tb["roof_top"])
    g.fill_m(16, 1, 24, 2, tb["roof_mid"])
    g.fill_m(16, 3, 24, 3, tb["roof_eave"])
    g.fill_m(16, 4, 24, 5, tb["wall_t_mid"])
    g.fill_m(16, 6, 24, 6, tb["wall_t_bot"])
    # Signboard "LOCADORA" across x=18..21, y=4
    for i in range(4):
        g.set_m(18 + i, 4, tb[f"sign_{i}"])
    # Striped orange awning overhang on Layer 2 (over)
    for x in range(18, 22):
        g.set_o(x, 5, tb["awning_org"])
    # Glowing display windows + wide 2-tile open entrance (x=19..20, y=6)
    g.set_m(17, 5, tb["win_shop"])
    g.set_m(22, 5, tb["win_shop"])
    g.set_m(19, 6, tb["door_shop_l"])
    g.set_m(20, 6, tb["door_shop_r"])
    g.set_m(17, 7, tb["bike"])          # Nanda's red bike leaning under the window
    g.set_m(23, 7, tb["plant_pot"])

    # 4) PLAYER'S HOUSE (x=25..31) — Cream plaster + terracotta roof + bougainvillea
    g.fill_m(25, 0, 31, 0, tb["roof_top"])
    g.fill_m(25, 1, 31, 2, tb["roof_mid"])
    g.set_m(29, 1, tb["roof_tank"])
    g.fill_m(25, 3, 31, 3, tb["roof_eave"])
    g.fill_m(25, 4, 31, 5, tb["wall_c_mid"])
    g.fill_m(25, 6, 31, 6, tb["wall_c_bot"])
    g.set_m(26, 5, tb["win_cream"])
    g.set_m(30, 5, tb["win_cream"])
    g.set_m(28, 6, tb["door_house_l"])
    g.set_m(29, 6, tb["door_house_r"])
    g.set_m(26, 7, tb["plant_flower"])

    # 5) CORNER MERCEARIA / NEIGHBOR (x=32..39 — nod to Comercial Leve Mais!)
    g.fill_m(32, 0, 39, 0, tb["roof_top"])
    g.fill_m(32, 1, 39, 2, tb["roof_mid"])
    g.fill_m(32, 3, 39, 3, tb["roof_eave"])
    g.fill_m(32, 4, 39, 5, tb["wall_p_mid"])
    g.fill_m(32, 6, 39, 6, tb["wall_p_bot"])
    g.set_m(34, 5, tb["win_pink"])
    g.set_m(37, 5, tb["win_pink"])
    for x in range(33, 37):
        g.set_o(x, 5, tb["awning_grn"])

    # Parked 90s silver sedan on R. Raimundo Lima (exact nod to Photo 3!)
    for c in range(4):
        g.set_o(30 + c, 8, tb[f"car_0_{c}"])
        g.set_m(30 + c, 9, tb[f"car_1_{c}"])

    # ── WEST, EAST & SOUTH SURROUNDING TERESINA TERRACOTTA HOUSES (4-sided block!) ──
    # West row (x=0..3, y=7..31) bordering Q. Vinte e Sete
    g.fill_g(3, 7, 3, 27, tb["sidewalk_r"])
    g.fill_m(0, 7, 2, 31, tb["roof_mid"])
    for y in range(9, 28, 6):
        g.set_m(1, y, tb["roof_tank"])
        g.set_m(2, y + 2, tb["wall_w_bot"])

    # East row (x=36..39, y=7..31) bordering Q. Trinta
    g.fill_g(36, 7, 36, 27, tb["sidewalk_l"])
    g.fill_m(37, 7, 39, 31, tb["roof_mid"])
    for y in range(10, 28, 6):
        g.set_m(38, y, tb["roof_tank"])
        g.set_m(37, y + 2, tb["wall_o_bot"])

    # South row (y=28..31) terracotta roofs closing the block
    g.fill_g(4, 28, 35, 28, tb["sidewalk_t"])
    g.fill_m(3, 29, 36, 29, tb["roof_top"])
    g.fill_m(3, 30, 36, 31, tb["roof_mid"])
    for x in (8, 17, 26, 33):
        g.set_m(x, 30, tb["roof_tank"])

    # ── PRAÇA DA FAVEIRA CENTRAL SQUARE (x=7..32, y=11..25) ───────────────────
    # Outer concrete sidewalk border of the square
    g.fill_g(7, 11, 32, 25, tb["plaza"])
    g.fill_g(7, 11, 32, 11, tb["sidewalk_t"])
    g.fill_g(7, 25, 32, 25, tb["sidewalk_b"])
    g.fill_g(7, 12, 7, 24, tb["sidewalk_l"])
    g.fill_g(32, 12, 32, 24, tb["sidewalk_r"])

    # Dappled tree shadow falling onto R. Raimundo Lima right in front of the square (Photo 2!)
    for x in range(9, 29):
        if x % 5 != 0:
            g.set_g(x, 10, tb["asphalt_sh"])

    # Four lush tree planter quadrants (grass & shaded earth beds)
    quadrants = [
        (9, 13, 16, 16),   # NW grove
        (22, 13, 27, 16),  # NE grove (leaves space for Banca at x=29..31!)
        (9, 20, 16, 23),   # SW grove
        (22, 20, 30, 23),  # SE grove
    ]
    for x0, y0, x1, y1 in quadrants:
        g.fill_g(x0, y0, x1, y1, tb["grass"])
        # Sandy earth ring around trees (exact match to Photo 4!)
        g.fill_g(x0 + 1, y0 + 1, x1 - 1, y1 - 1, tb["dirt_bed"])

    # Iconic zigzag low blue-trimmed concrete planter benches (exact Photo 4!)
    # NW planter edge
    for x in range(10, 16):
        g.set_m(x, 16, tb["bench_h"])
    g.set_m(16, 15, tb["bench_v"])
    g.set_m(16, 16, tb["bench_c"])
    # NE planter edge
    for x in range(23, 27):
        g.set_m(x, 16, tb["bench_h"])
    g.set_m(22, 15, tb["bench_v"])
    g.set_m(22, 16, tb["bench_c"])
    # SW planter edge
    for x in range(10, 15):
        g.set_m(x, 20, tb["bench_h"])
    g.set_m(16, 20, tb["bench_c"])
    g.set_m(16, 21, tb["bench_v"])
    # SE planter edge
    for x in range(23, 29):
        g.set_m(x, 20, tb["bench_h"])
    g.set_m(22, 20, tb["bench_c"])
    g.set_m(22, 21, tb["bench_v"])

    # HUGE Faveira / Castanhola trees with Layer 2 wind-swaying overhead canopies!
    for tx, ty in (
        (11, 14), (14, 14),   # NW canopy cluster
        (24, 14),             # NE canopy
        (11, 22), (14, 22),   # SW canopy cluster (Troco sleeps in this shade!)
        (24, 22), (28, 22),   # SE canopy cluster
    ):
        g.stamp_faveira_tree(tx, ty, tb, shade_ground=True)

    # Yellow-awning Banca Ponto & Vírgula tucked cleanly at east edge of square (x=29..31, y=13..16)
    g.fill_m(29, 13, 31, 13, tb["roof_top"])
    g.fill_m(29, 14, 31, 14, tb["roof_eave"])
    g.fill_m(29, 15, 31, 15, tb["banca_ext_shelf"])
    g.set_m(30, 16, tb["banca_ext_shelf"])
    g.set_m(31, 16, tb["banca_ext_shelf"])
    # Walkable entrance at (29, 16) facing west onto the square!
    g.set_m(29, 16, tb["door_house_l"])
    for x in range(29, 32):
        g.set_o(x, 14, tb["awning_yel"])

    # Streetlamps at 4 square corners (base solid, lantern on OVER layer + radial glow!)
    for lx, ly in ((8, 12), (31, 12), (8, 24), (31, 24)):
        g.set_m(lx, ly, tb["lamp_base"])
        g.set_o(lx, ly - 1, tb["lamp_top"])

    # Properly-sized soccer ball in the sunlit central clearing!
    g.set_m(21, 19, tb["soccer_ball"])

    return {
        "key": "vila",
        "pt": "Praça da Faveira",
        "en": "Faveira Square",
        "grid": g,
        "spawn": (18, 13, 1),  # Spawn right in front of Praça da Faveira looking toward Grandma's white house & turquoise Locadora!
        "doors": [
            # x, y, w, h, dest, tx, ty, exit_dir (0=down,1=up,2=right,3=left)
            (11, 6, 2, 1, "lia",   9, 12, 1),   # Grandma's white metal gate -> Casa da Vó Lia
            (19, 6, 2, 1, "loja",  9, 12, 1),   # Turquoise Locadora wide door -> Rebobina
            (28, 6, 2, 1, "casa",  9, 12, 1),   # Player's house -> Meu Quarto
            (29, 16, 1, 1, "banca", 9, 12, 1),  # Banca Ponto & Vírgula
        ],
        "spots": [
            # Living NPCs in Praça da Faveira!
            # (x, y, w, h, actor, anim_kind, facing, patrol, label, nodes)
            # anim_kind: 0=breathe, 1=sweep, 2=walker
            (8, 7, 1, 1, "lia_fora", 1, 0, [], "Vó Lia", ["lia_fora", "lia_fora_fita", "lpub", "lpriv"]),
            (18, 15, 1, 1, "nanda", 2, 0, [(18, 15), (18, 18), (15, 18), (15, 15)], "Nanda", ["nanda", "nfeira", "nfim", "nfim"]),
            (13, 21, 1, 1, "troco", 0, 0, [], "Troco", ["troco"]),
            (10, 17, 1, 1, "socorro", 2, 2, [(10, 17), (17, 17), (17, 19), (10, 19)], "Dona Socorro", ["socorro"]),
            (23, 18, 1, 1, "juninho", 2, 3, [(23, 18), (26, 18), (26, 17), (23, 17)], "Juninho", ["juninho"]),
            (27, 10, 1, 1, "antonio", 2, 2, [(27, 10), (33, 10)], "Seu Antônio", ["antonio"]),
            (23, 7, 1, 1, "bia", 2, 3, [(22, 7), (27, 7)], "Bia", ["bia"]),
            # Interactive landmarks!
            (14, 14, 1, 1, "", 0, 0, [], "Faveira / Shade Tree", ["manga"]),
            (17, 7, 1, 1, "", 0, 0, [], "Bicicleta / Bike", ["bike"]),
            (22, 5, 1, 2, "", 0, 0, [], "Vitrine / Window", ["vazia", "vazia", "publica", "vazia"]),
            (30, 9, 4, 1, "", 0, 0, [], "Corsa 96 / Parked Car", ["corsa"]),
            (21, 19, 1, 1, "", 0, 0, [], "Bola / Soccer Ball", ["bola_praca"]),
        ],
        "lamps": [
            # pixel coords in 32px screen space: (x*32+16, y*32+16, radius)
            (11 * 32 + 32, 6 * 32 + 16, 100),   # Grandma's gate lamp
            (19 * 32 + 32, 6 * 32 + 16, 130),   # Locadora glowing entrance
            (28 * 32 + 32, 6 * 32 + 16, 95),    # Player's house doorway
            (8 * 32 + 16, 11 * 32 + 16, 120),   # Square NW streetlamp
            (31 * 32 + 16, 11 * 32 + 16, 120),  # Square NE streetlamp
            (8 * 32 + 16, 23 * 32 + 16, 120),   # Square SW streetlamp
            (31 * 32 + 16, 23 * 32 + 16, 120),  # Square SE streetlamp
            (30 * 32 + 16, 15 * 32 + 16, 110),  # Banca warm glow
        ],
        "slip": (2, 22 * 32 + 6, 5 * 32 + 6),
    }


def build_casa_vo_lia(tb: TilesetBuilder) -> dict:
    """20x15 Casa da Vó Lia — FULL walkable clearance around wicker chair & blue stool to TV!"""
    W, H = 20, 15
    g = RoomGrid(W, H, tb["terra"], indoor=True, wind=0)

    # Top walls (y=0..2) + wall drop shadow on row y=3 + side/bottom border
    g.fill_g(1, 3, 18, 3, tb["terra_sh"])
    g.fill_m(0, 0, 19, 1, tb["iw_lia_t"])
    g.fill_m(0, 2, 19, 2, tb["iw_lia_b"])
    g.fill_m(0, 3, 0, 14, tb["room_border"])
    g.fill_m(19, 3, 19, 14, tb["room_border"])
    g.fill_m(0, 14, 19, 14, tb["room_border"])
    g.fill_m(1, 13, 8, 13, tb["room_border"])
    g.fill_m(11, 13, 18, 13, tb["room_border"])
    # 2-tile exit threshold at x=9..10, y=13..14
    g.set_g(9, 13, tb["doormat"])
    g.set_g(10, 13, tb["doormat"])
    g.set_m(9, 14, 0)
    g.set_m(10, 14, 0)

    # Sunlit floral window (x=3..4, y=0..1) + diagonal sunbeam on terracotta floor!
    for r in range(2):
        for c in range(2):
            g.set_m(3 + c, r, tb[f"iwin_f_{r}_{c}"])
    for x, y in ((3, 3), (4, 3), (4, 4), (5, 4), (5, 5), (6, 5), (6, 6)):
        g.set_g(x, y, tb["terra_sun"])

    # Colorful crochet round rug (x=6..14, y=6..11 — 100% walkable!)
    for y in range(6, 12):
        for x in range(6, 15):
            dist = abs(x - 10) + abs(y - 8.5)
            if dist <= 1.8:
                g.set_g(x, y, tb["rug_lia_c"])
            elif dist <= 3.0:
                g.set_g(x, y, tb["rug_lia_m"])
            elif dist <= 4.3:
                g.set_g(x, y, tb["rug_lia_o"])
            elif dist <= 5.2:
                g.set_g(x, y, tb["rug_lia_e"])

    # TV Stand + Animated Top Gear Split-Screen CRT + Console (x=7..12, y=3..4)
    g.set_m(7, 3, tb["plant_flower"])
    g.set_m(8, 3, tb["stand_top"])
    g.set_m(9, 3, tb["crt_race_L"])
    g.set_m(10, 3, tb["crt_race_R"])
    g.set_m(11, 3, tb["stand_console"])
    g.set_m(12, 3, tb["stand_top"])
    # Notice row y=4,5,6,7 is COMPLETELY OPEN in front of TV stand!

    # Wicker chair (8, 8) + blue stool (12, 8) — FULL clearance on ALL 4 sides!
    # Backrest of wicker chair on Layer 2 (over) at (8, 7) for authentic depth!
    g.set_m(8, 8, tb["wicker_chair"])
    g.set_o(8, 7, tb["wicker_over"])
    g.set_m(12, 8, tb["blue_stool"])

    # Cozy olive sofa on left wall (x=1..2, y=5..7) + plant at (1, 9)
    for r in range(3):
        g.set_m(1, 5 + r, tb[f"sofa_{r}"])
    g.set_m(1, 9, tb["plant_pot"])

    # Sewing machine (x=17, y=3) + wicker cloth basket (x=17, y=7) — 100% REACHABLE!
    g.set_m(16, 3, tb["desk_top"])
    g.set_m(17, 3, tb["sewing"])
    g.set_m(17, 7, tb["basket"])

    return {
        "key": "lia",
        "pt": "Casa da Vó Lia",
        "en": "Grandma Lia's",
        "grid": g,
        "doors": [
            (9, 13, 2, 1, "vila", 11, 7, 0),
        ],
        "spots": [
            (6, 7, 1, 1, "lia", 0, 2, [], "Vó Lia", ["lia", "convite", "lpub", "lpriv"]),
            (9, 3, 3, 1, "", 0, 0, [], "TV & Top Gear", ["tv", "convite", "replay", "replay"]),
            (16, 3, 2, 1, "", 0, 0, [], "Costura / Sewing", ["costura"]),
            (8, 8, 1, 1, "", 0, 0, [], "Cadeira Boa / Good Chair", ["cadeira_boa"]),
        ],
        "lamps": [
            (10 * 32, 3 * 32 + 16, 140),   # CRT glow
            (4 * 32, 2 * 32 + 16, 110),    # Window light
        ],
    }


def build_locadora_rebobina(tb: TilesetBuilder) -> dict:
    """20x15 Locadora Rebobina — 100% locked scale, walkable right up to counter & shelves!"""
    W, H = 20, 15
    g = RoomGrid(W, H, tb["terra"], indoor=True, wind=0)

    g.fill_m(0, 0, 19, 1, tb["iw_loja_t"])
    g.fill_m(0, 2, 19, 2, tb["iw_loja_b"])
    g.fill_m(0, 3, 0, 14, tb["room_border"])
    g.fill_m(19, 3, 19, 14, tb["room_border"])
    g.fill_m(0, 14, 19, 14, tb["room_border"])
    g.fill_m(1, 13, 8, 13, tb["room_border"])
    g.fill_m(11, 13, 18, 13, tb["room_border"])
    g.set_g(9, 13, tb["doormat"])
    g.set_g(10, 13, tb["doormat"])
    g.set_m(9, 14, 0)
    g.set_m(10, 14, 0)

    # Wall decor (racing CRT, spinning fan, Rio sunset poster)
    g.set_m(3, 1, tb["crt_race_L"])
    g.set_m(4, 1, tb["crt_race_R"])
    g.set_m(6, 1, tb["wall_fan"])
    g.set_m(14, 1, tb["poster_rio"])

    # Sunrise woven rug in center (x=5..14, y=7..11 — 100% walkable!)
    for y in range(7, 12):
        for x in range(5, 15):
            if y <= 8:
                g.set_g(x, y, tb["rug_loja_sun"])
            elif y == 9:
                g.set_g(x, y, tb["rug_loja_wave"])
            else:
                g.set_g(x, y, tb["rug_loja_cream"])

    # Scale-locked wooden rental counter (x=6..13, y=5) — Dito stands behind at (9, 4)!
    g.fill_g(1, 3, 18, 3, tb["terra_sh"])
    for x in range(6, 14):
        g.set_m(x, 5, tb["counter_reg"] if x == 12 else tb["counter_mid"])
        g.set_o(x, 5, tb["counter_over"])  # Clips Dito's lower apron cleanly behind counter!
    g.set_m(5, 5, tb["plant_pot"])
    g.set_m(14, 5, tb["plant_flower"])
    # Skateboard & properly-sized soccer ball tucked neatly by left wall!
    g.set_m(3, 3, tb["skateboard"])
    g.set_m(4, 3, tb["soccer_ball"])

    # Left & right tilted colorful game shelves — walkable RIGHT UP TO x=2 and x=17!
    for y in range(4, 12):
        g.set_m(1, y, tb["shelf_l"])
        g.set_m(18, y, tb["shelf_r"])

    return {
        "key": "loja",
        "pt": "Locadora Rebobina",
        "en": "Rebobina Rentals",
        "grid": g,
        "doors": [
            (9, 13, 2, 1, "vila", 19, 7, 0),
        ],
        "spots": [
            # Dito behind counter: player walks up to y=6 and talks straight across!
            (9, 4, 2, 2, "dito", 0, 0, [], "Dito", ["dito", "lembra", "dfim", "dfim"]),
            (1, 7, 1, 4, "", 0, 0, [], "Fitas Mega Drive / Sega", ["dupla"]),
            (18, 7, 1, 4, "", 0, 0, [], "Fitas SNES / Classics", ["capa"]),
        ],
        "lamps": [
            (10 * 32, 5 * 32, 160),
            (4 * 32, 2 * 32, 110),
            (15 * 32, 3 * 32, 110),
        ],
    }


def build_meu_quarto(tb: TilesetBuilder) -> dict:
    """20x15 Meu Quarto — walkable bookshelf + boombox, properly-sized ball, clean bed!"""
    W, H = 20, 15
    g = RoomGrid(W, H, tb["terra"], indoor=True, wind=0)

    g.fill_g(1, 3, 18, 3, tb["terra_sh"])
    g.fill_m(0, 0, 19, 1, tb["iw_casa_t"])
    g.fill_m(0, 2, 19, 2, tb["iw_casa_b"])
    g.fill_m(0, 3, 0, 14, tb["room_border"])
    g.fill_m(19, 3, 19, 14, tb["room_border"])
    g.fill_m(0, 14, 19, 14, tb["room_border"])
    g.fill_m(1, 13, 8, 13, tb["room_border"])
    g.fill_m(11, 13, 18, 13, tb["room_border"])
    g.set_g(9, 13, tb["doormat"])
    g.set_g(10, 13, tb["doormat"])
    g.set_m(9, 14, 0)
    g.set_m(10, 14, 0)

    # Sunlit window + Saturn space poster + cork pinboard
    for r in range(2):
        for c in range(2):
            g.set_m(3 + c, r, tb[f"iwin_p_{r}_{c}"])
    g.set_m(7, 1, tb["poster_space"])
    g.set_m(13, 1, tb["pinboard"])
    g.set_m(14, 1, tb["pinboard"])
    for x, y in ((3, 3), (4, 3), (4, 4), (5, 4), (5, 5), (6, 5)):
        g.set_g(x, y, tb["terra_sun"])

    # Bed (x=1..2, y=4..6, cleanly solid!) + Starry chest (x=1..2, y=10)
    for r in range(3):
        for c in range(2):
            g.set_m(1 + c, 4 + r, tb[f"bed_{r}_{c}"])
    g.set_m(1, 10, tb["chest_l"])
    g.set_m(2, 10, tb["chest_r"])

    # PROPERLY-SIZED SOCCER BALL (knee-high!) at (4, 4) — reachable from right & below!
    g.set_m(4, 4, tb["soccer_ball"])

    # Desk + Animated 16-bit Platformer CRT + Console (x=8..12, y=3) + chair (10, 5)
    g.set_m(8, 3, tb["desk_top"])
    g.set_m(9, 3, tb["crt_plat_L"])
    g.set_m(10, 3, tb["crt_plat_R"])
    g.set_m(11, 3, tb["stand_console"])
    g.set_m(12, 3, tb["desk_top"])
    g.set_m(10, 6, tb["wicker_chair"])
    g.set_o(10, 5, tb["wicker_over"])

    # FULLY REACHABLE BOOKSHELF + GREEN BOOMBOX (x=15..17, y=3..4) + plant (18, 4)!
    # Walkable floor runs all the way across y=5..12, x=3..18!
    g.set_m(15, 3, tb["bookshelf_t"])
    g.set_m(16, 3, tb["bookshelf_tb"])
    g.set_m(17, 3, tb["bookshelf_t"])
    g.set_m(15, 4, tb["bookshelf_b"])
    g.set_m(16, 4, tb["bookshelf_b"])
    g.set_m(17, 4, tb["bookshelf_b"])
    g.set_m(18, 4, tb["plant_pot"])

    return {
        "key": "casa",
        "pt": "Meu Quarto",
        "en": "My Bedroom",
        "grid": g,
        "doors": [
            (9, 13, 2, 1, "vila", 28, 7, 0),
        ],
        "spots": [
            (9, 3, 3, 1, "", 0, 0, [], "TV & Console", ["tele", "replay", "replay", "replay"]),
            (13, 2, 2, 2, "", 0, 0, [], "Mural / Pinboard", ["mural", "mural", "foto", "privada"]),
            (15, 4, 3, 1, "", 0, 0, [], "Estante & Rádio / Bookshelf", ["estante"]),
            (1, 10, 2, 1, "", 0, 0, [], "Baú / Toy Chest", ["bau"]),
            (4, 4, 1, 1, "", 0, 0, [], "Bola / Soccer Ball", ["bola_quarto"]),
        ],
        "lamps": [
            (10 * 32, 3 * 32 + 16, 130),
            (4 * 32, 2 * 32 + 16, 100),
        ],
        "slip": (3, 13 * 32 + 6, 1 * 32 + 6),
    }


def build_banca(tb: TilesetBuilder) -> dict:
    """20x15 Banca Ponto & Vírgula — Seu Raimundo jornaleiro + reachable magazine racks!"""
    W, H = 20, 15
    g = RoomGrid(W, H, tb["banca_fl"], indoor=True, wind=0)

    g.fill_m(0, 0, 19, 0, tb["iw_banca_t"])
    g.fill_m(0, 1, 19, 1, tb["iw_banca_t"])
    g.fill_m(0, 2, 19, 2, tb["iw_banca_b"])
    for x in range(1, 19):
        g.set_o(x, 0, tb["awning_yel"])
    g.fill_m(0, 3, 0, 14, tb["room_border"])
    g.fill_m(19, 3, 19, 14, tb["room_border"])
    g.fill_m(0, 14, 19, 14, tb["room_border"])
    g.fill_m(1, 13, 8, 13, tb["room_border"])
    g.fill_m(11, 13, 18, 13, tb["room_border"])
    g.set_g(9, 13, tb["doormat"])
    g.set_g(10, 13, tb["doormat"])
    g.set_m(9, 14, 0)
    g.set_m(10, 14, 0)

    # Wide sunny tropical window + spinning wall fan
    for c in range(4):
        g.set_m(8 + c, 1, tb["iwin_p_0_0" if c % 2 == 0 else "iwin_p_0_1"])
    g.set_m(4, 1, tb["wall_fan"])
    for x in range(7, 13):
        for y in range(6, 9):
            g.set_g(x, y, tb["banca_fl_sun"])

    # Green desk + transistor radio + Seu Raimundo standing behind at (9, 4)!
    g.fill_g(1, 3, 18, 3, tb["banca_fl_sh"])
    for x in range(6, 14):
        g.set_m(x, 5, tb["banca_radio"] if x == 11 else tb["banca_desk"])
        g.set_o(x, 5, tb["counter_over"])

    # Magazine & sticker-album racks along both sides — walkable right up to x=2 and x=17!
    for y in range(4, 11):
        g.set_m(1, y, tb["mag_l"])
        g.set_m(18, y, tb["mag_r"])

    return {
        "key": "banca",
        "pt": "Banca Ponto & Vírgula",
        "en": "Ponto & Vírgula Newsstand",
        "grid": g,
        "doors": [
            (9, 13, 2, 1, "vila", 28, 16, 3),
        ],
        "spots": [
            (9, 4, 2, 2, "raimundo", 0, 0, [], "Seu Raimundo", ["raimundo"]),
            (11, 5, 1, 1, "", 0, 0, [], "Rádio / Radio", ["radio"]),
            (1, 6, 1, 4, "", 0, 0, [], "Revistas / Magazines", ["dica"]),
            (18, 6, 1, 4, "", 0, 0, [], "Seção de Cartas / Letters", ["carta"]),
        ],
        "lamps": [
            (10 * 32, 4 * 32, 140),
            (14 * 32, 2 * 32, 100),
        ],
    }


def build_all_rooms(tb: TilesetBuilder) -> list[dict]:
    return [
        build_praca_da_faveira(tb),
        build_casa_vo_lia(tb),
        build_locadora_rebobina(tb),
        build_meu_quarto(tb),
        build_banca(tb),
    ]
