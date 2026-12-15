"""Offline CW05 living-world pack tests. Run with python3 curator-world/test_episode.py."""
import struct
import unittest
import zlib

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
            edit(room,[dict(op="remove",id="mesa")])
        edit(room,[dict(op="move",id="quadro",to=[13,11])])
        self.assertEqual(next(o["x"] for o in room["objects"] if o["prop_id"]=="quadro"),13)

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
