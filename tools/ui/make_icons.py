"""Breachfall interface symbols: the logo, the operators' wind badges, the role and interface icons and the
floor plan of the test house, drawn here as plain geometry and written as SVG files.

Slate rasterises them at the size they are shown (FSlateVectorImageBrush), so they stay sharp at any
resolution. Everything is white: the interface tints it. The cut-corner panels are not here: the game paints
them (SBFCut in UI/BFStyle.h).

Run:  python -I tools/ui/make_icons.py      (writes game/Breachfall/Content/UI/Svg/*.svg)
"""
import math
import os
import sys

OUT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'game', 'Breachfall',
                                    'Content', 'UI', 'Svg'))
WHITE = '#ffffff'


def f(v):
    return ('%.2f' % v).rstrip('0').rstrip('.')


def pt(cx, cy, r, deg):
    """Point at distance r from (cx, cy) in compass direction deg (0 = up, clockwise)."""
    a = math.radians(deg)
    return cx + r * math.sin(a), cy - r * math.cos(a)


def poly(points):
    return 'M' + ' L'.join('%s %s' % (f(x), f(y)) for x, y in points) + ' Z'


def circle_path(cx, cy, r):
    """A circle as a path (two arcs), so it can be a hole in an even-odd shape."""
    return 'M%s %s A%s %s 0 1 0 %s %s A%s %s 0 1 0 %s %s Z' % (
        f(cx - r), f(cy), f(r), f(r), f(cx + r), f(cy), f(r), f(r), f(cx - r), f(cy))


def fill(d, opacity=1.0, evenodd=False):
    extra = ' fill-rule="evenodd"' if evenodd else ''
    if opacity < 1.0:
        extra += ' fill-opacity="%s"' % f(opacity)
    return '<path d="%s" fill="%s"%s/>' % (d, WHITE, extra)


def stroke(d, width, opacity=1.0, cap='butt', join='miter', dash=None):
    extra = ''
    if opacity < 1.0:
        extra += ' stroke-opacity="%s"' % f(opacity)
    if dash:
        extra += ' stroke-dasharray="%s"' % dash
    return '<path d="%s" fill="none" stroke="%s" stroke-width="%s" stroke-linecap="%s" stroke-linejoin="%s"%s/>' % (
        d, WHITE, f(width), cap, join, extra)


def write(name, size, parts):
    w, h = size if isinstance(size, tuple) else (size, size)
    text = '<svg xmlns="http://www.w3.org/2000/svg" width="%s" height="%s" viewBox="0 0 %s %s">%s</svg>\n' % (
        f(w), f(h), f(w), f(h), ''.join(parts))
    with open(os.path.join(OUT, name + '.svg'), 'w', encoding='utf-8', newline='\n') as out:
        out.write(text)
    return name


# ------------------------------------------------------------------------------------------------
# identity: the wind rose (the squad is named after the Mediterranean winds)
# ------------------------------------------------------------------------------------------------
def logo_mark():
    """The Breachfall mark: a unit patch with the squad's needle breaking out through its top-right corner
    (the same corner every panel of the interface cuts)."""
    outline = 'M54 15.5 V36.5 L32 58 L10 36.5 V8 H46.5'
    side = 4.6
    tip, tail, centre = (59.0, 3.0), (17.5, 44.5), (32.0, 30.0)
    s1 = (centre[0] + side * 0.7071, centre[1] + side * 0.7071)
    s2 = (centre[0] - side * 0.7071, centre[1] - side * 0.7071)
    return write('logo_mark', 64, [stroke(outline, 4.4), fill(poly([s1, tail, s2]), 0.42), fill(poly([tip, s1, s2]))])


def wind_ring():
    """Badge ring of an operator: the compass card the needle turns on."""
    c = 20.0
    parts = [stroke(circle_path(c, c, 17.6), 1.5)]
    for deg in range(0, 360, 45):
        inner = 13.2 if deg % 90 == 0 else 15.0
        a, b = pt(c, c, inner, deg), pt(c, c, 17.6, deg)
        parts.append(stroke('M%s %s L%s %s' % (f(a[0]), f(a[1]), f(b[0]), f(b[1])), 1.5))
    return write('wind_ring', 40, parts)


def wind_needle():
    """Needle of the badge, pointing up: the interface turns it to the wind's direction."""
    c = 20.0
    north = [(c, 6.0), (c + 3.4, c), (c - 3.4, c)]
    south = [(c + 3.4, c), (c, 31.0), (c - 3.4, c)]
    return write('wind_needle', 40, [fill(poly(south), 0.38), fill(poly(north)), fill(circle_path(c, c, 1.6))])


