"""Compile stable resident identities, schedules and dialogue rules."""
import struct
from composer import check, load, residents

def active(start,end,hour):
    return start <= hour < end if start < end else hour >= start or hour < end

def identities():
    cast = list(load("cast.json"))
    # build.compile_world enforces the append-only cast ledger.
    check(len(cast)<=255,"CW05 supports 255 named identities")
    result = {name:i+1 for i,name in enumerate(cast)}
    rules = load("friends.json")
    used = set()
    for name, rule in rules.items():
        check(name in result and result[name] > 0 and set(rule)<={"repeat","reunion","rain","cooldown","aliases","days","rain_stop","invite"},name)
        for alias in rule.get("aliases",[]):
            check(alias in result and alias not in used and alias not in rules,alias)
            used.add(alias)
            result[alias]=result[name]
    return result

def schedules(rooms):
    ids = identities()
    seen, days = {}, {}
    for room in rooms:
        for i, spot in enumerate(room["spots"]):
            if not spot[4]:
                continue
            mine = room["spot_days"].get(i) or 127
            for hour in range(24):
                if active(spot[11],spot[12],hour):
                    key = (ids[spot[4]] or spot[4]), hour
                    check(not days.get(key,0) & mine, f"{spot[4]} at {hour}h in {seen.get(key)} and {room['key']}")
                    days[key] = days.get(key,0) | mine
                    seen.setdefault(key, room["key"])
    return seen

def brains(nodes):
    ids = identities()
    out = bytearray(256*14)
    for name,rule in load("friends.json").items():
        repeat = rule.get("repeat",[])
        check(len(repeat)<=3 and len(repeat)==len(set(repeat)),name)
        replies = repeat+[None]*(3-len(repeat))+[rule.get("reunion"),rule.get("rain")]
        days = rule.get("days",list(range(7)))
        check(days and all(type(d)==int and 0<=d<7 for d in days),name)
        idx = ids[name]*14
        out[idx:idx+14] = struct.pack("<5H3Bx",*[nodes.index(n)+1 if n else 0 for n in replies],*
                               [rule.get("cooldown",20),sum(1<<d for d in set(days)) | (128 if rule.get("rain_stop") else 0),len(repeat)])
    return out

