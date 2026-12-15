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
             av_juarez=(9,11),mercado=(22,14),mercado_in=(9,10),banca=(9,10), q30=(11,11), q27=(19,12),antonieta=(16,10),q33=(24,12),
             av_celso=(18,12),ponto_onibus=(15,12),rua_sul=(20,12),praca_sul=(19,15),lanchonete=(9,10),
             centro=(18,12),fliperama=(9,10),galeria=(9,10),frei_serafim=(20,15),sorveteria=(9,10),
             beira_rio=(14,12),mirante=(19,16),quiosque=(9,10),
             av_walfrido=(16,12),armazem=(9,10),av_wall_ferraz=(18,16),av_alcides=(18,12),rua_rondon=(18,12),colegio_sj=(9,10),
             albertao=(18,15),bar_estadio=(9,10),praca_rio_branco=(18,16),livraria_centro=(9,10),encontro_rios=(18,15),artesanato=(9,10),
             ponte_poty=(19,11),saci=(18,15),padaria_saci=(9,10),promorar=(18,12),locadora_promorar=(9,10),
             zona_leste=(18,12),shopping_arcade=(9,10),sao_benedito=(19,15),
             lourival_parente=(18,12),mercado_lourival=(9,10),bela_vista=(18,15),lanchonete_bv=(9,10),
             ponte_estaiada=(19,11),teatro_4_setembro=(18,15),cafe_teatro=(9,10),rodoviaria=(18,12),
             caixa_dagua=(19,17),clube_dos_100=(19,12),clube_dos_100_piscina=(19,20),fabrica_brahma=(19,14),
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
                      "mirante","quiosque","mirante","aeroporto","saguao_aeroporto",
                      "narita_terminal","akihabara","akihabara_loja","akihabara","akihabara_arcade","akihabara",
                      "kyoto_santuario","kyoto_estudio","kyoto_santuario","shibuya_97","shibuya_tower","shibuya_97",
                      "akihabara","narita_terminal","usa_terminal","chicago_ave","chicago_midway","chicago_ave",
                      "la_e3_plaza","la_e3_hall","la_e3_plaza","california_pier","seattle_campus","seattle_studio",
                      "seattle_campus","chicago_ave","usa_terminal","saguao_aeroporto","aeroporto",
                      "mercado_mafua","aeroporto","mirante",
                      "encontro_rios","artesanato","encontro_rios","mirante","beira_rio",
                      "ponte_poty","frei_serafim","centro")
    # Automatically tour new interiors attached to the existing walking circuit.
    visited=set(itinerary)|set(city_itinerary)
    def detours(leg):
        for key in leg:
            yield key
            room=next(r for r in rooms if r["key"]==key)
            for door in room["doors"]:
                if door[4] not in visited:
                    visited.add(door[4])
                    yield from detours([door[4]])
                    yield key
    circuit=list(detours(itinerary))
    city_itinerary=list(detours(city_itinerary))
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
    walk_leg(circuit)
    # Now ride the city bus into Downtown Teresina (centro) and walk all city districts!
    centro_idx = next(i for i,r in enumerate(rooms) if r["key"]=="centro")
    require(lib.curator_qa_world_scene(centro_idx,10,18,12),"centro bus stop")
    step(None)
    walk_leg(city_itinerary[1:])
    timings.sort()
    report=dict(loads=loads,frames=len(trace),p_us={p:timings[len(trace)*p//100] for p in (50,95,99)},
                wait=lib.curator_qa_world_wait())
    (OUT/"profile.json").write_text(json.dumps(report))
    (OUT/"controls.json").write_text(json.dumps(trace))
    import subprocess
    subprocess.run([str(BUILD/"world-preview"),"--check-input",str(OUT/"controls.json")],check=True)
    print(len(circuit)+len(city_itinerary)-1,"controller transitions,",total,"steps including waits")



def legacy_saves(lib,path):
    """Exercise every historical byte layout without fallback to a valid backup."""
    import struct,zlib
    backup=Path(str(path)+".bak")
    before=path.read_bytes()
    previous=backup.read_bytes() if backup.exists() else None
    try:
        for version,size in enumerate((528,708,756,788,840),1):
            legacy=bytearray(before[:size])
            struct.pack_into("<I",legacy,24,version)
            backup.unlink(missing_ok=True)
            path.write_bytes(legacy+struct.pack("<I",zlib.crc32(legacy)))
            require(lib.curator_qa_world_restore()==1,("legacy",version))
            require(lib.curator_qa_world_save()==1,"Migrate")
            current=path.read_bytes()
            require(len(current)>844 and struct.unpack_from("<I",current,24)[0]==6,"V6 layout")
        print("V1 through V5 migrated to V6 without backup")
    finally:
        path.write_bytes(before)
        if previous is None:backup.unlink(missing_ok=True)
        else:backup.write_bytes(previous)
        require(lib.curator_qa_world_restore()==1,"Restore original fixture")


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
    legacy=bytearray(original[:32+33*12+100])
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



def letters(session, rooms):
    from tools.test_v56_features import save_png
    lib=session.lib
    def press(key):
        for i in range(6):
            session.btn_mask=(1<<key) if not i else 0
            session.step_packet()
    route=[80,2,1,5,106,107,109,111,112,113,115,116,117,118,119,120,121,114,38,73]
    for i,room in enumerate(route):
        r=rooms[room]
        x,y=VIEWS.get(r["key"],(9,11) if r["indoor"] else next((x,y) for y,row in enumerate(r["floor"]) for x,f in enumerate(row) if f))
        require(lib.curator_qa_world_scene(room,9,x,y),r["key"])
        spot={0:7,3:3,18:1}.get(i,0)
        state=i|(32 if i>3 else 0)
        if i==0:
            require(lib.curator_qa_letter_pick(0)==0,"Wrong CSU contact")
        require(lib.curator_qa_letter_pick(spot)==(state|64),("collect",i))
        require(lib.curator_qa_world_restore()==1 and lib.curator_qa_letters()==(state|64),"Letter save")
        press(0)
        press(1)
        press(4)
        if i in (0,3,19):save_png(session.last_rgb565,640,480,OUT/f"letter-{i}.png")
        press(10 if i==3 else 8)
        require(lib.curator_qa_letters()==((i+1)|(32 if i>=3 else 0)),("advance",i,lib.curator_qa_letters()))
        press(0)
    print("20 letters, choice and restoration OK")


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
        district_cases(session,rooms)
        letters(session,rooms)
        mission(session, rooms)
        traverse(session,rooms)
        native_social(session)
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
