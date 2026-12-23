"""Who lives where. Every plain house of a street is the home of one family; more families live in districts that are
not on the map. The engine works out the rest of each person from the number of the door: see world_people.h.

Authored in world/familias.json. The table made here only knows doors, the places near each one and where people work."""
import random
import struct
from collections import deque

from composer import check, load, room_id
import street

HOMES, JOBS, SURNAMES, ORIGINS, ROOMS, AWAY, NO_JOB = 512, 48, 24, 12, 640, 65535, 255
REGIONS = ["br", "jp", "us"]
PLACES = ["market", "square", "park", "church", "school"]


def spec():
    return load("familias.json")


def doors(room):
    """The front doors of the plain houses of a street, open to visitors or not: (x, y) as the engine sees the door."""
    raw = street.record(room["key"])
    houses = {name for row in street.land(raw)["houses"].values() for name in row}
    found = []
    for o, name in zip(raw["objects"], street.looks(room["key"]).values()):
        name = name.split("/")[0]
        if name not in houses or "link" in o:
            continue
        at, y = o["x"]*32+street.book()[name]["door"], o["y"]
        a, b = int(at-9)//32, int(at+9)//32
        if y+1 < len(room["floor"]) and all(room["floor"][y+1][x] for x in (a, b)):
            found.append((a, y))
    return sorted(set(found))


def near(rooms, start):
    """Rooms by how many doors away they are."""
    ways = {r["key"]: [d[4] for d in r["doors"]] for r in rooms}
    far, line = {start: 0}, deque([start])
    while line:
        here = line.popleft()
        for there in ways.get(here, []):
            if there not in far:
                far[there] = far[here]+1
                line.append(there)
    return far


def table(rooms, pair):
    """Everything about homes for the engine, and the names of the places."""
    data, keys = spec(), [r["key"] for r in rooms]
    index = {k: i for i, k in enumerate(keys)}
    work = {room_id(k): v for k, v in data["work"].items()}
    says = {room_id(k): v for k, v in data["says"].items()}
    places = {p: [room_id(k) for k in v] for p, v in data["places"].items()}
    cities = list(data["cities"])
    city_of = {room_id(k): c for c in cities for k in data["cities"][c]["rooms"]}
    check(set(work) | set(says) | set(city_of) | {k for v in places.values() for k in v} <= set(keys), "familias.json: unknown room")
    check(set(work) | {k for v in places.values() for k in v} <= set(says), "familias.json: a place without a way to say it")
    town = {k: city_of.get(k, "teresina") for k in keys}
    lost = [r["key"] for r in rooms if data["cities"][town[r["key"]]]["region"] != r.get("region", "br")]
    check(not lost, f"familias.json: these places need a city of their own country: {lost}")
    jobs = list(work)
    check(len(jobs) <= JOBS, "familias.json: jobs")

    def two(text):
        return pair(*text.split("|"))

    def home(room, x, y, city, where, far, rng):
        mine = [k for k in keys if town[k] == city]
        order = sorted(mine, key=lambda k: (far.get(k, 99), keys.index(k)))
        spots = []
        for p in PLACES:
            close = [k for k in order if k in places[p]][:3]
            spots.append(index[rng.choice(close)] if close else AWAY)
        posts = [k for k in order if k in work]
        posts = rng.sample(posts[:10], min(2, len(posts[:10])))
        spots += [index[k] for k in posts]+[AWAY]*(2-len(posts))
        trade = [jobs.index(k) for k in posts]+[NO_JOB]*(2-len(posts))
        return struct.pack("<8H6B2x", room, *spots, x, y, REGIONS.index(data["cities"][city]["region"]), cities.index(city), *trade)+where

    rows = []
    for r in rooms:
        if r["indoor"] or r["key"] not in says:
            continue
        for x, y in doors(r):
            rng = random.Random(f"{r['key']}/{x}/{y}")
            rows.append(home(index[r["key"]], x, y, town[r["key"]], two(says[r["key"]]), near(rooms, r["key"]), rng))
    real = len(rows)
    for city in cities:
        c = data["cities"][city]
        mine = [r["key"] for r in rooms if town[r["key"]] == city and r["key"] in says]
        mine = [k for k in mine if not rooms[index[k]]["indoor"]] or mine
        for i in range(c["homes"]):
            rng = random.Random(f"{city}/{i}")
            rows.append(home(AWAY, cities.index(city), i, city, two(c["districts"][i % len(c["districts"])]), near(rooms, rng.choice(mine)), rng))
    check(len(rows) <= 448, f"{len(rows)} homes, limit 448: identities from 0xFF00 on belong to the heroes")
    out = b"".join(rows).ljust(HOMES*28, b"\0")
    for k in jobs:
        him, her, en = work[k].split("|")
        out += pair(him, en)+pair(her, en)
    out += bytes(8*(JOBS-len(jobs)))
    for region in REGIONS:
        names = data["surnames"][region]
        check(len(names) == SURNAMES, f"familias.json: surnames {region}")
        for n in names:
            out += pair(n, n)+pair("Sr. "+n, "Mr. "+n)+pair("Sra. "+n, "Mrs. "+n)
        places_far = data["origins"][region]
        check(len(places_far) == ORIGINS, f"familias.json: origins {region}")
        out += b"".join(map(two, places_far))
    for k in keys:
        out += two(says[k]) if k in says else pair("por aí", "around")
    out += bytes(4*(ROOMS-len(keys)))
    out += bytes(cities.index(town[k]) for k in keys)+bytes(ROOMS-len(keys))
    out += struct.pack("<HH", len(rows), real)
    print(f"families: {real} homes on the map, {len(rows)-real} in other districts")
    return out