def zones(room):
    for zone in room.get("zones",[]):
        check(set(zone)<={"area","no_bike","shelter"},zone)
        x,y,w,h = zone["area"]
        check(0<=x<x+w<=room["w"]//32 and 0<=y<y+h<=room["h"]//32,zone)
        bits = (4 if zone.get("no_bike") else 0)|(8 if zone.get("shelter") else 0)
        for row in range(y,y+h):
            for col in range(x,x+w):
                yield row*40+col,bits

def invitations(games, shelf, nodes):
    """One invitation per resident. References use the locked catalog slots."""
    ids=identities()
    out=bytearray(256*6)
    for name,rule in load("friends.json").items():
        if "invite" not in rule:continue
        spec=rule["invite"]
        check(isinstance(spec,dict) and set(spec)=={"game","visits","hours","speaker"},name)
        check(spec["game"] in shelf and spec["speaker"] in nodes,name)
        for field,limit in (("hours",72),("visits",20)):
            check(type(spec[field]) is int and 1<=spec[field]<=limit,name+"."+field)
        offset=6*ids[name]
        out[offset:offset+6]=struct.pack("<4BH",games.index(spec["game"])+1,spec["visits"],
                                   spec["hours"],0,nodes.index(spec["speaker"])+1)
    return out


def cases(rooms, capacity):
    """Resolve scene-local roles after composition. Only the case ID is saved."""
    spec = load("cases.json")
    blob = bytearray(capacity*4)
    seen = set()
    for i,room in enumerate(rooms):
        key = room["key"]
        if key not in spec:
            continue
        row = spec[key]
        cid = row["id"]
        check(1 <= cid <= 48 and cid not in seen and 0 <= row["reward"] <= 255, key)
        seen.add(cid)
        witnesses = [j for j,s in enumerate(room["spots"]) if s[4]==row["witness"] and len(s[9])>=2]
        clues = [j for j,s in enumerate(room["spots"]) if not s[4] and row["evidence"] in s[9]]
        check(len(witnesses)==len(clues)==1, key+": expected one witness and one clue")
        blob[i*4:i*4+4] = bytes([cid,witnesses[0],clues[0],row["reward"]])
    check(len(seen)==len(spec), "Unknown case room")
    return blob


def profiles(nodes):
    """Compile native preferences, personality and one directed social tie per actor."""
    config = load("profiles.json")
    ids = identities()
    people = config["people"].copy()
    for key,resident in residents():
        if "profile" in resident:
            name=resident["actor"]
            check(name not in people, key+": duplicate profile")
            people[name]=resident["profile"]
    check(len({ids.get(k) for k in people})==len(people),"Duplicate profile for aliases")
    check(set(people)<=set(ids), "Unknown profile actor")
    cases = {v["witness"]:key for key,v in load("cases.json").items()}
    blob = bytearray(256*8)
    defined = {ids[k] for k in people}
    for name,idx in ids.items():
        if name not in people and idx in defined:
            continue
        row = people.get(name,{})
        check(set(row)<={"style","games","contact"},name)
        style = config["styles"][row.get("style","collector" if name in cases else "neighbor")]
        games = list(row.get("games",style["games"]))
        if name in cases and "games" not in row:
            action = nodes[cases[name]+"_fim"]["options"][0][2]
            check(action.startswith("@badge"),name)
            games = list(dict.fromkeys([int(action[6:])]+games))[:3]
        check(len(set(games))==len(games)==3 and all(type(g)==int and 0<=g<20 for g in games), name)
        traits = [style[k] for k in ("social","competitive","curiosity")]
        check(all(type(v)==int and 0<=v<=100 for v in traits),name)
        contact = ids[row["contact"]] if "contact" in row else 0
        check(contact!=idx,name)
        kind = list(config["styles"]).index(row.get("style","collector" if name in cases else "neighbor"))+1
        blob[idx*8:idx*8+8] = bytes(games+traits+[contact,kind])
    return blob


def describe(actor=None,hour=12):
    """Report the settings actually compiled for a schedule. No invented save state."""
    from build import episode, CW_ROOMS
    from composer import compose_all_rooms
    rooms=compose_all_rooms()
    ids=identities()
    schedules(rooms)
    cases(rooms,CW_ROOMS)
    raw=profiles(episode(rooms)["nodes"])
    slots=[(r["key"],s) for r in rooms for s in r["spots"] if s[4]]
    if not actor:
        return dict(rooms=len(rooms),appearances=len(slots),unique=len(set(ids.values())),
                    identities_missing=sum(not ids[s[4]] for _,s in slots),
                    contacts=sum(bool(v) for v in raw[6::8]),
                    routes=sum(bool(s[7]) for _,s in slots),
                    scheduled=sum(s[11:13]!=[0,24] for _,s in slots),
                    cases=len(load("cases.json")))
    check(actor in ids,"Unknown actor "+actor)
    idx=ids[actor]
    data=raw[idx*8:idx*8+8]
    rules=next((v for k,v in load("friends.json").items() if ids[k]==idx),{})
    return dict(identity=idx,actor=actor,games=list(data[:3]),social=data[3],competitive=data[4],
                curiosity=data[5],contact=next((k for k,v in ids.items() if v==data[6]),None),
                rules=rules,hour=hour,
                shifts=[dict(room=key,actor=s[4],hours=s[11:13],in_hour_window=active(s[11],s[12],hour),
                             waypoints=s[7],nodes=s[9]) for key,s in slots if ids[s[4]]==idx])


def inspect_save(raw, identity):
    """Read V8 only. Never open a world or write to the save directory."""
    import zlib
    check(len(raw)==9976 and struct.unpack_from("<I",raw,4)[0]==8, "Expected a CW05 V8 save")
    check(zlib.crc32(raw[:-4])==struct.unpack_from("<I",raw,len(raw)-4)[0],"Save checksum mismatch")
    check(0<identity<=255,"Invalid resident")
    offset=3608  # Of life in CwSave
    node,speaker,last,played,cycle,when,news,origin,br,jp,us=struct.unpack_from("<HBBIII5B",raw,offset)
    last_node,visits,trust,rivalry,topic,source,favorite,chat,shared=struct.unpack_from(
        "<H6BII",raw,offset+24+16*identity)
    clock,day=struct.unpack_from("<2I",raw,8)
    now=day*1440+(clock&65535)
    def games(mask):
        return [i for i in range(20) if mask&(1<<i)]
    return dict(save_version=8,minute=now,conversation=node,speaker=speaker,
                last_dialogue=last_node,invitation_progress=visits,trust=trust,rivalry=rivalry,
                last_chat_minute=chat-1 if chat else None,
                games_together=games(shared),last_shared=favorite-1 if favorite else None,
                heard_from=source if topic==news and 0<=now-when<1440 else None,
                regional_reputation=dict(BR=br,JP=jp,US=us),played=games(played),
                already_suggested=games(cycle),last_tip=last-1 if last else None)
