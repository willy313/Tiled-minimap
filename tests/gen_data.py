#!/usr/bin/env python3
"""Writes the test world into tests/data/ (generated, not committed). Tiles are 8 px.

    d (-80,0)          | a (0,0) 20x10 castle           | b (160,0) 10x10 castle
                       | c (0,80) 20x5 caves (.tmj)     | e (160,80) 10x5, layer "Walls" only

a: walls round the edge, open at the right edge rows 4-5 (into b). A wall at column 10 with a door at row 5: object 5, named
   "door", class "Door", solid (bool property Collision = true). Object 6 (same property) covers tiles (2..3, 2..3); object 8
   only has class "Collision" and is not solid. Object 7 is a point of class "save" at (40,40); object 9 a chest (class
   "chest") on tile (8,2).
b: walls round the edge, open at the left edge rows 4-5. fill_color #FF112233.
"""
import base64, gzip, json, os, struct, zlib

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "data")
T = 8


def walls(w, h, openings=()):
    g = [[1 if x in (0, w - 1) or y in (0, h - 1) else 0 for x in range(w)] for y in range(h)]
    for (x, y) in openings:
        g[y][x] = 0
    return g


def raw(grid):
    return b"".join(struct.pack("<I", v) for row in grid for v in row)


def props_xml(props):
    if not props:
        return ""
    items = "".join(f'<property name="{n}" type="{t}" value="{v}"/>' for (n, t, v) in props)
    return f"<properties>{items}</properties>"


def tmx(grid, encoding, layer_name="Collision", props=(), objects=""):
    h, w = len(grid), len(grid[0])
    if encoding == "csv":
        data = '<data encoding="csv">\n' + ",\n".join(",".join(str(v) for v in row) for row in grid) + "\n</data>"
    elif encoding == "zlib":
        data = '<data encoding="base64" compression="zlib">' + base64.b64encode(zlib.compress(raw(grid))).decode() + "</data>"
    elif encoding == "gzip":
        data = '<data encoding="base64" compression="gzip">' + base64.b64encode(gzip.compress(raw(grid))).decode() + "</data>"
    else:
        data = '<data encoding="base64">' + base64.b64encode(raw(grid)).decode() + "</data>"
    return (f'<?xml version="1.0" encoding="UTF-8"?>\n<map version="1.10" orientation="orthogonal" width="{w}" height="{h}" '
            f'tilewidth="{T}" tileheight="{T}" infinite="0">{props_xml(props)}\n'
            f' <tileset firstgid="1" source="../../somewhere/else.tsx"/>\n'
            f' <layer id="1" name="{layer_name}" width="{w}" height="{h}">{data}</layer>\n'
            f' <layer id="2" name="Front" width="{w}" height="{h}"><data encoding="csv">{",".join(["7"] * (w * h))}</data></layer>\n'
            f'{objects}</map>\n')


