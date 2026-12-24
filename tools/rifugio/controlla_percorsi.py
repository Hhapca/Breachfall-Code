"""Walks the refuge in a few seconds, without Unreal: is every room still reached with the furniture where it is now?

    python tools/rifugio/controlla_percorsi.py
    python tools/rifugio/controlla_percorsi.py versions/rifugio_prima_dello_stile_moderno/unreal     another rifugio_interni.py

It takes rooms, walls and openings from plan.py and the furniture from controlla_arredi.py, and looks storey by storey for the
places where the bots' body fits (22 cm around, from 42 to 178 cm above the floor, as in AI/BFNavGrid.cpp). The storeys are joined
at the stairs. Then it walks from the front door, in steps of 20 cm, on four different grids since the real one may fall anywhere.

What it cannot see: the shapes themselves. A slab made of layers that the walking map takes for two floors, a ramp too steep, a
hidden box in the way are found only by the test Breachfall.Refuge.EveryRoomOnFoot.
"""
import contextlib
import io
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import plan as P  # noqa: E402

CELL = 5.0                      # of the drawing
X0, Y0 = -320.0, -320.0
NX, NY = 500, 940               # rows along x, bits along y
BODY, ROOMY = 22.0, 32.0        # the body; and with the 20 cm of a step to spare
STEP = 4                        # cells in a step of the walk
RINGS = 8


def furniture(folder):
    """The solid pieces, as controlla_arredi.py places them; from another folder when asked."""
    path = os.path.join(HERE, 'controlla_arredi.py')
    code = open(path, encoding='utf-8').read()
    if folder:
        here = "os.path.join(ROOT, 'tools', 'unreal')"
        assert code.count(here) == 1
        code = code.replace(here, repr(os.path.abspath(folder)))
        code = code.replace('I.signs_of_life', "getattr(I, 'signs_of_life', lambda: None)")      # the oldest copies do not have it
    names = {'__file__': path, '__name__': 'arredi'}
    with contextlib.redirect_stdout(io.StringIO()):
        exec(compile(code, path, 'exec'), names)
    return [(what, box) for what, box, solid, _ in names['placed'] if solid], names['missing']


# ---- a drawing is a list of rows, each a whole number whose bits are the cells along y ----

def bits(y0, y1):
    """The cells whose middle is between two y."""
    a = max(0, math.ceil((y0 - Y0) / CELL - 0.5))
    b = min(NY, math.floor((y1 - Y0) / CELL - 0.5) + 1)
    return ((1 << b) - (1 << a)) if b > a else 0


def filled(poly):
    rows = [0] * NX
    for i in range(NX):
        x = X0 + (i + 0.5) * CELL
        cuts = sorted((ay + (by - ay) * (x - ax) / (bx - ax)) for (ax, ay), (bx, by) in zip(poly, poly[1:] + poly[:1]) if (ax > x) != (bx > x))
        for a, b in zip(cuts[::2], cuts[1::2]):
            rows[i] |= bits(a, b)
    return rows


def grown(rows, radius):
    """Everything within a distance of what is drawn."""
    n = int(radius / CELL)
    wide = []
    for r in rows:
        steps = [r]
        for k in range(1, n + 1):
            steps.append(steps[-1] | r << k | r >> k)
        wide.append(steps)
    out = [0] * NX
    full = (1 << NY) - 1
    for i in range(NX):
        for d in range(-n, n + 1):
            if 0 <= i + d < NX:
                out[i] |= wide[i + d][int(math.sqrt((radius / CELL) ** 2 - d * d))]
        out[i] &= full
    return out


def inverse(rows):
    return [((1 << NY) - 1) & ~r for r in rows]


def add(rows, poly):
    for i, r in enumerate(filled(poly)):
        rows[i] |= r


def cut(rows, poly):
    for i, r in enumerate(filled(poly)):
        rows[i] &= ~r


def turned(c, deg, a0, a1, t0, t1):
    dx, dy = math.cos(math.radians(deg)), math.sin(math.radians(deg))
    return [(c[0] + dx * a - dy * t, c[1] + dy * a + dx * t) for a, t in ((a0, t0), (a1, t0), (a1, t1), (a0, t1))]


def wing_rect(a0, a1, t0, t1):
    return [P.wing(a0, t0), P.wing(a1, t0), P.wing(a1, t1), P.wing(a0, t1)]


WALK = ('door', 'arch', 'open', 'gap')


