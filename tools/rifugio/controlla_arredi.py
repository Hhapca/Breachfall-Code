"""Checks in a few seconds, without Unreal, where the furniture of the refuge ends up.

    python tools/rifugio/controlla_arredi.py

It runs tools/unreal/rifugio_interni.py with a stand-in for Unreal, with the sizes of our models (assets_src/rifugio/manifest.json)
and of the others (the last report of the level), and tells: solid pieces over a start, a bomb or an opening, pieces one inside the
other, things hung over an opening, names that do not exist.
"""
import glob
import json
import math
import os
import sys
import types
from unittest import mock

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, '..', '..')
sys.path[:0] = [HERE, os.path.join(ROOT, 'tools', 'unreal')]
import plan as P  # noqa: E402

info = json.load(open(os.path.join(ROOT, 'assets_src', 'rifugio', 'manifest.json'), encoding='utf-8'))
last = {}
for path in sorted(glob.glob(os.path.join(ROOT, 'tests', 'results', 'level_2*.json')), key=os.path.getmtime):
    r = json.load(open(path, encoding='utf-8'))
    for k, v in r.get('props', {}).items():
        if 'box' in v:
            last[k] = v['box']

sys.modules['unreal'] = mock.MagicMock()
B = types.ModuleType('build_test_range')
B.PROP = {k: {'meshes': [mock.MagicMock()], 'lo': v[:3], 'hi': v[3:], 'min_z': v[2], 'scale': 1.0} for k, v in last.items()}
B.report = {'lamps': []}
for name in ('spawn', 'label', 'configure', 'box_span', 'light_switch', 'shot', 'log', 'find_slot'):
    setattr(B, name, mock.MagicMock())


def rotated(prop, yaw):
    c, s, k = math.cos(math.radians(yaw)), math.sin(math.radians(yaw)), prop['scale']
    q = [(x * c - y * s, x * s + y * c) for x in (prop['lo'][0] * k, prop['hi'][0] * k) for y in (prop['lo'][1] * k, prop['hi'][1] * k)]
    return min(p[0] for p in q), max(p[0] for p in q), min(p[1] for p in q), max(p[1] for p in q)


placed, missing = [], set()


def anchor(prop, yaw, x=None, y=None, x_min=None, x_max=None, y_min=None, y_max=None, z_bottom=None, z_center=None):
    a, b, c, d = rotated(prop, yaw)
    lx = x - (a + b) / 2 if x is not None else x_min - a if x_min is not None else x_max - b
    ly = y - (c + d) / 2 if y is not None else y_min - c if y_min is not None else y_max - d
    s = prop['scale']
    lz = z_center - (prop['lo'][2] + prop['hi'][2]) / 2 * s if z_center is not None else z_bottom - prop['lo'][2] * s
    B.box = (lx + a, lx + b, ly + c, ly + d, lz + prop['lo'][2] * s, lz + prop['hi'][2] * s)
    return lx, ly, lz


B.anchor, B.rotated_bounds = anchor, rotated
sys.modules['build_test_range'] = B
S = types.ModuleType('rifugio_risorse')
S.INFO, S.MESH, S.M = info, {k: mock.MagicMock() for k in info}, mock.MagicMock()
S.MODELS = os.path.join(ROOT, 'assets_src', 'rifugio')
sys.modules['rifugio_risorse'] = S
import rifugio_interni as I  # noqa: E402

real = I.put


def put(what, yaw, z, folder='Arredi', scale=None, touch=True, **where):
    if what not in info and what not in B.PROP:
        missing.add(what)
        return None
    out = real(what, yaw, z, folder, scale, touch, **where)
    solid = touch and info.get(what, {}).get('collide', 'complex') != 'none' and what not in ('Lantern_01', 'dartboard', 'fancy_picture_frame_01', 'fancy_picture_frame_02', 'hanging_picture_frame_01', 'hanging_picture_frame_02')
    # a piece turned by any angle is smaller than its box
    slack = 0.0 if yaw % 90 in (0, 90) else 12.0
    x0, x1, y0, y1, z0, z1 = B.box
    placed.append((what, (x0 + slack, x1 - slack, y0 + slack, y1 - slack, z0, z1), solid, folder))
    return out


