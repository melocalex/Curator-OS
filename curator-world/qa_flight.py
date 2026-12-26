"""A scripted pilot: python3 qa_flight.py LIBRARY SD [PART/PARTS]. Flies all six ways between the three airports by day and at
night with the buttons alone, from the gate to the terminal of the other country, in all three planes, climbs, dives, flies straight at the tallest
things, and stops in the air to see where one wakes up."""
import ctypes, json, math, os, sys, tempfile, time
from pathlib import Path
import voo
from build import ROOT, require

sys.path.insert(0, str(ROOT.parent))
from studio import emulator

KEY = dict(b=0, y=1, s=3, u=4, d=5, l=6, r=7, a=8)
BOARD = dict(saguao_aeroporto=(9, 5), narita_terminal=(9, 8), usa_terminal=(9, 5))
GATE = [("l", 1, 9), ("r", 18, 9)]   # the same two in every airport
PLANE = [("twin-prop", 1), ("jet", 1.3), ("biplane", .8)]   # and how fast each one is (cw_planes)


class Pilot:
    def __init__(self, library, sd):
        emulator.FROGUI_DYLIB, emulator.SD_SYMLINK = Path(library), Path(tempfile.mkdtemp())/"sd"
        self.sd, self.slowest, self.frames = sd, 0, 0
        self.ports = json.loads((ROOT/"world/airports.json").read_text())
        self.keys = json.loads((ROOT/"world/index.json").read_text())
        self.open()

    def open(self):
        self.s = emulator.RealFrogUISession(str(self.sd))
        self.lib = self.s.lib
        self.lib.curator_qa_world_flight.argtypes = [ctypes.POINTER(ctypes.c_float)]
        self.lib.curator_qa_set_prefs(1, 1, 0, 0, 0)
        self.lib.curator_qa_goto(0, 0, 0, 0)
        self.lib.curator_qa_goto(17, 0, 0, 0)
        self.step(2)

    def step(self, n=1, keys=""):
        self.s.btn_mask = sum(1 << KEY[k] for k in keys)
        for _ in range(n):
            self.s.step_packet()
            self.frames += 1
        self.s.btn_mask = 0

    def state(self):
        out = (ctypes.c_float*10)()
        self.lib.curator_qa_world_flight(out)
        return dict(zip(("stage", "x", "y", "high", "turn", "speed", "start", "to", "flown", "minute"), out))

    def where(self):
        out = (ctypes.c_int*14)()
        self.lib.curator_qa_world_where(out)
        return self.keys[out[0]], out[1], out[2]

    def board(self, port, hour, gate=0):
        way, x, y = GATE[gate]
        require(self.lib.curator_qa_world_scene(self.keys.index(port["to"]), hour, x, y), port["to"])
        self.step(3)
        for _ in range(12):
            if self.state()["stage"]:
                plane = self.lib.curator_qa_world_plane(-1)
                require(plane == (self.ports.index(port)+gate) % 3, f"{port['to']}: gate {gate+1} leads to the {PLANE[plane][0]}")
                return plane
            self.step(8, way)
        require(self.state()["stage"], f"{port['to']}: the gate stays shut")

    def ask(self, port):
        """The flight board has seats too: read it, take its first answer."""
        self.lib.curator_qa_world_scene(self.keys.index(port["to"]), 10, *BOARD[port["to"]])
        self.lib.curator_qa_face(1)
        self.step(3)
        for _ in range(20):
            if self.state()["stage"]:
                return
            self.step(1, "a")
            self.step(14)
        require(self.state()["stage"], f"{port['to']}: the board sells no seat, at {self.where()}")

    def aim(self, port):
        """How far it is, and the button that turns the nose there."""
        q = self.state()
        dx, dy = port["at"][0]*32-q["x"], port["at"][1]*32+16-q["y"]
        off = (math.atan2(dx, -dy)-q["turn"]+math.pi) % (2*math.pi)-math.pi
        return q, math.hypot(dx, dy), "r" if off > .06 else "l" if off < -.06 else ""

    def fly(self, a, b, hour, gate):
        name, fast = PLANE[self.board(a, hour, gate)]
        began, low, faded = self.state(), 1e9, 0
        for _ in range(9000):
            q, far, turn = self.aim(b)
            if not q["stage"]:
                break
            last = q
            low = min(low, q["high"]) if q["flown"] > 900 and q["stage"] == 2 else low
            faded += q["stage"] == 4
            if faded == 5:   # whoever asks for the book while the landing fades out still gets to the terminal
                self.step(1, "ys"[hour == 22])
                continue
            self.step(1, turn+("b" if far > 1200 else "a" if far < 800 and q["stage"] == 2 and self.frames % 8 == 0 else ""))
        here = self.where()
        require(here == (b["to"], *b["arrival"][:2]), f"{a['en']} to {b['en']} ends at {here}")
        passed = last["minute"]-began["minute"]
        require(abs(passed-last["flown"]/16/fast) < 3, (passed, last["flown"], name))
        require(low > 40, f"too low over the sea: {low}")
        self.step(40)
        return name, passed, last["flown"]

    def wake(self, a, b):
        """The battery dies in the air, and a save is made there: both times one stands at the airport of departure."""
        for how in ("dead", "saved"):
            self.board(a, 10)
            for _ in range(700):
                self.step(1, self.aim(b)[2]+"b")
            require(self.state()["stage"] == 2, "in the air")
            if how == "saved":
                require(self.lib.curator_qa_world_save(), "save in the air")
            self.s.close()
            self.open()
            require(not self.state()["stage"] and self.where()[0] == a["to"], f"{how}: wakes up at {self.where()}")

    def heights(self):
        """Up climbs and down sinks, though never into the sea, and whoever dives at Mount Fuji or a skyline passes above it."""
        put = self.lib.curator_qa_world_fly
        put.argtypes = [ctypes.c_int]+[ctypes.c_float]*4+[ctypes.c_int]
        for key, least, most in (("u", 250, 420), ("d", 25, 60)):
            require(put(0, 3700, 2600, 150, math.pi/2, 600), "over the sea")
            self.step(200, key)
            require(least < self.state()["high"] < most, f"{key}: {self.state()['high']:.0f} high")
        tall = [(x, y, voo.ART[n][0]*size/100) for n, x, y, size in voo.PLACES if voo.ART[n][0]*size > 9000]
        for x, y, top in tall:
            for plane, (name, _) in enumerate(PLANE):
                self.lib.curator_qa_world_plane(plane)
                require(put(0, x, y+900, 150, 0, 600), "in front of it")
                while self.state()["y"] > y:
                    self.step(1, "db")
                require(self.state()["high"] > top+20, f"{name}: {self.state()['high']:.0f} high over what is {top:.0f} tall at {x}, {y}")
        return len(tall)

    def edges(self):
        """Past the edge there is only sea, and every plane comes round by itself, however fast it flew out."""
        put, far = self.lib.curator_qa_world_fly, 0
        for plane, (name, _) in enumerate(PLANE):
            for x, y, turn in ((8900, 1900, .5), (8900, 3780, .75)):   # straight out, and over the corner
                self.lib.curator_qa_world_plane(plane)
                require(put(0, x, y, 150, turn*math.pi, 600), "near the edge")
                out = []
                for _ in range(900):
                    self.step(1, "b")
                    q = self.state()
                    out.append(max(q["x"]-8960, q["y"]-3840))
                require(q["stage"] == 2 and max(out) > 100 and out[-1] < -300, f"{name}: {max(out):.0f} out, then {out[-1]:.0f}")
                far = max(far, *out)
        return far

    def powers(self):
        """No power of the chronicle crosses the sea: neither the Warp Star nor the Portal, from any country, for any year."""
        use, put = self.lib.curator_qa_world_power, self.lib.curator_qa_world_scene
        lands = {k: json.loads((ROOT/f"world/rooms/{k}.json").read_text()).get("region", "br") for k in self.keys}
        street = dict(br=("vila", 29, 8), jp=("akihabara", 19, 18), us=("chicago_ave", None, None))
        moved = 0
        def stand(key, x, y):
            spots = [(x, y)] if x else [(a, b) for b in range(8, 40) for a in range(4, 40)]
            require(any(put(self.keys.index(key), 12, a, b) for a, b in spots), key)
            self.step(2)
        for land, spot in street.items():
            for era in range(20):
                stand(*spot)
                to = self.keys[use(era)]
                require(lands[to] == land, f"year {1989+era} leads from {spot[0]} to {to}")
                moved += to != spot[0]
                self.step(2)
        require(moved > 6, f"the Warp Star works inside a country: {moved}")
        for here, there in (("br", "jp"), ("jp", "us"), ("us", "br")):
            stand(*street[here])
            use(18)
            stand(*street[there])
            require(self.keys[use(18)] == street[there][0], "a portal abroad is given up for one here")
            port = next(p["to"] for p in self.ports if lands[p["to"]] == there)
            stand(port, *GATE[1][1:])
            require(self.keys[use(18)] == street[there][0], "and that one works")
        self.s.close()   # the pictures and the ceremony that some powers open are still on the screen
        self.open()
        return moved


