import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import agent
import atelier
import batches
import build
import diagnostics
import discovery
import events
import missions
import release
import social
from composer import load, compose_all_rooms
from inventory import Ledger


class Systems(unittest.TestCase):
    def test_inventory(self):
        bag=Ledger(1,2)
        bag.stock("a","race","shop")
        bag.stock("b","race","shop")
        bag.reserve("a","me","quest",10,4)
        bag.cancel("quest")
        self.assertNotIn("reserve",bag.copies["a"])
        bag.reserve("a","me","quest",10,4)
        bag.expire(14)
        self.assertNotIn("reserve",bag.copies["a"])
        bag.reserve("a","me","quest",14,4)
        with self.assertRaises(ValueError):bag.rent("a","me","quest",15,2,3,"r")
        self.assertTrue(bag.rent("a","me","quest",15,2,1,"r"))
        self.assertFalse(bag.rent("a","me","quest",15,2,1,"r"))
        bag.reserve("b","me","quest",15,4)
        with self.assertRaises(ValueError):bag.rent("b","me","quest",16,2,1,"s")
        self.assertEqual(bag.balance,1)
        self.assertEqual(bag.copies["a"]["due"],2895)
        with self.assertRaises(ValueError):bag.give_back("a","me","fake")
        bag.give_back("a","me","shop")
        self.assertEqual(bag.reconcile([]),["a","b"])

    def test_events(self):
        sim=events.Simulation(groups={"park":["lia","nanda"]},holidays=[2])
        self.assertFalse(sim.working(2))
        self.assertTrue(sim.working(3))
        sim.schedule("first",sim.next_morning(),"note",["breakfast"],every=1440)
        sim.schedule("e1",5,"arrive",["park","lia"])
        sim.schedule("e2",5,"arrive",["park","nanda"])
        sim.schedule("chair",5,"seat",["wicker","lia",2])
        sim.schedule("meet",5,"meet",["lia","vila"])
        sim.schedule("leave",6,"leave",["vila"])
        sim.schedule("skip",8,"note",["skip"],room="vila")
        sim.advance(5)
        self.assertEqual([e["id"] for e in sim.history],["e1","e2","chair","meet","ready_park"])
        self.assertEqual(sim.seats["wicker"]["who"],"lia")
        sim.shift(1)
        sim.advance(6000)
        self.assertFalse(sim.seats)
        self.assertNotIn("skip",sim.completed)
        self.assertEqual(sim.history[-1]["at"],1921)
        self.assertEqual(len(sim.pending),1)
        sim.external=True
        now=sim.now
        sim.advance(500)
        self.assertEqual(sim.now,now)
        saved=json.loads(json.dumps(sim.snapshot()))
        restored=events.Simulation.restore(saved)
        self.assertFalse(restored.schedule("e1",now,"note",["duplicate"]))
        self.assertEqual(sim.forecast(4),restored.forecast(4))
        self.assertEqual(restored.friends["lia"]["last"],"vila")

    def test_trigger_and_bounds(self):
        sim=events.Simulation()
        sim.triggers={"loja":dict(count=2,event=dict(key="reward",kind="note",args=["reward"]))}
        for n in range(2):sim.schedule(str(n),n,"visit",["loja"])
        sim.advance(3)
        self.assertIn("reward",sim.completed)
        with self.assertRaises(ValueError):sim.schedule("bad",4,"rent",[1])
        sim.origin=("visit",["loja"])
        with self.assertRaises(ValueError):sim.schedule("recursive",4,"visit",["loja"])
        for i in range(sim.LIMIT):sim.schedule("x"+str(i),9,"note",["n"])
        with self.assertRaises(ValueError):sim.schedule("overflow",9,"note",["n"])

    def test_discovery(self):
        items={str(i):dict(id=str(i),series=str(i%3),genre=str(i%2),platform=str(i%2)) for i in range(6)}
        deck=discovery.Deck(items,23,{"0":2})
        picks=[deck.draw()["game"]["id"] for _ in range(6)]
        self.assertEqual(len(set(picks)),6)
        restored=discovery.Deck(items,23,{"0":2},state=json.loads(json.dumps(deck.state)))
        next_card=deck.draw()
        self.assertNotEqual(next_card["game"]["id"],picks[-1])
        self.assertEqual(next_card,restored.draw())
        deck.refused.update(items)
        self.assertIsNone(deck.draw())

    def test_catalog(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp)
            (root/"frogui/curator").mkdir(parents=True)
            path=root/"frogui/curator/catalog.tsv"
            path.write_text("id\ttitle\tplatform\tgenre\torig_path\tptbr_path\n"
                            "a\tCorrida\tsnes\tRace\ta\t\n"
                            "b\tCorrida (Rev 1)\tsnes\tRace\ta\tb\n"
                            "c\tNo ROM\tsnes\tRace\tmissing\t\n"
                            "d\tNo core\tsega\tRace\ta\t\n")
            for f in ("a","b"):(root/f).write_bytes(b"fixture")
            config=dict(root=tmp,platforms=["snes"],profile="user",save=True)
            picks=discovery.recommend(config,root)["picks"]
            self.assertEqual(picks[0]["game"]["id"],"b")
            self.assertTrue(picks[0]["game"]["pt"])
            with patch.object(discovery,"pool",side_effect=AssertionError):
                discovery.recommend(dict(config,profile="other"),root)
            self.assertEqual(len(list((root/"profiles").glob("*"))),2)
            alt=dict(config,platforms=["sega","snes"],cores={"sega":str(root/"absent"),"snes":str(root/"b")})
            self.assertEqual(discovery.recommend(alt,root)["picks"][0]["game"]["platform"],"snes")

    def test_identity_coverage_and_shifts(self):
        ids=social.identities()
        self.assertGreater(ids["teo_mk"],32)
        self.assertFalse(any(not i for i in ids.values()))
        self.assertEqual(ids["lia"],ids["lia_play"])
        rooms=compose_all_rooms()
        schedule=social.schedules(rooms)
        self.assertEqual([schedule[ids["bira"],h] for h in (9,12,18)],["csu_liga","csu_radio","csu_final"])
        self.assertNotIn((ids["bira"],23),schedule)
        data=social.profiles(build.episode(rooms)["nodes"])
        self.assertEqual(len(data),256*8)
        self.assertEqual(data[ids["teo_mk"]*8+6],ids["juninho"])
        self.assertEqual(data[ids["bira"]*8+6],ids["teo_mk"])

    def test_dialogue_above_byte_limit(self):
        import struct
        nodes=list(build.episode()["nodes"])
        read=social.load
        def fixture(path):
            data=read(path)
            if path=="friends.json":
                data["juninho"]["repeat"]=[nodes[-1]]
                data["juninho"]["invite"]["speaker"]=nodes[-1]
            return data
        with patch.object(social,"load",fixture):
            uid=social.identities()["juninho"]
            self.assertGreater(len(nodes),255)
            self.assertEqual(struct.unpack_from("<H",social.brains(nodes),14*uid)[0],len(nodes))
            keys=list(build.read("sabado.json")["games"])
            self.assertEqual(struct.unpack_from("<H",social.invitations(keys,keys,nodes),6*uid+4)[0],len(nodes))

    def test_case_roles_resolved_by_name(self):
        rooms=compose_all_rooms()
        first=social.cases(rooms,build.CW_ROOMS)
        i=next(i for i,r in enumerate(rooms) if r["key"]=="csu_liga")
        rooms[i]["spots"].reverse()
        other=social.cases(rooms,build.CW_ROOMS)
        self.assertEqual(first[i*4],other[i*4])
        self.assertNotEqual(first[i*4+1],other[i*4+1])
        rooms[i]["spots"].pop(other[i*4+2])
        with self.assertRaisesRegex(ValueError,"expected one witness"):
            social.cases(rooms,build.CW_ROOMS)

    def test_social(self):
        rooms=compose_all_rooms()
        schedule=social.schedules(rooms)
        ids=social.identities()
        for h in range(24):
            self.assertIn((ids["lia"],h),schedule)
        self.assertEqual(schedule[ids["juninho"],10],"vila")
        self.assertEqual(schedule[ids["juninho"],11],"mercado")
        self.assertEqual(schedule[ids["juninho"],15],"lia")
        self.assertFalse(any(diagnostics.islands(r) for r in rooms))
        with self.assertRaisesRegex(ValueError,"at .*h in"):
            social.schedules(rooms+[rooms[0]])

    def test_simulation_and_graph(self):
        spec=dict(minutes=1,events=[dict(key="cue",kind="activity",args=["walk",4],at=0)])
        self.assertEqual(events.simulate(spec),events.simulate(spec))
        steps=[dict(id="a"),dict(id="b",after=[]),dict(id="end",any=["a","b"])]
        self.assertEqual(missions.graph(steps)["orders"],4)
        data=dict(nodes={"start":dict(requires=["a","b"],any_of=True,otherwise="locked",
                        options=[["","","!race"]],reward_if=dict(flag="a",game="voo")),
                         "locked":dict(options=[])})
        self.assertEqual(diagnostics.trace(data,"start",[])[0]["enter"],"locked")
        for flag,game in [("a","voo"),("b","race")]:
            self.assertEqual(diagnostics.trace(data,"start",[0],[flag])[-1]["destination"],"!"+game)
        with self.assertRaises(ValueError):diagnostics.render(dict(who="x",pt="{a}",en="b"),{})
        self.assertEqual(diagnostics.minimize([1,2,3],lambda x:2 in x),[2])

    def test_recover(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp)
            (root/"tuning.json").write_text("after")
            (root/"pending.json").write_text(json.dumps(dict(before={"tuning":"before"},after={"tuning":"after"})))
            with batches.locked(root,root.parent/root.name,build.publish):
                pass
            batches.recover(root,root,build.publish)
            self.assertEqual((root/"tuning.json").read_text(),"before")
            with self.assertRaisesRegex(ValueError,"Revision changed"):
                (root/"tuning.json").write_text('{"walk_frames":6}')
                batches.run({"tuning":{"walk_frames":7}},root,root,atelier.edit,agent.encode,
                            lambda a,b:{},build.publish,True,expected="bad")

    def test_names_and_validation(self):
        import composer,fields
        aliases={"loja":"rebobina"}
        with patch.object(composer,"load",side_effect=lambda name:aliases if name=="aliases.json" else load(name)):
            rooms={r["key"]:r for r in composer.named_rooms()}
            self.assertIn("rebobina",[obj["link"][0] for obj in rooms["vila"]["objects"] if "link" in obj])
            self.assertEqual(rooms["rebobina"]["doors"][0]["to"],"vila")
            self.assertEqual(composer.room_id("rebobina"),"loja")
        with tempfile.TemporaryDirectory() as tmp:
            path=Path(tmp)/"tuning.json"
            path.write_text('{\n"walk_framse":4}')
            with self.assertRaisesRegex(ValueError,"tuning.json:2"):
                fields.validate(path,json.loads(path.read_text()))

    def test_exit(self):
        data=dict(nodes={"a":dict(on_exit="left",options=[["","","b"]]),
                         "b":dict(options=[])})
        trace=diagnostics.trace(data,"a",[0])
        self.assertFalse(trace[0]["flags"])
        self.assertEqual(trace[-1]["flags"],["left"])

    def test_busy_studio(self):
        import studio_install
        from unittest.mock import MagicMock
        server=MagicMock()
        server.__enter__.return_value.read.return_value=json.dumps({"roots":[{"path":"/tmp/r36hd_sd"}]})
        with patch.object(studio_install,"urlopen",return_value=server), \
             patch.object(studio_install.subprocess,"check_output",return_value="LISTEN ESTABLISHED"):
            with self.assertRaises(ValueError):studio_install.idle(Path("/tmp/r36hd_sd").resolve())

    def test_release_guards(self):
        with self.assertRaises(ValueError):release.stage({"rom.sfc":Path("rom.sfc")},Path("."))
        with self.assertRaises(ValueError):release.chunks(b"bad"*32)


if __name__=="__main__":
    unittest.main()
