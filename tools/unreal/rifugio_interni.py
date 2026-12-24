"""Furniture, lamps, snow, rocks and trees of the refuge, and the views for the pictures (called by build_rifugio.py).

Models look towards +Y when not turned: 90 = towards -X (south), -90 = towards +X (north), 180 = towards -Y (west).
"""
import json
import math
import os
import random

import unreal

import build_test_range as R
import plan as P
import rifugio_risorse as S

M = S.M
B, G, U = P.Z
L = None           # build_rifugio.py, given to everything()
OWN = {}
SOLID = []         # what a scattered thing must keep away from


def model(name):
    if name in R.PROP:
        return name
    if name not in OWN:
        i = S.INFO[name]
        OWN[name] = R.PROP['_' + name] = {'meshes': [S.MESH[name]], 'lo': i['min'], 'hi': i['max'], 'min_z': i['min'][2], 'scale': 1.0, 'own': i}
    return '_' + name


def put(what, yaw, z, folder='Arredi', scale=None, touch=True, **where):
    """A model on the floor `z` (or z_center), centred on x / y or with a side against x_min, x_max, y_min, y_max."""
    key = model(what) if what in S.INFO or what in R.PROP else None
    if not key:
        return None
    prop = R.PROP[key]
    old = prop['scale']
    if scale:
        prop = dict(prop, scale=old * scale)
    if 'z_center' not in where:
        where['z_bottom'] = z
    x, y, lz = R.anchor(prop, yaw, **where)
    out = []
    for i, mesh in enumerate(prop['meshes']):
        a = R.spawn(unreal.StaticMeshActor, (x, y, lz), yaw)
        a.static_mesh_component.set_static_mesh(mesh)
        s = prop['scale']
        a.set_actor_scale3d(unreal.Vector(s, s, s))
        if prop.get('own', {}).get('collide') == 'none' or not touch:
            a.static_mesh_component.set_collision_profile_name('NoCollision')
        R.label(a, what if i == 0 else '%s_%d' % (what, i), folder)
        out.append(a)
    return out


def high(what):
    p = R.PROP.get(model(what) if what in S.INFO or what in R.PROP else what)
    return (p['hi'][2] - p['lo'][2]) * p['scale'] if p else 0.0


def rug(what, x, y, z, yaw=0.0, k=1.0):
    put(what, yaw, z + 0.02, x=x, y=y, scale=k, touch=False)


# ---------------------------------------------------------------------------------------------- lamps
BULBS = {}
LAMPS = {  # our models: name, how far the light is under the ceiling. All of them glow in the slot `luce`
    'linea': ('Lampada_Lineare', 62.0), 'disco': ('Lampada_Disco', 12.0), 'officina': ('Lampada_Officina', 28.0),
}
DESK = 74.8        # the top of our desk: its box goes up to the screen that stands on it


def lamp(name, kind, x, y, top, lumens, kelvin=4000.0, radius=620.0, yaw=0.0):
    """A lamp under the ceiling `top`. The rods of the long ones (52 and 44 from the middle) pass between the beams."""
    what, bulb = LAMPS[kind]
    if what not in S.INFO:
        return
    prop = R.PROP[model(what)]
    mesh = prop['meshes'][0]
    slot = R.find_slot(mesh, ('luce',))
    s = prop['scale']
    a = R.spawn(unreal.BFLamp, (x, y, top - prop['hi'][2] * s), yaw)
    R.configure(a, {'fixture_mesh': mesh, 'fixture_scale': s, 'lumens': lumens * 1.8, 'color_temperature': kelvin, 'radius': radius, 'bulb_offset': unreal.Vector(0.0, 0.0, prop['hi'][2] * s - bulb),
                    'glow_material': M['bagliore'], 'glow_slot': slot, 'glow_luminance': 5000.0})
    R.label(a, 'Luce_' + name, 'Luci')
    BULBS[name] = a
    R.report['lamps'].append({'name': name, 'glow_slot': slot})


def glow(name, x, y, z, lumens, kelvin=3900.0, radius=600.0):
    """Only the light: what shines is a model beside it."""
    a = R.spawn(unreal.BFLamp, (x, y, z))
    R.configure(a, {'lumens': lumens * 1.8, 'color_temperature': kelvin, 'radius': radius, 'bulb_offset': unreal.Vector(0.0, 0.0, 0.0)})
    R.label(a, 'Luce_' + name, 'Luci')
    BULBS[name] = a


def hang(what, yaw, top, folder='Luci', **where):
    """Something that hangs from the ceiling: its highest point is `top`."""
    return put(what, yaw, 0, folder, touch=False, z_center=top - high(what) / 2.0, **where)


def table_lamp(x, y, z):
    put('Lampada_Tavolo', 0, z, 'Luci', touch=False, x=x, y=y)


def switches():
    """On the casing of the way into each room (walls can fall, the casing stays): lamps, side of the corridor, edge of the way, storey."""
    for names, west, y, z in (
            (('Stube_A', 'Stube_B'), 1, 473.5, G), (('Biliardo_380', 'Biliardo_500'), 1, 1908.5, G), (('Cucina',), 0, 483.5, G), (('Soccorso',), 0, 2153.5, G), (('Biglietteria',), 1, 2329.0, G),
            (('Biblioteca_A', 'Biblioteca_B'), 1, 413.5, U), (('Musica_A', 'Musica_B'), 1, 1743.5, U), (('Camerata',), 0, 556.5, U), (('Bagni',), 0, 889.0, U), (('Guide',), 0, 1396.5, U),
            (('Meteo',), 0, 2153.5, U), (('Alloggio',), 1, 2389.0, U), (('Cantina_A', 'Cantina_B'), 1, 551.5, B), (('Garage_A', 'Garage_B'), 1, 1911.5, B), (('Officina',), 0, 2158.5, B),
            (('Caldaia',), 0, 1406.5, B), (('Deposito',), 1, 1396.5, B), (('Lavanderia',), 1, 799.0, B)):
        lamps = [BULBS[n] for n in names if n in BULBS]
        if lamps:
            R.light_switch('Interruttore_' + names[0], (877.6 if west else 1134.4, y, z + 118), 180.0 if west else 0.0, lamps, M['bianco'])