# ------------------------------------------------------------------------------------------------
# roles
# ------------------------------------------------------------------------------------------------
def star_points(cx, cy, r_out, r_in, n, start=0.0):
    pts = []
    for i in range(n * 2):
        pts.append(pt(cx, cy, r_out if i % 2 == 0 else r_in, start + i * 180.0 / n))
    return pts


def role_breach():
    # a door frame blown open
    return write('role_breach', 24, [
        stroke('M5.5 22 V2.8 H18.5 V22', 2.0),
        fill(poly(star_points(12, 12.6, 5.6, 2.2, 8, 22.5))),
    ])


def role_recon():
    eye = 'M1.8 12 C5.2 5.8 18.8 5.8 22.2 12 C18.8 18.2 5.2 18.2 1.8 12 Z'
    return write('role_recon', 24, [stroke(eye, 2.0, join='round'), fill(circle_path(12, 12, 3.4))])


def role_assault():
    parts = [stroke(circle_path(12, 12, 6.8), 2.0)]
    for a, b in (((12, 1.2), (12, 7.2)), ((12, 16.8), (12, 22.8)), ((1.2, 12), (7.2, 12)), ((16.8, 12), (22.8, 12))):
        parts.append(stroke('M%s %s L%s %s' % (f(a[0]), f(a[1]), f(b[0]), f(b[1])), 2.0))
    parts.append(fill(circle_path(12, 12, 1.5)))
    return write('role_assault', 24, parts)


def role_support():
    plus = poly([(10.3, 6.5), (13.7, 6.5), (13.7, 10.3), (17.5, 10.3), (17.5, 13.7), (13.7, 13.7), (13.7, 17.5),
                 (10.3, 17.5), (10.3, 13.7), (6.5, 13.7), (6.5, 10.3), (10.3, 10.3)])
    return write('role_support', 24, [stroke(circle_path(12, 12, 9.6), 2.0), fill(plus)])


def role_defense():
    shield = 'M12 1.8 L20.4 5 V11.6 C20.4 16.8 16.9 20.5 12 22.4 C7.1 20.5 3.6 16.8 3.6 11.6 V5 Z'
    chevron = poly([(7.6, 9.8), (12, 13), (16.4, 9.8), (16.4, 12.6), (12, 15.8), (7.6, 12.6)])
    return write('role_defense', 24, [fill(shield + ' ' + chevron, evenodd=True)])


# ------------------------------------------------------------------------------------------------
# interface
# ------------------------------------------------------------------------------------------------
def gear():
    pts = []
    teeth = 8
    for i in range(teeth):
        a = i * 360.0 / teeth
        pts += [pt(12, 12, 7.9, a - 15), pt(12, 12, 10.6, a - 8.5), pt(12, 12, 10.6, a + 8.5), pt(12, 12, 7.9, a + 15)]
    return write('ico_gear', 24, [fill(poly(pts) + ' ' + circle_path(12, 12, 3.5), evenodd=True)])


def bell():
    body = 'M12 2.6 C8.4 2.6 6.2 5.3 6.2 8.8 V13.4 L4 16.6 V18.2 H20 V16.6 L17.8 13.4 V8.8 C17.8 5.3 15.6 2.6 12 2.6 Z'
    clapper = 'M9.4 19.4 H14.6 C14.4 20.8 13.4 21.8 12 21.8 C10.6 21.8 9.6 20.8 9.4 19.4 Z'
    return write('ico_bell', 24, [fill(body), fill(clapper)])


def friends():
    return write('ico_friends', 24, [
        fill(circle_path(15.8, 7.4, 3.0), 0.55),
        fill('M13.4 13.1 C17.6 12.6 21.8 14.9 22 20.2 H17.6 C17.4 17.2 16 14.6 13.4 13.1 Z', 0.55),
        fill(circle_path(8.8, 7.8, 3.6)),
        fill('M2 20.6 C2 16.4 5 13.6 8.8 13.6 C12.6 13.6 15.6 16.4 15.6 20.6 Z'),
    ])


def user():
    return write('ico_user', 24, [fill(circle_path(12, 7.6, 4.2)),
                                  fill('M3.6 21.6 C3.6 16.8 7.4 13.8 12 13.8 C16.6 13.8 20.4 16.8 20.4 21.6 Z')])


