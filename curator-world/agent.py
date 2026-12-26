"""Offline content workflow. Author PNGs externally, change JSON, verify before promotion."""
import argparse
import hashlib
import json
import base64
import io
from PIL import Image
import tempfile
from pathlib import Path
from unittest.mock import patch

import build
import composer
from qa import debug

ROOT = build.ROOT
WORK = ROOT.parent / "build/world-review"


def digest(data):
    return hashlib.sha256(data).hexdigest()


def encode(obj):
    return (json.dumps(obj,ensure_ascii=False,indent=2)+"\n").encode()


def index():
    data = build.episode()
    return dict(games=list(data["games"]),scenes=composer.load("index.json"),cast=list(composer.load("cast.json")),
                nodes=list(data["nodes"]),
                milestones=list(data.get("milestones",{})))


def sources():
    names = {s["sheet"] for k in ["assets","tiles","cast"] for s in composer.load(k+".json").values()}
    direction = build.read("direction.json")
    names.update(s["file"] for s in direction["assets"].values())
    names.update(direction["insert"]["reels"].values())
    names.update("history/"+key+".png" for key in ("playing_pov","consoles_pov") if (ROOT/"assets"/"history"/(key+".png")).is_file())
    names.update(p[0] for p in composer.load("portraits.json"))
    indexed={}
    for name in sorted(names):
        key=Path(name).stem
        if key in indexed:
            key=str(Path(name).with_suffix("")).replace("/","_")
        build.require(key not in indexed, f"Duplicate source {key}")
        indexed[key]=name
    for folder in ("cidade","chao"):  # Street pictures, one file each, placed by street.py.
        indexed.update((folder+"_"+p.stem,folder+"/"+p.name) for p in sorted((ROOT/"assets"/folder).glob("*.png")))
    return indexed


def jobs(files):
    direction = build.read("direction.json")
    catalog = composer.load("assets.json")
    cast = composer.load("cast.json")
    for key,name in files.items():
        if name.startswith(("cidade/","chao/")):  # Painted for the street camera, see art/STYLE.md.
            continue
        specs = {k:v for k,v in (catalog|cast).items() if v["sheet"]==name}
        materials = {k:v for k,v in composer.load("tiles.json").items() if v["sheet"]==name}
        rules = ("Opaque floor and wall only. Keep the whole walkable area free of props and people."
                 if materials else "Transparent cutouts including holes inside objects. No cast shadows.")
        if any(k in cast and len(v.get("cells",[]))==6 for k,v in specs.items()):
            rules += " Six columns per resident. Down A/B, up A/B, right A/B. Same outfit and baseline."
        if name=="pedal.png":
            rules += " Two columns by three rows, down, up, right. Keep the bike wheels aligned."
        if name=="vovo.png":
            rules += " Long white chapisco wall at left, dark iron double gate on right, terracotta behind."
        yield dict(id=key,file=name,layout=specs or materials,prompt=direction["art_direction"]+
                   " Orthographic. Preserve all cell boundaries. "+rules+
                   " No contact shadows. The footprint, doors and pivot must match the layout.")


def review(files, args):
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp).resolve()
        # Compiler reads the catalog relative to its root. Stage only data and image inputs.
        stage = root/"episode"
        stage.mkdir()
        (root/"curator-data").symlink_to(ROOT.parent/"curator-data")
        for name in ["direction.json","music.json","sabado.json","ids.json","world"]:
            (stage/name).symlink_to(ROOT/name)
        hashes = {}
        for key,name in files.items():
            target = stage/"assets"/name
            target.parent.mkdir(parents=True,exist_ok=True)
            data = (args.png if args.png and key==args.asset else ROOT/"assets"/name).read_bytes()
            target.write_bytes(data)
            hashes[key] = digest(data)
        with patch.object(build,"ROOT",stage),patch.object(composer,"ROOT",stage):
            pack = build.compile_world()
            report = dict(sha256=digest(pack),bytes=len(pack),images=hashes,
                          candidate=args.asset,source=args.source)
            dest = WORK/report["sha256"]
            if args.action=="review":
                build.publish(dest/"curator_world.cwp",pack)
                build.publish(dest/"report.json",encode(report))
                for room in composer.compose_all_rooms():
                    debug(room,dest)
                print(dest)
            if args.action=="adopt":
                build.require(args.reviewed==report["sha256"] and
                              json.loads((dest/"report.json").read_text())==report,"Re-review this revision")
                target = ROOT/"assets"/files[args.asset]
                build.publish(dest/"original.png",target.read_bytes())
                build.publish(target,(stage/"assets"/files[args.asset]).read_bytes())
            print(f"CW05 {len(pack)} bytes {report['sha256']}")


def editor():
    """Bundle a portable editor using the same catalog and materials as the pack."""
    def png(image):
        buffer = io.BytesIO()
        image.save(buffer,format="PNG")
        return base64.b64encode(buffer.getvalue()).decode()

    catalog = composer.load("assets.json")
    rooms = composer.named_rooms()
    images = {k:png(composer.cut(spec)) for k,spec in catalog.items()}
    for room in rooms:
        w,h = room["w"],room["h"]
        bg = Image.new("RGB",(w,h))
        composer.tiles(bg,room["ground"])
        images["@"+room["key"]] = png(bg)
    page = (ROOT/"review.html").read_text()
    obj = json.dumps(dict(rooms=rooms,images=images,catalog=catalog)).replace("<","\\u003c")
    path = WORK/"editor.html"
    build.publish(path,page.replace("/*DATA*/null",obj).encode())
    print(path)


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("action",choices=["plan","review","adopt","check","ids","editor","inspect","explain","coverage"])
    cli.add_argument("actor",nargs="?")
    cli.add_argument("--save",type=Path,help="Read a V6 save for inspect/explain")
    cli.add_argument("--hour",type=int,choices=range(24),default=12)
    cli.add_argument("--asset")
    cli.add_argument("--png",type=Path)
    cli.add_argument("--source")
    cli.add_argument("--reviewed")
    args = cli.parse_args()
    if args.action in ("inspect","explain","coverage"):
        import social
        if args.action!="coverage" and not args.actor: cli.error("Supply an actor ID")
        report=social.describe(args.actor,args.hour)
        if args.save:
            if not args.actor: cli.error("--save requires an actor")
            report["state"]=social.inspect_save(args.save.read_bytes(),report["identity"])
        print(encode(report).decode())
        return
    if args.action=="editor":
        return editor()
    files = sources()
    if args.asset:
        build.require(args.asset in files,"Unknown sheet. See plan.")
    if args.action=="plan":
        plan = [j for j in jobs(files) if not args.asset or j["id"]==args.asset]
        build.publish(WORK/"jobs.json",encode(plan))
        print(encode(plan).decode())
        return
    if args.png or args.action=="adopt":
        build.require(args.png and args.asset and args.source and args.action in ("review","adopt"),
                      "Supply --asset, --png and --source with review or adopt")
    import batches
    with batches.locked(composer.WORLD,WORK,build.publish):
        promote(files,args)


def promote(files,args):
    previous = build.read("ids.json")
    for k,values in index().items():
        build.require(values[:len(previous[k])] == previous[k],f"Do not reorder {k}")
    review(files,args)
    if args.action=="ids":
        build.publish(ROOT/"ids.json",encode(index()))


if __name__=="__main__":
    main()