def lights():
    """Neutral light: 3900-4300 where one lives, 4500-5000 where one works. Warm only the fire and the cave."""
    c0, c1, c2 = B + 310, G + 310, U + 300
    w = P.WING_YAW
    lamp('Cantina_A', 'linea', 330, 420, c0, 1000, 3900)
    lamp('Cantina_B', 'linea', 700, 560, c0, 1000, 3900)
    lamp('Lavanderia', 'officina', 440, 1080, c0, 1500, 4700)            # not under the stretch of floor that can fall
    lamp('Deposito', 'officina', 420, 1360, c0, 1400, 4600, yaw=90)
    lamp('Garage_A', 'officina', 300, 1800, c0, 1900, 5000)
    lamp('Garage_B', 'officina', 600, 2350, c0, 1900, 5000)
    lamp('Corr0_A', 'officina', 1006, 553, c0, 1100, 4500, yaw=90)
    lamp('Corr0_B', 'officina', 1006, 1767, c0, 1200, 4500, yaw=90)
    lamp('Caldaia', 'officina', 1420, 1300, c0, 1400, 4600)
    lamp('Scale0', 'disco', 1210, 1750, c0, 800, 4200, 550)
    lamp('Officina', 'officina', 1420, 2250, c0, 2000, 5000)
    x, y = P.wing(790, 60)
    lamp('Argano', 'officina', x, y, B + 306, 2000, 4800, 900, yaw=w)
    lamp('Stube_A', 'linea', 340, 340, c1, 1100, 3900)
    lamp('Stube_B', 'linea', 665, 480, c1, 1100, 3900)
    lamp('Sala_Ballatoio', 'disco', 1000, 1420, c1, 900, 4000)
    lamp('Sala_Passerella', 'disco', 420, 826, c1, 900, 4000)
    lamp('Biglietteria', 'linea', 436, 2380, c1, 1300, 4300)
    lamp('Corr1_O', 'disco', 1006, 400, c1, 900, 4000)
    lamp('Corr1_E', 'disco', 1006, 2014, c1, 1000, 4000)
    lamp('Cucina', 'officina', 1420, 350, c1, 1900, 4800)
    lamp('Dispensa', 'disco', 1401, 660, c1, 800, 4500, 500)
    lamp('Spogliatoio', 'linea', 1401, 940, c1, 1300, 4300, yaw=90)
    lamp('Ingresso', 'linea', 1420, 1346, c1, 1200, 4000)
    lamp('Soccorso', 'officina', 1420, 2290, c1, 1600, 4700)
    for i, a in enumerate((420, 740)):
        x, y = P.wing(a, 40)
        lamp('Stazione_%d' % i, 'officina', x, y, G + 306, 1900, 4700, 900, yaw=w)
    lamp('Biblioteca_A', 'linea', 340, 360, c2, 1100, 3900)
    lamp('Biblioteca_B', 'linea', 760, 440, c2, 1100, 3900, yaw=90)      # along the aisle, clear of the shelves
    lamp('Musica_A', 'linea', 330, 1860, c2, 1200, 3900)
    lamp('Musica_B', 'linea', 735, 1860, c2, 900, 3900)
    lamp('Alloggio', 'disco', 413, 2340, c2, 900, 3800)
    lamp('Corr2_O', 'disco', 1006, 400, c2, 900, 4000)
    lamp('Corr2_E', 'disco', 1006, 2014, c2, 1000, 4000)
    lamp('Camerata', 'linea', 1450, 394, c2, 1100, 3900)
    lamp('Bagni', 'officina', 1420, 940, c2, 1500, 4600)
    lamp('Guide', 'linea', 1420, 1346, c2, 1300, 4200)
    lamp('Scale2', 'disco', 1221, 1750, c2, 900, 4100)
    lamp('Meteo', 'linea', 1420, 2250, c2, 1500, 4500)
    # fire, billiards, stove, tower, porch, the gallery in the rock
    glow('Camino', 688, 1160, 70, 2600, 2600, 900)
    glow('Stufa', 770, 200, 66, 260, 2500, 260)
    top = G + 310
    hang('Lampada_Biliardo', 0, top, x=440, y=1830)
    for x in (380, 500):
        glow('Biliardo_%d' % x, x, 1830, top - 88, 750, 4100, 520)
    glow('Torre_0', -10, 150, B + 215, 450, 3900, 420)
    glow('Torre_1', -120, -60, G + 215, 450, 3900, 420)
    glow('Portico', 1852, 1346, 236, 900, 3900, 650)                     # between the two lamps on the wall, over the door
    # the cave: lamps of a building site, on what is already there and on a stand
    glow('Grotta_A', 1226, 600, B + 132, 1700, 3000, 850)
    glow('Grotta_B', 1500, 938, B + 112, 1700, 3000, 850)
    glow('Grotta_C', 1676, -52, B + 164, 1700, 3000, 850)
    glow('Grotta_Cielo', 1880, 330, B + 235, 2600, 5400, 700)       # what comes down the hole in the vault
    glow('Grotta_D', 1812, 780, B + 122, 1700, 3000, 850)
    for x, y, z, yaw in ((1192, 604, B + 87, -78), (1498, 962, B + 45, 172), (1838, 794, B + 45, 82)):
        put('Faro_Terra', yaw, z, 'Luci', touch=False, x=x, y=y)
    put('Faro_Cantiere', 24, B, 'Luci', x=1690, y=-95)
    lamp('Ballatoio', 'linea', 1010, 860, U + 291, 1000, 4000)           # under the ties of the trusses
    lamp('Ballatoio_E', 'linea', 1010, 1460, U + 291, 900, 4000)
    lamp('Scale1', 'disco', 1210, 1900, c1, 900, 4100)
    for i, (x, y) in enumerate(((1444, -330), (1312, -820), (1160, -1290))):
        glow('Galleria_%d' % i, x, y, B + 182, 800, 3000, 560)
        hang('Faro_Cavo', 40 * i, B + 258, x=x, y=y)


# ---------------------------------------------------------------------------------------------- rooms
def extinguisher(yaw, z, **where):
    """Before its board with the sign, against a wall."""
    put('Postazione_Estintore', yaw, z, touch=False, **where)
    aside = {k: v + {'x_min': 3.0, 'y_min': 3.0, 'x_max': -3.0, 'y_max': -3.0}.get(k, 0.0) for k, v in where.items()}
    put('korean_fire_extinguisher_01', yaw, z, **aside)


def cellar():
    z = B
    for x in (352, 552, 752):
        put('Botte', 0, z, x=x, y_min=43)
    for x, y in ((92, 330), (92, 412), (92, 494)):
        put('Fusto', 20 * x % 90, z, x=x, y=y)
    put('Fusto', 30, z + 87, x=94, y=372)
    for x, y in ((470, 330), (690, 420), (764, 392)):
        put('Fusto', y % 70, z, x=x, y=y)
    put('Vassoio', 15, z + high('Fusto'), x=690, y=420, touch=False)
    put('Tavolo_Rustico', 90, z, x=766, y_max=745)
    put('wine_bottles_01', 80, z + high('Tavolo_Rustico'), x=766, y=700, touch=False)
    table_lamp(770, 626, z + high('Tavolo_Rustico'))
    put('Cassa_Dati', 90, z, x=160, y=600)
    put('Scaffale_Pieno_B', 180, z, x=640, y_max=746)
    # laundry
    for i in range(3):
        put('Lavatrice', 180, z, x=340 + i * 64, y_max=1146)
    put('Scaffale_Pieno_C', 0, z, x=600, y_min=762)
    put('Scaffale_Pieno_A', 0, z, x=700, y_min=762)
    put('Tavolo_Rustico', 90, z, x_min=44, y=900)
    put('utility_box_01', 90, z, x_max=878, y=990)
    put('Sgabello', 0, z, x=190, y=900)
    # ski store
    put('Rastrelliera_Sci', 180, z, x=560, y_max=1558)
    put('Rastrelliera_Sci', 0, z, x=300, y_min=1162)
    put('Slitta', 20, z, x=640, y=1340)
    put('Slitta', -78, z, x=150, y=1500)
    put('Cassa_Dati', 90, z, x=780, y=1350)
    put('Cassa_Dati', 96, z + high('Cassa_Dati'), x=780, y=1352)
    put('Sci_Parete', 180, z, x=800, y_max=1558, touch=False)
    put('Scarponi_Sci', 0, z, x=482, y=1182, touch=False)
    # garage
    put('Gatto_delle_Nevi', 90, z, x=420, y=2150)
    for x, y in ((790, 2490), (830, 2440)):
        put('old_tyre', 0, z, x=x, y=y)
    put('metal_tool_chest', 180, z, x=660, y_max=2556)
    put('metal_jerrycan', 30, z, x=740, y=2530)
    put('metal_jerrycan', -20, z, x=716, y=2490)
    put('Compressore', 90, z, x=190, y=2470)
    put('Scaffale_Pieno_B', 0, z, x=770, y_min=1574)
    put('Scaffale_Pieno_C', 0, z, x=480, y_min=1574)
    put('portable_generator', 90, z, x=800, y=1760)
    extinguisher(90, z, x_max=879.5, y=2120)
    # corridor
    put('Cassa_Dati', 90, z, x_min=896, y_min=50)
    put('Valigetta', -84, z + high('Cassa_Dati'), x=926, y=106)
    put('utility_box_01', 90, z, x_max=1118, y=1240)
    extinguisher(-90, z, x_min=892.5, y=1100)
    put('Valigie_Rigide', -90, z, x_min=895, y=1190)
    put('Cassa_Dati', 90, z, x_min=896, y=1326)
    put('Carta_Valle', -90, 0, x_min=893, y=1760, z_center=z + 165)
    for i in range(8):                                                   # the cables of the house run along the ceiling
        hang('Canalina', 90, z + 310, 'Arredi/Muri', x=930, y=195 + 300 * i)
    # boiler
    put('Caldaia', 180, z, x=1600, y=1452)
    put('Catasta', 90, z, x_max=1757, y=1250)
    put('modular_industrial_pipes_01', 0, z + 60, x=1240, y_min=1134, touch=False)
    extinguisher(-90, z, x_min=1132.5, y=1330)
    # workshop
    put('Banco_Lavoro', 90, z, x_max=1757, y=2110)
    put('drill_press_01', 90, z + high('Banco_Lavoro'), x_max=1745, y=2040)
    table_lamp(1738, 2192, z + high('Banco_Lavoro'))
    put('metal_tool_chest', 90, z, x_max=1756, y=2262)
    put('Scaffale_Pieno_A', 180, z, x=1230, y_max=2557)
    put('Scaffale_Pieno_B', 180, z, x=1335, y_max=2557)
    put('Tavolo_Rustico', 0, z, x=1430, y=2400)
    put('Radio_Base', 180, z + high('Tavolo_Rustico'), x=1392, y=2404, touch=False)
    put('portable_generator', 0, z, x=1190, y=2360)
    put('old_tyre', 90, z, x=1160, y=2470)
    put('metal_jerrycan', 0, z, x=1690, y=2330)
    put('Cassa_Dati', -8, z, x=1500, y=1994)
    for y in (2104, 2406):
        hang('Canalina', 90, z + 310, 'Arredi/Muri', x=1162, y=y)
    # cave
    for x, y in ((1190, 420), (1192, 500), (1194, 606), (1190, 700)):
        put('Fusto', (x * y) % 90, z, x=x, y=y)
    put('Fusto', 10, z + 87, x=1190, y=462)
    put('Carrello', 12, z, x=1560, y=70)
    put('Cassa_Dati', 120, z, x=1720, y=700)
    put('Cassa_Dati', 95, z, x=1480, y=960)
    put('Cassa_Dati', 60, z, x=1830, y=800)
    # winch
    w = P.WING_YAW
    x, y = P.wing(560, 40)
    put('Argano', w, z, x=x, y=y)
    x, y = P.wing(340, 352)
    put('Quadro_Argano', w + 180, z, x=x, y=y)
    for a, t, yaw in ((980, 250, 100), (1090, -40, 130), (1206, 324, 90)):
        x, y = P.wing(a, t)
        put('Cassa_Dati', w + yaw, z, x=x, y=y)
    x, y = P.wing(1000, 255)
    put('Cassa_Dati', w + 150, z + high('Cassa_Dati'), x=x, y=y)
    x, y = P.wing(1180, -340)
    put('utility_box_01', w, z, x=x, y=y)
    x, y = P.wing(800, 340)
    put('Scaffale_Pieno_C', w + 180, z, x=x, y=y)
    x, y = P.wing(460, 386)
    put('Postazione_Estintore', w + 180, z, touch=False, x=x, y=y)
    x, y = P.wing(460, 364)
    put('korean_fire_extinguisher_01', w + 180, z, x=x, y=y)


