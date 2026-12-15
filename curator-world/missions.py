"""Lower ordered, bilingual encounters to existing CW05 nodes and save flags."""
import re
from composer import check, load, WORLD


def identifier(value):
    check(isinstance(value, str) and re.fullmatch("[a-z][a-z0-9_]*", value), f"Invalid ID {value!r}")
    return value


def install(data, rooms, quest, spec):
    identifier(quest)
    steps = spec["steps"]
    game = spec["game"]
    check(set(spec) == {"steps", "game"} and game in data["games"], f"{quest}: unknown game or fields")
    check(isinstance(steps, list) and len(steps) >= 2, f"{quest}: need two or more steps")
    keys = [f"q_{quest}_{identifier(s['id'])}" for s in steps]
    flags = data.setdefault("milestones", {})
    nodes = data["nodes"]
    check(len(flags)+len(keys) <= 15, f"{quest}: only {15-len(flags)} flags free")
    for i, (key, step) in enumerate(zip(keys, steps)):
        final = i == len(steps)-1
        fields = {"id", "room", "at", "pt", "en"} | (set() if final else {"hint"})
        check(set(step) == fields, f"{key}: expected {sorted(fields)}")
        check(key not in nodes and key not in flags, f"{key}: duplicate step")
        room = rooms.get(step["room"])
        check(room is not None, f"{key}: unknown room {step['room']}")
        target = step["at"]
        matches = [s for s in room["spots"] if s[9] == [target]]
        check(len(matches) == 1 and target in nodes and not target.startswith("q_"),
              f"{key}: need one unused single-dialogue interaction '{target}' in {room['key']}")
        options = [["Jogar", "Play", "!"+game]] if final else []
        options.append(["Conversar", "Talk", target])
        node = dict(who=nodes[target]["who"], pt=step["pt"], en=step["en"], options=options, grant=key)
        if i:
            node.update(requires=keys[i-1], otherwise=target)
        nodes[key] = node
        flags[key] = {}
        if not final:
            hint = step["hint"]
            check(isinstance(hint,dict) and set(hint)=={"pt","en"}, f"{key}: expected pt/en hint")
            flags[key] = dict(hint, until=keys[i+1])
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
