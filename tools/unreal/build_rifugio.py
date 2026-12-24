"""Builds the map RIFUGIO CERVO BIANCO (/Game/Maps/L_Rifugio).

    .\\tools\\level.ps1 -Script build_rifugio.py

The plan is tools/rifugio/plan.py, the shapes come from tools/blender/make_rifugio.py, materials and imports from
rifugio_risorse.py. Here: walls (many can be broken), floors, doors, windows, boards, ropes, stairs to walk on, lights,
furniture (rifugio_interni.py), snow and trees, and what the game needs to know (rooms, sites, starts, cameras).
"""
import json
import math
import os
import random
import sys
import types

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, '..', 'rifugio')]
import plan as P  # noqa: E402
import build_test_range as R  # noqa: E402
import rifugio_risorse as S  # noqa: E402

EAS, M, MESH, INFO = R.EAS, S.M, S.MESH, S.INFO
log, warn, report = R.log, R.warn, R.report
MAP_PATH = '/Game/Maps/L_Rifugio'
B, G, U = P.Z
PAWN = unreal.CollisionChannel.ECC_PAWN
BLOCK, IGNORE = unreal.CollisionResponseType.ECR_BLOCK, unreal.CollisionResponseType.ECR_IGNORE


# ---------------------------------------------------------------------------------------------- frames
class Frame:
    """A wall seen from its own side: a along it, t across it from the outer (or first) face inwards, z up."""

    def __init__(self, o, d, n):
        self.o, self.d, self.n = o, d, n
        self.yaw = math.degrees(math.atan2(d[1], d[0]))      # the way it runs
        self.inwards = math.degrees(math.atan2(n[1], n[0]))  # the way it looks on the inner side
        self.hand = 1.0 if d[1] * n[0] - d[0] * n[1] > 0 else -1.0      # does it run to the right of who looks inwards

    def at(self, a, t, z=0.0):
        return (self.o[0] + self.d[0] * a + self.n[0] * t, self.o[1] + self.d[1] * a + self.n[1] * t, z)


SIDE = {'S': Frame((0.0, 0.0), (0, 1), (1, 0)), 'N': Frame((P.LX, 0.0), (0, 1), (-1, 0)), 'W': Frame((0.0, 0.0), (1, 0), (0, 1)), 'E': Frame((0.0, P.LY), (1, 0), (0, -1))}
WING = {'S': Frame(P.wing(0, P.WING_S), P._wd, (-P._wn[0], -P._wn[1])), 'N': Frame(P.wing(0, P.WING_N), P._wd, P._wn), 'X': Frame(P.wing(P.WING_LEN, 0), P._wn, (-P._wd[0], -P._wd[1]))}


def tower_side(angle):
    c, s = math.cos(math.radians(angle)), math.sin(math.radians(angle))
    return Frame((P.TOWER[0] + c * P.TOWER_OUT, P.TOWER[1] + s * P.TOWER_OUT), (-s, c), (-c, -s))


def across(axis, mid, half=6.0):
    """A partition between two rooms: t goes from 0 to its thickness, towards the greater coordinate."""
    return Frame((0.0, mid - half), (1, 0), (0, 1)) if axis == 'x' else Frame((mid - half, 0.0), (0, 1), (1, 0))


def name_of(actor, name, folder):
    R.label(actor, name, folder)
    return actor


def cube(name, center, size, yaw, mat, folder, pitch=0.0):
    actor = EAS.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(*center), unreal.Rotator(0.0, pitch, yaw))
    c = actor.static_mesh_component
    c.set_static_mesh(R.CUBE)
    c.set_material(0, mat)
    actor.set_actor_scale3d(unreal.Vector(max(size[0], 0.05) / 100.0, max(size[1], 0.05) / 100.0, max(size[2], 0.05) / 100.0))
    return name_of(actor, name, folder)


def fbox(name, f, a0, a1, t0, t1, z0, z1, mat, folder='Casa/Muri'):
    return cube(name, f.at((a0 + a1) / 2.0, (t0 + t1) / 2.0, (z0 + z1) / 2.0), (abs(a1 - a0), abs(t1 - t0), abs(z1 - z0)), f.yaw, mat, folder)


def fwall(name, f, t0, t1, a0, a1, z0, z1, holes, mat, folder='Casa/Muri', wood=None):
    """Holes: (middle, width, bottom, top). wood: (room, storey) whose joinery runs along the inner face, at t1."""
    pieces, cursor = [], a0
    for c, w, lo, hi in sorted(holes):
        o0, o1 = c - w / 2.0, c + w / 2.0
        if o1 <= a0 or o0 >= a1:
            continue
        if o0 > cursor:
            pieces.append((cursor, o0, z0, z1))
        if lo > z0:
            pieces.append((o0, o1, z0, lo))
        if hi < z1:
            pieces.append((o0, o1, hi, z1))
        cursor = o1
    if cursor < a1:
        pieces.append((cursor, a1, z0, z1))
    for i, (s, e, lo, hi) in enumerate(pieces):
        fbox('%s_%02d' % (name, i), f, s, e, t0, t1, lo, hi, mat, folder)
        if wood:
            joinery(f, s, e, t1, 1.0, lo, hi, P.Z[wood[1]], wood[0], holes, z1)


# ---- skirting, rail, cornice: what runs along the walls of a room (height of the first, middle of the second, size of the third)
WOOD = {                                                 # today: only a thin skirting; the second and the third number (rail, cornice) are there if one wants them back
    'STUBE': ('Miele', 7, 0, 0), 'BIBLIOTECA': ('Miele', 7, 0, 0), 'CAMINO': ('Scuro', 7, 0, 0), 'BILIARDO': ('Scuro', 7, 0, 0), 'MUSICA': ('Scuro', 7, 0, 0), 'BALLATOIO': ('Scuro', 7, 0, 0),
    'PASSERELLA': ('Scuro', 7, 0, 0), 'INGRESSO': ('Scuro', 7, 0, 0), 'CORR1O': ('Scuro', 7, 0, 0), 'CORR1E': ('Scuro', 7, 0, 0), 'CORR2O': ('Scuro', 7, 0, 0), 'CORR2E': ('Scuro', 7, 0, 0),
    'BIGLIETTI': ('Scuro', 7, 0, 0), 'METEO': ('Scuro', 7, 0, 0), 'ALLOGGIO': ('Miele', 7, 0, 0), 'CAMERATA': ('Miele', 7, 0, 0), 'GUIDE': ('Scuro', 7, 0, 0), 'SPOGLIATOIO': ('Scuro', 8, 0, 0),
    'SOCCORSO': ('Grigio', 8, 0, 0), 'CORR0': ('Grigio', 10, 0, 0), 'OFFICINA': ('Grigio', 10, 0, 0), 'LAVANDERIA': ('Grigio', 8, 0, 0), 'CUCINA': ('Chiaro', 8, 0, 0), 'BAGNI': ('Chiaro', 8, 0, 0),
    'SCALE1': ('Scuro', 0, 0, 0), 'SCALE2': ('Scuro', 7, 0, 0), 'DISPENSA': ('Scuro', 8, 0, 0), 'DEPOSITO': ('Scuro', 8, 0, 0),
}
RUNS = []
PANELLED = ('STUBE', 'BIBLIOTECA')                       # upright slats of oak from the skirting to the ceiling, dark between them
PITCH, SLAT = 8.5, 5.6                                  # as in ABFWall::BuildTrims


def wood_of(rid, storey):
    if rid == 'CAMINO' and storey == 2:
        return ('Scuro', 0, 0, 0)                       # over the void of the hall
    return WOOD.get(rid, ('Scuro', 0, 0, 0))


