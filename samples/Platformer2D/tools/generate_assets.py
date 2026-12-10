#!/usr/bin/env python3
"""Generate the Platformer2D sample content deterministically.

Outputs (under samples/Platformer2D/assets/platformer/):
  levels/tiles.png, levels/level1.json, levels/level2.json  Tiled 1.10 JSON maps
  sprites.png                                               character/object atlas
  sfx/*.wav, music.ogg                                      synthesized audio

The levels are authored as ASCII layouts below and emitted in Tiled's JSON map
format (orthogonal, embedded tileset, CSV-style array data, rectangle objects),
so they open and can be edited in the Tiled editor. All art and audio are
original and generated procedurally by this script. Re-running it reproduces
byte-identical PNG/WAV/JSON files; music.ogg depends on the local ffmpeg/libvorbis
build and is committed as generated.

Usage: python3 samples/Platformer2D/tools/generate_assets.py [--no-music]
"""
import json
import math
import pathlib
import random
import shutil
import struct
import subprocess
import sys
import tempfile
import wave
import zlib

ROOT = pathlib.Path(__file__).resolve().parents[1] / "assets" / "platformer"
TILE = 16

# ---------------------------------------------------------------------------
# PNG writer (RGBA8, no external dependencies)
# ---------------------------------------------------------------------------


def write_png(path, width, height, pixels):
    raw = bytearray()
    for y in range(height):
        raw.append(0)
        for x in range(width):
            raw.extend(pixels[y * width + x])

    def chunk(tag, data):
        body = tag + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(bytes(raw), 9))
    png += chunk(b"IEND", b"")
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(png)


class Canvas:
    def __init__(self, width, height):
        self.width = width
        self.height = height
        self.pixels = [(0, 0, 0, 0)] * (width * height)

    def put(self, x, y, color):
        if 0 <= x < self.width and 0 <= y < self.height:
            self.pixels[y * self.width + x] = color

    def rect(self, x, y, w, h, color):
        for yy in range(y, y + h):
            for xx in range(x, x + w):
                self.put(xx, yy, color)

    def disc(self, cx, cy, rx, ry, color):
        for yy in range(int(cy - ry) - 1, int(cy + ry) + 2):
            for xx in range(int(cx - rx) - 1, int(cx + rx) + 2):
                dx = (xx + 0.5 - cx) / max(rx, 0.01)
                dy = (yy + 0.5 - cy) / max(ry, 0.01)
                if dx * dx + dy * dy <= 1.0:
                    self.put(xx, yy, color)

    def save(self, path):
        write_png(path, self.width, self.height, self.pixels)


def shade(color, factor):
    r, g, b, a = color
    return (min(255, int(r * factor)), min(255, int(g * factor)), min(255, int(b * factor)), a)


# ---------------------------------------------------------------------------
# Tileset: 8 columns x 2 rows of 16x16 tiles. Tile ids are 1-based (Tiled gid).
# ---------------------------------------------------------------------------
GRASS, DIRT, STONE, PLANK, SPIKES, BUSH, FLOWER, ROCK, DIRT2, BRICK = range(1, 11)


