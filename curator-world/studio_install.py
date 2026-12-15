"""Install a verified release to the existing local macOS Arcade Studio only."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time
from urllib.request import urlopen

from release import OUT, BASE, PACK, ENGINES, sha
from composer import check
from build import publish


def idle(root):
    with urlopen("http://127.0.0.1:8765/api/roots",timeout=3) as res:
        paths=[Path(r["path"]).resolve() for r in json.load(res)["roots"]]
    check(paths==[root] and Path("/tmp/r36hd_sd").resolve()==root,"Studio root changed")
    check(not (root/"cubegm/frogui_launch.txt").exists(),"Game pending")
    sockets=subprocess.check_output(["lsof","-nP","-iTCP:8765"],text=True)
    check("LISTEN" in sockets and "ESTABLISHED" not in sockets,"Active session")


def verify(root):
    sys.path.insert(0,str(BASE))
    from studio import emulator
    with tempfile.TemporaryDirectory() as tmp:
        emulator.SD_SYMLINK=Path(tmp)/"verify"
        session=emulator.RealFrogUISession(str(root))
        try:
            session.lib.curator_qa_goto(0,0,0,0)
            session.lib.curator_qa_goto(17,0,0,0)
            for _ in range(4):session.step_packet()
            check(session.lib.curator_qa_screen()==17 and session.lib.curator_qa_world_version()==1,
                  "Studio failed to load World")
        finally:session.close()


def install():
    label="local.curator.arcade.studio"
    info=subprocess.check_output(["launchctl","list",label],text=True)
    check(str(BASE) in info,"Studio uses another checkout")
    root=Path("/tmp/r36hd_sd").resolve(strict=True)
    idle(root)
    folder=OUT/"world-releases/current"
    hashes=json.loads((folder/"manifest.json").read_text())
    for key in (PACK,*ENGINES):
        check(sha((OUT/key).read_bytes())==hashes[key]==sha((folder/key).read_bytes()),key)
    target=root/"frogui/curator"/PACK
    check(not target.is_symlink() and target.resolve().is_relative_to(root),"Unexpected pack path")
    before=target.read_bytes()
    new=(folder/PACK).read_bytes()
    check(shutil.disk_usage(target.parent).free>len(new)+1048576,"Low space")
    backup=OUT/("backup-"+sha(before)+".cwp")
    if not backup.exists():publish(backup,before)
    check(backup.read_bytes()==before,"Backup mismatch")
    idle(root)
    check(target.read_bytes()==before,"Pack changed")
    mode=target.stat().st_mode & 0o777
    try:
        publish(target,new)
        target.chmod(mode)
        subprocess.run(["launchctl","kickstart","-k",f"gui/{os.getuid()}/{label}"],check=True)
        for _ in range(20):
            time.sleep(.5)
            try:
                idle(root)
                break
            except OSError:continue
        else:raise RuntimeError("Restart failed")
        verify(root)
        check(sha(target.read_bytes())==hashes[PACK],"Studio pack mismatch")
    except Exception:
        if target.read_bytes()==new:
            publish(target,before)
            target.chmod(mode)
        raise
    print("Studio CW05 capability 1",hashes[PACK],"backup",backup)


if __name__=="__main__":install()