def ground_floor():
    z = G
    # stube
    put('Stufa_Maiolica', 90, z, x_max=876, y=160)
    put('Scaffale_Bar', 180, z, x=216, y_max=746)
    put('Bancone', 180, z, x=216, y=568)
    put('Cose_Caffe', 0, z + 107.5, x=87, y=570)                        # looks at who stands behind the counter
    for x in (110, 200, 290):
        put('Sgabello', x % 80, z, x=x, y=486)
    put('Tavolo_Panche', 90, z, x=360, y=330)
    put('Tavolo_Panche', 0, z, x=620, y=122)
    put('Vassoio', 8, z + 78, x=662, y=120, touch=False)
    put('Cervo', 90, 0, x_max=878, y=560, z_center=z + 205, scale=0.8)
    put('Quadro_Medio', 90, 0, x_max=879, y=645, z_center=z + 172)
    # the great hall
    rug('Tappeto_Rosso', 545, 1165, z, 2)
    put('Divano_Cuoio', -90, z, x=400, y=1165)
    put('Tavolino_Tronco', 90, z, x=548, y=1165)
    put('chess_set', 20, z + high('Tavolino_Tronco'), x=548, y=1136, touch=False, scale=0.8)
    put('Poltrona_Cuoio', 215, z, x=590, y=1340)
    put('Poltrona_Cuoio', -35, z, x=560, y=990)
    put('Cervo', 90, 0, x_max=693, y=1160, z_center=z + 236)
    put('Colonna_Orologio', 180, z, x=640, y_max=1557)
    put('Madia', 180, z, x=480, y_max=1557)
    table_lamp(446, 1530, z + high('Madia'))
    put('Cose_Tavolino', 184, z + high('Madia'), x=502, y=1528, touch=False, scale=0.62)
    put('Quadro_Alto', 180, 0, x=790, y_max=1559, z_center=z + 170)
    put('Quadro_Medio', 0, 0, x=288, y_min=761, z_center=z + 170)
    put('Carta_Valle', 0, 0, x=440, y_min=761, z_center=z + 170)
    put('potted_plant_02', 0, z, x=95, y=1500)
    put('Fioriera', 90, z, x_max=1117, y=862)
    put('Tavolo_Rustico', 90, z, x=-128, y=1160)
    for x, y, yaw in ((-128, 1050, 0), (-128, 1270, 180), (-66, 1122, 86), (-66, 1202, 94), (-190, 1120, -86), (-190, 1200, -94)):
        put('Sedia_Tirolese', yaw, z, x=x, y=y)
    # billiards
    rug('Tappeto_Blu', 440, 1830, z, 91, 1.2)
    put('Biliardo', 0, z, x=440, y=1830)
    put('dartboard', 180, 0, x=500, y_max=2187, z_center=z + 173)
    put('Madia', 180, z, x=350, y_max=2186)
    put('Vassoio', 172, z + high('Madia'), x=326, y=2158, touch=False)
    table_lamp(388, 2164, z + high('Madia'))
    put('Divano_Cuoio', -90, z, x_min=43, y=1862)
    put('Sgabello', 0, z, x=780, y=2130)
    put('Sgabello', 40, z, x=836, y=2080)
    put('Comodino', 90, z, x_max=876, y=2140)
    put('Quadro_Medio', 90, 0, x_max=879, y=1700, z_center=z + 170)
    # tickets
    put('Scrivania', 180, z, x=540, y_max=2556)
    put('Cose_Biglietteria', 180, z + DESK, x=477, y=2516, touch=False)
    put('Sedia_Tirolese', 0, z, x=540, y=2420)
    put('Libreria', 0, z, x=440, y_min=2202)
    put('Scaffale_Pieno_A', 180, z, x=250, y_max=2557)
    put('Zaino_Rigido', 90, z, x=130, y=2420)
    put('Schermo_Piste', 0, 0, x=276, y_min=2201, z_center=z + 170, touch=False)
    # corridors
    put('Comodino', -90, z, x_min=894, y=250)
    table_lamp(916, 250, z + high('Comodino'))
    put('Quadro_Alto', 90, 0, x_max=1119, y=240, z_center=z + 170)
    put('Quadro_Medio', -90, 0, x_min=893, y=640, z_center=z + 170)
    extinguisher(90, z, x_max=1119.5, y=1990)
    put('Panca', -90, z, x_min=894, y=2110)
    put('Quadro_Alto', -90, 0, x_min=893, y=2110, z_center=z + 175)
    put('Distributore_Acqua', -90, z, x_min=894, y=2236)
    # kitchen, pantry
    put('Cucina_Fuochi', 90, z, x_max=1757, y=400)
    put('Cucina_Cappa', 90, 0, x_max=1758, y=400, z_center=z + 224)
    put('Cucina_Banco', 90, z, x_max=1757, y=152)
    put('Cucina_Mensola', 90, 0, x_max=1758, y=108, z_center=z + 176, scale=0.8)
    put('Frigorifero', 90, z, x_max=1757, y=508)
    put('Tavolo_Rustico', 90, z, x=1500, y=330)
    put('Tavola_Apparecchiata', 90, z + high('Tavolo_Rustico'), x=1500, y=330, touch=False, scale=0.94)
    put('Credenza', -90, z, x_min=1134, y=262)
    put('Cestini', 0, z, x=1442, y_min=43)
    extinguisher(-90, z, x_min=1132.5, y=528)
    put('Scaffale_Pieno_C', 180, z, x=1400, y_max=556)
    put('Scaffale_Pieno_A', -90, z, x_min=1134, y=660)
    put('Scaffale_Pieno_B', 90, z, x_max=1757, y=660)
    put('Cassa_Dati', 0, z, x=1420, y_min=576)
    put('Fusto', 0, z, x=1390, y=710, scale=0.8)
    # changing room, entrance
    put('Armadietti', 0, z, x=1440, y_min=762)
    put('Armadietti', 0, z, x=1630, y_min=762)
    put('Armadietti', 180, z, x=1540, y_max=1118)
    put('Rastrelliera_Sci', -90, z, x_min=1134, y=990)
    put('Panca', 180, z, x=1620, y_max=1557)
    put('Carta_Valle', 180, 0, x=1440, y_max=1559, z_center=z + 165)
    put('Zaino_Rigido', 200, z, x=1300, y=1490)
    put('Cestini', 0, z, x=1232, y_min=1134)
    rug('Passatoia', 1440, 1346, z, 90)
    put('Zerbino', 90, z, x=1700, y=1346)
    # mountain rescue
    put('Toboga_Soccorso', 0, z, x=1225, y=2290)
    put('Banco_Lavoro', 180, z, x=1370, y_max=2556)
    desk = z + high('Banco_Lavoro')
    table_lamp(1282, 2540, desk)
    put('Mappe', 184, desk, x=1330, y=2512, touch=False)
    put('binoculars', 30, desk + 2.4, x=1348, y=2500, touch=False)
    put('Radio_Base', 180, desk, x=1402, y=2520, touch=False)
    put('Cose_Scrivania', 180, desk, x=1451, y=2512, touch=False)
    put('Sedia_Tirolese', 0, z, x=1370, y=2420)
    put('Valigetta', 180, z, x=1508, y_max=2551)
    put('Lettino_Medico', 0, z, x_max=1757, y=2306)
    put('Scaffale_Pieno_C', 0, z, x=1430, y_min=1954)
    put('Scaffale_Pieno_A', 0, z, x=1530, y_min=1954)
    # station
    w = P.WING_YAW
    x, y = P.wing(1026, 212)
    put('Funivia_Cabina', w - 90, z - 3, x=x, y=y)
    for a in (420, 680):
        x, y = P.wing(a, 370)
        put('Panca', w + 180, z, x=x, y=y)
    x, y = P.wing(550, 356)
    put('Valigie_Rigide', w + 180, z, x=x, y=y)
    x, y = P.wing(330, -80)
    put('Segnavia', w + 90, z + 30, x=x, y=y)
    x, y = P.wing(700, 130)
    put('Cassa_Dati', w + 110, z, x=x, y=y)
    x, y = P.wing(708, 138)
    put('Cassa_Dati', w + 155, z + high('Cassa_Dati'), x=x, y=y)
    x, y = P.wing(640, -170)
    put('Rastrelliera_Sci', w, z, x=x, y=y)
    x, y = P.wing(790, -340)
    put('utility_box_01', w, z, x=x, y=y)
    x, y = P.wing(480, -386.9)
    put('Schermo_Piste', w, 0, x=x, y=y, z_center=z + 175, touch=False)