def run_of(kind, f, a0, a1, t, out, foot, tall, deep, hung):
    if a1 - a0 < 1.5:
        return
    x, y, z = f.at((a0 + a1) / 2.0, t - out * 0.05, foot + (tall if hung else 0.0))
    RUNS.append((kind, unreal.Transform(location=[x, y, z], rotation=unreal.Rotator(180.0 if hung else 0.0, 0.0, f.inwards + (0.0 if out > 0 else 180.0)), scale=[deep / 10.0, (a1 - a0) / 100.0, tall / 10.0])))


def joinery(f, a0, a1, t, out, lo, hi, floor, rid, holes, top):
    """Along one face of a solid piece of wall; it stops at the casings of the openings beside it."""
    kind, skirt, rail, crown = wood_of(rid, P.Z.index(floor))

    def shy(z):
        left = any(abs(c + w / 2.0 - a0) < 0.2 and b - 12 < z < u + 12 for c, w, b, u in holes)
        right = any(abs(c - w / 2.0 - a1) < 0.2 and b - 12 < z < u + 12 for c, w, b, u in holes)
        return a0 + (5.0 if left else 0.0), a1 - (5.0 if right else 0.0)

    if skirt and lo <= floor + 1.0 and hi > floor + skirt:
        p, q = shy(floor + 5.0)
        run_of(kind, f, p, q, t, out, floor, skirt, 1.9, False)
    if rail and lo < floor + rail - 4 and hi > floor + rail + 4:
        p, q = shy(floor + rail)
        run_of(kind, f, p, q, t, out, floor + rail - 2.6, 5.2, 3.0, True)
    if crown and hi >= top - 1.0:
        run_of(kind, f, a0, a1, t, out, top - crown, crown, crown * 0.72, True)
    if rid in PANELLED:
        z0, z1 = max(lo, floor + skirt), min(hi, top - crown)
        p, q = shy((z0 + z1) / 2.0)
        n = max(1, int(round((q - p) / PITCH))) if z1 - z0 > 6.0 and q - p > SLAT else 0
        for i in range(n):
            a = p + (q - p) * (i + 0.5) / n - SLAT / 2.0
            x, y, z = f.at(a, t - out * 0.05, (z0 + z1) / 2.0)
            RUNS.append((kind, unreal.Transform(location=[x, y, z], rotation=unreal.Rotator(90.0 * out * f.hand, 0.0, f.inwards + (0.0 if out > 0 else 180.0)), scale=[2.2 / 10.0, (z1 - z0) / 100.0, SLAT / 10.0])))


def hang_joinery():
    kinds = ['Scuro', 'Miele', 'Chiaro', 'Grigio']
    a = R.spawn(unreal.BFScatter, (0, 0, 0))
    R.configure(a, {'count': 0, 'cull_distance': 0.0, 'place_meshes': [kinds.index(k) for k, _ in RUNS], 'places': [q for _, q in RUNS], 'meshes': [MESH['Profilo_' + k] for k in kinds]})
    name_of(a, 'Falegnameria', 'Casa/Infissi')
    log('%d lengths of skirting, rail and cornice' % len(RUNS))


def plates(name, x0, x1, y0, y1, z0, z1, holes, mat, folder):
    """A flat box with rectangular holes (x0, x1, y0, y1); a hole may stick out of it."""
    cut = [(max(h[0], x0), min(h[1], x1), max(h[2], y0), min(h[3], y1)) for h in holes if h[0] < x1 and h[1] > x0 and h[2] < y1 and h[3] > y0]
    R.slab(name, x0, x1, y0, y1, z0, z1, cut, mat, folder)


# ---------------------------------------------------------------------------------------------- how each room looks
# walls, floor, ceiling
LOOK = {
    'CANTINA': ('casseri_scuro', 'gres_scuro_pav', 'casseri_scuro'), 'LAVANDERIA': ('fascia_grigia', 'gres_pav', 'soffitto_nuovo'), 'DEPOSITO': ('casseri_muro', 'cemento_liscio', 'casseri_muro'),
    'GARAGE': ('casseri_muro', 'cemento_liscio', 'casseri_muro'), 'CORR0': ('fascia_blu', 'gres_scuro_pav', 'soffitto_nuovo'), 'CALDAIA': ('casseri_muro', 'cemento_liscio', 'casseri_muro'),
    'SCALE0': ('casseri_muro', 'gres_scuro_pav', 'soffitto_nuovo'), 'OFFICINA': ('fascia_grigia', 'cemento_liscio', 'casseri_muro'), 'ARGANO': ('casseri_muro', 'cemento_liscio', 'casseri_muro'),
    'STUBE': ('fondo_doghe', 'rovere_pav', 'soffitto_nuovo'), 'CAMINO': ('liscio_caldo', 'rovere_pav', 'rovere_soffitto'), 'BILIARDO': ('liscio_scuro', 'rovere_scuro_pav', 'soffitto_nuovo'),
    'BIGLIETTI': ('liscio_bianco', 'gres_pav', 'soffitto_nuovo'), 'CORR1O': ('liscio_bianco', 'gres_pav', 'soffitto_nuovo'), 'CORR1E': ('liscio_bianco', 'gres_pav', 'soffitto_nuovo'),
    'CUCINA': ('rivestito_bianco', 'gres_scuro_pav', 'soffitto_nuovo'), 'DISPENSA': ('liscio_grigio', 'gres_scuro_pav', 'soffitto_nuovo'), 'SPOGLIATOIO': ('fascia_blu', 'gres_scuro_pav', 'soffitto_nuovo'),
    'INGRESSO': ('casseri_muro', 'gres_scuro_pav', 'rovere_soffitto'), 'SCALE1': ('liscio_bianco', 'gres_pav', 'soffitto_nuovo'), 'SOCCORSO': ('fascia_blu', 'gres_pav', 'soffitto_nuovo'),
    'STAZIONE': ('casseri_muro', 'cemento_liscio', 'casseri_muro'), 'BIBLIOTECA': ('fondo_doghe', 'rovere_scuro_pav', 'soffitto_nuovo'), 'BALLATOIO': ('liscio_caldo', 'rovere_pav', 'rovere_soffitto'),
    'PASSERELLA': ('liscio_caldo', 'rovere_pav', 'rovere_soffitto'), 'MUSICA': ('liscio_blu', 'rovere_pav', 'soffitto_nuovo'), 'ALLOGGIO': ('liscio_caldo', 'moquette_blu', 'soffitto_nuovo'),
    'CORR2O': ('liscio_bianco', 'rovere_pav', 'soffitto_nuovo'), 'CORR2E': ('liscio_bianco', 'rovere_pav', 'soffitto_nuovo'), 'CAMERATA': ('liscio_bianco', 'rovere_pav', 'soffitto_nuovo'),
    'BAGNI': ('rivestito_bianco', 'gres_pav', 'soffitto_nuovo'), 'GUIDE': ('liscio_grigio', 'rovere_pav', 'soffitto_nuovo'), 'SCALE2': ('liscio_bianco', 'rovere_pav', 'soffitto_nuovo'),
    'METEO': ('liscio_grigio', 'rovere_scuro_pav', 'soffitto_nuovo'),
}
OUTDOOR = ('VERANDA', 'BALCONE', 'TERRAZZA', 'GROTTA', 'TORRE0', 'TORRE1', 'TORRE2', 'ARGANO', 'STAZIONE')
WEST = ('CANTINA', 'STUBE', 'BIBLIOTECA')


def box_of(rid):
    o = P.ROOM[rid][3]
    return min(p[0] for p in o), max(p[0] for p in o), min(p[1] for p in o), max(p[1] for p in o)


def room_at(storey, x, y):
    best = None
    for rid, _, s, outline, _ in P.ROOMS:
        if s == storey and P._dist((x, y), outline) == 0.0:
            best = best or rid
    if best is None and storey == 2 and 40 < x < 1120 and 760 < y < 1560:
        return 'CAMINO'
    return best


