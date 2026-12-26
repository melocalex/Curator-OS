"""Lower ordered, bilingual encounters to existing CW05 nodes and save flags."""
import re
from composer import check, load, WORLD


def identifier(value):
    check(isinstance(value, str) and re.fullmatch("[a-z][a-z0-9_]*", value), f"Invalid ID {value!r}")
    return value


def graph(steps):
    """Validate a DAG with a single reward and count valid orders without enumerating permutations."""
    check(isinstance(steps,list) and 2 <= len(steps) <= 15, "Expected 2..15 steps")
    ids = [identifier(s["id"]) for s in steps]
    check(len(set(ids)) == len(ids), "Duplicate step ID")
    deps = {}
    either = set()
    for i, step in enumerate(steps):
        before = step.get("after", ids[max(i-1,0):i])
        if "any" in step:
            check("after" not in step and step["any"],"Choose any or after")
            before=step["any"]
            either.add(ids[i])
        check(isinstance(before,list) and all(k in ids for k in before) and
              len(set(before))==len(before), f"{ids[i]}: invalid dependencies {before}")
        deps[ids[i]] = before
    masks = [sum(1 << ids.index(k) for k in deps[key]) for key in ids]
    goal = (1 << len(ids))-1
    paths = {0:1}
    ancestors=set()
    pending=[ids[-1]]
    while pending:
        current=pending.pop()
        if current not in ancestors:
            ancestors.add(current)
            pending.extend(deps[current])
    check(ancestors==set(ids),"Reward can bypass a required step")
    visiting=set()
    checked=set()
    def visit(key):
        check(key not in visiting,"Dependency cycle")
        if key not in checked:
            visiting.add(key)
            for dep in deps[key]: visit(dep)
            visiting.remove(key)
            checked.add(key)
    visit(ids[-1])
    wins=0
    for state in range(goal):
        if state not in paths:
            continue
        for i, needed in enumerate(masks):
            bit = 1 << i
            ready = bool(state & needed) if ids[i] in either else state & needed == needed
            if (state & bit) or not ready:
                continue
            nxt = state | bit
            if i==len(ids)-1:
                wins+=paths[state]
                continue
            paths[nxt] = paths.get(nxt,0)+paths[state]
    check(wins,"No reachable ending")
    return dict(dependencies=deps,any_of=sorted(either),orders=wins,states=len(paths)+1,reward=ids[-1])


def install(data, rooms, quest, spec):
    identifier(quest)
    steps = spec["steps"]
    game = spec["game"]
    check(set(spec) == {"steps", "game"} and game in data["games"], f"{quest}: unknown game or fields")
    check(isinstance(steps, list) and len(steps) >= 2, f"{quest}: need two or more steps")
    deps = graph(steps)["dependencies"]
    keys = [f"q_{quest}_{identifier(s['id'])}" for s in steps]
    flags = data.setdefault("milestones", {})
    nodes = data["nodes"]
    check(len(flags)+len(keys) <= 15, f"{quest}: only {15-len(flags)} flags free")
    for i, (key, step) in enumerate(zip(keys, steps)):
        final = i == len(steps)-1
        fields = {"id", "room", "at", "pt", "en"} | (set() if final else {"hint"})
        check(set(step)-{"after","any","reward_if"} == fields, f"{key}: expected {sorted(fields)}")
        check(key not in nodes and key not in flags, f"{key}: duplicate step")
        from composer import room_id
        room = rooms.get(room_id(step["room"]))
        check(room is not None, f"{key}: unknown room {step['room']}")
        target = step["at"]
        matches = [s for s in room["spots"] if s[9] == [target]]
        check(len(matches) == 1 and target in nodes and not target.startswith("q_"),
              f"{key}: need one unused single-dialogue interaction '{target}' in {room['key']}")
        options = [["Jogar", "Play", "!"+game]] if final else []
        options.append(["Conversar", "Talk", target])
        node = dict(who=nodes[target]["who"], pt=step["pt"], en=step["en"], options=options, grant=key)
        required = [f"q_{quest}_{k}" for k in deps[step["id"]]]
        if required:
            node.update(requires=required[0] if len(required)==1 else required, otherwise=target)
        if "any" in step:
            node["any_of"]=True
        if "reward_if" in step:
            rule=step["reward_if"]
            check(final and rule["game"] in data["games"] and rule["flag"] in flags,key)
            node["reward_if"]=rule
        nodes[key] = node
        flags[key] = {}
        if not final:
            hint = step["hint"]
            check(isinstance(hint,dict) and set(hint)=={"pt","en"}, f"{key}: expected pt/en hint")
            flags[key] = dict(hint, until=keys[-1] if any("after" in s or "any" in s for s in steps) else keys[i+1])
        matches[0][9][:] = [key]


def expand(data, rooms, locked):
    paths = (WORLD/"missions").glob("*.json")
    # Preserve published save order even when a new filename sorts first.
    entries = [(p.stem, load("missions/"+p.name)) for p in paths]
    order = {flag:i for i,flag in enumerate(locked)}
    def rank(entry):
        key, spec = entry
        first = next(iter(spec.get("steps", [])), {})
        return order.get(f"q_{key}_{first.get('id')}", len(order)), key
    by_room = {r["key"]:r for r in rooms}
    for key, spec in sorted(entries, key=rank):
        try:
            install(data, by_room, key, spec)
        except (KeyError, TypeError, ValueError) as exc:
            raise ValueError(f"world/missions/{key}.json: {exc}") from exc
    return data