I.put = put
f = lambda o, d, n: types.SimpleNamespace(o=o, d=d, n=n, yaw=math.degrees(math.atan2(d[1], d[0])), inwards=math.degrees(math.atan2(n[1], n[0])), at=lambda a, t, z=0.0: (o[0] + d[0] * a + n[0] * t, o[1] + d[1] * a + n[1] * t, z))
I.L = types.SimpleNamespace(SIDE={'S': f((0, 0), (0, 1), (1, 0)), 'N': f((P.LX, 0), (0, 1), (-1, 0)), 'W': f((0, 0), (1, 0), (0, 1)), 'E': f((0, P.LY), (1, 0), (0, -1))}, cube=mock.MagicMock())
for step in (I.cellar, I.ground_floor, I.upper_floor, I.signs_of_life, I.lights, I.outside):
    step()

bad = []
storey = {r[0]: r[2] for r in P.ROOMS}
near = lambda b, x, y: math.hypot(max(b[0] - x, 0, x - b[1]), max(b[2] - y, 0, y - b[3]))
stand = [('ordigno ' + r, x, y, P.Z[storey[r]], 42) for r, (x, y), _ in P.BOMBS] + [('partenza %s' % r, x, y, P.Z[storey[r]], 38) for r, v in P.DEFENDERS.items() for x, y, _ in v]
stand += [('arrivo ' + n, x, y, P.snow(x, y), 260) for n, (x, y), _ in P.ENTRIES]
for what, b, solid, _ in placed:
    for name, x, y, z, room in stand:
        if solid and near(b, x, y) < room and b[4] < z + 180 and b[5] > z + 20:
            bad.append('%s sopra %s (%.0f cm)' % (what, name, near(b, x, y)))
# openings: nothing solid within reach, nothing hung over them
ways = []
for s, axis, mid, p0, p1, _, _, _, holes in P.WALLS:
    for h in holes:
        lo, hi = (h[3], h[4]) if h[2] == 'sill' else (0, 212)
        ways.append((s, axis, mid, h[0], h[1], lo, hi, h[2]))
for side, s, _, c, w, lo, hi, kind in P.OPENINGS:
    ways.append((s, 'y' if side in 'SN' else 'x', {'S': 20, 'N': P.LX - 20, 'W': 20, 'E': P.LY - 20}[side], c, w, lo, hi, kind))
for what, b, solid, folder in placed:
    for s, axis, mid, c, w, lo, hi, kind in ways:
        u0, u1, v0, v1 = (b[0], b[1], b[2], b[3]) if axis == 'x' else (b[2], b[3], b[0], b[1])
        z = P.Z[s]
        reach = 75 if kind in ('door', 'arch') else 32
        if solid and kind in ('door', 'arch', 'hole') and u1 > c - w / 2 + 6 and u0 < c + w / 2 - 6 and v1 > mid - reach and v0 < mid + reach and b[4] < z + min(hi, 180) and b[5] > z + 14:
            bad.append('%s davanti a %s %s%d a %d' % (what, kind, axis, mid, c))
        if folder.endswith('Muri') and what not in ('Tenda_130', 'Tenda_150', 'Presa') and u1 > c - w / 2 - 8 and u0 < c + w / 2 + 8 and v1 > mid - 34 and v0 < mid + 34 and b[4] < z + hi + 8 and b[5] > z + lo - 8 and hi > 30:
            bad.append('%s appeso sopra %s %s%d a %d' % (what, kind, axis, mid, c))
SOFT = ('Tappeto', 'Passatoia', 'Zerbino', 'Fogli', 'Scarponi', 'Cose_', 'Tavola_App', 'Attrezzi_', 'Cespuglio')
for i, (w1, a, s1, f1) in enumerate(placed):
    for w2, b, s2, f2 in placed[:i]:
        if w1.startswith(SOFT) or w2.startswith(SOFT) or 'Luci' in (f1, f2) or 'Esterno' in f1 or 'Lantern' in w1 + w2:
            continue
        o = [min(a[k + 1], b[k + 1]) - max(a[k], b[k]) for k in (0, 2, 4)]
        need = (2, 2, 6) if f1.endswith('Muri') or f2.endswith('Muri') else (8, 8, 8)
        if all(q > n for q, n in zip(o, need)):
            bad.append('%s dentro %s a (%.0f, %.0f) piano %.0f: %s' % (w1, w2, (a[0] + a[1]) / 2, (a[2] + a[3]) / 2, a[4], [round(q) for q in o]))
print('%d oggetti, %d nomi mancanti %s' % (len(placed), len(missing), sorted(missing)))
print('\n'.join(sorted(set(bad))) or 'nessun conflitto')
print('%d conflitti' % len(set(bad)))
