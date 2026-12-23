"""Who is in the street, when and why. Authored in world/crowds.json, drawn from the layers in assets/gente_camadas.

Named people and animals added here become ordinary spots. Anonymous passers-by go to a table of their own: the
engine lends them the spots a room leaves free and gives each one a new face every day. Their places are found
here, on the finished floor, so a room can be redrawn without touching this file."""
import json
import random
import struct
from collections import Counter

from composer import ROOT, check, load, room_id
from social import identities
import families
import sayings
import stories
import street

PIECES, SHAPES, ROOMS, CROWD, NAMES = 512, 14, 640, 4096, 12
WHO = ["man", "woman", "boy", "girl", "oldman", "oldwoman"]
SOME = {"adults": ["man", "woman"], "kids": ["boy", "girl"], "old": ["oldman", "oldwoman"], "men": ["man", "oldman"],
        "women": ["woman", "oldwoman"], "all": WHO, "grown": ["man", "woman", "oldman", "oldwoman"], "young": ["man", "woman", "boy", "girl"]}
DAYS = ["mon", "tue", "wed", "thu", "fri", "sat", "sun"]
WEEK = {"week": DAYS[:5], "weekend": DAYS[5:], "all": DAYS}
GAITS = ["normal", "kid", "stroll", "elder", "hurry", "laden"]
DRESS = ["", "school", "church", "ball", "shopping", "trip", "beach"]
RAMPS = ["skin", "hair", "top", "low", "shoe", "trim"]
DO = ["stand", "talk", "watch", "queue", "walk", "loop", "errand"]
STAND, TALK = 0, 1
# What someone out on an errand stops for, and the things of a street that serve for it.
VISITS = ["", "buy", "rest", "bus", "look", "shop", "home"]
OFFERS = {"buy": ["jp_bebidas", "jp_correio", "jp_guarda_chuvas", "us_jornais", "us_correio", "us_parquimetro", "banca_booth", "banca_desk_radio",
                  "lanches", "carrinho_hotdog", "frutas", "azul_feira", "sol_feira", "troca_troca_stall", "caixas", "graos", "oferta", "banca_pirata"],
          "rest": ["bench_blue", "us_banco", "seat"], "bus": ["bus_stop"],
          "look": ["jp_raposa", "jp_torii", "jp_chochin", "bougainvillea", "flower_wall", "rack", "palco_show"]}


def spec():
    return load("crowds.json")


def mask(days, where):
    days = [days] if isinstance(days, str) else days
    out = 0
    for name in days:
        check(name in DAYS or name in WEEK, f"{where}: day {name!r}")
        for d in WEEK.get(name, [name]):
            out |= 1 << DAYS.index(d)
    return out


def active(start, end, hour):
    return start <= hour < end if start < end else hour >= start or hour < end


def install(nodes):
    """Dialogue of the people and animals added here."""
    fresh = spec()["nodes"]
    check(not set(fresh) & set(nodes), "Dialogue key already in use")
    nodes.update({k: dict(v, options=v.get("options", [])) for k, v in fresh.items()})


def beside(room, x, y):
    """The closest free tile next to someone, on the same line if possible."""
    held = {(s[0]+i, s[1]+j) for s in room["spots"] for i in range(s[2]) for j in range(s[3])}
    for u, v in ((1, 0), (-1, 0), (1, 1), (-1, 1), (0, 1), (2, 0), (-2, 0)):
        if 0 <= x+u < room["w"]//32 and 0 <= y+v < room["h"]//32 and room["floor"][y+v][x+u] and (x+u, y+v) not in held:
            return x+u, y+v
    return None


