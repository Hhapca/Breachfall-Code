"""RIFUGIO CERVO BIANCO: the plan of the map, in one place.

An alpine refuge on a slope, three storeys: half buried on the north side (uphill), wholly out on the south side (downhill).
Everything that builds the map reads it from here: tools/blender/make_rifugio.py (the shapes), tools/unreal/build_rifugio.py
(the level), tools/rifugio/draw_plan.py (the drawings). Centimetres; X north (uphill), Y east, Z up; the ground floor is z = 0.

    storeys   0 = INTERRATO (z -340)   1 = PIANO TERRA (z 0)   2 = PRIMO PIANO (z 340)
    main body 18 x 26 m, a round chimney through all of it, a great hall two storeys high open on the gallery
    south-west corner: an eight-sided tower with the winding stairs
    east: the old cableway station, turned by 25 degrees: winch room, platform, terrace on its roof
    west: a cave behind the cellar, and a gallery dug in the rock that comes out on the side of the hill
"""
import math

STOREY = 340.0
SLAB = 30.0
Z = (-340.0, 0.0, 340.0)
FLOORS = ('INTERRATO', 'PIANO TERRA', 'PRIMO PIANO')
TITLE = 'RIFUGIO CERVO BIANCO'

LX, LY = 1800.0, 2600.0          # outside of the main body
OUT = 40.0                       # its outer walls
S0, S1 = 40.0, 880.0             # rooms on the south side (inside faces)
M0, M1 = 892.0, 1120.0           # the corridor
N0, N1 = 1132.0, 1760.0          # rooms on the north side
W1, C0 = 748.0, 760.0            # the partition between west and centre
C1, E0 = 1560.0, 1572.0          # the one between centre and east
Y0, Y1 = 40.0, 2560.0
CEIL = 310.0                     # clear height of the two lower storeys
EAVES = 640.0                    # top of the walls of the upper one
SLOPE = 24.0                     # of the main roof (degrees)
RIDGE_X = 900.0

CHIMNEY = (850.0, 1160.0, 130.0)  # x, y, radius
TOWER = (-10.0, -10.0)
TOWER_IN, TOWER_OUT = 210.0, 250.0   # from the middle to the faces
TOWER_TOP = 800.0


def octagon(c, apothem, turn=22.5):
    r = apothem / math.cos(math.radians(22.5))
    return [(c[0] + r * math.cos(math.radians(turn + 45 * i)), c[1] + r * math.sin(math.radians(turn + 45 * i))) for i in range(8)]


# ---- the station: a frame of its own -------------------------------------------------------------------------------
WING_YAW = 115.0                  # the way it points: a = along it, from the house to the valley; t = across, to the right
WING_O = (700.0, 2560.0)
WING_HALF = 420.0
WING_LEN = 1300.0
_wd = (math.cos(math.radians(WING_YAW)), math.sin(math.radians(WING_YAW)))
_wn = (-_wd[1], _wd[0])           # to the right of a seen from above with X up and Y right


def wing(a, t):
    """The world point of the station's frame."""
    return (WING_O[0] + _wd[0] * a + _wn[0] * t, WING_O[1] + _wd[1] * a + _wn[1] * t)


def wing_a(y, t):
    """How far along the line at t meets a y of the world."""
    return (y - WING_O[1] - _wn[1] * t) / _wd[1]


# _wn = (-sin, cos): with yaw 115 it points to -X (south): t > 0 is the south side of the station, t < 0 the north one
WING_S, WING_N = WING_HALF, -WING_HALF
WING_POLY = [wing(wing_a(LY, WING_S), WING_S), wing(WING_LEN, WING_S), wing(WING_LEN, WING_N), wing(wing_a(LY, WING_N), WING_N)]
WALL_W = 30.0                     # its walls
WING_IN = [wing(wing_a(LY, WING_S - WALL_W), WING_S - WALL_W), wing(WING_LEN - WALL_W, WING_S - WALL_W),
           wing(WING_LEN - WALL_W, WING_N + WALL_W), wing(wing_a(LY, WING_N + WALL_W), WING_N + WALL_W)]
PIT_A = 860.0                     # the platform ends here: the cabin hangs over the pit

