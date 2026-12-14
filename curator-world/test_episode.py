"""Offline content/pack tests. Run with python3 curator-world/test_episode.py."""
import csv
import json
import struct
import unittest
import zlib

from build import ROOT, compile_world, walkable


class Saturday(unittest.TestCase):
    def setUp(self):
        self.data = json.loads((ROOT / "sabado.json").read_text(encoding="utf8"))

    def test_pack_layout_and_checksums(self):
        blob = compile_world(self.data)
        magic, size, checksum = struct.unpack_from("<4sII", blob)
        self.assertEqual((magic, size), (b"CW01", 202920))
        meta = blob[12:12+size]
        self.assertEqual(zlib.crc32(meta), checksum)
        start = 12 + size
        for i in range(5):
            end = start + (153600 if i else 240000)
            expected, = struct.unpack_from("<I", meta, 182272 + 544*i + 4)
            self.assertEqual(zlib.crc32(blob[start:end]), expected)
            start = end
        self.assertEqual(start, len(blob))

    def test_reachable_paths_and_catalog(self):
        nodes = self.data["nodes"]
        maps = self.data["maps"]
        with (ROOT.parent / "curator-data/catalog.tsv").open(encoding="utf8") as f:
            ids = {row["id"] for row in csv.DictReader(f, delimiter="\t")}
        self.assertLessEqual(set(self.data["games"].values()), ids)
        # Each door leads back to the square and all spots are reachable on foot.
        self.assertEqual({d[2] for d in maps["vila"]["doors"]}, set(maps)-{"vila"})
        for name, m in maps.items():
            walkable(m)
            if name != "vila":
                self.assertIn("vila", {d[2] for d in m["doors"]})
        stages, seen, launches = {0}, set(), set()
        for stage in range(4):
            self.assertIn(stage, stages)
            todo = [s[4 if len(s)==5 else 4+stage] for m in maps.values() for s in m["spots"]]
            visited = set()
            while todo:
                key = todo.pop()
                if key in visited:
                    continue
                visited.add(key)
                seen.add(key)
                n = nodes[key]
                self.assertTrue(n["pt"] and n["en"])
                for pt, en, target in n["options"]:
                    self.assertTrue(pt and en)
                    if target.startswith("+"):
                        stages.add(int(target[1]))
                        todo.append(target[3:])
                    elif target.startswith("!"):
                        launches.add(target[1:])
                    elif not target.startswith("?"):
                        todo.append(target)
        self.assertEqual(seen, set(nodes))
        self.assertEqual(launches, set(self.data["games"]))

    def test_closed_door_is_rejected(self):
        m = self.data["maps"]["loja"]
        m["solid"].append([10, 12, 10, 12])
        with self.assertRaisesRegex(ValueError, "Unreachable"):
            walkable(m)


if __name__ == "__main__":
    unittest.main()
