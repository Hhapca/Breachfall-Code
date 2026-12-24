"""Camouflage swatches for the menu, drawn here from scratch: angular shards with edges at 45 degrees, the
angle of the cut corners of the interface, over a ripstop weave.

Each colour layer is a Voronoi pattern measured along the axes and the diagonals (octagonal distance): its
borders come out straight and angular instead of blob-like. Written as PNG without any library.

Run:  python -I tools/ui/make_camo.py      (writes assets_src/ui/T_UI_Camo_<name>.png, imported by
      tools/unreal/build_lobby.py)
"""
import os
import random
import struct
import zlib

OUT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'assets_src', 'ui'))
WIDTH, HEIGHT = 184, 112  # twice the size of the tile: sharp on 4K screens too
SUPER = 3                 # samples per pixel and axis

# name: seed, base colour, then (colour, cells across the width, share of cells painted) from back to front
CAMOS = {
    'Ardesia': (41, (0x4A, 0x56, 0x61), [((0x6C, 0x79, 0x85), 7, 0.34), ((0x2B, 0x34, 0x3D), 8, 0.36),
                                         ((0x1B, 0x22, 0x2A), 12, 0.22), ((0x8E, 0x9C, 0xA8), 17, 0.09)]),
}


def octagonal(dx, dy):
    dx, dy = abs(dx), abs(dy)
    return max(dx, dy, 0.7071 * (dx + dy))


def layer(rng, cells):
    """Jittered seeds on a grid, stretched sideways like most woven patterns."""
    size = WIDTH / cells
    cols, rows = cells + 4, int(HEIGHT / size * 1.5) + 4
    seeds = {}
    for j in range(rows):
        for i in range(cols):
            seeds[(i, j)] = ((i - 1.5 + rng.uniform(0.05, 0.95)) * size, (j - 1.5 + rng.uniform(0.05, 0.95)) * size / 1.5, rng.random())
    return size, seeds


def sample(size, seeds, x, y):
    ci, cj = int(x / size + 1.5), int(y * 1.5 / size + 1.5)
    best, value = 1e9, 0.0
    for j in range(cj - 2, cj + 3):
        for i in range(ci - 2, ci + 3):
            s = seeds.get((i, j))
            if s:
                d = octagonal((x - s[0]) * 0.75, y - s[1])
                if d < best:
                    best, value = d, s[2]
    return value


def weave(px, py):
    """Ripstop cloth: fine threads and a thicker one every 12 pixels."""
    v = 1.0 + (0.018 if (px + py) % 2 else -0.018)
    if px % 12 == 0 or py % 12 == 0:
        v += 0.05
    return v


def make(name):
    seed, base, specs = CAMOS[name]
    rng = random.Random(seed)
    layers = [(colour, share, layer(rng, cells)) for colour, cells, share in specs]
    rows = []
    for py in range(HEIGHT):
        row = bytearray([0])
        for px in range(WIDTH):
            total = [0.0, 0.0, 0.0]
            for sy in range(SUPER):
                for sx in range(SUPER):
                    x, y = px + (sx + 0.5) / SUPER, py + (sy + 0.5) / SUPER
                    colour = base
                    for c, share, (size, seeds) in layers:
                        if sample(size, seeds, x, y) < share:
                            colour = c
                    for k in range(3):
                        total[k] += colour[k]
            light = weave(px, py) / (SUPER * SUPER)
            row += bytes(max(0, min(255, int(round(v * light)))) for v in total)
        rows.append(bytes(row))

    def chunk(kind, data):
        return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data))

    path = os.path.join(OUT, 'T_UI_Camo_%s.png' % name)
    with open(path, 'wb') as out:
        out.write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', WIDTH, HEIGHT, 8, 2, 0, 0, 0))
                  + chunk(b'IDAT', zlib.compress(b''.join(rows), 9)) + chunk(b'IEND', b''))
    return path


if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True)
    for camo in CAMOS:
        print(make(camo))
