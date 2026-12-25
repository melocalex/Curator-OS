"""The town plan. Streets are separate maps, so nothing but these rules keeps them one town.

1. An exit leads to one street, and that street leads back to the same place.
2. Every step across an exit keeps to its kind of ground: asphalt to asphalt, sidewalk to sidewalk.
3. Asphalt that reaches the edge of a map goes on in the next one.
4. Nobody and nothing stands on the asphalt, and no building covers a street, not even one in the background.
5. No street just stops: it goes on past the edge, meets another street or, within six steps of the edge, ends at the gate of a park.
6. Every house in the front row opens: nothing stands on its doorstep.
7. Two sides of a street never lead to the same neighbour: whoever walks straight on does not come back to where they were.
8. The streets of a region lie on one plan. Whichever way you walk to a street, it is in the same place, and no two share the ground.
   Asphalt that reaches the north or south edge goes on there too.

Rules 7 and 8 stop the pack in the regions named in JOINED. `python3 town.py` tells how far the others are."""
import json

import street

T = 32
WAYS = ((0, 1), (0, -1), (1, 0), (-1, 0))
JOINED = ()


def painted(room):
    return any(g[0].startswith("floor_") for g in room["ground"])


def continuity(region):
    """Rules 7 and 8 for the streets of a region, read off their files. Returns one line for each fault."""
    index = json.loads((street.ROOT/"world/index.json").read_text())
    town = {k: r for k, r in ((k, street.record(k)) for k in index) if r.get("region", "br") == region and not r["indoor"] and not painted(r)}
    ways = {k: {s: rows for s, rows in street.exits(r).items()} for k, r in town.items()}
    faults, at = [], {}
    for key, r in town.items():
        sides = {}
        for side, rows in ways[key].items():
            for to, *_ in rows:
                sides.setdefault(to, set()).add(side)
        for to, on in sides.items():
            if len(on) > 1:
                faults.append(f"{key}: sides {' and '.join(sorted(on))} both lead to {to}")
            for side in on if to in ways else ():
                if not any(back == key for back, *_ in ways[to].get("SNWE"["NSEW".index(side)], [])):
                    faults.append(f"{key}: {to} lies {side}, but its way back is on another side")
        x0, y0, cols, rows = r["bounds"]
        doors = {side: {x+i for d in r["doors"] if d["to"] in town and d["arrival"][2] == way for x in [d["area"][0]] for i in range(d["area"][2])}
                 for way, side in enumerate(("south", "north"))}
        for name, x, y, w, h in r["ground"]:
            if name == "road":
                for side, on in (("north", y <= y0), ("south", y+h >= y0+rows)):
                    if on and side[0].upper() not in r.get("near", ()) and not set(range(x, x+w)) <= doors[side]:
                        faults.append(f"{key} {x},{y}: the street runs off the {side} edge")
    for first in town:
        todo = [] if first in at else [first]
        at.setdefault(first, (first, 0, 0))
        for key in todo:
            home, x, y = at[key]
            for to, dx, dy in (way for rows in ways[key].values() for way in rows if way[0] in town):
                if to not in at:
                    at[to] = home, x+dx, y+dy
                    todo.append(to)
                elif at[to] != (home, x+dx, y+dy):
                    faults.append(f"{key}: {to} is {x+dx-at[to][1]} east and {y+dy-at[to][2]} south of where other streets put it")
    ground = {k: (h, x+r["bounds"][0], y+r["bounds"][1], x+r["bounds"][0]+r["bounds"][2], y+r["bounds"][1]+r["bounds"][3])
              for k, (h, x, y) in at.items() for r in [town[k]]}
    for i, (one, a) in enumerate(ground.items()):
        for two, b in list(ground.items())[i+1:]:
            if a[0] == b[0] and a[1] < b[3] and b[1] < a[3] and a[2] < b[4] and b[2] < a[4]:
                faults.append(f"{one} and {two} lie on the same ground")
    return faults