def paint_of(rid, storey=None):
    if rid == 'CAMINO' and storey == 2:
        return M['liscio_caldo']
    return M[LOOK[rid][0]] if rid in LOOK else M['roccia_muro' if rid == 'GROTTA' else 'muro_pietra']


def panel_kit():
    return {'core_material': M['cartongesso'], 'stud_material': M['legno_vivo'], 'steel_material': M['piastra'], 'frame_material': M['telaio_ferro']}


# ---------------------------------------------------------------------------------------------- openings
def lining(name, f, a0, a1, t0, t1, z0, z1, mat, casing=(), sill=False, folder='Casa/Infissi'):
    """Wood around an opening, with a casing on the faces listed: (t of the face, way it stands out)."""
    fbox(name + '_L', f, a0, a0 + 2.4, t0, t1, z0, z1, mat, folder)
    fbox(name + '_R', f, a1 - 2.4, a1, t0, t1, z0, z1, mat, folder)
    fbox(name + '_T', f, a0, a1, t0, t1, z1 - 2.4, z1, mat, folder)
    if sill:
        fbox(name + '_B', f, a0 - 5, a1 + 5, t0, t1 + 5, z0 - 3, z0 + 1.2, mat, folder)
    for i, (t, out) in enumerate(casing):
        tb = t + out * 1.3
        lo = z0 - (3 if sill else 0)
        fbox('%s_CL%d' % (name, i), f, a0 - 5, a0, t, tb, lo, z1 + 5, mat, folder)            # a slim band of folded steel, the same all round
        fbox('%s_CR%d' % (name, i), f, a1, a1 + 5, t, tb, lo, z1 + 5, mat, folder)
        fbox('%s_CT%d' % (name, i), f, a0, a1, t, tb, z1, z1 + 5, mat, folder)


def glass(name, f, a0, a1, t, z0, z1, folder='Casa/Infissi'):
    g = R.spawn(unreal.BFBreakableGlass, f.at((a0 + a1) / 2.0, t, (z0 + z1) / 2.0), f.inwards)
    R.configure(g, {'glass_material': M['vetro'], 'thickness': 0.6, 'width': a1 - a0, 'height': z1 - z0})
    name_of(g, name, folder)


def panes(name, f, a0, a1, t, z0, z1, mat, columns, rows=1, bar=5.0):
    """A window: outer frame, bars, and a glass in each light. The frame is a model (rifugio_difese.py of Blender), one for each size."""
    d0, d1 = t - 3.5, t + 3.5
    fr = 6.0
    drawn = MESH.get('Finestra_%dx%d_%dx%d' % (round(a1 - a0), round(z1 - z0), columns, rows))
    if drawn:
        o = R.spawn(unreal.StaticMeshActor, f.at((a0 + a1) / 2.0, t, z0), f.inwards)
        o.static_mesh_component.set_static_mesh(drawn)
        name_of(o, name + '_Telaio', 'Casa/Infissi')
    fbox = (lambda *a: None) if drawn else globals()['fbox']
    fbox(name + '_FL', f, a0, a0 + fr, d0, d1, z0, z1, mat, 'Casa/Infissi')
    fbox(name + '_FR', f, a1 - fr, a1, d0, d1, z0, z1, mat, 'Casa/Infissi')
    fbox(name + '_FT', f, a0 + fr, a1 - fr, d0, d1, z1 - fr, z1, mat, 'Casa/Infissi')
    fbox(name + '_FB', f, a0 + fr, a1 - fr, d0, d1, z0, z0 + fr, mat, 'Casa/Infissi')
    A0, A1, Z0, Z1 = a0 + fr, a1 - fr, z0 + fr, z1 - fr
    for i in range(1, columns):
        a = A0 + (A1 - A0) * i / columns
        fbox('%s_V%d' % (name, i), f, a - bar / 2, a + bar / 2, d0, d1, Z0, Z1, mat, 'Casa/Infissi')
    for j in range(1, rows):
        z = Z0 + (Z1 - Z0) * j / rows
        fbox('%s_H%d' % (name, j), f, A0, A1, d0 + 0.6, d1 - 0.6, z - bar / 2, z + bar / 2, mat, 'Casa/Infissi')
    for i in range(columns):
        for j in range(rows):
            glass('%s_G%d%d' % (name, i, j), f, A0 + (A1 - A0) * i / columns + (bar / 2 if i else 0), A0 + (A1 - A0) * (i + 1) / columns - (bar / 2 if i < columns - 1 else 0), t,
                  Z0 + (Z1 - Z0) * j / rows + (bar / 2 if j else 0), Z0 + (Z1 - Z0) * (j + 1) / rows - (bar / 2 if j < rows - 1 else 0))


def boards(name, f, a0, a1, t, z0, z1, room, back, up, is_window):
    """The barricade of an opening; its front looks to the inner side."""
    actor = R.spawn(unreal.BFWall, f.at((a0 + a1) / 2.0, t, z0), f.inwards)
    wood = M['perline']
    v = {'kind': unreal.BFPanel.BARRICADE, 'width': a1 - a0, 'height': z1 - z0, 'thickness': 3.4, 'skin_thickness': 1.6, 'can_reinforce': False, 'starts_up': up, 'window': is_window,
         'room_front': unreal.Name(room), 'room_back': unreal.Name(back or 'None'), 'paint_front': wood, 'paint_back': wood}
    v.update(panel_kit())
    v['core_material'] = wood
    R.configure(actor, v)
    name_of(actor, name, 'Casa/Assi')


def leaf(name, f, a0, a1, t, z, top, mat, initial=0, thickness=4.5):
    # a strip behind the edges: no daylight around a door that is shut
    for k, (p, q, lo, hi) in enumerate(((a0, a0 + 3.4, z, top), (a1 - 3.4, a1, z, top), (a0, a1, top - 3.4, top))):
        stop = fbox('%s_Battuta%d' % (name, k), f, p, q, t - thickness / 2 - 2.4, t - thickness / 2 - 0.2, lo, hi, M['telaio'], 'Casa/Porte')
        stop.static_mesh_component.set_collision_profile_name('NoCollision')
    actor = R.spawn(unreal.BFDoor, f.at(a0 + 0.8, t, z + 0.6), f.yaw)
    R.configure(actor, {'width': a1 - a0 - 1.6, 'height': top - z - 1.4, 'thickness': thickness, 'leaf_material': mat, 'handle_material': M['acciaio'], 'initial_state': initial,
                        'dress_mesh': MESH['Porta_Pannelli' if mat == M['porta_legno'] else 'Porta_Doghe']})
    name_of(actor, name, 'Casa/Porte')


def drone_hole(name, f, c, thick, z, note=True):
    """A steel frame at the foot of a wall; the game is told where it is."""
    m, w, h = M['zincato'], R.HOLE_W, R.HOLE_H
    a0, a1 = c - w / 2, c + w / 2
    fbox(name + '_L', f, a0, a0 + 0.8, 0, thick, z, z + h, m, 'Casa/Droni')
    fbox(name + '_R', f, a1 - 0.8, a1, 0, thick, z, z + h, m, 'Casa/Droni')
    fbox(name + '_T', f, a0, a1, 0, thick, z + h - 0.8, z + h, m, 'Casa/Droni')
    fbox(name + '_B', f, a0, a1, -4, thick, z - 1, z + 0.4, m, 'Casa/Droni')
    for i, (t, out) in enumerate(((0.0, -1.0), (thick, 1.0))):
        fbox('%s_BL%d' % (name, i), f, a0 - 3, a0, t, t + out, z, z + h + 3, m, 'Casa/Droni')
        fbox('%s_BR%d' % (name, i), f, a1, a1 + 3, t, t + out, z, z + h + 3, m, 'Casa/Droni')
        fbox('%s_BT%d' % (name, i), f, a0, a1, t, t + out, z + h, z + h + 3, m, 'Casa/Droni')
    if note:
        HOLES.append((f.at(c, -70, z + 10), f.at(c, thick + 90, z + 10)))


