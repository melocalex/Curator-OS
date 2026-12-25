"""Three-quarter view: gives flat facades a roof seen from above. Everything is cut from the existing sheets."""
from functools import lru_cache

from PIL import Image, ImageChops, ImageDraw

INK = (38, 24, 30, 255)


def solid(im):
    return im.getchannel("A").point(lambda a: 255 if a >= 128 else 0)


def shade(im, gain):
    return Image.merge("RGBA", [*(c.point(lambda v: min(255, round(v*gain))) for c in im.split()[:3]), im.getchannel("A")])


def grown(im, up):
    out = Image.new("RGBA", (im.width, im.height+up))
    out.paste(im, (0, up))
    return out


def outline(im):
    """One dark pixel around a silhouette, like the rest of the art."""
    a = solid(im)
    wide = Image.new("L", im.size)
    for dx, dy in ((1, 0), (-1, 0), (0, -1)):
        wide = ImageChops.lighter(wide, ImageChops.offset(a, dx, dy))
    out = Image.new("RGBA", im.size)
    out.paste(INK, (0, 0), ImageChops.subtract(wide, a))
    out.alpha_composite(im)
    return out


def tiled(texture, size):
    out = Image.new("RGBA", size)
    for y in range(0, size[1], texture.height):
        for x in range(0, size[0], texture.width):
            out.paste(texture, (x, y))
    return out


@lru_cache(maxsize=None)
def textures(cut):
    """Clay tiles come from the porch house, the concrete slab from the pizza parlour."""
    house = cut("varanda")
    clay = house.crop((40, 9, 40+96, 9+24)).convert("RGBA")
    slab = cut("pizzaria_parque")
    return clay, slab