def main():
    os.makedirs(OUT, exist_ok=True)

    a = walls(20, 10, [(19, 4), (19, 5)])
    for y in range(1, 9):
        a[y][10] = 1
    a[5][10] = 0  # the door's tile
    a_objects = (' <objectgroup id="3" name="Things" offsetx="0" offsety="0">\n'
                 '  <object id="5" name="door" class="Door" x="80" y="40" width="8" height="8">' + props_xml([("collision", "bool", "true")]) + '</object>\n'
                 '  <object id="6" x="16" y="16" width="16" height="16"><properties><property name="Collision" type="bool" value="true"/></properties></object>\n'
                 '  <object id="8" class="Collision" x="144" y="16" width="16" height="16"/>\n'
                 '  <object id="7" class="save" x="40" y="40"><point/></object>\n'
                 '  <object id="9" type="chest" x="64" y="16" width="8" height="8"/>\n'
                 ' </objectgroup>\n')
    open(os.path.join(OUT, "a.tmx"), "w").write(tmx(a, "csv", props=[("section", "string", "castle")], objects=a_objects))

    b = walls(10, 10, [(0, 4), (0, 5)])
    open(os.path.join(OUT, "b.tmx"), "w").write(tmx(b, "zlib", props=[("section", "string", "castle"), ("fill_color", "color", "#ff112233")]))

    d = walls(10, 10)
    open(os.path.join(OUT, "d.tmx"), "w").write(tmx(d, "gzip"))

    e = walls(10, 5)
    open(os.path.join(OUT, "e.tmx"), "w").write(tmx(e, "base64", layer_name="Walls"))

    # c: JSON map, collision layer inside a group (lower-case name), a solid polygon marked by property
    c = walls(20, 5)
    cj = {
        "type": "map", "width": 20, "height": 5, "tilewidth": T, "tileheight": T, "infinite": False,
        "properties": [{"name": "section", "type": "string", "value": "caves"}],
        "layers": [
            {"type": "group", "name": "Level", "layers": [
                {"type": "tilelayer", "name": "collision", "width": 20, "height": 5, "data": [v for row in c for v in row]}]},
            {"type": "objectgroup", "name": "Objects", "offsetx": 8, "objects": [
                {"id": 3, "x": 32, "y": 8, "width": 0, "height": 0, "polygon": [{"x": 0, "y": 0}, {"x": 24, "y": 0}, {"x": 24, "y": 16}, {"x": 0, "y": 16}],
                 "properties": [{"name": "Collision", "type": "bool", "value": True}]}]},
        ],
    }
    open(os.path.join(OUT, "c.tmj"), "w").write(json.dumps(cj))

    world = {"type": "world", "onlyShowAdjacentMaps": False, "maps": [
        {"fileName": "a.tmx", "x": 0, "y": 0, "width": 160, "height": 80},
        {"fileName": "b.tmx", "x": 160, "y": 0, "width": 80, "height": 80},
        {"fileName": "c.tmj", "x": 0, "y": 80, "width": 160, "height": 40},
        {"fileName": "d.tmx", "x": -80, "y": 0, "width": 80, "height": 80},
        {"fileName": "e.tmx", "x": 160, "y": 80},   # no size: read from the map
    ]}
    open(os.path.join(OUT, "test.world"), "w").write(json.dumps(world, indent=1))
    open(os.path.join(OUT, "empty.world"), "w").write('{"onlyShowAdjacentMaps": false, "type": "world"}')
    open(os.path.join(OUT, "zstd.tmx"), "w").write(tmx(walls(4, 4), "zlib").replace('compression="zlib"', 'compression="zstd"'))
    tiles_world()
    maze_world()


def png(w, h, pixels):
    """RGBA PNG from rows of (r, g, b, a)"""
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)
    rows = b"".join(b"\0" + b"".join(bytes(p) for p in row) for row in pixels)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