# ---- the bay of the great hall and the balcony over it -------------------------------------------------------------
VERANDA = [(0.0, 820.0), (-170.0, 900.0), (-250.0, 1040.0), (-250.0, 1280.0), (-170.0, 1420.0), (0.0, 1500.0)]
BALCONY = [(0.0, 238.0), (-130.0, 238.0), (-130.0, 830.0), (-190.0, 880.0), (-275.0, 1030.0), (-275.0, 1290.0), (-190.0, 1440.0),
           (-130.0, 1490.0), (-130.0, 2090.0), (0.0, 2090.0)]
VOID = (40.0, 880.0, 900.0, 1560.0)   # x0, x1, y0, y1: the great hall seen from the gallery
STAIR_HOLE = (1290.0, 1760.0, 1572.0, 1940.0)
STAIR = dict(x0=1290.0, x1=1590.0, west=(1572.0, 1742.0), east=(1770.0, 1940.0), end=1760.0)

# ---- the cave and the gallery in the rock ---------------------------------------------------------------------------
CAVE = [(1132.0, 60.0), (1190.0, -90.0), (1330.0, -190.0), (1520.0, -230.0), (1720.0, -170.0), (1890.0, -40.0), (1990.0, 170.0),
        (1960.0, 420.0), (2010.0, 640.0), (1930.0, 850.0), (1800.0, 1000.0), (1640.0, 1100.0), (1480.0, 1120.0), (1132.0, 1120.0)]
GALLERY_PATH = [(1420.0, -120.0), (1440.0, -420.0), (1330.0, -700.0), (1300.0, -980.0), (1170.0, -1240.0), (1120.0, -1560.0)]
GALLERY_W, GALLERY_H = 220.0, 245.0


def rect(x0, x1, y0, y1):
    return [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]


def _west(x1=S1, y1=W1):
    """A room of the south-west corner: the tower takes a bite of it."""
    o = octagon(TOWER, TOWER_OUT)
    # the three corners of the tower inside the house, from the west wall to the south one
    bite = sorted([p for p in o if p[0] > 40 and p[1] > 40], key=lambda p: p[1])
    return [(x1, Y0), (x1, y1), (S0, y1), (S0, TOWER[1] + TOWER_OUT)] + [(p[0], p[1]) for p in reversed(bite)] + [(TOWER[0] + TOWER_OUT, Y0)]