HOLES = []


def opening(name, f, thick, storey, room, c, w, lo, hi, kind, out_face=True):
    """What fills an opening of an outer wall."""
    z = P.Z[storey]
    a0, a1, z0, z1 = c - w / 2.0, c + w / 2.0, z + lo, z + hi
    wood = M['telaio']
    face = [(thick, 1.0)]
    if kind == 'win':
        t = thick * 0.38
        panes(name, f, a0, a1, t, z0, z1, wood, 2 if w >= 130 else 1)
        lining(name + '_In', f, a0, a1, t + 3.5, thick, z0, z1, wood, face, sill=True)
        boards('Assi_' + name, f, a0 + 2.6, a1 - 2.6, thick - 8.0, z0 + 1.6, z1 - 2.8, room, None, True, True)
    elif kind == 'door':
        lining(name + '_In', f, a0, a1, 6, thick, z0, z1, wood, face)
        leaf('Porta_' + name, f, a0 + 2.4, a1 - 2.4, thick - 12, z0, z1 - 2.4, M[{'INGRESSO': 'porta_verde', 'CUCINA': 'porta_verde'}.get(room, 'porta_blu')])
        boards('Assi_' + name, f, a0 + 2.6, a1 - 2.6, 9.0, z0 + 0.6, z1 - 2.8, room, None, True, False)
    elif kind == 'shutter':
        n = 3
        for i in range(n):
            b0, b1 = a0 + (a1 - a0) * i / n, a0 + (a1 - a0) * (i + 1) / n
            actor = R.spawn(unreal.BFWall, f.at((b0 + b1) / 2.0, thick * 0.55, z0), f.inwards)
            v = {'width': b1 - b0, 'height': z1 - z0, 'thickness': 7.0, 'skin_thickness': 1.4, 'stud_spacing': 60.0, 'room_front': unreal.Name(room), 'paint_front': M['serranda'], 'paint_back': M['serranda']}
            v.update(panel_kit())
            v.update(core_material=M['serranda'], stud_material=M['zincato'])
            R.configure(actor, v)
            name_of(actor, 'Serranda_%d' % i, 'Casa/Muri/Rompibili')
        lining(name + '_In', f, a0, a1, 4, thick, z0, z1, M['telaio_ferro'], face)
    elif kind == 'hole':
        drone_hole(name, f, c, thick, z0)
    elif kind == 'pane':
        panes(name, f, a0, a1, thick * 0.4, z0, z1, wood, max(1, int(round(w / 110.0))), max(1, int(round((hi - lo) / 130.0))), 8.0)
        lining(name + '_In', f, a0, a1, thick * 0.4 + 3.5, thick, z0, z1, wood, face, sill=lo > 5)
    elif kind == 'slit':
        glass(name + '_G', f, a0, a1, thick * 0.4, z0, z1)
        fbox(name + '_F1', f, a0, a1, thick * 0.4 - 2, thick * 0.4 + 2, (z0 + z1) / 2 - 1.6, (z0 + z1) / 2 + 1.6, M['telaio_ferro'], 'Casa/Infissi')
        fbox(name + '_S', f, a0 - 2, a1 + 2, -4, thick + 3, z0 - 4, z0, M['muro_pietra'], 'Casa/Infissi')
    elif kind in ('arch', 'open'):
        lining(name + '_In', f, a0, a1, 0, thick, z0, z1, wood, [(0.0, -1.0)] + face, sill=lo > 5)
        if kind == 'arch':
            boards('Assi_' + name, f, a0 + 2.6, a1 - 2.6, thick / 2.0, z0 + 0.6, z1 - 2.8, room, None, False, False)


# ---------------------------------------------------------------------------------------------- the shell
def shell():
    span = {('S', 0): (220, P.LY), ('S', 1): (220, P.LY), ('S', 2): (220, P.LY), ('N', 0): (1126, P.LY), ('N', 1): (0, P.LY), ('N', 2): (0, P.LY),
            ('W', 0): (220, 1132), ('W', 1): (220, P.LX), ('W', 2): (220, P.LX), ('E', 0): (0, P.LX), ('E', 1): (0, P.LX), ('E', 2): (0, P.LX)}
    outer = ('muro_pietra', 'intonaco_est', 'dietro_tronchi')
    for (side, storey), (a0, a1) in span.items():
        f = SIDE[side]
        z0, z1 = P.Z[storey], P.Z[storey] + (300 if storey == 2 else 340)
        z0 -= 30 if storey == 0 else 0
        holes = [(o[3], o[4], P.Z[storey] + o[5], P.Z[storey] + o[6]) for o in P.OPENINGS if o[0] == side and o[1] == storey]
        if side in 'WE':        # the corners belong to the long walls
            a0, a1 = max(a0, 40), min(a1, P.LX - 40) if a1 > 1200 else a1
        fwall('Muro_%s%d' % (side, storey), f, 0, 38, a0, a1, z0, z1, holes, M['malta' if storey == 0 else outer[storey]])
        # the inner face, room by room
        for rid, _, s, outline, _ in P.ROOMS:
            if s != storey or rid in OUTDOOR:
                continue
            x0, x1, y0, y1 = box_of(rid)
            touch = {'S': x0 == P.S0, 'N': x1 == P.N1, 'W': y0 == P.Y0, 'E': y1 == P.Y1}[side]
            if not touch:
                continue
            b0, b1 = (y0, y1) if side in 'SN' else (x0, x1)
            if rid in WEST:
                b0 = 226
            top = z1 if storey == 2 else P.Z[storey] + P.CEIL
            fwall('Interno_%s_%s' % (rid, side), f, 38, 40, b0 - 6 if b0 > 45 and rid not in WEST else b0, min(b1 + 6, P.LY - 40 if side in 'SN' else P.LX - 40), P.Z[storey], top, holes, paint_of(rid), wood=(rid, storey))
    # the great window is over the bay: the wall of the hall upstairs has its own plaster
    fwall('Interno_Sala_S', SIDE['S'], 38, 40, 894, 1566, U, P.EAVES, [(o[3], o[4], U + o[5], U + o[6]) for o in P.OPENINGS if o[0] == 'S' and o[1] == 2], paint_of('CAMINO', 2), wood=('CAMINO', 2))
    for i, (side, storey, room, c, w, lo, hi, kind) in enumerate(P.OPENINGS):
        opening('%s_%s%d_%d' % (room, side, storey, i), SIDE[side], 40.0, storey, room, c, w, lo, hi, kind)
    log('outer walls and %d openings' % len(P.OPENINGS))


def tower():
    half = P.TOWER_OUT * math.tan(math.radians(22.5))
    for angle in range(0, 360, 45):
        f = tower_side(angle)
        holes = [(o[2], o[3], P.Z[o[1]] + o[4], P.Z[o[1]] + o[5]) for o in P.TOWER_OPENINGS if o[0] == angle]
        # one storey over the other, so that each stretch has its own holes
        for storey, (z0, z1) in enumerate(((B - 30, G), (G, U), (U, P.TOWER_TOP))):
            fwall('Torre_%03d_%d' % (angle, storey), f, 0, 40, -half, half, z0, z1, [h for h in holes if z0 <= h[2] < z1], M['casseri_muro'], 'Torretta')
    for i, (angle, storey, c, w, lo, hi, kind) in enumerate(P.TOWER_OPENINGS):
        opening('TORRE%d_%d_%d' % (storey, angle, i), tower_side(angle), 40.0, storey, 'TORRE%d' % storey, c, w, lo, hi, kind)


