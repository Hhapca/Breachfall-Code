"""Draws the three storeys of the refuge from plan.py into one SVG (docs/rifugio_pianta.svg) and checks the plan.
    python tools/rifugio/draw_plan.py
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import plan as P

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..'))
K = 0.155
X0, X1, YA, YB = -420.0, 2120.0, -420.0, 4000.0


def inside(poly, x, y):
    r = False
    for i in range(len(poly)):
        (ax, ay), (bx, by) = poly[i], poly[i - 1]
        if (ay > y) != (by > y) and x < (bx - ax) * (y - ay) / (by - ay) + ax:
            r = not r
    return r


def check():
    bad = []
    rooms = P.ROOM
    for a, b in P.SITES:
        for r in (a, b):
            if r not in rooms:
                bad.append('site room ' + r)
            if r not in [q[0] for q in P.BOMBS]:
                bad.append('no bomb in ' + r)
            if r not in P.DEFENDERS:
                bad.append('no defenders in ' + r)
    for r in P.ROOMS:
        if r[4] and r[0] not in P.DEFENDERS:
            bad.append('objective without defenders ' + r[0])
    for room, p, _ in P.BOMBS:
        if not inside(rooms[room][3], *p):
            bad.append('bomb outside ' + room)
    for room, places in P.DEFENDERS.items():
        for q in places:
            if not inside(rooms[room][3], q[0], q[1]):
                bad.append('defender outside ' + room)
    for s, r, up, down, hatch in P.FLAT:
        for room in (up, down):
            for x in (r[0], r[1]):
                for y in (r[2], r[3]):
                    if not inside(rooms[room][3], x, y):
                        bad.append('panel %s over %s sticks out of %s' % (r, down, room))
    for s, axis, c, a0, a1, ra, rb, soft, ops in P.WALLS:
        for o in ops:
            if o[0] - o[1] / 2 < a0 + 5 or o[0] + o[1] / 2 > a1 - 5:
                bad.append('opening %s out of its wall %s %s' % (o, ra, rb))
    return bad


def main():
    out = []
    w, h = (YB - YA) * K, (X1 - X0) * K
    for s in (0, 1, 2):
        oy = 40 + s * (h + 50)

        def at(p):
            return 20 + (p[1] - YA) * K, oy + (X1 - p[0]) * K

        def poly(pts, fill, stroke='#223', width=1.0, extra=''):
            out.append('<polygon points="%s" fill="%s" stroke="%s" stroke-width="%s" %s/>' % (' '.join('%.1f,%.1f' % at(p) for p in pts), fill, stroke, width, extra))

        out.append('<text x="20" y="%.0f" font-size="17" font-weight="700" fill="#123">%s</text>' % (oy - 10, P.FLOORS[s]))
        poly(P.rect(0, P.LX, 0, P.LY), '#8d8378')
        poly(P.octagon(P.TOWER, P.TOWER_OUT), '#8d8378')
        poly(P.WING_POLY, '#8d8378')
        site = [r for a in P.SITES for r in a]
        for rid, name, storey, outline, objective in P.ROOMS:
            if storey == s:
                poly(outline, '#cfe3f2' if rid in site else '#efe9df' if rid not in ('TERRAZZA', 'BALCONE') else '#dfe8ee', '#556', 0.6)
        if s == 2:
            v = P.VOID
            poly(P.rect(v[0], v[1], v[2], v[3]), '#ffffff', '#556', 0.6, 'stroke-dasharray="4 3"')
        for st, axis, c, a0, a1, ra, rb, soft, ops in P.WALLS:
            if st != s:
                continue
            t = 6
            cuts = sorted((o[0] - o[1] / 2, o[0] + o[1] / 2) for o in ops)
            cursor = a0
            for c0, c1 in cuts + [(a1, a1)]:
                q = P.rect(cursor, c0, c - t, c + t) if axis == 'x' else P.rect(c - t, c + t, cursor, c0)
                poly(q, '#d98f3f' if soft else '#3b3a3a', 'none')
                cursor = c1
        for side, st, room, c, wd, lo, hi, kind in P.OPENINGS:
            if st != s:
                continue
            col = {'win': '#35a7e0', 'pane': '#9fd6f0', 'door': '#e05a35', 'shutter': '#e05a35', 'hole': '#111'}.get(kind, '#fff')
            a0, a1 = c - wd / 2, c + wd / 2
            q = {'S': P.rect(0, 40, a0, a1), 'N': P.rect(P.LX - 40, P.LX, a0, a1), 'W': P.rect(a0, a1, 0, 40), 'E': P.rect(a0, a1, P.LY - 40, P.LY)}[side]
            poly(q, col, 'none')
        for side, st, c, wd, lo, hi, kind in P.WING_OPENINGS:
            if st == s:
                a0, a1 = c - wd / 2, c + wd / 2
                q = {'S': [(a0, 390), (a1, 390), (a1, 420), (a0, 420)], 'N': [(a0, -390), (a1, -390), (a1, -420), (a0, -420)],
                     'X': [(1270, a0), (1270, a1), (1300, a1), (1300, a0)]}[side]
                poly([P.wing(*p) for p in q], {'win': '#35a7e0', 'door': '#e05a35'}.get(kind, '#fff'), 'none')
        for st, r, up, down, hatch in P.FLAT:
            if st == s:
                poly(P.rect(*r), '#f4c542' if hatch else 'none', '#a67c00', 1.2, '' if hatch else 'stroke-dasharray="3 2"')
        cx, cy = at(P.CHIMNEY[:2])
        out.append('<circle cx="%.1f" cy="%.1f" r="%.1f" fill="#5b5550"/>' % (cx, cy, P.CHIMNEY[2] * K))
        for room, p, _ in P.BOMBS:
            if P.ROOM[room][2] == s:
                cx, cy = at(p)
                out.append('<circle cx="%.1f" cy="%.1f" r="5" fill="#c0392b"/>' % (cx, cy))
        for rid, name, storey, outline, objective in P.ROOMS:
            if storey == s:
                cx, cy = at((sum(p[0] for p in outline) / len(outline), sum(p[1] for p in outline) / len(outline)))
                out.append('<text x="%.1f" y="%.1f" font-size="8.5" text-anchor="middle" fill="#122">%s</text>' % (cx, cy + 3, name))
    H = 40 + 3 * (h + 50)
    svg = ('<svg xmlns="http://www.w3.org/2000/svg" width="%.0f" height="%.0f" font-family="Segoe UI, Arial"><rect width="100%%" height="100%%" fill="#f8fafb"/>%s</svg>'
           % (w + 40, H, '\n'.join(out)))
    path = os.path.join(ROOT, 'docs', 'rifugio_pianta.svg')
    open(path, 'w', encoding='utf-8').write(svg)
    bad = check()
    print('\n'.join(bad) if bad else 'plan ok')
    print(path)
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