def apply(rooms):
    """Move the hours of authored people and add new ones, each with the days they show up."""
    by_key = {r["key"]: r for r in rooms}
    data = spec()
    props = load("assets.json")
    ids = identities()
    for room in rooms:
        room["spot_days"] = {}

    def add(room, row, tile, hours, days, motion="idle"):
        if not tile or not room["floor"][tile[1]][tile[0]]:
            print(f"crowds: {row['actor']} left out of {room['key']}, no free place at {tile}")
            return
        if days:
            room["spot_days"][len(room["spots"])] = days
        room["spots"].append([*tile, 1, 1, row["actor"], ["idle", "sweep", "walk", "wave"].index(motion), 0, [], row["label"],
                              row["nodes"], 0, *hours])

    for row in data["hours"]:
        room = by_key.get(room_id(row["room"]))
        if room:
            rows = [i for i, s in enumerate(room["spots"]) if s[4] == row["actor"]]
            check(len(rows) == 1, f"crowds.json: {row['actor']} is in {len(rows)} spots of {row['room']}")
            room["spots"][rows[0]][11:13] = row["hours"]
            if "days" in row:
                room["spot_days"][rows[0]] = mask(row["days"], row["actor"])
    for row in data["cast"]:
        room = by_key.get(room_id(row["room"]))
        if not room:
            continue
        tile = row.get("at")
        if "beside" in row:
            other = next((s for s in room["spots"] if s[4] == row["beside"]), None)
            tile = other and beside(room, other[0], other[1])
        elif "near" in row:
            obj = next((o for o in room["objects"] if o["prop_id"] == row["near"]), None)
            tile = obj and beside(room, obj["x"]+props[row["near"]]["size"][0]//64+2, obj["y"]+2)
        add(room, row, tile, row["hours"], mask(row["days"], row["actor"]) if "days" in row else 0, row.get("motion", "idle"))
    for row in data["pets"]:
        # A pet spends the day beside its owner, awake or curled up, wherever the owner is.
        for room in rooms:
            for i, s in list(enumerate(room["spots"])):
                if s[4] and ids[s[4]] == ids[row["owner"]]:
                    rest = s[4] in row["rests"]
                    pet = dict(row, actor=row["rest"], nodes=row["rest_nodes"]) if rest else row
                    add(room, pet, beside(room, s[0], s[1]), s[11:13], room["spot_days"].get(i, 0), "idle" if rest else "wave")


class Ground:
    """The finished floor of one room and what is still free on it."""

    def __init__(self, room, arrivals, props):
        self.room, self.props = room, props
        floor = room["floor"]
        self.cols, self.rows = room["w"]//32, room["h"]//32
        self.any = {(x, y) for y in range(self.rows) for x in range(self.cols) if floor[y][x]}
        # A street painted in one piece has no road tiles, so its asphalt comes by rows.
        streets = [range(*spec()["asphalt"][g[0]]) for g in room["ground"] if g[0] in spec()["asphalt"]]
        self.walk = {(x, y) for x, y in self.any if floor[y][x] & 3 != 2 and not any(y in rows for rows in streets)}
        ends = {(x, y) for dx, dy, dw, dh, *_ in room["doors"] for x in range(dx, dx+dw) for y in range(dy, dy+dh)} | set(arrivals)
        near, (right, foot) = room.get("near", {}), (self.cols-1, self.rows-1)
        ends |= {(x, y) for x, y in self.any if x == 0 and "W" in near or x == right and "E" in near or y == 0 and "N" in near or y == foot and "S" in near}
        # Nobody stops on a crosswalk, at a door or where a street leaves the map.
        self.clear = {(x, y) for x, y in self.walk if floor[y][x] & 3 == 1 and all(max(abs(x-u), abs(y-v)) > 2 for u, v in ends)}
        # Leave the row along the walls free: the wall is drawn down to it.
        self.clear = {(x, y) for x, y in self.clear if (x, y-1) in self.any or room["indoor"] and any((x, v) in self.any for v in range(y))}
        self.clear -= self.behind(self.clear)
        self.found, self.used, self.trod = None, Counter(), Counter()
        self.taken = set()
        for s in room["spots"]:
            pad = 1 if s[4] else 0
            self.taken |= {(x, y) for x in range(s[0]-pad, s[0]+s[2]+pad) for y in range(s[1]-pad, s[1]+s[3]+1)} | {tuple(p) for p in s[7]}
        self.blocked = {(s[0], s[1]) for s in room["spots"] if s[4] and not s[7]}
        self.base, self.stays, self.paths, self.lanes = (self.taken, self.blocked), [], [], set()

    def sights(self):
        """Where an errand can lead: (x, y, facing, visit), beside the things of the street and at the doors of its buildings."""
        if self.found is not None:
            return self.found
        room, floor = self.room, self.room["floor"]
        ends = {(d[0]+i, d[1]+j) for d in room["doors"] for i in range(d[2]) for j in range(d[3])}
        found = {}
        for o in room["objects"]:
            visit = next((v for v, names in OFFERS.items() if o["prop_id"] in names), None)
            if not visit:
                continue
            x, y, wide = o["x"], o["y"], max(1, self.props[o["prop_id"]]["size"][0]//32)
            calm = visit in ("rest", "bus")  # Whoever waits looks at the street, not at the bench.
            for u, v, face in [(x+i, y+1, 0 if calm else 1) for i in range(wide)]+[(x-1, y, 0 if calm else 2), (x+wide, y, 0 if calm else 3)]:
                if (u, v) in self.walk and floor[v][u] & 3 == 1 and all(max(abs(u-a), abs(v-b)) > 1 for a, b in ends):
                    found[u, v] = (face, visit)
        for tile in self.behind(set(found)):
            del found[tile]
        for name, o in zip(street.looks(room["key"]).values(), street.record(room["key"])["objects"]):
            name = name.split("/")[0]
            if "door" in street.book().get(name, {}):
                x, y = int(o["x"]*32+street.book()[name]["door"])//32, o["y"]+1
                if (x, y) in self.walk and floor[y][x] & 3 == 1:
                    found[x, y] = (1, "home" if any(name in row for row in street.land(street.record(room["key"]))["houses"].values()) else "shop")
        self.found = [(x, y, *what) for (x, y), what in sorted(found.items())]
        return self.found

    def behind(self, tiles):
        """Tiles where a house, a tree or a car in front would hide most of whoever stands there."""
        room, hidden = self.room, set()
        for o in room["overlays"]:
            alpha = o["image"].convert("RGBA").getchannel("A").point(lambda a: 255*(a > 0))
            for x, y in tiles-hidden:
                foot = y*32+30
                u, v = (x*32+16, foot) if room["indoor"] else street.place(x*32+16, foot, room["h"])
                box = [int(k) for k in (u-10-o["x"], v-50-o["y"], u+10-o["x"], v-o["y"])]
                if foot < o["sort_y"] and box[2] > 0 and box[3] > 0 and box[0] < o["w"] and box[1] < o["h"]:
                    if alpha.crop(box).histogram()[255] > 250:
                        hidden.add((x, y))
        return hidden

    def at(self, days, start, end):
        """Only who is out at the same time takes up room."""
        meets = lambda s: s[0] & days and any(active(s[1], s[2], h) and active(start, end, h) for h in range(24))
        here = [s for s in self.stays if meets(s)]
        self.lanes = set().union(*(s[3] for s in self.paths if meets(s)))
        self.taken = self.base[0].union(*(s[3] for s in here))
        self.blocked = self.base[1].union(*(s[4] for s in here))

    def stay(self, days, start, end, tiles, x, y):
        self.stays.append((days, start, end, tiles, {(x, y)}))
        self.taken = self.taken | tiles
        self.blocked = self.blocked | {(x, y)}

    def tread(self, days, start, end, tiles):
        """Someone walks here at these hours. The next one looks for a quieter part of the street."""
        self.paths.append((days, start, end, tiles))
        self.trod.update({x//4 for x, _ in tiles})

    def worn(self, tiles):
        """How many already walk along this part of the street."""
        return sum(self.trod[x//4] for x, _ in tiles)/max(1, len(tiles))

    def opens(self, spots):
        """Standing there must never close a way: the free tiles around each one stay in one piece, or else
        the whole floor does."""
        shut = self.blocked | set(spots)
        free = self.any-shut
        for x, y in spots:
            ring = [(x+u, y+v) for u, v in ((0, -1), (1, -1), (1, 0), (1, 1), (0, 1), (-1, 1), (-1, 0), (-1, -1))]
            on = [p in free for p in ring]
            if not any(on[::2]):
                return False
            if sum(1 for i in range(0, 8, 2) if on[i] and not (on[(i+1) % 8] and on[(i+2) % 8])) > 1:
                seen, edge = set(), [next(p for p, ok in zip(ring[::2], on[::2]) if ok)]
                while edge:
                    u, v = edge.pop()
                    if (u, v) in free and (u, v) not in seen:
                        seen.add((u, v))
                        edge += [(u+1, v), (u-1, v), (u, v+1), (u, v-1)]
                return len(seen) == len(free)
        return True

    def near(self, row):
        """Tiles named by an area, by the objects or people they are close to, or the whole room."""
        if "at" in row:
            return {tuple(row["at"])}
        tiles = self.clear-self.taken
        if "area" in row:
            x, y, w, h = row["area"]
            return {(u, v) for u, v in tiles if x <= u < x+w and y <= v < y+h}
        if "near" in row:
            feet = [(o["x"]+i, o["y"]) for o in self.room["objects"] if o["prop_id"] in row["near"]
                    for i in range(max(1, self.props[o["prop_id"]]["size"][0]//32))]
            feet += [(s[0], s[1]) for s in self.room["spots"] if s[4] in row["near"]]
            feet += [(d[0]+i, d[1]) for d in self.room["doors"] if d[4] in row["near"] for i in range(d[2])]
            return {(x, y) for x, y in tiles if any(abs(x-u) <= 4 and -1 <= y-v <= 6 for u, v in feet)}
        return tiles


def group(ground, tiles, n, rng):
    """A pair face to face, or three and four around the same talk."""
    order = sorted(tiles)
    rng.shuffle(order)
    shapes = {1: [[(0, 0, 0)]], 2: [[(0, 0, 2), (1, 0, 3)]], 3: [[(0, 0, 2), (2, 0, 3), (1, -1, 0)], [(0, 0, 2), (1, 0, 3), (0, 1, 1)]],
              4: [[(0, 0, 2), (2, 0, 3), (1, -1, 0), (1, 1, 1)]]}[n]
    for x, y in order:
        for shape in rng.sample(shapes, len(shapes)):
            spots = [(x+u, y+v) for u, v, _ in shape]
            if all(p in tiles for p in spots) and ground.opens(spots):
                return [(x+u, y+v, f) for u, v, f in shape]
    return None


def line(ground, tiles, n, rng):
    """A queue along the sidewalk."""
    order = sorted(tiles)
    rng.shuffle(order)
    for x, y in order:
        spots = [(x+i, y) for i in range(n)]
        if all(p in tiles for p in spots) and ground.opens(spots):
            return [(u, v, 3) for u, v in spots]
    return None


def errand(ground, tiles, rng):
    """From one place to another in straight lines, over a crosswalk if there is one between them."""
    places = [s for s in ground.sights() if s[:2] in tiles or s[3] in ("shop", "home")]
    for avoid in (ground.taken, ground.blocked):
        walk, best = ground.walk-avoid, []
        free = [s for s in places if s[:2] in walk and (s[3] in ("shop", "home") or ground.opens([s[:2]]))]
        for a in free:
            for b in free:
                if a >= b or a[3] == b[3] or abs(a[0]-b[0])+abs(a[1]-b[1]) < 6:
                    continue
                for x in range(max(0, min(a[0], b[0])-8), min(ground.cols, max(a[0], b[0])+9)):
                    route = [a[:2], (x, a[1]), (x, b[1]), b[:2]]
                    route = [p for i, p in enumerate(route) if not i or p != route[i-1]]
                    if covered(route) <= walk:
                        far = sum(abs(p[0]-q[0])+abs(p[1]-q[1]) for p, q in zip(route, route[1:]))
                        over = a[1] != b[1] and any(ground.room["floor"][y][x] & 3 == 3 for y in range(min(a[1], b[1]), max(a[1], b[1])))
                        best.append((ground.used[a]+ground.used[b]+ground.worn(covered(route))-over-rng.random()+max(0, far-24)/12, route, a, b))
        if best:
            _, route, a, b = min(best)
            ground.used.update((a, b))
            back = rng.random() < .5
            return (route, a, b) if not back else (route[::-1], b, a)
    return None


def covered(path):
    """Every tile of a way made of straight lines."""
    return {(x, y) for (a, b), (c, d) in zip(path, path[1:]) for x in range(min(a, c), max(a, c)+1) for y in range(min(b, d), max(b, d)+1)}


def track(ground, tiles, kind, rng):
    """The clearest way first: far from whoever stands around, then past them, then wherever there is floor."""
    for avoid, least in ((ground.taken, 9), (ground.blocked, 9), (ground.blocked, 5), (set(), 5)):
        found = way(ground, ground.walk-avoid, tiles, kind, least, rng)
        if found:
            return found
    return None


def way(ground, walk, tiles, kind, least, rng):
    """A straight walk along one row, or a turn around a rectangle."""
    runs = []
    for y in range(ground.rows):
        x = 0
        while x < ground.cols:
            end = x
            while (end, y) in walk:
                end += 1
            ok = [u for u in range(x, end) if (u, y) in tiles]
            if ok and ok[-1]-ok[0] >= least:
                runs.append((ok[0], ok[-1], y))
            x = end+1
    if not runs:
        return None
    if kind == "loop":
        for _ in range(40):
            a, b, y = rng.choice(runs)
            w, h = rng.randint(3, 7), rng.randint(2, 5)
            x = rng.randint(a, b)
            ring = [(x+i, v) for i in range(w+1) for v in (y, y+h)]+[(u, y+j) for j in range(h+1) for u in (x, x+w)]
            corners = [(x, y), (x+w, y), (x+w, y+h), (x, y+h)]
            if all(p in walk for p in ring) and all(p in tiles for p in corners):
                return corners
    a, b, y = rng.choices(runs, [(r[1]-r[0])/(1+ground.worn(covered([(r[0], r[2]), (r[1], r[2])])))**2 for r in runs])[0]
    if b-a > 14 and rng.random() < .5:
        a += rng.randint(0, (b-a)//3)
        b -= rng.randint(0, (b-a)//3)
    return [(a, y), (b, y)] if rng.random() < .5 else [(b, y), (a, y)]


def place(rooms):
    """One record per person: where, when and what for. Returns the records by room and what found no place."""
    data = spec()
    props = load("assets.json")
    arrivals = {}
    for r in rooms:
        for *_, to, tx, ty, _ in r["doors"]:
            arrivals.setdefault(to, []).append((tx, ty))
    kinds = data["kinds"]
    by_key = {room_id(k): v for k, v in data["rooms"].items()}
    check(set(by_key) <= {r["key"] for r in rooms}, f"crowds.json: unknown rooms {set(by_key)-{r['key'] for r in rooms}}")
    records, lost, groups = [], [], 0
    for index, room in enumerate(rooms):
        ground = Ground(room, arrivals.get(room["key"], []), props)
        rows = []
        for item in by_key.get(room["key"], []):
            rows += kinds[item] if isinstance(item, str) else [item]
        for i, row in enumerate(rows):
            where = f"{room['key']} {i} {row.get('do', 'stand')}"
            check(set(row) <= {"do", "who", "n", "hours", "days", "chance", "gait", "dress", "at", "area", "near", "facing"}, f"{where}: fields")
            do, n = row.get("do", "stand"), row.get("n", 1)
            check(do in DO and 1 <= n <= 8, where)
            who = 0
            for name in row["who"].split():
                for w in SOME.get(name, [name]):
                    who |= 1 << WHO.index(w)
            days, (start, end), chance = mask(row.get("days", "all"), where), row["hours"], row.get("chance", 100)
            check(0 <= start < 24 and 0 < end <= 24 and start != end and 0 < chance <= 100, f"{where}: hours or chance")
            rng = random.Random(f"{room['key']}/{json.dumps(row, sort_keys=True)}/{i}")
            ground.at(days, start, end)
            tiles = ground.walk if do == "errand" and not {"area", "near"} & set(row) else ground.near(row)
            gait = GAITS.index(row["gait"]) if "gait" in row else 255
            base = dict(room=index, start=start, end=end, days=days, chance=chance, who=who, gait=gait,
                        dress=DRESS.index(row.get("dress", "")))
            if do in ("talk", "queue"):  # Fewer people when the pavement is short.
                check(do == "queue" or n <= 4, where)
                form = group if do == "talk" else line
                fields = [tiles & ground.clear-ground.taken-ground.lanes, tiles & ground.clear-ground.taken]
                if do == "talk" and "near" in row:  # A chat can move across the square, a queue cannot.
                    fields.insert(1, ground.clear-ground.taken-ground.lanes)
                    fields.append(ground.clear-ground.taken)
                found = next(filter(None, (form(ground, free, k, rng) for free in fields for k in range(n, 1, -1))), None)
                spots = [found] if found else []
            elif do == "errand":
                trips = []
                for _ in range(n):  # A street with nowhere to go is still a street to walk along.
                    trip = errand(ground, tiles, rng) or (track(ground, ground.clear, "walk", rng),)
                    if trip[0]:
                        trips.append(trip)
                        ground.tread(days, start, end, covered(trip[0]))
                spots = [trip[0] for trip in trips]
            elif do in ("walk", "loop"):
                spots = []
                for _ in range(n):
                    path = track(ground, tiles, do, rng)
                    if path:
                        spots.append(path)
                        ground.tread(days, start, end, covered(path+path[:1]))
            else:
                spots = []
                for _ in range(n):
                    free = tiles & ground.clear-ground.taken
                    found = group(ground, free-ground.lanes, 1, rng) or group(ground, free, 1, rng)
                    if found:
                        face = row.get("facing", 1 if do == "watch" else 0)
                        spots.append([(found[0][0], found[0][1], face)])
                        ground.stay(days, start, end, {found[0][:2]}, *found[0][:2])
            wanted = 1 if do in ("talk", "queue") else n
            if len(spots) < wanted:
                lost.append(f"{where} x{wanted-len(spots)}")
            for k, path in enumerate(spots):
                if do == "errand" and len(trips[k]) > 1:
                    ends = [VISITS.index(place[3]) << 2 | place[2] for place in trips[k][1:]]
                    records.append(dict(base, x=path[0][0], y=path[0][1], facing=0, act=STAND, stops=path, size=1, order=0, visit=ends))
                    continue
                if do in ("walk", "loop", "errand"):
                    records.append(dict(base, x=path[0][0], y=path[0][1], facing=0, act=STAND, stops=path, size=1, order=0))
                    continue
                groups += 1
                for order, (x, y, facing) in enumerate(path):
                    ground.stay(days, start, end, {(x-1, y), (x, y), (x+1, y)}, x, y)
                    records.append(dict(base, x=x, y=y, facing=facing, act=TALK if do == "talk" and n > 1 else STAND, stops=[],
                                        size=len(path), order=order))
    return records, lost


def rgb(text):
    return [struct.pack("<H", (int(c[:2], 16) >> 3) << 11 | (int(c[2:4], 16) >> 2) << 5 | int(c[4:], 16) >> 3) for c in text.split()]


def folk(rooms, identities, game_keys, pair):
    """Everything the engine reads once: the layers, how to colour them, the names and who is where."""
    from PIL import Image
    art = json.loads((ROOT/"assets/gente_camadas.json").read_text())
    sheet = Image.open(ROOT/"assets/gente_camadas.png")
    look = load("folk.json")
    check(len(art["images"]) < PIECES and len(art["body"]) == SHAPES, "Layer tables")
    pixels, table = bytearray(), bytearray(8)
    for x, y, w, h, ax, ay in art["images"]:
        check(-128 <= ax <= 127 and 0 <= ay <= 255, "Layer anchor")
        table += struct.pack("<2BbBI", w, h, ax, ay, len(pixels))
        pixels += sheet.crop((x, y, x+w, y+h)).tobytes()

    def flat(v):
        return [k for i in v for k in flat(i)] if isinstance(v, list) else [v]

    out = table.ljust(PIECES*8, b"\0")
    for key in ("body", "worn", "head", "face"):
        out += struct.pack(f"<{len(flat(art[key]))}H", *flat(art[key]))
    out += bytes(flat(art["neck"]))+b"\0\0"
    for key in RAMPS:
        ramps = look["ramps"][key]
        check(0 < len(ramps) <= 16, f"folk.json: {key}")
        out += b"".join(b"".join(rgb(r)) for r in ramps).ljust(16*6, b"\0")
    out += bytes(len(look["ramps"][k]) for k in RAMPS)+b"\0\0"
    for key in GAITS:
        frames, reach, rise, pause = look["gaits"][key]
        check(3 <= frames <= 60 and 8 <= reach <= 32 and rise <= 3 and pause <= 255, f"folk.json: {key}")
        out += bytes([frames, reach, rise, pause])
    for region in ("br", "jp", "us"):
        for w in WHO:
            names = [n.split("|") for n in look["names"][region][w]]
            check(0 < len(names) <= NAMES, f"folk.json: names {region} {w}")
            out += b"".join(pair(*(names[i % len(names)]*2)[:2]) if len(names[i % len(names)]) == 1 else pair(*names[i % len(names)])
                            for i in range(NAMES))
    data = spec()
    for names in (data["animals"]+data["echoes"], data["animals"]):  # Neither speaks nor is spoken of as a neighbour.
        bits = bytearray(32)
        for name in names:
            found = [n for n in identities if n == name or name.endswith("_") and n.startswith(name)]
            check(found, f"crowds.json: unknown {name}")
            for n in found:
                bits[identities[n] >> 3] |= 1 << (identities[n] & 7)
        out += bits
    records, lost = place(rooms)
    check(len(records) <= CROWD, f"{len(records)} passers-by, limit {CROWD}")
    first = [0]*(ROOMS+1)
    for r in records:
        first[r["room"]+1] += 1
    for i in range(ROOMS):
        first[i+1] += first[i]
    out += struct.pack(f"<{ROOMS+1}Hxx", *first)
    rows = bytearray()
    for r in records:
        stops = r["stops"]
        rows += bytes([r["x"], r["y"], r["facing"], r["start"], r["end"], r["days"], r["chance"], r["who"], r["gait"], r["dress"],
                       r["act"], r["size"], r["order"], len(stops)]+[p[0] for p in stops]+[0]*(4-len(stops)) +
                      [p[1] for p in stops]+[0]*(4-len(stops))+r.get("visit", [0, 0]))
    out += rows.ljust(CROWD*24, b"\0")
    used = len({r["room"] for r in records})
    print(f"crowds: {len(records)} people in {used} rooms, {len(lost)} places skipped"+"".join("\n  no room: "+s for s in lost))
    out += families.table(rooms, pair)+sayings.table(identities, game_keys, pair)+stories.table(identities, pair)
    return bytes(out+pixels)


if __name__ == "__main__":
    from composer import compose_all_rooms
    rooms = compose_all_rooms()
    records, lost = place(rooms)
    print(len(records), "people,", len(lost), "skipped", *lost, sep="\n  ")
    for i, room in enumerate(rooms):
        mine = [r for r in records if r["room"] == i]
        if mine:
            named = sum(bool(s[4]) for s in room["spots"])
            peak = Counter({(d, h): sum(r["chance"] for r in mine if r["days"] >> d & 1 and active(r["start"], r["end"], h))/100
                            for d in range(7) for h in range(24)}).most_common(1)[0]
            print(f"{room['key']:24} {len(mine):3} entries, peak {peak[1]:.0f} on {DAYS[peak[0][0]]} {peak[0][1]}h, {24-len(room['spots'])} free slots, {named} named")