# id, name shown, storey, outline, an area or a hostage can be here
ROOMS = [
    ('CANTINA', 'CANTINA', 0, _west(), True),
    ('LAVANDERIA', 'LAVANDERIA', 0, rect(S0, S1, C0, 1148), False),
    ('DEPOSITO', 'DEPOSITO SCI', 0, rect(S0, S1, 1160, C1), False),
    ('GARAGE', 'GARAGE', 0, rect(S0, S1, E0, Y1), False),
    ('CORR0', 'CORRIDOIO', 0, rect(M0, M1, Y0, Y1), False),
    ('GROTTA', 'GROTTA', 0, CAVE, False),
    ('CALDAIA', 'CALDAIA', 0, rect(N0, N1, 1132, C1), False),
    ('SCALE0', 'SCALE', 0, rect(N0, N1, E0, 1940), False),
    ('OFFICINA', 'OFFICINA', 0, rect(N0, N1, 1952, Y1), True),
    ('ARGANO', 'SALA ARGANO', 0, WING_IN, False),
    ('TORRE0', 'TORRETTA', 0, octagon(TOWER, TOWER_IN), False),
    ('STUBE', 'STUBE', 1, _west(), True),
    ('CAMINO', 'SALA DEL CAMINO', 1, rect(S0, M1, C0, C1), False),
    ('VERANDA', 'VERANDA', 1, VERANDA, False),
    ('BILIARDO', 'SALA BILIARDO', 1, rect(S0, S1, E0, 2188), True),
    ('BIGLIETTI', 'BIGLIETTERIA', 1, rect(S0, S1, 2200, Y1), False),
    ('CORR1O', 'CORRIDOIO', 1, rect(M0, M1, Y0, C0), False),
    ('CORR1E', 'CORRIDOIO', 1, rect(M0, M1, C1, Y1), False),
    ('CUCINA', 'CUCINA', 1, rect(N0, N1, Y0, 560), False),
    ('DISPENSA', 'DISPENSA', 1, rect(N0, N1, 572, W1), False),
    ('SPOGLIATOIO', 'SPOGLIATOIO', 1, rect(N0, N1, C0, 1120), False),
    ('INGRESSO', 'INGRESSO', 1, rect(M1, N1, 1132, C1), False),
    ('SCALE1', 'SCALE', 1, rect(N0, N1, E0, 1940), False),
    ('SOCCORSO', 'SOCCORSO ALPINO', 1, rect(N0, N1, 1952, Y1), True),
    ('STAZIONE', 'STAZIONE', 1, WING_IN, False),
    ('TORRE1', 'TORRETTA', 1, octagon(TOWER, TOWER_IN), False),
    ('BIBLIOTECA', 'BIBLIOTECA', 2, _west(), True),
    ('BALLATOIO', 'BALLATOIO', 2, rect(S1, M1, C0, C1), False),
    ('PASSERELLA', 'BALLATOIO', 2, rect(S0, S1, C0, 900), False),
    ('MUSICA', 'SALA DELLA MUSICA', 2, rect(S0, S1, E0, 2140), True),
    ('ALLOGGIO', 'ALLOGGIO', 2, rect(S0, S1, 2152, Y1), False),
    ('CORR2O', 'CORRIDOIO', 2, rect(M0, M1, Y0, C0), False),
    ('CORR2E', 'CORRIDOIO', 2, rect(M0, M1, C1, Y1), False),
    ('CAMERATA', 'CAMERATA', 2, rect(N0, N1, Y0, W1), False),
    ('BAGNI', 'BAGNI', 2, rect(N0, N1, C0, 1120), False),
    ('GUIDE', 'UFFICIO GUIDE', 2, rect(N0, N1, 1132, C1), False),
    ('SCALE2', 'SCALE', 2, rect(N0, N1, E0, 1940), False),
    ('METEO', 'SALA METEO', 2, rect(N0, N1, 1952, Y1), True),
    ('TERRAZZA', 'TERRAZZA', 2, WING_POLY, False),
    ('BALCONE', 'BALCONE', 2, BALCONY, False),
    ('TORRE2', 'TORRETTA', 2, octagon(TOWER, TOWER_IN), False),
]
ROOM = {r[0]: r for r in ROOMS}

# the rooms with the two bombs of each site
SITES = [('CANTINA', 'LAVANDERIA'), ('STUBE', 'CUCINA'), ('BILIARDO', 'SOCCORSO'), ('BIBLIOTECA', 'CAMERATA'), ('MUSICA', 'METEO')]

# where the attackers arrive: name, place, the way they look
ENTRIES = [('PIAZZALE', (3250.0, 1250.0), 180.0), ('PISTA', (-2700.0, 1300.0), 0.0), ('BOSCO', (500.0, -2900.0), 85.0), ('FUNIVIA', (250.0, 5600.0), -90.0)]

