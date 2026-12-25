"""The sea map one flies over: the three countries, small, with the coasts, rivers, woods and mountains of their own plans.
python3 mundo.py writes world/terra/mundo.json; run it again after a plan has changed."""
import json
import numpy as np
from terra import *

SIZE = [7, 4]
# country, left, top, how many tiles become one
WHERE = [("japao", 10, 38, 4), ("estados_unidos", 126, 9, 4), ("brasil", 158, 61, 9)]
RUNWAY = 5   # tiles from its middle to an end
REGIONS = [["jp"]*3+["us"]*4]*2+[["jp"]*3+["br"]*4]*2


def outlines(mask, scale, left, top, least):
    """The edges of a mask as outlines in tiles of the chart, without the crumbs."""
    h, w = mask.shape[0]//scale*scale, mask.shape[1]//scale*scale
    small = np.pad(mask[:h, :w].reshape(h//scale, scale, w//scale, scale).mean((1, 3)) >= .5, 1)
    follow = {}
    for y, x in np.argwhere(small):   # every side of a tile that borders the outside, with the tile on its right
        for (dy, dx), a, b in (((-1, 0), (x, y), (x+1, y)), ((0, 1), (x+1, y), (x+1, y+1)), ((1, 0), (x+1, y+1), (x, y+1)), ((0, -1), (x, y+1), (x, y))):
            if not small[y+dy, x+dx]:
                follow.setdefault(a, []).append(b)
    out = []
    while follow:
        start = at = next(iter(follow))
        ring = []
        while at in follow:
            ring.append(at)
            to = follow[at].pop()
            if not follow[at]:
                del follow[at]
            at = to
        area = sum(a[0]*b[1]-b[0]*a[1] for a, b in zip(ring, ring[1:]+ring[:1]))/2
        if area >= least:   # holes turn the other way round
            middle = [((a[0]+b[0])/2, (a[1]+b[1])/2) for a, b in zip(ring, ring[1:]+ring[:1])]
            out.append([[round(float(x)-1+left, 1), round(float(y)-1+top, 1)] for x, y in middle[::2 if len(middle) > 14 else 1]])
    return out


def main():
    made = dict(chart=1, regions=REGIONS, size=SIZE, snowline=4, peak=9, land=[], lakes=[], rivers=[], ridges=[], mesas=[],
                biomes={k: [] for k in ("forest", "farm", "desert", "scrub", "swamp", "snow")}, roads=[], cities=[], places=[])
    airports = {a["plan"]: a for a in json.loads((ROOT/"world/airports.json").read_text())}
    for name, left, top, scale in WHERE:
        land = Land(name)
        small = lambda points: [[round(x/scale+left, 1), round(y/scale+top, 1)] for x, y in points]
        cut = lambda mask, least: outlines(mask, scale, left, top, least)
        made["land"] += cut(land.land, 2)
        made["lakes"] += cut(land.inside(land.plan.get("lakes", [])) & land.land, 9)
        long = sorted((small(points) for _, points, *_ in land.plan.get("rivers", [])), key=lambda q: -np.hypot(*np.diff(q, axis=0).T).sum())
        made["rivers"] += [[1.5, points] for points in long[:4]]   # only the great rivers show from so high
        for kind, code in dict(forest=FOREST, farm=FARM, desert=DESERT, scrub=SCRUB, swamp=SWAMP, snow=SNOW).items():
            made["biomes"][kind] += cut(land.spread(land.kind == code, 2), 5)
        for high, tier in ((2, 1), (4, 2), (6, 3)):
            made["mesas"] += [[tier, o] for o in cut(land.spread(land.level >= high, 2), 6)]
        for city, outline in land.plan["cities"]:   # a town on the chart, however many streets it has
            o = np.array(small(outline))
            middle, size = (o.min(0)+o.max(0))/2, max(np.ptp(o, axis=0))
            made["cities"].append([city, (middle+(o-middle)*min(1, 13/size)).round(1).tolist()])
    to = ROOT/"world/terra/mundo.json"
    to.write_text(json.dumps(made))
    chart = Land("mundo")
    dry = chart.land & ~chart.fresh & (chart.level == 0) & ~chart.faces
    for name, left, top, scale in WHERE:   # the runway lies on the dry level ground nearest to the airport
        x, y = airports[name]["on"][0]/scale+left, airports[name]["on"][1]/scale+top
        x, y = min(((u, v) for v in range(top+4, top+Land(name).h//scale-3) for u in range(left+8, left+Land(name).w//scale-7) if dry[v-2:v+3, u-RUNWAY-1:u+RUNWAY+2].all()), key=lambda q: np.hypot(q[0]-x, q[1]-y))
        made["roads"].append(["road", [[x-RUNWAY, y+.5], [x, y+.5], [x+RUNWAY, y+.5]]])
        made["places"].append([airports[name]["en"], x, y])
        airports[name].update(at=[x, y])
    to.write_text(json.dumps(made, separators=(",", ":"))+"\n")
    (ROOT/"world/airports.json").write_text(json.dumps(list(airports.values()), ensure_ascii=False, indent=1)+"\n")


if __name__ == "__main__":
    main()
