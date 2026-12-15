"""Compile Curator World CW05 — Living Neighborhood (Schedules, Autonomous Minds, Live 90s Traffic)
across interconnected zones from Praça da Faveira down Av. Mal. Juarez Távora to Mercado do Parque Piauí!
"""
from __future__ import annotations

import csv
import json
import re
import struct
import sys
import tempfile
import zlib
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parent
if str(ROOT) not in sys.path:
    sys.path.insert(0, str(ROOT))

from composer import compose_all_rooms
import weather
import social

CW_ROOMS = 192
CW_SPRITES = 256
CW_PORTRAITS = 16
CW_CARS = 5
CW_CAR_W = 184
CW_CAR_H = 84
CW_LANES = 4
CW_DOORS = 12
CW_SPOTS = 24
CW_OVERLAYS = 40
CW_LAMPS = 12
CW_NODES = 640
CW_GAMES = 24
CW_BUS_STOPS = 32
CW_MAX_COLS = 40
CW_MAX_ROWS = 30
CW_STRINGS = 131072
ROOM_META_SIZE = 16

MAP_STRUCT_SIZE = (
    4                           # CwLabel name
    + 4                         # w[2], h[2]
    + 4                         # cols, rows, indoor, wind
    + 8                         # bg_off, bg_crc
    + 12                        # ov_off, ov_bytes, ov_crc
    + 4                         # ov_count, slip_stage, pad[2]
    + 4                         # slip_x[2], slip_y[2]
    + CW_MAX_ROWS * CW_MAX_COLS # 1200
    + CW_DOORS * 8              # 96
    + CW_SPOTS * 40             # 960
    + CW_OVERLAYS * 16
    + CW_LANES * 8              # 32
    + CW_LAMPS * 5              # 60
)

NODE_STRUCT_SIZE = 34


def read(name: str):
    def unique(pairs):
        obj = dict(pairs)
        if len(obj) != len(pairs):
            raise ValueError(f"Duplicate key in {name}")
        return obj
    from fields import validate
    return validate(ROOT / name, json.loads((ROOT / name).read_text(encoding="utf8"), object_pairs_hook=unique))


def publish(path: Path, data: bytes):
    path.parent.mkdir(parents=True, exist_ok=True)
    import os
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as f:
        tmp=Path(f.name)
        try:
            f.write(data)
            f.flush()
            os.fsync(f.fileno())
        except Exception:
            tmp.unlink(missing_ok=True)
            raise
    try:
        tmp.replace(path)
        directory=os.open(path.parent,os.O_RDONLY)
        try:
            os.fsync(directory)
        finally:
            os.close(directory)
    finally:
        tmp.unlink(missing_ok=True)


def require(ok, message: str):
    if not ok:
        raise ValueError(message)


def fixed(data: bytes, size: int) -> bytes:
    require(len(data) <= size, f"Table overflow {len(data)} > {size}")
    return data.ljust(size, b"\0")


def pixels_rgb565(image: Image.Image, *, opaque: bool = False) -> bytes:
    rgba = image.convert("RGBA")
    data = rgba.get_flattened_data() if hasattr(rgba, "get_flattened_data") else rgba.getdata()
    out = bytearray()
    for r, g, b, a in data:
        c = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
        if opaque:
            out += struct.pack("<H", max(c, 1))
        else:
            out += struct.pack("<H", max(c, 1) if a >= 128 else 0)
    return bytes(out)


