"""Take the six walking residents apart into layers the engine can recombine.

Every pixel becomes a material and a shade instead of a colour: skin, hair, shirt, trousers. A passer-by is a
body, a head and a few extras, each painted with its own ramps when the room opens. Run it by hand after
changing assets/walk.png: python3 art/folk.py. It writes assets/gente_camadas.png and world/folk.json."""
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path[:0] = [str(ROOT.parent/"build/world-deps")]
import numpy as np
from PIL import Image

CELL = 209
# Materials. A layer uses only the ones it needs, so each fits in sixteen colours.
(NONE, INK, SKIN0, SKIN1, SKIN2, HAIR0, HAIR1, HAIR2, WHITE, GOLD0, GOLD1, TOP0, TOP1, TOP2, LOW0, LOW1, LOW2,
 LEG0, LEG1, SHOE0, SHOE1, SHOE2, A0, A1, A2, B0, B1, B2) = range(28)
HEADS = ["rabo", "cacheado", "liso", "solto", "coque", "curto"]
# Row of the chin outline for the front, back and side views of each head.
CHIN = [(104, 104, 105), (100, 100, 100), (92, 92, 95), (88, 88, 89), (83, 84, 85), (75, 73, 78)]
BODIES = {"camiseta": 1, "vestido": 4, "camisa": 5}
VIEWS = (0, 2, 4)

SHEET = np.array(Image.open(ROOT/"assets/walk.png").convert("RGBA")).astype(int)


def cell(row, col):
    return SHEET[row*CELL:(row+1)*CELL, col*CELL:(col+1)*CELL]


def split(a):
    r, g, b = a[..., 0], a[..., 1], a[..., 2]
    return r, g, b, (30*r+59*g+11*b)//100, a[..., 3] >= 128


def shade(v, dark, light, codes):
    return np.where(v < dark, codes[0], np.where(v < light, codes[1], codes[2]))


def head(row, view):
    """The head and all of its hair, cut at the chin."""
    a = cell(row, VIEWS[view])
    r, g, b, l, on = split(a)
    y, x = np.mgrid[:CELL, :CELL]
    k = 176/208 if row == 1 else 1
    code = np.zeros((CELL, CELL), int)
    skin = (r > 88) & (r > g+18) & (g > b)
    gold = (r > 140) & (g*100 > r*70) & (b < 110)
    hair = (l < 78) & (l >= 12) & ~skin
    white = (l > 150) & (abs(r-b) < 70)
    code[on] = INK
    code[on & hair] = shade(l, 26, 44, (HAIR0, HAIR1, HAIR2))[on & hair]
    code[on & skin] = shade(r, 150*k, 186*k, (SKIN0, SKIN1, SKIN2))[on & skin]
    code[on & gold] = shade(r, 200, 200, (GOLD0, GOLD0, GOLD1))[on & gold]
    code[on & white & ~gold] = WHITE
    chin = CHIN[row][view]
    keep = y <= chin+2
    if row in (0, 3):  # Loose hair falls past the chin.
        strands = np.isin(code, (HAIR0, HAIR1, HAIR2)) & (y <= chin+20)
        if row == 3 and view == 0:
            strands &= abs(x-138) > 30
        if row == 3 and view == 2:
            strands &= x < 82
        if row == 0:
            strands &= x < 70 if view == 2 else y < 0
        near = strands.copy()
        for _ in range(5):
            near = near | np.roll(near, 1, 0) | np.roll(near, -1, 0) | np.roll(near, 1, 1) | np.roll(near, -1, 1)
        keep |= strands | (near & (code == INK) & (y <= chin+24))
    code[~keep] = NONE
    if row != 4:  # Collars are not part of the head.
        code[(y > chin-4) & np.isin(code, (GOLD0, GOLD1, WHITE))] = INK
    if row == 1 and view == 1:  # The shaved nape reads as hair, not as a hole.
        code[(code == INK) & (y > 66) & (y < 97) & (abs(x-107) < 34)] = HAIR0
    return biggest(code)


