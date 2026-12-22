"""Validated, reversible edits to existing world data. All paths relative to world/."""
import difflib
import fcntl
from contextlib import contextmanager
import hashlib
import json
from pathlib import Path

from composer import check
from missions import identifier


def sha(content):
    return hashlib.sha256(content).hexdigest()


def target(world, name):
    parts = name.split("/")
    if len(parts)==1:
        check(name in ("tuning","weather","profiles","friends","cases"), f"Unknown settings {name}")
    else:
        check(len(parts)==2 and parts[0] in ("rooms","residents","missions"), f"Unknown target {name}")
        identifier(parts[1])
    path = world/(name+".json")
    check(path.resolve().is_relative_to(world.resolve()) and path.is_file() and not path.is_symlink(), name)
    return path


def prepare(spec, world, edit, encode):
    check(isinstance(spec,dict) and spec, "Expected a nonempty object keyed by target")
    before, after = {}, {}
    for name, change in spec.items():
        path = target(world,name)
        raw = path.read_bytes()
        data = json.loads(raw)
        before[name] = raw
        if name.startswith("rooms/"):
            check(isinstance(change,list), f"{name} needs operations")
            data = edit(data,change)
        else:
            check(isinstance(change,dict) and set(change)<=data.keys(),f"{name}: unknown fields")
            data.update(change)
        after[name] = encode(data)
    return before, after


def commit(world, before, after, publish):
    for name in before:
        check(target(world,name).read_bytes()==before[name],f"{name}: changed since review")
    written = []
    try:
        for name, content in after.items():
            publish(target(world,name),content)
            written.append(name)
    except Exception:
        for name in reversed(written):
            publish(target(world,name),before[name])
        raise


def recover(world,history,publish):
    pending=history/"pending.json"
    if not pending.exists(): return
    record=json.loads(pending.read_text())
    for name,prior in record["before"].items():
        check(target(world,name).read_bytes() in (prior.encode(),record["after"][name].encode()),
              f"{name}: external edit during recovery")
    for name,prior in record["before"].items():
        publish(target(world,name),prior.encode())
    pending.unlink()


@contextmanager
def locked(world,work,publish):
    history = work/"batches"
    history.mkdir(parents=True,exist_ok=True)
    with (history/"lock").open("a") as lock:
        fcntl.flock(lock,fcntl.LOCK_EX)
        recover(world,history,publish)
        yield history


def run(spec, world, work, edit, encode, stage, publish, apply=False, undo=False, expected=None):
    with locked(world,work,publish) as history:
        if undo:
            check(isinstance(spec,str) and len(spec)==64 and all(k in "0123456789abcdef" for k in spec),"Invalid undo ID")
            record = json.loads((history/(spec+".json")).read_text())
            before,after = ({k:v.encode() for k,v in record[key].items()} for key in ("after","before"))
            for name, raw in before.items():
                check(target(world,name).read_bytes()==raw,f"{name}: refusing to overwrite later edits")
        else:
            before,after = prepare(spec,world,edit,encode)
        changes = {"world/"+k+".json":v for k,v in after.items()}
        result = stage(changes,False)
        record = encode({key:{k:v.decode() for k,v in data.items()}
                         for key,data in (("before",before),("after",after))})
        revision = sha(record)
        result.update(applied=apply, revision=revision, diff={name:list(difflib.unified_diff(
            before[name].decode().splitlines(),after[name].decode().splitlines(),n=1,lineterm="")) for name in before})
        if expected:
            check(expected==revision,"Revision changed. Review the diff again.")
        if apply:
            publish(history/(revision+".json"),record)
            pending=history/"pending.json"
            publish(pending,record)
            commit(world,before,after,publish)
            pending.unlink()
        return result