# ---- walls inside -----------------------------------------------------------------------------------------------------
# storey, axis the wall runs along, middle across, from, to, rooms on the two sides (smaller coordinate first), soft, openings.
# opening: (middle, width, kind[, bottom, top]) - kind: door (a leaf), arch (no leaf), gap (nothing, floor to ceiling),
#          sill (a window without glass)
WALLS = [
    # -- INTERRATO
    (0, 'x', 754, S0, S1, 'CANTINA', 'LAVANDERIA', True, [(350, 100, 'arch')]),
    (0, 'x', 1154, S0, 720, 'LAVANDERIA', 'DEPOSITO', True, [(600, 95, 'door')]),
    (0, 'x', 1566, S0, S1, 'DEPOSITO', 'GARAGE', True, [(330, 100, 'arch')]),
    (0, 'y', 886, Y0, W1, 'CANTINA', 'CORR0', True, [(610, 110, 'arch')]),
    (0, 'y', 886, C0, 1040, 'LAVANDERIA', 'CORR0', True, [(850, 95, 'door')]),
    (0, 'y', 886, 1280, C1, 'DEPOSITO', 'CORR0', True, [(1450, 100, 'arch')]),
    (0, 'y', 886, E0, Y1, 'GARAGE', 'CORR0', True, [(1990, 150, 'arch')]),
    (0, 'y', 1126, Y0, 1120, 'CORR0', 'GROTTA', False, [(230, 120, 'arch'), (1010, 120, 'arch')]),
    (0, 'y', 1126, 1132, C1, 'CORR0', 'CALDAIA', True, [(1460, 100, 'arch')]),
    (0, 'y', 1126, 1952, Y1, 'CORR0', 'OFFICINA', True, [(2100, 110, 'arch')]),
    (0, 'x', 1126, N0, N1, 'GROTTA', 'CALDAIA', False, [(1400, 95, 'door')]),
    (0, 'x', 1566, N0, N1, 'CALDAIA', 'SCALE0', False, []),
    (0, 'x', 1946, N0, N1, 'SCALE0', 'OFFICINA', False, []),
    # -- PIANO TERRA
    (1, 'x', 754, S0, S1, 'STUBE', 'CAMINO', True, [(600, 130, 'arch')]),
    (1, 'x', 1566, S0, S1, 'CAMINO', 'BILIARDO', True, [(300, 100, 'arch')]),
    (1, 'x', 2194, S0, S1, 'BILIARDO', 'BIGLIETTI', True, [(690, 95, 'door')]),
    (1, 'y', 886, Y0, W1, 'STUBE', 'CORR1O', True, [(420, 100, 'arch')]),
    (1, 'y', 886, E0, 2188, 'BILIARDO', 'CORR1E', True, [(1850, 110, 'arch')]),
    (1, 'y', 886, 2200, Y1, 'BIGLIETTI', 'CORR1E', True, [(2380, 95, 'door')]),
    (1, 'y', 1126, Y0, 560, 'CORR1O', 'CUCINA', True, [(430, 100, 'arch')]),
    (1, 'y', 1126, 560, 1120, 'CORR1O', 'DISPENSA', True, []),
    (1, 'y', 1126, 1952, Y1, 'CORR1E', 'SOCCORSO', True, [(2100, 100, 'arch')]),
    (1, 'x', 566, N0, N1, 'CUCINA', 'DISPENSA', True, [(1540, 95, 'door')]),
    (1, 'x', 754, N0, N1, 'DISPENSA', 'SPOGLIATOIO', True, [(1260, 95, 'door')]),
    (1, 'x', 1126, N0, N1, 'SPOGLIATOIO', 'INGRESSO', True, [(1350, 110, 'arch')]),
    (1, 'x', 1566, N0, N1, 'INGRESSO', 'SCALE1', False, []),
    (1, 'x', 1946, N0, N1, 'SCALE1', 'SOCCORSO', False, []),
    # -- PRIMO PIANO
    (2, 'x', 754, S0, S1, 'BIBLIOTECA', 'PASSERELLA', True, [(700, 100, 'arch')]),
    (2, 'x', 1566, S0, S1, 'CAMINO', 'MUSICA', True, [(420, 180, 'sill', 95, 215)]),
    (2, 'x', 2146, S0, S1, 'MUSICA', 'ALLOGGIO', True, [(690, 95, 'door')]),
    (2, 'y', 886, Y0, W1, 'BIBLIOTECA', 'CORR2O', True, [(360, 100, 'arch')]),
    (2, 'y', 886, E0, 2140, 'MUSICA', 'CORR2E', True, [(1690, 100, 'arch')]),
    (2, 'y', 886, 2152, Y1, 'ALLOGGIO', 'CORR2E', True, [(2440, 95, 'door')]),
    (2, 'y', 1126, Y0, W1, 'CORR2O', 'CAMERATA', True, [(610, 100, 'arch')]),
    (2, 'y', 1126, C0, 1120, 'BALLATOIO', 'BAGNI', True, [(940, 95, 'door')]),
    (2, 'y', 1126, 1132, C1, 'BALLATOIO', 'GUIDE', True, [(1450, 100, 'arch')]),
    (2, 'y', 1126, 1952, Y1, 'CORR2E', 'METEO', True, [(2100, 100, 'arch')]),
    (2, 'x', 754, N0, N1, 'CAMERATA', 'BAGNI', True, [(1540, 95, 'door')]),
    (2, 'x', 1126, N0, N1, 'BAGNI', 'GUIDE', True, []),
    (2, 'x', 1566, N0, N1, 'GUIDE', 'SCALE2', False, []),
    (2, 'x', 1946, N0, N1, 'SCALE2', 'METEO', False, []),
]

