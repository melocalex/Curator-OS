"""Offline geometry proofs and captures from the real preview renderer."""
import ctypes
import json
import re
import struct
import sys
from pathlib import Path
import numpy as np
from PIL import ImageDraw, Image

from composer import SIDES, STEP, compose_all_rooms, load, seam
from build import ROOT, SKY, read, require

BUILD = ROOT.parent / "build"
OUT = BUILD / "world-review" / "qa"
VIEWS = dict(vila=(29,8),lia=(10,23),loja=(9,10),casa=(10,23),quintal_tio=(11,23),venda=(11,23),cha_kyoto=(17,20),porch_lan=(14,22),
             av_juarez=(9,11),mercado=(22,14),mercado_in=(9,10),banca=(9,10), q30=(11,11), q27=(19,11),antonieta=(16,10),q33=(24,12),
             av_celso=(18,12),ponto_onibus=(15,11),rua_sul=(20,12),praca_sul=(19,17),lanchonete=(9,10),
             centro=(18,12),fliperama=(13,20),galeria=(9,10),frei_serafim=(20,15),sorveteria=(9,10),
             beira_rio=(14,12),mirante=(19,16),quiosque=(9,10),
             av_walfrido=(16,12),armazem=(9,10),av_wall_ferraz=(18,16),av_alcides=(18,12),rua_rondon=(18,12),colegio_sj=(9,10),
             albertao=(18,15),bar_estadio=(9,10),praca_rio_branco=(18,16),livraria_centro=(9,10),encontro_rios=(18,15),artesanato=(9,10),
             ponte_poty=(19,11),saci=(18,15),padaria_saci=(9,10),promorar=(18,12),locadora_promorar=(9,10),
             zona_leste=(18,12),shopping_arcade=(9,10),sao_benedito=(19,15),
             lourival_parente=(18,12),mercado_lourival=(9,10),bela_vista=(18,16),lanchonete_bv=(9,10),
             ponte_estaiada=(19,11),teatro_4_setembro=(18,15),cafe_teatro=(9,10),rodoviaria=(18,12),
             caixa_dagua=(19,17),clube_dos_100=(19,12),clube_dos_100_piscina=(19,20),fabrica_brahma=(19,10),
             mercado_corredor=(19,15),mercado_boxes=(11,15))


def debug(r,out):
    canvas = r["bg"].copy()
    props = load("assets.json")
    for ov in sorted(r["overlays"],key=lambda o:o["sort_y"]):
        canvas.paste(ov["image"],(ov["x"],ov["y"]),ov["image"])
    draw = ImageDraw.Draw(canvas,"RGBA")
    for obj in r["objects"]:
        spec = props[obj["prop_id"]]
        for dx,dy,w,h in spec["solid_rects"]:
            for j in range(obj["y"]+dy,obj["y"]+dy+h):
                for i in range(obj["x"]+dx,obj["x"]+dx+w):
                    require(not r["floor"][j][i], (r["key"],obj))
    for y,row in enumerate(r["floor"]):
        for x,walk in enumerate(row):
            draw.rectangle((x*32,y*32,x*32+31,y*32+31),None if walk else (220,30,65,96),(255,255,255,40))
    for ov in r["overlays"]:
        draw.line((ov["x"],ov["sort_y"]-1,ov["x"]+ov["w"],ov["sort_y"]-1),"cyan",3)
    for x,y,w,h,dest,*_ in r["doors"]:
        draw.rectangle((x*32,y*32,(x+w)*32-1,(y+h)*32-1),(24,198,78,185))
        draw.text((x*32,y*32),dest)
    for sp in r["spots"]:
        if len(sp[7])>1:
            draw.line([(32*x+16,32*y+16) for x,y in sp[7]],"yellow",2)
    canvas.save(out/(r["key"]+"-debug.png"))


KEYS=dict(N=4,S=5,W=6,E=7)  # The direction pad.