def on_wall(what, side, along, storey, z, scale=None, room=(40.0, 1760.0, 40.0, 2560.0)):
    """Hung on the wall that looks to `side` (N, S, E, W are the ways it faces), its middle z over the floor. room: x0, x1, y0, y1 of the room."""
    x0, x1, y0, y1 = room
    yaw, where = {'N': (-90, {'x_min': x0, 'y': along}), 'S': (90, {'x_max': x1, 'y': along}), 'E': (0, {'y_min': y0, 'x': along}), 'W': (180, {'y_max': y1, 'x': along})}[side]
    put(what, yaw, 0, 'Arredi/Muri', scale=scale, touch=False, z_center=storey + z, **where)


def signs_of_life():
    """Coats, papers, photographs, sockets: rooms where somebody was a moment ago."""
    room = lambda x0, x1, y0, y1: (x0, x1, y0, y1)
    w = on_wall
    stube, hall, bil, tick = room(40, 880, 40, 748), room(40, 1120, 760, 1560), room(40, 880, 1572, 2188), room(40, 880, 2200, 2560)
    corr, kitchen, dressing, entry, rescue = room(892, 1120, 40, 2560), room(1132, 1760, 40, 560), room(1132, 1760, 760, 1120), room(1132, 1760, 1132, 1560), room(1132, 1760, 1952, 2560)
    # ground floor
    z = G
    w('Campanacci', 'W', 760, z, 190, room=stube)
    w('Foto_Coppia', 'S', 300, z, 178, 0.9, stube)
    w('Applique', 'S', 690, z, 190, room=stube)
    w('Applique', 'E', 300, z, 190, room=stube)
    w('Lavagna', 'W', 440, z, 178, room=stube)
    w('Termostato', 'S', 505, z, 142, room=stube)
    put('Tavola_Apparecchiata', 90, z + 78, x=360, y=330, touch=False)
    put('Cose_Tavolino', 10, z + 78, x=560, y=122, touch=False)
    put('Cesta_Legna', 20, z, x=790, y=290)
    put('Attrezzi_Camino', 0, z, x=850, y=262)
    put('Zaino', 160, z, x=88, y=300)
    w('Racchette_Neve', 'S', 1000, z, 190, room=room(40, 693, 760, 1560))
    w('Foto_Gruppo', 'S', 975, z, 180, 0.9, hall)
    w('Piccozze', 'E', 740, z, 200, room=hall)
    w('Foto_Coppia', 'E', 170, z, 175, room=hall)
    w('Applique', 'E', 822, z, 195, room=hall)
    w('Applique', 'W', 130, z, 195, room=hall)
    put('Cose_Tavolino', 100, z + high('Tavolino_Tronco'), x=548, y=1194, touch=False, scale=0.6)
    put('Cesta_Legna', 80, z, x=636, y=1030)
    put('Attrezzi_Camino', 0, z, x=655, y=1282)
    put('Fogli_Terra', 30, z, x=880, y=1080, touch=False)
    put('Zaino', -20, z, x=880, y=790)
    put('Tavola_Apparecchiata', 90, z + high('Tavolo_Rustico'), x=-128, y=1160, touch=False, scale=0.94)
    w('Manifesto_1', 'S', 1618, z, 178, room=bil)
    w('Foto_Gruppo', 'S', 2010, z, 178, 0.9, bil)
    w('Applique', 'E', 180, z, 195, room=bil)
    w('Applique', 'E', 520, z, 195, room=bil)
    w('Manifesto_0', 'E', 610, z, 178, room=bil)
    w('Quadro_Grande', 'N', 1865, z, 172, room=bil)
    put('Cose_Tavolino', 0, z + high('Comodino'), x=848, y=2140, touch=False, scale=0.5)
    put('Scarponi', 185, z, x=190, y=1602, touch=False)
    w('Manifesto_2', 'S', 2270, z, 170, room=tick)
    w('Bacheca', 'E', 126, z, 165, 0.9, tick)
    w('Manifesto_1', 'W', 370, z, 175, room=tick)
    put('Fogli_Terra', 0, z, x=360, y=2360, touch=False)
    put('Scatoloni', 100, z, x=96, y=2290)
    for y, what in ((120, 'Foto_Coppia'), (622, 'Foto_Gruppo'), (1650, 'Manifesto_0'), (2250, 'Foto_Coppia')):
        w(what, 'S', y, z, 172, 0.9, corr)
    for y, what in ((275, 'Foto_Coppia'), (1650, 'Foto_Gruppo'), (2512, 'Manifesto_3')):
        w(what, 'N', y, z, 172, 0.9, corr)
    w('Indicazioni_1', 'N', 522, z, 162, room=corr)
    w('Uscita', 'W', 1006, z, 238, room=corr)
    rug('Passatoia', 1006, 300, z, 0, 1.0)
    rug('Passatoia', 1006, 2020, z, 0, 1.0)
    rug('Passatoia', 1006, 2380, z, 0, 0.8)
    w('Uscita', 'E', 1330, z, 238, room=kitchen)
    w('Lavagna', 'W', 1250, z, 165, 0.9, kitchen)
    w('Orologio', 'E', 1452, z, 226, room=kitchen)
    w('Giacche', 'W', 1250, z, 158, room=entry)
    put('Scarponi', 180, z, x=1250, y=1534, touch=False)
    w('Giacche_B', 'E', 1530, z, 158, room=entry)
    w('Bacheca', 'E', 1210, z, 165, room=entry)
    w('Orologio', 'E', 1350, z, 250, room=entry)
    w('Indicazioni_1', 'W', 1592, z, 165, room=entry)
    w('Uscita', 'S', 1346, z, 242, room=entry)
    put('Zaino', 170, z, x=1700, y=1520)
    put('Pale_Neve', 0, z, x=1686, y_min=1133, touch=False)
    w('Campanacci', 'S', 1190, z, 210, 0.9, entry)
    w('Giacche_B', 'S', 816, z, 158, room=dressing)
    put('Scarponi', 180, z, x=1360, y=1096, touch=False)
    put('Scarponi', 90, z, x=1734, y=860, touch=False)
    put('Panca', 0, z, x=1440, y=940)
    put('Scarponi_Sci', 4, z, x=1452, y=990, touch=False)
    put('Zaino', 40, z, x=1330, y=948)
    w('Manifesto_3', 'N', 830, z, 175, room=dressing)
    put('Termosifone', 90, z, x_max=1758, y=940)
    put('Secchio_Scope', 180, z, x=1170, y_max=745, touch=False)
    w('Armadietto_Soccorso', 'N', 2194, z, 160, room=rescue)
    w('Manifesto_3', 'N', 2300, z, 172, room=rescue)
    w('Ricevitori_Valanga', 'N', 2400, z, 165, room=rescue)
    w('Bacheca', 'W', 1320, z, 165, room=rescue)
    w('Ascia', 'W', 1214, z, 165, room=rescue)
    w('Caschi', 'E', 1254, z, 186, room=rescue)
    w('Orologio', 'E', 1660, z, 205, room=rescue)
    w('Corda_Appesa', 'W', 1602, z, 185, room=rescue)
    w('Corda_Appesa', 'W', 1648, z, 185, room=rescue)
    w('Piccozze', 'W', 1710, z, 188, room=rescue)
    put('Zaino', 0, z, x=1250, y=2510)
    put('Fogli_Terra', 90, z, x=1480, y=2350, touch=False)
    put('Scatoloni', 0, z, x=1190, y=2000)
    for x, y in ((1758, 2150),):
        put('Termosifone', 90, z, x_max=x, y=y)
    # heating under the windows, sockets, pipes along the walls
    for y in (390, 1706, 2022, 2380):
        put('Termosifone', -90, z, x_min=42, y=y)
    for y in (390 + 74, 1720 - 100, 2010 + 90):
        w('Presa', 'N', y, z, 34, room=stube)
    # upper floor
    z = U
    lib, mus, lod, dorm, guide, meteo = room(40, 880, 40, 748), room(40, 880, 1572, 2140), room(40, 880, 2152, 2560), room(1132, 1760, 40, 748), room(1132, 1760, 1132, 1560), room(1132, 1760, 1952, 2560)
    rug('Tappeto_Blu', 330, 330, z, 4, 0.95)
    rug('Tappeto_Rosso', 780, 270, z, 80, 0.55)
    put('Fogli_Terra', 0, z, x=410, y=300, touch=False)
    w('Foto_Grande', 'S', 180, z, 180, 0.9, lib)
    w('Applique', 'S', 270, z, 190, room=lib)
    w('Termostato', 'S', 452, z, 142, room=lib)
    put('Termosifone', -90, z, x_min=42, y=420)
    put('Zaino', 90, z, x=840, y=520)
    w('Manifesto_0', 'S', 1800, z, 172, room=mus)
    w('Foto_Gruppo', 'S', 1950, z, 178, 0.9, mus)
    w('Applique', 'W', 150, z, 195, room=mus)
    w('Applique', 'W', 570, z, 195, room=mus)
    w('Foto_Coppia', 'W', 815, z, 176, 0.9, mus)
    w('Tenda_150', 'N', 1970, z, 164, room=mus)
    put('Fogli_Terra', 200, z, x=520, y=2010, touch=False)
    put('Tavolo_Tondo', 0, z, x=200, y=2076)
    put('Cose_Tavolino', 40, z + high('Tavolo_Tondo'), x=200, y=2076, touch=False, scale=0.8)
    put('Termosifone', -90, z, x_min=42, y=2022)
    w('Foto_Coppia', 'S', 2300, z, 172, room=lod)
    w('Giacche_B', 'E', 560, z, 158, room=lod)
    w('Quadro_Grande', 'E', 420, z, 172, room=lod)
    put('Scarponi', 0, z, x=560, y=2182, touch=False)
    w('Tenda_150', 'N', 2350, z, 158, room=lod)
    put('Termosifone', -90, z, x_min=42, y=2350)
    rug('Tappeto_Blu', 400, 2350, z, 92, 0.8)
    for y, side, what in ((160, 'S', 'Foto_Coppia'), (160, 'N', 'Foto_Gruppo'), (690, 'N', 'Manifesto_2'), (1650, 'S', 'Foto_Gruppo'), (2310, 'S', 'Foto_Coppia'), (2060, 'N', 'Foto_Coppia'), (2340, 'N', 'Manifesto_1')):
        w(what, side, y, z, 170, 0.9, corr)
    w('Indicazioni_2', 'S', 2191, z, 165, room=corr)
    w('Uscita', 'W', 1006, z, 238, room=corr)
    rug('Passatoia', 1006, 330, z, 0, 1.0)
    rug('Passatoia', 1006, 1960, z, 0, 1.0)
    rug('Passatoia', 1006, 2330, z, 0, 0.8)
    w('Racchette_Neve', 'E', 585, z, 180, room=hall)
    w('Corda_Appesa', 'S', 1330, z, 180, room=hall)
    w('Giacche', 'N', 458, z, 158, 0.95, dorm)
    put('Scarponi', -90, z, x=1160, y=360, touch=False)
    put('Zaino', 60, z, x=1712, y=430)
    put('Zaino', 200, z, x=1650, y=330)
    put('Fogli_Terra', 0, z, x=1330, y=420, touch=False)
    put('Tavolo_Tondo', 20, z, x=1330, y=250, scale=0.85)
    put('Cose_Tavolino', 0, z + high('Tavolo_Tondo') * 0.85, x=1330, y=250, touch=False, scale=0.75)
    put('Sgabello', 0, z, x=1262, y=200, scale=0.65)
    w('Manifesto_1', 'W', 1160 + 60, z, 172, room=dorm)
    put('Termosifone', 90, z, x_max=1758, y=350)
    w('Corda_Appesa', 'N', 1180, z, 185, room=guide)
    w('Piccozze', 'N', 1260, z, 188, room=guide)
    w('Bacheca', 'S', 1500, z, 165, 0.8, guide)
    w('Foto_Gruppo', 'E', 1620, z, 175, 0.85, guide)
    w('Ricevitori_Valanga', 'E', 1236, z, 165, room=guide)
    w('Caschi', 'W', 1622, z, 186, room=guide)
    put('Zaino', -80, z, x=1170, y=1330)
    put('Scarponi', 0, z, x=1220, y=1160, touch=False)
    put('Scarponi_Sci', 180, z, x=1604, y=1532, touch=False)
    put('Fogli_Terra', 40, z, x=1600, y=1420, touch=False)
    w('Parete_Schermi', 'S', 2398, z, 178, room=meteo)
    w('Lavagna_Bianca', 'N', 2296, z, 165, room=meteo)
    w('Foto_Coppia', 'W', 1290, z, 172, room=meteo)
    w('Termostato', 'N', 2190, z, 142, room=meteo)
    put('Fogli_Terra', 0, z, x=1520, y=2400, touch=False)
    put('Scatoloni', 190, z, x=1210, y=2500)
    put('Termosifone', 90, z, x_max=1758, y=2150)
    # cellars
    z = B
    base, laundry, skis, garage, boiler, shop = room(40, 880, 40, 748), room(40, 880, 760, 1148), room(40, 880, 1160, 1560), room(40, 880, 1572, 2560), room(1132, 1760, 1132, 1560), room(1132, 1760, 1952, 2560)
    w('Campanacci', 'S', 400, z, 190, 0.9, base)
    w('Tubo_Elettrico', 'S', 210, z, 196, room=base)
    put('Secchio_Scope', 180, z, x=92, y_max=1146, touch=False)
    put('Scatoloni', 0, z, x=800, y=1100)
    w('Tubo_Elettrico', 'W', 700, z, 196, room=laundry)
    w('Giacche_B', 'S', 1100, z, 158, 0.9, laundry)
    w('Corda_Appesa', 'S', 1330, z, 185, room=skis)
    w('Corda_Appesa', 'N', 1250, z, 185, room=skis)
    w('Racchette_Neve', 'E', 465, z, 192, 0.9, skis)
    put('Pale_Neve', 0, z, x=780, y_min=1162, touch=False)
    w('Uscita', 'N', 1400, z, 238, room=skis)
    w('Tubo_Elettrico', 'W', 250, z, 196, room=skis)
    put('Bombole', 180, z, x=375, y_max=2556)
    put('Tavolo_Rustico', 0, z, x=625, y=1614)
    put('Attrezzi_Banco', 0, z + high('Tavolo_Rustico'), x=625, y=1614, touch=False)
    w('Pannello_Attrezzi', 'W', 655, z, 150, room=garage)
    w('Quadro_Elettrico', 'S', 2260, z, 165, room=garage)
    w('Tubo_Elettrico', 'W', 290, z, 196, room=garage)
    w('Tubo_Elettrico', 'S', 1740, z, 196, room=garage)
    put('Scatoloni', -80, z, x=100, y=1760)
    put('Pale_Neve', 180, z, x=850 - 66, y_max=2557, touch=False)
    put('Motoslitta', 170, z, x=770, y=2230)
    for y in (330, 900, 1660, 2280):
        w('Tubo_Elettrico', 'S' if y != 1660 else 'N', y, z, 196, room=corr)
    w('Manifesto_3', 'N', 1240, z, 172, 0.9, corr)
    w('Manifesto_1', 'N', 160, z, 172, 0.9, corr)
    w('Indicazioni_0', 'S', 1992, z, 165, room=corr)
    w('Uscita', 'W', 1006, z, 238, room=corr)
    w('Quadro_Elettrico', 'N', 1240, z, 165, room=boiler)
    w('Tubo_Elettrico', 'S', 1520, z, 196, room=boiler)
    w('Ascia', 'S', 1385, z, 158, room=boiler)
    put('Bombole', 0, z, x=1560, y_min=1140)
    put('Cesta_Legna', 0, z, x=1600, y=1290)
    put('Attrezzi_Banco', 0, z + high('Tavolo_Rustico'), x=1470, y=2400, touch=False, scale=0.75)
    put('Attrezzi_Banco', 90, z + high('Banco_Lavoro'), x=1722, y=2118, touch=False, scale=0.7)
    w('Pannello_Attrezzi', 'S', 2132, z, 150, room=shop)
    w('Quadro_Elettrico', 'N', 2300, z, 165, room=shop)
    w('Tubo_Elettrico', 'W', 1540, z, 196, room=shop)
    put('Bombole', 90, z, x_max=1756, y=2430)
    put('Scatoloni', 170, z, x=1250, y=2010)
    wayfinding()


