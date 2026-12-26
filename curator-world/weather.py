"""Encode a map's named effect preset and local overrides in three CW05 bytes."""
from composer import check, load


def raining(room, hour):
    """Whether the first day of a journey has rain in this room at this hour."""
    bits,start,end = encode(room)
    return bool(bits>>2 & 3) and (start <= hour < end if start < end else hour >= start or hour < end)


def encode(room):
    presets = load("weather.json")
    inside = room["indoor"]
    name = room.get("weather", "inside" if inside else "street")
    check(name in presets, f"{room['key']}: unknown weather {name}")
    fx = presets[name] | room.get("effects", {})
    check(set(fx) <= {"rain","leaves","fireflies","wind","dust"}, f"Unknown effect in {fx}")
    wind = fx.get("wind", room.get("wind", 0))
    check(type(wind) is int and 0 <= wind <= 3, f"Wind must be 0..3 in {room['key']}")
    start = end = level = 0
    rain = fx.get("rain")
    if rain is not None:
        check(not inside and isinstance(rain,dict) and set(rain)=={"hours","strength"}, "Outdoor rain needs hours and strength")
        start,end = rain["hours"]
        level = rain["strength"]
        check(all(type(v) is int for v in (start,end,level)) and 0<=start<24 and
              0<=end<=24 and start!=end and 1<=level<=3, f"Invalid rain schedule {rain}")
    bits = wind | level << 2
    for i,key in enumerate(("leaves","fireflies","dust")):
        value = fx.get(key, True)
        check(type(value) is bool, f"Expected boolean for {key}")
        if not value:
            bits |= 16 << i
    return bits,start,end