def tiles_world():
    """Tile colours (the "Tiled layers" map background), in tests/data/tiles/. Map tiles are 4 px.
    tiles.png: 2 x 2 tiles of 4 px, margin 1, spacing 1: 0 red, 1 green on its left half only, 2 blue, 3 transparent.
    ext.tsx / ext.tsj, a collection of images: tile 0 = dots.png (8 x 4: black left half, white right half, so two cells);
    tile 3 = the white half of dots.png; tile 4 = dots.png, animated, first frame tile 3; tile 5 = big.png (8 x 8 blue).
    t1.tmx (4 x 2): tiles.png inside the map (firstgid 1) + ext.tsx (firstgid 5); layers Ground, Top (in a group at opacity
    0.5), Hidden (not visible). t2.tmj (2 x 1): tiles.png (firstgid 1) and ext.tsj (firstgid 10); a hidden image layer Top.
    t3.tmx: a tileset whose image is missing. t4.tmx (6 x 3): image layers and big, animated and flipped tiles (see test_core)."""
    out = os.path.join(OUT, "tiles")
    os.makedirs(out, exist_ok=True)
    R, G, B, N, K, W = (255, 0, 0, 255), (0, 255, 0, 255), (0, 0, 255, 255), (0, 0, 0, 0), (0, 0, 0, 255), (255, 255, 255, 255)
    img = [[N] * 11 for _ in range(11)]
    for ty in range(2):
        for tx in range(2):
            for y in range(4):
                for x in range(4):
                    c = [R, G if x < 2 else N, B, N][ty * 2 + tx]
                    img[1 + ty * 5 + y][1 + tx * 5 + x] = c
    open(os.path.join(out, "tiles.png"), "wb").write(png(11, 11, img))
    open(os.path.join(out, "dots.png"), "wb").write(png(8, 4, [[K] * 4 + [W] * 4 for _ in range(4)]))
    open(os.path.join(out, "big.png"), "wb").write(png(8, 8, [[B] * 8 for _ in range(8)]))
    open(os.path.join(out, "sky.png"), "wb").write(png(4, 4, [[G] * 4 for _ in range(4)]))
    open(os.path.join(out, "half.png"), "wb").write(png(2, 4, [[R] * 2 for _ in range(4)]))
    open(os.path.join(out, "ext.tsx"), "w").write(
        '<?xml version="1.0" encoding="UTF-8"?>\n<tileset version="1.10" name="ext" tilewidth="8" tileheight="8" tilecount="4" columns="0">\n'
        ' <tile id="0"><image source="dots.png" width="8" height="4"/></tile>\n'
        ' <tile id="3" x="4" y="0" width="4" height="4"><image source="dots.png" width="8" height="4"/></tile>\n'
        ' <tile id="4"><image source="dots.png" width="8" height="4"/><animation><frame tileid="3" duration="100"/><frame tileid="0" duration="100"/></animation></tile>\n'
        ' <tile id="5"><image source="big.png" width="8" height="8"/></tile>\n</tileset>\n')
    json.dump({"type": "tileset", "name": "ext", "tilewidth": 8, "tileheight": 8, "columns": 0, "tiles": [
        {"id": 0, "image": "dots.png"}, {"id": 3, "image": "dots.png", "x": 4, "y": 0, "width": 4, "height": 4},
        {"id": 4, "image": "dots.png", "animation": [{"tileid": 3, "duration": 100}]}, {"id": 5, "image": "big.png"}]},
        open(os.path.join(out, "ext.tsj"), "w"))
    embedded = ('<tileset firstgid="1" name="tiles" tilewidth="4" tileheight="4" spacing="1" margin="1" tilecount="4" columns="2">'
                '<image source="tiles.png" width="11" height="11"/></tileset>')
    flipped = 0x80000001
    open(os.path.join(out, "t1.tmx"), "w").write(
        '<?xml version="1.0" encoding="UTF-8"?>\n<map version="1.10" orientation="orthogonal" width="4" height="2" tilewidth="4" tileheight="4" infinite="0">\n'
        f' {embedded}\n <tileset firstgid="5" source="ext.tsx"/>\n'
        f' <layer id="1" name="Ground" width="4" height="2"><data encoding="csv">1,2,3,4,\n5,0,{flipped},0</data></layer>\n'
        ' <group id="4" name="Group" opacity="0.5"><layer id="2" name="Top" width="4" height="2"><data encoding="csv">0,0,0,0,\n0,0,0,1</data></layer></group>\n'
        ' <layer id="3" name="Hidden" width="4" height="2" visible="0"><data encoding="csv">3,0,0,0,\n0,0,0,0</data></layer>\n</map>\n')
    json.dump({"type": "map", "width": 2, "height": 1, "tilewidth": 4, "tileheight": 4, "infinite": False,
               "tilesets": [{"firstgid": 1, "name": "tiles", "tilewidth": 4, "tileheight": 4, "spacing": 1, "margin": 1, "tilecount": 4,
                             "columns": 2, "image": "tiles.png", "imagewidth": 11, "imageheight": 11},
                            {"firstgid": 10, "source": "ext.tsj"}],
               "layers": [{"type": "tilelayer", "name": "Ground", "width": 2, "height": 1, "data": [3, 14]},
                          {"type": "imagelayer", "name": "Top", "image": "sky.png", "repeatx": True, "visible": False}]},
              open(os.path.join(out, "t2.tmj"), "w"))
    # t3: uses a tileset whose image is missing
    open(os.path.join(out, "t3.tmx"), "w").write(
        '<?xml version="1.0" encoding="UTF-8"?>\n<map version="1.10" orientation="orthogonal" width="1" height="1" tilewidth="4" tileheight="4" infinite="0">\n'
        ' <tileset firstgid="1" name="gone" tilewidth="4" tileheight="4" tilecount="1" columns="1"><image source="missing.png" width="4" height="4"/></tileset>\n'
        ' <layer id="1" name="Ground" width="1" height="1"><data encoding="csv">1</data></layer>\n</map>\n')
    # t4 (6 x 3): image layer Sky (green, repeated across row 1), tile layer Things, image layer Overlay (red on the right
    # half of cell (0,0)). Things: (0,2) ext 3 (white); (1,2) ext 5 (8 x 8 blue: cells (1..2, 1..2)); (4,0) ext 4 (animated:
    # white); (4,2) ext 0 flipped left-right (white, black); (5,0) a grid-sized 8 x 8 tile (blue, one cell).
    things = [0] * 18
    things[2 * 6 + 0] = 5 + 3
    things[2 * 6 + 1] = 5 + 5
    things[0 * 6 + 4] = 5 + 4
    things[2 * 6 + 4] = 0x80000000 | 5
    things[0 * 6 + 5] = 20
    open(os.path.join(out, "t4.tmx"), "w").write(
        '<?xml version="1.0" encoding="UTF-8"?>\n<map version="1.10" orientation="orthogonal" width="6" height="3" tilewidth="4" tileheight="4" infinite="0">\n'
        f' {embedded}\n <tileset firstgid="5" source="ext.tsx"/>\n'
        ' <tileset firstgid="20" name="grid" tilewidth="8" tileheight="8" tilecount="1" columns="1" tilerendersize="grid"><image source="big.png" width="8" height="8"/></tileset>\n'
        ' <imagelayer id="1" name="Sky" offsety="4" repeatx="1"><image source="sky.png" width="4" height="4"/></imagelayer>\n'
        f' <layer id="2" name="Things" width="6" height="3"><data encoding="csv">{",".join(str(v) for v in things)}</data></layer>\n'
        ' <imagelayer id="3" name="Overlay" offsetx="2"><image source="half.png" width="2" height="4"/></imagelayer>\n</map>\n')
    json.dump({"type": "world", "maps": [{"fileName": "t1.tmx", "x": 0, "y": 0, "width": 16, "height": 8},
                                         {"fileName": "t2.tmj", "x": 0, "y": 8, "width": 8, "height": 4},
                                         {"fileName": "t3.tmx", "x": 16, "y": 0, "width": 4, "height": 4},
                                         {"fileName": "t4.tmx", "x": 100, "y": 0, "width": 24, "height": 12}]},
              open(os.path.join(out, "tiles.world"), "w"))