def plus():
    return write('ico_plus', 24, [fill(poly([(11, 4.5), (13, 4.5), (13, 11), (19.5, 11), (19.5, 13), (13, 13), (13, 19.5),
                                              (11, 19.5), (11, 13), (4.5, 13), (4.5, 11), (11, 11)]))])


def check():
    return write('ico_check', 24, [stroke('M4.2 12.6 L9.4 17.6 L19.8 6.8', 2.8)])


def close():
    return write('ico_close', 24, [stroke('M5.5 5.5 L18.5 18.5 M18.5 5.5 L5.5 18.5', 2.4)])


def chevron():
    return write('ico_chevron', 24, [stroke('M8.6 4.4 L16.2 12 L8.6 19.6', 2.6)])


def arrow():
    return write('ico_arrow', 24, [fill(poly([(2.5, 10.7), (16.2, 10.7), (11.2, 5.7), (13.1, 3.9), (21.3, 12), (13.1, 20.1),
                                              (11.2, 18.3), (16.2, 13.3), (2.5, 13.3)]))])


def lock():
    return write('ico_lock', 24, [
        stroke('M7.8 11 V7.8 C7.8 5.2 9.6 3.4 12 3.4 C14.4 3.4 16.2 5.2 16.2 7.8 V11', 2.2),
        fill(poly([(4.8, 10.6), (19.2, 10.6), (19.2, 21.4), (4.8, 21.4)]) + ' ' + circle_path(12, 15, 1.7), evenodd=True),
    ])


def clock():
    return write('ico_clock', 24, [stroke(circle_path(12, 12, 9.0), 2.0), stroke('M12 6.6 V12.4 L15.8 14.6', 2.0)])


def signal():
    parts = []
    for i, h in enumerate((5.0, 9.0, 13.0, 17.0)):
        x = 3.0 + i * 5.0
        parts.append(fill(poly([(x, 20.5 - h), (x + 3.2, 20.5 - h), (x + 3.2, 20.5), (x, 20.5)]), 1.0 if i < 3 else 0.35))
    return write('ico_signal', 24, parts)


def target():
    return write('ico_target', 24, [stroke(circle_path(12, 12, 9.2), 1.8), stroke(circle_path(12, 12, 5.0), 1.8),
                                    fill(circle_path(12, 12, 1.7))])


def tag():
    # a dog tag: the service pass
    outline = ('M9 2.2 H15 C17 2.2 18.2 3.4 18.2 5.4 V18.6 C18.2 20.6 17 21.8 15 21.8 H9 C7 21.8 5.8 20.6 5.8 18.6 '
               'V5.4 C5.8 3.4 7 2.2 9 2.2 Z')
    holes = [circle_path(12, 5.8, 1.5), poly([(8.6, 10), (15.4, 10), (15.4, 11.6), (8.6, 11.6)]),
             poly([(8.6, 13.6), (13.6, 13.6), (13.6, 15.2), (8.6, 15.2)])]
    return write('ico_tag', 24, [fill(' '.join([outline] + holes), evenodd=True)])


def merit():
    # three rank chevrons: the currency earned by playing
    parts = []
    for i, y in enumerate((3.2, 9.2, 15.2)):
        parts.append(stroke('M4.6 %s L12 %s L19.4 %s' % (f(y + 5.4), f(y), f(y + 5.4)), 2.6, 1.0 if i == 0 else 0.7))
    return write('ico_merit', 24, parts)


def credit():
    outer = poly([pt(12, 12, 10.4, a) for a in range(0, 360, 60)])
    inner = poly([pt(12, 12, 7.6, a) for a in range(0, 360, 60)])
    return write('ico_credit', 24, [fill(outer + ' ' + inner, evenodd=True),
                                    fill(poly([pt(12, 12, 3.6, a) for a in (0, 90, 180, 270)]))])


def star():
    return write('ico_star', 24, [fill(poly(star_points(12, 12.8, 10.2, 4.2, 5)))])


def info():
    return write('ico_info', 24, [stroke(circle_path(12, 12, 9.2), 1.8), fill(poly([(11, 10.4), (13, 10.4), (13, 17.4), (11, 17.4)])),
                                  fill(circle_path(12, 7.6, 1.3))])


def mouse():
    body = ('M12 2.4 C16 2.4 18.4 5 18.4 8.8 V15.2 C18.4 19 16 21.6 12 21.6 C8 21.6 5.6 19 5.6 15.2 V8.8 '
            'C5.6 5 8 2.4 12 2.4 Z')
    return write('ico_mouse', 24, [stroke(body, 2.0), stroke('M12 6 V10.6', 2.2)])