def main(library, sd, part="0/1"):
    k, n = map(int, part.split("/"))
    pilot = Pilot(library, sd)
    ways = [(a, b, hour) for hour in (10, 22) for a in pilot.ports for b in pilot.ports if a is not b]
    for a, b, hour in ways[k::n]:
        t, f = time.time(), pilot.frames
        name, minutes, way = pilot.fly(a, b, hour, int(hour == 22))   # both gates of each airport, each plane by day and at night
        print(f"{a['en']} to {b['en']}, {hour}h, {name}: {way:.0f} px, {minutes:.0f} minutes of the day, {(pilot.frames-f)/60:.0f} s to fly, {(time.time()-t)*1000/(pilot.frames-f):.1f} ms a frame here", flush=True)
    if k == 0:
        for port in pilot.ports:
            pilot.ask(port)
        print("the flight boards lead aboard as well")
        print(f"up climbs, down sinks, and {pilot.heights()} tall things are cleared by every plane in a full dive")
        print(f"every plane turns back at the edge of the sea, {pilot.edges():.0f} px out at most")
        print(f"no power of the chronicle crosses the sea; {pilot.powers()} journeys stay inside their country")
        for a, b in zip(pilot.ports, pilot.ports[1:]+pilot.ports[:1]):
            pilot.wake(a, b)
        print("whoever stops in the air wakes up at the airport of departure")
    pilot.s.close()


if __name__ == "__main__":
    main(*sys.argv[1:])
