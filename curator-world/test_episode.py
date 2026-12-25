"""Offline CW05 living-world pack tests. Run with python3 curator-world/test_episode.py."""
import struct
import unittest
import zlib

import crowds
from build import compile_world, read
from composer import compose_all_rooms, load, cut


class LivingWorldCW05(unittest.TestCase):
    def test_pack_header_crc_and_size(self):
        blob = compile_world()
        magic, size, checksum = struct.unpack_from("<4sII", blob)
        self.assertEqual(magic, b"CW05")
        meta = blob[12:12 + size]
        self.assertEqual(zlib.crc32(meta), checksum)
        self.assertGreater(len(blob), 12 + size)

    def test_connected_19_room_parque_piaui_network(self):
        rooms = compose_all_rooms()
        self.assertEqual(
            [r["key"] for r in rooms[:19]],
            ["vila", "lia", "loja", "casa", "av_juarez", "mercado", "mercado_in", "banca",
             "q30", "q27", "antonieta", "q33","padaria","farmacia","eletronica",
             "comercial","escola","oficina","venda"],
        )

        for key in ("vila", "av_juarez", "mercado"):
            r = next(x for x in rooms if x["key"] == key)
            self.assertGreaterEqual(len(r["lanes"]), 2)
            self.assertTrue(any(ov["sway"] for ov in r["overlays"]))
        by_key = {r["key"]: r for r in rooms}
        for r in rooms:
            if r["indoor"]:
                continue
            cols = r["w"] // 32
            y0 = r["bounds"][1]
            for dx, dy, dw, dh, dest, tx, ty, facing in r["doors"]:
                if by_key[dest]["indoor"]:
                    continue
                dcols = by_key[dest]["w"] // 32
                dy0 = by_key[dest]["bounds"][1]
                y1, dy1 = y0 + r["bounds"][3], dy0 + by_key[dest]["bounds"][3]
                if dx == 0:
                    self.assertGreaterEqual(tx, dcols - 4, f"{r['key']}->{dest} west exit must arrive on east")
                    self.assertEqual(facing, 3, f"{r['key']}->{dest} west exit must face west")
                elif dx == cols - 1:
                    self.assertLessEqual(tx, 3, f"{r['key']}->{dest} east exit must arrive on west")
                    self.assertEqual(facing, 2, f"{r['key']}->{dest} east exit must face east")
                elif dy <= y0 and dh == 1:
                    self.assertGreaterEqual(ty, dy1 - 4, f"{r['key']}->{dest} north exit must arrive on south")
                    self.assertEqual(facing, 1, f"{r['key']}->{dest} north exit must face north")
                elif dy >= y1 - 1 and dh == 1:
                    self.assertLessEqual(ty, dy0 + 3, f"{r['key']}->{dest} south exit must arrive on north")
                    self.assertEqual(facing, 0, f"{r['key']}->{dest} south exit must face south")

    def test_vo_lia_schedule_and_market_dialogue(self):
        data = read("sabado.json")
        for key in ("lia_fora", "lia_cadeira", "lia_cozinha", "lia_jogando", "lia_noite",
                    "padaria", "eletronica", "feira_frutas", "lanchonete_merc", "box_fitas"):
            self.assertIn(key, data["nodes"])


    def test_bike_wheels_are_open(self):
        bike = cut(load("assets.json")["bike"])
        alpha = bike.getchannel("A")
        for x in (14,60):
            self.assertLess(sum(alpha.getpixel((u,v))>127 for u in range(x-6,x+6)
                                for v in range(22,34)),90)

    def test_every_hour_has_exactly_one_lia(self):
        windows = [sp["hours"] for key in load("index.json") for sp in load(f"rooms/{key}.json")["spots"]
                   if sp.get("actor","").startswith("lia")]
        for hr in range(24):
            count = sum(start<=hr<end if start<end else hr>=start or hr<end for start,end in windows)
            self.assertEqual(count,1,hr)

    def test_lia_and_her_dog_every_hour_of_the_week(self):
        rooms = compose_all_rooms()
        for day in range(7):
            for hr in range(24):
                here = [(r["key"], sp[4]) for r in rooms for i, sp in enumerate(r["spots"])
                        if (r["spot_days"].get(i) or 127) >> day & 1 and (sp[11] <= hr < sp[12] if sp[11] < sp[12] else hr >= sp[11] or hr < sp[12])]
                lia = [room for room, actor in here if str(actor).startswith("lia")]
                dog = [room for room, actor in here if str(actor).startswith("fuba")]
                self.assertEqual(len(lia), 1, (day, hr, lia))
                self.assertEqual(dog, lia, (day, hr))

    def test_cast_and_directions(self):
        cast = load("cast.json")
        for key in load("index.json"):
            for sp in load(f"rooms/{key}.json")["spots"]:
                if sp.get("route"):
                    self.assertEqual(len(set(cast[sp["actor"]]["cells"])),6)

    def test_invalid_cast_and_links(self):
        from build import validate_cw05,build_cast_and_cars
        rooms = compose_all_rooms()
        actors = build_cast_and_cars(read("direction.json"))[-1]
        data = read("sabado.json")
        crowds.install(data["nodes"])
        broken = {**actors,"nanda":(12,1,1)}
        with self.assertRaisesRegex(ValueError,"missing frames"):
            validate_cw05(rooms,data,broken)
        rooms[1]["doors"][0][4]="ghost"
        with self.assertRaisesRegex(ValueError,"unknown dest"):
            validate_cw05(rooms,data,actors)

    def test_mission_authoring(self):
        from atelier import quest, inspect
        from build import episode
        data = episode()
        self.assertIn("gol",inspect("padaria")["anchors"])
        self.assertNotIn("padaria",inspect("padaria")["anchors"])
        self.assertEqual(data["nodes"]["q_chiado_pista"]["otherwise"],"eletronica")
        self.assertEqual(data["nodes"]["npc_mauro"]["options"][0][2],"!voo")
        self.assertEqual(quest("fzero",["padaria.gol","eletronica.veloz"])["steps"][1]["at"],"veloz")
        with self.assertRaises(ValueError):
            quest("race",["padaria.padaria","eletronica.veloz"])

    def test_guard_map_edit(self):
        from atelier import edit
        room = load("rooms/padaria.json")
        with self.assertRaises(ValueError):
            edit(room,[dict(op="remove",id="pizzaria_mesa_96")])
        edit(room,[dict(op="move",id="padaria_vitrine_96",to=[8,8])])
        self.assertEqual(next(o["x"] for o in room["objects"] if o["prop_id"]=="padaria_vitrine_96"),8)

    def test_tuning_limits(self):
        from unittest.mock import patch
        from build import tuning
        t = tuning()
        with patch("build.read",return_value=dict(t,walk_frames=0)):
            with self.assertRaisesRegex(ValueError,"walk_frames"):
                tuning()

    def test_effects(self):
        import weather
        rain = dict(hours=[21,4],strength=3)
        room = dict(key="test",indoor=0,effects=dict(rain=rain,wind=2))
        self.assertEqual(weather.encode(room),(14,21,4))
        with self.assertRaises(ValueError):
            weather.encode(dict(room,indoor=1))
        with self.assertRaises(ValueError):
            weather.encode(dict(room,effects=dict(wind=8)))

    def test_code_backlog(self):
        from atelier import backlog
        self.assertEqual(len(backlog()),200)
        self.assertEqual(len(backlog("open"))+len(backlog("done")),200)
        self.assertIn(11,[t["id"] for t in backlog("done","P0","missões")])

    def test_graph(self):
        from missions import graph
        steps = load("missions/dupla.json")["steps"]
        self.assertEqual(graph(steps)["orders"],2)
        self.assertEqual(graph(load("missions/chiado.json")["steps"])["orders"],1)
        with self.assertRaisesRegex(ValueError,"cycle"):
            graph([dict(steps[0],after=["tempo"]),dict(steps[1],after=["mapa"]),steps[2]])
        with self.assertRaisesRegex(ValueError,"bypass"):
            graph(steps[:2]+[dict(steps[2],after=["mapa"])])
        with self.assertRaisesRegex(ValueError,"dependencies"):
            graph(steps[:2]+[dict(steps[2],after=["ghost"])])

    def test_batch_undo_conflict(self):
        from pathlib import Path
        from tempfile import TemporaryDirectory
        from atelier import edit
        from agent import encode
        from build import publish
        from batches import run
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            path = root/"tuning.json"
            path.write_bytes(b'{"walk_frames":6}')
            def batch(spec,apply=False,undo=False):
                return run(spec,root,root/"work",edit,encode,lambda changes,write:{},publish,apply,undo)
            spec = {"tuning":{"walk_frames":8}}
            original = path.read_bytes()
            preview = batch(spec)
            self.assertEqual(original,path.read_bytes())
            result = batch(spec,True)
            self.assertEqual(result["revision"],preview["revision"])
            saved = path.read_bytes()
            path.write_bytes(b'{"walk_frames":7}')
            with self.assertRaisesRegex(ValueError,"later edits"):
                batch(result["revision"],True,True)
            self.assertEqual(path.read_bytes(),b'{"walk_frames":7}')
            path.write_bytes(saved)
            batch(result["revision"],True,True)
            self.assertEqual(path.read_bytes(),original)

    def test_batch_write_failure(self):
        from pathlib import Path
        from tempfile import TemporaryDirectory
        from batches import commit
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            before = {"weather":b"a","tuning":b"b"}
            for name,data in before.items():
                (root/(name+".json")).write_bytes(data)
            def write(path,data):
                if path.stem=="tuning":
                    raise OSError("disk full")
                path.write_bytes(data)
            with self.assertRaises(OSError):
                commit(root,before,{"weather":b"c","tuning":b"d"},write)
            self.assertEqual((root/"weather.json").read_bytes(),b"a")

    def test_routine_lane_copy(self):
        from atelier import edit
        room = load("rooms/vila.json")
        edit(room,[{"op":"routine","id":"nanda","set":{"pace":2}},
                   {"op":"lane","index":0,"set":{"speed":3}}])
        self.assertEqual(room["lanes"][0]["speed"],3)
        self.assertEqual(next(s for s in room["spots"] if s.get("actor")=="nanda")["pace"],2)
        room = load("rooms/padaria.json")
        edit(room,[{"op":"copy","area":[14,11,1,1],"offset":[-5,0]}])
        self.assertEqual(room["objects"][-1]["x"],9)
        with self.assertRaises(ValueError):
            edit(room,[{"op":"copy","area":[2,11,1,1],"offset":[1,0]}])

    def test_authoring_schemas(self):
        try:
            import jsonschema
        except ImportError:
            self.skipTest("optional JSON Schema checker")
        jsonschema.validate(load("assets.json"),read("schemas/assets.schema.json"))
        for key in load("index.json"):
            jsonschema.validate(load(f"rooms/{key}.json"),read("schemas/room.schema.json"))


if __name__ == "__main__":
    unittest.main()