def crop_grid(img: Image.Image, n: int, idx: int) -> Image.Image:
    x, y = idx % n, idx // n
    w, h = img.size
    return img.crop((x * w // n, y * h // n, (x + 1) * w // n, (y + 1) * h // n))


def _clean_alpha_specks(src: Image.Image) -> Image.Image:
    """Remove tiny isolated alpha speckles (like stray pixels below feet) without altering sprite art."""
    w, h = src.size
    a = src.getchannel("A")
    px = a.load()
    # Quick row-occupancy trim: drop isolated bottom rows with very few opaque pixels separated by empty rows
    row_counts = [sum(1 for x in range(w) if px[x, y] >= 128) for y in range(h)]
    # Find largest vertical span of rows with >= 6 opaque pixels (the actual character body)
    best_s, best_e, s = 0, h, None
    for y, c in enumerate(row_counts):
        if c >= 6:
            if s is None:
                s = y
        elif s is not None:
            if y - s > best_e - best_s:
                best_s, best_e = s, y
            s = None
    if s is not None and (h - s > best_e - best_s or best_e == h):
        best_s, best_e = s, h
    if best_e - best_s >= h // 3:
        return src.crop((0, best_s, w, best_e))
    return src


def fit_sprite_64x80(img: Image.Image, target_h: int, offset_x: int = 0) -> Image.Image:
    src = img.convert("RGBA")
    mask = src.getchannel("A").point(lambda a: 255 if a >= 128 else 0)
    box = mask.getbbox()
    if box:
        src = src.crop(box)
        src = _clean_alpha_specks(src)
        mask2 = src.getchannel("A").point(lambda a: 255 if a >= 128 else 0)
        box2 = mask2.getbbox()
        if box2:
            src = src.crop(box2)
    src.thumbnail((62, target_h), Image.Resampling.LANCZOS)
    canvas = Image.new("RGBA", (64, 80), (0, 0, 0, 0))
    x = max(0, min(64 - src.width, (64 - src.width) // 2 + offset_x))
    canvas.paste(src, (x, 80 - src.height), src)
    return canvas


def fit_car(img: Image.Image, size) -> Image.Image:
    src = img.convert("RGBA")
    mask = src.getchannel("A").point(lambda a: 255 if a >= 128 else 0)
    box = mask.getbbox()
    if box:
        src = src.crop(box)
    src = src.resize(size, Image.Resampling.LANCZOS)
    canvas = Image.new("RGBA", (CW_CAR_W, CW_CAR_H), (0, 0, 0, 0))
    canvas.paste(src, ((CW_CAR_W - src.width) // 2, CW_CAR_H - src.height), src)
    return canvas


def fit_portrait_80(img: Image.Image) -> Image.Image:
    src = img.convert("RGBA")
    mask = src.getchannel("A").point(lambda a: 255 if a >= 128 else 0)
    box = mask.getbbox()
    if box:
        src = src.crop(box)
    src.thumbnail((80, 80), Image.Resampling.LANCZOS)
    canvas = Image.new("RGBA", (80, 80), (0, 0, 0, 0))
    canvas.paste(src, ((80 - src.width) // 2, 80 - src.height), src)
    return canvas


def minute(s: str) -> int:
    require(re.fullmatch(r"(?:[01]\d|2[0-3]):[0-5]\d", s), f"Bad time {s}")
    return int(s[:2]) * 60 + int(s[3:])


def soundtrack(clock: dict, music: dict) -> bytes:
    keys = clock["keys"]
    times = [minute(k[0]) for k in keys]
    ticks = clock["ticks_per_minute"]
    require(times == sorted(set(times)) and times[0] == 0 and len(times) == 8 and 1 <= ticks <= 255,
            "Use 8 ordered clock keys from midnight")
    # Start in crisp sunny morning (09:30) so Vó Lia is sweeping, kids are playing, & cars are cruising!
    out = bytearray(struct.pack("<HBx", minute("09:30"), ticks))
    for t, (_, r, g, b, light) in zip(times, keys):
        require(max(r, g, b) <= 150 and light <= 100, "Light key out of range")
        out += struct.pack("<H4B", t, r, g, b, light)
    for period in ("day", "night", "indoor", "rain"):
        score = music.get(period, music["day" if period == "indoor" else "night"])
        require(50 <= score["bpm"] <= 160 and len(score["bars"]) == 8, "Expected 8 bars, 50..160 bpm")
        out += struct.pack("<I", round(44100 * 30 / score["bpm"]))
        for chord, melody in score["bars"]:
            notes, lead = chord.split(), melody.split()
            require(len(notes) == 4 and len(lead) == 8, "Expected four chord notes and eight eighths")
            for n in notes + lead:
                require(re.fullmatch(r"\.|[A-G]#?[1-6]", n), f"Invalid pitch {n}")
                if n == ".":
                    out += bytes(4)
                    continue
                midi = 12 * (int(n[-1]) + 1) + "C D EF G A B".index(n[0]) + ("#" in n)
                out += struct.pack("<I", round(440 * 2 ** ((midi - 69) / 12) * 2 ** 32 / 44100))
    return bytes(out)


def tuning():
    t = read("world/tuning.json")
    for k,lo,hi in (("walk_frames",2,24),("run_frames",2,24),("bike_frames",2,24),
                    ("gait_frames",4,120),("traffic_percent",25,300),("bike_height",32,78)):
        require(type(t[k]) is int and lo <= t[k] <= hi, f"{k}: expected {lo}..{hi}")
    require(1<=t.get("input_buffer",24)<=24,"input_buffer")
    require(type(t["shadows"]) is bool, "shadows must be boolean")
    require(type(t["bike_enabled"]) is bool, "bike_enabled must be boolean")
    require(len(t["npc_frames"])==3 and all(type(n) is int and 3<=n<=60 for n in t["npc_frames"]), "npc_frames")
    w,h = t["car_size"]
    require(32<=w<=CW_CAR_W and 16<=h<=CW_CAR_H, "Invalid car size")
    return t


def build_cast_and_cars(direction: dict):
    t = tuning()
    assets = ROOT / "assets"
    hero_sheet = Image.open(assets / direction["assets"]["hero"]["file"]).convert("RGBA")
    cars_sheet = Image.open(assets / "traffic_cars.png").convert("RGBA")


    sprites: list[Image.Image] = []
    portraits: list[Image.Image] = []
    cars: list[Image.Image] = [fit_car(crop_grid(cars_sheet, 2, i),t["car_size"]) for i in range(4)]
    bus_img = Image.open(assets / "props" / "bus_706_traffic.png").convert("RGBA")
    cars.append(fit_car(bus_img, (182, 82)))
    cast_meta: dict[str, tuple[int, int, int]] = {}

    # 0..11: Hero (56px so proportions feel natural alongside 53px kids & 60px adults)
    hero = direction["hero"]
    hero_h = hero["height"]
    require(24<=hero_h<=76 and len(hero["cells"])==12,"Expected 12 hero frames, height 24..76")
    for j, ci in enumerate(hero["cells"]):
        sprites.append(fit_sprite_64x80(crop_grid(hero_sheet, 4, ci), hero_h, hero["offsets"].get(str(j), 0)))

    if t["bike_enabled"]:
        from composer import cell
        with Image.open(assets / direction["assets"]["rider"]["file"]) as rider:
            for idx in range(6):
                frame = cell(rider.convert("RGBA"),2,3,idx)
                require(frame.getchannel("A").getextrema()[0]<32 and frame.getchannel("A").getextrema()[1]>224, "Invalid bike frame")
                sprites.append(fit_sprite_64x80(frame,t["bike_height"]))
    for path,grid,idx in read("world/portraits.json"):
        with Image.open(assets / path) as src:
            require(0 <= idx < grid*grid, path)
            portraits.append(fit_portrait_80(crop_grid(src.convert("RGBA"),grid,idx)))

    for name, spec in read("world/cast.json").items():
        sheet = Image.open(assets / spec["sheet"]).convert("RGBA")
        require(len(spec["cells"]) in (1,2,4,6), f"{name}: expected 1, 2, 4 or 6 frames")
        require(0 <= spec["portrait"] <= len(portraits) and 0 < spec["height"] <= 72, name)
        cast_meta[name] = (len(sprites), spec["portrait"], len(spec["cells"]))
        for idx in spec["cells"]:
            require(0 <= idx < spec["grid"]**2, name)
            frame = crop_grid(sheet, spec["grid"], idx)
            if "rects" in spec:
                frame = sheet.crop(spec["rects"][idx])
            require(frame.getchannel("A").getextrema()[0]<32 and frame.getchannel("A").getextrema()[1]>224, name)
            sprites.append(fit_sprite_64x80(frame, spec["height"]))

    require(len(sprites) <= CW_SPRITES, f"Too many sprites {len(sprites)} > {CW_SPRITES}")
    require(len(portraits) <= CW_PORTRAITS, f"Too many portraits {len(portraits)} > {CW_PORTRAITS}")
    return sprites, portraits, cars, cast_meta


def load_bus_stops() -> list[dict]:
    path = ROOT / "world" / "bus.json"
    if not path.is_file():
        return []
    return read("world/bus.json")


def validate_cw05(rooms: list[dict], data: dict, cast_meta: dict):
    with (ROOT.parent / "curator-data/catalog.tsv").open(encoding="utf8") as f:
        catalog = {r["id"] for r in csv.DictReader(f, delimiter="\t")}
    games, nodes = data["games"], data["nodes"]
    bus_stops = load_bus_stops()
    require(len(bus_stops) <= CW_BUS_STOPS, f"Too many bus stops {len(bus_stops)}")
    require(len(games) <= CW_GAMES and set(games.values()) <= catalog, "Game missing from catalog")
    require(len(nodes) < CW_NODES and all(0 <= len(n["options"]) <= 2 for n in nodes.values()), "Dialogue limits")
    require(rooms and len(rooms) <= CW_ROOMS, f"Too many rooms {len(rooms)}")

    by_key = {r["key"]: r for r in rooms}
    bus_by_room = {s["room"]: s for s in bus_stops}
    walk_by_key = {}

    for r in rooms:
        key = r["key"]
        cols, rows = r["w"] // 32, r["h"] // 32
        walk = {(x, y) for y in range(rows) for x in range(cols) if r["floor"][y][x]}
        for ly, direction, speed, mask in r["lanes"]:
            require(0 < ly < r["h"] and direction in (0,1) and 0 < speed <= 12 and 0 < mask <= (1 << CW_CARS) - 1, key)
        for x,y,radius in r["lamps"]:
            require(0 <= x < r["w"] and 0 <= y < r["h"] and 0 < radius < 256, key)

        if "spawn" in r:
            seed = (r["spawn"][0], r["spawn"][1])
            require(seed in walk, f"{key}: spawn {seed} blocked")
        else:
            seed = None
            for other in rooms:
                for _, _, _, _, dest, tx, ty, _ in other["doors"]:
                    if dest == key:
                        seed = (tx, ty)
                        break
            if seed is None and key in bus_by_room:
                seed = (bus_by_room[key]["arrival"][0], bus_by_room[key]["arrival"][1])
            require(seed is not None and seed in walk, f"{key}: landing {seed} blocked")

        seen, stack = set(), [seed]
        while stack:
            cx, cy = stack.pop()
            if (cx, cy) in seen:
                continue
            seen.add((cx, cy))
            for nx, ny in ((cx - 1, cy), (cx + 1, cy), (cx, cy - 1), (cx, cy + 1)):
                if (nx, ny) in walk and (nx, ny) not in seen:
                    stack.append((nx, ny))

        walk_by_key[key] = seen
        for field, limit in (("spots", CW_SPOTS), ("doors", CW_DOORS), ("overlays", CW_OVERLAYS),
                             ("lanes", CW_LANES), ("lamps", CW_LAMPS)):
            require(len(r[field]) <= limit, f"{key}: too many {field}")
        for dx, dy, dw, dh, dest, tx, ty, facing in r["doors"]:
            require(facing in range(4), key)
            require(dest in by_key, f"{key}: unknown dest {dest}")
            adj = any(
                (x + ox, y + oy) in seen
                for y in range(dy, dy + dh)
                for x in range(dx, dx + dw)
                for ox, oy in ((0, 1), (0, -1), (1, 0), (-1, 0))
            )
            require(adj, f"{key}: door to {dest} at ({dx},{dy}) unreachable!")

        occupied = {}
        for sp in r["spots"]:
            sx, sy, sw, sh, actor, anim_kind, facing, patrol, sp_label, refs, pace, sh0, eh0 = sp
            require(0 <= sx < sx+sw <= cols and 0 <= sy < sy+sh <= rows, sp_label)
            if not actor:
                require(any((x+dx,y+dy) in seen for x in range(sx,sx+sw) for y in range(sy,sy+sh)
                            for dx,dy in ((1,0),(-1,0),(0,1),(0,-1))), f"{key}: inaccessible {sp_label}")
            require(1 <= len(refs) <= 4 and len(patrol) <= 6 and 0 <= sh0 < 24 and 0 <= eh0 <= 24, sp_label)
            require(facing in range(4) and anim_kind in range(5) and pace in range(3) and sh0!=eh0, sp_label)
            if actor:
                require(actor in cast_meta, f"{key}: unknown actor {actor}")
                require((sx,sy) in seen, f"{key}: blocked actor {actor}")
                for hour in range(24):
                    active = sh0 <= hour < eh0 if sh0 < eh0 else hour >= sh0 or hour < eh0
                    if active:
                        slot = (sx,sy,hour)
                        require(slot not in occupied, f"{key}: {actor} overlaps {occupied.get(slot)} at {slot}")
                        occupied[slot] = actor
                count = cast_meta[actor][2]
                require(count >= (1,4,6,2,6)[anim_kind], f"{actor}: missing frames")
                require(bool(patrol) == (anim_kind in (2,4)) and len(patrol)!=1, actor)
            for ref in refs:
                require(ref in nodes, f"{key}: unknown node {ref}")
            if patrol:
                paths = {(sx,sy)}
                frontier = list(paths)
                while frontier:
                    x,y = frontier.pop()
                    for pt in ((x-1,y),(x+1,y),(x,y-1),(x,y+1)):
                        if pt in seen and pt not in paths and r["floor"][pt[1]][pt[0]] != 2:
                            frontier.append(pt)
                            paths.add(pt)
                require(all(tuple(p) in paths for p in patrol), f"{key}: no sidewalk route for {actor}")
            for px, py in patrol:
                require((px, py) in seen, f"{key}: patrol ({px},{py}) for {sp_label} not walkable!")

    # Validate bus stops and reachable room graph (doors + city bus transit!)
    for stop in bus_stops:
        rk = stop["room"]
        require(rk in by_key and not by_key[rk]["indoor"], f"Invalid bus stop room {rk}")
        tx, ty, bdir = stop["arrival"]
        require(bdir in range(4) and (tx, ty) in walk_by_key[rk], f"Bus stop {rk} landing ({tx},{ty}) blocked")
        require(1 <= stop["mins"] <= 60 and 1 <= stop["line"] <= 255, f"Invalid bus stop timing {rk}")

    bus_rooms = [s["room"] for s in bus_stops]
    reached, rq = set(), [rooms[0]["key"]]
    while rq:
        rk = rq.pop()
        if rk in reached:
            continue
        reached.add(rk)
        for _, _, _, _, dest, tx, ty, _ in by_key[rk]["doors"]:
            require((tx, ty) in walk_by_key[dest], f"{rk}->{dest}: landing ({tx},{ty}) blocked!")
            require(any(d[4] == rk for d in by_key[dest]["doors"]), f"{rk}->{dest}: missing return door!")
            rq.append(dest)
        if rk in bus_by_room:
            for dest in bus_rooms:
                if dest not in reached:
                    rq.append(dest)
    require(reached == set(by_key), f"Unreachable rooms: {set(by_key) - reached}")


def indexed(im, transparent=True, slots=256):
    """A local indexed RGB565 palette followed by one byte per pixel."""
    q = im.convert("RGB").quantize(colors=slots - 1, dither=Image.Dither.NONE)
    colors = bytes(q.getpalette()).ljust((slots - 1) * 3, b"\0")[:(slots - 1) * 3]
    palette = b"\0\0" + pixels_rgb565(Image.frombytes("RGB", (slots - 1, 1), colors), opaque=True)
    ids = q.convert("P").tobytes().translate(bytes(range(1, slots)) + b"\0" * (257 - slots))
    if transparent:
        pixels = Image.frombytes("L", im.size, ids)
        pixels.paste(0, (0, 0, *im.size), im.getchannel("A").point(lambda a: 255 if a < 128 else 0))
        ids = pixels.tobytes()
    return palette + ids


def indexed4(im):
    """4bpp packed 16-color SNES sprite: 32-byte RGB565 palette + 2 pixels per byte (lo nibble = even x, hi = odd x)."""
    raw = indexed(im, True, 16)
    pal, ids = raw[:32], raw[32:]
    packed = bytes(((ids[i + 1] & 15) << 4) | (ids[i] & 15) for i in range(0, len(ids), 2))
    return pal + packed


def terrain(im):
    import hashlib, inspect, PIL
    version = PIL.__version__ + str(im.size) + "".join(inspect.getsource(f) for f in (pixels_rgb565,indexed,_terrain))
    key = hashlib.sha256(version.encode()+im.convert("RGB").tobytes()).hexdigest()
    path = ROOT.parent/"build/world-cache"/key
    if path.is_file():
        data=path.read_bytes()
        if data[:32]==hashlib.sha256(data[32:]).digest():
            return data[32:]
    raw=_terrain(im)
    publish(path,hashlib.sha256(raw).digest()+raw)
    return raw


def _terrain(im):
    raw = indexed(im, False)
    pixels = Image.frombytes("L",im.size,raw[512:])
    tiles, refs = {}, bytearray()
    for y in range(0,im.height,32):
        for x in range(0,im.width,32):
            block = pixels.crop((x,y,x+32,y+32)).tobytes()
            refs.extend(struct.pack("<H", tiles.setdefault(block,len(tiles))))
    return raw[:512] + refs + b"".join(tiles)


def episode(rooms=None):
    from missions import expand
    from composer import residents
    data, lock = read("sabado.json"), read("ids.json")
    for name, person in residents():
        key = "npc_"+name
        require(key not in data["nodes"], f"Duplicate {key}")
        game = person.get("game")
        opts = [["Jogar","Play","!"+game],["Ver ficha","Details","?"+game]] if game else []
        data["nodes"][key] = dict(who=person["label"],pt=person["pt"],en=person["en"],options=opts)
    from diagnostics import render
    for key,node in data["nodes"].items():
        data["nodes"][key]=render(node,data.get("bindings",{}))
    expand(data, rooms if rooms is not None else compose_all_rooms(),lock["milestones"])
    # Merge generated records into published slots, with new content at the end.
    for field in ("nodes","milestones"):
        entries = data[field]
        prior = lock[field]
        require(all(k in entries for k in prior), f"Deleted published {field}")
        data[field] = {k:entries[k] for k in prior} | entries
    return data


def compile_world(data=None, direction=None, music=None) -> bytes:
    rooms = compose_all_rooms()
    data = data or episode(rooms)
    direction = direction or read("direction.json")
    music = music or read("music.json")

    ids = read("ids.json")
    for field, entries in (("scenes",[r["key"] for r in rooms]),("nodes",list(data["nodes"])),
                           ("cast",list(read("world/cast.json")))):
        require(entries[:len(ids[field])]==ids[field], f"Reordered {field}. Preserve IDs or migrate saves.")
    sprites, portraits, cars, cast_meta = build_cast_and_cars(direction)
    validate_cw05(rooms, data, cast_meta)

    social.schedules(rooms)
    identities = social.identities()
    room_keys = [r["key"] for r in rooms]
    casebook = social.cases(rooms, CW_ROOMS)
    node_keys = list(data["nodes"].keys())
    game_keys = list(data["games"].keys())
    milestones = data.get("milestones",{})
    flags = list(milestones)
    require(len(flags)<=15,"At most 15 persistent milestones")
    require(flags[:len(ids.get("milestones",[]))]==ids.get("milestones",[]),"Reordered milestones")
    def flag(name):
        return flags.index(name)+1 if name else 0
    for key in node_keys:
        chain = set()
        while "requires" in data["nodes"][key]:
            require(key not in chain, f"Loop in dialogue condition {key}")
            chain.add(key)
            key = data["nodes"][key]["otherwise"]

    strings = bytearray(b"\0\0")
    str_cache: dict[str, bytes] = {}

    def string(s: str) -> bytes:
        require(s.strip() and "\0" not in s, f"Bad string {s!r}")
        if s not in str_cache:
            if len(strings) & 1:
                strings.append(0)
            off = len(strings)
            strings.extend(s.encode("utf8") + b"\0")
            require(len(strings) <= CW_STRINGS, f"String overflow {len(strings)}")
            str_cache[s] = struct.pack("<H", off >> 1)
        return str_cache[s]

    def pair(pt: str, en: str) -> bytes:
        return string(pt) + string(en)

    def label(s: str) -> bytes:
        parts = s.split(" / ")
        return pair(parts[0], parts[-1])

    spr_blob = b"".join(indexed4(im) for im in sprites)
    port_blob = b"".join(indexed(im, True, 64) for im in portraits)
    car_blob = fixed(b"".join(indexed(im, True, 64) for im in cars), CW_CARS * (128 + CW_CAR_H * CW_CAR_W))

    t = tuning()
    pack_size = (
        len(car_blob)
        + CW_ROOMS * ROOM_META_SIZE
        + CW_NODES * NODE_STRUCT_SIZE
        + CW_GAMES * 2
        + 8
        + 4 * 2 * 4 + 15 * 5 + 1
        + 4 + 8 * 6 + 4 * 388
        + 12
        + CW_STRINGS + 8 + CW_ROOMS*4 + 256*8 + 256*14 + 4 + 32 + 256*6 + 4 + CW_BUS_STOPS * 16 + 8 + 20 + 8
    )
    tail_offset = 12 + pack_size
    tail_chunks: list[bytes] = []
    meta_records = bytearray()

    # Precompute outdoor wind propagation delay and indoor->parent_street mapping for all rooms
    by_key_r = {r["key"]: r for r in rooms}
    wind_delay = {rooms[0]["key"]: 0}
    wq = [rooms[0]["key"]]
    for rk in wq:
        for _, _, _, _, dest, *_ in by_key_r[rk]["doors"]:
            if not by_key_r[dest]["indoor"] and dest not in wind_delay:
                wind_delay[dest] = min(254, wind_delay[rk] + 1)
                wq.append(dest)

    for r in rooms:
        map_off = tail_offset
        tail_offset += MAP_STRUCT_SIZE
        bg_bytes = terrain(r["bg"])
        bg_off = tail_offset
        bg_crc = zlib.crc32(bg_bytes)
        tail_offset += len(bg_bytes)

        ov_buf = bytearray()
        ov_headers = bytearray()
        offsets = {}
        for ov in r["overlays"]:
            key = id(ov["image"])
            if key not in offsets:
                offsets[key] = len(ov_buf)
                ov_buf.extend(indexed(ov["image"]))
                if len(ov_buf) % 2:
                    ov_buf.append(0)
            local_off = offsets[key]
            ov_headers.extend(struct.pack("<HHHHHBBI",
                                          ov["x"], ov["y"], ov["w"], ov["h"],
                                          ov["sort_y"], ov["sway"], ov["always_over"], local_off))
        require(len(bg_bytes)+len(ov_buf) <= 960000, f"{r['key']}: room exceeds shared reel arena")
        ov_off = tail_offset
        ov_crc = zlib.crc32(ov_buf) if ov_buf else 0
        tail_offset += len(ov_buf)

        cols, rows = r["w"] // 32, r["h"] // 32
        floor_bytes = bytearray(CW_MAX_ROWS * CW_MAX_COLS)
        for y in range(rows):
            for x in range(cols):
                floor_bytes[y * CW_MAX_COLS + x] = r["floor"][y][x]

        for tile,bits in social.zones(r):
            if floor_bytes[tile]:
                floor_bytes[tile] |= bits
        doors_blob = bytearray()
        for dx, dy, dw, dh, dest, tx, ty, exit_dir in r["doors"]:
            doors_blob.extend(struct.pack("<8B", dx, dy, dw, dh, room_keys.index(dest), tx, ty, exit_dir))

        spots_blob = bytearray()
        for sx, sy, sw, sh, actor, anim_kind, facing, patrol, sp_label, refs, pace, sh0, eh0 in r["spots"]:
            if actor:
                sbase, pid, frames = cast_meta[actor]
                solid = 1 if not patrol else 0
            else:
                sbase, pid, solid, frames = 0, 0, 0, 0
            plen = min(len(patrol), 6)
            pxs = [patrol[i][0] if i < plen else 0 for i in range(6)]
            pys = [patrol[i][1] if i < plen else 0 for i in range(6)]
            node_ids = [node_keys.index(refs[min(st, len(refs) - 1)]) + 1 for st in range(4)]
            spots_blob.extend(struct.pack("<4B4B4B4B6B6B",
                                          sx, sy, sw, sh,
                                          sbase, anim_kind, pid, facing,
                                          plen, 42, solid, pace,
                                          sh0, eh0, frames, identities.get(actor,0),
                                          *pxs, *pys))
            spots_blob.extend(label(sp_label))
            spots_blob.extend(struct.pack("<4H", *node_ids))

        lanes_blob = bytearray()
        for ly, ldir, lspd, lmask in r.get("lanes", [])[:CW_LANES]:
            lspd = max(1,min(12,round(lspd*t["traffic_percent"]/100)))
            a,b = r["closures"][len(lanes_blob)//8]
            require(0<=a<24 and 0<=b<=24, "Invalid lane closure")
            lanes_blob.extend(struct.pack("<H6B", ly, ldir, lspd, lmask, 1,a,b))

        lamps_blob = bytearray()
        for lx, ly, lr in r.get("lamps", []):
            lamps_blob.extend(struct.pack("<HHB", lx, ly, lr))

        effects, rain_start, rain_end = weather.encode(r)
        if any(g[0] in ("river_poti", "river_parnaiba") for g in r.get("ground", [])):
            effects |= 128
        slip_stage, slip_x, slip_y = r.get("slip", (0, 0, 0))
        rec = (
            pair(r["pt"], r["en"])
            + struct.pack("<HH4BIIIII",
                          r["w"], r["h"], cols, rows, r["indoor"], effects,
                          bg_off, bg_crc, ov_off, len(ov_buf), ov_crc)
            + struct.pack("<4BHH", len(r["overlays"]), slip_stage, rain_start, rain_end, slip_x, slip_y)
            + bytes(floor_bytes)
            + fixed(bytes(doors_blob), CW_DOORS * 8)
            + fixed(bytes(spots_blob), CW_SPOTS * 40)
            + fixed(bytes(ov_headers), CW_OVERLAYS * 16)
            + fixed(bytes(lanes_blob), CW_LANES * 8)
            + fixed(bytes(lamps_blob), CW_LAMPS * 5)
        )
        require(len(rec) == MAP_STRUCT_SIZE, f"Map struct size {len(rec)} != {MAP_STRUCT_SIZE}")
        map_crc = zlib.crc32(rec)
        tail_chunks.append(rec)
        tail_chunks.append(bg_bytes)
        tail_chunks.append(bytes(ov_buf))

        parent_idx = room_keys.index(r["key"])
        if r["indoor"]:
            for _, _, _, _, dest, *_ in r["doors"]:
                if not by_key_r[dest]["indoor"]:
                    parent_idx = room_keys.index(dest)
                    break
        wdel = wind_delay.get(r["key"], 255)
        meta_records.extend(
            struct.pack("<4B", r["indoor"], parent_idx, wdel, 0)
            + pair(r["pt"], r["en"])
            + struct.pack("<II", map_off, map_crc)
        )

    node_records = bytearray(b"\0" * NODE_STRUCT_SIZE)
    for nk in node_keys:
        n = data["nodes"][nk]
        opts = bytearray()
        for pt, en, target in n["options"]:
            require(target and (not target.startswith("+") or re.fullmatch(r"\+[123]:[a-z0-9_]+",target)), nk)
            if target in ("@browse","@bag"):
                action,dest=(7 if target=="@browse" else 8),0
            elif target == "@bus":
                action, dest = 9, 0
            elif target == "@pirate":
                action, dest = 10, 0
            elif target == "@car":
                action, dest = 11, 0
            elif target == "@school":
                action, dest = 12, 0
            elif target == "@concert":
                action, dest = 13, 0
            elif target == "@metro":
                action, dest = 14, 0
            elif target.startswith("@badge"):
                action,dest=19,int(target[6:])
                require(0<=dest<20,nk)
            elif target == "@mk":
                action, dest = 15, 0
            elif target == "@chronicle":
                action, dest = 16, 0
            elif target == "@finale":
                action, dest = 17, 0
            elif target in ("@console0", "@console1", "@console2", "@console3"):
                action, dest = 18, int(target[-1])
            elif target == "@bike":
                if not t["bike_enabled"]:
                    continue
                action, dest = 6, 0
            elif target[0] in "!?":
                action = 4 if target[0] == "?" else 5
                dest = game_keys.index(target[1:])
            elif target[0] == "+":
                action = int(target[1])
                dest = node_keys.index(target[3:]) + 1
            else:
                action = 0
                dest = node_keys.index(target) + 1
            reward=n.get("reward_if") if action==5 else None
            alternate = game_keys.index(reward["game"]) if reward else 0
            switch = flag(reward["flag"]) if reward else 0
            if "on_exit" in n:
                require(action<4 and n["on_exit"] in flags,nk)
                switch=flag(n["on_exit"])
            opts.extend(pair(pt, en) + struct.pack("<4BH", action, switch, alternate, 0, dest))
        condition = n.get("requires")
        if isinstance(condition,list):
            require(condition and len(set(condition))==len(condition) and all(k in flags for k in condition),nk)
            bits = 0x8000 | sum(1 << flags.index(k) for k in condition)
        else:
            bits = flag(condition)
        fallback = node_keys.index(n["otherwise"]) + 1 if condition else 0
        logic = struct.pack("<4BH", bits & 255, flag(n.get("grant")) | (128 if n.get("any_of") else 0), bits >> 8, 0, fallback)
        node_records.extend(label(n["who"]) + pair(n["pt"], n["en"]) + fixed(bytes(opts), 2 * 10) + logic)

    games_blob = b"".join(string(data["games"][gk]) for gk in game_keys)

    insert_img = Image.open(ROOT / "assets" / direction["assets"]["insert"]["file"]).convert("RGBA")
    cut_blob = bytearray()
    for i in range(4):
        fr = crop_grid(insert_img, 2, i).resize((400, 300), Image.Resampling.LANCZOS)
        cut_blob.extend(pixels_rgb565(fr, opaque=True))
    cut_off = tail_offset
    cut_crc = zlib.crc32(cut_blob)
    tail_chunks.append(bytes(cut_blob))
    tail_offset += len(cut_blob)

    hist_path = ROOT / "assets" / "history" / "consoles_pov.png"
    if hist_path.is_file():
        hist_img = Image.open(hist_path).convert("RGB")
        hist_blob = bytearray()
        for i in range(4):
            fr = crop_grid(hist_img, 2, i).resize((400, 300), Image.Resampling.LANCZOS)
            hist_blob.extend(pixels_rgb565(fr, opaque=True))
        hist_off = tail_offset
        hist_crc = zlib.crc32(hist_blob)
        tail_chunks.append(bytes(hist_blob))
        tail_offset += len(hist_blob)
    else:
        hist_off, hist_crc = 0, 0

    spr_off = tail_offset
    spr_crc = zlib.crc32(spr_blob)
    tail_chunks.append(spr_blob)
    tail_offset += len(spr_blob)

    port_off = tail_offset
    port_crc = zlib.crc32(port_blob)
    tail_chunks.append(port_blob)
    tail_offset += len(port_blob)

    play_path = ROOT / "assets" / "history" / "playing_pov.png"
    if play_path.is_file():
        play_img = Image.open(play_path).convert("RGB")
        play_blob = bytearray()
        for i in range(4):
            fr = crop_grid(play_img, 2, i).resize((400, 300), Image.Resampling.LANCZOS)
            play_blob.extend(pixels_rgb565(fr, opaque=True))
        play_off = tail_offset
        play_crc = zlib.crc32(play_blob)
        tail_chunks.append(bytes(play_blob))
        tail_offset += len(play_blob)
    else:
        play_off, play_crc = 0, 0

    holds = direction["insert"]["holds"]
    journal_blob = b"".join(pair(t[0], t[1]) + pair(d[0], d[1]) for t, d in direction["journal"])
    spawn_x, spawn_y, spawn_dir = rooms[0]["spawn"]
    hints = fixed(b"".join((pair(m["pt"],m["en"]) if "pt" in m else bytes(4)) +
                           bytes([flag(m.get("until"))]) for m in milestones.values()),76)
    edition = int(direction["save_edition"], 16) ^ 0xC5050001

    rental=data["rental"]
    games=rental["games"]
    require(len(set(games))==len(games) and 1<=len(games)<=24 and
            1<=rental["capacity"]<=len(games) and 1<=rental["days"]<=30 and
            0<=rental["price"]<=rental["credits"]<=255,"Rental terms")
    require(game_keys[:len(ids.get("games",[]))]==ids.get("games",[]),"Reordered games")
    rental_data=bytes([rental["credits"],rental["capacity"],rental["days"],rental["price"],
                       len(games),room_keys.index("loja"),node_keys.index("rent_desk")+1,0]+
                       [game_keys.index(k) for k in games])
    bus_stops = load_bus_stops()
    bus_blob = bytearray()
    for stop in bus_stops:
        tx, ty, bdir = stop["arrival"]
        bus_blob.extend(struct.pack("<8B", room_keys.index(stop["room"]), tx, ty, bdir,
                                    stop["mins"], stop["line"], 0, 0))
        bus_blob.extend(pair(stop["pt"], stop["en"]))
        bus_blob.extend(pair(stop["desc_pt"], stop["desc_en"]))

    pack = (
        car_blob
        + fixed(bytes(meta_records), CW_ROOMS * ROOM_META_SIZE)
        + fixed(bytes(node_records), CW_NODES * NODE_STRUCT_SIZE)
        + fixed(games_blob, CW_GAMES * 2)
        + struct.pack("<IBBBB", edition, len(rooms), spawn_x, spawn_y, spawn_dir)
        + journal_blob + hints
        + soundtrack(direction["clock"], music)
        + struct.pack("<II4B", cut_off, cut_crc, *holds)
        + fixed(bytes(strings), CW_STRINGS)
        + bytes([t["walk_frames"],t["run_frames"],t["bike_frames"],t["gait_frames"],
                 int(t["bike_enabled"]) | (int(t["shadows"]) << 1),*t["npc_frames"]])
        + casebook + social.profiles(data["nodes"]) + social.brains(node_keys) + bytes([len(flags),t.get("input_buffer",24),5,2]) + fixed(rental_data,32)
        + social.invitations(game_keys,games,node_keys)
        + struct.pack("<4B", len(bus_stops), 0, 0, 0)
        + fixed(bytes(bus_blob), CW_BUS_STOPS * 16)
        + struct.pack("<II", hist_off, hist_crc)
        + struct.pack("<IIHHII", spr_off, spr_crc, len(sprites), len(portraits), port_off, port_crc)
        + struct.pack("<II", play_off, play_crc)
    )
    require(len(pack) == pack_size, f"Pack size mismatch {len(pack)} != {pack_size}")
    header = struct.pack("<4sII", b"CW05", len(pack), zlib.crc32(pack))
    return header + pack + b"".join(tail_chunks)


def main():
    blob = compile_world()
    out = ROOT.parent / "build" / "curator_world.cwp"
    publish(out, blob)
    print(f"{out.relative_to(ROOT.parent)} ({len(blob)} bytes, CW05)")


if __name__ == "__main__":
    main()