def biggest(code):
    """Drop crumbs that touch nothing."""
    on, seen = code > 0, np.zeros(code.shape, int)
    label, sizes = 0, {}
    for sy, sx in zip(*np.nonzero(on)):
        if seen[sy, sx]:
            continue
        label += 1
        stack, n = [(sy, sx)], 0
        seen[sy, sx] = label
        while stack:
            y, x = stack.pop()
            n += 1
            for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1), (1, 1), (1, -1), (-1, 1), (-1, -1)):
                v, u = y+dy, x+dx
                if 0 <= v < code.shape[0] and 0 <= u < code.shape[1] and on[v, u] and not seen[v, u]:
                    seen[v, u] = label
                    stack.append((v, u))
        sizes[label] = n
    keep = [k for k, n in sizes.items() if n > 120]
    return np.where(np.isin(seen, keep), code, NONE)


def body(name, col):
    """Everything below the chin."""
    row = BODIES[name]
    a = cell(row, col)
    r, g, b, l, on = split(a)
    y, x = np.mgrid[:CELL, :CELL]
    k = 176/208 if row == 1 else 1
    chin = CHIN[row][VIEWS.index(col//2*2)]
    code = np.zeros((CELL, CELL), int)
    code[on] = INK
    skin = on & (r > 88) & (r > g+18) & (g > b)
    hem = {"camiseta": 152, "vestido": 146, "camisa": 146}[name]
    legs = skin & (y >= hem) & ((abs(x-axis(on, chin)) < 32) | (col > 3) | (y > 158))
    code[skin] = shade(r, 150*k, 186*k, (SKIN0, SKIN1, SKIN2))[skin]
    code[legs] = shade(r, 168*k, 168*k, (LEG0, LEG0, LEG1))[legs]
    if name == "camiseta":
        top = on & (r > 120) & (g*100 > r*66) & (b < 110)
        low = on & (b > r+20) & (l > 18) & (y > 134) & (y < 170)
        shoe = on & (abs(r-b) < 26) & (l > 26) & (y > 160)
        code[top] = shade(r, 200, 232, (TOP0, TOP1, TOP2))[top]
        code[low] = shade(b, 96, 128, (LOW0, LOW1, LOW2))[low]
        code[shoe] = shade(l, 100, 190, (SHOE0, SHOE1, SHOE2))[shoe]
    elif name == "vestido":
        top = on & (g > r+24) & (b > r+24)
        waist = 122
        code[top & (y <= waist)] = shade(g, 130, 156, (TOP0, TOP1, TOP2))[top & (y <= waist)]
        code[top & (y > waist)] = shade(g, 130, 156, (LOW0, LOW1, LOW2))[top & (y > waist)]
        shoe = on & (r > 34) & (r < 112) & (r > b+8) & (y > 172)
        code[shoe] = shade(r, 56, 80, (SHOE0, SHOE1, SHOE2))[shoe]
    else:
        top = on & (b > r) & (l > 70) & (y < 140)
        low = on & (r > 120) & (r > b+20) & (g*100 > r*69) & (y > 126) & (y < 164)
        code[top] = shade(l, 150, 184, (TOP0, TOP1, TOP2))[top]
        code[low] = shade(r, 176, 212, (LOW0, LOW1, LOW2))[low]
        shoe = on & (r > 34) & (r < 112) & (r > b+8) & (y > 172)
        code[shoe] = shade(r, 56, 80, (SHOE0, SHOE1, SHOE2))[shoe]
    code[y < chin+(1 if name == "camiseta" else -1)] = NONE
    return biggest(code)


def axis(code, chin):
    """Where the neck meets the body."""
    band = code[chin+4:chin+12]
    xs = np.nonzero(band.any(0))[0]
    return int(round((xs.min()+xs.max())/2))


def mirrored(code, cx):
    """Reflect the drawing about its axis."""
    out = np.zeros_like(code)
    xs = 2*cx-np.arange(CELL)
    ok = (xs >= 0) & (xs < CELL)
    out[:, ok] = code[:, xs[ok]]
    return out


def poses(name):
    """Nine drawings per body: step, stand and other step for the front and the back, then stride, pass and stand sideways."""
    out = []
    for first in (0, 2):
        a, b = body(name, first), body(name, first+1)
        chin = CHIN[BODIES[name]][first//2]
        ca, cb = axis(a, chin), axis(b, chin)
        if first:  # Both drawings step with the same foot, so the second one is a reflection.
            a = b if name == "camiseta" else a
            ca = cb if name == "camiseta" else ca
            b, cb = mirrored(a, ca), ca
        src, c = (b, cb) if not first else (a, ca)
        still = src.copy()
        turned = mirrored(src, c)
        x = np.arange(CELL)[None, :]
        y = np.arange(CELL)[:, None]
        torso = np.isin(src, (TOP0, TOP1, TOP2)) & (abs(x-c) < 22)
        left = (x < c) & ~(torso & (y < 128))
        still = np.where(left, turned, still)
        gap = (abs(x-c) < 3) & (y > 150) & np.isin(still, (LEG0, LEG1, SHOE0, SHOE1, SHOE2))
        still = np.where(gap, INK, still)
        out += [(a, ca, chin), (still, c, chin), (b, cb, chin)]
    a, b = body(name, 4), body(name, 5)
    chin = CHIN[BODIES[name]][2]
    ca, cb = axis(a, chin), axis(b, chin)
    out += [(a, ca, chin), (b, cb, chin), (standing(name, b, cb), cb, chin)]
    return out


def standing(name, b, c):
    """Side view at rest. The planted leg goes under the hips and lends its shape to the other one."""
    hem, back, move = {"camiseta": (156, 86, 17), "vestido": (152, 84, 16), "camisa": (152, 84, 17)}[name]
    out = b.copy()
    y, x = np.mgrid[:CELL, :CELL]
    leg = np.where((y >= hem) & (x >= back), b, NONE)
    out[y >= hem] = NONE
    far = np.roll(leg, -move-9, 1)
    far = np.where(far == LEG1, LEG0, np.where(far == SHOE2, SHOE1, far))
    near = np.roll(leg, -move+3, 1)
    out = np.where((far > 0) & (y >= hem), far, out)
    out = np.where((near > 0) & (y >= hem), near, out)
    out = np.where((y >= hem) & (out == NONE) & grow(out > 0, 4) & (y < 203), INK, out)
    return biggest(out)


def skirt(code, cx, chin, side):
    """A knee-length skirt over the legs."""
    out = code.copy()
    low = np.isin(code, (LOW0, LOW1, LOW2))
    rows = np.nonzero(low.sum(1) > 20)[0]
    top = rows.min()+10
    xs = np.nonzero(low[top])[0]
    l, r = xs.min(), xs.max()
    end = 179
    for y in range(top, end):
        t = y-top
        f = .42 if side else .2
        a, b = int(l-2-t*f), int(r+2+t*f)
        out[y, a:b+1] = LOW1
        out[y, a:a+(b-a)//4] = LOW0
        out[y, b-(b-a)//3:b-6] = LOW2
        for fold in (.42, .68):
            u = int(a+(b-a)*(fold+(fold-.5)*t/160))
            out[y, u:u+3] = LOW0
        out[y, a-4:a] = INK
        out[y, b+1:b+5] = INK
    out[end:end+4, int(l-t*f)-2:int(r+t*f)+4] = INK
    return out


def shrink(code, sx, sy, ax, ay):
    """Reduce a drawing by majority, so shades stay flat and outlines stay whole. The anchor lands on a pixel corner."""
    h, w = code.shape
    left, up, right, down = (int(np.ceil(v)) for v in (ax*sx, ay*sy, (w-ax)*sx, (h-ay)*sy))
    ys = np.clip(ay+(np.arange(up+down+1)-up)/sy, 0, h)
    xs = np.clip(ax+(np.arange(left+right+1)-left)/sx, 0, w)
    kinds = list(np.unique(code))
    votes = []
    for k in kinds:
        sums = np.zeros((h+1, w+1))
        sums[1:, 1:] = (code == k).cumsum(0).cumsum(1)
        i = np.minimum(ys.astype(int), h-1)
        j = np.minimum(xs.astype(int), w-1)
        fy, fx = (ys-i)[:, None], xs-j
        rows = sums[i]*(1-fy)+sums[i+1]*fy
        grid = rows[:, j]*(1-fx)+rows[:, j+1]*fx
        area = grid[1:, 1:]-grid[:-1, 1:]-grid[1:, :-1]+grid[:-1, :-1]
        votes.append(area*(1.12 if k == INK else 1.25 if k == WHITE else 1))
    return np.array(kinds)[np.argmax(votes, 0)], left, up


def ring(out, x0, y0, x1, y1, code, thick=4):
    out[y0:y1, x0:x1][:thick] = code
    out[y0:y1, x0:x1][-thick:] = code
    out[y0:y1, x0:x0+thick] = code
    out[y0:y1, x1-thick:x1] = code


def eyes(code):
    """Boxes of the eyes, found by their whites. The pupil sits beside the white, towards the nose."""
    white = code == WHITE
    ys, xs = np.nonzero(white)
    if not len(xs):
        return []
    mid = (xs.min()+xs.max())//2
    groups = [xs < mid, xs >= mid] if xs.max()-xs.min() > 30 else [xs >= 0]
    return [(xs[g].min(), ys[g].min(), xs[g].max()+1, ys[g].max()+1) for g in groups]


def glasses(code, view, dark):
    out = np.zeros_like(code)
    boxes = eyes(code)
    if view == 1:
        return out
    if view == 0:
        (ax, ay, _, by), (_, _, bx, _) = boxes
        frames = [(ax-6, ay-4, ax+18, by+4), (bx-18, ay-4, bx+6, by+4)]
        out[ay+2:ay+6, ax+18:bx-18] = A0
        out[ay+2:ay+6, ax-14:ax-6] = A0
        out[ay+2:ay+6, bx+6:bx+14] = A0
    else:
        ax, ay, bx, by = boxes[0]
        frames = [(ax-5, ay-4, ax+17, by+4)]
        out[ay+2:ay+6, ax-26:ax-5] = A0
    for x0, y0, x1, y1 in frames:
        if dark:
            out[y0:y1-2, x0:x1] = A0
            out[y0+4:y0+8, x0+4:x0+9] = A2
        ring(out, x0, y0, x1, y1-(2 if dark else 0), A0)
    return out


def moustache(view):
    """Lifted from the moustached resident, relative to the chin."""
    if view == 1:
        return np.zeros((CELL, CELL), int)
    code = head(5, view)
    y, x = np.mgrid[:CELL, :CELL]
    chin = CHIN[5][view]
    area = (y > chin-20) & (y < chin-6) & ((abs(x-138) < 24) if not view else (x > 84))
    return np.where(area & np.isin(code, (HAIR0, HAIR1, HAIR2, INK)) & ((x < 118) | (view == 0)), np.where(code == INK, HAIR0, code), NONE)


def shaven(view):
    """The same resident without the moustache. The mouth comes from a neighbour."""
    code = head(5, view)
    hide = moustache(view) > 0
    for _ in range(2):
        hide = hide | np.roll(hide, 1, 0) | np.roll(hide, -1, 0) | np.roll(hide, 1, 1) | np.roll(hide, -1, 1)
    y, x = np.mgrid[:CELL, :CELL]
    inside = hide & (y < CHIN[5][view]-4) & ((x < 117) | (view == 0))
    code = np.where(inside, SKIN2, code)
    if view == 0:
        code[CHIN[5][0]-13:CHIN[5][0]-9, 130:147] = SKIN0
    if view == 2:
        code[CHIN[5][2]-14:CHIN[5][2]-10, 106:116] = SKIN0
    return code


def beard(view):
    """A full beard along the jaw."""
    if view == 1:
        return np.zeros((CELL, CELL), int)
    code = head(2, view)
    y, x = np.mgrid[:CELL, :CELL]
    chin = CHIN[2][view]
    skin = np.isin(code, (SKIN0, SKIN1, SKIN2))
    if view == 0:
        area = (y > chin-12) | ((abs(x-138) > 25) & (y > chin-26) & (abs(x-138) < 36))
        area |= (y > chin-19) & (abs(x-138) < 14) & (y < chin-15)
        area &= ~((abs(x-138) < 9) & (y > chin-15) & (y < chin-9))
    else:
        area = (y > chin-13) & (x > 74) | ((x > 74) & (x < 86) & (y > chin-28))
        area &= ~((x > 103) & (y > chin-17) & (y < chin-10))
    return np.where(skin & area, np.where((x+y) % 9 < 3, HAIR0, HAIR1), NONE)


def cap(row, view):
    code = head(row, view) if row != 5 else shaven(view)
    out = np.zeros_like(code)
    y, x = np.mgrid[:CELL, :CELL]
    line = {0: 64, 2: 48, 3: 44, 5: 34}[row]
    dome = (code > 0) & (y < line)
    if row == 0:  # The ponytail stays out of the cap.
        dome &= (x > 112) if view == 0 else (x > 0) if view == 1 else (x > 68)
    if row == 0 and view == 1:
        return out
    xs = np.nonzero(dome[line-14:line].any(0))[0]
    l, r = xs.min(), xs.max()
    out[dome] = np.where(x < l+(r-l)*.3, A0, np.where(x < l+(r-l)*.72, A1, A2))[dome]
    out[dome & (code == INK) & ~inner(dome)] = INK
    if view == 0:
        c = (l+r)//2
        out[line-4:line+5, l+4:r-3] = A0
        out[line-4:line-1, l+8:r-7] = A1
        out[line+5:line+9, l+6:r-5] = INK
        out[line-26:line-14, c-7:c+8] = B1
        out[line-24:line-16, c-4:c+5] = B2
    elif view == 1:
        out[line-4:line, l+3:r-2] = A0
        out[line:line+4, l+3:r-2] = INK
        out[line-10:line-4, (l+r)//2-10:(l+r)//2+11] = HAIR0
    else:
        front = r
        out[line-5:line+3, front-16:front+22] = A1
        out[line-5:line-2, front-14:front+18] = A2
        out[line+3:line+7, front-18:front+22] = INK
        out[line-8:line-5, front-4:front+20] = INK
        out[line-5:line+4, front+22:front+26] = INK
        out[line:line+4, l+3:front-16] = INK
    return out


def inner(mask):
    """Everything farther than one outline from the edge."""
    m = mask.copy()
    for _ in range(4):
        m = m & np.roll(m, 1, 0) & np.roll(m, -1, 0) & np.roll(m, 1, 1) & np.roll(m, -1, 1)
    return m


def straw(row, view):
    """The musician's straw hat. It is round, so one drawing serves every side."""
    sheet = Image.open(ROOT/"assets/teresina_cast_extra.png").convert("RGBA")
    w, h = sheet.width//4, sheet.height//4
    im = sheet.crop((2*w, 2*h, 3*w, 3*h))
    im = im.crop((0, im.getbbox()[1], w, im.getbbox()[1]+54))
    im = im.resize((round(w*1.1), round(54*1.1)), Image.Resampling.NEAREST)
    a = np.array(im).astype(int)
    r, g, b, l, on = split(a)
    y, x = np.mgrid[:a.shape[0], :a.shape[1]]
    weave = on & (r > 140) & (g*100 > r*68)
    band = on & (r > 70) & (r < 140) & (y > 16) & (y < 33)
    hat = np.zeros(on.shape, int)
    hat[on] = INK
    hat[weave] = shade(l, 150, 184, (A0, A1, A2))[weave]
    hat[band & ~weave] = shade(l, 74, 200, (B0, B1, B1))[band & ~weave]
    for u in range(hat.shape[1]):  # Below the brim there is only the musician's face.
        rows = np.nonzero(weave[:, u])[0]
        brim = rows[rows > 30]
        gap = np.nonzero(np.diff(brim) > 2)[0]
        if len(gap) and abs(u-np.nonzero(on.any(0))[0].mean()) < 42:
            rows = brim[:gap[0]+1]
        hat[(rows.max()+5 if len(rows) else 0):, u] = NONE
    code = head(row, view)
    line = {2: 52, 3: 48, 5: 38}[row]
    xs = np.nonzero((code[line-8:line+4] > 0).any(0))[0]
    cx = (xs.min()+xs.max())//2+(3 if view == 2 else 0)
    if row == 3:
        cx = {0: 138, 1: 107, 2: 90}[view]
    on = np.nonzero((hat > 0).any(0))[0]
    mid = (on.min()+on.max())//2
    out = np.zeros((CELL+40, CELL+80), int)  # Room for the crown above the head.
    top = line+40-56
    out[top:top+hat.shape[0], 40+cx-mid+on.min():40+cx-mid+on.max()+1] = hat[:, on.min():on.max()+1]
    return out


def grow(mask, n):
    for _ in range(n):
        mask = mask | np.roll(mask, 1, 0) | np.roll(mask, -1, 0) | np.roll(mask, 1, 1) | np.roll(mask, -1, 1)
    return mask


def lined(out):
    """Close a loose shape with an outline."""
    return np.where((out == NONE) & grow(out > 0, 4), INK, out)


def backpack(code, cx, chin, pose):
    out = np.zeros_like(code)
    if pose < 3:
        for s in (-1, 1):
            x = cx+s*17
            out[chin+5:chin+36, x-3:x+4] = A1
            out[chin+5:chin+36, x-3 if s < 0 else x+1:x if s < 0 else x+4] = A0
        return np.where(np.isin(code, (TOP0, TOP1, TOP2)), out, NONE), False
    if pose < 6:
        t, e = chin+8, chin+58
        out[t+5:e, cx-23:cx+24] = A1
        out[t:t+5, cx-17:cx+18] = A1
        out[t+5:e, cx-23:cx-13] = A0
        out[t+5:e-20, cx+10:cx+19] = A2
        out[e-24:e-20, cx-19:cx+20] = INK
        out[e-20:e-3, cx-15:cx+16] = B1
        out[e-20:e-15, cx-11:cx+12] = B2
        return lined(out), False
    xs = np.nonzero(np.isin(code[chin+14:chin+30], (TOP0, TOP1, TOP2)).any(0))[0]
    x = xs.min()
    t, e = chin+8, chin+56
    out[t+4:e, x-18:x+8] = A1
    out[t:t+4, x-12:x+8] = A1
    out[t+4:e, x-18:x-12] = A0
    out[e-20:e-4, x-24:x-14] = B1
    return lined(out), True


def satchel(code, cx, chin, pose):
    """A shoulder bag worn across the chest."""
    out = np.zeros_like(code)
    on = code > 0
    if pose < 6:
        s = 1 if pose < 3 else -1
        for i in range(0, 62):
            x = int(cx+s*(20-i*.72))
            out[chin+2+i, x-3:x+4] = B1
            out[chin+2+i, x+(1 if s > 0 else -3):x+(4 if s > 0 else 0)] = B0
        out = np.where(np.isin(code, (TOP0, TOP1, TOP2, LOW0, LOW1, LOW2, SKIN0, SKIN1, SKIN2, INK)) & on, out, NONE)
        x, y = cx-s*27, chin+58
    else:
        xs = np.nonzero(np.isin(code[chin+20:chin+34], (TOP0, TOP1, TOP2)).any(0))[0]
        mid = (xs.min()+xs.max())//2
        for i in range(0, 50):
            u = int(mid+8-i*.45)
            out[chin+4+i, u-3:u+3] = B1
        out = np.where(np.isin(code, (TOP0, TOP1, TOP2)), out, NONE)
        x, y = mid-10, chin+54
    pouch = np.zeros_like(code)
    pouch[y:y+24, x-13:x+14] = A1
    pouch[y:y+10, x-13:x+14] = A2
    pouch[y+10:y+12, x-13:x+14] = A0
    pouch[y+20:y+24, x-13:x+14] = A0
    pouch[y+8:y+13, x-3:x+4] = B2
    return np.where(lined(pouch) > 0, lined(pouch), out), False


def shopping(code, cx, chin, pose):
    """A market bag hanging from one hand."""
    skin = np.isin(code, (SKIN0, SKIN1, SKIN2))
    y, x = np.mgrid[:CELL, :CELL]
    arm = skin & (y > chin+26) & ((x < cx-24) if pose != 7 and pose != 8 else (x > cx+6))
    ys, xs = np.nonzero(arm)
    hand, low = int(np.median(xs[ys > ys.max()-12])), ys.max()
    out = np.zeros_like(code)
    t = low+7
    out[t:t+27, hand-13:hand+14] = A1
    out[t:t+27, hand-13:hand-6] = A0
    out[t+2:t+20, hand+4:hand+10] = A2
    out[t+10:t+17, hand-6:hand+7] = B1
    out = lined(out)
    for s in (-1, 1):
        out[low-3:t, hand+s*8-2:hand+s*8+2] = INK
    return np.where((out > 0) & ~(skin & (y < low-1)), out, NONE), False


def stripes(code, chin):
    y, x = np.mgrid[:CELL, :CELL]
    band = ((y-chin-3)//11) % 2 == 1
    out = np.zeros_like(code)
    for top, a in ((TOP0, A0), (TOP1, A1), (TOP2, A2)):
        out[(code == top) & band] = a
    return out


def badge(code, cx, chin, pose):
    """A print on the chest."""
    out = np.zeros_like(code)
    if pose < 3:
        out[chin+17:chin+30, cx-10:cx+11] = A1
        out[chin+20:chin+27, cx-6:cx+7] = A2
    elif pose < 6:
        out[chin+12:chin+17, cx-12:cx+13] = A1
        out[chin+20:chin+34, cx-7:cx+8] = A2
    return np.where(np.isin(code, (TOP0, TOP1, TOP2)), out, NONE)


def flowers(code, chin):
    """Small flowers printed on a dress or a shirt."""
    y, x = np.mgrid[:CELL, :CELL]
    v, u = (y-chin)//4, x//4
    cloth = np.isin(code, (TOP0, TOP1, TOP2, LOW0, LOW1, LOW2))
    row = v//4
    k = (u+row*3) % 6
    r = v % 4
    petal = ((k == 1) & (r < 3)) | ((k < 3) & (r == 1))
    return np.where(cloth & petal, np.where((k == 1) & (r == 1), B1, A1), NONE)


# Every body the engine can draw: clothes, height in pixels below the chin, extra width and whether a skirt covers the legs.
SETS = [("camiseta", 26, 1, 0), ("camiseta", 26, 1, 1), ("camiseta", 32, 1, 0), ("camiseta", 32, 1, 1)]
for wide in (1, 1.12):
    SETS += [("camiseta", 38, wide, 0), ("camiseta", 38, wide, 1), ("vestido", 38, wide, 0), ("vestido", 38, wide, 1), ("camisa", 38, wide, 0)]
WORN = ["mochila", "bolsa", "sacola", "listras", "estampa", "flores"]
WITH = {"camiseta": {"mochila", "bolsa", "sacola", "listras", "estampa"}, "vestido": {"bolsa", "sacola", "flores"},
        "camisa": {"bolsa", "sacola", "flores"}}
FACE = ["oculos", "escuros", "bigode", "barba", "bone", "chapeu"]
SIZES = (.28, .30)


def pack():
    """Cut, reduce and store every layer once."""
    images, seen = [], {}

    def add(code, sx, sy, ax, ay):
        small, x, y = shrink(code, sx, sy, ax, ay)
        ys, xs = np.nonzero(small)
        if len(ys) < 3:
            return 0
        t, l = ys.min(), xs.min()
        cut = small[t:ys.max()+1, l:xs.max()+1]
        key = cut.shape, cut.tobytes(), x-l, y-t
        if key not in seen:
            images.append((cut, int(x-l), int(y-t)))
            seen[key] = len(images)
        return seen[key]

    drawn = {n: poses(n) for n in BODIES}
    bodies, worn, necks = [], [], []
    for name, height, wide, dressed in SETS:
        row, extra = [], {k: [] for k in WORN}
        for pose, (code, cx, chin) in enumerate(drawn[name]):
            sy = height/(201-drawn[name][0][2])
            sx = sy*wide
            shown = skirt(code, cx, chin, pose > 5) if dressed else code
            row.append(add(shown, sx, sy, cx, 201))
            for k in WORN:
                if k not in WITH[name] or (k == "mochila" and height > 32):
                    extra[k].append(0)
                    continue
                part = {"mochila": lambda: backpack(code, cx, chin, pose)[0], "bolsa": lambda: satchel(code, cx, chin, pose)[0],
                        "sacola": lambda: shopping(code, cx, chin, pose)[0], "listras": lambda: stripes(code, chin),
                        "estampa": lambda: badge(code, cx, chin, pose), "flores": lambda: flowers(shown, chin)}[k]()
                extra[k].append(add(part, sx, sy, cx, 201))
        bodies.append(row)
        worn.append([extra[k] for k in WORN])
        sy = height/(201-drawn[name][0][2])
        necks.append([round((201-drawn[name][3*v][2])*sy)-1 for v in range(3)])
    heads, faces = [], []
    for size in SIZES:
        heads.append([])
        faces.append([[[0]*3 for _ in HEADS] for _ in FACE])
        for r in range(6):
            line = []
            for v in range(3):
                code = shaven(v) if r == 5 else head(r, v)
                on = split(cell(r, VIEWS[v]))[4]
                cx, chin = axis(on, CHIN[r][v]), CHIN[r][v]
                line.append(add(code, size, size, cx, chin))
                put = lambda k, part, ax, ay: faces[-1][FACE.index(k)][r].__setitem__(v, add(part, size, size, ax, ay))
                put("oculos", glasses(code, v, 0), cx, chin)
                put("escuros", glasses(code, v, 1), cx, chin)
                if r in (1, 2, 5):
                    put("bigode", moustache(v), axis(split(cell(5, VIEWS[v]))[4], CHIN[5][v]), CHIN[5][v])
                    put("barba", beard(v), axis(split(cell(2, VIEWS[v]))[4], CHIN[2][v]), CHIN[2][v])
                if r in (0, 2, 3, 5):
                    put("bone", cap(r, v), cx, chin)
                if r in (2, 3, 5):
                    put("chapeu", straw(r, v), cx+40, chin+40)
            heads[-1].append(line)
    return images, dict(body=bodies, worn=worn, neck=necks, head=heads, face=faces)


if __name__ == "__main__":
    images, tables = pack()
    width, x, y, tall, spots = 512, 0, 0, 0, []
    for cut, ax, ay in sorted(images, key=lambda i: -i[0].shape[0]):
        h, w = cut.shape
        if x+w > width:
            x, y, tall = 0, y+tall, 0
        spots.append((id(cut), x, y))
        x, tall = x+w, max(tall, h)
    at = {k: (u, v) for k, u, v in spots}
    sheet = np.zeros((y+tall, width), np.uint8)
    rows = []
    for cut, ax, ay in images:
        u, v = at[id(cut)]
        sheet[v:v+cut.shape[0], u:u+cut.shape[1]] = cut
        rows.append([u, v, cut.shape[1], cut.shape[0], ax, ay])
    im = Image.fromarray(sheet, "P")
    im.putpalette([v for k in range(256) for v in ((k*47) % 256, (k*91) % 256, (k*151) % 256)])
    im.save(ROOT/"assets/gente_camadas.png", optimize=True)
    lines = ["{"]+[f' "{k}": {json.dumps(v, separators=(",", ":"))},' for k, v in tables.items()]
    lines += [' "images": ['+",\n  ".join(json.dumps(r, separators=(",", ":")) for r in rows)+"]", "}"]
    (ROOT/"assets/gente_camadas.json").write_text("\n".join(lines)+"\n")
    print(len(images), "layers", sheet.shape, sum(r[3]*((r[2]+1)//2) for r in rows)//1024, "KB")