def maze_world():
    """data/maze/: six maps of random walls (the same every run) in a 3 x 2 grid with gaps, for the drawing tests.

    tiles8.png, tiles16.png: 2 x 2 tiles (red, green, blue, half see-through white). Each map has a "Ground" layer of random tiles
    and a "Collision" layer (its walls, also drawn); maps 2 and 5 use 16 px tiles. Walls have openings; every map has doors,
    solid objects with ids 1..4 on wall tiles of its middle column.
    """
    import random
    rnd = random.Random(7)
    out = os.path.join(OUT, "maze")
    os.makedirs(out, exist_ok=True)
    colours = [(255, 0, 0, 255), (0, 255, 0, 255), (0, 0, 255, 255), (255, 255, 255, 128)]
    for t in (8, 16):
        img = [[colours[(y // t) * 2 + x // t] for x in range(2 * t)] for y in range(2 * t)]
        open(os.path.join(out, f"tiles{t}.png"), "wb").write(png(2 * t, 2 * t, img))
    maps = []
    for i in range(6):
        t = 16 if i in (2, 5) else 8
        w, h = (30, 20) if t == 8 else (15, 10)
        grid = walls(w, h, [(0, h // 2), (w - 1, h // 2), (w // 2, 0), (w // 2, h - 1)])
        for _ in range(w * h // 6):
            grid[rnd.randrange(1, h - 1)][rnd.randrange(1, w - 1)] = 1
        doors = ""
        for d in range(1, 5):
            y = d * (h - 1) // 5
            grid[y][w // 2] = 1
            # door 4 is off the tile grid: it covers the centres of tiles (w/2, y) and (w/2 + 1, y)
            x, size = (w // 2 * t - t / 4, t * 1.85) if d == 4 else (w // 2 * t, t)
            doors += (f'  <object id="{d}" name="door" x="{x}" y="{y * t}" width="{size}" height="{t}">'
                      + props_xml([("Collision", "bool", "true")]) + '</object>\n')
        ground = [[rnd.randrange(1, 5) for _ in range(w)] for _ in range(h)]
        csv = lambda g: ",".join(str(v) for row in g for v in row)
        open(os.path.join(out, f"m{i}.tmx"), "w").write(
            f'<?xml version="1.0" encoding="UTF-8"?>\n<map version="1.10" orientation="orthogonal" width="{w}" height="{h}" '
            f'tilewidth="{t}" tileheight="{t}" infinite="0">\n'
            f' <tileset firstgid="1" name="t" tilewidth="{t}" tileheight="{t}" tilecount="4" columns="2"><image source="tiles{t}.png" width="{2 * t}" height="{2 * t}"/></tileset>\n'
            f' <layer id="1" name="Ground" width="{w}" height="{h}"><data encoding="csv">{csv(ground)}</data></layer>\n'
            f' <layer id="2" name="Collision" width="{w}" height="{h}"><data encoding="csv">{csv([[v * 3 for v in row] for row in grid])}</data></layer>\n'
            f' <objectgroup id="3" name="Doors">\n{doors} </objectgroup>\n</map>\n')
        maps.append({"fileName": f"m{i}.tmx", "x": (i % 3) * 260, "y": (i // 3) * 180, "width": w * t, "height": h * t})
    json.dump({"type": "world", "maps": maps}, open(os.path.join(out, "maze.world"), "w"))


if __name__ == "__main__":
    main()