def wayfinding():
    """Panels with a picture and an arrow: the arrow is right for who stands before the panel. Numbers: cells of segnaletica_D.png."""
    corr, hall, stairs, entry = (892, 1120, 40, 2560), (40, 1120, 760, 1560), (1132, 1760, 1572, 1940), (1132, 1760, 1132, 1560)
    garage, boiler, shop = (40, 880, 1572, 2560), (1132, 1760, 1132, 1560), (1132, 1760, 1952, 2560)
    for i, side, along, storey, z, room in (
            (0, 'N', 346, G, 168, corr), (5, 'S', 2176, G, 168, corr), (7, 'N', 2452, G, 168, corr), (13, 'W', 926, G, 168, corr), (4, 'S', 1085, G, 168, hall), (15, 'E', 1440, G, 182, entry),    # ground floor
            (1, 'E', 1200, G, 188, stairs), (2, 'E', 1232, G, 188, stairs), (10, 'E', 1200, G, 156, stairs), (11, 'E', 1232, G, 156, stairs),                                             # up, by the flight that goes up
            (8, 'W', 1170, G, 172, stairs), (9, 'W', 1202, G, 172, stairs), (6, 'W', 1234, G, 172, stairs),                                                                               # down
            (3, 'S', 866, U, 168, hall), (4, 'S', 2382, U, 168, corr),
            (4, 'S', 2200, B, 168, corr), (12, 'S', 1384, B, 168, corr), (13, 'W', 926, B, 168, corr), (14, 'S', 2312, B, 172, garage), (14, 'N', 1291, B, 172, boiler), (14, 'N', 2352, B, 172, shop)):
        on_wall('Cartello_%d' % i, side, along, storey, z, room=room)


