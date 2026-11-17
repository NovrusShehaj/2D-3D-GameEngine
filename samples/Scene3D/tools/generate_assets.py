#!/usr/bin/env python3
"""Generate the Lantern Yard (Scene3D) content. Deterministic and offline.

Outputs under samples/Scene3D/assets/scene3d/:
  level.scene.json        GameEngine.Scene v2 level (Tag + Transform3D entities)
  models/humanoid.gltf    copy of the engine-authored P17 animation fixture
  audio/*.wav             synthesized 48 kHz mono sounds

All content is authored for this repository (MIT, see THIRD_PARTY.md). The
level file is also edited at runtime through the DevUI scene inspector; rerun
this script to restore the shipped layout. Usage: generate_assets.py [--check]
(--check exits 1 if a generated file differs from the checked-in one).
"""
import io
import json
import math
import pathlib
import random
import struct
import sys
import wave

ROOT = pathlib.Path(__file__).resolve().parents[3]
OUT = ROOT / "samples" / "Scene3D" / "assets" / "scene3d"
RATE = 48000


# ---------------------------------------------------------------------------
# Level
# ---------------------------------------------------------------------------

def yaw(degrees):
    half = math.radians(degrees) / 2
    return [0.0, round(math.sin(half), 6), 0.0, round(math.cos(half), 6)]


def entity(tag, position, size=(1, 1, 1), rotation=(0, 0, 0, 1)):
    values = [*position, *rotation, *size]
    return {"tag": {"name": tag}, "transform3D": [round(float(v), 6) for v in values]}


def level():
    e = []
    # Ground and the outer wall (28 x 28 m courtyard, floor top at y = 0).
    e.append(entity("floor", (0, -0.5, 0), (28, 1, 28)))
    e.append(entity("wall", (0, 1.5, -14), (28, 3, 1)))
    e.append(entity("wall", (0, 1.5, 14), (28, 3, 1)))
    e.append(entity("wall", (-14, 1.5, 0), (1, 3, 28)))
    e.append(entity("wall", (14, 1.5, 0), (1, 3, 28)))
    # Inner wall at z = -6 with a gated 3 m opening in the middle.
    e.append(entity("wall", (-7.75, 1.5, -6), (12.5, 3, 0.6)))
    e.append(entity("wall", (7.75, 1.5, -6), (12.5, 3, 0.6)))
    e.append(entity("gate", (0, 1.5, -6), (3, 3, 0.4)))
    # East platform (top 1.5 m) reached by four 0.3 m steps from the west.
    e.append(entity("platform", (9, 0.75, 4), (6, 1.5, 6)))
    for i in range(1, 5):
        x0 = 6 - 0.6 * (5 - i)
        e.append(entity("step", (x0 + 0.3, 0.15 * i, 4), (0.6, 0.3 * i, 2.5)))
    # Pressure plate and the crate that is pushed onto it.
    e.append(entity("plate", (-4, 0.05, -1), (2, 0.1, 2)))
    e.append(entity("crate", (-4, 0.5, 2.5), (1, 1, 1)))
    # Loose props: a crate stack and barrels.
    for i, y in enumerate((0.5, 1.5, 2.5)):
        e.append(entity("crate", (8 + (0.05 if i == 1 else 0), y, -2.5), (1, 1, 1)))
    e.append(entity("crate", (9.2, 0.5, -2.5), (1, 1, 1)))
    for x, z in ((-10, -2), (-11, -3.2), (-9.6, -3.4)):
        e.append(entity("barrel", (x, 0.5, z), (0.8, 1, 0.8)))
    # Decorative pillars.
    for x, z in ((-12, 12), (12, 12), (-12, -12), (12, -12), (-6, 8), (6, 8)):
        e.append(entity("pillar", (x, 1.25, z), (0.8, 2.5, 0.8)))
    # Lanterns (pedestal base positions) and the exit.
    e.append(entity("lantern:A", (-8, 0, 4)))
    e.append(entity("lantern:B", (10, 1.5, 4)))
    e.append(entity("lantern:C", (0, 0, -10)))
    e.append(entity("exit", (-8, 0, -10), (2.4, 2.5, 2.4)))
    # Player spawn (feet) facing north, and decorative lamps.
    e.append(entity("spawn", (0, 0, 10), rotation=yaw(0)))
    e.append(entity("lamp", (-6, 2.6, 8)))
    e.append(entity("lamp", (6, 2.6, 8)))
    return {"format": "GameEngine.Scene", "version": 2, "entities": e}


