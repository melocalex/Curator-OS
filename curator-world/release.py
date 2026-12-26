"""Reproducible release checks, room deltas and atomic local release directories."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import zipfile
import zlib

import build
from composer import check

BASE=build.ROOT.parent
OUT=BASE/"build"
PACK="curator_world.cwp"
ENGINES=("frogui_real.dylib","frogui_libretro_mips.so")


def sha(data):
    return hashlib.sha256(data).hexdigest()


def chunks(blob):
    magic,length,crc=struct.unpack_from("<4sII",blob)
    end=12+length
    check(magic==b"CW05" and zlib.crc32(blob[12:end])==crc,"Invalid pack")
    start=12+build.CAR_TABLE
    count,=struct.unpack_from("<H",blob,start+build.CW_ROOMS*build.ROOM_META_SIZE+build.CW_NODES*build.NODE_STRUCT_SIZE+build.CW_TITLES*2+4)
    check(0<count<=build.CW_ROOMS,"Invalid rooms")
    end+=-end%4
    result={"header":blob[:end]}
    for i in range(count):
        moff,mcrc=struct.unpack_from("<II",blob,start+i*build.ROOM_META_SIZE+10)
        check(moff==end and zlib.crc32(blob[moff:moff+build.MAP_STRUCT_SIZE])==mcrc,f"Invalid map {i}")
        bg,bcrc,ov,n,ocrc=struct.unpack_from("<5I",blob,moff+12)
        check(bg==moff+build.MAP_STRUCT_SIZE and bg<ov<=ov+n<=len(blob) and zlib.crc32(blob[bg:ov])==bcrc
              and zlib.crc32(blob[ov:ov+n])==ocrc,f"Invalid room {i}")
        result[str(i)]=blob[moff:ov+n]
        end=ov+n
    check(len(blob)-end>=960000*len(build.CW_REELS),"Incomplete reel")
    result["reel"]=blob[end:]
    return result


def delta(old,new,path):
    before=chunks(old)
    after=chunks(new)
    with zipfile.ZipFile(path,"w",zipfile.ZIP_DEFLATED) as z:
        z.writestr("manifest",json.dumps([sha(old),sha(new),list(after)]))
        for key,value in after.items():
            if before.get(key)!=value:z.writestr(key,value)
    with zipfile.ZipFile(path) as z:
        previous,target,order=json.loads(z.read("manifest"))
        rebuilt=b"".join(z.read(k) if k in z.namelist() else before[k] for k in order)
        check(sha(old)==previous and sha(rebuilt)==target,"Delta did not reproduce target")


def verify(ref):
    with tempfile.TemporaryDirectory(dir=OUT) as tmp:
        dest=Path(tmp)
        files=subprocess.check_output(["git","archive",ref,"curator-world","curator-data/catalog.tsv"],cwd=BASE)
        subprocess.run(["tar","-xf","-","-C",str(dest)],input=files,check=True)
        subprocess.run([sys.executable,str(dest/"curator-world/build.py")],check=True,cwd=dest)
        result=sha((dest/"build"/PACK).read_bytes())
        check(result==sha((OUT/PACK).read_bytes()),"Local pack differs from Git")
        return result


def stage(files,root):
    check(set(files)=={PACK,*ENGINES},"Release must contain only the pack and two engines")
    check(all(files[k].is_file() and not files[k].is_symlink() and files[k].name==k for k in files),"Unexpected file")
    chunks(files[PACK].read_bytes())
    root.mkdir(parents=True,exist_ok=True)
    check(shutil.disk_usage(root).free>sum(p.stat().st_size for p in files.values())+1048576,"Insufficient space")
    hashes={k:sha(v.read_bytes()) for k,v in files.items()}
    revision=sha(json.dumps(hashes,sort_keys=True).encode())
    final=root/revision
    with tempfile.TemporaryDirectory(dir=root) as tmp:
        dest=Path(tmp)/"version"
        dest.mkdir()
        for k,v in files.items():shutil.copy2(v,dest/k)
        (dest/"manifest.json").write_text(json.dumps(hashes))
        if not final.exists():dest.rename(final)
        check(all(sha((final/k).read_bytes())==v for k,v in hashes.items()),"Release corrupted")
        pointer=dest.parent/"current"
        pointer.symlink_to(revision)
        if (root/"current").is_symlink() and os.readlink(root/"current")!=revision:
            previous=dest.parent/"previous"
            previous.symlink_to(os.readlink(root/"current"))
            previous.replace(root/"previous")
        pointer.replace(root/"current")
    return final


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--ref",default="HEAD")
    parser.add_argument("--delta",type=Path)
    parser.add_argument("--stage",action="store_true")
    args=parser.parse_args()
    print(verify(args.ref))
    if args.delta:delta(args.delta.read_bytes(),(OUT/PACK).read_bytes(),OUT/"rooms.zip")
    if args.stage:print(stage({k:OUT/k for k in (PACK,*ENGINES)},OUT/"world-releases"))