def upper_floor():
    z = U
    # library
    for x in (303, 454, 790):
        put('Libreria', 0, z, x=x, y_min=42, scale=0.95)
    for x in (124, 283, 442):
        put('Libreria', 180, z, x=x, y_max=746)
    put('Libreria', -90, z, x=649, y=440)
    put('Libreria', 90, z, x=603, y=440)
    put('Scrivania', 90, z, x=330, y=330)
    table_lamp(344, 392, z + DESK)
    put('Sedia_Tirolese', -90, z, x=250, y=330)
    put('Poltrona_Cuoio', 160, z, x=800, y=250)
    # gallery
    put('Madia', 90, z, x_max=1118, y=1250)
    table_lamp(1095, 1216, z + high('Madia'))
    put('Cose_Tavolino', 92, z + high('Madia'), x=1090, y=1270, touch=False, scale=0.62)
    put('Quadro_Alto', 90, 0, x_max=1119, y=1060, z_center=z + 170)
    put('Quadro_Grande', 0, 0, x=300, y_min=761, z_center=z + 170)
    put('Poltrona_Cuoio', -60, z, x=930, y=1500)
    # music
    put('Pianoforte', 180, z, x=440, y_max=2138)
    put('Sgabello', 0, z, x=440, y=2030)
    rug('Tappeto_Rosso', 450, 1860, z, 88, 1.05)
    for i in range(6):
        put('Sedia_Tirolese', 4 * (i % 3) - 4, z, x=330 + (i % 3) * 90, y=1690 + (i // 3) * 90)
    put('Divano_Cuoio', -90, z, x_min=43, y=1866)
    put('Libreria', 0, z, x=720, y_min=1574)
    put('Poltrona_Cuoio', 100, z, x=820, y=1900)
    put('Quadro_Grande', 180, 0, x=250, y_max=2139, z_center=z + 165)
    # lodging
    put('Letto_Doppio', 0, z, x=250, y_min=2154)
    put('Comodino', 0, z, x=140, y_min=2154)
    table_lamp(140, 2176, z + high('Comodino'))
    put('Armadio', 180, z, x=770, y_max=2557)
    put('Poltrona_Cuoio', 60, z, x=180, y=2470)
    put('Zaino_Rigido', 90, z, x=420, y=2510)
    # corridors
    put('Comodino', -90, z, x_min=894, y=600)
    table_lamp(916, 600, z + high('Comodino'))
    put('Fioriera', 90, z, x_max=1118, y=438)
    put('Quadro_Alto', 90, 0, x_max=1119, y=300, z_center=z + 165)
    put('Quadro_Medio', -90, 0, x_min=893, y=1900, z_center=z + 165)
    extinguisher(90, z, x_max=1119.5, y=2242)
    put('Panca', -90, z, x_min=894, y=2240)
    # dormitory
    put('Letto_Castello', 180, z, x_max=1757, y=152)
    put('Letto_Castello', 180, z, x_max=1757, y=632)
    put('Letto_Castello', 90, z, x=1340, y_max=745)
    put('Letto_Castello', -90, z, x=1543, y_min=43)
    put('Cassa_Dati', 90, z, x=1500, y=300)
    put('Zaino_Rigido', 90, z, x=1160, y=470)
    # bathrooms
    put('Lavabi', 180, z, x=1290, y_max=1118)
    for x in (1500, 1600, 1700):
        put('Cabina_Bagno', 180, z, x=x, y_max=1118)
    put('Lavatrice', 0, z, x=1340, y_min=762)
    # guides
    put('Plastico', 0, z, x=1440, y=1330)
    put('Scrivania', 90, z, x_max=1757, y=1220)
    put('binoculars', 70, z + DESK, x=1732, y=1280, touch=False)
    put('Carta_Valle', 0, 0, x=1400, y_min=1133, z_center=z + 160)
    put('Libreria', 180, z, x=1290, y_max=1558)
    put('Libreria', 180, z, x=1450, y_max=1558)
    # weather
    put('Banco_Lavoro', 180, z, x=1405, y_max=2556)
    desk = z + high('Banco_Lavoro')
    table_lamp(1318, 2540, desk)
    put('Portatile', 176, desk, x=1350, y=2512, touch=False)
    put('Radio_Base', 180, desk, x=1412, y=2520, touch=False)
    put('Cose_Scrivania', 180, desk, x=1470, y=2514, touch=False)
    put('Scrivania', 90, z, x_max=1757, y=2300)
    put('Sedia_Tirolese', 0, z, x=1400, y=2420)
    put('Sedia_Tirolese', -84, z, x=1648, y=2306)
    put('Scaffale_Pieno_B', 0, z, x=1400, y_min=1954)
    put('Libreria', 0, z, x=1560, y_min=1954)
    put('Armadio_Rete', 0, 0, x=1240, y_min=1953, z_center=z + 184)
    # terrace and balcony
    w = P.WING_YAW
    for a, t, yaw in ((420, 40, 20), (700, 210, -15), (800, -190, 40)):
        x, y = P.wing(a, t)
        put('Tavolo_Panche', w + yaw, z, x=x, y=y)
    x, y = P.wing(1200, 320)
    put('Stazione_Meteo', w + 30, z, x=x, y=y)
    x, y = P.wing(1080, 60)
    put('Catasta', w + 90, z, x=x, y=y)
    x, y = P.wing(560, -340)
    put('Cassa_Dati', w + 90, z, x=x, y=y)
    put('Sedia_Tirolese', 110, z, x=-190, y=1270)
    put('Sedia_Tirolese', 66, z, x=-192, y=1096)
    put('Comodino', 90, z, x=-200, y=1180)


# ---------------------------------------------------------------------------------------------- outside
def place_rock(what, x, y, yaw, scale, sink, folder='Terreno/Rocce'):
    prop = R.PROP.get(what)
    if not prop:
        return
    z = P.ground(x, y) - sink
    a = R.spawn(unreal.StaticMeshActor, (x, y, z), yaw)
    a.static_mesh_component.set_static_mesh(prop['meshes'][0])
    s = prop['scale'] * scale
    a.set_actor_scale3d(unreal.Vector(s, s, s))
    R.label(a, what, folder)


def clear(x, y, room):
    """No path, wall or arrival within so many centimetres."""
    if P._dist((x, y), P.HOUSE) < room + 120 or P._dist((x, y), P.WING_POLY) < room + 120 or P._dist((x, y), P.octagon(P.TOWER, 320)) < room or P._dist((x, y), P.CAVE) < 40:
        return False
    for line, half in P.PATHS:
        if P._line_dist((x, y), line) < half + room:
            return False
    if P._line_dist((x, y), P.GALLERY_PATH) < 170 + room:
        return False
    return all(math.hypot(x - ex, y - ey) > 420 for _, (ex, ey), _ in P.ENTRIES)


def outside():
    rnd = random.Random(41)
    # square in front of the door
    put('Segnavia', -60, P.snow(2230, 1060) + 28, 'Esterno', x=2230, y=1060)
    put('Catasta', -90, 0, 'Esterno', x_min=1822, y=940)
    put('Rastrelliera_Sci', -90, 0, 'Esterno', x_min=1822, y=1740)
    put('Slitta', 30, 0, 'Esterno', x=2060, y=1640)
    put('Panca', -90, 0, 'Esterno', x_min=1822, y=2380)
    put('Fusto', 0, 0, 'Esterno', x=1870, y=600)
    put('Fusto', 50, 0, 'Esterno', x=1872, y=520)
    put('Segnavia', 100, P.snow(-700, 1250) + 28, 'Esterno', x=-700, y=1250)
    put('tree_stump_01', 0, P.snow(2500, 640) - 6, 'Esterno', x=2500, y=640)
    put('Ascia_Ceppo', 35, P.snow(2500, 640) + 47, 'Esterno', x=2494, y=636, touch=False)
    # what was parked, leant, planted
    put('Motoslitta', 28, P.snow(2300, 1870) - 1, 'Esterno', x=2300, y=1870)
    put('Motoslitta', 52, P.snow(2170, 2050) - 1, 'Esterno', x=2170, y=2050)
    for x, y in ((2140, 1130), (2140, 1580), (2560, 1090), (2560, 1640)):
        put('Palo_Luce', 90, P.snow(x, y) - 8, 'Esterno', x=x, y=y)
        glow('Palo_%d_%d' % (x, y), x + 40, y, P.snow(x, y) + 235, 1500, 3700, 760)
    put('Cartello_Piste', 200, P.snow(-560, 1010) - 4, 'Esterno', x=-560, y=1010)
    put('Cartello_Piste', -70, P.snow(2480, 830) - 4, 'Esterno', x=2480, y=830)
    put('Sci_Piantati', -90, P.snow(2060, 1880), 'Esterno', x=2060, y=1880, touch=False)
    put('Sci_Piantati', 70, P.snow(-470, 1840), 'Esterno', x=-470, y=1840, touch=False)
    put('Pale_Neve', -90, 0, 'Esterno', x_min=1823, y=1180, touch=False)
    put('Scatoloni', 80, 0, 'Esterno', x=1880, y=2150)
    for i, (x, y) in enumerate(((1890, 760), (1900, 2290), (1880, 380), (2230, 1010), (2220, 1700), (-420, 420), (-120, 2360), (-380, 2220), (-560, 1560), (-330, -120), (1500, -120), (2700, 1350), (1240, 2660), (2050, 2560))):
        put('Cespuglio_%s' % 'AB'[i % 2], 47 * i, P.snow(x, y) - 4, 'Esterno', x=x, y=y, scale=0.8 + 0.12 * (i % 4), touch=False)
    # lamps on the walls
    f = L.SIDE
    for side, a, z in (('N', 1240, 212), ('N', 1452, 212), ('N', 700, 212), ('N', 2320, 212), ('S', 1300, B + 206), ('S', 1850, B + 206), ('E', 1110, 212), ('W', 1410, 212)):
        x, y, _ = f[side].at(a, -3.0)
        put('Lanterna_Muro', f[side].inwards + 90.0, 0, 'Esterno', x=x, y=y, z_center=z, touch=False)
        gx, gy, _ = f[side].at(a, -36.0)
        glow('Muro_%s_%d' % (side, a), gx, gy, z - 24, 800, 3500, 560)
    # under the balcony: what a refuge keeps outside, and cover for who climbs
    put('Cassa_Dati', 100, P.snow(-330, 700), 'Esterno', x=-330, y=700)
    put('Toboga_Soccorso', 80, P.snow(-360, 1620), 'Esterno', x=-360, y=1620)
    # rock at the mouth of the gallery and along the edge of the hill
    for what, x, y, yaw, k, sink in (('rock_face_02', 1460, -1360, 60, 0.7, 120), ('namaqualand_boulder_04', 820, -1420, 30, 0.8, 50),
                                    ('namaqualand_cliff_02', 1240, -2150, 65, 0.55, 140), ('rock_face_01', 960, 3560, -70, 0.7, 120), ('boulder_01', 640, 4060, 0, 1.4, 20), ('namaqualand_boulder_04', 1240, 4050, 200, 1.0, 80),
                                    ('mountainside', 3650, -900, -80, 0.8, 200), ('namaqualand_cliff_02', 3800, 3300, -100, 0.9, 200), ('rock_face_01', 3550, 200, -70, 0.9, 120), ('mountainside', 2300, 5750, -20, 0.7, 260),
                                    ('namaqualand_cliff_02', -1500, -2900, 180, 0.8, 200), ('rock_face_02', -1900, 3700, 200, 1.0, 100), ('boulder_01', -900, 500, 40, 1.3, 25), ('boulder_01', -1150, 2350, 140, 1.5, 30),
                                    ('namaqualand_boulder_04', -1700, 700, 90, 0.8, 70), ('boulder_01', -420, 3650, 0, 1.6, 30), ('boulder_01', 2480, 2050, 70, 1.2, 25), ('namaqualand_boulder_04', 2850, 480, 10, 0.75, 60),
                                    ('boulder_01', 300, -1900, 10, 1.5, 30), ('namaqualand_boulder_04', -300, -1300, 120, 0.8, 60), ('boulder_01', 1700, -900, 60, 1.5, 30), ('boulder_01', 2150, 3700, 20, 1.6, 30)):
        place_rock(what, x, y, yaw, k, sink)
    # the woods: near ones with a trunk that stops people and bullets, far ones on the mountains
    names = ('Abete_A', 'Abete_B', 'Abete_C', 'Abete_D')
    firs = [S.MESH[n] for n in names]
    thick = [(7.0 + (high * 100.0) * 0.0105) for high in (12.5, 9.6, 6.2, 14.8)]
    places, which, trunks = [], [], []

    def tree(x, y, z, k, yaw, i):
        places.append(unreal.Transform(location=[x, y, z], rotation=unreal.Rotator(0.0, 0.0, yaw), scale=[k, k, k]))
        which.append(i)

    near = []
    for _ in range(9000):
        if len(near) >= 175:
            break
        x, y = rnd.uniform(-3700, 4200), rnd.uniform(-3600, 6400)
        inside = -3100 < x < 3650 and -3250 < y < 6000
        wood = P.bumps(x, y, 1500.0, 21)
        if inside and (wood < 0.12 or not clear(x, y, 215) or P._line_dist((x, y), [(-1600, 0), (-200, 1050)]) < 260) or not inside and rnd.random() < 0.35 or any(math.hypot(x - q[0], y - q[1]) < 330 for q in near):
            continue
        near.append((x, y))
        k = rnd.uniform(0.82, 1.18)
        i = rnd.choice((0, 0, 1, 1, 2, 2, 3))
        z = P.snow(x, y) - 6
        tree(x, y, z, k, rnd.uniform(0, 360), i)
        if inside:
            trunks.append((x, y, z, 2.0 * k * thick[i]))
    for x, y, z, k, yaw, i in json.load(open(os.path.join(S.MODELS, 'boschi.json'))):
        tree(x, y, z, k, yaw, i % len(firs))
    a = R.spawn(unreal.BFScatter, (0, 0, 0))
    R.configure(a, {'count': 0, 'cull_distance': 0.0, 'place_meshes': which, 'places': places, 'meshes': firs})
    R.label(a, 'Boschi', 'Terreno')
    for i, (x, y, z, w) in enumerate(trunks):
        c = L.cube('Tronco_%d' % i, (x, y, z + 190), (w * 0.9, w * 0.9, 400), 45.0, M['nero'], 'Gioco/Invisibili')
        c.static_mesh_component.set_cast_shadow(False)
        c.set_actor_hidden_in_game(True)
        c.set_editor_property('hidden', True)
    # fences along the piste, a step aside where a fir has grown
    for x, y, yaw in ((2750, 620, 60), (2660, 420, 75), (2720, 2080, 110), (2620, 2270, 125), (-1050, 1700, 100), (-1100, 1420, 92), (-1080, 1130, 82), (-900, 2300, 120)):
        for dx, dy in ((0, 0), (170, 0), (-170, 0), (0, 200), (0, -200), (200, 200), (-200, -200)):
            if all(math.hypot(x + dx - q[0], y + dy - q[1]) > 235 for q in near):
                put('Staccionata', yaw, P.snow(x + dx, y + dy), 'Esterno', x=x + dx, y=y + dy)
                break
    R.log('%d firs near, %d in all' % (len(near), len(places)))


def views():
    s = R.shot
    s('01_piazzale', (3150, 700, 190), (900, 1500, 250), 65)
    s('02_pista', (-2050, 1420, -250), (300, 1250, 120), 60)
    s('03_torretta', (-1000, -900, -180), (200, 300, 250), 65)
    s('04_funivia', (100, 5000, -170), (900, 2600, 120), 60)
    s('05_sala', (90, 1500, 165), (900, 1000, 170), 85)
    s('06_sala_alto', (1090, 1520, U + 165), (100, 1000, 120), 85)
    s('07_stube', (840, 720, 165), (200, 250, 100), 85)
    s('08_biliardo', (840, 2150, 165), (150, 1700, 90), 85)
    s('09_cucina', (1160, 530, 165), (1700, 150, 90), 85)
    s('10_ingresso', (1215, 1500, 165), (1750, 1230, 110), 85)
    x, y = P.wing(260, 330)
    s('11_stazione', (x, y, 165), (*P.wing(1100, 60), 120), 85)
    s('12_biblioteca', (840, 700, U + 165), (150, 250, U + 90), 85)
    s('13_musica', (840, 2110, U + 165), (150, 1650, U + 90), 85)
    s('14_camerata', (1160, 60, U + 165), (1720, 640, U + 90), 85)
    s('15_meteo', (1160, 1980, U + 165), (1700, 2500, U + 90), 85)
    s('16_cantina', (850, 640, B + 165), (250, 150, B + 90), 85)
    s('17_garage', (850, 2530, B + 165), (150, 1750, B + 90), 85)
    s('18_grotta', (1300, 980, B + 165), (1700, 200, B + 120), 85)
    s('19_galleria', (1330, -760, B + 150), (1130, -1500, B + 130), 85)
    x, y = P.wing(250, -200)
    s('20_argano', (x, y, B + 165), (*P.wing(1000, 200), B + 100), 85)
    s('21_scale', (1150, 1600, 165), (1700, 1850, 220), 85)
    s('22_terrazza', (*P.wing(420, -330), U + 165), (*P.wing(1200, -200), U + 80), 80)
    s('23_balcone', (-100, 2040, U + 165), (-120, 900, U + 100), 80)
    s('24_torre_dentro', (-150, 60, B + 165), (60, -120, B + 230), 95)
    s('25_corridoio', (1006, 2500, 165), (1006, 900, 130), 80)
    s('26_deposito', (820, 1230, B + 165), (150, 1500, B + 90), 85)
    s('27_guide', (1220, 1470, U + 165), (1720, 1180, U + 90), 85)
    s('28_soccorso', (1160, 1980, 165), (1700, 2500, 90), 85)
    s('29_bagni', (1160, 1000, U + 165), (1700, 850, U + 90), 85)
    s('31_copertina', (-1500, 60, 20), (420, 1650, 210), 62)
    s('32_cabina', (*P.wing(700, -250), 165), (*P.wing(1100, 215), 120), 80)
    s('33_soggiorno', (880, 1540, 165), (560, 1000, 120), 90)
    s('34_portico', (2350, 1800, 170), (1850, 1200, 200), 65)
    s('35_alloggio', (850, 2180, U + 165), (120, 2480, U + 90), 85)
    s('36_officina', (1160, 1980, B + 165), (1700, 2500, B + 90), 85)
    s('37_caldaia', (1160, 1540, B + 165), (1700, 1180, B + 110), 85)
    s('38_mouth', (700, -2300, B + 170), (1160, -1500, B + 130), 65)
    s('30_pista_alto', (-2600, -900, 1500), (900, 1500, 0), 52)


def everything(level):
    global L
    L = level
    cellar()
    ground_floor()
    upper_floor()
    signs_of_life()
    lights()
    switches()
    outside()
    views()
    R.log('rooms furnished, %d lamps' % len(R.report['lamps']))
