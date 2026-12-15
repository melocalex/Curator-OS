"""Offline authoring. Inspect anchors, scaffold a quest, brief an artist, or validate a change."""
import argparse
import json
import os
import re
import shutil
import tempfile
from pathlib import Path
from unittest.mock import patch

from PIL import Image
import batches
import agent
import build
import composer
import missions
from composer import check, load
from missions import identifier

ROOT = build.ROOT


def inspect(key):
    key=composer.room_id(identifier(key))
    room = load(f"rooms/{key}.json")
    targets = room["spots"] + [o["interaction"] for o in room["objects"] if "interaction" in o]
    used = {(composer.room_id(s["room"]),s["at"]) for p in (composer.WORLD/"missions").glob("*.json")
            for s in load("missions/"+p.name)["steps"]}
    guests = [(name,sp) for name,sp in composer.residents() if composer.room_id(sp["room"])==key]
    return dict(residents=[name for name,sp in guests],room=load("aliases.json").get(key,key), bounds=room["bounds"], weather=room.get("weather","inside" if room["indoor"] else "street"),
                anchors=[s["nodes"][0] for s in targets if len(s["nodes"]) == 1 and (key,s["nodes"][0]) not in used]+["npc_"+name for name,sp in guests if (key,"npc_"+name) not in used],
                objects=[[o["prop_id"], o["x"], o["y"]] for o in room["objects"]],
                actors=[[s["actor"],s["x"],s["y"]] for s in room["spots"] if s.get("actor")],
                games=build.read("sabado.json")["games"])


def quest(game, route):
    check(game in build.read("sabado.json")["games"] and len(route)>=2, "Use a game alias and two or more stops")
    steps = []
    for n, target in enumerate(route):
        room, at = target.split(".")
        check(inspect(room)["anchors"].count(at)==1, f"Unknown or ambiguous stop {target}")
        step = dict(id=f"part{n+1}",room=room,at=at,pt="",en="")
        if n+1 < len(route):
            step["hint"] = dict(pt="", en="")
        steps.append(step)
    return dict(game=game, steps=steps)


def brief(kind, key, subject, width, height):
    filename = identifier(key)+".png"
    check(1 <= width <= 20 and 1 <= height <= 480, "Invalid dimensions")
    if kind == "prop":
        layout = dict(sheet=filename,size=[width*32,height],anchor_x=0,anchor_y=height,
                      solid_rects=[[0,0,width,1]],y_sort_offset=0)
        prompt = f"One isolated object. Transparent PNG, open holes, no ground shadow. Front view from slightly above. Fit {width*32} by {height} px. Feet on bottom edge."
    elif kind == "room":
        layout = dict(sheet=filename,mode="stretch")
        prompt = "Opaque 4:3 cutaway room, 640x480. Back wall ends near y=175. Side walls 32px. Bottom center exit x=288..351. Quiet floor. No people, furniture or UI."
    else:
        layout = dict(sheet=filename,grid=1,cells=[0],height=min(height,61),portrait=0)
        prompt = f"Single idle resident, front facing, full body including shoes, transparent background, no shadows. Readable at {layout['height']} px."
    return dict(kind=kind,id=key,layout=layout,prompt=" ".join([build.read("direction.json")["art_direction"],subject,prompt]))


def asset(job, png):
    key = identifier(job["id"])
    kind = job["kind"]
    table = {"room":"tiles","npc":"cast","prop":"assets"}[kind]
    layout = job["layout"]
    check(layout["sheet"] == key+".png", "Use one new sheet per asset")
    catalog = load(table+".json")
    check(key not in catalog and not (ROOT/"assets"/layout["sheet"]).exists(), "Already exists. Use agent.py review.")
    with Image.open(png) as im:
        check(im.format=="PNG", "Expected PNG")
        alpha = im.convert("RGBA").getchannel("A").getextrema()
        if kind == "room":
            check(alpha==(255,255) and im.width*3==im.height*4, "Need opaque 4:3 room")
        else:
            check(alpha[0]<32 and alpha[1]>224, "Need real alpha")
    catalog[key] = layout
    return {"assets/"+layout["sheet"]:png.read_bytes(), "world/"+table+".json":agent.encode(catalog)}