def tileset():
    canvas = Canvas(8 * TILE, 2 * TILE)
    rng = random.Random(7)

    def origin(tile):
        index = tile - 1
        return (index % 8) * TILE, (index // 8) * TILE

    dirt = (122, 84, 52, 255)
    ox, oy = origin(GRASS)
    canvas.rect(ox, oy, TILE, TILE, dirt)
    canvas.rect(ox, oy, TILE, 5, (86, 170, 72, 255))
    for x in range(TILE):
        canvas.put(ox + x, oy + 5 + (x * 7 % 3 == 0), (64, 140, 56, 255))
        canvas.put(ox + x, oy, (128, 206, 98, 255))
    for _ in range(6):
        canvas.put(ox + rng.randrange(TILE), oy + 7 + rng.randrange(8), shade(dirt, 0.8))

    for tile, base in ((DIRT, dirt), (DIRT2, shade(dirt, 0.85))):
        ox, oy = origin(tile)
        canvas.rect(ox, oy, TILE, TILE, base)
        for _ in range(9):
            canvas.put(ox + rng.randrange(TILE), oy + rng.randrange(TILE), shade(base, 0.78))
        for _ in range(4):
            canvas.put(ox + rng.randrange(TILE), oy + rng.randrange(TILE), shade(base, 1.15))

    ox, oy = origin(STONE)
    stone = (132, 136, 150, 255)
    canvas.rect(ox, oy, TILE, TILE, stone)
    canvas.rect(ox, oy, TILE, 1, shade(stone, 1.25))
    canvas.rect(ox, oy, 1, TILE, shade(stone, 1.15))
    canvas.rect(ox, oy + TILE - 1, TILE, 1, shade(stone, 0.6))
    canvas.rect(ox + TILE - 1, oy, 1, TILE, shade(stone, 0.7))
    canvas.rect(ox + 4, oy + 5, 3, 2, shade(stone, 0.8))
    canvas.rect(ox + 10, oy + 10, 2, 2, shade(stone, 0.82))

    ox, oy = origin(BRICK)
    brick = (168, 82, 64, 255)
    canvas.rect(ox, oy, TILE, TILE, (92, 60, 52, 255))
    for row in range(4):
        offset = 0 if row % 2 == 0 else 4
        for col in range(-1, 3):
            canvas.rect(ox + col * 8 + offset + 1, oy + row * 4 + 1, 6, 2, brick)

    ox, oy = origin(PLANK)
    wood = (176, 124, 70, 255)
    canvas.rect(ox, oy, TILE, 5, wood)
    canvas.rect(ox, oy, TILE, 1, shade(wood, 1.3))
    canvas.rect(ox, oy + 4, TILE, 1, shade(wood, 0.6))
    canvas.rect(ox + 2, oy + 5, 2, 3, shade(wood, 0.7))
    canvas.rect(ox + 12, oy + 5, 2, 3, shade(wood, 0.7))

    ox, oy = origin(SPIKES)
    metal = (210, 214, 226, 255)
    for spike in range(4):
        base = ox + spike * 4
        for row in range(8):
            half = row // 2
            for x in range(2 - half, 2 + half):
                if 0 <= spike * 4 + x < TILE:  # never draw into neighbouring tiles
                    canvas.put(base + x, oy + 8 + row, metal if x < 2 else shade(metal, 0.7))
    canvas.rect(ox, oy + 15, TILE, 1, shade(metal, 0.5))

    ox, oy = origin(BUSH)
    leaf = (60, 150, 70, 255)
    canvas.disc(ox + 5, oy + 12, 5, 4, shade(leaf, 0.85))
    canvas.disc(ox + 11, oy + 11, 5, 5, leaf)
    canvas.disc(ox + 8, oy + 9, 4, 4, shade(leaf, 1.15))

    ox, oy = origin(FLOWER)
    canvas.rect(ox + 7, oy + 9, 1, 7, (70, 140, 60, 255))
    canvas.disc(ox + 7.5, oy + 8, 2.5, 2.5, (240, 120, 170, 255))
    canvas.put(ox + 7, oy + 8, (255, 230, 120, 255))
    canvas.rect(ox + 3, oy + 12, 1, 4, (70, 140, 60, 255))
    canvas.disc(ox + 3.5, oy + 11, 1.6, 1.6, (250, 220, 90, 255))

    ox, oy = origin(ROCK)
    canvas.disc(ox + 8, oy + 13, 6, 3.5, (120, 120, 128, 255))
    canvas.disc(ox + 7, oy + 12, 4, 2, (150, 150, 160, 255))

    canvas.save(ROOT / "levels" / "tiles.png")


# ---------------------------------------------------------------------------
# Sprite atlas: 8 columns x 4 rows of 16x16 cells (goal banner is 16x48).
# Cell layout is mirrored by PlatformerGame.cpp (kAtlas* constants).
# ---------------------------------------------------------------------------


def sprites():
    canvas = Canvas(8 * TILE, 4 * TILE)
    body = (248, 214, 128, 255)
    outline = (70, 44, 36, 255)
    eye = (40, 30, 40, 255)
    lantern = (255, 196, 64, 255)

    def player(cell_x, cell_y, bob=0, legs=(0, 0), squash=0, arm_up=False, hurt=False):
        ox, oy = cell_x * TILE, cell_y * TILE
        tint = (236, 120, 110, 255) if hurt else body
        canvas.disc(ox + 8, oy + 8 + bob + squash * 0.5, 5.5, 5.5 - squash, outline)
        canvas.disc(ox + 8, oy + 8 + bob + squash * 0.5, 4.5, 4.5 - squash, tint)
        canvas.rect(ox + 6, oy + 2 + bob, 4, 2, (120, 190, 110, 255))  # leaf hat
        canvas.put(ox + 9, oy + 1 + bob, (120, 190, 110, 255))
        if hurt:
            canvas.rect(ox + 9, oy + 7 + bob, 1, 1, eye)
            canvas.rect(ox + 11, oy + 7 + bob, 1, 1, eye)
        else:
            canvas.rect(ox + 9, oy + 7 + bob, 1, 2, eye)
            canvas.rect(ox + 11, oy + 7 + bob, 1, 2, eye)
        canvas.rect(ox + 5 + legs[0], oy + 13, 2, 3, outline)
        canvas.rect(ox + 9 + legs[1], oy + 13, 2, 3, outline)
        lx, ly = (ox + 13, oy + 4 + bob) if arm_up else (ox + 13, oy + 9 + bob)
        canvas.rect(lx, ly - 1, 3, 1, outline)
        canvas.rect(lx, ly, 3, 3, lantern)
        canvas.put(lx + 1, ly + 1, (255, 250, 220, 255))

    player(0, 0, bob=0)
    player(1, 0, bob=1)
    player(2, 0, legs=(-1, 1))
    player(3, 0, legs=(0, 0), bob=-1)
    player(4, 0, legs=(1, -1))
    player(5, 0, legs=(0, 0), bob=-1)
    player(6, 0, legs=(-1, 1), arm_up=True, bob=-1)
    player(0, 1, legs=(1, -1), arm_up=True)
    player(1, 1, hurt=True, squash=1)

    moss = (96, 164, 74, 255)
    for frame in range(2):
        ox, oy = (2 + frame) * TILE, TILE
        canvas.disc(ox + 8, oy + 10 + frame * 0.5, 7, 5.5 - frame * 0.5, (40, 70, 36, 255))
        canvas.disc(ox + 8, oy + 10 + frame * 0.5, 6, 4.5 - frame * 0.5, moss)
        canvas.rect(ox + 4, oy + 8, 2, 2, (250, 250, 240, 255))
        canvas.rect(ox + 10, oy + 8, 2, 2, (250, 250, 240, 255))
        canvas.put(ox + 4 + frame, oy + 9, eye)
        canvas.put(ox + 10 + frame, oy + 9, eye)
        canvas.rect(ox + 3 + frame * 2, oy + 15, 3, 1, (40, 70, 36, 255))
        canvas.rect(ox + 10 - frame * 2, oy + 15, 3, 1, (40, 70, 36, 255))
    ox, oy = 4 * TILE, TILE
    canvas.disc(ox + 8, oy + 14, 7, 2, (40, 70, 36, 255))
    canvas.disc(ox + 8, oy + 14, 6, 1.4, moss)

    ember = (255, 186, 48, 255)
    for frame, half in enumerate((4.5, 3.2, 1.0, 3.2)):
        ox, oy = (frame % 4) * TILE, 2 * TILE
        canvas.disc(ox + 8, oy + 8, half + 1, 5.5, (150, 90, 20, 255))
        canvas.disc(ox + 8, oy + 8, half, 4.5, ember)
        if half > 2:
            canvas.rect(ox + 7, oy + 5, 1, 3, (255, 240, 180, 255))

    for frame, lit in enumerate((False, True)):
        ox, oy = (4 + frame) * TILE, 2 * TILE
        canvas.rect(ox + 7, oy + 4, 2, 12, (96, 70, 50, 255))
        canvas.rect(ox + 4, oy + 3, 8, 1, (96, 70, 50, 255))
        glow = (255, 210, 90, 255) if lit else (70, 70, 80, 255)
        canvas.rect(ox + 3, oy + 4, 3, 4, (50, 40, 40, 255))
        canvas.rect(ox + 3, oy + 5, 3, 2, glow)
        if lit:
            canvas.put(ox + 4, oy + 5, (255, 250, 230, 255))

    ox, oy = 7 * TILE, 0
    canvas.rect(ox + 2, oy + 2, 2, 46, (90, 80, 90, 255))
    for row in range(14):
        width = 11 - abs(row - 7) // 2
        color = (100, 170, 240, 255) if row % 4 < 2 else (240, 240, 250, 255)
        canvas.rect(ox + 4, oy + 3 + row, width, 1, color)
    canvas.disc(ox + 3, oy + 2, 2, 2, (255, 210, 90, 255))

    # Flat white texel used for UI-free effects (particles) at the bottom-right.
    canvas.rect(8 * TILE - 2, 4 * TILE - 2, 2, 2, (255, 255, 255, 255))
    canvas.save(ROOT / "sprites.png")


# ---------------------------------------------------------------------------
# Levels
# ---------------------------------------------------------------------------
# Levels are described as explicit feature placements on a 14-row grid (row 11
# is the walking surface; rows 12-13 are fill). Characters: G grass, D dirt,
# B stone, R brick (solid); = one-way plank; ^ spikes (hazard); C ember coin;
# E mossling enemy; K checkpoint post; F goal banner (3 tiles tall); S spawn;
# b/f/r bush/flower/rock decoration. validate() rejects unreachable layouts.

HEIGHT = 14
SURFACE = 11


class Grid:
    def __init__(self, width):
        self.width = width
        self.rows = [["."] * width for _ in range(HEIGHT)]

    def set(self, x, y, ch):
        if not (0 <= x < self.width and 0 <= y < HEIGHT):
            raise ValueError(f"({x},{y}) outside the level")
        self.rows[y][x] = ch

    def ground(self, top_tile, fill_tile, gaps):
        holes = set()
        for start, length in gaps:
            holes.update(range(start, start + length))
        for x in range(self.width):
            if x in holes:
                continue
            self.set(x, SURFACE, top_tile)
            for y in range(SURFACE + 1, HEIGHT):
                self.set(x, y, fill_tile)

    def column(self, x, height, tile):
        for y in range(SURFACE - height, SURFACE):
            self.set(x, y, tile)

    def pyramid(self, x, heights, tile):
        for offset, height in enumerate(heights):
            self.column(x + offset, height, tile)

    def plank(self, x, y, length):
        for i in range(length):
            self.set(x + i, y, "=")

    def many(self, ch, y, xs):
        for x in xs:
            self.set(x, y, ch)

    def lines(self):
        return ["".join(row) for row in self.rows]


def level1():
    g = Grid(160)
    g.ground("G", "D", gaps=[(34, 3), (70, 3), (108, 4)])
    g.set(3, 10, "S")
    g.many("b", 10, [7, 57, 136])
    g.many("f", 10, [19, 80])
    g.many("r", 10, [31, 102])
    g.pyramid(15, [1, 2], "B")
    g.many("C", 10, [10, 12, 22, 40, 42, 44, 66, 68, 113, 115])
    g.many("C", 9, [34, 35, 36, 70, 71, 72])
    g.set(26, 10, "E")
    g.set(48, 10, "E")
    g.plank(51, 8, 5)
    g.many("C", 7, [52, 54])
    g.set(61, 10, "K")
    g.pyramid(84, [1, 2, 3, 2, 1], "B")
    g.set(86, 7, "C")
    g.many("^", 10, [92, 93])
    g.set(97, 10, "E")
    g.many("C", 9, [108, 109, 110, 111])
    g.pyramid(118, [3, 3], "B")
    g.set(124, 10, "E")
    g.pyramid(127, [1, 2, 3, 4, 5, 4, 3, 2, 1], "B")
    g.many("C", 5, [130, 131, 132])
    g.set(142, 10, "E")
    g.many("C", 10, [146, 147])
    g.set(152, 10, "F")
    return g


def level2():
    g = Grid(180)
    g.ground("B", "B", gaps=[(57, 4), (108, 4)])
    g.set(3, 10, "S")
    g.many("f", 10, [8, 99, 157])
    g.many("b", 10, [19, 175])
    g.many("r", 10, [63, 104])
    g.pyramid(12, [1, 2, 3], "R")
    g.many("C", 10, [24, 28, 30])
    g.set(23, 10, "E")
    g.plank(26, 7, 6)
    g.many("C", 6, [27, 29, 31])
    g.pyramid(35, [1, 2, 3, 3, 3, 2, 1], "R")
    g.set(38, 6, "C")
    g.set(46, 10, "E")
    g.set(53, 10, "E")
    g.many("C", 9, [57, 58, 59, 60])
    g.set(67, 10, "K")
    g.many("^", 10, [72, 73])
    g.many("C", 7, [72, 73])
    g.pyramid(80, [1, 2, 3], "R")
    g.many("^", 10, [87, 88])
    g.set(90, 10, "E")
    g.pyramid(92, [2, 3, 3, 2], "R")
    g.many("C", 6, [93, 94])
    g.plank(97, 7, 5)
    g.many("C", 6, [98, 100])
    g.many("C", 9, [108, 109, 110, 111])
    g.many("^", 10, [116, 117])
    g.set(122, 10, "E")
    g.set(127, 10, "K")
    g.pyramid(132, [1, 2, 3, 4, 3, 2, 1], "R")
    g.many("C", 5, [134, 135, 136])
    g.set(148, 10, "E")
    g.many("^", 10, [153, 154])
    g.pyramid(160, [1, 2, 3, 4, 4, 3, 2, 1], "R")
    g.many("C", 5, [162, 163, 164])
    g.set(172, 10, "F")
    return g


LEVEL1 = level1().lines()
LEVEL2 = level2().lines()

SOLID = {"G": GRASS, "D": DIRT, "B": STONE, "R": BRICK}
DECOR = {"b": BUSH, "f": FLOWER, "r": ROCK, "^": SPIKES}


def validate(name, rows):
    """Reject layouts the sample cannot use: objects inside solids, a goal or
    checkpoint without ground, gaps wider than the jump, or steps above 3 tiles."""
    width = len(rows[0])
    solid = lambda x, y: rows[y][x] in SOLID
    problems = []
    for y, row in enumerate(rows):
        for x, ch in enumerate(row):
            if ch in "CEKFS^" and solid(x, y):
                problems.append(f"{ch} at ({x},{y}) is inside a solid tile")
            if ch in "EKFS^" and y + 1 < len(rows) and not solid(x, y + 1):
                problems.append(f"{ch} at ({x},{y}) has no ground below")
    gap = 0
    for x in range(width):
        if solid(x, SURFACE):
            if gap > 4:
                problems.append(f"gap of {gap} tiles ending at x={x} exceeds 4")
            gap = 0
        else:
            gap += 1
    if "S" not in "".join(rows) or "F" not in "".join(rows):
        problems.append("level needs a spawn S and a goal F")
    previous = 0
    for x in range(width):
        height = sum(1 for y in range(SURFACE) if solid(x, y))
        if height - previous > 3:
            problems.append(f"step of {height - previous} tiles at x={x} exceeds 3")
        previous = height
    if problems:
        raise ValueError(name + ": " + "; ".join(problems))


def build_level(name, rows, title):
    height = len(rows)
    width = len(rows[0])
    if any(len(row) != width for row in rows) or height != HEIGHT:
        raise ValueError(f"{name}: rows must all be {width} wide and {HEIGHT} tall")
    validate(name, rows)
    solid = [0] * (width * height)
    oneway = [0] * (width * height)
    decor = [0] * (width * height)
    objects = []
    next_id = 1

    def add_object(kind, oname, x, y, w, h):
        nonlocal next_id
        objects.append({
            "id": next_id, "name": oname, "type": kind, "x": x, "y": y,
            "width": w, "height": h, "rotation": 0, "visible": True,
        })
        next_id += 1

    goal_cols = {}
    coin = 0
    enemy = 0
    checkpoint = 0
    for y, row in enumerate(rows):
        for x, ch in enumerate(row):
            index = y * width + x
            if ch in SOLID:
                solid[index] = SOLID[ch]
            elif ch == "=":
                oneway[index] = PLANK
            elif ch in DECOR:
                decor[index] = DECOR[ch]
                if ch == "^":
                    add_object("hazard", f"spikes{x}", x * TILE + 3, y * TILE + 10, TILE - 6, 6)  # inset hitbox
            elif ch == "C":
                add_object("coin", f"coin{coin}", x * TILE + 4, y * TILE + 4, 8, 8)
                coin += 1
            elif ch == "E":
                add_object("enemy", f"enemy{enemy}", x * TILE + 1, y * TILE + 6, 14, 10)
                enemy += 1
            elif ch == "K":
                add_object("checkpoint", f"checkpoint{checkpoint}", x * TILE, (y - 1) * TILE,
                           TILE, 2 * TILE)
                checkpoint += 1
            elif ch == "S":
                add_object("spawn", "spawn", x * TILE + 3, y * TILE + 2, 0, 0)
            elif ch == "F":
                goal_cols.setdefault(x, []).append(y)
    for x, ys in goal_cols.items():
        bottom = max(ys)
        add_object("goal", "goal", x * TILE, (bottom - 2) * TILE, TILE, 3 * TILE)

    def layer(layer_id, lname, data):
        return {"id": layer_id, "name": lname, "type": "tilelayer", "x": 0, "y": 0,
                "width": width, "height": height, "opacity": 1, "visible": True,
                "data": data}

    tilemap = {
        "compressionlevel": -1,
        "height": height,
        "infinite": False,
        "layers": [
            layer(1, "decor", decor),
            layer(2, "solid", solid),
            layer(3, "oneway", oneway),
            {"id": 4, "name": "objects", "type": "objectgroup", "x": 0, "y": 0,
             "opacity": 1, "visible": True, "draworder": "topdown", "objects": objects},
        ],
        "nextlayerid": 5,
        "nextobjectid": next_id,
        "orientation": "orthogonal",
        "properties": [{"name": "title", "type": "string", "value": title}],
        "renderorder": "right-down",
        "tiledversion": "1.10.2",
        "tileheight": TILE,
        "tilesets": [{
            "columns": 8, "firstgid": 1, "image": "tiles.png", "imageheight": 32,
            "imagewidth": 128, "margin": 0, "name": "tiles", "spacing": 0,
            "tilecount": 16, "tileheight": TILE, "tilewidth": TILE,
        }],
        "tilewidth": TILE,
        "type": "map",
        "version": "1.10",
        "width": width,
    }
    path = ROOT / "levels" / f"{name}.json"
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(tilemap, indent=1, sort_keys=True) + "\n")
    print(f"{path.relative_to(ROOT.parent.parent)}: {width}x{height}, coins={coin}, "
          f"enemies={enemy}, checkpoints={checkpoint}")