def station():
    t = P.WALL_W
    for side, f in WING.items():
        for storey in (0, 1):
            z = P.Z[storey]
            z0, z1 = z - (30 if storey == 0 else 0), z + (340 if storey == 0 else 310)
            holes = [(o[2], o[3], z + o[4], z + o[5]) for o in P.WING_OPENINGS if o[0] == side and o[1] == storey]
            if side == 'X':
                a0, a1 = -P.WING_HALF, P.WING_HALF
            else:
                a0, a1 = P.wing_a(P.LY - 20, P.WING_S if side == 'S' else P.WING_N), P.WING_LEN - t
            fwall('Stazione_%s%d' % (side, storey), f, 0, t - 2, a0, a1, z0, z1, holes, M['casseri_scuro' if storey == 0 else 'dietro_tronchi'], 'Stazione')
            fwall('Stazione_Int_%s%d' % (side, storey), f, t - 2, t, a0 + (t if side == 'X' else 0), a1 - (t if side == 'X' else 0), z, z + 310, holes, paint_of('ARGANO' if storey == 0 else 'STAZIONE'), 'Stazione')
    for i, (side, storey, c, w, lo, hi, kind) in enumerate(P.WING_OPENINGS):
        opening('STAZIONE_%s%d_%d' % (side, storey, i), WING[side], t, storey, 'ARGANO' if storey == 0 else 'STAZIONE', c, w, lo, hi, kind)
    # floors in strips that follow the slanting wall of the house
    w = P.WINCH_STAIR
    cuts = sorted(set([-P.WING_HALF, -390.0, -280.0, P.WING_HALF] + [-280.0 + 700.0 * i / 14 for i in range(15)]))
    f = Frame(P.wing(0, 0), P._wd, P._wn)
    for i, (t0, t1) in enumerate(zip(cuts, cuts[1:])):
        a = P.wing_a(P.LY - 4, t0)
        end = P.WING_LEN - 4
        fbox('Argano_Pavimento_%02d' % i, f, a, end, t0, t1, B - 30, B, M['cemento_liscio'], 'Stazione')
        for k, (p, q) in enumerate(((a, w['hole'][0]), (w['hole'][1], P.PIT_A)) if t0 >= -391 and t1 <= -279 else ((a, P.PIT_A),)):
            if q > p:
                fbox('Banchina_%02d_%d' % (i, k), f, p, q, t0, t1, -27, 0, M['cemento_liscio'], 'Stazione')
                fbox('Argano_Soffitto_%02d_%d' % (i, k), f, p, q, t0, t1, -30, -27, M['casseri_muro'], 'Stazione')
        fbox('Terrazza_%02d' % i, f, a, P.WING_LEN, t0, t1, U - 26, U, M['neve_piana'], 'Stazione')
        fbox('Stazione_Soffitto_%02d' % i, f, a, P.WING_LEN - 2, t0, t1, U - 30, U - 26, M['casseri_muro'], 'Stazione')
    # over the open end, a beam
    fbox('Stazione_Trave', WING['X'], -P.WING_HALF + 4, P.WING_HALF - 4, -6, 26, G + 290, G + 312, M['telaio'], 'Stazione')


def partitions():
    kit = panel_kit()
    TRIM = {'Scuro': M['cornice_scura'], 'Miele': M['cornice_miele'], 'Chiaro': M['cornice_chiara'], 'Grigio': M['cornice_grigia']}
    count = 0
    for n, (storey, axis, mid, p0, p1, _, _, soft, holes) in enumerate(P.WALLS):
        f = across(axis, mid)
        z = P.Z[storey]
        high = 300.0 if storey == 2 else P.CEIL
        name = 'Parete_%d%s%d_%d' % (storey, axis, mid, n)

        def rooms(a):
            q0, q1 = f.at(a, -20), f.at(a, 32)
            return room_at(storey, q0[0], q0[1]) or 'None', room_at(storey, q1[0], q1[1]) or 'None'

        def solid(a0, a1, z0, z1, key):
            r0, r1 = rooms((a0 + a1) / 2.0)
            fbox('%s_%s_A' % (name, key), f, a0, a1, 0, 6, z0, z1, paint_of(r0, storey))
            fbox('%s_%s_B' % (name, key), f, a0, a1, 6, 12, z0, z1, paint_of(r1, storey))
            cut = [(h[0], h[1], z + (h[3] if h[2] == 'sill' else 0.0), z + (h[4] if h[2] == 'sill' else 212.0)) for h in holes]
            joinery(f, a0, a1, 0.0, -1.0, z0, z1, z, r0, cut, z + high)
            joinery(f, a0, a1, 12.0, 1.0, z0, z1, z, r1, cut, z + high)

        spans, cursor = [], float(p0)
        for h in sorted(holes):
            spans.append((cursor, h[0] - h[1] / 2.0))
            cursor = h[0] + h[1] / 2.0
        spans.append((cursor, float(p1)))
        for i, (a0, a1) in enumerate(spans):
            j0, j1 = (10 if i > 0 else 0), (10 if i < len(holes) else 0)   # the posts beside the openings stay
            if a1 - a0 <= 0:
                continue
            if not soft or a1 - a0 - j0 - j1 < 45:
                solid(a0, a1, z, z + high, 's%d' % i)
                continue
            if j0:
                solid(a0, a0 + j0, z, z + high, 'p%d' % i)
            if j1:
                solid(a1 - j1, a1, z, z + high, 'q%d' % i)
            b0, b1 = a0 + j0, a1 - j1
            m = max(1, int(math.ceil((b1 - b0) / 150.0 - 1e-6)))
            for k in range(m):
                c0, c1 = b0 + (b1 - b0) * k / m, b0 + (b1 - b0) * (k + 1) / m
                r0, r1 = rooms((c0 + c1) / 2.0)
                actor = R.spawn(unreal.BFWall, f.at((c0 + c1) / 2.0, 6.0, z), f.inwards)
                v = {'width': c1 - c0, 'height': high, 'thickness': 12.0, 'room_back': unreal.Name(r0), 'room_front': unreal.Name(r1), 'paint_back': paint_of(r0, storey), 'paint_front': paint_of(r1, storey)}
                v.update(kit)
                w0, w1 = wood_of(r0, storey), wood_of(r1, storey)
                v.update(trim_back=unreal.Vector(*w0[1:]), trim_front=unreal.Vector(*w1[1:]), panelled_front=r1 in PANELLED, panelled_back=r0 in PANELLED, trim_mesh=MESH['Profilo_' + w1[0]], trim_material=TRIM[w1[0]], trim_back_material=TRIM[w0[0]])
                R.configure(actor, v)
                name_of(actor, '%s_%d_%d' % (name, i, k), 'Casa/Muri/Rompibili')
                count += 1
        for i, h in enumerate(holes):
            c, w, kind = h[0], h[1], h[2]
            lo, hi = (h[3], h[4]) if kind == 'sill' else (0.0, 212.0)
            a0, a1 = c - w / 2.0, c + w / 2.0
            solid(a0, a1, z + hi, z + high, 'h%d' % i)
            if lo:
                solid(a0, a1, z, z + lo, 'b%d' % i)
            lining('%s_V%d' % (name, i), f, a0, a1, 0, 12, z + lo, z + hi, M['telaio'], [(0.0, -1.0), (12.0, 1.0)], sill=lo > 0)
            r0, r1 = rooms(c)
            if kind != 'sill':
                boards('Assi_%s_%d' % (name, i), f, a0 + 2.6, a1 - 2.6, 2.5 if kind == 'door' else 6.0, z + 0.6, z + hi - 2.8, r1, r0, False, False)
            if kind == 'door':
                leaf('Porta_%s_%d' % (name, i), f, a0 + 2.4, a1 - 2.4, 7.5, z, z + hi - 2.4, M['porta_legno'], 1 if (n + i) % 3 == 0 else 0, 4.0)
    # posts where the walls meet
    for storey in (0, 1, 2):
        lines = [w for w in P.WALLS if w[0] == storey and w[1] == 'y']
        seen = set()
        for w in P.WALLS:
            if w[0] != storey or w[1] != 'x':
                continue
            for x in (886.0, 1126.0):
                if min(abs(w[3] - x), abs(w[4] - x)) > 8 or (x, w[2]) in seen:
                    continue
                if any(l[2] == x and l[3] <= w[2] - 5 and l[4] >= w[2] + 5 for l in lines):
                    continue
                seen.add((x, w[2]))
                cube('Montante_%d_%d_%d' % (storey, x, w[2]), (x, w[2], P.Z[storey] + 155), (13.0, 13.0, 310.0 if storey < 2 else 300.0), 0.0, M['telaio'], 'Casa/Muri')
    log('%d sections of partitions can be broken' % count)