def space(s):
    """Where there is floor and no wall, on a storey."""
    rows = [0] * NX
    for room in P.ROOMS:
        if room[2] == s:
            add(rows, room[3])
    rows = inverse(grown(inverse(grown(rows, 10.0)), 10.0))      # two rooms with no wall between them are one
    for w in P.WALLS:
        if w[0] == s:
            cut(rows, P.rect(w[3], w[4], w[2] - 6, w[2] + 6) if w[1] == 'x' else P.rect(w[2] - 6, w[2] + 6, w[3], w[4]))
    for w in P.WALLS:
        for c, wide, kind in (h[:3] for h in w[8] if w[0] == s and h[2] in WALK):
            u0, u1, v0, v1 = c - wide / 2, c + wide / 2, w[2] - 8, w[2] + 8
            add(rows, P.rect(u0, u1, v0, v1) if w[1] == 'x' else P.rect(v0, v1, u0, u1))
    for side, storey, _, c, wide, lo, _, kind in P.OPENINGS:
        if storey == s and lo == 0 and kind in WALK:
            v0, v1 = {'S': (-3, 43), 'W': (-3, 43), 'N': (P.LX - 43, P.LX + 3), 'E': (P.LY - 43, P.LY + 3)}[side]
            add(rows, P.rect(v0, v1, c - wide / 2, c + wide / 2) if side in 'SN' else P.rect(c - wide / 2, c + wide / 2, v0, v1))
    for deg, storey, t, wide, lo, _, kind in P.TOWER_OPENINGS:
        if storey == s and lo == 0 and kind in WALK:
            add(rows, turned(P.TOWER, deg, P.TOWER_IN - 3, P.TOWER_OUT + 3, t - wide / 2, t + wide / 2))
    # the holes of the stairs, the pit, the chimney
    cut(rows, P.rect(P.STAIR['x0'], P.N1, P.STAIR['west'][0], P.STAIR['east'][1]))
    c = P.CHIMNEY
    cut(rows, [(c[0] + c[2] * math.cos(k * math.pi / 16), c[1] + c[2] * math.sin(k * math.pi / 16)) for k in range(32)])
    if s < 2:
        w = P.WINCH_STAIR
        cut(rows, wing_rect(*(w['hole'] if s else (w['top'], w['bottom'])), w['t0'], w['t1']))
    if s == 1:
        cut(rows, wing_rect(P.PIT_A, P.WING_LEN, P.WING_N, P.WING_S))
    # in the tower only the landing in front of the door is flat: from there the winding stairs begin
    landing = [(P.TOWER[0] + P.SPIRAL['outer'] * 1.1 * math.cos(math.radians(d)), P.TOWER[1] + P.SPIRAL['outer'] * 1.1 * math.sin(math.radians(d)))
               for d in range(int(P.SPIRAL['flat1']), 361 + int(P.SPIRAL['flat0']), 5)]
    keep = filled(turned(P.TOWER, 45, P.TOWER_IN - 3, P.TOWER_OUT + 3, -50, 50))
    for i, r in enumerate(filled([P.TOWER] + landing)):
        rows[i] &= ~r | keep[i]
    return rows


_w, _s = P.WINCH_STAIR, P.STAIR
_mid = lambda pair: (pair[0] + pair[1]) / 2
# from a storey to the next one, by the middle of the first step at the bottom and at the top
STAIRS = [('scala da %s a est' % P.FLOORS[s], (s, (1235.0, _mid(_s['west']))), (s + 1, (1235.0, _mid(_s['east'])))) for s in (0, 1)]
STAIRS += [('scala da %s a ovest' % P.FLOORS[s], (s, (1235.0, _mid(_s['east']))), (s + 1, (1235.0, _mid(_s['west'])))) for s in (0, 1)]
STAIRS += [('torre da %s' % P.FLOORS[s], (s, (P.TOWER[0] + 95.0, P.TOWER[1] + 95.0)), (s + 1, (P.TOWER[0] + 95.0, P.TOWER[1] + 95.0))) for s in (0, 1)]
STAIRS += [('scala della sala argano', (0, P.wing(_w['bottom'] + 55, (_w['t0'] + _w['t1']) / 2)), (1, P.wing(_w['top'] - 55, (_w['t0'] + _w['t1']) / 2)))]


def outer_doors():
    """What one comes in by: name, storey, the place just inside."""
    for side, s, room, c, _, lo, _, kind in P.OPENINGS:
        if lo == 0 and kind in ('door', 'open') and s < 2 and not (side == 'E' or room == 'CAMINO'):
            yield 'porta %s di %s' % (side, room), s, {'S': (80.0, c), 'N': (P.LX - 80.0, c), 'W': (c, 80.0)}[side]
    yield 'porta della torretta', 0, (P.TOWER[0] + 95.0, P.TOWER[1] + 95.0)
    yield 'porta della sala argano', 0, P.wing(P.WING_LEN - 90.0, -210.0)
    yield 'porta della stazione', 1, P.wing(60.0, P.WING_N + 90.0)
    yield 'galleria nella roccia', 0, (1420.0, -120.0)
    yield 'scala della terrazza', 2, P.wing(P.TERRACE_STAIR['top'] + 60.0, P.WING_N + 60.0)