# ---------------------------------------------------------------------------
# Audio
# ---------------------------------------------------------------------------
RATE = 22050


def write_wav(path, samples, rate=RATE):
    path.parent.mkdir(parents=True, exist_ok=True)
    with wave.open(str(path), "wb") as out:
        out.setnchannels(1)
        out.setsampwidth(2)
        out.setframerate(rate)
        frames = bytearray()
        for value in samples:
            clamped = max(-1.0, min(1.0, value))
            frames.extend(struct.pack("<h", int(clamped * 32000)))
        out.writeframes(bytes(frames))


def square(phase):
    return 1.0 if (phase % 1.0) < 0.5 else -1.0


def triangle(phase):
    p = phase % 1.0
    return 4.0 * p - 1.0 if p < 0.5 else 3.0 - 4.0 * p


def envelope(t, length, attack=0.005):
    if t < attack:
        return t / attack
    return max(0.0, 1.0 - (t - attack) / max(length - attack, 1e-6))


def sweep(start, end, length, wave_fn=square, volume=0.35):
    samples = []
    phase = 0.0
    count = int(length * RATE)
    for i in range(count):
        t = i / RATE
        freq = start + (end - start) * (t / length)
        phase += freq / RATE
        samples.append(wave_fn(phase) * envelope(t, length) * volume)
    return samples