def display():
    stand = poly([(10.5, 16.4), (13.5, 16.4), (13.5, 19), (17, 19), (17, 21), (7, 21), (7, 19), (10.5, 19)])
    return write('ico_display', 24, [stroke('M2.6 4 H21.4 V16.4 H2.6 Z', 2.0), fill(stand)])


def audio():
    speaker = poly([(2.4, 8.6), (6.2, 8.6), (11.4, 4), (11.4, 20), (6.2, 15.4), (2.4, 15.4)])
    return write('ico_audio', 24, [fill(speaker), stroke('M14.6 8.6 A4.8 4.8 0 0 1 14.6 15.4', 2.0),
                                   stroke('M17.4 5.4 A9.2 9.2 0 0 1 17.4 18.6', 2.0)])


# ------------------------------------------------------------------------------------------------
# the operator during a mission: standing, crouching and prone, seen from the side with a rifle
# ------------------------------------------------------------------------------------------------
def figure(name, head, strokes):
    """A helmeted figure: limbs are round-ended strokes ((points...), width)."""
    x, y, r = head
    parts = []
    for points, width in strokes:
        d = 'M' + ' L'.join('%s %s' % (f(px), f(py)) for px, py in points)
        parts.append(stroke(d, width, cap='round', join='round'))
    parts.append(fill(circle_path(x, y, r)))
    # brim of the helmet, towards the front
    parts.append(stroke('M%s %s H%s' % (f(x - r), f(y + 0.2), f(x + r + 1.1)), 1.3, cap='round'))
    return write(name, 24, parts)


def stance_stand():
    return figure('hud_stand', (11.6, 3.9, 2.5), [
        (((11.2, 8.6), (11.0, 13.6)), 4.4),                    # back
        (((10.6, 14.0), (9.8, 18.0), (9.0, 22.4)), 2.6),       # rear leg
        (((11.6, 14.0), (13.2, 18.0), (13.4, 22.4)), 2.6),     # front leg
        (((11.8, 9.0), (14.6, 11.2)), 1.9),                    # arm
        (((10.8, 11.4), (19.8, 9.2)), 1.5)])                   # rifle


def stance_crouch():
    return figure('hud_crouch', (12.6, 7.9, 2.5), [
        (((11.6, 12.4), (9.4, 16.2)), 4.4),
        (((9.4, 17.0), (14.8, 16.8), (14.4, 22.4)), 2.6),
        (((9.2, 17.2), (10.6, 21.6), (6.4, 22.4)), 2.6),
        (((12.2, 12.8), (15.2, 14.0)), 1.9),
        (((11.4, 14.4), (20.4, 12.4)), 1.5)])


def stance_prone():
    return figure('hud_prone', (16.6, 13.9, 2.5), [
        (((14.0, 17.8), (8.6, 19.4)), 4.0),
        (((8.0, 19.8), (1.8, 21.6)), 2.4),
        (((15.0, 18.6), (17.0, 20.6)), 1.9),
        (((14.6, 18.6), (22.8, 17.6)), 1.5)])


# ------------------------------------------------------------------------------------------------
# the mission: drones, cameras, the two sides
# ------------------------------------------------------------------------------------------------
def turned(points, degrees, cx=12.0, cy=12.0):
    """The points turned clockwise about (cx, cy)."""
    a = math.radians(degrees)
    c, s = math.cos(a), math.sin(a)
    return [(cx + (x - cx) * c - (y - cy) * s, cy + (x - cx) * s + (y - cy) * c) for x, y in points]


def open_path(points):
    return 'M' + ' L'.join('%s %s' % (f(x), f(y)) for x, y in points)


def drone():
    """BREZZA from above: four wheels, the body, the camera at the front."""
    wheels = []
    for x in (1.8, 18.2):
        for y in (3.4, 14.4):
            wheels.append(poly([(x + 0.8, y), (x + 3.2, y), (x + 4.0, y + 0.8), (x + 4.0, y + 5.4), (x + 3.2, y + 6.2),
                                (x + 0.8, y + 6.2), (x, y + 5.4), (x, y + 0.8)]))
    body = poly([(9.2, 2.6), (14.8, 2.6), (17.0, 6.4), (17.0, 17.4), (14.6, 21.2), (9.4, 21.2), (7.0, 17.4), (7.0, 6.4)])
    return write('gad_drone', 24, [fill(' '.join(wheels)), stroke('M5.4 6.5 H18.6 M5.4 17.5 H18.6', 1.6),
                                   fill(body + ' ' + circle_path(12, 7.4, 2.5) + ' ' + poly([(9.6, 13.4), (14.4, 13.4), (14.4, 14.8), (9.6, 14.8)]),
                                        evenodd=True)])