# ---- openings of the outer walls --------------------------------------------------------------------------------------
# side (S, N, W, E of the main body), storey, room, middle along the wall, width, bottom, top above the floor, kind
#   win: glass and boards   door: a leaf and boards   shutter: the garage   open: nothing   hole: a drone's
#   pane: glass that nobody climbs to (the great window of the hall)
OPENINGS = [
    ('S', 0, 'CANTINA', 520, 90, 165, 245, 'win'),
    ('S', 0, 'LAVANDERIA', 940, 130, 95, 215, 'win'),
    ('S', 0, 'DEPOSITO', 1400, 110, 0, 215, 'door'),
    ('S', 0, 'GARAGE', 2080, 400, 0, 265, 'shutter'),
    ('S', 0, 'GARAGE', 1690, 30, 0, 26, 'hole'),
    ('S', 1, 'STUBE', 390, 130, 90, 225, 'win'), ('S', 1, 'STUBE', 610, 130, 90, 225, 'win'),
    ('S', 1, 'CAMINO', 1160, 600, 0, 262, 'open'),
    ('S', 1, 'BILIARDO', 1720, 150, 90, 225, 'win'), ('S', 1, 'BILIARDO', 2010, 150, 90, 225, 'win'),
    ('S', 1, 'BIGLIETTI', 2380, 130, 90, 225, 'win'),
    ('S', 2, 'BIBLIOTECA', 420, 150, 80, 225, 'win'), ('S', 2, 'BIBLIOTECA', 640, 100, 0, 215, 'door'),
    ('S', 2, 'PASSERELLA', 832, 100, 0, 215, 'door'),
    ('S', 2, 'CAMINO', 1230, 560, 15, 285, 'pane'),
    ('S', 2, 'MUSICA', 1700, 110, 0, 215, 'door'), ('S', 2, 'MUSICA', 1970, 150, 80, 225, 'win'),
    ('S', 2, 'ALLOGGIO', 2350, 150, 90, 225, 'win'),
    ('N', 1, 'CUCINA', 250, 150, 105, 225, 'win'), ('N', 1, 'SPOGLIATOIO', 940, 110, 120, 225, 'win'),
    ('N', 1, 'INGRESSO', 1346, 120, 0, 220, 'door'), ('N', 1, 'INGRESSO', 1210, 30, 0, 26, 'hole'),
    ('N', 1, 'SOCCORSO', 2150, 150, 95, 225, 'win'),
    ('N', 1, 'SCALE1', 1756, 120, 265, 306, 'none'),
    ('N', 2, 'CAMERATA', 240, 130, 90, 225, 'win'), ('N', 2, 'CAMERATA', 560, 130, 90, 225, 'win'),
    ('N', 2, 'BAGNI', 940, 80, 140, 225, 'win'), ('N', 2, 'GUIDE', 1346, 170, 85, 225, 'win'),
    ('N', 2, 'SCALE2', 1756, 150, 40, 200, 'pane'),
    ('N', 2, 'METEO', 2150, 170, 85, 225, 'win'),
    ('W', 1, 'STUBE', 600, 140, 90, 225, 'win'), ('W', 1, 'CORR1O', 1006, 100, 90, 225, 'win'),
    ('W', 1, 'CUCINA', 1330, 100, 0, 215, 'door'), ('W', 1, 'CUCINA', 1560, 30, 0, 26, 'hole'),
    ('W', 2, 'BIBLIOTECA', 600, 140, 90, 225, 'win'), ('W', 2, 'CORR2O', 1006, 100, 90, 225, 'win'),
    ('W', 2, 'CAMERATA', 1450, 140, 90, 225, 'win'),
    ('E', 0, 'GARAGE', 520, 100, 0, 215, 'arch'), ('E', 0, 'CORR0', 1006, 110, 0, 215, 'arch'),
    ('E', 1, 'BIGLIETTI', 540, 140, 100, 215, 'open'), ('E', 1, 'CORR1E', 1006, 110, 0, 215, 'arch'),
    ('E', 1, 'SOCCORSO', 1490, 150, 95, 225, 'win'),
    ('E', 2, 'ALLOGGIO', 560, 150, 90, 225, 'win'), ('E', 2, 'CORR2E', 1006, 110, 0, 215, 'door'),
    ('E', 2, 'METEO', 1490, 150, 90, 225, 'win'),
]
OPENINGS = [o for o in OPENINGS if o[7] != 'none']