def floors():
    """For each storey: what one walks on in each room, the core, the ceiling of the room below."""
    bite = (40.0, 240.0, 40.0, 240.0)
    corner = tower_side(45)
    flat = {s: [f[1] for f in P.FLAT if f[0] == s] for s in (1, 2)}
    holes = {0: [bite], 1: [bite, P.STAIR_HOLE] + flat[1], 2: [bite, P.STAIR_HOLE, P.VOID] + flat[2]}

    def layer(name, rid, z0, z1, mat, cut):
        x0, x1, y0, y1 = box_of(rid)
        x0, x1 = x0 - (6 if x0 > 45 else 2), x1 + (6 if x1 < 1755 else 2)
        y0, y1 = y0 - (6 if y0 > 45 else 2), y1 + (6 if y1 < 2555 else 2)
        plates(name, x0, x1, y0, y1, z0, z1, cut, mat, 'Casa/Solai')
        if rid in WEST:
            fbox(name + '_Angolo', corner, -103.5, 103.5, -104, 14, z0, z1, mat, 'Casa/Solai')

    for rid, _, s, outline, _ in P.ROOMS:
        if rid not in LOOK or rid in OUTDOOR:
            continue
        cut = holes[s]
        layer('Pavimento_' + rid, rid, P.Z[s] - 2, P.Z[s], M[LOOK[rid][1]], cut)
        if s < 2 and rid != 'CAMINO':
            layer('Soffitto_' + rid, rid, P.Z[s + 1] - 30, P.Z[s + 1] - 28, M[LOOK[rid][2]], holes[s + 1])
        if s == 2 and rid not in ('BALLATOIO', 'PASSERELLA'):
            layer('Soffitto_' + rid, rid, P.EAVES, P.EAVES + 10, M[LOOK[rid][2]], [bite] if rid in WEST else [])
    # under the gallery, in the hall
    plates('Soffitto_Sala_A', 880, 1126, 754, 1566, U - 30, U - 28, holes[2], M['rovere_soffitto'], 'Casa/Solai')
    plates('Soffitto_Sala_B', 38, 880, 754, 900, U - 30, U - 28, holes[2], M['rovere_soffitto'], 'Casa/Solai')
    core = M['telaio']                                      # its edge is seen around the stairs and over the hall: a dark steel channel
    plates('Fondazione_A', 38, 1130, 38, 2562, B - 30, B - 2, holes[0], M['casseri_muro'], 'Casa/Solai')
    plates('Fondazione_B', 1130, 1762, 1126, 2562, B - 30, B - 2, [], M['casseri_muro'], 'Casa/Solai')
    plates('Solaio_1', 38, 1762, 38, 2562, G - 28, G - 2, holes[1], core, 'Casa/Solai')
    plates('Solaio_2', 38, 1762, 38, 2562, U - 28, U - 2, holes[2], core, 'Casa/Solai')
    for z0, z1, mat in ((B - 30, B - 2, M['casseri_muro']), (G - 28, G - 2, core), (U - 28, U - 2, core)):
        fbox('Solaio_Angolo_%d' % z0, corner, -103.5, 103.5, -104, 14, z0, z1, mat, 'Casa/Solai')
    # the roof, a solid layer between the boards one sees from below and the shingles; not over the ceilings only: the hall is open to it
    tan, run = math.tan(math.radians(P.SLOPE)), 900.0
    long = math.hypot(run, run * tan)
    for k, sign in (('S', 1), ('N', -1)):
        x = 900.0 - sign * run / 2
        z = P.EAVES + run * tan / 2 + 9
        cube('Tetto_%s' % k, (x, P.LY / 2, z), (long, P.LY, 6), 0.0, M['rovere_soffitto'], 'Casa/Tetto', pitch=sign * P.SLOPE)
    # hatches and stretches on joists
    kit = dict(panel_kit(), core_material=M['legno_vivo'], stud_material=M['telaio'])
    for i, (s, r, up, down, hatch) in enumerate(P.FLAT):
        x0, x1, y0, y1 = r
        actor = EAS.spawn_actor_from_class(unreal.BFWall, unreal.Vector(x1, (y0 + y1) / 2.0, P.Z[s] - 15.0), unreal.Rotator(0.0, 90.0, 0.0))
        v = {'kind': unreal.BFPanel.HATCH if hatch else unreal.BFPanel.FLOOR, 'width': y1 - y0, 'height': x1 - x0, 'thickness': 30.0, 'skin_thickness': 3.0, 'stud_spacing': 40.0, 'can_reinforce': bool(hatch),
             'room_front': unreal.Name(up), 'room_back': unreal.Name(down), 'paint_front': M['botola'] if hatch else M[LOOK[up][1]], 'paint_back': M['botola'] if hatch or down == 'GROTTA' else M[LOOK[down][2]]}
        v.update(kit)
        R.configure(actor, v)
        name_of(actor, '%s_%s_%s' % ('Botola' if hatch else 'Tratto', up, down), 'Casa/Solai')
        if hatch:
            for k, (a0, a1, b0, b1) in enumerate(((x0 - 5, x0, y0 - 5, y1 + 5), (x1, x1 + 5, y0 - 5, y1 + 5), (x0, x1, y0 - 5, y0), (x0, x1, y1, y1 + 5))):
                R.box_span('Botola_%d_Cornice_%d' % (i, k), a0, a1, b0, b1, P.Z[s] - 1, P.Z[s] + 1.0, M['telaio_ferro'], 'Casa/Solai')
    log('floors, ceilings, %d hatches and soft stretches' % len(P.FLAT))


# ---------------------------------------------------------------------------------------------- models that stand where they were drawn
def only_pawns(c):
    c.set_collision_profile_name('Custom')
    c.set_collision_enabled(unreal.CollisionEnabled.QUERY_AND_PHYSICS)
    c.set_collision_response_to_all_channels(IGNORE)
    c.set_collision_response_to_channel(PAWN, BLOCK)
    c.set_cast_shadow(False)
    c.set_editor_property('affect_distance_field_lighting', False)
    for key in ('visible_in_ray_tracing', 'affect_dynamic_indirect_lighting'):
        try:
            c.set_editor_property(key, False)
        except Exception:
            pass


def hidden_box(name, center, size, yaw, pitch=0.0):
    actor = cube(name, center, size, yaw, M['nero'], 'Gioco/Invisibili', pitch)
    only_pawns(actor.static_mesh_component)
    actor.set_actor_hidden_in_game(True)
    actor.set_editor_property('hidden', True)
    return actor


def slope(name, low, yaw, run, rise, width):
    """What the feet follow on a flight of stairs: a plank whose top goes from `low` up along yaw."""
    pitch = math.degrees(math.atan2(rise, run))
    long, thick = math.hypot(run, rise), 12.0
    c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    p = math.radians(pitch)
    out = run / 2 + math.sin(p) * thick / 2
    hidden_box(name, (low[0] + c * out, low[1] + s * out, low[2] + rise / 2 - math.cos(p) * thick / 2), (long, width, thick), yaw, pitch)