def camera():
    """A camera on its bracket, looking down to the right."""
    tilt = 20.0
    centre = (13.4, 9.6)
    body = turned([(6.4, 6.2), (19.2, 6.2), (19.2, 13.2), (6.4, 13.2)], tilt, *centre)
    lens = turned([(20.2, 7.4), (22.4, 7.4), (22.4, 12.0), (20.2, 12.0)], tilt, *centre)
    light = turned([(9.4, 9.7)], tilt, *centre)[0]
    return write('gad_camera', 24, [fill(poly([(1.6, 8.6), (4.2, 8.6), (4.2, 21.4), (1.6, 21.4)])),
                                    stroke(open_path([(4.2, 17.2), (9.2, 17.2), (11.6, 11.6)]), 2.0),
                                    fill(poly(body) + ' ' + circle_path(light[0], light[1], 1.3), evenodd=True), fill(poly(lens))])


def side_attack():
    """The squad's needle coming out of the ring: whoever goes in."""
    (ax, ay), (bx, by) = pt(12, 13.4, 8.6, 38), pt(12, 13.4, 8.6, 322)
    ring = 'M%s %s A8.6 8.6 0 1 1 %s %s' % (f(ax), f(ay), f(bx), f(by))
    return write('side_attack', 24, [stroke(ring, 2.0), fill(poly([(12, 0.8), (15.9, 14.6), (12, 12.6), (8.1, 14.6)]))])


def shot_down():
    """Struck out: an operator out of the game, a destroyed drone or camera."""
    return write('hud_out', 24, [stroke('M3 3 L21 21 M21 3 L3 21', 2.6)])


# ------------------------------------------------------------------------------------------------
# floor plan of the test house, for the deploy card
# ------------------------------------------------------------------------------------------------
def refuge_plan():
    """The ground floor of the refuge (tools/rifugio/plan.py) with the station and the tower; the way in is the front door."""
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'rifugio'))
    import plan as P
    size = 96.0
    shapes = [P.HOUSE, P.WING_POLY, P.octagon(P.TOWER, 250)]
    xs, ys = [q[0] for s in shapes for q in s], [q[1] for s in shapes for q in s]
    scale = 84.0 / max(max(xs) - min(xs), max(ys) - min(ys))
    left = (size - (max(ys) - min(ys)) * scale) / 2
    top = (size - (max(xs) - min(xs)) * scale) / 2

    def at(x, y):
        return left + (y - min(ys)) * scale, top + (max(xs) - x) * scale

    rooms = [poly([at(*q) for q in P.ROOM[r[0]][3]]) for r in P.ROOMS if r[2] == 1]
    outline = [poly([at(*q) for q in s]) for s in shapes]
    door = at(P.LX, 1346)
    x, y = door[0], door[1] - 15
    return [write('plan_rifugio', size, [fill(' '.join(rooms), 0.18), stroke(' '.join(rooms), 0.9, 0.85), stroke(' '.join(outline), 2.4)]),
            write('plan_rifugio_entry', size, [fill(poly([(x, y + 13.4), (x + 6, y + 3.6), (x, y + 6), (x - 6, y + 3.6)]))])]


def party_slot():
    """An empty place of the party: dashed outline with the cut corner."""
    s = 36.0
    outline = poly([(0.5, 0.5), (s - 8.2, 0.5), (s - 0.5, 8.2), (s - 0.5, s - 0.5), (0.5, s - 0.5)])
    return write('slot_empty', 36, [stroke(outline, 1.0, 0.6, dash='3 2.6')])


def main():
    os.makedirs(OUT, exist_ok=True)
    made = [logo_mark(), wind_ring(), wind_needle(),
            role_breach(), role_recon(), role_assault(), role_support(), role_defense(),
            gear(), bell(), friends(), user(), plus(), check(), close(), chevron(), arrow(), lock(), clock(), signal(),
            target(), tag(), merit(), credit(), star(), info(), mouse(), display(), audio(), party_slot(),
            stance_stand(), stance_crouch(), stance_prone(), drone(), camera(), side_attack(), shot_down()]
    made += refuge_plan()
    print('%d SVG in %s' % (len(made), OUT))


if __name__ == '__main__':
    main()
