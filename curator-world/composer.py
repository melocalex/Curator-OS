"""Offline tile, collision and depth compiler. Coordinates refer to the foot tile."""
import json
from functools import lru_cache
from multiprocessing import get_context
from pathlib import Path

from PIL import Image, ImageDraw

import street
import windows

ROOT = Path(__file__).resolve().parent
WORLD = ROOT / "world"
T = 32


def load(path):
    def unique(entries):
        check(len(dict(entries)) == len(entries), f"Duplicate field in {path}")
        return dict(entries)
    from fields import validate
    return validate(WORLD / path, json.loads((WORLD / path).read_text(encoding="utf8"), object_pairs_hook=unique))


def check(ok, message):
    if not ok:
        raise ValueError(message)


@lru_cache(maxsize=16)
def sheet(name):
    path = (ROOT / "assets" / name).resolve()
    check(path.is_relative_to(ROOT / "assets"), name)
    return Image.open(path).convert("RGBA")


def cell(im, cols, rows, i):
    check(0 <= i < cols * rows, "Invalid sheet index")
    x, y = i % cols, i // cols
    return im.crop((im.width*x//cols, im.height*y//rows,
                    im.width*(x+1)//cols, im.height*(y+1)//rows))


def cut(spec):
    im = sheet(spec["sheet"])
    if spec.get("rect"):
        x, y, w, h = spec["rect"]
        check(0 <= x < x+w <= im.width and 0 <= y < y+h <= im.height, spec)
        im = im.crop((x, y, x+w, y+h))
    elif "cell" in spec:
        im = cell(im, *spec["cell"])
    mask = im.getchannel("A").point(lambda a: 255 if a >= 128 else 0)
    check(mask.getbbox() and mask.getextrema()[0] == 0, f"Missing alpha {spec}")
    return im.crop(mask.getbbox()).resize(spec["size"], Image.Resampling.LANCZOS)


def streets(layers, doors, key):
    # A street that leads north keeps going between the houses, up to the edge of the map.
    layers = [[name, x, 0, w, y+h] if name == "road" and 3 <= w <= h+3 and 0 < y < 12 and
              any(dh == 1 and dy <= y+1 and dx < x+w and x < dx+dw for dx, dy, dw, dh, *_ in doors)
              else [name, x, y, w, h] for name, x, y, w, h in layers]
    # Under a bridge the river simply goes on.
    water = next((layer[0] for layer in layers if layer[0].startswith("river_")), None)
    if key.startswith("ponte_") and water:
        top = next((layer[4] for layer in layers if layer[0] == "sky"), 0)
        layers = [[name, x, 0, w, y+h] if name == water and y == top else [name, x, y, w, h]
                  for name, x, y, w, h in layers if name != "sky"]
    # A crosswalk only makes sense on a road.
    roads = [layer[1:] for layer in layers if layer[0] == "road"]
    layers = [layer for layer in layers if layer[0] != "cross" or
              any(layer[1] < x+w and x < layer[1]+layer[3] and layer[2] < y+h and y < layer[2]+layer[4] for x, y, w, h in roads)]
    return layers


def marks(layers, floor):
    """What the ground means for whoever walks on it: 0 blocked, 1 free, 2 road, 3 crosswalk."""
    for name, x, y, w, h in layers:
        for j in range(y, y+h):
            if name.startswith("river_") or name in ("bridge_rail", "garden"):
                floor[j][x:x+w] = [0]*w
            elif name in ("deck", "beco"):  # A pier goes out over the water, an alley in between the houses.
                floor[j][x:x+w] = [1]*w
            elif name in ("road", "cross"):
                floor[j][x:x+w] = [cell and (2 if name == "road" else 3) for cell in floor[j][x:x+w]]


def tiles(bg, layers):
    materials = load("tiles.json")
    art = {}
    used = {layer[0] for layer in layers} | {'curb', 'concrete', 'grass'}
    for name, spec in materials.items():
        if name not in used:
            continue
        src = sheet(spec["sheet"])
        art[name] = cell(src, *spec["cell"]) if "cell" in spec else src
    roads = set()
    sky_cells = set()
    cross_rects = [(x*T, y*T, (x+w)*T, (y+h)*T) for name, x, y, w, h in layers if name == "cross"]
    h_roads = []
    v_roads = []
    for name, x, y, w, h in layers:
        check(0 <= x < x+w <= bg.width//T and 0 <= y < y+h <= bg.height//T, name)
        box = (x*T, y*T, (x+w)*T, (y+h)*T)
        if name in ("river_poti", "river_parnaiba"):
            # Procedural 16-bit SNES river water with sunlit wave ripples & stone embankment rim!
            wd = ImageDraw.Draw(bg)
            is_poti = (name == "river_poti")
            base = (38, 122, 146) if is_poti else (84, 118, 112)
            deep = (28, 96, 122) if is_poti else (66, 98, 94)
            hi   = (124, 206, 224) if is_poti else (168, 198, 184)
            foam = (204, 238, 244) if is_poti else (222, 232, 218)
            x0, y0, x1, y1 = box
            for py in range(y0, y1):
                t = (py - y0) / max(1, (y1 - y0))
                r = int(base[0] * (1 - 0.28 * t) + deep[0] * 0.28 * t)
                g = int(base[1] * (1 - 0.28 * t) + deep[1] * 0.28 * t)
                b = int(base[2] * (1 - 0.28 * t) + deep[2] * 0.28 * t)
                wd.line((x0, py, x1 - 1, py), fill=(r, g, b))
            # Layered horizontal wave glints
            for row_i, py in enumerate(range(y0 + 10, y1 - 6, 14)):
                shift = (row_i * 29) % 48
                for px in range(x0 + 6 + shift, x1 - 18, 52):
                    wd.rectangle((px, py, px + 18, py + 2), fill=hi)
                    if (px + row_i) % 3 == 0:
                        wd.rectangle((px + 4, py - 1, px + 12, py), fill=foam)
            # Crisp stone riverbank edge along top of south rivers or bottom of north rivers
            if y > 0:
                wd.rectangle((x0, y0, x1 - 1, y0 + 5), fill=(154, 146, 134))
                wd.rectangle((x0, y0 + 5, x1 - 1, y0 + 8), fill=(92, 86, 82))
            if y + h < bg.height // T:
                wd.rectangle((x0, y1 - 6, x1 - 1, y1 - 1), fill=(154, 146, 134))
                wd.rectangle((x0, y1 - 9, x1 - 1, y1 - 6), fill=(92, 86, 82))
            # Soft wavy confluence swirl when Rio Poti touches Rio Parnaíba along x0!
            if is_poti and x > 0 and any(ln == "river_parnaiba" and lx + lw == x and ly == y for ln, lx, ly, lw, lh in layers):
                import math
                for py in range(y0 + 8, y1):
                    swirl = int(14 * math.sin((py - y0) * 0.085))
                    for dx in range(-18, 18):
                        px = x0 + dx + swirl
                        if 0 <= px < bg.width:
                            mix = (dx + 18) / 36.0
                            r = int(84 * (1 - mix) + 38 * mix)
                            g = int(118 * (1 - mix) + 122 * mix)
                            b = int(112 * (1 - mix) + 146 * mix)
                            bg.putpixel((px, py), (r, g, b))
                    if (py - y0) % 16 == 0:
                        fx = x0 + swirl
                        wd.rectangle((fx - 6, py, fx + 8, py + 1), fill=(214, 236, 234))
            continue
        if name == "bridge_rail":
            wd = ImageDraw.Draw(bg)
            x0, y0, x1, y1 = box
            wd.rectangle((x0, y0 + 4, x1 - 1, y1 - 4), fill=(186, 178, 166), outline=(74, 68, 72))
            wd.rectangle((x0, y0 + 6, x1 - 1, y0 + 10), fill=(224, 218, 206))
            for px in range(x0 + 8, x1 - 8, 32):
                wd.rectangle((px, y0 + 2, px + 8, y1 - 2), fill=(166, 158, 146), outline=(74, 68, 72))
            continue
        if name == "sky":
            sky_cells.update((i, j) for j in range(y, y+h) for i in range(x, x+w))
        if name == "cross":
            if w>h:
                for col in range(x*T+6,(x+w)*T-4,16):
                    bg.paste("#ece6d8", (col,y*T+6,col+8,(y+h)*T-6))
            else:
                for row in range(y*T+8, (y+h)*T-6, 16):
                    bg.paste("#ece6d8", (x*T+4,row,(x+w)*T-4,row+8))
            continue
        if name == "garden":
            # Chamfered concrete rim built from the same stone as the sidewalks.
            for inset, material in [(0,"concrete"), (6,"grass")]:
                piece = art[material].resize((w*T-2*inset,h*T-2*inset))
                for row in range(piece.height):
                    d = max(0, 12-min(row, piece.height-1-row))
                    bg.paste(piece.crop((d,row,piece.width-d,row+1)),(x*T+inset+d,y*T+inset+row))
            continue
        if name == "road":
            roads.update((i,j) for j in range(y,y+h) for i in range(x,x+w))
            if w > h:
                h_roads.append((x, y, w, h))
            elif w >= 3 and h >= 3:
                v_roads.append((x, y, w, h))
        if materials[name]["mode"] == "stretch":
            if name == "sky":  # Backyards; the houses are placed upright later.
                lawn = art["grass"].resize((128, 128))
                for j in range(y*T, (y+h)*T, 128):
                    for i in range(x*T, (x+w)*T, 128):
                        bg.paste(lawn.crop((0, 0, 128, min(128, (y+h)*T-j))), (i, j))
            else:
                bg.paste(art[name].resize((w*T,h*T)),box)
            continue
        period = materials[name]["period"]
        pattern = art[name].resize((period,period))
        for j in range(0,h*T,period):
            for i in range(0,w*T,period):
                bg.paste(pattern.crop((0,0,min(period,w*T-i),min(period,h*T-j))), (x*T+i,y*T+j))
    # Draw crisp road markings AFTER roads, cleanly skipping crosswalks and cross-street intersections!
    v_rects = [(vx*T, vy*T, (vx+vw)*T, (vy+vh)*T) for vx, vy, vw, vh in v_roads]
    for x, y, w, h in h_roads:
        cy = y*T + h*T//2
        # Subtle white lane-edge guide lines inside top/bottom curbs
        for ey in (y*T + 14, (y+h)*T - 16):
            for i in range(x*T, (x+w)*T, 16):
                if any(cx0 - 6 < i + 8 < cx1 + 6 and cy0 <= ey <= cy1 for cx0, cy0, cx1, cy1 in cross_rects):
                    continue
                if any(vx0 - 4 < i + 8 < vx1 + 4 and (abs(ey - vy0) < 28 or abs(ey - vy1) < 28) for vx0, vy0, vx1, vy1 in v_rects):
                    continue
                bg.paste("#b9b4a8", (i, ey, min((x+w)*T, i + 16), ey + 2))
        # Dashed center line skipping crosswalks
        for i in range(x*T + 12, (x+w)*T - 44, 96):
            if any(cx0 - 20 < i + 44 and i < cx1 + 20 and cy0 <= cy <= cy1 for cx0, cy0, cx1, cy1 in cross_rects):
                continue
            bg.paste("#e5dfd0", (i, cy - 2, i + 42, cy + 2))
    # Vertical cross-street center dashes (going North/South between blocks!)
    for x, y, w, h in v_roads:
        cx = x*T + w*T//2
        for j in range(y*T + 10, (y+h)*T - 26, 64):
            if any(cx0 <= cx <= cx1 and cy0 - 14 < j + 28 and j < cy1 + 14 for cx0, cy0, cx1, cy1 in cross_rects):
                continue
            bg.paste("#e5dfd0", (cx - 2, j, cx + 2, min((y+h)*T - 8, j + 28)))
    # Continuous concrete curbs — omit top curb where a North cross-street opens toward the sky/horizon,
    # and omit bottom curb where a South cross-street opens off the bottom edge!
    curb = art["curb"].resize((64,64)).crop((0,33,32,46))
    lip = ImageDraw.Draw(bg)
    max_row = bg.height // T - 1
    for x,y in roads:
        for rotation,(dx,dy) in enumerate(((0,-1),(-1,0),(0,1),(1,0))):
            if dy == -1 and (y == 0 or (x, y - 1) in sky_cells):
                continue
            if dy == 1 and y == max_row:
                continue
            if dx and not 0 <= x+dx < bg.width//T:
                continue
            if (x+dx,y+dy) not in roads:
                if dy == 1:  # This curb faces away from the viewer: only its top edge shows.
                    lip.rectangle((x*T, (y+1)*T-4, x*T+T-1, (y+1)*T-2), fill=(206, 194, 178))
                    lip.line((x*T, (y+1)*T-5, x*T+T-1, (y+1)*T-5), fill=(58, 52, 60))
                    lip.line((x*T, (y+1)*T-1, x*T+T-1, (y+1)*T-1), fill=(150, 136, 124))
                    continue
                if dy == -1:  # The curb on the far side shows its face, and shades the gutter.
                    bg.paste(curb.resize((32, 15)), (x*T, y*T))
                    lip.rectangle((x*T, y*T+15, x*T+T-1, y*T+18), fill=(44, 40, 50))
                    continue
                strip = curb.rotate(rotation*90,expand=True)
                if dx == 0:
                    bg.paste(strip, (x*T, y*T if dy < 0 else (y+1)*T - strip.height))
                else:
                    bg.paste(strip, (x*T if dx < 0 else (x+1)*T - strip.width, y*T))
    # Re-stamp crosswalk bars crisply between top and bottom curbs
    for name, x, y, w, h in layers:
        if name != "cross":
            continue
        if w > h:
            for col in range(x*T+6,(x+w)*T-4,16):
                bg.paste("#ece6d8", (col,y*T+10,col+8,(y+h)*T-10))
        else:
            for row in range(y*T+14, (y+h)*T-12, 16):
                bg.paste("#ece6d8", (x*T+4,row,(x+w)*T-4,row+8))


def keep_right(room, layers):
    """Put every lane in the middle of its half of the asphalt, driving on the right, or on the left in Japan. A lane is where the car's middle rolls."""
    for lane in room["lanes"]:
        _, y, h = next(((name, y, h) for name, x, y, w, h in layers if name == "road" and w > h and y*T < lane[0] <= (y+h)*T), (None,)*3)
        check(h, f"{room['key']}: the lane at {lane[0]} is not on a road")
        lane[0] = y*T+h*T*(1 if lane[1] != street.land(room).get("left", False) else 3)//4


def breeze(overlays):
    """How each plant takes the wind: half the height of its bare trunk, plus 128 if it sheds petals."""
    blossom = {street.art(name).tobytes() for name in ("ipe_rosa", "ipe_amarelo", "ipe_roxo", "ipe_branco", "flamboyant", "sakura")}
    for ov in overlays:
        if ov["sway"]:
            im = ov["image"]
            solid = im.getchannel("A").point(lambda a: 255 if a >= 128 else 0)
            rows = [solid.crop((0, y, im.width, y+1)).histogram()[255] for y in range(im.height)]
            crown = max(y for y in range(im.height) if rows[y] >= max(rows)*.45)
            ov["sway"] = max(1, min(127, (im.height-crown)//2)) + 128*(im.tobytes() in blossom)


def flat(room, props, art, layers):
    """Rooms, and streets that are one painted picture, are seen from the front."""
    bg = Image.new("RGB", (room["w"], room["h"]))
    tiles(bg, layers)
    shadows = load("tuning.json")["shadows"]
    shadow_layer = Image.new("RGBA", bg.size, (0, 0, 0, 0))
    shadow_draw = ImageDraw.Draw(shadow_layer, "RGBA")
    scenery, lamps, overlays = [], [], []
    for obj in sorted(room["objects"], key=lambda o:o["y"]):
        name,x,y = obj["prop_id"],obj["x"],obj["y"]
        spec = props[name]
        pw, ph = spec["size"]
        foot = (y+1)*T
        u,v = x*T-spec["anchor_x"], foot-spec["anchor_y"]
        if "lamp_light" in spec:
            dx,dy,radius = spec["lamp_light"]
            lamps.append([x*T+dx,foot+dy,radius])
        base_y = foot + spec["y_sort_offset"]
        # Bake only scenery entirely north of the playable area.
        if y < room["bounds"][1] or spec.get("ground_decal"):
            scenery.append((art[name], (u, v)))
            continue
        # Soft translucent ground contact shadow sized to the prop's actual base footprint
        im = art[name]
        base = im.crop((0, max(0, im.height - max(8, im.height // 8)), im.width, im.height))
        fbox = base.getchannel("A").point(lambda a: 255 if a >= 128 else 0).getbbox()
        if fbox:
            sx0, sx1 = u + fbox[0] - 2, u + fbox[2] + 2
        else:
            sx0, sx1 = u + max(4, pw // 10), u + pw - max(4, pw // 10)
        sh = max(4, min(9, (sx1 - sx0) // 10 + 3))
        if shadows and sx1 > sx0 + 4 and base_y < room["h"]:
            shadow_draw.ellipse((max(0, sx0), base_y - sh, min(bg.width - 1, sx1), min(bg.height - 1, base_y + 2)), fill=(26, 18, 34, 62))
        overlays.append(dict(image=im,x=u,y=v,w=im.width,h=im.height,sort_y=base_y,
                             sway=spec.get("sway",0),always_over=0))
    bg = Image.alpha_composite(bg.convert("RGBA"), shadow_layer)
    for im, at in scenery:
        bg.paste(im, at, im)
    return bg.convert("RGB"), overlays, lamps


def lean(im):
    """Let the foot of an old front view run down the street: one pixel for every eight."""
    out = Image.new("RGBA", (im.width, im.height+(im.width-1)//street.S))
    for x in range(im.width):
        out.paste(im.crop((x, 0, x+1, im.height)), (x, x//street.S))
    return out


def plan(room):
    """The floor of a painted room and what can be looked at, both read off its picture. None: the room is walked inside its bounds."""
    book, name = load("pisos.json"), room["ground"][0][0]
    found = book.get(room["key"]) or book.get(name) or {"rows": [""]}
    return found if [len(found["rows"]), len(found["rows"][0])] == [room["h"]//T, room["w"]//T] else None


def sights():
    """Dialogue of what the painted rooms and the landmarks of the countries show. A floor under no room of the game takes no place in the pack."""
    import country
    index = load("index.json")
    used = {name for key in index for name in (key, *(g[0] for g in load(f"rooms/{key}.json")["ground"][:1]))}
    out = {f"ver_{name[6:]}_{i}": dict(who=label, pt=pt, en=en, options=[])
           for name, spec in load("pisos.json").items() if name in used for i, (*_, label, pt, en) in enumerate(spec["things"])}
    for path in sorted((ROOT/"world/terra").glob("textos_*.json")):
        name, told = path.stem[7:], json.loads(path.read_text())
        if any(key.startswith(f"terra_{country.region(name)}_") for key in index):
            for mark in country.country(name).plan["marks"]:
                text = told[f"{mark[3]} {mark[4]} {mark[5]}"]
                out[country.landmark(name, mark)] = dict(who=text["label"], pt=text["pt"], en=text["en"], options=[])
    return out


SIDES = "SNEW"  # Order of cw_dx in ui_world.h.
STEP = {"S": (0, 1), "N": (0, -1), "E": (1, 0), "W": (-1, 0)}


def seam(rooms, key, side):
    """The steps over a joined side: the tile, then the one it leads to in the next section. Both can be walked on."""
    a, b = rooms[key], rooms[rooms[key]["near"][side]]
    (dx, dy), cols, rows = STEP[side], a["w"]//T, a["h"]//T
    edge = [((cols-1)*(dx > 0), y) for y in range(rows)] if dx else [(x, (rows-1)*(dy > 0)) for x in range(cols)]
    return [(x, y, (x+dx) % cols, (y+dy) % rows) for x, y in edge if a["floor"][y][x] and b["floor"][(y+dy) % rows][(x+dx) % cols]]


def reached(room):
    """Every tile a visitor can stand on, coming in by the doors."""
    floor, inside = room["floor"], lambda x, y: 0 <= x < room["w"]//T and 0 <= y < room["h"]//T
    todo = [(x+i, y+j) for x, y, w, h, *_ in room["doors"] for i in range(w) for j in range(h)]
    seen = set(todo)
    for x, y in todo:
        for u, v in ((x+1, y), (x-1, y), (x, y+1), (x, y-1)):
            if (u, v) not in seen and inside(u, v) and floor[v][u]:
                seen.add((u, v))
                todo.append((u, v))
    return {(x, y) for x, y in seen if floor[y][x]}


def compose(room, props, art, old, indoors):
    key = room["key"]
    check(all(lane["direction"] in ("left","right") for lane in room.get("lanes",[])),key)
    room["spots"] = [
        [sp["x"],sp["y"],sp.get("w",1),sp.get("h",1),sp.get("actor",""),
         ["idle","sweep","walk","wave","commute"].index(sp.get("motion","idle")),
         sp.get("facing",0),sp.get("route",[]),sp["label"],sp["nodes"],
         sp.get("pace",0),*sp.get("hours",[0,24])]
        for sp in room.get("spots",[])
    ]
    room["doors"] = [[*door["area"],door["to"],*door["arrival"]] for door in room.get("doors",[])]
    check(not any(lane["direction"] == "left" and lane.get("cars",15) & 24 for lane in room.get("lanes",[])), f"{key}: buses, trucks and ambulances drive east")
    room["closures"] = [lane.get("closed",[0,0]) for lane in room.get("lanes",[])]
    room["lanes"] = [[lane["y"],int(lane["direction"]=="left"),lane["speed"],lane.get("cars",15)]
                     for lane in room.get("lanes",[])]
    w,h = room["w"],room["h"]
    check(w%T == h%T == 0 and 640 <= w <= 1280 and 480 <= h <= 960, key)
    x0,y0,cols,rows = room["bounds"]
    # Streets are seen from a high corner. A street that is one painted picture already has its own view.
    leaning = not room["indoor"] and not any(layer[0].startswith("floor_") for layer in room["ground"])
    layers = streets(room["ground"], room["doors"], key) if leaning else room["ground"]
    if "terra" in room:   # a section of open country, painted from the plan of its land
        import country
        return dict(room, cabinets=[], **country.room(*room["terra"]))
    drawn = plan(room)
    floor = ([[int(c == ".") for c in row] for row in drawn["rows"]] if drawn else
             [[int(x0<=x<x0+cols and y0<=y<y0+rows) for x in range(w//T)] for y in range(h//T)])
    marks(layers, floor)
    entries = [door for door in room["doors"] if door[3] == 1 and door[4] in indoors]
    for obj in sorted(room["objects"], key=lambda o:o["y"]):
        spec = props[obj["prop_id"]]
        x,y = obj["x"],obj["y"]
        pw, ph = spec["size"]
        u,v = x*T-spec["anchor_x"], (y+1)*T-spec["anchor_y"]
        check(0 <= u <= w-pw and 0 <= v <= h-ph, (key,obj))
        for dx,dy,rw,rh in spec["solid_rects"]:
            check(0<=x+dx<x+dx+rw<=w//T and 0<=y+dy<y+dy+rh<=h//T,(key,obj))
            for j in range(y+dy,y+dy+rh):
                floor[j][x+dx:x+dx+rw] = [0]*rw
        if "link" in obj:
            dx,dy,dw,dh = spec["door_trigger"]
            room["doors"].append([x+dx,y+dy,dw,dh,*obj["link"]])
    if leaning:
        used = {(d[0]+i, d[1]) for d in room["doors"] for i in range(d[2])}
        near = room.get("near", {})
        seams = {(x, y) for x in range(w//T) for y in range(h//T) if "W" in near and x == 0 or "E" in near and x == w//T-1 or "N" in near and y == 0 or "S" in near and y == h//T-1}
        for dx,dy,dw,home in street.homes(room, floor):  # On a joined side the house stays shut.
            if home in indoors and not (used | seams) & {(dx+i, dy) for i in range(dw)}:
                room["doors"].append([dx,dy,dw,1,home,*indoors[home]])
        keep_right(room, layers)
        bg, overlays, lamps, painted = street.compose(dict(room, ground=layers, doors=entries, mats=True), props, old)
    else:
        room["lanes"] = []  # Cars are drawn for the tilted camera and seem to skid on a flat street.
        (bg, overlays, lamps), painted = flat(room, props, art, layers), []
    breeze(overlays)
    for x,y,dw,dh,*_ in room["doors"]:
        check(0<=x<x+dw<=w//T and 0<=y<y+dh<=h//T,key)
        for j in range(y,y+dh):
            floor[j][x:x+dw] = [0]*dw
    for obj in room["objects"]:
        spec = props[obj["prop_id"]]
        if "interaction" in obj:
            dx,dy,rw,rh = spec["solid_rects"][0]
            room["spots"].append([obj["x"]+dx,obj["y"]+dy,rw,rh,"",0,0,[],
                                  obj["interaction"]["label"],obj["interaction"]["nodes"],0,0,24])
    room.update(bg=bg,floor=floor,overlays=overlays,lamps=lamps)
    stands, games = (drawn or {}).get("cabinets", []), room.get("arcade", [])
    check(len(games) <= len(stands), f"{key}: more games than cabinets")
    room["cabinets"] = [[x, y, game] for (x, y), game in zip(stands, games)]
    if drawn and drawn["things"]:
        # Furniture put in front of a painted thing hides it.
        steps, name = reached(room), layers[0][0][6:]
        taken = {(o["x"]+a+i, o["y"]+b+j) for o in room["objects"] for a, b, c, d in props[o["prop_id"]]["solid_rects"] for i in range(c) for j in range(d)}
        taken |= {(s[0]+i, s[1]+j) for s in room["spots"] for i in range(s[2]) for j in range(s[3])}
        taken |= {(a, b) for x, y, _ in room["cabinets"] for a in range(w//T) for b in range(h//T) if (a*T+16-x)**2+(b*T+16-y)**2 < 1600}
        for n, (x, y, tw, th, label, *_) in enumerate(drawn["things"]):
            tiles_ = {(x+i, y+j) for i in range(tw) for j in range(th)}
            if not tiles_ & taken and any((a+u, b+v) in steps for a, b in tiles_ for u, v in ((1, 0), (-1, 0), (0, 1), (0, -1))):
                room["spots"].append([x,y,tw,th,"",0,0,[],label,[f"ver_{name}_{n}"],0,0,24])
    painted += street.settle(room)
    room["panes"], room["glare"] = windows.lights(room, painted)
    return room


def residents():
    for path in sorted((WORLD/"residents").glob("*.json")):
        from missions import identifier
        yield identifier(path.stem), load("residents/"+path.name)


def room_id(key):
    # Keep the published numeric slot and original filename stable forever.
    aliases=load("aliases.json")
    return next((old for old,new in aliases.items() if new==key),key)


def named_rooms():
    """Expose the current public names and resolve both directions in the editor."""
    names=load("aliases.json")
    def public(key):return names.get(key,key)
    rooms=[load(f"rooms/{key}.json") for key in load("index.json")]
    for room in rooms:
        room["key"]=public(room["key"])
        for door in room.get("doors",[]):door["to"]=public(door["to"])
        for obj in room["objects"]:
            if "link" in obj:obj["link"][0]=public(obj["link"][0])
    return rooms


work = []


def composed(i):
    return compose(*work[i])


def compose_all_rooms(only=None):
    sheet.cache_clear()
    street.ROOT = ROOT  # A review compiles a staged copy, pictures included.
    for cached in (street.book, street.art, street.paving, street.record, street.looks, street.props, windows.book, windows.panes):
        cached.cache_clear()
    props = load("assets.json")
    art = {name:cut(spec) for name,spec in props.items()}
    rooms = [load(f"rooms/{key}.json") for key in load("index.json")]
    check([r["key"] for r in rooms] == list(dict.fromkeys(load("index.json"))), "Room index mismatch")
    by_key = {room["key"]:room for room in rooms}
    aliases=load("aliases.json")
    from missions import identifier
    check(aliases.keys()<=by_key.keys() and not set(aliases.values())&by_key.keys()
          and len(set(aliases.values()))==len(aliases),"Invalid room aliases")
    for name in aliases.values():identifier(name)
    for room in rooms:
        for door in room.get("doors",[]):door["to"]=room_id(door["to"])
        if "near" in room:room["near"]={side:room_id(to) for side,to in room["near"].items()}
        for obj in room["objects"]:
            if "link" in obj:obj["link"][0]=room_id(obj["link"][0])

    for name, person in residents():
        person["room"]=room_id(person["room"])
        check(person["room"] in by_key and person.get("actor"), f"{name}: unknown room or empty actor")
        spot = {k:person[k] for k in ("actor","label","x","y","hours","motion","route","pace","facing") if k in person}
        check(set(person) <= set(spot) | {"pt","en","room","game","profile"}, f"{name}: unsupported NPC fields")
        by_key[person["room"]]["spots"].append(dict(spot,nodes=["npc_"+name]))
    old = {name:lean(im) if im.width >= 64 and not props[name].get("sway") else im for name,im in art.items()}
    # Where a visitor stands on coming in, for the homes and small shops that many doors share.
    indoors = {r["key"]: [r["doors"][0]["area"][0], r["doors"][0]["area"][1]-1, 1] if r.get("shared") else None for r in rooms if r["indoor"]}
    global work
    work = [(room,props,art,old,indoors) for room in rooms if not only or room["key"] in only]
    with get_context("fork").Pool(4) as pool:
        out = pool.map(composed, range(len(work)), 1)
    from crowds import apply
    apply(out)
    return out