def place_models():
    for name, info in INFO.items():
        if info.get('prop'):
            continue
        actor = R.spawn(unreal.StaticMeshActor, (0, 0, 0))
        c = actor.static_mesh_component
        c.set_static_mesh(MESH[name])
        kind = info['collide']
        if kind == 'none':
            c.set_collision_profile_name('NoCollision')
            c.set_editor_property('affect_distance_field_lighting', False)
        elif kind == 'shots':
            c.set_collision_profile_name('Custom')
            c.set_collision_enabled(unreal.CollisionEnabled.QUERY_AND_PHYSICS)
            c.set_collision_response_to_all_channels(BLOCK)
            c.set_collision_response_to_channel(PAWN, IGNORE)
        elif kind == 'pawns':
            only_pawns(c)
            actor.set_actor_hidden_in_game(True)
            actor.set_editor_property('hidden', True)
        if info.get('far'):
            c.set_cast_shadow(False)
        if name.startswith(('Ghiaccioli', 'Balcone_Ghiaccio', 'Veranda_Ghiaccio', 'Torretta_Ghiaccio', 'Funivia_Cavi')):
            c.set_cast_shadow(False)
        name_of(actor, name, 'Terreno' if info.get('ground') or info.get('far') else 'Modelli')
    # the stairs
    q = P.STAIR
    for s in (0, 1):
        for k, (yaw, x, z) in (('west', (0.0, q['x0'], P.Z[s])), ('east', (180.0, q['x1'], P.Z[s] + 170))):
            y0, y1 = q[k]
            slope('Rampa_Scale_%d_%s' % (s, k), (x, (y0 + y1) / 2, z), yaw, 300.0, 170.0, y1 - y0)
    for key, w, z, foot, top in (('Argano', P.WINCH_STAIR, B, 810.0, 250.0), ('Terrazza', P.TERRACE_STAIR, G, 560.0, -60.0)):
        mid = (w['t0'] + w['t1']) / 2
        slope('Rampa_' + key, (*P.wing(foot, mid), z), P.WING_YAW + 180.0, foot - top, 340.0, w['t1'] - w['t0'])
    log('%d models in place' % len([1 for i in INFO.values() if not i.get('prop')]))


def veranda_glass():
    v = P.VERANDA
    n_all = 0
    for i, (p, q) in enumerate(zip(v, v[1:])):
        length = math.hypot(q[0] - p[0], q[1] - p[1])
        d = ((q[0] - p[0]) / length, (q[1] - p[1]) / length)
        f = Frame(p, d, (d[1], -d[0]))
        n = max(1, int(round(length / 92.0)))
        for k in range(n):
            a0, a1 = length * k / n + (9 if k == 0 else 4), length * (k + 1) / n - (9 if k == n - 1 else 4)
            glass('Veranda_Vetro_%d_%d' % (i, k), f, a0, a1, 0.0, 70.5, 202.5, 'Casa/Infissi')
            glass('Veranda_Sopraluce_%d_%d' % (i, k), f, a0, a1, 0.0, 207.5, 256.0, 'Casa/Infissi')
            n_all += 2
    log('%d panes in the bay' % n_all)


def ropes():
    def rope(name, f, a0, a1, z0, top, plane=14.0):
        """The body hangs in front of the logs: the plane is a little inside the face of the wall."""
        x, y, _ = f.at((a0 + a1) / 2.0, plane)
        actor = R.spawn(unreal.BFRopeWall, (x, y, z0), f.inwards + 180.0)
        R.configure(actor, {'width': a1 - a0, 'height': top - z0, 'rope_material': M['fune']})
        name_of(actor, 'Corda_' + name, 'Gioco/Corde')
    s = SIDE
    rope('Sud_Ovest', s['S'], 262, 810, B, 300)          # under the balcony: the windows of the two lower storeys
    rope('Sud_Est', s['S'], 1510, 2078, B, 300)
    rope('Sud_Fondo', s['S'], 2105, 2585, B, 565)
    rope('Nord_Ovest', s['N'], 60, 1175, G, 565)
    rope('Nord_Est', s['N'], 1525, 2585, G, 565)
    rope('Ovest_Alto', s['W'], 1090, 1780, G, 565)
    rope('Ovest_Basso', s['W'], 262, 1085, B, 565)
    rope('Est', s['E'], 1190, 1780, G, 565)
    rope('Stazione', WING['S'], 330, 1270, B, 270, 8.0)
    for i, (g0, g1) in enumerate(P.BALCONY_GAPS):         # up to the balcony, through the gaps of its railing
        rope('Balcone_%d' % i, Frame((-130.0, 0.0), (0, 1), (1, 0)), g0 - 40, g1 + 40, B, U)


# ---------------------------------------------------------------------------------------------- outside
def environment():
    # towards evening: the last sun, low and golden, blue shade on the snow, the lamps already lit. Never dark: one must still see who is there
    R.build_environment()
    for a in EAS.get_all_level_actors():
        n = a.get_actor_label()
        if n == 'Sun':
            a.set_actor_rotation(unreal.Rotator(0.0, -4.2, 38.0), False)
            R.set_props(a.get_component_by_class(unreal.DirectionalLightComponent), {'intensity': 2600.0, 'use_temperature': True, 'temperature': 5000.0, 'light_source_angle': 1.2, 'dynamic_shadow_distance_movable_light': 20000.0})
        elif n == 'HeightFog':
            R.set_props(a.get_component_by_class(unreal.ExponentialHeightFogComponent), {
                'fog_density': 0.010, 'fog_height_falloff': 0.06, 'volumetric_fog_extinction_scale': 1.0, 'volumetric_fog_distance': 7000.0, 'start_distance': 300.0})
        elif n == 'PostProcess_Global':
            s = a.get_editor_property('settings')
            v4 = unreal.Vector4
            for key, value in {'white_temp': 5050.0, 'auto_exposure_bias': 0.36, 'auto_exposure_min_brightness': 4.0, 'auto_exposure_max_brightness': 15.2,
                               'bloom_intensity': 0.55, 'bloom_threshold': -1.0, 'vignette_intensity': 0.20, 'film_grain_intensity': 0.05, 'scene_fringe_intensity': 0.0, 'sharpen': 0.45,
                               'local_exposure_highlight_contrast_scale': 0.60, 'local_exposure_shadow_contrast_scale': 0.62, 'local_exposure_detail_strength': 1.12,
                               # neutral whites, a little blue in the shade, blacks that are black: one reads the room and who is in it
                               'color_saturation': v4(0.94, 0.94, 0.94, 1.0), 'color_contrast': v4(1.04, 1.04, 1.04, 1.0), 'color_saturation_shadows': v4(0.90, 0.90, 0.90, 1.0),
                               'color_gain_shadows': v4(0.93, 0.98, 1.08, 1.0), 'color_gain_midtones': v4(0.97, 0.995, 1.035, 1.0), 'color_gain_highlights': v4(1.0, 1.0, 1.0, 1.0),
                               'film_slope': 0.90, 'film_toe': 0.54, 'film_shoulder': 0.26,
                               'ambient_occlusion_intensity': 0.7, 'ambient_occlusion_radius': 60.0}.items():
                s.set_editor_property(key, value)
                s.set_editor_property('override_' + key, True)
            a.set_editor_property('settings', s)


def limits():
    x0, x1, y0, y1, h = -3150.0, 3700.0, -3300.0, 6050.0, 2600.0
    for name, c, s in (('S', (x0, (y0 + y1) / 2), (60, y1 - y0)), ('N', (x1, (y0 + y1) / 2), (60, y1 - y0)), ('O', ((x0 + x1) / 2, y0), (x1 - x0, 60)), ('E', ((x0 + x1) / 2, y1), (x1 - x0, 60))):
        hidden_box('Limite_' + name, (c[0], c[1], 400.0), (s[0], s[1], h), 0.0)


