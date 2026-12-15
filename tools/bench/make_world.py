#!/usr/bin/env python3
"""Writes a large Tiled world for tools/bench: COUNT maps of WIDTH x HEIGHT tiles (16 px) in a square grid.

Each map has walls round the edge, a wall every 20 columns with a gap every 7 rows, 2% random wall tiles, a "Ground" layer of
one tile and 50 doors (solid objects). Usage: make_world.py COUNT WIDTH HEIGHT OUT_FOLDER (writes OUT_FOLDER/big.world).
"""
import base64, json, os, random, struct, sys, zlib


def png(w, h, pixels):
    """RGBA PNG from rows of (r, g, b, a)"""
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)
    rows = b"".join(b"\0" + b"".join(bytes(p) for p in row) for row in pixels)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


def main():
    count, width, height, out = int(sys.argv[1]), int(sys.argv[2]), int(sys.argv[3]), sys.argv[4]
    os.makedirs(out, exist_ok=True)
    rnd = random.Random(1)
    # tiles.png: two 16 px tiles, stone grey and grass green
    open(os.path.join(out, "tiles.png"), "wb").write(png(32, 16, [[(120, 120, 130, 255)] * 16 + [(60, 140, 70, 255)] * 16] * 16))
    side = int(count ** 0.5 + 0.999)
    maps = []
    for i in range(count):
        walls, ground = bytearray(), bytearray()
        for y in range(height):
            for x in range(width):
                wall = x in (0, width - 1) or y in (0, height - 1) or (x % 20 == 0 and y % 7 != 3) or rnd.random() < 0.02
                walls += struct.pack("<I", 1 if wall else 0)
                ground += struct.pack("<I", 2)

        def layer(name, data, lid):
            return {"id": lid, "name": name, "type": "tilelayer", "width": width, "height": height, "x": 0, "y": 0, "opacity": 1,
                    "visible": True, "encoding": "base64", "compression": "zlib", "data": base64.b64encode(zlib.compress(bytes(data))).decode()}
        doors = [{"id": k + 1, "name": "door", "type": "Door", "x": (k * 37 % width) * 16, "y": (k * 53 % height) * 16, "width": 32,
                  "height": 16, "properties": [{"name": "Collision", "type": "bool", "value": True}]} for k in range(50)]
        m = {"type": "map", "version": "1.10", "orientation": "orthogonal", "width": width, "height": height, "tilewidth": 16,
             "tileheight": 16, "infinite": False, "properties": [{"name": "section", "type": "string", "value": "s%d" % (i % 5)}],
             "layers": [layer("Ground", ground, 1), layer("Collision", walls, 2),
                        {"id": 3, "name": "Objects", "type": "objectgroup", "objects": doors, "x": 0, "y": 0, "opacity": 1, "visible": True}],
             "tilesets": [{"firstgid": 1, "name": "t", "tilewidth": 16, "tileheight": 16, "tilecount": 2, "columns": 2,
                           "image": "tiles.png", "imagewidth": 32, "imageheight": 16}]}
        name = "m%03d.tmj" % i
        json.dump(m, open(os.path.join(out, name), "w"))
        maps.append({"fileName": name, "x": i % side * width * 16, "y": i // side * height * 16, "width": width * 16, "height": height * 16})
    json.dump({"type": "world", "maps": maps}, open(os.path.join(out, "big.world"), "w"))


if __name__ == "__main__":
    main()