def edit(room, operations):
    for op in operations:
        action = op["op"]
        if action in ("move","remove","actor","routine"):
            field, collection = ("actor","spots") if action in ("actor","routine") else ("prop_id","objects")
            matches = [o for o in room[collection] if o.get(field)==op["id"] and
                       ("from" not in op or [o["x"],o["y"]]==op["from"])]
            check(len(matches)==1, f"Unknown or ambiguous object, specify from in {op}")
            obj = matches[0]
            if action=="routine":
                settings = op["set"]
                check(set(settings) <= {"hours","motion","route","pace","facing"}, "Unknown routine field")
                obj.update(settings)
            elif action=="remove":
                check(not ("link" in obj or "interaction" in obj), "Cannot remove a door or interaction")
                room[collection].remove(obj)
            else:
                obj["x"],obj["y"] = op["to"]
        elif action=="place":
            x,y = op["at"]
            room["objects"].append(dict(prop_id=op["id"],x=x,y=y))
        elif action=="lane":
            idx = op["index"]
            check(type(idx) is int and 0<=idx<len(room["lanes"]), "Unknown lane")
            check(set(op["set"]) <= {"y","direction","speed","cars","closed"}, "Unknown lane field")
            room["lanes"][idx].update(op["set"])
        elif action=="copy":
            x,y,w,h = op["area"]
            dx,dy = op["offset"]
            selected = [o for o in room["objects"] if x<=o["x"]<x+w and y<=o["y"]<y+h]
            check(selected and all("interaction" not in o and "link" not in o for o in selected),
                  "Select only noninteractive objects")
            for o in selected:
                room["objects"].append(dict(o,x=o["x"]+dx,y=o["y"]+dy))
        elif action=="door":
            check(composer.room_id(op["to"]) in load("index.json"),"Unknown destination")
            room["doors"].append(dict(area=op["area"],to=op["to"],arrival=op["arrival"]))
        elif action=="extend":
            dx,dy=op["by"]
            check(dx>=0 and dy>=0 and room["w"]+32*dx<=1280 and room["h"]+32*dy<=960,"Map size")
            room["w"]+=32*dx
            room["h"]+=32*dy
            room["bounds"][2]+=dx
            room["bounds"][3]+=dy
            room["ground"][0][3]+=dx
            room["ground"][0][4]+=dy
        elif action=="paint":
            room["ground"].append([op["id"],*op["area"]])
        elif action=="weather":
            room["weather"] = op["id"]
            room["effects"] = op.get("effects",{})
        else:
            raise ValueError(f"Unknown map operation {action}")
    return room


def stage(changes, apply):
    """Compile an isolated copy. Only publish validated files with unchanged originals."""
    originals = {p:(ROOT/p).read_bytes() if (ROOT/p).exists() else None for p in changes}
    with tempfile.TemporaryDirectory(dir=agent.WORK) as tmp:
        root = Path(tmp)/"episode"
        root.mkdir()
        (root.parent/"curator-data").symlink_to(ROOT.parent/"curator-data")
        for filename in ("direction.json","music.json","sabado.json","ids.json"):
            shutil.copy(ROOT/filename,root/filename)
        for folder in ("world","assets"):
            shutil.copytree(ROOT/folder,root/folder,copy_function=os.link)
        for name, content in changes.items():
            build.publish(root/name,content)
        with patch.object(build,"ROOT",root), patch.object(composer,"ROOT",root), \
             patch.object(composer,"WORLD",root/"world"), patch.object(missions,"WORLD",root/"world"):
            blob = build.compile_world()
        composer.sheet.cache_clear()
    if apply:
        for p,old in originals.items():
            check(((ROOT/p).read_bytes() if (ROOT/p).exists() else None)==old, f"{p} changed while validating")
        for name,content in changes.items():
            build.publish(ROOT/name,content)
    return dict(applied=apply, files=list(changes), sha256=agent.digest(blob))