def notes(sequence, note_length, wave_fn=square, volume=0.3):
    samples = []
    for freq in sequence:
        phase = 0.0
        count = int(note_length * RATE)
        for i in range(count):
            t = i / RATE
            phase += freq / RATE
            samples.append(wave_fn(phase) * envelope(t, note_length) * volume)
    return samples


def noise_burst(length, volume=0.4, seed=3):
    rng = random.Random(seed)
    samples = []
    for i in range(int(length * RATE)):
        t = i / RATE
        thump = math.sin(2 * math.pi * (90 - 40 * t / length) * t)
        samples.append((rng.uniform(-1, 1) * 0.5 + thump) * envelope(t, length) * volume)
    return samples


def midi(note):
    return 440.0 * 2.0 ** ((note - 69) / 12.0)


def music_samples():
    bpm = 132
    beat = 60.0 / bpm
    step = beat / 2  # eighth notes
    progression = [(60, 64, 67), (57, 60, 64), (53, 57, 60), (55, 59, 62)]  # C Am F G
    melody = [72, 74, 76, 79, 76, 74, 72, 74, 69, 72, 76, 74, 72, 69, 67, 69,
              65, 69, 72, 74, 72, 69, 67, 65, 67, 71, 74, 76, 74, 71, 72, 74]
    total_steps = 64  # 4 bars of 16 eighths -> 2 passes of the progression
    out = [0.0] * int(total_steps * step * RATE)
    for s in range(total_steps):
        chord = progression[(s // 8) % 4]
        start = int(s * step * RATE)
        length = int(step * RATE)
        bass = midi(chord[0] - 24 + (12 if s % 2 else 0))
        arp = midi(chord[s % 3] + 12)
        lead = midi(melody[s % len(melody)])
        lead_phase = bass_phase = arp_phase = 0.0
        for i in range(length):
            t = i / RATE
            bass_phase += bass / RATE
            arp_phase += arp / RATE
            lead_phase += lead / RATE
            value = triangle(bass_phase) * 0.28 * envelope(t, step)
            value += square(arp_phase) * 0.06 * envelope(t, step * 0.6)
            if s % 2 == 0 or melody[s % len(melody)] != melody[(s - 1) % len(melody)]:
                value += square(lead_phase) * 0.10 * envelope(t, step * 0.9, 0.01)
            if start + i < len(out):
                out[start + i] += value
    return out


def audio(make_music):
    sfx = ROOT / "sfx"
    write_wav(sfx / "jump.wav", sweep(280, 720, 0.12))
    write_wav(sfx / "coin.wav", notes([988, 1319], 0.07, volume=0.25))
    write_wav(sfx / "stomp.wav", noise_burst(0.14))
    write_wav(sfx / "hurt.wav", sweep(520, 110, 0.35, volume=0.3))
    write_wav(sfx / "checkpoint.wav", notes([midi(72), midi(76), midi(79)], 0.09,
                                              triangle, 0.4))
    write_wav(sfx / "goal.wav", notes([midi(72), midi(76), midi(79), midi(84)], 0.12,
                                        triangle, 0.4))
    write_wav(sfx / "menu.wav", sweep(660, 660, 0.04, volume=0.2))
    if not make_music:
        return
    ffmpeg = shutil.which("ffmpeg")
    if ffmpeg is None:
        print("ffmpeg not found: music.ogg not regenerated", file=sys.stderr)
        return
    with tempfile.TemporaryDirectory() as temp:
        wav = pathlib.Path(temp) / "music.wav"
        write_wav(wav, music_samples())
        subprocess.run([ffmpeg, "-y", "-loglevel", "error", "-i", str(wav), "-c:a", "libvorbis",
                        "-q:a", "2", "-map_metadata", "-1", "-fflags", "+bitexact",
                        str(ROOT / "music.ogg")], check=True)


def main():
    make_music = "--no-music" not in sys.argv
    tileset()
    sprites()
    build_level("level1", LEVEL1, "MEADOW PATH")
    build_level("level2", LEVEL2, "BRICK HEIGHTS")
    audio(make_music)
    print(f"assets written to {ROOT}")


if __name__ == "__main__":
    main()
