"""Offline game and conversation diagnostics for agents."""
from collections import defaultdict
from string import Formatter
import hashlib
from pathlib import Path
from composer import check, load


def render(node,bindings):
    result=dict(node)
    fields=lambda text: sorted(key for _,key,_,_ in Formatter().parse(text) if key is not None)
    keys=fields(node["pt"])
    check(keys==fields(node["en"]) and all(k in bindings and k.isidentifier() for k in keys),
          f"Translation mismatch for {node['who']}")
    for lang in ("pt","en"):
        result[lang]=node[lang].format(**{k:bindings[k][lang] for k in keys})
    return result


def trace(data,start,choices,flags=()):
    flags=set(flags)
    events=[]
    seen=set()
    key=start
    while True:
        node=data["nodes"][key]
        condition=node.get("requires",[])
        needs={condition} if isinstance(condition,str) else set(condition)
        ready=bool(needs & flags) if node.get("any_of") else needs<=flags
        if not ready:
            check(key not in seen,"Conditional cycle")
            seen.add(key)
            key=node["otherwise"]
            continue
        seen.clear()
        if "grant" in node:flags.add(node["grant"])
        events.append(dict(enter=key,flags=sorted(flags)))
        if not choices: break
        index,*choices=choices
        check(type(index) is int and 0<=index<len(node["options"]),key)
        dest=node["options"][index][2]
        if dest.startswith("!") and node.get("reward_if",{}).get("flag") in flags:
            dest="!"+node["reward_if"]["game"]
        if "on_exit" in node:flags.add(node["on_exit"])
        events.append(dict(exit=key,choice=index,destination=dest))
        if dest.startswith(("!","?","@")):break
        key=dest.split(":")[-1]
    return events


def dialogues(data,roots):
    nodes=data["nodes"]
    edges=defaultdict(set)
    done=set()
    depth=0
    for key,node in nodes.items():
        if not node["options"]: done.add(key)
        for _,_,dest in node["options"]:
            if dest.startswith(("!","?","@")):done.add(key)
            else: edges[key].add(dest.split(":")[-1])
        chain=set()
        k=key
        while "otherwise" in nodes[k]:
            check(k not in chain,f"Cycle {key}")
            chain.add(k)
            edges[k].add(nodes[k]["otherwise"])
            k=nodes[k]["otherwise"]
        depth=max(depth,len(chain))
        check(edges[key]<=nodes.keys(),f"Missing target for {key}")
    reached=set()
    stack=list(roots)
    while stack:
        k=stack.pop()
        if k in reached:continue
        reached.add(k)
        stack.extend(edges[k])
    while True:
        old=len(done)
        done.update(k for k,targets in edges.items() if targets&done)
        if old==len(done):break
    return dict(orphan=sorted(nodes.keys()-reached),dead_ends=sorted(reached-done),max_conditions=depth)


def islands(room):
    cells={(x,y) for y,row in enumerate(room["floor"]) for x,v in enumerate(row) if v}
    exits={(x,y) for a,b,w,h,*_ in room["doors"] for x in range(a,a+w) for y in range(b,b+h)}
    stranded=[]
    while cells:
        first=min(cells)
        todo=[first]
        accessible=False
        count=0
        while todo:
            x,y=todo.pop()
            if (x,y) in exits:accessible=True
            if (x,y) not in cells:continue
            cells.remove((x,y))
            count+=1
            todo.extend(((x+1,y),(x-1,y),(x,y+1),(x,y-1)))
        if not accessible:stranded.append((first,count))
    return stranded


def manifest(root):
    import agent
    inputs=[root/k for k in ("direction.json","sabado.json","ids.json","music.json")]
    inputs+=sorted((root/"world").rglob("*.json"))
    inputs+=[root/"assets"/path for path in agent.sources().values()]
    inputs.append(root.parent/"curator-data/catalog.tsv")
    return {str(p.relative_to(root.parent)):hashlib.sha256(p.read_bytes()).hexdigest() for p in inputs}


def audit():
    import build,composer
    rooms=composer.compose_all_rooms()
    data=build.episode(rooms)
    roots={k for room in rooms for spot in room["spots"] for k in spot[9]}
    for rule in load("friends.json").values():
        roots.update(rule.get("repeat",[]))
        roots.update(rule[k] for k in ("reunion","rain") if k in rule)
    costs={}
    for room in rooms:
        overlays={id(o["image"]):o for o in room["overlays"]}
        costs[room["key"]]=dict(terrain=len(build.terrain(room["bg"])),
            layers=sum(512+o["w"]*o["h"]+(o["w"]*o["h"])%2 for o in overlays.values()),
            interactions=len(room["spots"]),islands=islands(room))
    from release import chunks
    parts=chunks(build.compile_world())
    chapters={"sabado":sum(len(v) for k,v in parts.items() if k.isdigit()),
              "shared":len(parts["header"]),"insert":len(parts["reel"])}
    return dict(dialogue=dialogues(data,roots),rooms=costs,inputs=manifest(build.ROOT),
                chapter_bytes=chapters,
                resident_cost=dict(frame_bytes=512+64*80,spot_bytes=36,
                    spare_frames=build.CW_SPRITES-18-sum(len(sp["cells"]) for sp in load("cast.json").values())))


def minimize(inputs, fails):
    check(fails(inputs),"Trace does not fail")
    n=max(1,len(inputs)//2)
    while n:
        i=0
        while i<len(inputs):
            smaller=inputs[:i]+inputs[i+n:]
            if fails(smaller):inputs=smaller
            else:i+=n
        n//=2
    return inputs