def joins(session, rooms):
    """Streets that share a side are one land. Walk over every joined tile and back, look at the seam from both
    streets, and let the cars drive on."""
    lib=session.lib
    order=[r["key"] for r in rooms]
    by_key={r["key"]:r for r in rooms}
    now=(ctypes.c_int*14)()
    cars=(ctypes.c_int*48)()
    shots=[(ctypes.c_uint16*(640*480))() for _ in range(2)]
    turn=lambda side:SIDES[SIDES.index(side)^1]
    def look():
        require(lib.curator_qa_world_where(now),"World closed")
        return list(now)
    def frame(button=None):
        """One frame. Returns how far the window moved over the land."""
        a=look()
        session.btn_mask=1<<button if button is not None else 0
        session.step_packet()
        b=look()
        move=[(b[i]+b[i+2]-a[i]-a[i+2]+p//2)%p-p//2 for i,p in ((10,14080),(11,16320))]
        return max(map(abs,move))
    def tile(side):
        far=frame(KEYS[side])
        while look()[4]:
            far=max(far,frame())
        return far
    def traffic():
        lib.curator_qa_world_cars(cars)
        return [tuple(cars[6*i:6*i+6]) for i in range(8)]
    sides=[(r["key"],side,to) for r in rooms for side,to in r.get("near",{}).items() if side in "SE"]
    walked=blocked=views=handed=0
    drift=seen=0
    for _ in range(30): frame()  # Opening the world ignores the buttons for a moment.
    for key,side,to in sides:
        steps=seam(by_key,key,side)
        dx,dy=STEP[side]
        u,v=1280*dx-480*dy,160*dx+960*dy
        here,there=order.index(key),order.index(to)
        home=lambda k:{(s[0],s[1]) for s in by_key[k]["spots"]}
        for n,(x,y,tx,ty) in enumerate(steps):
            require(lib.curator_qa_world_scene(here,12,x,y),(key,x,y))
            frame()
            before=look()
            picked=n in (0,len(steps)//2,len(steps)-1)
            if picked:
                # The same window over the same land, before the step and after it, by day and by night.
                spots=[(before[10]+i,before[11]+j) for i,j in ((0,0),(-230,60),(170,-90))]
                old=[(seen:=max(seen,lib.curator_qa_world_bare(a,b,777,shots[0])),bytes(shots[0]))[1] for a,b in spots]
            far=tile(side)
            state=look()
            if state[:3]!=[there,tx,ty]:
                require(state[:3]==[here,x,y] and (tx,ty) in home(to),(key,side,x,y,"stopped at",state[:3]))
                blocked+=1
                continue
            drift=max(drift,far)
            if picked:
                for (a,b),picture in zip(spots,old):
                    lib.curator_qa_world_bare(a-u,b-v,777,shots[1])
                    require(bytes(shots[1])==picture,(key,side,x,y,a,b,"the land changed under the step"))
                    views+=1
            drift=max(drift,tile(turn(side)))
            require(look()[:3]==[here,x,y] or (x,y) in home(key),(key,side,x,y,"way back",look()[:3]))
            walked+=1
        if not steps:
            continue
        # Holding the button, no frame stands still and the stride goes on, on foot and by bike.
        for ride in (0,1):
            floor=by_key[key]["floor"]
            back=lambda s:next(k for k in range(5) if k==4 or not floor[s[1]-(k+1)*dy][s[0]-(k+1)*dx])
            row=(ctypes.c_int*10)()
            for x,y,tx,ty in sorted(steps,key=back,reverse=True):
                k=back((x,y))
                require(lib.curator_qa_world_scene(here,12,x-k*dx,y-k*dy),(key,x,y))
                frame()
                # Nobody may stand in the way, or the hero rightly waits.
                if not any(lib.curator_qa_person(i,row) and abs((row[1]-y) if dx else (row[0]-x))<3 for i in range(40)):
                    break
            if ride:
                frame(10)
                frame()
            pace=[]
            for _ in range(100):
                frame(KEYS[side])
                pace.append(look())
            cross=next((i for i,p in enumerate(pace) if p[0]==there),None)
            if cross is None:
                continue  # Somebody lives on that tile.
            require(all(p[4] for p in pace[:cross+3]) and pace[cross][7]==pace[0][7] and pace[cross][8]==0,(key,side,"the walk broke",pace[cross]))
            for _ in range(20): frame()
            require(look()[9]==0,"The step was not saved once at rest")
        if dx and by_key[key]["lanes"]:
            # A car in view keeps its place on the land over the step, and leaves only out of sight.
            x,y,tx,ty=next((s for s in steps if by_key[key]["floor"][s[1]][s[0]]&3==1),steps[0])
            require(lib.curator_qa_world_scene(here,12,x,y),(key,x,y))
            for wait in range(1500):
                frame()
                if any(c[0] and 60<c[4]<580 for c in traffic()): break
            old=traffic()
            frame(KEYS[side])
            new=traffic()
            if look()[0]==there:
                for c in old:
                    if c[0]:
                        require(any(d[0] and d[2:4]==c[2:4] and abs(d[1]+1280*dx-c[1])<=8 for d in new),(key,side,"a car vanished",c,new))
                        handed+=1
            for _ in range(900):
                old=new
                frame()
                new=traffic()
                for c,d in zip(old,new):
                    require(not c[0] or d[0] or not -100<c[4]<740,(key,side,"a car vanished in sight",c))
    # The car crosses a street in two seconds. The next ones are read in small pieces before they come into view, never in one go.
    def road(key,x,y,dx,dy,side):
        n=0
        while key and by_key[key]["floor"][y][x]:
            n,x,y=n+1,x+dx,y+dy
            if not (0<=x<40 and 0<=y<30):
                key,x,y=by_key[key].get("near",{}).get(side),x%40,y%30
        return n
    longest=heaviest=0
    for side,(dx,dy) in STEP.items():
        starts=[(road(r["key"],x,y,dx,dy,side),r["key"],x,y) for r in rooms if len(r.get("near",{}))>1
                for x,y in ([(39*(dx<0),i) for i in range(30)] if dx else [(i,29*(dy<0)) for i in range(40)])]
        n,key,x,y=max(starts,default=(0,None,0,0))
        if n<60: continue
        require(lib.curator_qa_world_scene(order.index(key),12,x,y),(key,x,y))
        lib.curator_qa_ride(2)
        frame()
        for _ in range(4*n):
            read=lib.curator_qa_world_reads()
            frame(KEYS[side])
            heaviest=max(heaviest,lib.curator_qa_world_reads()-read)
        lib.curator_qa_ride(0)
        longest=max(longest,n)
    require(heaviest<=8,("A street was read in one frame",heaviest))
    require(drift<=24,("The window jumped",drift))
    print(f"Joined sides OK: {len(sides)} sides, {walked} tiles there and back, {blocked} with somebody's home on them, {views} pairs of equal pictures"
          f" with up to {seen} streets in one, {handed} cars drove on, the window moved at most {drift} pixels a frame,"
          f" at most {heaviest} pieces read in a frame on a drive of {longest} tiles")


def traverse(session, rooms):
    from collections import deque
    lib = session.lib
    grid = (ctypes.c_uint8 * 1200)()
    start = rooms[0]["spawn"]
    require(lib.curator_qa_world_scene(0,8,*start[:2]),"spawn")
    import time
    timings=[]
    trace=[]
    loads=[]
    def step(button):
        for tick in range(27):
            session.btn_mask = (1<<button) if button and tick==0 else 0
            trace.append(session.btn_mask)
            reads=lib.curator_qa_world_reads()
            start_ns=time.perf_counter_ns()
            session.step_packet()
            timings.append((time.perf_counter_ns()-start_ns)//1000)
            if lib.curator_qa_world_reads()!=reads:
                loads.append(dict(frame=len(trace),us=timings[-1],reads=lib.curator_qa_world_reads()-reads))
    step(None)
    total = 0
    itinerary = ("lia","vila","loja","vila","casa","vila","av_celso","lanchonete","av_celso",
                 "av_walfrido","armazem","av_walfrido","lourival_parente","mercado_lourival",
                 "lourival_parente","fabrica_brahma","lourival_parente","rodoviaria","dirceu","av_dom_severino","estacao_metro_dirceu","av_dom_severino","dirceu","rodoviaria","lourival_parente","av_walfrido",
                 "rua_rondon","colegio_sj","rua_rondon","igreja_parque","salao_paroquial","igreja_parque",
                 "praca_csu","clube_dos_100","clube_dos_100_piscina","clube_dos_100","praca_csu","csu_interno","praca_csu","locadora_csu","praca_csu","pizzaria_parque","praca_csu",
                 "rua_tio","quintal_tio","rua_tio","bela_vista","lanchonete_bv","bela_vista","rua_rondon",
                 "antonieta","q27","rua_sul","praca_sul","caixa_dagua","bela_vista","caixa_dagua","praca_sul","antonieta","q30","q33","av_alcides",
                 "saci","padaria_saci","saci","morada_nova","saci","promorar","locadora_promorar","promorar","saci","av_alcides",
                 "av_wall_ferraz","praca_integracao","patio_escola","quadra_escola","patio_escola","praca_integracao","av_wall_ferraz",
                 "albertao","hospital_ter","hospital_recepcao","hospital_ter","picarra","hospital_ter","albertao",
                 "bar_estadio","albertao","ponte_wall_ferraz","parque_potycabana",
                 "arena_shows","camarim_arena","arena_shows","parque_potycabana",
                 "quiosque_potycabana","parque_potycabana","ponte_wall_ferraz","albertao","av_wall_ferraz",
                 "ponto_onibus","mercado","mercado_in","mercado_corredor","mercado_boxes","q33","mercado","av_juarez","banca",
                 "av_juarez","av_celso","vila","q30","antonieta","q27","vila","q27","antonieta","q30",
                 "q33","mercado","q33","av_juarez","q33","q30","vila")
    city_itinerary = ("centro","fliperama","centro","museu_piaui","centro","galeria","centro",
                      "mercado_central","mercado_central_in","mercado_central",
                      "estacao_ferroviaria","plataforma_trem","estacao_ferroviaria","mercado_central","centro",
                      "praca_rio_branco","livraria_centro","praca_rio_branco",
                      "ponte_metalica","praca_rio_branco",
                      "teatro_4_setembro","cafe_teatro","teatro_4_setembro","clube_diarios","teatro_4_setembro",
                      "catedral_dores","troca_troca","feira_troca","troca_troca","catedral_dores","teatro_4_setembro",
                      "praca_rio_branco","centro",
                      "frei_serafim","sorveteria","frei_serafim","sao_benedito","palacio_karnak","sao_benedito","frei_serafim",
                      "ponte_poty","beira_rio","zona_leste","shopping_arcade","zona_leste",
                      "parque_potycabana","zona_leste",
                      "ponte_estaiada","ufpi","biblioteca_ufpi","ufpi","parque_zoobotanico","ufpi","ponte_estaiada","zona_leste","beira_rio",
                      "mirante","quiosque","mirante","aeroporto","saguao_aeroporto","aeroporto",
                      "mercado_mafua","aeroporto","mirante",
                      "encontro_rios","artesanato","encontro_rios","mirante","beira_rio",
                      "ponte_poty","frei_serafim","centro")
    # Only the plane joins the countries, so each has a walk of its own.
    abroad = (("narita_terminal","akihabara","akihabara_loja","akihabara","akihabara_arcade","akihabara",
                      "kyoto_santuario","kyoto_estudio","kyoto_santuario","shibuya_97","shibuya_tower","shibuya_97",
                      "akihabara","narita_terminal"),
                     ("usa_terminal","chicago_ave","chicago_midway","chicago_ave",
                      "la_e3_plaza","la_e3_hall","la_e3_plaza","california_pier","seattle_campus","seattle_studio",
                      "seattle_campus","chicago_ave","usa_terminal"))
    # Automatically tour new interiors attached to the existing walking circuit.
    visited=set(itinerary).union(city_itinerary,*abroad)
    def detours(leg):
        for key in leg:
            yield key
            for to in ways[key]:
                if to not in visited:
                    visited.add(to)
                    yield from detours([to])
                    yield key
    by_key={r["key"]:r for r in rooms}
    ways={r["key"]:[d[4] for d in r["doors"] if d[4]!=SKY]+[to for side,to in r.get("near",{}).items() if seam(by_key,r["key"],side)] for r in rooms}
    def joined(leg):
        """Where two stops share no exit, walk the shortest way round."""
        for here,target in zip(leg,leg[1:]+[None]):
            yield here
            todo,seen=deque([[here]]),{here}
            while target and target!=here and todo:
                path=todo.popleft()
                if path[-1]==target:
                    yield from path[1:-1]
                    break
                for key in ways[path[-1]]:
                    if key not in seen:
                        seen.add(key)
                        todo.append(path+[key])
    circuit=list(joined([rooms[0]["key"],*detours(itinerary)]))[1:]
    city_itinerary=list(joined(list(detours(city_itinerary))))
    abroad=[list(joined(list(detours(leg)))) for leg in abroad]
    require(visited=={r["key"] for r in rooms},f"Missing rooms in walkthrough: {set(r['key'] for r in rooms)-visited}")
    def walk_leg(leg):
        nonlocal total
        for target in leg:
            for attempt in range(100):
                state = lib.curator_qa_world_grid(grid)
                require(state>=0,"World closed")
                r = rooms[state>>16]
                if r["key"]==target:
                    require(attempt>0, target)
                    break
                door = next((d for d in r["doors"] if d[4]==target),None)
                if door:
                    goals = {(door[0]+i,door[1]+j) for i in range(door[2]) for j in range(door[3])}
                else:
                    goals = {(x+STEP[side][0],y+STEP[side][1]) for side,to in r["near"].items() if to==target for x,y,*_ in seam(by_key,r["key"],side)}
                cols = r["w"]//32
                start = (state&255,(state>>8)&255)
                todo,seen = deque([(*start,None)]),{start}
                button = None
                while todo and not button:
                    x,y,first = todo.popleft()
                    for ox,oy,key in [(0,-1,4),(0,1,5),(-1,0,6),(1,0,7)]:
                        u,v = x+ox,y+oy
                        if (u,v) in goals:
                            button = first or key
                            break
                        if (u,v) not in seen and 0<=u<cols and 0<=v<r["h"]//32 and grid[v*cols+u]:
                            seen.add((u,v))
                            todo.append((u,v,first or key))
                step(button)
                total += 1
            else:
                raise ValueError((r["key"],start,target))
    walk_leg(circuit)
    # Now ride the city bus into Downtown Teresina (centro) and walk all city districts!
    centro_idx = next(i for i,r in enumerate(rooms) if r["key"]=="centro")
    require(lib.curator_qa_world_scene(centro_idx,10,18,12),"centro bus stop")
    step(None)
    walk_leg(city_itinerary[1:])
    for leg in abroad:
        port=next(p for p in read("world/airports.json") if p["to"]==leg[0])
        require(lib.curator_qa_world_scene(next(i for i,r in enumerate(rooms) if r["key"]==leg[0]),10,*port["arrival"][:2]),leg[0])
        step(None)
        walk_leg(leg[1:])
    timings.sort()
    report=dict(loads=loads,frames=len(trace),p_us={p:timings[len(trace)*p//100] for p in (50,95,99)},
                wait=lib.curator_qa_world_wait())
    (OUT/"profile.json").write_text(json.dumps(report))
    (OUT/"controls.json").write_text(json.dumps(trace))
    import subprocess
    subprocess.run([str(BUILD/"world-preview"),"--check-input",str(OUT/"controls.json")],check=True)
    print(len(circuit)+len(city_itinerary)-1+sum(map(len,abroad)),"controller transitions,",total,"steps including waits")



def as_v7(raw):
    """The body of the V7 save that says the same as this V8 one. All its rooms fit one byte."""
    import struct,zlib
    edition,_,clock,day=struct.unpack_from("<4I",raw)
    one=lambda room:255 if room==65535 else room
    head=struct.pack("<I8B",edition,*struct.unpack_from("<H7B",raw,16))
    head+=struct.pack("<IIIII",zlib.crc32(head),clock,zlib.crc32(struct.pack("<I",clock)),7,day)
    friends=b"".join(struct.pack("<II4B",*v,0) for v in struct.iter_unpack("<IIHBB",raw[28:3100]))
    offers=b"".join(struct.pack("<II4B",*v[:5],v[6]) for v in struct.iter_unpack("<II4BHH",raw[3200:3328]))
    seen=[int.from_bytes(raw[3412+i*4:3416+i*4],"little") for i in range(7)]
    talked,done,*steps,pirate,seed,quests,start,end,reais,kind,game,stage=struct.unpack_from("<2I4H2I3H4B",raw,3492)
    relics,xp,badges,tricks,capsules,portal,act,mood,limit,karma,radio,weather,px,py,xray,finale,letters=struct.unpack_from("<3I3H11B",raw,3528)
    return (head+friends[:33*12]+raw[3100:3200]+offers+raw[3328:3410]+bytes(2)+
            struct.pack("<3I4H5IH6B",seen[0],talked,done,*steps,*seen[1:4],pirate,seed,quests,reais,kind,start,end,game,stage)+
            struct.pack("<4I2H12B",relics,xp,seen[4],badges,tricks,capsules,act,mood,limit,karma,radio,weather,one(portal),px,py,xray,finale,letters)+
            struct.pack("<I",seen[5])+raw[3560:3608]+friends[33*12:]+raw[3608:7921]+seen[6].to_bytes(3,"little"))


def legacy_saves(lib,path):
    """Exercise every historical byte layout without fallback to a valid backup. Nothing may get lost on the way."""
    import struct,zlib
    backup=Path(str(path)+".bak")
    before=path.read_bytes()
    previous=backup.read_bytes() if backup.exists() else None
    try:
        rich=bytearray(before)
        for room in range(0,216,5): rich[3412+room//8]|=1<<room%8
        struct.pack_into("<IIHBB",rich,28+12*20,900,77,201,3,1)
        struct.pack_into("<IIHBB",rich,28+12*200,901,78,214,4,2)
        struct.pack_into("<HH",rich,3518,200,183)  # An errand from one room to another.
        struct.pack_into("<H",rich,3544,71)  # The portal.
        rich[3552:3554]=bytes((9,11))
        rich=as_v7(rich)
        require(len(rich)==7832,("V7 body",len(rich)))
        for version,size in enumerate((528,708,756,788,840,7636,7832),1):
            legacy=bytearray(rich[:size])
            struct.pack_into("<I",legacy,24,version)
            backup.unlink(missing_ok=True)
            path.write_bytes(legacy+struct.pack("<I",zlib.crc32(legacy)))
            require(lib.curator_qa_world_restore()==1,("legacy",version))
            require(lib.curator_qa_world_save()==1,"Migrate")
            current=path.read_bytes()
            require(len(current)==9976 and struct.unpack_from("<I",current,4)[0]==8,"V8 layout")
            again=as_v7(current)
            lost=[i for i in range(size) if again[i]!=legacy[i] and not 24<=i<28]
            require(not lost,("lost in migration",version,lost[:20]))
        print("V1 through V7 migrated to V8 without backup, every byte accounted for")
    finally:
        path.write_bytes(before)
        if previous is None:backup.unlink(missing_ok=True)
        else:backup.write_bytes(previous)
        require(lib.curator_qa_world_restore()==1,"Restore original fixture")


def mission(session, rooms):
    from tools.test_v56_features import save_png
    from build import episode
    lines = episode()["nodes"]
    names = list(lines)
    lib = session.lib
    lib.curator_qa_world_restart()

    def press(key=0,frames=4):
        for i in range(frames):
            session.btn_mask = (1<<key) if key and i==0 else 0
            session.step_packet()

    def scene(key,x,y):
        require(lib.curator_qa_world_scene(next(i for i,r in enumerate(rooms) if r["key"]==key),16,x,y),key)
        press(0,8)

    def check(node,mask):
        # A person may greet with a remark first. The conversation itself must follow on the next press,
        # and a node that belongs to a mission must come up at once.
        opening = names[lib.curator_qa_dialogue()-1] if lib.curator_qa_dialogue() else ""
        if opening.startswith("l_"):
            require(not lines[node].get("grant") and not lines[node].get("requires"),(node,"hidden by",opening))
            press(8)
        shown = names[lib.curator_qa_dialogue()-1] if lib.curator_qa_dialogue() else ""
        require(shown==node and lib.curator_qa_world_progress()>>16==mask,(node,mask,opening,shown))
        save_png(session.last_rgb565,640,480,OUT/f"quest-{node}.png")

    from build import tuning
    t = tuning()
    if t["bike_enabled"]:
        scene("vila",20,7)
        press(10)
        require(lib.curator_qa_world_ride() & 256, "Mount")
        press(7,t["bike_frames"]+6)
        require(lib.curator_qa_world_ride()==256+t["bike_frames"]+2,("Pedal speed under awning",lib.curator_qa_world_ride()))
        save_png(session.last_rgb565,640,480,OUT/"pedal.png")
        press(10)
        require(not lib.curator_qa_world_ride() & 256, "Dismount")
        press(10)
        press(4,28)
        grid = (ctypes.c_uint8 * 1200)()
        require(lib.curator_qa_world_grid(grid)>>16 == 2 and not lib.curator_qa_world_ride() & 256,"Shop dismount")
        press(10)
        require(not lib.curator_qa_world_ride() & 256, "No indoor bikes")
        print("Cycling, speed, indoor dismount OK")

    def friend(room,hour,actor):
        idx = next(i for i,r in enumerate(rooms) if r["key"]==room)
        x,y = VIEWS.get(room,(9,11))
        require(lib.curator_qa_world_scene(idx,hour,x,y),room)
        slot = next(i for i,s in enumerate(rooms[idx]["spots"]) if s[4]==actor)
        return lambda:lib.curator_qa_world_friend(slot)
    speak=friend("vila",8,"juninho")
    require(speak()==names.index("juninho")+1,"First encounter")
    seq=[speak() for _ in range(6)]
    require(len(set(seq[:3]))==len(set(seq[3:]))==3 and seq[2]!=seq[3],seq)
    require(friend("vila",11,"juninho")()==-1,"Left square")
    require(friend("mercado",11,"juninho")()==names.index("juninho_encontro")+1,"Reunion")
    require(friend("vila",16,"lucia")()==names.index("lucia_chuva")+1,"Rain reaction")
    friend("mercado",9,"socorro")
    vendor=next(i for i,r in enumerate(rooms) if r["key"]=="mercado")
    slot=next(i for i,s in enumerate(rooms[vendor]["spots"]) if s[4]=="socorro")
    require(lib.curator_qa_world_tick(600)>=0 and lib.curator_qa_world_sheltered(slot),"Market shelter")
    require(lib.curator_qa_world_offers()==1,"Juninho should leave one hold")
    print("Friend memory, schedule, rain and non-repeating suggestions OK")

    scene("loja",14,12)
    press(8)
    check("rent_desk",0)
    press(8)
    press(8)
    require(lib.curator_qa_world_bag()>>16,"Reserve")
    session.btn_mask=1
    session.step_packet()
    press()
    require(lib.curator_qa_world_bag()==3,"Cancel hold")
    press(8)
    press(8)
    require(lib.curator_qa_world_bag()==258 and lib.curator_qa_world_restore()==1,"Rent")
    require(lib.curator_qa_world_bag()==258,"Restore rental")
    scene("casa",6,21)
    press(8)
    check("rent_home",0)
    press(8)
    press(8)
    require(lib.curator_qa_world_progress()&256,"Home play")
    scene("loja",14,12)
    press(8)
    press(5)
    press(8)
    press(8)
    press(8)
    require(lib.curator_qa_world_bag()==3,"Return")
    print("Rental, cancellation, restore, home playback panel and refund OK")

    path=BUILD/"world-sd/frogui/curator/world-saturday-cw05.sav"
    require(lib.curator_qa_world_save()==1,"Initial snapshot")
    legacy_saves(lib,path)
    original=path.read_bytes()
    for stage in range(1,6):
        require(not lib.curator_qa_world_failure(stage) and path.read_bytes()==original,"Write fault")
        require(lib.curator_qa_world_restore()==1,"Recovery after write fault")
    require(lib.curator_qa_world_save()==1,"Backup rotation")
    import struct, zlib
    changed=bytearray(original)
    changed[28]^=1
    struct.pack_into("<I",changed,len(changed)-4,zlib.crc32(changed[:-4]))
    path.write_bytes(changed)
    require(not lib.curator_qa_world_save() and path.read_bytes()==changed,"Concurrent writer")
    path.write_bytes(original[:16])
    require(lib.curator_qa_world_restore()==1 and lib.curator_qa_world_save()==1,"Truncated primary")
    # Recreate the on-disk states after an abrupt stop, without cleanup.
    tmp=Path(str(path)+".tmp")
    backup=Path(str(path)+".bak")
    for partial in (b"",original[:100],original):
        tmp.write_bytes(partial)
        require(lib.curator_qa_world_restore()==1,"Interrupted temporary write")
    path.replace(backup)
    require(lib.curator_qa_world_restore()==1,"Interrupted after rotation")
    tmp.replace(path)
    require(lib.curator_qa_world_restore()==1,"Interrupted after commit")
    print("Interrupted writes, concurrent edit and backup recovery OK")

    # Previous save format, including a paid loan, must remain readable.
    legacy=bytearray(as_v7(original)[:32+33*12+100])
    struct.pack_into("<I",legacy,24,1)
    struct.pack_into("<I",legacy,32+33*12,20000)
    legacy[-4]=2
    path.write_bytes(legacy+struct.pack("<I",zlib.crc32(legacy)))
    require(lib.curator_qa_world_restore()==1 and lib.curator_qa_world_bag()==258,"Read V1")
    path.write_bytes(original)
    require(lib.curator_qa_world_restore()==1 and lib.curator_qa_world_offers()==1,"Restore pending offer")

    def advance(hours):
        press(1)
        for _ in range(hours):press(7)
        press(1)
    def browse():
        press(8)
        press(8)
        press(5)
    def back():
        session.btn_mask=1
        session.step_packet()
        press()
    scene("loja",14,12)
    advance(15)
    require(lib.curator_qa_world_offers()==1,"Early hold")
    advance(1)
    require(lib.curator_qa_world_offers()==257,"8 AM pickup")
    require(lib.curator_qa_world_save() and lib.curator_qa_world_restore(),"Save ready hold")
    ready=path.read_bytes()
    advance(12)
    require(lib.curator_qa_world_offers()==0,"Expired hold")
    require(lib.curator_qa_world_restore()==1,"Reload before expiry")
    browse()
    press(9)
    require(lib.curator_qa_world_offers()==0 and lib.curator_qa_world_bag()==3,"Release hold")
    back()
    back()
    path.write_bytes(ready)
    require(lib.curator_qa_world_restore()==1,"Reload before pickup")
    browse()
    save_png(session.last_rgb565,640,480,OUT/"friend-pickup.png")
    press(8)
    press(8)
    require(lib.curator_qa_world_offers()==0 and lib.curator_qa_world_bag()==259,"Free pickup")
    require(lib.curator_qa_world_restore()==1 and lib.curator_qa_world_offers()==0,"No duplicate after reload")
    scene("loja",14,12)
    for key in (8,5,8,8,8):press(key)
    require(lib.curator_qa_world_bag()==3,"Free loan has no deposit")
    friend("vila",8,"juninho")()
    require(lib.curator_qa_world_offers()==0,"No repeat reward")
    print("V1 migration, next morning, hold expiry, cancellation, free loan and deduplication OK")

    # Both orders, premature reward, repeated clue and restoration.
    stops = [("escola",9,7,"mapa",64), ("oficina",6,7,"tempo",128)]
    for first,second in (stops,stops[::-1]):
        lib.curator_qa_world_restart()
        for _ in range(2):
            scene(*first[:3])
            press(8)
            check("q_dupla_"+first[3],first[4])
        require(lib.curator_qa_world_restore()==1,"Clue save did not restore")
        scene("venda",19,23)
        press(8)
        check("q27",first[4])
        scene(*second[:3])
        press(8)
        check("q_dupla_"+second[3],192)
        scene("venda",19,23)
        press(8)
        check("q_dupla_fita",448)
        press(8)
        require(lib.curator_qa_world_progress()&256,"Missing reward")
    print("Parallel clues and joint reward OK")
    lib.curator_qa_world_restart()
    scene("escola",11,8)
    press(8)
    check("npc_mauro",0)
    scene("mercado_in",15,11)
    press(8)
    check("box_fitas",0)
    scene("loja",9,8)
    press(8)
    check("menu_dito",0)
    press(5)
    press(8)
    check("balcao",0)
    press(8)
    check("pedido",1)
    scene("mercado_in",8,8)
    press(8)
    check("socorro_recibo",3)
    scene("mercado_in",15,11)
    press(8)
    check("box_recibo",7)
    require(lib.curator_qa_world_restore()==1,"Mission save did not restore")
    check("box_recibo",7)
    scene("loja",9,8)
    press(8)
    check("menu_dito",7)
    press(5)
    press(8)
    press(8)
    check("entrega",15)
    press(8)
    check("encomenda",15)
    press(8)
    require(lib.curator_qa_world_progress()&256,"Missing play panel")
    save_png(session.last_rgb565,640,480,OUT/"quest-card.png")
    press(8)
    require(lib.curator_qa_world_progress()&0x1e00,"Missing cartridge reel")
    save_png(session.last_rgb565,640,480,OUT/"quest-insert.png")
    session.btn_mask=1
    session.step_packet()
    press(0,10)
    require(not lib.curator_qa_world_progress()&0x1f00,"Failed to return")
    # Capture the host handoff without opening a real emulator during CI.
    played=[]
    callback=ctypes.CFUNCTYPE(ctypes.c_int,ctypes.c_char_p)(lambda key: played.append(key.decode()) or 1)
    lib.curator_world_set_player(callback)
    try:
        for index,game in enumerate(episode()["games"].values()):
            require(lib.curator_qa_world_external(index) and played[-1]==game,game)
            check("encomenda",15)
    finally:
        lib.curator_world_set_player(None)
    press(0,8)
    print(len(played),"host callbacks returned to dialogue")
    scene("eletronica",9,8)
    press(8)
    check("eletronica",15)
    scene("padaria",9,8)
    press(8)
    check("q_chiado_radio",31)
    require(lib.curator_qa_world_restore()==1,"Radio save did not restore")
    scene("eletronica",9,8)
    press(8)
    check("q_chiado_pista",63)
    press(8)
    require(lib.curator_qa_world_progress()&256,"Missing F-Zero panel")
    press(0,5)
    session.btn_mask=1
    session.step_packet()
    press(0,10)
    print("Both quests, reward, game panel, reel and cancellation OK")



def letters(session, rooms):
    from tools.test_v56_features import save_png
    lib=session.lib
    def press(key):
        for i in range(6):
            session.btn_mask=(1<<key) if not i and key>=0 else 0
            session.step_packet()
    route=[80,2,1,5,106,107,109,111,112,113,115,116,117,118,119,120,121,114,38,73]
    endings=set()
    lib.curator_qa_ending.restype=ctypes.c_char_p
    for hidden,rematch in ((1,0),(0,0),(0,1),(1,1)):
        lib.curator_qa_decide(0)
        require(lib.curator_qa_page(0),"First letter")
        for i,room in enumerate(route):
            r=rooms[room]
            x,y=VIEWS.get(r["key"],(9,11) if r["indoor"] else next((x,y) for y,row in enumerate(r["floor"]) for x,f in enumerate(row) if f))
            require(lib.curator_qa_world_scene(room,9,x,y),r["key"])
            spot={0:7,3:3,18:1}.get(i,0)
            made=lambda page:page|32*(hidden and page>3)|128*(rematch and page>15)
            if i==0:
                require(lib.curator_qa_letter_pick(0)==0,"Wrong CSU contact")
            require(lib.curator_qa_letter_pick(spot)==(made(i)|64),("collect",i))
            require(lib.curator_qa_world_restore()==1 and lib.curator_qa_letters()==(made(i)|64),"Letter save")
            press(0)
            press(1)
            if i in (0,3,15,16,19):save_png(session.last_rgb565,640,480,OUT/f"letter-{i}-{hidden}{rematch}.png")
            press(10 if (i==3 and hidden) or (i==15 and rematch) else 8)
            require(lib.curator_qa_letters()==made(i+1),("advance",i,lib.curator_qa_letters()))
            press(-1)
            if i==19:save_png(session.last_rgb565,640,480,OUT/f"letter-end-{hidden}{rematch}.png")
            press(0)
        endings.add(lib.curator_qa_ending())
    require(len(endings)==4,"Four different endings")
    lib.curator_qa_decide(0)
    lib.curator_qa_page(0)
    print("20 letters, both decisions, four endings and restoration OK")


def inserts(session, rooms):
    """Every title runs the scene of its own console, all four frames, and then reaches the launcher."""
    from build import CW_REELS, episode
    lib = session.lib
    lib.curator_qa_world_card.argtypes = [ctypes.c_char_p]
    played = []
    callback = ctypes.CFUNCTYPE(ctypes.c_int,ctypes.c_char_p)(lambda key: played.append(key.decode()) or 1)
    lib.curator_qa_world_restart()
    lib.curator_world_set_player(callback)
    seen = {}
    try:
        for game in [*episode()["games"].values(),"gba_metroid_fusion"]:  # The last one comes with a badge.
            console = lib.curator_qa_world_card(game.encode())
            require(0<=console<len(CW_REELS) and CW_REELS[console]==game.split("_")[0].lower(),game)
            frames = []
            for tick in range(200):
                session.btn_mask = 1<<8 if tick==5 else 0  # After the input lock of the launch before.
                session.step_packet()
                reel = lib.curator_qa_world_progress()>>9 & 7
                if reel and reel not in frames:
                    frames.append(reel)
                    seen[console,reel] = hash(bytes(session.last_rgb565))
                if played and played[-1]==game: break
            require(frames==[1,2,3,4] and played[-1]==game,(game,frames))
    finally:
        lib.curator_world_set_player(None)
    require(len(seen)==4*len(CW_REELS)==len(set(seen.values())),"A console without its own scene")
    print(len(played),"titles,",len(CW_REELS),"insert scenes OK")


def cabinets(session,rooms):
    """Walk up to every arcade cabinet, read its name, insert a coin and receive its own game."""
    lib = session.lib
    played = []
    callback = ctypes.CFUNCTYPE(ctypes.c_int,ctypes.c_char_p)(lambda key: played.append(key.decode()) or 1)
    lib.curator_world_set_player(callback)
    count = 0
    try:
        for i,r in enumerate(rooms):
            for x,y,game in r["cabinets"]:
                found = False
                for v,row in enumerate(r["floor"]):
                    for u,free in enumerate(row):
                        if found or not free or abs(u*32+16-x)>80 or abs(v*32+16-y)>80 or not lib.curator_qa_world_scene(i,12,u,v): continue
                        for facing in range(4):
                            if not lib.curator_qa_world_cabinet(facing): continue
                            for tick in range(12):
                                session.btn_mask = 1<<8 if tick in (5,9) else 0
                                session.step_packet()
                            if played and played[-1]==game:
                                found = True
                                break
                require(found,(r["key"],game,"cabinet does not start"))
                count += 1
    finally:
        lib.curator_world_set_player(None)
    print(count,"arcade cabinets start their own game OK")


def district_cases(session,rooms):
    """Use real confirm/back events at the witness and at the evidence."""
    lib=session.lib
    def tap(key):
        for tick in range(5):
            session.btn_mask=(1<<key) if key>=0 and tick==0 else 0
            session.step_packet()
    require(lib.curator_qa_objectives(),"Objective event and destination checks")
    for key,case in load("cases.json").items():
        i=load("index.json").index(key)
        r=rooms[i]
        npc=next(j for j,s in enumerate(r["spots"]) if s[4]==case["witness"])
        clue=next(j for j,s in enumerate(r["spots"]) if case["evidence"] in s[9])
        for slot,expected in ((clue,0),(npc,1),(clue,2),(npc,3),(npc,3)):
            x,y,w,h=r["spots"][slot][:4]
            require(lib.curator_qa_world_scene(i,12,x+1 if w>1 else x,y+h),r["key"])
            tap(-1)
            tap(8)
            require(lib.curator_qa_case()==expected,(r["key"],slot,expected,lib.curator_qa_case()))
            if expected==3:
                node=lib.curator_qa_dialogue()
                require(node>255 and lib.curator_qa_world_save() and lib.curator_qa_world_restore() and lib.curator_qa_dialogue()==node,"16-bit dialogue restore")
                tap(8)
                require(lib.curator_qa_case()>>8,r["key"]+" POV")
                tap(0)
            else:tap(0)
        require(lib.curator_qa_world_restore()==1 and lib.curator_qa_case()==3,r["key"]+" restore")
    print("48 cases, evidence order, replay, game POV and restore OK")


def guide(session,rooms):
    """From every room and for every letter, the suggested door must lie on a shortest route."""
    lib=session.lib
    order=[r["key"] for r in rooms]
    by_key={r["key"]:r for r in rooms}
    # Doors by their slot, then the joined sides somebody can step over.
    exits=[{slot:order.index(d[4]) for slot,d in enumerate(r["doors"]) if d[4]!=SKY} |
           {16+SIDES.index(s):order.index(to) for s,to in r.get("near",{}).items() if seam(by_key,r["key"],s)} for r in rooms]
    ports=[order.index(p["to"]) for p in read("world/airports.json")]
    def ways(ends,here):
        """How far every room is from the nearest of these. In another country the way there begins at the gate."""
        dist=dict.fromkeys(ends,0)
        queue=list(ends)
        for room in queue:
            for near in exits[room].values():
                if near not in dist:
                    dist[near]=dist[room]+1
                    queue.append(near)
        if here in dist:
            return dist
        return next({room:n+1 for room,n in far.items()} for far in (ways([p],p) for p in ports) if here in far)
    goals=set()
    pages=0
    while lib.curator_qa_page(pages) and lib.curator_qa_letters()&31==pages:
        pages+=1
    for i,r in enumerate(rooms):
        x,y=VIEWS.get(r["key"],(9,11) if r["indoor"] else next((x,y) for y,row in enumerate(r["floor"]) for x,f in enumerate(row) if f))
        require(lib.curator_qa_world_scene(i,12,x,y),r["key"])
        for page in range(pages-1):
            require(lib.curator_qa_page(page),page)
            state=lib.curator_qa_guide()
            door,hops,goal=state&255,(state>>8)&255,(state>>16)&65535
            goals.add(goal)
            dist=ways([goal],i)
            if i==goal:
                require(door==255 and hops==0,(r["key"],page,"already there"))
            elif goal not in dist and i in ports:
                require(hops==1 and r["doors"][door][4]==SKY,(r["key"],page,door,hops,"the gate"))
            else:
                require(hops==dist[i] and dist[exits[i][door]]==hops-1,(r["key"],page,door,hops,dist[i]))
    # When a story lets the player choose between two places, the arrow leads to the nearest one.
    import tales
    choices=[(slot,i,[order.index(p[0]["key"]) for p in tales.stands(rooms,spec,i,name)])
             for slot,(name,spec) in tales.tales().items() for i,step in enumerate(spec["steps"]) if "or" in step and "fork" not in step]
    for slot,step,ends in choices:
        for i,r in enumerate(rooms):
            dist=ways(ends,i)
            x,y=VIEWS.get(r["key"],(9,11) if r["indoor"] else next((x,y) for y,row in enumerate(r["floor"]) for x,f in enumerate(row) if f))
            require(lib.curator_qa_world_scene(i,12,x,y) and lib.curator_qa_tale_set(slot,step,0,0),r["key"])
            state=lib.curator_qa_guide()
            require((state>>8)&255==dist[i],(r["key"],slot,step,(state>>8)&255,dist[i]))
    lib.curator_qa_world_restart()
    lib.curator_qa_page(0)
    print(f"Route guide OK: {len(rooms)} rooms, {pages-1} letters, {len(goals)} destinations, {len(choices)} open choices")


def side_stories(session,rooms):
    """Play every tale through real conversations, once for each combination of answers and letter decisions."""
    import composer
    import itertools
    import tales
    from tools.test_v56_features import save_png
    from weather import raining
    lib=session.lib
    order=[r["key"] for r in rooms]
    games=list(json.loads((ROOT/"sabado.json").read_text())["games"])
    lib.curator_qa_text.restype=ctypes.c_char_p
    def tap(key=-1,frames=5):
        for frame in range(frames):
            session.btn_mask=1<<key if key>=0 and not frame else 0
            session.step_packet()
    def state(slot):
        value=lib.curator_qa_tale(slot)&0xffffffff
        return value&255,(value>>8)&255,(value>>16)&255,value>>24
    played=0
    met=set()
    table=tales.tales()
    for slot,(name,spec) in sorted(table.items()):
        steps=spec["steps"]
        asked=[i for i,step in enumerate(steps) if tales.chooses(step)]
        letters=sorted({tales.LETTER_FORKS[step["fork"]][0] for step in steps if step.get("fork") in tales.LETTER_FORKS})
        for run,answers in enumerate(itertools.product((0,1),repeat=len(asked)+len(letters))):
            picks=dict(zip(asked+[-n for n in letters],answers))
            lib.curator_qa_world_restart()
            lib.curator_qa_decide(sum({9:32,10:128}[n]*picks[-n] for n in letters))
            require(lib.curator_qa_page(spec.get("letters",0)),name)
            for other,(key,before) in table.items():
                if key==spec.get("after"):require(lib.curator_qa_tale_set(other,len(before["steps"]),0,0),key)
            for i,step in enumerate(steps):
                fork=step.get("fork",0)
                fork=tales.LETTER_FORKS[fork][0] if fork in tales.LETTER_FORKS else fork
                before=state(slot)
                require(before[0]==i,(name,i,before))
                second=picks[-fork] if fork>8 else before[1]>>(fork-1)&1 if fork else 0
                places=[p for p in tales.stands(rooms,spec,i,name) if p[2]]
                if "who" in step:place=places[(run+i)%len(places)]
                else:place=places[(second if fork else picks[i]) if "or" in step else 0]
                r,spot,hours=place
                room=order.index(r["key"])
                need=step.get("needs",[])
                hours=[h for h in hours if not {"rain","dry"}&set(need) or raining(r,h)==("rain" in need)]
                require(hours,(name,i,"no hour satisfies this step"))
                hour=hours[-1 if run&1 else 0]
                if spot!=tales.ANYWHERE:
                    met.add((slot,i,r["key"]))
                    x,y,w,h=r["spots"][spot][:4]
                    near=[(x+dx,y+dy,face) for dx,dy,face in ((w//2,h,1),(w//2,-1,0),(-1,h//2,2),(w,h//2,3))
                          if 0<=y+dy<len(r["floor"]) and 0<=x+dx<len(r["floor"][0]) and r["floor"][y+dy][x+dx]]
                    require(near,(name,i,"unreachable"))
                    x,y,face=near[0]
                else:
                    x,y=VIEWS.get(r["key"],(9,11) if r["indoor"] else next((x,y) for y,line in enumerate(r["floor"]) for x,f in enumerate(line) if f))
                    face=1
                def stand():
                    require(lib.curator_qa_world_scene(room,hour,x,y),(name,i,x,y))
                    if "weekend" in need:lib.curator_qa_weekend()
                    lib.curator_qa_face(face)
                    lib.curator_qa_ride(1 if "bike" in need else 2 if "car" in need else 0)
                stand()
                if step.get("minutes"):
                    require(lib.curator_qa_tale_set(slot,i,before[1],step["minutes"]+1),name)
                    tap(-1,60)
                    require(state(slot)[0]==i-1,(name,i,"deadline ignored"))
                    stand()
                    require(lib.curator_qa_tale_set(slot,i,before[1],0),name)
                if "play" in step:
                    launcher=ctypes.CFUNCTYPE(ctypes.c_int,ctypes.c_char_p)(lambda key: 1)
                    lib.curator_world_set_player(launcher)
                    tap()
                    tap(8)
                    require(state(slot)==before,(name,i,"went on before the game"))
                    require(lib.curator_qa_world_external(games.index(step["play"])),(name,i,"launch"))
                    lib.curator_world_set_player(None)
                    require(state(slot)[1]==before[1]|1<<i,(name,i,"game not noticed"))
                    stand()
                tap()
                tap(8) if spot!=tales.ANYWHERE else tap(-1,40)
                require(lib.curator_qa_dialogue(),(name,i,"no dialogue"))
                save_png(session.last_rgb565,640,480,OUT/f"tale-{name}-{run}-{i+1}.png")
                other="otherwise" in step and (second if fork else picks[i])
                pages=step["otherwise"] if other else step["say"]
                require(lib.curator_qa_text().decode() in pages[0][1:],(name,i,"wrong version",lib.curator_qa_text().decode()))
                for _ in pages[1:]:tap(8)
                if "answers" in step:
                    require(state(slot)[0]==i,(name,i,"advanced before the answer"))
                    tap()
                    if picks[i]:tap(5)
                    tap(8)
                after=state(slot)
                require(after[0]==i+1,(name,i,"stuck",after))
                require(i not in picks or after[1]>>i&1==picks[i],(name,i,"answer"))
                require(lib.curator_qa_world_restore()==1 and state(slot)==after,(name,i,"restore"))
                for page in step["answers"][picks[i]].get("reply",[]) if "answers" in step else []:
                    require(lib.curator_qa_text().decode() in page[1:],(name,i,"wrong reply"))
                    if page is not step["answers"][picks[i]]["reply"][-1]:tap(8)
            require(after[2]==0 and after[3]==min(255,before[3]+spec["reais"]),(name,"reward",before,after))
            played+=1
        for i,step in enumerate(steps):
            if "who" in step:require(len({k for s,n,k in met if (s,n)==(slot,i)})>1 or run==0,(name,i,"met in one place only"))
    lib.curator_qa_decide(0)
    lib.curator_qa_world_restart()
    lib.curator_qa_page(0)
    print(f"Side stories OK: {len(table)} tales, {played} complete runs")


def people(session,rooms):
    """Passers-by by weekday, talk on the street and across a counter, reactions and the dog, in the real engine."""
    lib=session.lib
    from social import identities
    from crowds import spec
    asphalt=spec()["asphalt"]
    lib.curator_qa_said.restype=ctypes.c_char_p
    order=[r["key"] for r in rooms]
    week=dict(mon=0,tue=1,wed=2,thu=3,fri=4,sat=5,sun=6)
    def tap(key=-1,frames=5):
        for frame in range(frames):
            session.btn_mask=1<<key if key>=0 and not frame else 0
            session.step_packet()
    def out():
        row=(ctypes.c_int*10)()
        return {i:tuple(row) for i in range(40) if lib.curator_qa_person(i,row)}
    def said():
        slot,asked=ctypes.c_int(),ctypes.c_int()
        text=lib.curator_qa_said(ctypes.byref(slot),ctypes.byref(asked)).decode()
        return text,slot.value,asked.value
    def crowd(room,day,hour):
        """Four weeks added up: nobody comes out every single time."""
        total=0
        for _ in range(4):
            lib.curator_qa_crowd(order.index(room),(week[day]+1)%7,hour)
            total+=lib.curator_qa_crowd(order.index(room),week[day],hour)
        return total
    def enter(room,day,hour,x,y,face=None):
        lib.curator_qa_crowd(order.index(room),week[day],hour)
        require(lib.curator_qa_world_scene(order.index(room),hour,x,y),(room,x,y))
        if face is not None: lib.curator_qa_face(face)
        tap()
    lib.curator_qa_world_restart()
    for room,busy,hour,quiet,other in (("mercado","sat",9,"tue",9),("igreja_parque","sun",8,"wed",8),("patio_escola","tue",9,"sun",9),
                                       ("bar_estadio","fri",20,"tue",20),("ponto_onibus","mon",7,"mon",10),("quintal_tio","sun",12,"tue",12)):
        more,less=crowd(room,busy,hour),crowd(room,quiet,other)
        require(more>less,(room,busy,hour,more,quiet,other,less))
    seen=groups=0
    for i,r in enumerate(rooms):
        street=[y for g in r["ground"] if g[0] in asphalt for y in range(*asphalt[g[0]])]
        for day,hour in (("tue",8),("sat",19)):
            if not lib.curator_qa_crowd(i,week[day],hour): continue
            talk={}
            for slot,(x,y,face,kind,_,group,*_) in out().items():
                if kind!=1: continue
                seen+=1
                require(r["floor"][y][x]&3==1 and y not in street,(r["key"],x,y,"passer-by off the pavement"))
                if group: talk.setdefault(group,[]).append((x,y,face))
            for members in talk.values():
                groups+=len(members)>1
                for x,y,face in members:
                    dx,dy=((0,1),(0,-1),(1,0),(-1,0))[face]
                    require(len(members)==1 or any((u-x)*dx+(v-y)*dy>0 for u,v,_ in members),(r["key"],x,y,face,"talks to nobody"))
    require(groups>40,groups)
    # A passer-by turns to whoever speaks and answers without opening a conversation.
    spoken,heard=set(),set()
    for day in week:
        lib.curator_qa_crowd(order.index("vila"),week[day],19)
        r=rooms[order.index("vila")]
        for slot,(x,y,_,kind,_,group,*_) in out().items():
            free=[(x+dx,y+dy,face) for dx,dy,face in ((0,1,1),(0,-1,0),(-1,0,2),(1,0,3)) if kind==1 and group and
                  y+dy<len(r["floor"]) and x+dx<len(r["floor"][0]) and r["floor"][y+dy][x+dx]&3==1 and (x+dx,y+dy) not in {p[:2] for p in out().values()}]
            if not free: continue
            enter("vila",day,19,*free[0])
            tap(8)
            text,who,asked=said()
            require(text and asked and not lib.curator_qa_dialogue(),(day,x,y,text))
            here=out()[who]
            require(here[2]=={0:1,1:0,2:3,3:2}[free[0][2]],(day,here,free[0],"did not turn"))
            spoken.add(text)
            # Staying near a group, its talk is overheard, and that opens no conversation either.
            for _ in range(900):
                session.step_packet()
                text,_,asked=said()
                if text and not asked: heard.add(text)
            require(not lib.curator_qa_dialogue(),(day,"overheard talk opened a conversation"))
            break
    require(len(spoken)>2 and heard,(spoken,heard))
    # Residents turn to whoever comes close.
    turned=0
    for i,r in enumerate(rooms):
        lib.curator_qa_crowd(i,week["tue"],10)
        for slot,(x,y,_,kind,*_) in out().items():
            if kind!=2 or slot>=len(r["spots"]) or r["spots"][slot][7]: continue
            busy={p[:2] for p in out().values()}
            for dx,face in ((-1,3),(1,2)):
                if r["floor"][y][x+dx]&3==1 and (x+dx,y) not in busy:
                    enter(r["key"],"tue",10,x+dx,y)
                    for _ in range(3): session.step_packet()
                    require(out()[slot][2]==face,(r["key"],x,y,out()[slot],"ignores the player"))
                    turned+=1
    require(turned>50,turned)
    # The dog is with Grandma Lia, answers as a dog and enjoys being petted.
    lib.curator_qa_crowd(order.index("vila"),week["tue"],18)
    dog=[(slot,p) for slot,p in out().items() if p[3]==3 and p[4]==identities()["fuba"]]
    require(dog,"No dog at the door")
    slot,(x,y,*_)=dog[0]
    floor=rooms[order.index("vila")]["floor"]
    x,y,face=next((x+dx,y+dy,f) for dx,dy,f in ((0,1,1),(-1,0,2),(1,0,3),(0,-1,0)) if floor[y+dy][x+dx]&3==1)
    enter("vila","tue",18,x,y,face)
    tap(8)
    require(lib.curator_qa_dialogue() and out()[slot][6]==1,"Petting")
    tap(0)
    tap(0)
    # A shopkeeper answers along the whole width of the counter, but not from beyond it.
    served=0
    for i,r in enumerate(rooms):
        if not r["indoor"]: continue
        lib.curator_qa_crowd(i,week["tue"],10)
        for slot,(x,y,_,kind,*_) in out().items():
            if kind!=2 or y+2>=len(r["floor"]) or r["floor"][y+1][x] or (slot<len(r["spots"]) and r["spots"][slot][7]): continue
            for aside in (0,1,2):
                if x+aside>=len(r["floor"][0]) or not r["floor"][y+2][x+aside] or r["floor"][y+1][x+aside]: continue
                u,v=x+aside,y+2
                if any(s!=slot and abs(p[0]-u)+abs(p[1]-v)<4 for s,p in out().items()): continue
                if any(sp[0]-1<=u<=sp[0]+sp[2] and sp[1]-1<=v<=sp[1]+sp[3] for sp in r["spots"] if (sp[0],sp[1])!=(x,y)): continue
                enter(r["key"],"tue",10,x+aside,y+2,1)
                tap(8)
                require(lib.curator_qa_dialogue() or said()[0],(r["key"],x,y,aside,"no answer across the counter"))
                served+=1
                tap(0)
                tap(0)
    require(served>=10,served)
    # Whoever is walking keeps walking: nobody ends up trapped behind a group.
    walked=0
    require(lib.curator_qa_world_scene(order.index("vila"),8,18,18),"vila")
    for i,r in enumerate(rooms):
        for day,hour in (("tue",8),("sat",18)):
            if not lib.curator_qa_crowd(i,week[day],hour): continue
            path={}
            for _ in range(24):
                require(lib.curator_qa_world_tick(100)>=0,(r["key"],day,hour,"collision"))
                for slot,(x,y,_,kind,*_) in out().items():
                    if kind==1: path.setdefault(slot,[]).append((x,y))
            for slot,at in path.items():
                if len(at)<24 or len(set(at))==1: continue
                walked+=1
                require(len(set(at[12:]))>1,(r["key"],day,hour,slot,at[-1],"stuck"))
    require(walked>400,walked)
    lib.curator_qa_world_restart()
    print(f"People OK: {walked} walkers, {seen} passers-by, {groups} groups, {len(spoken)} answers, {len(heard)} overheard, {turned} turns, {served} counters")


def streets(session,rooms):
    """People are out for a reason: most of them walk, they go in and out of doors, and they let the cars by before crossing."""
    lib=session.lib
    order=[r["key"] for r in rooms]
    crossed=waited=doors=out=busy=0
    for room,day,hour in (("akihabara",5,14),("akihabara",1,20),("electric_sul",5,20),("shibuya_97",5,14),("kyoto_santuario",1,14),
                          ("osaka_den",5,14),("chicago_ave",5,14),("venice",5,14),("venice",1,20),("times_square",5,14),
                          ("vila",5,18),("centro",1,10),("centro",5,20),("frei_serafim",1,17),("parque_potycabana",6,17)):
        floor=rooms[order.index(room)]["floor"]
        require(lib.curator_qa_crowd(order.index(room),day,hour)>0,(room,day,hour,"nobody in the street"))
        last,still,gone,here,moved,cars={},{},{},set(),set(),[]
        for tick in range(2400):
            require(lib.curator_qa_world_tick(1)>=0,(room,day,hour,"collision"))
            row,now=(ctypes.c_int*10)(),{}
            for slot in range(40):
                if lib.curator_qa_person(slot,row) and row[3]==1: now[slot]=(row[0],row[1])
            for slot in last.keys()-now.keys(): gone[slot]=last[slot]
            for slot,(x,y) in now.items():
                here.add(slot)
                doors+=gone.pop(slot,None)==(x,y)
                u,v=last.get(slot,(x,y))
                if (u,v)==(x,y):
                    still[slot]=still.get(slot,0)+1
                    continue
                moved.add(slot)
                if v!=y and floor[v][u]&3==1 and floor[y][x]&3==3:
                    crossed+=1
                    waited+=still.get(slot,0)>40
                    lanes,w={y},y
                    while floor[w][x]&3==3: lanes.add(w); w+=y-v
                    for cx,cy,left,speed,yielding,half in cars:
                        gap=(x*32+16-cx)*(-1 if left else 1)
                        near=abs(gap)<half+20 or 0<gap<half+70*speed and not yielding
                        require(cy//32 not in lanes or not near or still.get(slot,0)>300,(room,day,hour,slot,x,y,gap,"stepped in front of a car"))
                still[slot]=0
            last=now
            car=(ctypes.c_int*6)()
            cars=[tuple(car) for i in range(8) if lib.curator_qa_car(i,car)]
        require(2*len(moved)>=len(here),(room,day,hour,len(moved),len(here),"a street of statues"))
        out+=len(here)
        busy+=len(moved)
    require(crossed>20 and waited>5 and doors>5,(crossed,waited,doors))
    lib.curator_qa_world_restart()
    print(f"Streets OK: {busy} of {out} people on the move, {crossed} crossings, {waited} after waiting for cars, {doors} in and out of doors")


def windows(session,rooms):
    """By day a street is the same with and without its list of windows. At night every lit pane outshines the wall around it, if no
    street lamp lights that too, and the hero in front of one keeps the colours of the night."""
    lib=session.lib
    order=[r["key"] for r in rooms]
    shot,where=(ctypes.c_uint16*(640*480))(),(ctypes.c_int*14)()
    def picture(draw,*args):
        draw(*args,shot)
        return np.frombuffer(shot,np.uint16).reshape(480,640).copy()
    bright=lambda p:((p>>11)*2.45+(p>>5&63)*2.37+(p&31)*.93).mean()
    panes=body=0
    for room in ("vila","q30","mercado","akihabara","kyoto_santuario","chicago_ave","beira_rio","venice"):
        r=rooms[order.index(room)]
        glass=np.zeros(r["bg"].size[::-1],bool)
        for p in r["panes"]:
            x,y=struct.unpack_from("<2H",p)
            for v,u,across,down in struct.iter_unpack("4B",p[12:]): glass[y+v:y+v+down,x+u:x+u+across]=True
        def body_at(x,y):
            u,v=x*32+16+(r["h"]-y*32-30)//2,y*32+30+(x*32+16)//8
            return np.s_[max(v-60,0):v,max(u-14,0):u+14]
        x,y=max(((x,y) for y,row in enumerate(r["floor"]) for x,f in enumerate(row) if f),key=lambda at:glass[body_at(*at)].sum())
        for hour in (6,8,17,12,21):
            require(lib.curator_qa_world_scene(order.index(room),hour,x,y),(room,x,y))
            session.step_packet()
            lit,plain=picture(lib.curator_qa_world_view,0),picture(lib.curator_qa_world_view,1)
            if hour==21: break
            require((lit==plain).all(),(room,hour,"a window shines by day"))
            noon=lit
        lib.curator_qa_world_where(where)
        ox,oy=where[10:12]
        require(lib.curator_qa_world_scene(order.index(room),12,x,y),room)
        empty=picture(lib.curator_qa_world_bare,ox,oy,0)
        hero=np.zeros_like(glass)
        hero[body_at(x,y)]=True
        window=np.s_[oy:oy+480,ox:ox+640]
        hero=hero[window]&glass[window]&(noon!=empty)
        require((lit==plain)[hero].all(),(room,x,y,"light on somebody in front of a window"))
        body+=hero.sum()
        for p in r["panes"]:
            x,y,_,w,h=struct.unpack_from("<3H2B",p)
            x,y=x-ox,y-oy
            if not (6<=x<=634-w and 6<=y<=474-h): continue
            box=np.s_[y-6:y+h+6,x-6:x+w+6]
            here,free=glass[window][box],(noon==empty)[box]
            pane,wall=here&free,~here&free
            if pane.sum()*2<here.sum() or bright(lit[box][wall])>.6*bright(noon[box][wall]): continue
            require(bright(lit[box][pane])>max(bright(lit[box][wall]),1.2*bright(plain[box][pane])),(room,x,y,"a lit window is not bright"))
            panes+=1
    require(panes>30 and body>500,(panes,body))
    lib.curator_qa_world_restart()
    print(f"Windows OK: {panes} lit windows brighter than their walls, {body} pixels of the hero in front of one")


def talks(session,rooms):
    """Every press gets an answer, nobody repeats themselves, an answer given is remembered next week and doors are answered."""
    lib=session.lib
    for name in ("said","box","memory"): getattr(lib,"curator_qa_"+name).restype=ctypes.c_char_p
    order=[r["key"] for r in rooms]
    row,who=(ctypes.c_int*10)(),(ctypes.c_int*8)()
    def tap(key=-1,frames=5):
        for f in range(frames):
            session.btn_mask=1<<key if key>=0 and not f else 0
            session.step_packet()
    def out(): return {i:tuple(row) for i in range(40) if lib.curator_qa_person(i,row)}
    def box(part): return lib.curator_qa_box(part).decode()
    def said():
        a,b=ctypes.c_int(),ctypes.c_int()
        return lib.curator_qa_said(ctypes.byref(a),ctypes.byref(b)).decode()
    met=boxes=lines=0
    spoken=set()
    for key,day,hour in (("vila",5,17),("mercado",1,9),("escola",1,9),("akihabara",5,17),("chicago_ave",5,17)):
        i=order.index(key)
        floor=rooms[i]["floor"]
        lib.curator_qa_crowd(i,day,hour)
        for slot in out():
            lib.curator_qa_crowd(i,day,hour)
            now=out()
            if slot not in now or now[slot][3]!=1 or not lib.curator_qa_citizen(slot,who): continue
            x,y=now[slot][:2]
            busy={p[:2] for p in now.values()}
            spot=next(((x+dx,y+dy,f) for dx,dy,f in ((0,1,1),(0,-1,0),(-1,0,2),(1,0,3)) if 0<=y+dy<len(floor) and 0<=x+dx<len(floor[0]) and floor[y+dy][x+dx]&3==1 and (x+dx,y+dy) not in busy),None)
            if not spot or not lib.curator_qa_world_scene(i,hour,*spot[:2]): continue
            lib.curator_qa_face(spot[2])
            tap()
            if out().get(slot,(0,0))[:2]!=(x,y) or not lib.curator_qa_citizen(slot,who): continue  # The street may have been cast anew.
            met+=1
            heard=[]
            for press in range(5):
                tap(8)
                if not press and not box(1) and not said() and out().get(slot,(0,0))[:2]!=(x,y): break  # They walked off in that very frame.
                if box(1):
                    require(box(0) and box(2) and box(3) and "{" not in box(1)+box(2)+box(3),(key,slot,box(1)))
                    heard.append(box(1))
                    boxes+=1
                    tap(5)  # The second answer never leaves for a game.
                    tap(8)
                    require(box(1) and "{" not in box(1),(key,slot,heard,"no reply"))
                    tap(8)
                    require(not box(1),(key,slot,"the box stays open"))
                else:
                    require(said() and "{" not in said(),(key,slot,heard,"no answer"))
                    heard.append(said())
                    lines+=1
            if not heard:
                met-=1
                continue
            require(len(set(heard))==len(heard),(key,slot,heard,"said twice"))
            spoken.add(who[0])
    require(met>=20 and boxes>=met//2,(met,boxes))
    require(lib.curator_qa_world_save()==1 and lib.curator_qa_world_restore()==1,"Save what people remember")
    i=order.index("vila")
    lib.curator_qa_crowd(i,4,17)
    lib.curator_qa_crowd(i,5,17)
    back={who[0]:lib.curator_qa_memory(slot) for slot in out() if lib.curator_qa_citizen(slot,who)}
    again=[c for c in spoken if back.get(c)]
    require(len(again)>=3 and not any(back[c] for c in back.keys()-spoken),(len(again),"people from last week, or a stranger who remembers"))
    knocks=0
    for home in range(0,177,11):
        for hour in (2,9,12,20):
            require(lib.curator_qa_knock(home,hour)==1 and said(),(home,hour,"no answer at the door"))
            knocks+=1
    lib.curator_qa_world_restart()
    print(f"Talks OK: {met} people, {lines} lines, {boxes} choices, {len(again)} came back a week later with an answer in mind, {knocks} doors")


def heroes(session,rooms):
    """The sixteen heroes speak for themselves from the first word, ask, remember, show the page of their game to whoever stays, and lead to whoever signs L.I.A."""
    lib=session.lib
    for name in ("said","box","open_game"): getattr(lib,"curator_qa_"+name).restype=ctypes.c_char_p
    games=json.loads((ROOT/"sabado.json").read_text())["games"]
    likes={line["who"]:line for line in json.loads((ROOT/"world/falas.json").read_text()) if "game" in line}
    def tap(key=-1,frames=5):
        for f in range(frames):
            session.btn_mask=1<<key if key>=0 and not f else 0
            session.step_packet()
    def box(part): return lib.curator_qa_box(part).decode()
    def said():
        a,b=ctypes.c_int(),ctypes.c_int()
        return lib.curator_qa_said(ctypes.byref(a),ctypes.byref(b)).decode()
    def reach(room,slot,hour):
        spot,floor=rooms[room]["spots"][slot],rooms[room]["floor"]
        for dx,dy,face in ((0,1,1),(0,-1,0),(-1,0,2),(1,0,3)):
            x,y=spot[0]+dx,spot[1]+dy
            if 0<=y<len(floor) and 0<=x<len(floor[0]) and lib.curator_qa_world_scene(room,hour,x,y):
                lib.curator_qa_face(face)
                tap()
                tap(8)
                if box(1) or said() or lib.curator_qa_dialogue()>0: return True
        return False
    def shut():
        for _ in range(6):
            if lib.curator_qa_dialogue()<=0: return
            tap(0)
    def talk(want,presses=14):
        heard=[]
        for _ in range(presses):
            if box(1):
                heard.append(box(1))
                if s[4] in likes and likes[s[4]]["text"].startswith(box(1)):  # Say yes to their kind of game.
                    tap(8)
                    opened.append(lib.curator_qa_open_game())
                    lib.curator_qa_world_card(games[likes[s[4]]["game"]].encode())
                    require(opened[-1] and opened[-1]==lib.curator_qa_open_game(),(s[4],opened,"another game"))
                    tap(0)
                    require(not lib.curator_qa_open_game(),(s[4],"the card stays open"))
                    continue
                tap(5)
                tap(8)
                heard.append(box(1))
                require(lib.curator_qa_world_save()==1 and lib.curator_qa_world_restore()==1 and not lib.curator_qa_dialogue(),(s[4],"an empty box after the power went off"))
            elif lib.curator_qa_dialogue()>0:
                pages.append(s[4])
                shut()
            elif said(): heard.append(said())
            if want(heard): break
            tap(8)
        return heard
    lib.curator_qa_world_restart()
    cast=[(i,n,s) for i,r in enumerate(rooms) for n,s in enumerate(r["spots"]) if s[4].startswith(("echo_","jp_","us_"))]
    require(len(cast)==16,len(cast))
    lia=next((i,n) for i,r in enumerate(rooms) for n,s in enumerate(r["spots"]) if s[4]=="lia_chair")
    lines=0
    opened,pages=[],[]
    for k,(room,slot,s) in enumerate(cast):
        require(reach(room,slot,16),(s[4],"out of reach"))
        require(said() and not box(1) and lib.curator_qa_dialogue()<=0,(s[4],said(),"the first word is not their own"))
        heard=talk(lambda h:len(h)>=5 and s[4] in pages and len(opened)>k,24)
        require(any("L.I.A" in h for h in heard) and len(set(heard))>=5,(s[4],heard))
        lines+=len(set(heard))
        if k in (2,3):
            require(reach(*lia,19),"Lia")
            asked=box(1)
            shut()
            require(not asked if k==2 else "L.I.A" in asked or "L.I.A" in "".join(talk(lambda h:any("L.I.A" in x for x in h),4)),(k,asked,"when the mystery is solved"))
    lib.curator_qa_world_restart()
    require(len(opened)==16 and len(set(pages))==16,(opened,pages,"games and their pages"))
    print(f"Heroes OK: 16 talk from the first word, {lines} different lines, open the game they like, and Lia owns up after 4 clues")


def stories(session,rooms):
    """Everybody has a story. It comes after the first word, asks for advice, is remembered through a power cut, and ends once on another day."""
    lib=session.lib
    for name in ("said","box","story","gossip","open_game","tell"): getattr(lib,"curator_qa_"+name).restype=ctypes.c_char_p
    PAST,DOUBT,YES,NO,REPLY,_,END,_,GOSSIP=range(9)
    def tell(who,part): return lib.curator_qa_story(who,part).decode()
    def box(part): return lib.curator_qa_box(part).decode()
    def said():
        a,b=ctypes.c_int(),ctypes.c_int()
        return lib.curator_qa_said(ctypes.byref(a),ctypes.byref(b)).decode()
    def tap(key=-1,frames=5):
        for f in range(frames):
            session.btn_mask=1<<key if key>=0 and not f else 0
            session.step_packet()
    def shut():
        for _ in range(8):
            if lib.curator_qa_dialogue()<=0: return
            tap(0)
    row,who=(ctypes.c_int*10)(),(ctypes.c_int*8)()
    lib.curator_qa_world_restart()
    named={}
    for i,r in enumerate(rooms):
        for n,s in enumerate(r["spots"]): named.setdefault(s[4],[]).append((i,n))
    told={s["who"] for s in json.loads((ROOT/"world/historias.json").read_text()) if "who" in s}|{l["who"] for l in json.loads((ROOT/"world/falas.json").read_text()) if "who" in l}
    without={a for a in named if a and not a.startswith("lia_")}-told-{"pacoca_dog","troco","fuba","fuba_deita"}  # Lia is herself; animals keep quiet.
    require(not without,("no story",without))
    # Everybody who has a home, and everybody passing through.
    crowd=[c for c in range(1,0xFF00) if lib.curator_qa_story_of(c)!=-2]
    of={c:lib.curator_qa_story_of(c) for c in crowd}
    require(len(crowd)>1000 and min(of.values())>=0 and of=={c:lib.curator_qa_story_of(c) for c in crowd},(len(crowd),"somebody has no story, or two"))
    from social import identities
    ids=identities()
    cast={a:0xFF00+ids[a] for a in told if lib.curator_qa_story_of(0xFF00+ids[a])>=0}
    whole=lambda text: text.strip()==text!="" and not set(text)&set("{}[]|") and not re.search(r"  |\s[.,!?;:](?!\.)",text) and len(text.encode())<256
    # What anybody can say about a game, theirs or a relative's.
    lines=[t for l in json.loads((ROOT/"world/falas.json").read_text()) if "who" not in l
           for t in [l["text"]]+[v for k in "ab" for f,v in l.get(k,{}).items() if f!="act"]
           if re.search("{(kin)?game}",t) and not re.search("{(work|job|last|played|other)}",t)]
    require(sum("{kingame}" in t for t in lines)>=2,(len(lines),"lines about the game of a relative"))
    related=[c for c in crowd if c<=512 and lib.curator_qa_tell(b"{kin}",c)]
    # With the whole card, with no Game Gear classic on it, and with no classic at all.
    for lacking in ((),(5,),range(7)):
        for p in lacking: require(lib.curator_qa_loved(p,0) and not lib.curator_qa_loved(p,1),(p,"the classics are still on the card"))
        for lang in (0,1):
            lib.curator_qa_set_prefs(1,lang,0,0,0)
            for c in [c for c in crowd if c<=2048]+list(cast.values()):
                for part in range(9):
                    text=tell(c,part)
                    if part==GOSSIP and c>0xFF00: continue
                    require(whole(text),(c,part,text,list(lacking)))
            for c in related: require(all(lib.curator_qa_tell(word,c) for word in (b"{game}",b"{kingame}")),(c,"no game to name",list(lacking)))
            for t in lines:
                for c in related:
                    text=lib.curator_qa_tell(t.split(" || ")[1-lang].encode(),c).decode()
                    require(whole(text),(c,text,list(lacking)))
        lib.curator_qa_loved(-1,0)
    lib.curator_qa_set_prefs(1,1,0,0,0)
    near=lambda c:[c+4*h for h in range(1,3) if c+4*h in of]
    twins=sum(of[c]==of[n] for c in crowd if c<=2048 for n in near(c))
    require(twins*50<len(crowd),(twins,"neighbours with the same story"))
    def reach(room,slot,hour,at=None):
        """Stand beside somebody and face them."""
        floor=rooms[room]["floor"]
        px,py=at or rooms[room]["spots"][slot][:2]
        if any(not s[4] and s[0]<=px<s[0]+s[2] and s[1]<=py<s[1]+s[3] for s in rooms[room]["spots"]): return  # A stall on their tile answers for them.
        for dx,dy,face in ((0,1,1),(0,-1,0),(-1,0,2),(1,0,3)):
            x,y=px+dx,py+dy
            if 0<=y<len(floor) and 0<=x<len(floor[0]) and floor[y][x]&3==1 and lib.curator_qa_world_scene(room,hour,x,y):
                lib.curator_qa_face(face)
                tap()
                if lib.curator_qa_person(slot,row) and tuple(row)[:2]==(px,py): yield
    def advise(c,answer):
        """The doubt is on the screen: choose, read the reply, lose power."""
        require((box(1),box(2),box(3))==(tell(c,DOUBT),tell(c,YES),tell(c,NO)),(c,box(1),tell(c,DOUBT)))
        if answer: tap(5)
        tap(8)
        require(box(1)==tell(c,REPLY+answer) or lib.curator_qa_open_game(),(c,answer,box(1)))
        tap(0 if lib.curator_qa_open_game() else 8)
        shut()
        require(lib.curator_qa_world_save()==1 and lib.curator_qa_world_restore()==1,"save")
    def gossip(c):
        """What the family says about them, by everybody at home but themselves."""
        return [lib.curator_qa_gossip(k).decode() for k in range((c-1&~3)+1,(c-1&~3)+5) if k!=c and k in of]
    # Passers-by, the whole way.
    order=[r["key"] for r in rooms]
    known,waiting,ends={},set(),0
    for n,key in enumerate(("vila","mercado","akihabara","chicago_ave","vila","escola")*2):
        i=order.index(key)
        lib.curator_qa_crowd(i,(5,1)[n%2],(17,9)[n%2])
        for slot in range(40):
            if not lib.curator_qa_person(slot,row) or row[3]!=1 or not lib.curator_qa_citizen(slot,who): continue
            c,at=who[0],tuple(row)[:2]
            if c in known or not next((1 for _ in reach(i,slot,(17,9)[n%2],at)),0): continue
            story=lib.curator_qa_story_of(c)
            tap(8)
            for _ in range(3):  # The first word, now and then something about a relative, then the past.
                if box(1) or said()==tell(c,PAST): break
                tap(8)
            if said()!=tell(c,PAST): continue
            tap(8)
            answer=len(known)&1
            advise(c,answer)
            require(story==lib.curator_qa_story_of(c) and tell(c,PAST) not in known.values(),(c,story,"told by somebody else already"))
            known[c]=tell(c,PAST)
            waiting.add(c)
            require(gossip(c) and all(g and not set(g)&set("{}[]|") for g in gossip(c)),(c,gossip(c),"the family says nothing"))
            # Next week, wherever they are.
            for _ in range(3):
                lib.curator_qa_crowd(i,(4,0)[n%2],3)
                lib.curator_qa_crowd(i,(5,1)[n%2],(17,9)[n%2])
                now=next((s for s in range(40) if lib.curator_qa_citizen(s,who) and who[0]==c and lib.curator_qa_person(s,row)),None)
                if now is None or not next((1 for _ in reach(i,now,(17,9)[n%2],tuple(row)[:2])),0): continue
                if not lib.curator_qa_citizen(now,who) or who[0]!=c: continue  # Stepping up to them drew the street again, with somebody else there.
                tap(8)
                require(said()==tell(c,END+answer),(c,said(),tell(c,END+answer),"how it went"))
                ends+=1
                waiting.remove(c)
                require(any(gossip(c)) or c-1&~3 not in {w-1&~3 for w in waiting},(c,"no news of the other one"))
                require(not any(gossip(c)) or c-1&~3 in {w-1&~3 for w in waiting},(c,gossip(c),"old news"))
                lib.curator_qa_crowd(i,(4,0)[n%2],3)
                lib.curator_qa_crowd(i,(5,1)[n%2],(17,9)[n%2])
                break
            break
    require(len(known)>=8 and ends>=4,(len(known),ends))
    # The cast: their own page, their story, their page again, and the end of it another day.
    first=again=later=0
    away=[]
    for a,c in sorted(cast.items()):
        for (room,slot),day,hour in ((p,d,h) for p in named[a] for d in (5,1,6) for h in (9,16,19,12,21,7,0)):
            lib.curator_qa_crowd(room,day,hour)
            if lib.curator_qa_person(slot,row) and next((1 for _ in reach(room,slot,hour,tuple(row)[:2])),0): break
        else:
            away.append(a)
            continue
        tap(8)
        require(lib.curator_qa_dialogue()>0 and not box(1),(a,"their page comes first"))
        shut()
        for _ in range(3):
            tap(8)
            if said()==tell(c,PAST): break
            shut()
        require(said()==tell(c,PAST),(a,said(),"no story after the page"))
        first+=1
        tap(8)
        advise(c,first&1)
        require(next((1 for _ in reach(room,slot,hour)),0),a)
        tap(8)
        require(lib.curator_qa_dialogue()>0 and not box(1),(a,"their page is lost"))
        shut()
        tap(8)
        require(lib.curator_qa_dialogue()>0 and not box(1),(a,"their page is lost after the story"))
        again+=1
        shut()
        lib.curator_qa_crowd(room,(day+1)%7,hour)
        lib.curator_qa_crowd(room,day,hour)
        if not next((1 for _ in reach(room,slot,hour)),0): continue
        tap(8)
        require(said()==tell(c,END+(first&1)),(a,said(),tell(c,END+(first&1))))
        later+=1
        tap(8)
        require(lib.curator_qa_dialogue()>0 and said()!=tell(c,END+(first&1)),(a,"the end comes twice"))
        shut()
    require(first==len(cast) and later>=first*9//10,(len(cast),first,again,later,away))
    lib.curator_qa_world_restart()
    print(f"Stories OK: {len(set(of.values()))} go round among {len(crowd)} people ({twins} pairs of near neighbours share one), {len(known)} passers-by told theirs and {ends} how it ended; all {first} named people told theirs, {later} how it ended")


def answers(session,rooms):
    """Whoever was left alone with their story and answered another question remembers that answer: the story never takes its place."""
    lib=session.lib
    for name in ("box","story"): getattr(lib,"curator_qa_"+name).restype=ctypes.c_char_p
    box=lambda:lib.curator_qa_box(1).decode()
    def tap(key=-1,frames=8):
        for f in range(frames):
            session.btn_mask=1<<key if key>=0 and not f else 0
            session.step_packet()
    def shut():
        for _ in range(8):
            if lib.curator_qa_dialogue()<=0: return
            tap(0)
    lines=[l for l in json.loads((ROOT/"world/falas.json").read_text()) if l["kind"]=="ask" and "who" not in l]
    kept=[[x.strip() for x in re.split(r"{\w+}|\[[^]]*\]",l["text"].split(" || ")[0]) if len(x.strip())>3] for l in lines]
    row,who=(ctypes.c_int*10)(),(ctypes.c_int*8)()
    def beside(room,slot):
        """Step up to somebody of a Saturday afternoon and face them: their number, or 0."""
        floor=rooms[room]["floor"]
        if not lib.curator_qa_person(slot,row) or row[3]!=1: return 0
        px,py=row[0],row[1]
        for dx,dy,face in ((0,1,1),(0,-1,0),(-1,0,2),(1,0,3)):
            x,y=px+dx,py+dy
            if 0<=y<len(floor) and 0<=x<len(floor[0]) and floor[y][x]&3==1 and lib.curator_qa_world_scene(room,16,x,y):
                lib.curator_qa_face(face)
                tap(frames=5)
                if lib.curator_qa_person(slot,row) and (row[0],row[1])==(px,py) and lib.curator_qa_citizen(slot,who): return who[0]
        return 0
    lib.curator_qa_world_restart()
    seen=set()  # A restart keeps whom the player has met, so this hour is one that the other checks leave alone.
    for key in ("vila","mercado","akihabara","chicago_ave","escola","centro","av_juarez"):
        room=[r["key"] for r in rooms].index(key)
        for slot in range(40):
            if len(seen)==8: break
            lib.curator_qa_crowd(room,6,16)
            c=beside(room,slot)
            if not c or c in seen: continue
            doubt,left,told=lib.curator_qa_story(c,1).decode(),False,False
            for _ in range(24):
                tap(8)
                text=box()
                if not text: continue
                left|=text==doubt
                told=left and any(p and all(x in text for x in p) for p in kept)
                if told: tap(8)
                shut()
                if told: break
            if not told: continue
            require(lib.curator_qa_world_save()==1 and lib.curator_qa_world_restore()==1,"save")
            lib.curator_qa_crowd(room,6,16)
            now=next((s for s in range(40) if lib.curator_qa_citizen(s,who) and who[0]==c),None)
            if now is None or beside(room,now)!=c: continue
            for _ in range(8):
                tap(8)
                require(box()!=doubt,(key,c,"their story takes the place of an answer"))
                shut()
            seen.add(c)
    require(len(seen)>=3,(len(seen),"hardly anybody asked something else"))
    lib.curator_qa_world_restart()
    print(f"Answers OK: {len(seen)} people left with their story keep the answer to another question")


def greets(session,rooms):
    """The hi button is heard, never too loud, and whoever is near turns round and answers."""
    lib=session.lib
    lib.curator_qa_said.restype=ctypes.c_char_p
    order=[r["key"] for r in rooms]
    row=(ctypes.c_int*10)()
    def frames(n,key=-1):
        loud=0
        for f in range(n):
            session.btn_mask=1<<key if key>=0 and not f else 0
            packet=session.step_packet()
            size=int.from_bytes(packet[4:6],"little")*4
            if size: loud=max(loud,max(abs(v) for v in memoryview(packet[-size:]).cast("h")[::8]))
        return loud
    def said():
        a,b=ctypes.c_int(),ctypes.c_int()
        text=lib.curator_qa_said(ctypes.byref(a),ctypes.byref(b)).decode()
        return text and (a.value,text)
    answers,abroad=set(),[]
    for key,hour in (("vila",17),("chicago_ave",17),("akihabara",9),("akihabara",20)):
        i,floor=order.index(key),rooms[order.index(key)]["floor"]
        lib.curator_qa_crowd(i,5,hour)
        people=[(row[0],row[1]) for n in range(40) if lib.curator_qa_person(n,row) and row[3]==1]
        free=[(x,y) for y in range(len(floor)) for x in range(len(floor[0])) if floor[y][x]&3==1 and (x,y) not in people]
        near=lambda p:sum(abs(p[0]-x)+abs(p[1]-y)<=3 for x,y in people)
        far=lambda p:min(abs(p[0]-x)+abs(p[1]-y) for x,y in people)
        lib.curator_qa_world_scene(i,hour,*max(free,key=far))
        frames(40)
        quiet=frames(20)
        require(quiet+3000<frames(40,13)<26000,(key,hour,"the voice of the player"))
        def beside():
            """Somewhere with company. Stepping in draws the street again, and people walk on, so look who is really there."""
            for spot in sorted(free,key=near,reverse=True)[:20]:
                if not lib.curator_qa_world_scene(i,hour,*spot): continue
                frames(40)
                if any(lib.curator_qa_person(n,row) and row[3]==1 and abs(row[0]-spot[0])+abs(row[1]-spot[1])<=3 for n in range(40)): return
            require(False,(key,hour,"nobody to greet"))
        beside()
        for _ in range(5):
            require(frames(40,13)<26000,(key,hour,"too loud"))
            require(said(),(key,hour,"nobody answers"))
            answers.add(said()[1])
        frames(160)
        # The other shoulder button says it in the languages of the two other countries.
        for _ in range(2):
            beside()
            require(quiet+3000<frames(40,12)<26000,(key,hour,"the foreign word"))
            abroad.append(said() and said()[1])
            frames(160)
    require(len(answers)>=12 and all(abroad),(answers,abroad))
    replies={" ".join(re.sub(r"{\w+}|\[[^]]*\]"," ",p).split()[-3:]) for l in json.loads((ROOT/"world/falas.json").read_text()) if any("said_" in x for x in l.get("if",[])) for p in l["text"].split(" || ")}
    knows=sum(any(r in a for r in replies) for a in abroad)
    require(knows>=6,(knows,abroad,"nobody notices the language"))
    lib.curator_qa_world_restart()
    print(f"Greetings OK: {len(answers)} different answers to 20 greetings in four streets, {knows} of 8 have something to say about the language")


def homes(session,rooms):
    """Knock on every house: someone lives there, neighbours differ, the way out is the same doorstep, and nobody opens at night."""
    lib=session.lib
    order=[r["key"] for r in rooms]
    shared={r["key"]:r["shared"] for r in rooms if "shared" in r}
    if not shared: return print("Homes: none published")
    lib.curator_qa_said.restype=ctypes.c_char_p
    grid=(ctypes.c_uint8*1200)()
    def tap(key=-1,frames=5):
        for frame in range(frames):
            session.btn_mask=1<<key if key>=0 and not frame else 0
            session.step_packet()
    def at():
        v=lib.curator_qa_world_grid(grid)
        return order[v>>16],v&255,v>>8&255
    def family():
        row=(ctypes.c_int*10)()
        return sorted(tuple(row)[6] for i in range(40) if lib.curator_qa_person(i,row) and row[3]==1)
    def walk(key):
        tap()
        tap(key,40)
    lib.curator_qa_world_restart()
    doors=met=greeted=0
    streets=[r for r in rooms if any(d[4] in shared for d in r["doors"])]
    for r in streets:
        looks=[]
        for x,y,w,_,home,*_ in (d for d in r["doors"] if d[4] in shared):
            i=order.index(r["key"])
            lib.curator_qa_crowd(i,1,18)
            require(lib.curator_qa_world_scene(i,18,x,y+1),(r["key"],x,y,"no doorstep"))
            walk(4)
            require(at()[0]==home,(r["key"],x,y,at(),"the door does not open"))
            doors+=1
            who=family()
            require(who,(r["key"],x,home,"nobody home"))
            met+=len(who)
            looks.append((home,tuple(who)))
            # The first word inside is a welcome.
            row=(ctypes.c_int*10)()
            here=rooms[order.index(home)]
            for slot in range(40):
                if not lib.curator_qa_person(slot,row) or row[3]!=1: continue
                spot=next(((row[0]+dx,row[1]+dy,face) for dx,dy,face in ((0,1,1),(0,-1,0),(-1,0,2),(1,0,3)) if here["floor"][row[1]+dy][row[0]+dx]&3==1),None)
                if spot and doors%9==0:
                    require(lib.curator_qa_enter_home(spot[0],spot[1],spot[2]),spot)
                    tap(8)
                    text=lib.curator_qa_said(ctypes.byref(ctypes.c_int()),ctypes.byref(ctypes.c_int()))
                    require(text and not lib.curator_qa_dialogue(),(home,"no welcome"))
                    greeted+=1
                    break
            # Saving here keeps the doorstep, and leaving goes back to it.
            require(lib.curator_qa_world_save(),"save")
            dx,dy=here["doors"][0][:2]
            require(lib.curator_qa_enter_home(dx,dy-1,0),(home,dx,dy))
            walk(5)
            require(at()==(r["key"],x,y+1),(r["key"],x,y+1,at(),"came out somewhere else"))
            if doors%9==0:
                lib.curator_qa_crowd(i,3,18)
                require(lib.curator_qa_world_scene(i,18,x,y+1),r["key"])
                walk(4)
                again=family()
                require(set(again)&set(who) or not again,(r["key"],x,"another family moved in overnight",who,again))
                require(lib.curator_qa_world_restore() is not None and at()==(r["key"],x,y+1),(r["key"],at(),"the save lost the doorstep"))
        require(len(looks)<2 or all(a!=b for a,b in zip(looks,looks[1:])),(r["key"],looks,"twin neighbours"))
        x,y=next((d[0],d[1]) for d in r["doors"] if d[4] in shared)
        if shared[next(d[4] for d in r["doors"] if d[4] in shared)]=="home":
            require(lib.curator_qa_world_scene(order.index(r["key"]),23,x,y+1),r["key"])
            walk(4)
            require(at()==(r["key"],x,y+1),(r["key"],at(),"open at night"))
    lib.curator_qa_world_restart()
    print(f"Homes OK: {doors} doors in {len(streets)} streets, {met} people, {greeted} welcomes")


def native_social(session):
    """Exercise the real controller path. Only the external launcher is stubbed."""
    from tools.test_v56_features import save_png
    from social import identities
    ids=identities()
    lib=session.lib
    def tap(key=-1):
        for frame in range(7):
            session.btn_mask=1<<key if frame==0 and key>=0 else 0
            session.step_packet()
    require(lib.curator_qa_life_soak(),"30 days of native recommendation cycles and shop circulation")
    lib.curator_qa_world_restart()
    require(lib.curator_qa_world_scene(80,9,22,17),"Téo at CSU")
    tap()
    tap(8)
    tap(9)
    first=lib.curator_qa_tip()
    require(0<first<=20,"Ask for a tip")
    save_png(session.last_rgb565,640,480,OUT/"native-tip.png")
    before=lib.curator_qa_bond(ids["teo_mk"])
    tap(8)
    require(lib.curator_qa_tip()>>8==first,"Tip opens matching POV")
    tap(0)
    require(lib.curator_qa_bond(ids["teo_mk"])==before,"Preview gave credit")
    tap(8)
    tap(8)
    played=[]
    callback=ctypes.CFUNCTYPE(ctypes.c_int,ctypes.c_char_p)(lambda key: played.append(key) or 1)
    lib.curator_world_set_player(callback)
    try:
        tap(8)
        for _ in range(180):
            if played:break
            session.step_packet()
    finally:
        lib.curator_world_set_player(None)
    after=lib.curator_qa_bond(ids["teo_mk"])
    require(len(played)==1 and (after&255)>(before&255) and ((after>>16)&255)==first,"Accepted tip and trust")
    require(lib.curator_qa_world_restore() and lib.curator_qa_bond(ids["teo_mk"])==after,"Social persistence")
    tap()
    tap(9)
    require(0<lib.curator_qa_tip()<=20 and lib.curator_qa_tip()!=first,"Repeated tip after reload")
    tap(0)
    tap(0)
    require(lib.curator_qa_world_scene(80,11,22,17),"News time")
    tap()
    tap(8)
    require((lib.curator_qa_bond(ids["juninho"])>>24)&255==ids["teo_mk"],"News did not reach Juninho")
    tap(0)
    print("Native tips, POV, accepted launch, trust, reload, rotation and news OK")


def music(session,rooms):
    """Every place picks its own song, and every song loops at a steady level without a gap or a click."""
    import array
    import scores
    from weather import raining
    lib=session.lib
    order=[r["key"] for r in rooms]
    def plays(key,hour,want,ride=0,frames=90):
        r=rooms[order.index(key)]
        x,y=VIEWS.get(key,(9,11) if r["indoor"] else next((x,y) for y,row in enumerate(r["floor"]) for x,f in enumerate(row) if f))
        require(lib.curator_qa_world_scene(order.index(key),hour,x,y),key)
        lib.curator_qa_ride(ride)
        session.btn_mask=0
        for _ in range(frames):session.step_packet()
        song=lib.curator_qa_song()
        require(song==scores.SONGS.index(want),(key,hour,want,scores.SONGS[song] if song>=0 else "silence"))
    lib.curator_qa_world_restart()
    wet=next(h for h in range(24) if raining(rooms[order.index("vila")],h))
    plays("vila",9,"day")
    plays("vila",wet,"rain")
    plays("vila",23,"night")
    plays("locadora_promorar",9,"indoor")
    plays("akihabara_loja",9,"japan")
    plays("seattle_studio",9,"usa")
    plays("praca_csu",20,"night")
    require(lib.curator_qa_tale_set(1,4,0,0),"sanfona")
    plays("praca_csu",20,"forro")
    plays("praca_csu",9,"day")
    plays("vila",9,"day",2)
    lib.curator_qa_world_restart()
    for i,name in enumerate(scores.SONGS):
        one=array.array("h",bytes(4))
        loop=lib.curator_qa_score(i,ctypes.c_void_p(one.buffer_info()[0]),1)
        out=array.array("h",bytes(4*(loop+88200)))
        lib.curator_qa_score(i,ctypes.c_void_p(out.buffer_info()[0]),loop+88200)
        loud=[max(out[k:k+44100]) for k in range(0,len(out)-44100,44100)]
        require(500<min(loud) and max(out)<8000 and min(out)>-8000,(name,"level",min(loud),max(out)))
        jump=lambda a,b:max(abs(out[2*k+2]-out[2*k]) for k in range(a,b))
        require(jump(loop-200,loop+400)<=jump(0,loop//2),(name,"click where the song starts again"))
    print(f"Music OK: {len(scores.SONGS)} songs, 10 places and hours")


def scenes(session,rooms,part=0,parts=1):
    """Photograph every place at five hours, let its people walk, and return the most memory used."""
    from tools.test_v56_features import save_png
    lib = session.lib
    peak = 0
    for i,r in list(enumerate(rooms))[part::parts]:
        key = r["key"]
        x,y = VIEWS.get(key,(9,11) if r["indoor"] else next((x,y) for y,row in enumerate(r["floor"]) for x,f in enumerate(row) if f))
        for hr in (8,13,16,19,23):
            require(lib.curator_qa_world_scene(i,hr,x,y), key)
            for _ in range(3):
                session.step_packet()
            save_png(session.last_rgb565,640,480,OUT/f"{key}-{hr}.png")
            if hr==8 and key in ("vila","av_juarez","mercado"):
                for anchor,ax,ay in ([("praca",20,17),("locadora",21,8)] if key=="vila" else [("comercial",25,11)] if key=="av_juarez" else [("feira",16,18),("esquina",28,15)]):
                    require(lib.curator_qa_world_scene(i,hr,ax,ay),anchor)
                    session.step_packet()
                    save_png(session.last_rgb565,640,480,OUT/f"{anchor}.png")
                require(lib.curator_qa_world_scene(i,hr,x,y),key)
            buf = ctypes.create_string_buffer(4096)
            lib.curator_qa_mem_report(buf,len(buf))
            peak = max(peak,json.loads(buf.value)["own_total_bytes"])
            moved = lib.curator_qa_world_tick(1800)
            require(moved >= 0,(key,hr,"collision"))
            for j,sp in enumerate(r["spots"]):
                if sp[7] and sp[11]<=hr<sp[12]:
                    require(moved & (1<<j),(key,sp[4],"stalled"))
    return peak


def native(rooms):
    sys.path.insert(0,str(ROOT.parent))
    from studio import emulator
    emulator.FROGUI_DYLIB = BUILD / "world-ui.dylib"
    emulator.SD_SYMLINK = BUILD / "world-qa-link"
    session = emulator.RealFrogUISession(str(BUILD/"world-sd"))
    lib = session.lib
    lib.curator_qa_set_prefs(1,1,0,0,0)
    lib.curator_qa_goto(0,0,0,0)
    lib.curator_qa_goto(17,0,0,0)
    require(lib.curator_qa_screen()==17,"World unavailable")
    try:
        peak = scenes(session,rooms)
        district_cases(session,rooms)
        letters(session,rooms)
        guide(session,rooms)
        joins(session,rooms)
        side_stories(session,rooms)
        music(session,rooms)
        inserts(session,rooms)
        cabinets(session,rooms)
        mission(session, rooms)
        traverse(session,rooms)
        native_social(session)
        people(session,rooms)
        streets(session,rooms)
        windows(session,rooms)
        talks(session,rooms)
        heroes(session,rooms)
        stories(session,rooms)
        answers(session,rooms)
        greets(session,rooms)
        homes(session,rooms)
        buf = ctypes.create_string_buffer(4096)
        lib.curator_qa_mem_report(buf,len(buf))
        mem = json.loads(buf.value)
        peak = max(peak,mem["own_total_bytes"])
        print("Tracked bytes (maximum across captures)",peak)
        require(peak<4500000,mem)
    finally:
        session.close()


if __name__=="__main__":
    OUT.mkdir(exist_ok=True,parents=True)
    rooms = compose_all_rooms()
    for r in rooms:
        debug(r,OUT)
    if "--offline" not in sys.argv:
        save = BUILD/"world-sd/frogui/curator/world-saturday-cw05.sav"
        prior = {p:p.read_bytes() if p.exists() else None for p in (save,Path(str(save)+".bak"),Path(str(save)+".tmp"))}
        try:
            for path in prior: path.unlink(missing_ok=True)
            native(rooms)
        finally:
            for path,content in prior.items():
                if content is None:
                    path.unlink(missing_ok=True)
                else:
                    path.write_bytes(content)
    if "--offline" not in sys.argv:
        import html
        choices = "".join(f'<option value="{html.escape(r["key"])}">{html.escape(r["pt"])}</option>' for r in rooms)
        page = (ROOT/"gallery.html").read_text().replace("<!--ROOMS-->",choices)
        (OUT.parent/"galeria.html").write_text(page)
    print(OUT)