def tall_slope(im, top, eave, rise):
    """A clay roof seen from above: the same slope with more rows of tiles, ridge and eave untouched."""
    h, w = eave-top, im.width
    band = im.crop((0, top, w, eave))
    grey = band.convert("L")
    row = [list(grey.crop((w//4, y, 3*w//4, y+1)).getdata()) for y in range(h)]
    low = round(h*.4)
    step = min(range(6, max(7, h-low-7)), key=lambda n: sum(abs(p-q) for y in range(low, h-n-1) for p, q in zip(row[y], row[y+n]))/(h-n-1-low))
    rises = step*max(1, round(rise/step))
    src, shape = band.load(), solid(band).resize((w, h+rises), Image.Resampling.BILINEAR).load()
    out = grown(im, rises)
    px = out.load()
    for j in range(h+rises):
        y = j if j < low else j-rises if j >= low+rises else low+(j-low) % step
        for x in range(w):
            if shape[x, j] < 128:
                px[x, top+j] = (0, 0, 0, 0)
                continue
            edge = x in (0, w-1) or shape[x-1, j] < 128 or shape[x+1, j] < 128
            r, g, b, al = src[x, y]
            if al < 128 or edge:
                r, g, b, al = INK if edge else src[x, h-6]
            gain = .9+.16*j/(h+rises)
            px[x, top+j] = (min(255, round(r*gain)), min(255, round(g*gain)), min(255, round(b*gain)), 255) if al >= 128 else INK
    return out, rises


def receding(im, clay, rise, depth):
    """A gable facing the street: its roof runs away from the viewer, one slope in the sun and one in the shade."""
    out = Image.new("RGBA", (im.width+rise//4, im.height+rise))
    a = solid(im).load()
    tops = [next((y for y in range(im.height) if a[x, y]), None) for x in range(im.width)]
    peak = min(range(im.width), key=lambda x: tops[x] if tops[x] is not None else im.height)
    body = tiled(clay, (im.width, im.height+rise)).load()
    px = out.load()
    for x, top in enumerate(tops):
        if top is None or top > depth:
            continue
        gain = 1.06 if x < peak else .78
        for y in range(top, top+rise+3):
            r, g, b, _ = body[x, y]
            px[x+max(0, top+rise-y)//4, y] = (min(255, round(r*gain)), min(255, round(g*gain)), min(255, round(b*gain)), 255)
    out = outline(out)
    out.alpha_composite(im, (0, rise))
    return out, rise


def slab(im, art, x0, x1, top, rise, tint):
    """A flat concrete roof with its low wall, behind the parapet."""
    src = art.crop((6, 0, art.width-6, 45))
    straight = Image.new("RGBA", src.size)  # The source narrows towards the back; a leaning roof must not.
    for y in range(src.height):
        span = solid(src.crop((0, y, src.width, y+1))).getbbox()
        if span:
            straight.paste(src.crop((span[0], y, span[2], y+1)).resize((src.width, 1)), (0, y))
    roof = straight.resize((x1-x0, rise+4), Image.Resampling.LANCZOS)
    wide = Image.new("RGBA", roof.size, (*tint, 255))
    roof = Image.composite(ImageChops.multiply(roof, wide), roof, solid(roof))
    up = max(0, rise-top)
    out = Image.new("RGBA", (im.width, im.height+up))
    out.paste(roof, (x0, up+top-rise))
    out.alpha_composite(im, (0, up))
    return out, up


def house_behind(im, house, x0, x1, top, rise):
    """A garden wall hides most of the house: show its roof over the wall."""
    roof, _ = tall_slope(house.crop((0, 0, house.width, 46)), 2, 44, max(6, rise-40))
    roof = roof.resize((x1-x0, rise), Image.Resampling.LANCZOS)
    y = top-rise+10
    grow = max(0, -y)
    out = Image.new("RGBA", (im.width, im.height+grow))
    out.alpha_composite(roof, (x0, y+grow))
    out.alpha_composite(im, (0, grow))
    return out, grow


def box(im, rise, lid):
    """Cars and crates: push the top edge back so the upper side shows."""
    out = grown(im, rise)
    a, src, px = solid(im).load(), im.load(), out.load()
    for x in range(im.width):
        top = next((y for y in range(im.height) if a[x, y]), None)
        if top is None or top > im.height*lid:
            continue
        r, g, b, _ = src[x, min(im.height-1, top+4)]
        for k in range(rise):
            gain = 1.22-.12*k/rise
            px[x, top+k] = (min(255, round(r*gain)), min(255, round(g*gain)), min(255, round(b*gain)), 255)
        px[x, top] = INK
    return out, rise


def deepen(name, spec, im, cut):
    """Return the prop with its upper side visible, the row where that side begins, and its depth."""
    if "roof" not in spec:
        return im, 0, 0
    kind, *args = spec["roof"]
    clay, art = textures(cut)
    if kind == "slopes":
        out, up = tall_slope(im, *args)
        return out, args[1]+up, min(72, args[1]-args[0]+up)
    if kind == "gable":
        out, up = receding(im, clay, *args)
        return out, 0, up
    if kind == "slab":
        x0, x1, top, rise, *tint = args
        out, up = slab(im, art, x0, x1, top, rise, tint)
        return out, top+up, rise
    if kind == "behind":
        out, up = house_behind(im, cut("varanda"), *args)
        return out, args[2]+up, 0
    if kind == "box":
        return box(im, *args)[0], 0, 0
    raise ValueError(f"{name}: unknown roof {kind}")


# Every street gets its own houses: same footprints, different owners, paint and tiles.
PAINT = {"creme": (240, 220, 172), "ceu": (124, 180, 214), "menta": (146, 204, 164), "coral": (236, 142, 116),
         "ocre": (236, 190, 84), "lilas": (184, 160, 208), "rosa": (238, 160, 178), "cal": (240, 234, 222),
         "turquesa": (84, 186, 176), "barro": (208, 124, 88)}
CLAY = ((1, 1, 1), (.82, .8, .84), (1.08, 1.06, 1.0))
# Hue window of each wall, minimum saturation, first row; the last value evens out the light.
WALLS = {"sobrado": (.02, .105, .45, 10, 0), "muro_flor": (.09, .16, .18, 34, 0), "rosa": (-.03, .035, .28, 44, 0),
         "azulejos": (.0, 1.0, .0, 30, 0), "varanda": (.09, .2, .3, 44, 0), "turquesa": (.28, .55, .12, 44, 0),
         "vizinho": (.15, .27, .08, 30, 0), "cobogo": (.1, .17, .3, 40, 0), "portao": (.17, .36, .08, 42, 0),
         "azul": (.55, .66, .25, 62, 0), "ocre": (-.03, .03, .14, 44, 0)}
MIRROR = {"sobrado", "muro_flor", "rosa", "azulejos", "varanda", "turquesa", "ocre"}


def repaint(name, im, colour, clay):
    """Give a house another wall colour and roof tone, keeping its light, stains and outlines."""
    import colorsys
    lo, hi, least, first, flat = WALLS[name]
    target, tone = PAINT[colour], CLAY[clay]
    out = im.copy()
    px = out.load()
    wall = []
    for y in range(im.height):
        for x in range(im.width):
            r, g, b, a = px[x, y]
            if a < 128:
                continue
            h, s, v = colorsys.rgb_to_hsv(r/255, g/255, b/255)
            light = .3*r+.59*g+.11*b
            h -= h > .9
            if y >= first and lo <= h <= hi and s >= least and v > .3:
                if name == "azulejos" and (s > .3 or light > 178 or light < 74):  # Only the grey of the pattern.
                    continue
                if name in ("rosa", "ocre") and v < .52:  # Woodwork in the shade.
                    continue
                if name == "turquesa" and s > .52:  # Leaves.
                    continue
                if name == "portao" and (s > .5 or v < .42):  # Leaves and shade stay green.
                    continue
                if name == "vizinho" and (s > .42 or v < .5):  # Shutters and door frame keep their own paint.
                    continue
                wall.append((x, y, light))
            elif y < first+30 and h < .075 and s > .45 and clay:
                px[x, y] = tuple(min(255, round(c*t)) for c, t in zip((r, g, b), tone))+(a,)
    if wall:
        level = sorted(light for *_, light in wall)[len(wall)*6//10]
        for x, y, light in wall:
            gain = max(.35, min(1.16, light/level))
            gain += (1-gain)*flat if gain > .5 else 0
            if name == "azulejos":
                gain *= .72
            px[x, y] = tuple(min(255, round(c*gain)) for c in target)+(255,)
    return out


def fence(cut, wide, n):
    """A length of plastered backyard wall, painted by its owner."""
    face = repaint("turquesa", cut("turquesa"), list(PAINT)[n*3 % len(PAINT)], 0).crop((6, 82, 118, 126)).convert("RGBA")
    out = Image.new("RGBA", (wide, 34))
    for x in range(0, wide, face.width):
        out.paste(face.crop((0, face.height-30, face.width, face.height)), (x, 4))
    pen = ImageDraw.Draw(out)
    pen.rectangle((0, 0, wide-1, 5), fill=(232, 222, 204, 255), outline=INK)
    pen.line((0, 6, wide-1, 6), fill=(70, 50, 54, 255))
    pen.line((0, 33, wide-1, 33), fill=INK)
    pen.line((wide-1, 0, wide-1, 33), fill=INK)
    return out


def open_door(im, rect, view):
    """Swing the drawn door open: its own leaves fold against the jambs and the room behind shows."""
    x, y, w, h = rect
    leaf = im.crop((x, y, x+w, y+h)).convert("RGB")
    inside = view.convert("RGB").resize((w, h), Image.Resampling.LANCZOS)
    dim = Image.new("L", (1, h))
    for j in range(h):
        dim.putpixel((0, j), round(255*(.3+.42*j/h)))
    dim = dim.resize((w, h))
    hole = ImageChops.multiply(inside, Image.merge("RGB", (dim, dim.point(lambda v: v*92//100), dim.point(lambda v: v*78//100))))
    fold = max(5, round(w*.17))
    sides = ((leaf.crop((0, 0, w//2, h)), 0), (leaf.crop((w-w//2, 0, w, h)), w-fold)) if w >= 40 else ((leaf, 0),)
    for wood, at in sides:
        wood = shade(wood.resize((fold, h), Image.Resampling.LANCZOS).convert("RGBA"), .72)
        for i in range(fold):
            far = i if at == 0 else fold-1-i  # The free edge stands deeper in the room, so it looks shorter.
            cut_ = round(far/fold*h*.07)
            strip = wood.crop((i, 0, i+1, h)).resize((1, max(1, h-2*cut_)))
            hole.paste(strip.convert("RGB"), (at+i, cut_))
        hole.paste(INK[:3], (at+fold if at == 0 else at-1, 3, at+fold+1 if at == 0 else at, h-3))
    out = im.copy()
    mask = solid(im.crop((x, y, x+w, y+h)))
    out.paste(hole.convert("RGBA"), (x, y), mask if mask.getextrema()[0] else None)
    ImageDraw.Draw(out).rectangle((x+1, y+h-3, x+w-2, y+h-1), fill=(214, 186, 142, 255))
    return out