def audit(rooms):
    """Check composed rooms. Returns one line for each fault."""
    by = {r["key"]: r for r in rooms}
    town = {k: r for k, r in by.items() if not r["indoor"] and not painted(r)}
    kind = lambda r, x, y: r["floor"][y][x] & 3 if 0 <= x < r["w"]//T and 0 <= y < r["h"]//T else 0
    asphalt = lambda c: c > 1
    faults = [f for region in JOINED for f in continuity(region)]
    for key, r in town.items():
        wide, tall = r["w"]//T, r["h"]//T
        x0, y0, cols, rows = r["bounds"]
        open_edge = {}
        for x, y, w, h, to, tx, ty, way in r["doors"]:
            if to not in town or way > 3 or w*h == 1:
                continue
            dx, dy = WAYS[way]
            back = [d for d in town[to]["doors"] if d[4] == key]
            for i in range(h if way > 1 else w):
                cx, cy = (x, y+i) if way > 1 else (x+i, y)
                u, v = (tx, ty+i) if way > 1 else (tx+i, ty)
                if (cx, cy) in open_edge:
                    faults.append(f"{key} {cx},{cy}: exits to {open_edge[cx, cy]} and {to}")
                open_edge[cx, cy] = to
                here, there = kind(r, cx-dx, cy-dy), kind(town[to], u, v)
                if here and not there:
                    faults.append(f"{key} {cx},{cy}: {to} {u},{v} is not walkable")
                elif here and asphalt(here) != asphalt(there):
                    faults.append(f"{key} {cx},{cy}: ground changes on the way to {to} {u},{v}")
                home = [(d[5]+(u-d[0] if way < 2 else 0), d[6]+(v-d[1] if way > 1 else 0)) for d in back
                        if d[0] <= u-dx < d[0]+d[2] and d[1] <= v-dy < d[1]+d[3]]
                if here and there and (cx-dx, cy-dy) not in home:
                    faults.append(f"{key} {cx},{cy}: coming back from {to} lands on {home}")
        for y in range(y0, y0+rows):
            for x, side in ((0, "west"), (wide-1, "east")):
                if asphalt(kind(r, x+(1 if x == 0 else -1), y)) and (x, y) not in open_edge and side[0].upper() not in r.get("near", ()) and any(
                        g[0] == "road" and g[1] <= x < g[1]+g[3] and g[2] <= y < g[2]+g[4] for g in r["ground"]):
                    faults.append(f"{key} {x},{y}: the street runs off the {side} edge")
        ways = [g[1:] for g in r["ground"] if g[0] == "road"]
        lots = [g[1:] for g in r["ground"] if g[0] == "estacionamento"]
        for n, (x, y, w, h) in enumerate(ways):
            if w <= 6 and (x <= 0 or x+w >= wide):
                continue
            flat = w > 5
            rest = {(c, d) for m, b in enumerate(ways+lots) if m != n for c in range(b[0], b[0]+b[2]) for d in range(b[1], b[1]+b[3])}
            ends = ((x <= 0, range(x-1, x+5), range(y, y+h)), (x+w >= wide, range(x+w-5, x+w+1), range(y, y+h))) if flat else (
                (y <= y0, range(x, x+w), range(y-1, y+5)), (y+h >= y0+rows, range(x, x+w), range(y+h-5, y+h+1)))
            for on, across, down in ends:
                if not on and not any((c, d) in rest for c in across for d in down):
                    faults.append(f"{key} {across[0]},{down[0]}: the street just stops")
        lot = street.Lot(street.record(key), street.props())
        for name, x, line in lot.rows() if "N" in street.exits(street.record(key)) else ():
            for a, b, c, d in lot.tall:
                if b <= lot.top and name in street.book() and street.book()[name]["kind"] == "building" and x < c and x+street.book()[name]["wide"] > a:
                    faults.append(f"{key}: {name} in the background covers the street north")
        for what, name, x, y, _ in lot.items:
            if what == "tree" and not street.roomy(name, x, y, lot.built()):
                faults.append(f"{key}: {name} at {round(x)},{round(y)} grows into a building")
        roads = [(g[1]+i, g[2]+j) for g in r["ground"] if g[0] in ("road", "cross") for i in range(g[3]) for j in range(g[4])]
        zebra = {(g[1]+i, g[2]+j) for g in r["ground"] if g[0] == "cross" for i in range(g[3]) for j in range(g[4])}
        roads = set(roads)
        for o, name in zip(street.record(key)["objects"], street.looks(key).values()):
            spec = street.props()[o["prop_id"]]
            left, foot = o["x"], o["y"]+1
            if o["prop_id"] in street.CARS or foot*T >= (y0+rows)*T and "link" not in o:
                continue
            size = street.book()[name]["wide"] if name in street.book() and street.book()[name]["kind"] == "building" else spec["size"][0]
            on = {(left+a+i, o["y"]+b+j) for a, b, w, h in spec["solid_rects"] for i in range(w) for j in range(h)}
            if size >= 3*T and foot <= y0+1:
                on |= {(c, foot-1) for c in range(left, -(-(left*T+size)//T))}
            if on & roads:
                faults.append(f"{key}: {o['prop_id']} stands on the street at {sorted(on & roads)[0]}")
        plain = sum("link" not in o and street.opens(r, name) for o, name in zip(street.record(key)["objects"], street.looks(key).values()))
        shut = plain-sum("shared" in by.get(d[4], ()) for d in r["doors"])
        if shut:
            faults.append(f"{key}: {shut} of {plain} houses have something on the doorstep")
        for s in r["spots"]:
            if s[4] and (s[0], s[1]) in roads-zebra:
                faults.append(f"{key}: {s[4]} stands on the street")
    return faults


if __name__ == "__main__":
    from composer import compose_all_rooms
    found = audit(compose_all_rooms())
    for region in ("br", "jp", "us"):
        if region not in JOINED:
            print(f"{region}, not held to rules 7 and 8 yet:", *continuity(region) or ["nothing to mend"], sep="\n  ")
    print("\n".join(found) or "Every street joins.")
    raise SystemExit(bool(found))
