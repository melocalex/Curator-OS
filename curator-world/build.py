"""Compile the Saturday episode for the little-endian R36HD. Requires Pillow."""
from pathlib import Path
from itertools import chain, islice
import json
import struct
import sys
import zlib

from PIL import Image

ROOT = Path(__file__).resolve().parent


def pixels(image):
    out = bytearray()
    rgba = image.convert("RGBA")
    for r, g, b, a in (rgba.get_flattened_data() if hasattr(rgba, "get_flattened_data") else rgba.getdata()):
        value = ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)
        out += struct.pack("<H", max(value, 1) if a >= 128 else 0)
    return out


def grid(name, n):
    image = Image.open(ROOT / "assets" / (name + ".png")).convert("RGBA")
    for y in range(n):
        for x in range(n):
            yield image.crop((x*image.width//n, y*image.height//n,
                              (x+1)*image.width//n, (y+1)*image.height//n))


def actors():
    portraits = []
    hero = islice(grid("protagonist", 4), 12)
    residents = islice(grid("actors", 4), 12, 16)
    for i, cell in enumerate(chain(hero, residents)):
        box = cell.getchannel("A").point(lambda a: 255 if a >= 128 else 0).getbbox()
        if not box:
            raise ValueError(f"Empty sprite {i}")
        sprite = cell.crop(box)
        if i >= 12:
            size = sprite.width if i == 15 else round(sprite.height * .6)
            cx = sprite.width//2
            top = (sprite.height-size)//2 if i == 15 else 0
            bust = sprite.crop((cx-size//2, top, cx-size//2+size, top+size))
            portraits.append(pixels(bust.resize((48, 48), Image.Resampling.LANCZOS)))
        sprite.thumbnail((64, 80 if i in (13, 14) else 74), Image.Resampling.LANCZOS)
        tile = Image.new("RGBA", (64, 80))
        # Keep the torso stable when the extended shoe widens the side-view frame.
        offset = 1 if i == 11 else 0
        tile.paste(sprite, ((64-sprite.width)//2 + offset, 80-sprite.height))
        yield pixels(tile)
    yield from portraits


def fixed(data, size):
    if len(data) > size:
        raise ValueError(f"World table overflow ({len(data)} > {size})")
    return data.ljust(size, b"\0")


def walkable(m):
    left, top, right, bottom = m["floor"]
    floor = {(x, y) for y in range(top, bottom+1) for x in range(left, right+1)}
    for a, b, c, d in m["solid"]:
        floor -= {(x, y) for x in range(a, c+1) for y in range(b, d+1)}
    objects = [(x, y) for x, y, *_ in m["doors"] + m["spots"]]
    floor.difference_update(objects)
    seen, edge = set(), [min(floor)]
    while edge:
        x, y = edge.pop()
        if (x, y) in seen:
            continue
        seen.add((x, y))
        edge.extend(p for p in ((x-1,y), (x+1,y), (x,y-1), (x,y+1)) if p in floor)
    if seen != floor or len(set(objects)) != len(objects):
        raise ValueError(f"Disconnected floor or duplicate spot in {m['pt']}")
    for a, b in objects:
        if not any(abs(a-x)+abs(b-y) == 1 for x, y in seen):
            raise ValueError(f"Unreachable interaction at {a},{b} in {m['pt']}")
    return floor


def compile_world(data):
    maps, nodes, games = (data[k] for k in ("maps", "nodes", "games"))
    names = ["vila", "lia", "loja", "casa", "banca"]
    if set(maps) != set(names) or len(games) > 4:
        raise ValueError("Check room or game count")
    strings = bytearray(b"\0")

    def string(s):
        offset = len(strings)
        strings.extend(s.encode("utf8") + b"\0")
        return struct.pack("<H", offset)

    def pair(pt, en):
        return string(pt) + string(en)

    def label(s):
        return pair(*(s.split(" / ") if " / " in s else (s, s)))

    def node(key):
        return list(nodes).index(key)+1

    script = bytearray(24)  # 0 = walking
    for n in nodes.values():
        choices = bytearray()
        for pt, en, target in n["options"]:
            # Action 0 continues, 1..3 change the slip, 4 shows details, 5 launches.
            if target[0] in "!?":
                action = 4 if target[0] == "?" else 5
                dest = list(games).index(target[1:])
            elif target.startswith(("+1:", "+2:", "+3:")):
                action, dest = int(target[1]), node(target[3:])
            else:
                action, dest = 0, node(target)
            choices += pair(pt, en) + bytes([action, dest])
        script += label(n["who"]) + pair(n["pt"], n["en"]) + fixed(choices, 12) + bytes(4)

    floors = {name: walkable(m) for name, m in maps.items()}
    if (12, 12) not in floors["vila"]:
        raise ValueError("Blocked spawn")
    rooms, art = bytearray(), bytearray()
    for i, bg in enumerate([*grid("plaza", 1), *grid("interiors", 2)]):
        m = maps[names[i]]
        width, height = (320, 240) if i else (400, 300)
        image = pixels(bg.resize((width, height), Image.Resampling.LANCZOS))
        rooms += pair(m["pt"], m["en"]) + struct.pack("<I", zlib.crc32(image))
        art += image
        floor = bytearray(25*18)
        for x, y in floors[names[i]]:
            if not (0 <= x < width//16 and 0 <= y < height//16):
                raise ValueError("Floor outside map")
            floor[y*25+x] = 1
        doors, spots = bytearray(), bytearray()
        for x, y, dest, a, b in m["doors"]:
            if (a,b) not in floors[dest]:
                raise ValueError(f"Blocked entry to {dest}")
            doors += bytes([x, y, names.index(dest), a, b])
        for x, y, sprite, name, *ids in m["spots"]:
            if len(ids) not in (1, 4) or not 0 <= sprite < 16:
                raise ValueError(name)
            spots += bytes([x,y,sprite]) + label(name) + bytes(map(node, ids*4 if len(ids)==1 else ids))
        rooms += floor + fixed(doors, 20) + fixed(spots, 66)

    games_table = fixed(b"".join(string(v) for v in games.values()), 8)
    meta = (b"".join(actors()) + rooms + fixed(script, 64*24) +
            games_table + fixed(strings, 16384))
    return struct.pack("<4sII", b"CW01", len(meta), zlib.crc32(meta)) + meta + art


if __name__ == "__main__":
    output = Path(sys.argv[1] if len(sys.argv) > 1 else "build/curator_world.cwp")
    pack = compile_world(json.loads((ROOT / "sabado.json").read_text(encoding="utf8")))
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_bytes(pack)
    print(f"{output} ({len(pack)} bytes)")