def index(p):
    return int((p[0] - X0) // CELL), int((p[1] - Y0) // CELL)


def nearest(free, seen, s, p, off, rings=RINGS):
    """The step of the walk nearest to a place, ring by ring; seen: only among those reached."""
    i, j = index(p)
    i, j = i - (i - off[0]) % STEP, j - (j - off[1]) % STEP
    for ring in range(rings + 1):
        best = None
        for di in range(-ring, ring + 1):
            for dj in range(-ring, ring + 1):
                a, b = i + di * STEP, j + dj * STEP
                if max(abs(di), abs(dj)) == ring and 0 <= a < NX and 0 <= b < NY and free[s][a] >> b & 1 and (seen is None or (s, a, b) in seen):
                    d = di * di + dj * dj
                    best = min(best or (d, a, b), (d, a, b))
        if best:
            return best[1:]
    return None


def walk(free, off):
    """Every step reached from the front door, stairs included."""
    links = {}
    for _, (s0, p0), (s1, p1) in STAIRS:
        a, b = nearest(free, None, s0, p0, off, 2), nearest(free, None, s1, p1, off, 2)
        if a and b:
            links.setdefault((s0,) + a, []).append((s1,) + b)
            links.setdefault((s1,) + b, []).append((s0,) + a)
    first = nearest(free, None, 1, (P.LX - 80.0, 1346.0), off, 3)
    if not first:
        return set()
    seen, todo = {(1,) + first}, [(1,) + first]
    while todo:
        s, i, j = here = todo.pop()
        near = [(s, i + a, j + b) for a in (-STEP, 0, STEP) for b in (-STEP, 0, STEP)] + links.get(here, [])
        for n in near:
            if n not in seen and 0 <= n[1] < NX and 0 <= n[2] < NY and free[n[0]][n[1]] >> n[2] & 1:
                seen.add(n)
                todo.append(n)
    return seen


def goal(room):
    """Where the test sends the bots: the middle of the room, the landing of the stairs, in front of the door of the tower."""
    xs, ys = [p[0] for p in room[3]], [p[1] for p in room[3]]
    middle = ((min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2)
    if P._dist(middle, room[3]) > 0:
        middle = next((q for q in (((middle[0] + x) / 2, (middle[1] + y) / 2) for x, y in room[3]) if P._dist(q, room[3]) == 0), middle)
    if room[0].startswith('SCALE'):
        return 1210.0, middle[1]
    if room[0].startswith('TORRE'):
        return middle[0] + 95.0, middle[1] + 95.0
    return middle


def main():
    pieces, missing = furniture(sys.argv[1] if len(sys.argv) > 1 else None)
    floor = [space(s) for s in range(3)]
    offs = [(0, 0), (2, 0), (0, 2), (2, 2)]
    lost = {}
    for name, body in (('corpo', BODY), ('comodo', ROOMY)):
        free = []
        for s in range(3):
            rows = inverse(grown(inverse(floor[s]), body))
            for _, (x0, x1, y0, y1, z0, z1) in pieces:
                if z0 < P.Z[s] + 178 and z1 > P.Z[s] + 42 and x1 > x0 and y1 > y0:
                    for i in range(max(0, index((x0 - body, 0))[0]), min(NX, index((x1 + body, 0))[0] + 1)):
                        x = X0 + (i + 0.5) * CELL
                        d = max(x0 - x, 0.0, x - x1)
                        if d < body:
                            k = math.sqrt(body * body - d * d)
                            rows[i] &= ~bits(y0 - k, y1 + k)
            free.append(rows)
        for off in offs:
            seen = walk(free, off)
            for room in P.ROOMS:
                here = nearest(free, seen, room[2], goal(room), off)
                if not here or P._dist((X0 + (here[0] + 0.5) * CELL, Y0 + (here[1] + 0.5) * CELL), room[3]) > 12.0:
                    lost.setdefault((name, room[0]), []).append(off)
            for door, s, p in outer_doors():
                if not nearest(free, seen, s, p, off, 3):
                    lost.setdefault((name, door), []).append(off)
        if name == 'corpo':
            # floor on which one could stand, but that no way reaches
            seen = walk(free, (0, 0))
            for room in P.ROOMS:
                inside = filled(room[3])
                cells = [(room[2], i, j) for i in range(0, NX, STEP) for j in range(0, NY, STEP) if inside[i] & free[room[2]][i] and inside[i] >> j & 1 and free[room[2]][i] >> j & 1]
                shut = [c for c in cells if c not in seen]
                if len(shut) * 0.04 > 1.0:
                    x, y = (sum(c[k] for c in shut) / len(shut) for k in (1, 2))
                    print('  %-12s %.1f m2 chiusi fra i mobili, attorno a (%.0f, %.0f)' % (room[0], len(shut) * 0.04, X0 + x * CELL, Y0 + y * CELL))
    never = [n for (k, n), v in lost.items() if k == 'corpo' and len(v) == len(offs)]
    chance = [n for (k, n), v in lost.items() if k == 'corpo' and len(v) < len(offs)]
    tight = [n for (k, n) in lost if k == 'comodo' and ('corpo', n) not in lost]
    print('%d pezzi solidi, %d stanze, %d nomi senza misure %s' % (len(pieces), len(P.ROOMS), len(missing), sorted(missing)))
    print('NON RAGGIUNTE: %s' % (', '.join(never) or 'nessuna'))
    print('dipende da dove cade la griglia: %s' % (', '.join(chance) or 'nessuna'))
    print('raggiunte per un passaggio stretto (meno di %.0f cm liberi): %s' % (2 * ROOMY, ', '.join(tight) or 'nessuna'))
    return 1 if never or chance else 0


if __name__ == '__main__':
    sys.exit(main())
