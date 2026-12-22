"""Offline tile, collision and depth compiler. Coordinates refer to the foot tile."""
import json
from functools import lru_cache
from pathlib import Path

from PIL import Image, ImageDraw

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


def tiles(bg, layers, floor):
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
            for j in range(y, y+h):
                floor[j][x:x+w] = [0]*w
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
            for j in range(y, y+h):
                floor[j][x:x+w] = [0]*w
            wd = ImageDraw.Draw(bg)
            x0, y0, x1, y1 = box
            wd.rectangle((x0, y0 + 4, x1 - 1, y1 - 4), fill=(186, 178, 166), outline=(74, 68, 72))
            wd.rectangle((x0, y0 + 6, x1 - 1, y0 + 10), fill=(224, 218, 206))
            for px in range(x0 + 8, x1 - 8, 32):
                wd.rectangle((px, y0 + 2, px + 8, y1 - 2), fill=(166, 158, 146), outline=(74, 68, 72))
            continue
        if name == "sky":
            sky_cells.update((i, j) for j in range(y, y+h) for i in range(x, x+w))
        if name in ("road","cross"):
            for j in range(y,y+h):
                for i in range(x,x+w):
                    if floor[j][i]:
                        floor[j][i] = 2 if name == "road" else 3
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
            for j in range(y, y+h):
                floor[j][x:x+w] = [0]*w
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
    max_row = bg.height // T - 1
    for x,y in roads:
        for rotation,(dx,dy) in enumerate(((0,-1),(-1,0),(0,1),(1,0))):
            if dy == -1 and (y == 0 or (x, y - 1) in sky_cells):
                continue
            if dy == 1 and y == max_row:
                continue
            if (x+dx,y+dy) not in roads:
                strip = curb.rotate(rotation*90,expand=True)
                if dx == 0:
                    bg.paste(strip, (x*T, y*T if dy < 0 else (y+1)*T - strip.height))
                else:
                    bg.paste(strip, (x*T if dx < 0 else (x+1)*T - strip.width, y*T))
    # Subtle 3D-perspective horizon fade at North cross-streets opening toward the avenue behind
    haze = Image.new("RGBA", bg.size, (0, 0, 0, 0))
    hd = ImageDraw.Draw(haze, "RGBA")
    for x, y, w, h in v_roads:
        if any((x + i, y - 1) in sky_cells for i in range(w)):
            rx0, rx1, ry0 = x*T, (x+w)*T, y*T
            for dy_px in range(32):
                a = int(128 * (1.0 - dy_px / 32.0))
                hd.line((rx0, ry0 + dy_px, rx1 - 1, ry0 + dy_px), fill=(176, 202, 228, a))
    bg.paste(Image.alpha_composite(bg.convert("RGBA"), haze).convert("RGB"))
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


def compose(room, props, art):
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
    room["closures"] = [lane.get("closed",[0,0]) for lane in room.get("lanes",[])]
    room["lanes"] = [[lane["y"],int(lane["direction"]=="left"),lane["speed"],lane.get("cars",15)]
                     for lane in room.get("lanes",[])]
    w,h = room["w"],room["h"]
    check(w%T == h%T == 0 and 640 <= w <= 1280 and 480 <= h <= 960, key)
    x0,y0,cols,rows = room["bounds"]
    floor = [[int(x0<=x<x0+cols and y0<=y<y0+rows) for x in range(w//T)] for y in range(h//T)]
    bg = Image.new("RGB",(w,h))
    tiles(bg,room["ground"],floor)
    bg_rgba = bg.convert("RGBA")
    shadows = load("tuning.json")["shadows"]
    shadow_layer = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    shadow_draw = ImageDraw.Draw(shadow_layer, "RGBA")
    baked_props = []
    lamps, overlays = [], []
    for obj in sorted(room["objects"], key=lambda o:o["y"]):
        name,x,y = obj["prop_id"],obj["x"],obj["y"]
        spec = props[name]
        im = art[name]
        u,v = x*T-spec["anchor_x"], (y+1)*T-spec["anchor_y"]
        check(0 <= u <= w-im.width and 0 <= v <= h-im.height, (key,obj))
        for dx,dy,rw,rh in spec["solid_rects"]:
            check(0<=x+dx<x+dx+rw<=w//T and 0<=y+dy<y+dy+rh<=h//T,(key,obj))
            for j in range(y+dy,y+dy+rh):
                floor[j][x+dx:x+dx+rw] = [0]*rw
        if "link" in obj:
            dx,dy,dw,dh = spec["door_trigger"]
            room["doors"].append([x+dx,y+dy,dw,dh,*obj["link"]])
        if "lamp_light" in spec:
            dx,dy,radius = spec["lamp_light"]
            lamps.append([x*T+dx,(y+1)*T+dy,radius])
        # Bake only scenery entirely north of the playable area.
        if y < y0 or spec.get("ground_decal"):
            if shadows and y < y0 and not room.get("indoor") and not spec.get("ground_decal"):
                # Subtle translucent contact shadow along the sidewalk right at the building foundation
                sy = (y+1)*T
                shadow_draw.rectangle((u+2, sy, u+im.width-2, min(h-1, sy+5)), fill=(28, 20, 34, 48))
            baked_props.append((im, u, v))
            continue
        # Soft translucent ground contact shadow sized to the prop's actual base footprint
        base_y = (y+1)*T + spec["y_sort_offset"]
        foot = im.crop((0, max(0, im.height - max(8, im.height // 8)), im.width, im.height))
        fbox = foot.getchannel("A").point(lambda a: 255 if a >= 128 else 0).getbbox()
        if fbox:
            sx0, sx1 = u + fbox[0] - 2, u + fbox[2] + 2
        else:
            sx0, sx1 = u + max(4, im.width // 10), u + im.width - max(4, im.width // 10)
        sh = max(4, min(9, (sx1 - sx0) // 10 + 3))
        if shadows and sx1 > sx0 + 4 and base_y < h:
            shadow_draw.ellipse((max(0, sx0), base_y - sh, min(w - 1, sx1), min(h - 1, base_y + 2)), fill=(26, 18, 34, 62))
        overlays.append(dict(image=im,x=u,y=v,w=im.width,h=im.height,sort_y=base_y,
                             sway=spec.get("sway",0),always_over=0))
    bg_rgba = Image.alpha_composite(bg_rgba, shadow_layer)
    for im, u, v in baked_props:
        bg_rgba.paste(im, (u, v), im)
    bg = bg_rgba.convert("RGB")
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


def compose_all_rooms():
    sheet.cache_clear()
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
        for obj in room["objects"]:
            if "link" in obj:obj["link"][0]=room_id(obj["link"][0])

    for name, person in residents():
        person["room"]=room_id(person["room"])
        check(person["room"] in by_key and person.get("actor"), f"{name}: unknown room or empty actor")
        spot = {k:person[k] for k in ("actor","label","x","y","hours","motion","route","pace","facing") if k in person}
        check(set(person) <= set(spot) | {"pt","en","room","game","profile"}, f"{name}: unsupported NPC fields")
        by_key[person["room"]]["spots"].append(dict(spot,nodes=["npc_"+name]))
    return [compose(room,props,art) for room in rooms]