# the station, in its own frame: wall (S, N, X = the end towards the valley), storey, middle, width, bottom, top, kind
WING_OPENINGS = [
    ('S', 0, 620, 130, 95, 215, 'win'), ('X', 0, -210, 120, 0, 215, 'door'),
    ('S', 1, 420, 150, 90, 225, 'win'), ('S', 1, 680, 150, 90, 225, 'win'),
    ('N', 1, 1000, 150, 90, 225, 'win'),
    ('X', 1, 60, 560, 0, 290, 'open'),
    ('N', 1, 60, 110, 0, 215, 'door'),
]
# the tower: which of its eight sides (the way it looks, degrees), storey, middle along the side, width, bottom, top, kind
TOWER_OPENINGS = [
    (45, 0, 0, 100, 0, 215, 'arch'), (45, 1, 0, 100, 0, 215, 'arch'), (45, 2, 0, 100, 0, 215, 'arch'),
    (315, 0, 0, 110, 0, 215, 'door'), (90, 2, 40, 90, 0, 215, 'door'),
    (180, 1, 0, 50, 90, 215, 'slit'), (225, 1, 0, 50, 60, 185, 'slit'), (135, 1, 0, 50, 90, 215, 'slit'), (270, 1, 0, 50, 90, 215, 'slit'),
    (180, 2, 0, 70, 90, 225, 'slit'), (225, 2, 0, 70, 90, 225, 'slit'), (270, 2, 0, 70, 90, 225, 'slit'), (135, 2, 0, 70, 90, 225, 'slit'),
]
# the winding stairs: a turn for each storey; flat in front of the door, up from there anticlockwise (seen from above, X up, Y right,
# the angles grow from +X towards +Y)
SPIRAL = dict(flat0=15.0, flat1=75.0, inner=62.0, outer=210.0, top_floor=140.0)
# stairs of the station: inside, from the winch room up to the platform; outside, from the square up to the terrace (frame of the station)
WINCH_STAIR = dict(top=250.0, bottom=810.0, t0=-388.0, t1=-284.0, hole=(250.0, 735.0))
TERRACE_STAIR = dict(top=-60.0, bottom=560.0, t0=-548.0, t1=-428.0)
# gaps in the railing of the balcony, for the ropes: along y at x = -130
BALCONY_GAPS = [(430.0, 580.0), (1830.0, 1980.0)]

# hatches (True) and stretches of floor on joists (False) between two storeys: storey of the floor, rectangle, rooms above and below
FLAT = [
    (1, (420, 530, 560, 670), 'STUBE', 'CANTINA', True), (1, (600, 710, 1640, 1750), 'BILIARDO', 'GARAGE', True),
    (1, (1560, 1670, 2400, 2510), 'SOCCORSO', 'OFFICINA', True), (1, (1540, 1650, 605, 715), 'DISPENSA', 'GROTTA', True),
    (1, (300, 500, 820, 1020), 'CAMINO', 'LAVANDERIA', False), (1, (560, 760, 300, 500), 'STUBE', 'CANTINA', False),
    (2, (620, 730, 130, 240), 'BIBLIOTECA', 'STUBE', True), (2, (1590, 1700, 400, 510), 'CAMERATA', 'CUCINA', True),
    (2, (130, 240, 1990, 2100), 'MUSICA', 'BILIARDO', True), (2, (1190, 1300, 2400, 2510), 'METEO', 'SOCCORSO', True),
    (2, (240, 440, 480, 680), 'BIBLIOTECA', 'STUBE', False), (2, (1240, 1440, 120, 320), 'CAMERATA', 'CUCINA', False),
    (2, (480, 680, 1760, 1960), 'MUSICA', 'BILIARDO', False), (2, (1460, 1660, 2050, 2250), 'METEO', 'SOCCORSO', False),
]