# ---------------------------------------------------------------------------
# Audio
# ---------------------------------------------------------------------------

def wav_bytes(samples):
    buffer = io.BytesIO()
    with wave.open(buffer, "wb") as out:
        out.setnchannels(1)
        out.setsampwidth(2)
        out.setframerate(RATE)
        frames = bytearray()
        for value in samples:
            clamped = max(-1.0, min(1.0, value))
            frames += struct.pack("<h", int(round(clamped * 32767)))
        out.writeframes(bytes(frames))
    return buffer.getvalue()


def envelope(t, length, attack=0.01, release=0.08):
    if t < attack:
        return t / attack
    if t > length - release:
        return max(0.0, (length - t) / release)
    return 1.0


def tone(frequencies, length, volume=0.3, decay=3.0):
    count = int(length * RATE)
    out = []
    for n in range(count):
        t = n / RATE
        value = sum(math.sin(2 * math.pi * f * t) for f in frequencies) / len(frequencies)
        out.append(value * volume * math.exp(-decay * t) * envelope(t, length))
    return out


def arpeggio(notes, step, volume=0.28):
    out = []
    for index, frequency in enumerate(notes):
        tail = step * (len(notes) - index)
        part = tone([frequency, frequency * 2], tail, volume, decay=4.0)
        start = int(index * step * RATE)
        out.extend([0.0] * max(0, start + len(part) - len(out)))
        for n, value in enumerate(part):
            out[start + n] += value
    return out


def noise(length, volume, seed, smooth=0.0, loop=False):
    rng = random.Random(seed)
    count = int(length * RATE)
    value = 0.0
    out = []
    for n in range(count):
        value = smooth * value + (1 - smooth) * rng.uniform(-1, 1)
        t = n / RATE
        gain = 1.0 if loop else envelope(t, length, 0.005, length * 0.6)
        out.append(value * volume * gain)
    if loop:  # crossfade the ends so the loop is seamless
        fade = int(0.25 * RATE)
        for n in range(fade):
            w = n / fade
            out[n] = out[n] * w + out[count - fade + n] * (1 - w)
        out = out[: count - fade]
    return out


def hum():
    length = 1.0  # exactly 110 Hz periods: loops without a click
    return [0.18 * (math.sin(2 * math.pi * 110 * n / RATE) +
                    0.5 * math.sin(2 * math.pi * 220 * n / RATE)) / 1.5
            for n in range(int(length * RATE))]


def audio_files():
    midi = lambda note: 440.0 * 2 ** ((note - 69) / 12)
    return {
        "audio/wind.wav": noise(4.0, 0.22, seed=11, smooth=0.985, loop=True),
        "audio/hum.wav": hum(),
        "audio/chime.wav": arpeggio([midi(76), midi(79), midi(84)], 0.09),
        "audio/gate.wav": noise(0.9, 0.5, seed=5, smooth=0.9),
        "audio/step.wav": noise(0.06, 0.35, seed=7, smooth=0.6),
        "audio/jump.wav": tone([330, 495], 0.15, 0.25, decay=8.0),
        "audio/menu.wav": tone([880], 0.05, 0.2, decay=20.0),
        "audio/victory.wav": arpeggio([midi(n) for n in (72, 76, 79, 84, 88)], 0.12),
    }


# ---------------------------------------------------------------------------

def outputs():
    files = {"level.scene.json": (json.dumps(level(), indent=2) + "\n").encode()}
    for name, samples in audio_files().items():
        files[name] = wav_bytes(samples)
    model = ROOT / "tests" / "assets" / "animation3d" / "humanoid.gltf"
    files["models/humanoid.gltf"] = model.read_bytes()
    return files


def main(argv):
    check = "--check" in argv
    stale = []
    for name, data in outputs().items():
        path = OUT / name
        if check:
            if not path.exists() or path.read_bytes() != data:
                stale.append(name)
            continue
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
        print(path.relative_to(ROOT))
    if stale:
        print("stale generated files:", ", ".join(stale), file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
