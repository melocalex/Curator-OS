"""Reject misspelled configuration fields before compiling the pack."""
import json
import re


def validate(path, data):
    def fields(obj, allowed):
        if not isinstance(obj,dict):
            raise ValueError(f"{path}: expected object")
        unknown=set(obj)-set(allowed.split())
        if unknown:
            key=sorted(unknown)[0]
            text=path.read_text()
            match=re.search(re.escape(json.dumps(key,ensure_ascii=False))+r'\s*:',text)
            line=text.count("\n",0,match.start())+1 if match else 1
            raise ValueError(f"{path}:{line}: unknown field {key}")
    def weather(o):
        fields(o,"wind rain leaves fireflies dust")
        if o.get("rain") is not None:fields(o["rain"],"hours strength")
    name=path.stem
    group=path.parent.name
    if group=="rooms":
        fields(data,"key bounds h ground w spawn wind slip lanes doors en zones indoor pt objects spots weather effects land region shared arcade near")
        fields(data.get("near",{}),"N S W E")
        for d in data.get("doors",[]):fields(d,"area to arrival")
        for l in data.get("lanes",[]):fields(l,"y speed cars direction closed")
        for z in data.get("zones",[]):fields(z,"area shelter no_bike")
        for o in data["objects"]:
            fields(o,"prop_id x link interaction y")
            if "interaction" in o:fields(o["interaction"],"nodes label")
        for s in data.get("spots",[]):fields(s,"h actor route motion w pace y nodes x label facing hours")
        weather(data.get("effects",{}))
    elif group=="missions":
        fields(data,"steps game")
        for s in data["steps"]:
            fields(s,"room en at hint after any pt id reward_if")
            if "hint" in s:fields(s["hint"],"pt en")
            if "reward_if" in s:fields(s["reward_if"],"flag game")
    elif group=="residents":
        fields(data,"actor label x y hours motion route pace facing pt en room game profile")
    elif name=="weather":
        for o in data.values():weather(o)
    elif name=="tuning":
        fields(data,"input_buffer walk_frames run_frames bike_frames gait_px bike_enabled shadows bike_height npc_frames traffic_percent")
    elif name in ("assets","tiles","cast","friends"):
        rules={"assets":"y_sort_offset anchor_y anchor_x solid_rects ground_decal size rect lamp_light cell door_trigger sway sheet roof door",
               "tiles":"sheet period cell mode","cast":"height portrait cells rects sheet grid dye steady",
               "friends":"repeat reunion rain cooldown aliases days rain_stop invite"}
        for o in data.values():fields(o,rules[name])
    elif name=="direction":
        fields(data,"save_edition journal hero assets clock version art_direction insert")
        for o in data["assets"].values():fields(o,"file type brief source grid")
        fields(data["hero"],"sheet cells offsets height")
        fields(data["clock"],"start ticks_per_minute keys")
        fields(data["insert"],"sheet holds reels")
    elif name=="bus":
        if not isinstance(data,list):raise ValueError(f"{path}: expected list")
        for s in data:fields(s,"room arrival mins line pt en desc_pt desc_en")
    elif name=="ids":fields(data,"games scenes cast nodes milestones")
    elif name=="pisos":
        for o in data.values():fields(o,"rows things cabinets")
    elif name=="folk":fields(data,"ramps gaits names")
    elif name=="crowds":
        fields(data,"animals echoes hours cast pets nodes asphalt kinds rooms")
        for v in data["hours"]:fields(v,"room actor hours days")
        for v in data["cast"]:fields(v,"room actor at beside near hours days motion label nodes")
        for v in data["pets"]:fields(v,"owner actor nodes rest rest_nodes rests label")
        for v in data["nodes"].values():fields(v,"who pt en options")
        for rows in data["kinds"].values():
            for v in rows:fields(v,"do who n hours days chance gait dress at area near facing")
    elif name=="music":
        fields(data,"day night indoor rain japan usa forro")
        for song in data.values():
            fields(song,"title about live bpm steps_per_beat swing scale voices bass chord zabumba stick triangle order phrases")
            for p in song["phrases"].values():fields(p,"chords lead")
    elif name=="sabado":
        fields(data,"nodes milestones rental bindings games")
        for v in data["nodes"].values():
            fields(v,"pt who requires grant otherwise en options on_exit reward_if any_of")
            if "reward_if" in v:fields(v["reward_if"],"game flag")
        for v in data.get("bindings",{}).values():fields(v,"pt en")
        for v in data["milestones"].values():fields(v,"pt en until")
        fields(data["rental"],"price games capacity credits days")
    return data