# the bombs: room, place, yaw
BOMBS = [('CANTINA', (250, 640), 90), ('LAVANDERIA', (190, 1080), -30), ('STUBE', (760, 640), 180), ('CUCINA', (1240, 120), 45),
         ('BILIARDO', (130, 1660), 45), ('SOCCORSO', (1690, 2060), 200), ('BIBLIOTECA', (780, 640), 200), ('CAMERATA', (1200, 120), 45),
         ('MUSICA', (780, 2060), 200), ('METEO', (1690, 2480), 225)]

# where the defenders start, three in each room of a site or of an objective
DEFENDERS = {
    'CANTINA': ((600, 400, 90), (330, 420, 0), (480, 580, 0)), 'LAVANDERIA': ((560, 860, 0), (420, 1000, 180), (720, 950, 0)),
    'OFFICINA': ((1450, 2250, 180), (1300, 2080, 90), (1570, 2140, 180)), 'STUBE': ((560, 380, 0), (600, 600, 90), (760, 400, 0)),
    'CUCINA': ((1450, 160, 180), (1270, 330, 0), (1620, 190, 180)), 'BILIARDO': ((760, 1700, 180), (640, 2080, -90), (740, 1960, 0)),
    'SOCCORSO': ((1330, 2060, 0), (1450, 2340, 180), (1480, 2180, 180)), 'BIBLIOTECA': ((760, 430, 0), (330, 640, 90), (480, 250, 0)),
    'CAMERATA': ((1450, 420, 180), (1240, 420, 0), (1620, 400, 180)), 'MUSICA': ((640, 1690, 90), (330, 1900, 0), (700, 1840, 0)),
    'METEO': ((1330, 2250, 0), (1500, 2100, 90), (1560, 2400, 180)),
}


# ---- the ground --------------------------------------------------------------------------------------------------------
# where the hill is as high as the ground floor; beyond its edge it goes down to the level of the cellar
HILL = [(1080.0, -60.0), (1040.0, -700.0), (1000.0, -1180.0), (1180.0, -1420.0), (1500.0, -1560.0), (2300.0, -1900.0), (9000.0, -2600.0),
        (9000.0, 5600.0), (2700.0, 4700.0), (1750.0, 4150.0), (1050.0, 3700.0), (800.0, 3420.0), (850.0, 3200.0), (1000.0, 2900.0), (1144.0, 2600.0),
        (1150.0, 1300.0)]