def backlog(status=None, priority=None, group=None):
    tasks = []
    for line in (ROOT/"ENGINE-200.md").read_text().splitlines():
        if line.startswith("## "):
            rank, module, path = line[3:].split(" · ")
        match = re.fullmatch(r"- \[([ x])\] (\d{3}) (.+)",line)
        if match:
            mark,number,title = match.groups()
            tasks.append(dict(id=int(number),title=title,priority=rank,module=module,
                              path=path.strip("`"),status="done" if mark=="x" else "open"))
    check([t["id"] for t in tasks]==list(range(1,201)), "Missing or reordered ENGINE-200 ID")
    return [t for t in tasks if (not status or t["status"]==status)
            and (not priority or t["priority"]==priority)
            and (not group or t["module"].casefold()==group.casefold())]


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    commands = cli.add_subparsers(dest="action",required=True)
    for action in ("simulate","recommend","trace"):
        commands.add_parser(action).add_argument("file",type=Path)
    rename=commands.add_parser("rename")
    rename.add_argument("old")
    rename.add_argument("new")
    rename.add_argument("--apply",action="store_true")
    commands.add_parser("audit")
    commands.add_parser("uses").add_argument("prop")
    tasks = commands.add_parser("backlog")
    tasks.add_argument("--status",choices=["done","open"])
    tasks.add_argument("--priority",choices=["P0","P1","P2"])
    tasks.add_argument("--group")
    commands.add_parser("graph").add_argument("quest")
    for action in ("batch","undo"):
        cmd = commands.add_parser(action)
        cmd.add_argument("input")
        cmd.add_argument("--expected")
        cmd.add_argument("--apply",action="store_true")
    commands.add_parser("inspect").add_argument("room")
    npc = commands.add_parser("npc")
    npc.add_argument("room")
    npc.add_argument("actor")
    npc.add_argument("x",type=int)
    npc.add_argument("y",type=int)
    q = commands.add_parser("quest")
    q.add_argument("game")
    q.add_argument("route",nargs="+")
    b = commands.add_parser("brief")
    b.add_argument("kind",choices=["npc","room","prop"])
    b.add_argument("id")
    b.add_argument("subject")
    b.add_argument("--width",type=int,default=2,help="tiles")
    b.add_argument("--height",type=int,default=56,help="pixels")
    for action in ("map","import-room","import-art","import-quest","import-npc"):
        sub = commands.add_parser(action)
        if action=="map":
            sub.add_argument("room")
        sub.add_argument("file",type=Path)
        if action=="import-art":
            sub.add_argument("png",type=Path)
        sub.add_argument("--apply",action="store_true")
    args = cli.parse_args()
    if args.action=="rename":
        with batches.locked(composer.WORLD,agent.WORK,build.publish):
            aliases=load("aliases.json")
            key=composer.room_id(identifier(args.old))
            check(key in load("index.json") and key not in aliases,"Unknown or already renamed room")
            aliases[key]=identifier(args.new)
            return stage({"world/aliases.json":agent.encode(aliases)},args.apply)
    if args.action=="simulate":
        from events import simulate
        return simulate(json.loads(args.file.read_text()))
    if args.action=="recommend":
        from discovery import recommend
        return recommend(json.loads(args.file.read_text()),agent.WORK)
    if args.action=="uses":
        return [k for k in load("index.json") if any(o["prop_id"]==args.prop for o in load("rooms/"+k+".json")["objects"])]
    if args.action in ("audit","trace"):
        import diagnostics
        if args.action=="trace": return diagnostics.trace(build.episode(),**json.loads(args.file.read_text()))
        return diagnostics.audit()
    if args.action=="backlog":
        return backlog(args.status,args.priority,args.group)
    if args.action=="graph":
        return missions.graph(load(f"missions/{identifier(args.quest)}.json")["steps"])
    if args.action in ("batch","undo"):
        undo = args.action=="undo"
        spec = args.input if undo else json.loads(Path(args.input).read_text())
        return batches.run(spec,composer.WORLD,agent.WORK,edit,agent.encode,stage,build.publish,args.apply,undo,args.expected)
    if args.action=="inspect":
        return inspect(args.room)
    if args.action=="npc":
        check(composer.room_id(args.room) in load("index.json") and args.actor in load("cast.json"), "Unknown room or actor")
        return dict(room=args.room,actor=args.actor,x=args.x,y=args.y,label="",hours=[0,24],pt="",en="")
    if args.action=="quest":
        return quest(args.game,args.route)
    if args.action=="brief":
        return brief(args.kind,args.id,args.subject,args.width,args.height)
    with batches.locked(composer.WORLD,agent.WORK,build.publish):
        return import_file(args)


def import_file(args):
    obj = json.loads(args.file.read_text())
    if args.action=="import-art":
        changes = asset(obj,args.png)
    elif args.action in ("import-quest","import-npc"):
        folder = "missions" if args.action=="import-quest" else "residents"
        name = f"world/{folder}/"+identifier(args.file.stem)+".json"
        check(not (ROOT/name).exists(), "File exists. Edit its source file.")
        changes = {name:agent.encode(obj)}
    else:
        key = composer.room_id(identifier(args.room if args.action=="map" else obj["key"]))
        check(key in load("index.json"), "Unknown room")
        filename = f"rooms/{key}.json"
        if args.action=="import-room":obj["key"]=key
        if args.action=="map":
            obj = edit(load(filename),obj)
        changes = {"world/"+filename:agent.encode(obj)}
    agent.WORK.mkdir(parents=True,exist_ok=True)
    return stage(changes,args.apply)


if __name__=="__main__":
    try:
        print(agent.encode(main()).decode(),end="")
    except (ValueError,KeyError,TypeError,OSError) as exc:
        raise SystemExit(f"Atelier: {exc}")
