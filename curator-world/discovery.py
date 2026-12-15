"""Build offline game pools from the local Studio catalog, without launching games."""
import csv
import hashlib
import json
import re
import unicodedata
from pathlib import Path


from build import publish
from composer import check
from missions import identifier


def normalize(title):
    title = re.sub(r"\s*[\[(](?:rev|revision|version|v\d|usa|europe|brazil|japan).*?[\])]","",title,flags=re.I)
    return "".join(c for c in unicodedata.normalize("NFKD",title.casefold()) if c.isalnum())


def resolve_game(row,root):
    # The Studio mirror can keep the original device folders beside roms/.
    folders={"snes":"SFC","sega":"MD","gg":"GG","sms":"SMS","gb":"GB","gbc":"GBC","gba":"GBA"}
    for field in ("ptbr_path","orig_path"):
        raw=row.get(field,"")
        if not raw:continue
        relative=Path(raw.removeprefix("/mnt/sdcard/"))
        paths=[root/relative]
        platform=row.get("platform")
        if platform in folders and relative.parent==Path("roms")/platform:
            paths.append(root/folders[platform]/relative.name)
        for path in paths:
            path=path.resolve()
            if not path.is_relative_to(root):continue
            try:
                with path.open("rb") as f:
                    if f.read(1):return field,str(path.relative_to(root))
            except FileNotFoundError:continue
            except OSError as error:return "error:"+str(error),""
    return "missing",""


def pool(catalog,root,platforms):
    unique,errors={},{}
    with catalog.open(encoding="utf8") as stream:
        for row in csv.DictReader(stream,delimiter="\t"):
            if row["platform"] not in platforms: continue
            lang,local=resolve_game(row,root)
            if lang=="missing": continue
            if lang.startswith("error:"):
                errors[row["id"]]=lang
                continue
            key=normalize(row["title"])
            item={k:row[k] for k in ("id","title","genre","platform")}
            item["path"]=local
            item["pt"]=lang=="ptbr_path"
            item["series"]=normalize(re.split(r"\s+(?:\d+|[IVX]+|[-:])(?=\s|$)",row["title"])[0])
            if key not in unique or (item["pt"] and not unique[key]["pt"]):
                unique[key]=item
    return {r["id"]:r for r in unique.values()},errors


class Deck:
    def __init__(self,items,seed,quotas=None,limit=1,state=None):
        self.items=items
        self.quotas=quotas or {}
        self.limit=limit
        check(limit>=1 and all(v>0 for v in self.quotas.values()),"Bad recommendation limits")
        self.state=state or dict(seed=seed,index=0,cycle=[],last="",series=[],genres={},platforms={})
        self.refused=set()

    def draw(self):
        s=self.state
        eligible=set(self.items)-self.refused
        if not eligible:return None
        ids=eligible-set(s["cycle"])
        if not ids:
            s["cycle"]=[]
            ids=eligible
        if len(ids)>1: ids.discard(s["last"])
        recent=s["series"][-self.limit:]
        if len(recent)==self.limit and len(set(recent))==1:
            ids={k for k in ids if self.items[k]["series"]!=recent[0]} or ids
        def cost(k):
            item=self.items[k]
            platform=item["platform"]
            weight=self.quotas.get(platform,1)
            noise=hashlib.sha256(f"{s['seed']}:{s['index']}:{k}".encode()).hexdigest()
            return ((s["platforms"].get(platform,0)+1)/weight,s["genres"].get(item["genre"],0),noise)
        game=min(ids,key=cost)
        item=self.items[game]
        reason=dict(seed=s["seed"],index=s["index"],cost=cost(game),eligible=len(ids))
        s["cycle"].append(game)
        s["index"]+=1
        s["last"]=game
        s["series"]=(recent+[item["series"]])[-self.limit:]
        for key in ("platform","genre"):
            counts=s[key+"s"]
            counts[item[key]]=counts.get(item[key],0)+1
        return dict(game=item,reason=reason)


def recommend(config,work):
    root=Path(config["root"]).resolve()
    catalog=root/"frogui/curator/catalog.tsv"
    platforms=config["platforms"]
    if "cores" in config:
        platforms=[name for name in platforms if name in config["cores"]
                   and Path(config["cores"][name]).is_file()]
    stamp=hashlib.sha256(b"pool-v2"+catalog.read_bytes()+str(root).encode()+json.dumps(sorted(platforms)).encode()).hexdigest()
    cache=work/"pools"/(stamp+".json")
    if config.get("refresh") or not cache.exists():
        publish(cache,json.dumps(pool(catalog,root,platforms)).encode())
    items,errors=json.loads(cache.read_text())
    profile=work/"profiles"/(identifier(config["profile"])+".json")
    state=json.loads(profile.read_text()) if profile.exists() else None
    deck=Deck(items,config.get("seed",1),config.get("quotas"),config.get("limit",1),state)
    deck.refused.update(config.get("refused",[]))
    picks=[]
    for _ in range(min(24,config.get("count",1))):
        while True:
            pick=deck.draw()
            if not pick:break
            game=pick["game"]
            status,_=resolve_game({"orig_path":game["path"]},root)
            if status=="orig_path":
                picks.append(pick)
                break
            deck.refused.add(game["id"])
            errors[game["id"]]=status
    if config.get("save"):publish(profile,json.dumps(deck.state).encode())
    return dict(picks=picks,errors=errors,catalog=stamp)