# ---------------------------------------------------------------------------------------------- what the game knows
def text(s):
    return unreal.Text(s)


def struct(cls, **values):
    out = cls()
    for k, v in values.items():
        out.set_editor_property(k, v)
    return out


def outline_of_house():
    m = 20.0
    ring = P.octagon(P.TOWER, P.TOWER_OUT + m)
    order = sorted(ring, key=lambda p: math.degrees(math.atan2(p[1] - P.TOWER[1], p[0] - P.TOWER[0])) % 360)   # 22.5, 67.5, 112.5 ...
    west = [p for p in order if 100 < math.degrees(math.atan2(p[1] - P.TOWER[1], p[0] - P.TOWER[0])) % 360 < 350]
    out = [(P.LX + m, -m), (P.LX + m, P.LY + m), P.wing(P.wing_a(P.LY + m, P.WING_N - m), P.WING_N - m), P.wing(P.WING_LEN + m, P.WING_N - m), P.wing(P.WING_LEN + m, P.WING_S + m),
           P.wing(P.wing_a(P.LY + m, P.WING_S + m), P.WING_S + m), (-m, P.LY + m), (-m, P.VERANDA[-1][1])] + [(p[0] - (m if p[0] < 0 else 0), p[1]) for p in reversed(P.VERANDA[1:-1])] + [(-m, P.VERANDA[0][1]), (-m, 256.0)]
    return out + west + [(256.0, -m)]


def map_info():
    actor = R.spawn(unreal.BFMapInfo, (900, 1300, 0))
    rooms = []
    for rid, label, s, outline, objective in P.ROOMS:
        high = {'TORRE2': 440.0, 'CAMINO': 680.0}.get(rid, 330.0)   # the great hall goes up past the gallery
        rooms.append(struct(unreal.BFMapRoom, id=unreal.Name(rid), label=text(label), outline=[unreal.Vector2D(*p) for p in outline], min_z=P.Z[s] - 5.0, max_z=P.Z[s] + high - 6.0, floor=s, objective=bool(objective)))
    R.configure(actor, {'title': text(P.TITLE), 'floors': [text(f) for f in P.FLOORS], 'rooms': rooms,
                        'sites': [struct(unreal.BFMapSite, a=unreal.Name(a), b=unreal.Name(b)) for a, b in P.SITES],
                        'entries': [struct(unreal.BFMapEntry, label=text(n), place=unreal.Vector2D(*p)) for n, p, _ in P.ENTRIES],
                        'holes': [struct(unreal.BFMapHole, outside=unreal.Vector(*a), inside=unreal.Vector(*b)) for a, b in HOLES],
                        'house': [unreal.Vector2D(*p) for p in outline_of_house()]})
    name_of(actor, 'Pianta', 'Gioco')
    log('map info: %d rooms, %d sites, %d holes for drones' % (len(rooms), len(P.SITES), len(HOLES)))


def mission():
    storey = {r[0]: r[2] for r in P.ROOMS}
    for room, (x, y), yaw in P.BOMBS:
        a = R.spawn(unreal.BFBomb, (x, y, P.Z[storey[room]]), yaw)
        R.configure(a, {'room': unreal.Name(room)})
        name_of(a, 'Ordigno_' + room, 'Gioco/Obiettivi')
    R.start('PlayerStart_Free', '', (790, 1420, G + 100), 180.0)
    for e, (name, (x, y), yaw) in enumerate(P.ENTRIES):
        c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
        for i in range(5):
            side, back = (i - 2) * 95.0, 40.0 * (i % 2)
            px, py = x - s * side - c * back, y + c * side - s * back
            R.start('Start_Attack_E%d_%d' % (e, i), 'Attack', (px, py, P.snow(px, py) + 101), yaw)
            px, py = x - s * side * 0.8 + c * 190, y + c * side * 0.8 + s * 190
            R.start('Start_Drone_E%d_%d' % (e, i), 'Drone', (px, py, P.snow(px, py) + 18), yaw)
    for room, places in P.DEFENDERS.items():
        for i, (x, y, yaw) in enumerate(places):
            R.start('Start_Defense_%s_%d' % (room, i), 'Defense', (x, y, P.Z[storey[room]] + 100), yaw)
    cam = R.security_camera
    cam('PIAZZALE', 0, (1822, 1500, 285), 0.0, (-30, -20))
    cam('SALA DEL CAMINO', 1, (1116, 1552, 300), 180.0, (42, -26))
    cam('CORRIDOIO', 2, (1006, 2556, 285), -90.0, (0, -16))
    cam('STAZIONE', 3, (*P.wing(1262, -380), 285), P.WING_YAW + 180, (-28, -20))
    cam('GARAGE', 4, (44, 2540, -70), 0.0, (-48, -22))
    cam('CANTINE', 5, (1006, 44, -75), 90.0, (0, -14))
    cam('BALLATOIO', 6, (1116, 770, 610), 180.0, (-38, -30))
    cam('PISTA', 7, (-18, 2300, 285), 180.0, (28, -24))
    R.pick_camera((-2600, -900, 1500), (900, 1500, 0), 52.0)


def ambience():
    a = R.spawn(unreal.BFAmbience, (900, 1300, 200))
    inside = [R.volume(0, 0, B - 10, P.LX, P.LY, 640), R.volume(-240, -240, B - 10, 240, 240, 780), R.volume(1132, -240, B - 10, 2010, 1120, -40)]
    for i in range(6):
        p, q = P.wing(200 + i * 180, -390), P.wing(200 + (i + 1) * 180, 390)
        inside.append(R.volume(min(p[0], q[0]) + 60, min(p[1], q[1]) + 60, B - 10, max(p[0], q[0]) - 60, max(p[1], q[1]) - 60, U - 10))
    for (ax, ay), (bx, by) in zip(P.GALLERY_PATH, P.GALLERY_PATH[1:]):
        inside.append(R.volume(min(ax, bx) - 110, min(ay, by) - 40, B - 10, max(ax, bx) + 110, max(ay, by) + 40, B + 260))
    R.configure(a, {'interiors': inside})
    name_of(a, 'Suoni_Esterno', 'Ambiente')


def build():
    les = unreal.EditorLoadingAndSavingUtils
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.SyncToBrowser 0')
    les.new_blank_map(False)
    if R.EAL.does_asset_exist(MAP_PATH):
        R.EAL.delete_asset(MAP_PATH)
    S.everything()
    world = les.new_blank_map(False)
    R.CUBE = unreal.load_asset('/Engine/BasicShapes/Cube')
    environment()
    shell()
    tower()
    station()
    partitions()
    hang_joinery()
    floors()
    place_models()
    veranda_glass()
    ropes()
    limits()
    import rifugio_difese as D
    D.hand_over(log)
    import rifugio_interni as I
    I.everything(types.SimpleNamespace(**globals()))
    hung = 0
    for a in EAS.get_all_level_actors():                 # what goes away with its piece of wall (ABFWall::UpdateHung)
        if str(a.get_folder_path()) == 'Arredi/Muri' or 'picture_frame' in a.get_actor_label():
            a.tags = list(a.tags) + ['BFHung']
            hung += 1
    log('%d things hung on the walls' % hung)
    map_info()
    mission()
    ambience()
    R.gather_blocks()
    log('level assembled: %d actors, %d pictures to take' % (report['actors'], len(report['shots'])))
    if not les.save_map(world, MAP_PATH):
        raise RuntimeError('save_map failed for ' + MAP_PATH)
    les.save_dirty_packages(True, True)
    log('saved ' + MAP_PATH)
    report['ok'] = True


if __name__ != 'build_rifugio':
    sys.modules['build_rifugio'] = sys.modules[__name__]
    R.run(build)
