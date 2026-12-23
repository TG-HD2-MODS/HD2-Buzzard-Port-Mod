"""Writes animations/bomber.json: the bay doors swing open before the first bomb and shut after the last. The live game's own
clips hold no movement, so these are made here. The timing is the aircraft's (src/port.h, src/strikes.c): it appears as the use is
counted, 9 s before the mini-nuke's countdown ends and 10 s before the barrage's; the mini-nuke leaves it 7 s after that and
the barrage 6.8 to 7.6 s after."""
import json, math, os

# each door's joint: its rest rotation (x, y, z, w) and which way it opens about the aircraft's forward axis
DOORS = {"hatch_left": ((0.0, 0.0, 1.0, 0.0), 1.0), "hatch_right": ((0.0, 0.0, 1.0, 0.0), -1.0)}
ANGLE = 85.0
OPEN, SHUT = (5.6, 6.2), (8.2, 8.9)

def times(a, b):
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return (aw*bx + ax*bw + ay*bz - az*by, aw*by - ax*bz + ay*bw + az*bx, aw*bz + ax*by - ay*bx + az*bw, aw*bw - ax*bx - ay*by - az*bz)

def key(t, rest, degrees):
    half = math.radians(degrees) / 2
    q = times((0.0, math.sin(half), 0.0, math.cos(half)), rest)
    return [round(t, 3)] + [round(v, 6) for v in q]

def swing(rest, way):
    keys, steps = [], 8
    for (start, end), begin, to in ((OPEN, 0.0, ANGLE), (SHUT, ANGLE, 0.0)):
        for i in range(steps + 1):
            u = i / steps
            keys.append(key(start + (end - start) * u, rest, way * (begin + (to - begin) * u * u * (3 - 2 * u))))
    return keys

spec = {
    "bones": list(DOORS),
    "clips": {"pass": {"length": 30, "keys": {n: {"rotation": swing(*d)} for n, d in DOORS.items()}}},
    "layers": [{"default": "pass", "states": {"pass": {"clip": "pass"}}}],
}
with open(os.path.join(os.path.dirname(__file__), "..", "animations", "bomber.json"), "w") as f:
    json.dump(spec, f, indent=1)
    f.write("\n")