def _dist(p, poly):
    """How far a point is outside a closed outline (0 inside)."""
    inside, best = False, 1e18
    x, y = p
    for i in range(len(poly)):
        (ax, ay), (bx, by) = poly[i], poly[i - 1]
        if (ay > y) != (by > y) and x < (bx - ax) * (y - ay) / (by - ay) + ax:
            inside = not inside
        dx, dy = bx - ax, by - ay
        k = max(0.0, min(1.0, ((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy)))
        best = min(best, (x - ax - k * dx) ** 2 + (y - ay - k * dy) ** 2)
    return 0.0 if inside else math.sqrt(best)


def _soft(t):
    t = max(0.0, min(1.0, t))
    return t * t * (3 - 2 * t)


def ground(x, y):
    """The height of the snow, without the bumps."""
    d = _dist((x, y), HILL)
    # steep like a cliff over the mouth of the gallery, a walkable slope elsewhere
    near = math.hypot(x - 1120.0, y + 1440.0)
    width = 170.0 + 730.0 * _soft((near - 250.0) / 600.0)
    h = -340.0 * _soft(d / width)
    # down the ski run on the south side, up the mountain on the north one
    h -= 0.20 * max(0.0, -1500.0 - x) + 0.00004 * max(0.0, -2600.0 - x) ** 2
    h += 0.10 * max(0.0, x - 3300.0) + 0.00009 * max(0.0, x - 3500.0) ** 2
    h += 0.00006 * max(0.0, -3000.0 - y) ** 2 + 0.00006 * max(0.0, y - 5900.0) ** 2
    for (cx, cy), radius, wide, level in LEVELLED:
        k = 1.0 - _soft((math.hypot(x - cx, y - cy) - radius) / wide)
        h += (level - h) * k
    return h


# places dug flat: middle, radius, width of the slope around, height (the yard in front of the winch room)
LEVELLED = [(wing(1430.0, -210.0), 190.0, 260.0, -340.0)]


# ---- the snow ----------------------------------------------------------------------------------------------------------
# where people walk the snow is trodden: polylines and half widths
PATHS = [
    ([(3300, 1250), (2500, 1280), (1830, 1330)], 130), ([(2400, 1290), (2150, 2300), (1500, 2900), (1010, 3260)], 90),
    ([(2300, 1200), (2050, 200), (1500, -250), (1330, -90)], 80),
    ([(-2800, 1300), (-1500, 1500), (-500, 1900), (-60, 2050)], 170), ([(-600, 1850), (-420, 1400), (-60, 1400)], 90),
    ([(500, -2900), (900, -2100), (1090, -1560)], 100), ([(700, -2400), (400, -1100), (260, -330)], 90),
    ([(260, -330), (-250, -300), (-420, 300), (-420, 1400)], 80),
    ([(250, 5700), (150, 4600), (330, 3950)], 100), ([(100, 4300), (-420, 3000), (-500, 1900)], 90),
]
HOUSE = [(0.0, 0.0), (0.0, LY), (LX, LY), (LX, 0.0)]


def _hash(ix, iy, seed):
    n = (ix * 374761393 + iy * 668265263 + seed * 974711) & 0xffffffff
    n = ((n ^ (n >> 13)) * 1274126177) & 0xffffffff
    return ((n ^ (n >> 16)) & 0xffff) / 65535.0


def bumps(x, y, size, seed=1):
    """Soft noise, -1 to 1, with lumps as large as `size`."""
    fx, fy = x / size, y / size
    ix, iy = math.floor(fx), math.floor(fy)
    u, v = _soft(fx - ix), _soft(fy - iy)
    a = _hash(ix, iy, seed) * (1 - u) + _hash(ix + 1, iy, seed) * u
    b = _hash(ix, iy + 1, seed) * (1 - u) + _hash(ix + 1, iy + 1, seed) * u
    return 2.0 * (a * (1 - v) + b * v) - 1.0


def _line_dist(p, line):
    best = 1e18
    for (ax, ay), (bx, by) in zip(line, line[1:]):
        dx, dy = bx - ax, by - ay
        k = max(0.0, min(1.0, ((p[0] - ax) * dx + (p[1] - ay) * dy) / (dx * dx + dy * dy)))
        best = min(best, (p[0] - ax - k * dx) ** 2 + (p[1] - ay - k * dy) ** 2)
    return math.sqrt(best)


def trodden(x, y):
    """1 on the paths, 0 in the fresh snow."""
    best = 0.0
    for line, half in PATHS:
        best = max(best, 1.0 - _soft((_line_dist((x, y), line) - half * 0.7) / 70.0))
    return best


DUG = [(-50.0, 1690.0), (1850.0, 1210.0), (1560.0, -50.0)]


def snow(x, y):
    """The height of the snow one walks on."""
    h = ground(x, y)
    free = min(1.0, min(_dist((x, y), HOUSE), _dist((x, y), WING_POLY)) / 260.0)
    walked = trodden(x, y)
    h += (14.0 * bumps(x, y, 420.0, 3) + 7.0 * bumps(x, y, 160.0, 5)) * free * (1.0 - 0.7 * walked)
    h += (8.0 + 2.2 * bumps(x, y, 60.0, 7)) * (1.0 - walked) * min(1.0, 0.25 + free)
    h += 1.6 * bumps(x, y, 45.0, 9) * walked
    for ox, oy in DUG:                        # shovelled away: the drones go through there
        k = 1.0 - _soft((math.hypot(x - ox, y - oy) - 60.0) / 90.0)
        h += (ground(x, y) - 1.0 - h) * k
    return h
