"""Offline geometry proofs and captures from the real preview renderer."""
import ctypes
import json
import sys
from pathlib import Path
from PIL import ImageDraw, Image

from composer import compose_all_rooms, load
from build import ROOT, require

BUILD = ROOT.parent / "build"
OUT = BUILD / "world-review" / "qa"
VIEWS = dict(vila=(29,8),lia=(9,11),loja=(9,10),casa=(10,11),
             av_juarez=(9,11),mercado=(22,14),mercado_in=(9,10),banca=(9,10), q30=(11,11), q27=(19,12),antonieta=(16,10),q33=(24,12))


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
    itinerary = ("lia","vila","loja","vila","casa","vila","av_juarez","banca",
                   "av_juarez","mercado","mercado_in","mercado","av_juarez","vila",
                 "q30","antonieta","q27","vila","q27","antonieta","q30","q33","mercado","q33",
                 "av_juarez","q33","q30","vila")
    # Automatically tour new interiors attached to the existing walking circuit.
    circuit = []
    visited = set(itinerary)
    for key in itinerary:
        circuit.append(key)
        room = next(r for r in rooms if r["key"]==key)
        for door in room["doors"]:
            if door[4] not in visited:
                circuit.extend([door[4],key])
                visited.add(door[4])
    require(visited=={r["key"] for r in rooms},"Missing rooms in walkthrough")
    for target in circuit:
        for attempt in range(100):
            state = lib.curator_qa_world_grid(grid)
            require(state>=0,"World closed")
            r = rooms[state>>16]
            if r["key"]==target:
                require(attempt>0, target)
                break
            dx,dy,w,h,*_ = next(d for d in r["doors"] if d[4]==target)
            cols = r["w"]//32
            start = (state&255,(state>>8)&255)
            todo,seen = deque([(*start,None)]),{start}
            button = None
            while todo and not button:
                x,y,first = todo.popleft()
                for ox,oy,key in [(0,-1,4),(0,1,5),(-1,0,6),(1,0,7)]:
                    u,v = x+ox,y+oy
                    if dx<=u<dx+w and dy<=v<dy+h:
                        button = first or key
                        break
                    if (u,v) not in seen and 0<=u<cols and 0<=v<r["h"]//32 and grid[v*cols+u]:
                        seen.add((u,v))
                        todo.append((u,v,first or key))
            step(button)
            total += 1
        else:
            raise ValueError((r["key"],start,target))
    timings.sort()
    report=dict(loads=loads,frames=len(trace),p_us={p:timings[len(trace)*p//100] for p in (50,95,99)},
                wait=lib.curator_qa_world_wait())
    (OUT/"profile.json").write_text(json.dumps(report))
    (OUT/"controls.json").write_text(json.dumps(trace))
    import subprocess
    subprocess.run([str(BUILD/"world-preview"),"--check-input",str(OUT/"controls.json")],check=True)
    print(len(circuit),"controller transitions,",total,"steps including waits")



def mission(session, rooms):
    from tools.test_v56_features import save_png
    from build import episode
    names = list(episode()["nodes"])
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
        state = lib.curator_qa_world_progress()
        require((state&255)==names.index(node)+1 and (state>>16)==mask,(node,mask,state))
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
    scene("casa",15,6)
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

    # Both orders, premature reward, repeated clue and restoration.
    stops = [("escola",9,7,"mapa",64), ("oficina",9,8,"tempo",128)]
    for first,second in (stops,stops[::-1]):
        lib.curator_qa_world_restart()
        for _ in range(2):
            scene(*first[:3])
            press(8)
            check("q_dupla_"+first[3],first[4])
        require(lib.curator_qa_world_restore()==1,"Clue save did not restore")
        scene("venda",9,8)
        press(8)
        check("q27",first[4])
        scene(*second[:3])
        press(8)
        check("q_dupla_"+second[3],192)
        scene("venda",9,8)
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



def native(rooms):
    sys.path.insert(0,str(ROOT.parent))
    from studio import emulator
    from tools.test_v56_features import save_png
    emulator.FROGUI_DYLIB = BUILD / "world-ui.dylib"
    emulator.SD_SYMLINK = BUILD / "world-qa-link"
    session = emulator.RealFrogUISession(str(BUILD/"world-sd"))
    lib = session.lib
    lib.curator_qa_set_prefs(1,1,0,0,0)
    lib.curator_qa_goto(0,0,0,0)
    lib.curator_qa_goto(17,0,0,0)
    require(lib.curator_qa_screen()==17,"World unavailable")
    try:
        peak = 0
        for i,r in enumerate(rooms):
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
        mission(session, rooms)
        traverse(session,rooms)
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
