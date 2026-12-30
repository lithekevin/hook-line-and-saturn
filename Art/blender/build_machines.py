"""The nine machines, their moving parts and the empty plot marker.

blender --background --factory-startup --python build_machines.py -- [model names] [sheets | sheet:<name>] [thumbs | thumb:<name>]

Every machine stands on z = 0 and its foundation goes on down to z = -0.6, because the ground is a small sphere.
Moving parts are meshes of their own with the origin on their axis; MOUNT says where that origin goes.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from homeprops import *

MODELS = {}


def model(fn):
    MODELS[fn.__name__] = fn
    return fn


def start(name, seed, ao_dist=0.22):
    m = Model(name, seed)
    m.ground = 0
    m.ao_dist = ao_dist
    return m


# where the moving part goes, what it does
MOUNT = {
    "lighthouse": dict(part="lamp", mount=(-0.62, 0.0, 7.16), axis=(0, 0, 1), motion="spin"),
    "drill": dict(part="bit", mount=(0.0, 0.0, 2.10), axis=(0, 0, 1), motion="spin and bob", travel=0.25),
    "crusher": dict(part="rotor", mount=(0.0, 0.0, 0.26), axis=(0, 0, 1), motion="spin"),
    "scrapper": dict(part="arm", mount=(-0.35, 0.0, 2.92), axis=(0, 0, 1), motion="turn"),
    "condenser": dict(part="fan", mount=(0.46, 0.0, 3.72), axis=(1, 0, 0), motion="spin"),
    "kiln": dict(part="crystal", mount=(0.0, 0.0, 3.44), axis=(0, 0, 1), motion="spin and bob", travel=0.12),
    "greenhouse": dict(part="sprinkler", mount=(0.0, 0.0, 2.02), axis=(0, 0, 1), motion="spin"),
    "press": dict(part="hammer", mount=(0.0, 0.0, 2.30), axis=(0, 0, 1), motion="slide down and back", travel=-0.9),
    "autocaster": dict(part="head", mount=(0.0, 0.0, 2.05), axis=(0, 0, 1), pitch_axis=(0, 1, 0), motion="yaw about axis, pitch about pitch_axis"),
}


def write_rig():
    out = {}
    for k, v in MOUNT.items():
        paths = [os.path.join(MESHES, n + ".hlsm") for n in ("machine_" + k, "machine_%s_%s" % (k, v["part"]))]
        if not all(os.path.exists(p) for p in paths):
            continue
        body, part = load("machine_" + k), load("machine_%s_%s" % (k, v["part"]))
        top = max(max(c[0][2] for t in body for c in t), v["mount"][2] + max(c[0][2] for t in part for c in t))
        foot = max(math.hypot(c[0][0], c[0][1]) for t in body for c in t if c[0][2] < 0.6)
        d = {"part": "machine_%s_%s" % (k, v["part"]), "mount": list(v["mount"]), "axis": list(v["axis"]), "motion": v["motion"]}
        for extra in ("pitch_axis", "travel"):
            if extra in v:
                d[extra] = list(v[extra]) if isinstance(v[extra], tuple) else v[extra]
        d["height"] = round(top, 2)
        d["footprint_radius"] = round(foot, 2)
        out[k] = d
    rig({"machines": out})


# ---------------------------------------------------------------- lighthouse
@model
def machine_lighthouse():
    m = start("machine_lighthouse", 40, 0.14)
    T = Vector((-0.62, 0, 0))
    rr = random.Random(3)
    # stone plinth
    m.lathe([(1.36, -0.6), (1.40, 0.10), (1.30, 0.36), (1.05, 0.40), (0, 0.40)], T, c="rock", n=18)
    stones(m, T, 1.60, -0.45, 0.17, 16, 0.42, 5)
    stones(m, T, 1.47, 0.15, 0.44, 14, 0.36, 9)
    # tower, six bands
    z0, z1 = 0.36, 6.06
    r = lambda z: 0.80 + 0.46 * (1 - (z - z0) / (z1 - z0)) ** 1.7
    prof = [(r(z0 + (z1 - z0) * i / 12), z0 + (z1 - z0) * i / 12) for i in range(13)]
    tower = m.lathe(prof, T, c="paper", mat=SATIN, n=20)
    tower.paint(lambda ce, n: "paper" if int((ce.z - z0) / (z1 - z0) * 6) % 2 else "coral")
    vary(tower, 0.035, 4)
    for a, z, k in ((-52, 0.92, 3), (-14, 3.55, 2), (-66, 4.62, 3), (24, 4.98, 2), (-150, 2.4, 3), (160, 3.9, 2), (118, 1.7, 3)):  # bare brick where the paint came off
        for i in range(k):
            q = polar(r(z) + 0.004, a + (i % 2) * 9 - 4 + i, z + (i - k / 2) * 0.105)
            m.box((0.05, rr.uniform(0.15, 0.22), 0.085), T + q, (0, -4, a + (i % 2) * 9 - 4 + i), rr.choice(BRICKS), MATTE, 0, 0.012)
    for a, z, s in ((-34, 3.05, 0.17), (14, 4.45, 0.16), (-82, 5.35, 0.15), (150, 2.9, 0.17), (-168, 4.6, 0.16)):
        porthole(m, T + polar(r(z) + 0.03, a, z), polar(1, a, 0.07), s)
        m.box((0.10, s * 2.7, 0.06), T + polar(r(z) + 0.04, a, z - s * 1.35), (0, 0, a), "rock_light", MATTE, 0, 0.015)
    # door with a lamp over it
    a = -112
    o = T + polar(r(0.9) - 0.02, a, 0.42)
    arch = lambda w, h: [(-w / 2, 0), (w / 2, 0)] + [(w / 2 * math.cos(TAU * i / 12), h - w / 2 + w / 2 * math.sin(TAU * i / 12)) for i in range(0, 7)]
    m.slab(arch(0.78, 1.36), 0.12, o, wall(a), "rock_light", MATTE, 0, 0.02)
    dr = m.slab(arch(0.58, 1.24), 0.05, o + polar(0.065, a), wall(a), "sea", SATIN)
    for y in (-0.15, 0.0, 0.15):
        m.box((0.012, 0.012, 1.05), o + polar(0.092, a) + polar(y, a + 90) + Vector((0, 0, 0.55)), (0, 0, a), "#1E655F", MATTE)
    for z in (0.28, 0.86):
        m.box((0.016, 0.40, 0.05), o + polar(0.096, a) + polar(-0.06, a + 90) + Vector((0, 0, z)), (0, 0, a), "steel_dark", METAL)
    m.ball(0.035, o + polar(0.12, a) + polar(0.20, a + 90) + Vector((0, 0, 0.58)), "brass", METAL, 0, 1)
    lantern(m, o + polar(0.24, a) + Vector((0, 0, 1.50)), 0.085)
    pipe(m, o + polar(-0.24, a, 1.63), o + polar(0.26, a, 1.63), 0.018, None, "steel_dark", METAL, 0, 5)
    m.box((0.36, 0.72, 0.16), T + polar(1.62, a, 0.10), (0, 0, a), "rock_light", MATTE, 0, 0.03)
    m.box((0.30, 0.62, 0.16), T + polar(1.42, a, 0.26), (0, 0, a), "rock", MATTE, 0, 0.03)

    # gallery
    g = m.lathe([(0.80, 5.96), (0.86, 6.02), (1.14, 6.22), (1.27, 6.25), (1.29, 6.30), (1.29, 6.40), (1.22, 6.43), (0.90, 6.43), (0.60, 6.43), (0, 6.43)],
                T, c="paper", mat=SATIN, n=20)
    g.paint(NAVY, where=lambda ce, n: 6.24 < ce.z < 6.42)
    g.paint("wood", where=lambda ce, n: n.z > 0.9)
    for i in range(10):
        beam(m, T + polar(r(5.6) - 0.02, 36 * i, 5.62), T + polar(1.16, 36 * i, 6.20), 0.075, 0.075, "wood_dark")
    for i in range(12):
        p = T + polar(1.19, 30 * i + 15, 6.43)
        pipe(m, p, p + Vector((0, 0, 0.56)), 0.024, None, NAVY, SATIN, 0, 6)
        m.ball(0.040, p + Vector((0, 0, 0.585)), "brass", METAL, 0, 0)
    sweep(m, [T + q for q in circle(1.19, 24, 6.97)], ngon(0.030, 6), UP, True, c="brass", mat=METAL)
    sweep(m, [T + q for q in circle(1.19, 24, 6.70)], ngon(0.016, 5), UP, True, c=NAVY, mat=SATIN)
    lifebuoy(m, T + polar(1.255, -30, 6.74), polar(1, -30), 0.20, 0.058)
    # lamp room, open so that the light gets out
    d = m.lathe([(0.66, 6.42), (0.66, 6.62), (0.70, 6.64), (0.70, 6.70), (0.60, 6.72), (0.30, 6.72), (0, 6.72)], T, c="paper", mat=SATIN, n=16)
    d.paint("coral", where=lambda ce, n: ce.z < 6.63 and n.z < 0.5 and int((math.degrees(math.atan2(ce.y, ce.x - T.x)) % 360) // 22.5) % 2)
    for i in range(8):
        p = T + polar(0.62, 45 * i + 22.5, 6.70)
        pipe(m, p, p + Vector((0, 0, 0.98)), 0.026, None, NAVY, SATIN, 0, 6)
    sweep(m, [T + q for q in circle(0.62, 16, 7.18, 22.5)], ngon(0.015, 4), UP, True, c=NAVY, mat=SATIN)
    roof = m.lathe([(0, 7.66), (0.45, 7.66), (0.86, 7.62), (0.89, 7.70), (0.74, 7.84), (0.56, 8.02), (0.38, 8.20), (0.21, 8.32), (0.11, 8.37), (0, 8.38)], T, c="coral", mat=SATIN, n=16)
    roof.paint("#C9432F", where=lambda ce, n: n.z > 0 and int((math.degrees(math.atan2(ce.y, ce.x - T.x)) % 360) // 22.5) % 2)
    roof.paint("paper", where=lambda ce, n: 7.62 < ce.z < 7.72 and n.z < 0.6 and n.z > -0.6)
    roof.paint("#7A3528", where=lambda ce, n: n.z < -0.9)
    m.ball(0.115, T + Vector((0, 0, 8.44)), "brass", METAL, 0, 1)
    pipe(m, T + Vector((0, 0, 8.5)), T + Vector((0, 0, 8.88)), 0.018, 0.012, "steel_dark", METAL, 0, 6)
    for a in (20, 110):
        z = 8.64 if a < 90 else 8.646
        beam(m, T + polar(-0.20, a, z), T + polar(0.20, a, z), 0.022, 0.022, "brass", METAL)
        for s in (1, -1):
            m.ball(0.032, T + polar(0.21 * s, a, 8.64), "brass", METAL, 0, 0)
    fish(m, T + Vector((0.02, 0, 8.80)), 0.26, polar(1, 52), c="mustard", belly="brass", fin="coral", t=0.22)

    # ---- bait shop on a little pier at the front
    top = 0.30
    n = 10
    for i in range(n):
        x = 0.42 + (i + 0.5) * 0.183
        ly = min(1.32, math.sqrt(max(0.05, 2.27 ** 2 - (x + 0.09) ** 2)))
        m.box((0.171, 2 * ly, 0.075), (x, 0, top - 0.0375 + rr.uniform(-0.006, 0.006)), c=tone("wood_light", 0.10, rr))
    for s in (1, -1):
        beam(m, (0.45, s * 0.86, 0.19), (2.06, s * 0.86, 0.19), 0.12, 0.12, "wood_dark")
        beam(m, (1.72, s * 0.20, 0.205), (2.20, s * 0.20, 0.205), 0.08, 0.09, "wood_dark")  # carries the short last board
        for x, y, h in ((0.75, 1.20, 0.27), (1.45, 1.20, 0.27)):
            m.cyl(0.095, 0.085, h + 0.6, (x, s * y, (h - 0.6) / 2), (0, 0, 0), "wood_dark", MATTE, 0, 8)
    # corner posts of the pier: one is a lamp post, one a bollard
    m.cyl(0.10, 0.085, 1.35, (1.96, -0.86, 0.075), (0, 0, 0), "wood_dark", MATTE, 0, 8)
    m.cyl(0.105, 0.105, 0.09, (1.96, -0.86, 0.72), (0, 0, 0), "paper", SATIN, 0, 8, 0.015)
    pipe(m, (1.96, 0.86, -0.6), (1.96, 0.86, 2.62), 0.075, 0.055, "wood_dark", MATTE, 0, 8)
    m.ball(0.075, (1.96, 0.86, 2.65), "brass", METAL, 0, 1)
    pipe(m, (1.96, 0.86, 2.38), (1.96, 0.56, 2.50), 0.022, None, "steel_dark", METAL, 0, 5)
    lantern(m, (1.96, 0.58, 2.33), 0.115)
    coil(m, (1.96, -0.86, 0.40), 0.125, 3, 0.026)
    # hut
    x0, x1, hy, zt = 0.10, 1.52, 0.82, 1.98
    blue = "#3E8F93"
    front = lambda f: ((top, 1.56), (1.02, zt)) if 0.2 < f < 0.8 else top
    plank_wall(m, (x1, -hy, 0), (x1, hy, 0), lambda f: [top, 1.60] if 0.18 < f < 0.82 else [top], lambda f: [1.02, zt] if 0.18 < f < 0.82 else [zt], 10, blue, 0.05, 2)
    for s in (1, -1):
        plank_wall(m, (x0, s * hy, 0), (x1, s * hy, 0), top, zt, 8, blue, 0.05, 3 + s)
        for x in (x1,):
            m.box((0.11, 0.11, zt - top + 0.02), (x, s * hy, (zt + top) / 2), c="paper", mat=SATIN)
        m.box((x1 - x0 + 0.09, 0.09, 0.084), ((x0 + x1) / 2, s * hy, zt + 0.02), c="paper", mat=SATIN)
        m.box((0.085, 0.09, 0.62), (x1 + 0.005, s * 0.53, 1.31), c="paper", mat=SATIN)
    m.box((0.10, 1.75, 0.09), (x1, 0, zt + 0.02), c="paper", mat=SATIN)
    m.box((0.085, 1.10, 0.075), (x1 + 0.005, 0, 1.60), c="paper", mat=SATIN)
    # inside: warm back wall, shelf with jars, a lantern
    m.box((0.05, 1.56, 1.62), (1.02, 0, 1.13), c="#B06A38", mat=MATTE, glow=0.22)
    m.box((0.20, 1.30, 0.035), (1.14, 0, 1.30), c="wood_light")
    for y, c, h, g in ((-0.42, "life", 0.13, 0.35), (-0.25, "coral", 0.10, 0.2), (-0.07, "mustard", 0.15, 0.3), (0.12, "sky", 0.11, 0.35), (0.30, "crystal", 0.13, 0.35), (0.46, "paper", 0.10, 0.1)):
        m.cyl(0.055, 0.055, h, (1.16, y, 1.32 + h / 2), (0, 0, 0), c, GLOSS, g, 8)
        m.cyl(0.040, 0.040, 0.03, (1.16, y, 1.335 + h), (0, 0, 0), "wood", MATTE, 0, 6)
    lantern(m, (1.38, 0.22, 1.50), 0.065, hang=False)
    pipe(m, (1.38, 0.22, 1.555), (1.38, 0.22, 2.42), 0.008, None, "steel_dark", METAL, 0, 4)
    # counter with bait
    m.box((0.44, 1.34, 0.055), (x1 + 0.17, 0, 1.01), c="wood_light", bevel=0.014)
    for y in (-0.5, 0.5):
        beam(m, (x1 + 0.02, y, 0.72), (x1 + 0.32, y, 0.98), 0.06, 0.06, "wood_dark")
    bucket(m, (x1 + 0.20, 0.44, 1.037), 0.085, 0.13, "coral", "paper", "life", 0.4)
    fish(m, (x1 + 0.22, -0.02, 1.075), 0.15, (0.25, -1, 0), (1, 0.25, 0.4), c="sky", belly="paper", fin="sea")
    m.lathe([(0.055, 1.037), (0.050, 1.065), (0.024, 1.095), (0.010, 1.10), (0.012, 1.118), (0, 1.124)], (x1 + 0.20, -0.44, 0), c="brass", mat=METAL, n=8)
    # striped awning
    for i in range(8):
        y = -0.68 + (i + 0.5) * 0.17
        c = "paper" if i % 2 else "coral"
        a0, a1 = Vector((x1 + 0.02, y, 1.95)), Vector((2.12, y, 1.62))
        beam(m, a0, a1, 0.17, 0.028, c, MATTE)
        flap = [(-0.085, 0.0), (-0.085, -0.055), (-0.045, -0.105), (0.045, -0.105), (0.085, -0.055), (0.085, 0.0)]
        m.slab(flap, 0.022, a1 + Vector((-0.004, 0, 0.004)), (90, 0, 90), c, MATTE)
    for s in (1, -1):
        pipe(m, (x1 + 0.02, s * 0.66, 1.40), (2.06, s * 0.66, 1.63), 0.018, None, "steel_dark", METAL, 0, 5)
    # gable and shingled roof
    ridge, eave, oy = 2.60, 1.90, 1.04
    m.hull([(x1 + 0.02, -hy - 0.02, zt), (x1 + 0.02, hy + 0.02, zt), (x1 + 0.02, 0, ridge - 0.07), (x1 - 0.05, -hy - 0.02, zt), (x1 - 0.05, hy + 0.02, zt), (x1 - 0.05, 0, ridge - 0.07)], "#357F83", MATTE)
    porthole(m, (x1 + 0.035, 0, 2.22), (1, 0, 0), 0.115)
    slope = math.degrees(math.atan2(ridge - eave, oy))
    L = math.hypot(ridge - eave, oy)
    for s in (1, -1):
        under = m.box((1.66, L - 0.03, 0.03), (0, 0, 0), c="wood_dark")
        under.rotate(rx=-s * slope).move(0.90, s * oy / 2, (ridge + eave) / 2 - 0.015)
        for row in range(5):
            f = (row + 0.5) / 5
            cy, cz = s * oy * (1 - f), eave + (ridge - eave) * f
            for i in range(7):
                x = 0.06 + (i + 0.5) * 0.245 + (0.05 if row % 2 else -0.02)
                q = m.box((0.232, L / 5 * 1.30, 0.042), (0, 0, 0), c=tone(("#4C5C94", "#42518A", "#5B6CA6")[(i + row * 2) % 3], 0.05, rr))
                q.rotate(rx=-s * (slope - 7)).move(x + 0.003 * s, cy, cz + 0.030)
    beam(m, (0.28, 0, ridge + 0.045), (1.80, 0, ridge + 0.045), 0.13, 0.08, "coral", SATIN, bevel=0.02)
    pipe(m, (0.95, 0.48, 2.10), (0.95, 0.48, 2.92), 0.075, None, "steel_dark", METAL, 0, 8)
    m.lathe([(0.05, 2.895), (0.135, 2.91), (0.02, 3.03), (0, 3.03)], (0.95, 0.48, 0), c="steel", mat=METAL, n=8)
    # hanging fish sign
    beam(m, (x1 - 0.02, -hy, 2.02), (x1 - 0.02, -1.52, 2.02), 0.05, 0.05, "steel_dark", METAL)
    beam(m, (x1 - 0.02, -hy - 0.02, 1.74), (x1 - 0.02, -1.20, 2.00), 0.035, 0.035, "steel_dark", METAL)
    for y in (-1.06, -1.40):
        pipe(m, (x1 - 0.02, y, 2.0), (x1 - 0.02, y, 1.84), 0.012, None, "brass", METAL, 0, 4)
    board = [(-0.27, -0.10), (-0.21, -0.16), (0.21, -0.16), (0.27, -0.10), (0.27, 0.10), (0.21, 0.16), (-0.21, 0.16), (-0.27, 0.10)]
    m.slab(board, 0.045, (x1 - 0.02, -1.23, 1.69), wall(0), "wood_light", MATTE, 0, 0.012)
    m.slab([(x * 0.86, y * 0.78) for x, y in board], 0.056, (x1 - 0.02, -1.23, 1.69), wall(0), NAVY, SATIN)
    fish(m, (x1 - 0.02, -1.23, 1.685), 0.155, (0, -1, 0), c="coral", belly="paper", fin="mustard", t=0.56)
    # barrels, crates, floats on the wall
    barrel(m, (1.72, 1.12, top), 0.19, 0.46, "wood", lid=False, seed=4)
    for k, (dx, dy, t) in enumerate(((0.05, 0.03, 12), (-0.07, 0.04, -14), (0.0, -0.08, 5))):
        fish(m, (1.72 + dx, 1.12 + dy, top + 0.50), 0.13, (math.sin(math.radians(t)) * 0.5, 0.15 * (k - 1), -1), (1, 0.4, 0), c=("sky", "coral", "mustard")[k], fin=("sea", "mustard", "coral")[k])
    crate(m, (1.02, -1.10, top), 0.42, 8, seed=2)
    crate(m, (0.64, -1.12, top), 0.34, -14, "wood", "wood_dark", seed=5)
    crate(m, (1.00, -1.10, top + 0.35), 0.30, 28, "#C98F55", "wood", seed=7)
    for x, c, c2, z in ((0.72, "coral", "paper", 1.42), (0.95, "mustard", NAVY, 1.32), (1.17, "sky", "paper", 1.44)):
        buoy_float(m, (x, -hy - 0.10, z), 0.075, 0.24, c, c2)
        pipe(m, (x, -hy - 0.10, z + 0.13), (x, -hy - 0.02, z + 0.26), 0.010, None, ROPE, MATTE, 0, 4)
    for x, c, c2, z in ((0.80, "mustard", "paper", 1.40), (1.08, "coral", NAVY, 1.44)):
        buoy_float(m, (x, hy + 0.10, z), 0.075, 0.24, c, c2)
        pipe(m, (x, hy + 0.10, z + 0.13), (x, hy + 0.02, z + 0.26), 0.010, None, ROPE, MATTE, 0, 4)
    # bunting from the gallery down to the lamp post
    bunting(m, T + polar(1.19, 45, 6.97), (1.96, 0.86, 2.58), 0.55, 12, size=0.24, end=0)
    return m


@model
def machine_lighthouse_lamp():
    m = Model("machine_lighthouse_lamp", 41)
    m.ao = 0.4
    t = m.lathe([(0, -0.43), (0.34, -0.43), (0.36, -0.39), (0.36, -0.34), (0.26, -0.30), (0, -0.30)], c="brass", mat=METAL, n=16)
    for i in range(8):
        m.ball(0.022, polar(0.31, 45 * i, -0.335), "steel_dark", METAL, 0, 0)
    prof = [(0, -0.30)]
    for i in range(7):  # stepped lens rings
        z = -0.29 + i * 0.083
        q = 0.235 + 0.075 * math.sin(math.pi * (i + 0.5) / 7)
        prof += [(q - 0.030, z), (q, z + 0.030), (q, z + 0.056), (q - 0.030, z + 0.083)]
    prof += [(0, 0.292)]
    lens = m.lathe(prof, c="glow_warm", mat=GLASS, glow=1.0, n=16)
    lens.paint("#FFC96B", glow=0.8, where=lambda c, n: abs(n.z) > 0.55)
    for s in (1, -1):  # bull's eyes: these throw the two beams
        q = m.lathe([(0.225, 0.20), (0.255, 0.245), (0.240, 0.30), (0.205, 0.335), (0.200, 0.315), (0.150, 0.350), (0.145, 0.330), (0.085, 0.375), (0, 0.390)], (0, 0, 0), (0, 90 * s, 0),
                    "#FFF3C9", GLASS, 1.0, 16)
        q.paint("brass", glow=0.0, mat=METAL, where=lambda c, n: math.hypot(c.y, c.z) > 0.212)
        q.paint("#FFC96B", glow=0.8, where=lambda c, n: math.hypot(c.y, c.z) < 0.212 and abs(n.x) < 0.8)
    for a in (45, 135, 225, 315):
        d = polar(0.335, a)
        pipe(m, d + Vector((0, 0, -0.36)), d + Vector((0, 0, 0.34)), 0.020, None, "brass", METAL, 0, 6)
    m.lathe([(0, 0.285), (0.24, 0.29), (0.36, 0.32), (0.36, 0.36), (0.22, 0.42), (0.07, 0.46), (0.05, 0.50), (0, 0.50)], c="brass", mat=METAL, n=16)
    return m


# ---------------------------------------------------------------- drill
@model
def machine_drill():
    m = start("machine_drill", 42)
    rr = random.Random(8)
    yel, yel_d = "mustard", "#C48A1C"
    # foundation, deck with a hole
    m.lathe([(1.80, -0.6), (1.84, 0.0), (1.78, 0.12)] + disc_profile(1.78, 0.12, 4)[1:], c="rock_dark", n=22)
    stones(m, (0, 0, 0), 1.98, -0.42, 0.156, 20, 0.40, 11)
    deck(m, (0, 0, 0), 1.62, 0.24, 0.22, 0.12, "wood", 0.80, 3)
    m.lathe([(0.74, 0.13), (0.90, 0.13), (0.94, 0.30), (0.86, 0.35), (0.76, 0.33), (0.72, 0.24), (0.68, 0.14)], c="steel_dark", mat=METAL, n=18)
    m.cyl(0.74, 0.74, 0.02, (0, 0, 0.135), c="#1B1820", n=18)
    for i in range(12):
        a = 30 * i
        rivet(m, polar(0.86, a, 0.345), (0, 0, 1), 0.032, "brass")
    for i in range(9):  # rubble round the hole
        a = 40 * i + rr.uniform(-10, 10)
        s = rr.uniform(0.07, 0.13)
        m.rock(s, polar(rr.uniform(0.56, 0.68), a, 0.17), rr.choice(("ore", "rock_red", "#8C5A44")), 0, 0.25, seed=i)
    # derrick
    hb, ht, zb, zt = 1.16, 0.36, 0.22, 3.62
    corner = lambda sx, sy, z: Vector((sx, sy, 0)) * (hb + (ht - hb) * (z - zb) / (zt - zb)) + Vector((0, 0, z))
    signs = ((1, 1), (-1, 1), (-1, -1), (1, -1))
    for sx, sy in signs:
        beam(m, corner(sx, sy, zb - 0.05), corner(sx, sy, zt), 0.15, 0.15, yel, SATIN, bevel=0.025, up=(sx, -sy, 0))
        m.box((0.40, 0.40, 0.10), corner(sx, sy, zb + 0.05), c="steel_dark", mat=METAL, bevel=0.025)
        for dx, dy in ((0.13, 0.13), (-0.13, 0.13), (-0.13, -0.13), (0.13, -0.13)):
            rivet(m, corner(sx, sy, zb + 0.10) + Vector((dx, dy, 0)), UP, 0.028, "brass")
    levels = [1.70, 2.58, 3.42]
    for k, z in enumerate(levels):
        for i in range(4):
            a, b = signs[i], signs[(i + 1) % 4]
            beam(m, corner(*a, z), corner(*b, z), 0.10, 0.10, yel if k % 2 else "paper", SATIN)
    for i in range(4):  # knee braces instead of crosses in the lowest bay: the bit must be seen
        a, b = signs[i], signs[(i + 1) % 4]
        for p, q in ((a, b), (b, a)):
            beam(m, corner(*p, 1.16), corner(*p, levels[0]).lerp(corner(*q, levels[0]), 0.27), 0.07, 0.07, yel_d, SATIN)
    for k, (za, zz) in enumerate(((levels[0], levels[1]), (levels[1], levels[2]))):
        for i in range(4):
            a, b = signs[i], signs[(i + 1) % 4]
            beam(m, corner(*a, za), corner(*b, zz), 0.055, 0.055, yel_d, SATIN)
            if k < 1:
                beam(m, corner(*b, za), corner(*a, zz), 0.055, 0.055, yel_d, SATIN)
    # crown: platform, wheel, flag, lamp
    m.box((0.98, 0.98, 0.10), (0, 0, zt + 0.02), c="paper", mat=SATIN, bevel=0.025)
    m.lathe([(0.10, zt + 0.06), (0.20, zt + 0.07), (0.20, zt + 0.20), (0.13, zt + 0.24), (0.09, zt + 0.24)], c="brass", mat=METAL, n=10)
    for s in (1, -1):
        m.hull([(0.30, s * 0.20, zt + 0.06), (-0.30, s * 0.20, zt + 0.06), (0.10, s * 0.20, zt + 0.52), (-0.10, s * 0.20, zt + 0.52),
                (0.30, s * 0.15, zt + 0.06), (-0.30, s * 0.15, zt + 0.06), (0.10, s * 0.15, zt + 0.52), (-0.10, s * 0.15, zt + 0.52)], yel, SATIN)
    wh = m.lathe([(0, -0.07), (0.27, -0.07), (0.27, -0.035), (0.21, 0.0), (0.27, 0.035), (0.27, 0.07), (0, 0.07)], (0, 0, zt + 0.44), (90, 0, 0), "coral", SATIN, 0, 16)
    m.cyl(0.05, 0.05, 0.46, (0, 0, zt + 0.44), (90, 0, 0), "brass", METAL, 0, 8)
    lantern(m, (0.40, -0.40, zt + 0.168), 0.095, light="coral", hang=False)
    pipe(m, (-0.42, 0.42, zt), (-0.42, 0.42, zt + 0.78), 0.018, None, "steel_dark", METAL, 0, 5)
    pennant(m, (-0.42, 0.42, zt + 0.76), (-0.42, 0.42, zt + 0.50), 0.42, "coral", (-0.35, 0.94, 0.05), 0.016)
    # engine at the back
    ex = -1.22
    m.box((0.62, 0.92, 0.62), (ex, 0, 0.60), c="sea", mat=SATIN, bevel=0.06)
    m.box((0.66, 0.96, 0.10), (ex, 0, 0.30), c="steel_dark", mat=METAL, bevel=0.02)
    for i in range(5):
        m.box((0.03, 0.50, 0.035), (ex - 0.315, 0, 0.45 + i * 0.08), c="#1E655F", mat=MATTE)
    for y in (-0.26, 0.0, 0.26):
        m.lathe([(0.10, 0.88), (0.11, 0.94), (0.10, 1.04), (0.05, 1.08), (0, 1.08)], (ex, y, 0), c="brass", mat=METAL, n=8)
    pipe(m, (ex - 0.10, 0.36, 0.85), (ex - 0.10, 0.36, 1.62), 0.060, 0.060, "steel_dark", METAL, 0, 8)
    m.lathe([(0.055, 1.58), (0.085, 1.60), (0.085, 1.66), (0.05, 1.72), (0.03, 1.72), (0, 1.66)], (ex - 0.10, 0.36, 0), c="coral", mat=SATIN, n=8)
    gauge(m, (ex + 0.02, -0.475, 0.68), (0, -1, 0), 0.13, 50)
    gear(m, 0.27, 10, 0.07, (ex + 0.18, 0.55, 0.62), (90, 0, 0), "brass", METAL)
    gear(m, 0.17, 8, 0.07, (ex + 0.18, 0.55, 1.02), (90, 0, 0), "steel", METAL)
    m.cyl(0.035, 0.035, 0.24, (ex + 0.18, 0.50, 0.62), (90, 0, 0), "steel_dark", METAL, 0, 8)
    m.box((0.10, 0.045, 0.36), (ex + 0.18, 0.475, 0.92), c="steel_dark", mat=METAL, bevel=0.01)
    m.cyl(0.030, 0.030, 0.17, (ex + 0.18, 0.535, 1.02), (90, 0, 0), "brass", METAL, 0, 8)
    # ore chute and tub at the front
    m.hull([(0.62, -0.24, 0.36), (0.62, 0.24, 0.36), (1.18, -0.20, 0.74), (1.18, 0.20, 0.74), (0.62, -0.24, 0.31), (0.62, 0.24, 0.31), (1.18, -0.20, 0.69), (1.18, 0.20, 0.69)], "steel", METAL)
    tub = Vector((1.48, 0, 0.26))
    m.hull([tub + Vector((x * a, y * b, z)) for x in (1, -1) for y in (1, -1) for a, b, z in ((0.24, 0.32, 0.10), (0.34, 0.42, 0.46))], "coral", SATIN, bevel=0.02)
    m.box((0.74, 0.90, 0.05), tub + Vector((0, 0, 0.47)), c="paper", mat=SATIN, bevel=0.012)
    m.box((0.60, 0.74, 0.056), tub + Vector((0, 0, 0.47)), c="#7A4A35")
    for sx in (1, -1):
        for sy in (1, -1):
            m.cyl(0.11, 0.11, 0.06, tub + Vector((sx * 0.18, sy * 0.35, 0.09)), (90, 0, 0), "steel_dark", METAL, 0, 10)
    for i in range(10):
        s = rr.uniform(0.10, 0.15)
        q = m.rock(s, tub + Vector((rr.uniform(-0.20, 0.20), rr.uniform(-0.28, 0.28), 0.52 + rr.uniform(0, 0.10))), rr.choice(("ore", "#D9702B", "#F4A862")), 0, 0.22, seed=20 + i)
    return m


@model
def machine_drill_bit():
    m = Model("machine_drill_bit", 43)
    m.ao_dist = 0.18
    # rope up to the crown, swivel, round drive collar
    pipe(m, (0, 0, 0.62), (0, 0, 1.86), 0.030, None, ROPE, MATTE, 0, 6)
    m.lathe([(0, 0.40), (0.10, 0.40), (0.12, 0.50), (0.09, 0.60), (0.05, 0.68), (0, 0.69)], c="brass", mat=METAL, n=10)
    b = m.lathe([(0, -0.30), (0.20, -0.30), (0.26, -0.22), (0.26, 0.26), (0.20, 0.36), (0.12, 0.42), (0, 0.42)], c="coral", mat=SATIN, n=16)
    b.paint("paper", where=lambda c, n: -0.05 < c.z < 0.1 and abs(n.z) < 0.5)
    m.torus(0.262, 0.024, (0, 0, 0.27), c="brass", mat=METAL, n=16, m=5)
    m.torus(0.262, 0.024, (0, 0, -0.21), c="brass", mat=METAL, n=16, m=5)
    for i in range(4):
        d = polar(1, 90 * i)
        pipe(m, d * 0.22 + Vector((0, 0, 0.02)), d * 0.44 + Vector((0, 0, 0.02)), 0.030, None, "steel_dark", METAL, 0, 6)
        m.ball(0.060, d * 0.45 + Vector((0, 0, 0.02)), "mustard", SATIN, 0, 1)
    # cone and flight
    core = m.lathe([(0, -1.98), (0.07, -1.86), (0.15, -1.50), (0.19, -1.05), (0.20, -0.62), (0.18, -0.40), (0.18, -0.28)], c="#707A96", mat=METAL, n=12)
    vary(core, 0.06, 2)
    turns, k = 3.4, 64
    pts, size = [], []
    for i in range(k + 1):
        t = i / k
        z = -0.46 - 1.40 * t
        w = 0.60 * (1 - t) ** 0.62 + 0.05
        r = 0.10 + w * 0.5
        pts.append(polar(r, -360 * turns * t, z))
        size.append(w)
    p = sweep(m, pts, [(-0.5, -0.06), (0.5, -0.045), (0.5, 0.045), (-0.5, 0.06)], UP, size=size, c="steel_light", mat=METAL)
    for i, f in enumerate(p.faces[:-2]):  # painted edge, alternating so that the turning is easy to see
        if i % 4 in (1, 3) and (f.calc_center_median().xy.length > size[i // 4] * 0.75):
            f[m.lcol] = Vector(col("coral" if (i // 4) % 8 < 4 else "paper"))
            f[m.lrough], f[m.lmetal] = SATIN
    # the bent faces above and below would shine like a saw blade when flat shaded: smooth them, but keep the rim sharp
    side = {f: i % 4 for i, f in enumerate(p.faces[:-2])}
    for f, i in side.items():
        f.smooth = i in (0, 2)
    bmesh.ops.split_edges(m.bm, edges=[e for e in {e for f in side for e in f.edges} if len({side.get(f, 9) for f in e.link_faces}) > 1])
    m.lathe([(0, -2.08), (0.05, -1.96), (0.085, -1.80), (0.06, -1.74), (0, -1.74)], c="brass", mat=POLISHED, n=6)
    return m


# ---------------------------------------------------------------- crusher bowl
@model
def machine_crusher():
    m = start("machine_crusher", 44, 0.16)
    n = 48
    rr = random.Random(2)
    out = m.lathe([(3.10, -0.6), (3.12, -0.05), (2.96, 0.10), (2.96, 0.46), (3.22, 0.72), (3.22, 0.84)], c="steel", mat=METAL, n=n)
    out.paint("steel_dark", where=lambda c, nn: 0.10 < c.z < 0.46)
    out.paint("sea", mat=SATIN, where=lambda c, nn: c.z > 0.5)
    rim = m.lathe([(3.18, 0.80), (3.36, 0.82), (3.40, 0.90), (3.38, 1.00), (3.28, 1.06), (3.02, 1.07), (2.76, 1.02), (2.70, 0.94)], c="coral", mat=SATIN, n=n)
    seg = lambda c: int((math.degrees(math.atan2(c.y, c.x)) % 360) // 15)
    rim.paint(lambda c, nn: "coral" if seg(c) % 2 else "paper")
    # bowl: rings of colour like a target
    bowl = m.lathe([(2.77, 1.005), (2.40, 0.82), (2.06, 0.66), (1.74, 0.52), (1.42, 0.40), (1.22, 0.33), (1.15, 0.24), (0.8, 0.24), (0.4, 0.24), (0, 0.24)], c="steel", mat=METAL, n=n)
    bowl.paint(lambda c, nn: "steel" if seg(c) % 2 else "#7C869F")
    bowl.paint("paper", mat=SATIN, where=lambda c, nn: 1.72 < c.xy.length < 2.06)
    bowl.paint("coral", mat=SATIN, where=lambda c, nn: 1.22 < c.xy.length < 1.72)
    bowl.paint("#2C3350", mat=METAL, where=lambda c, nn: c.xy.length < 1.2)
    # teeth in two rows
    for cnt, r0, z0, s, h, off in ((16, 2.38, 0.80, 0.17, 0.42, 0), (12, 1.50, 0.42, 0.15, 0.36, 15)):
        for i in range(cnt):
            a = 360 * i / cnt + off
            d, t = polar(1, a), polar(1, a + 90)
            o = polar(r0, a, z0)
            sl = Vector((0, 0, 0.47))
            tip = o + Vector((0, 0, h)) - d * 0.17
            f = m.hull([o + (d + sl) * s - Vector((0, 0, 0.05)), o - (d + sl) * s - Vector((0, 0, 0.05)), o + t * s * 0.86 - Vector((0, 0, 0.05)), o - t * s * 0.86 - Vector((0, 0, 0.05)),
                        tip + t * 0.03, tip - t * 0.03], "steel_light", METAL)
            f.paint("brass", where=lambda c, nn: c.z > z0 + h * 0.75)
    # buttresses, fenders made of old tyres, rope
    for i in range(12):
        a = 30 * i + 15
        d = polar(1, a)
        m.hull([d * 2.94 + polar(s, a + 90) + Vector((0, 0, z)) for s in (0.11, -0.11) for z in (0.0, 0.70)] + [d * 3.34 + polar(s, a + 90) + Vector((0, 0, z)) for s in (0.11, -0.11) for z in (-0.60, 0.05)]
               + [d * 3.24 + polar(s, a + 90) + Vector((0, 0, 0.72)) for s in (0.11, -0.11)], NAVY, SATIN)
        rivet(m, d * 3.286 + Vector((0, 0, 0.40)), d, 0.045, "brass")
    for i in range(12):
        a = 30 * i
        d = polar(1, a)
        if i % 3 == 0:
            continue
        m.torus(0.185, 0.085, d * 3.10 + Vector((0, 0, 0.30)), (0, 90, a), "#343A52", MATTE, 0, 12, 6)
        m.cyl(0.115, 0.115, 0.05, d * 3.06 + Vector((0, 0, 0.30)), (0, 90, a), "#22273C", MATTE, 0, 10)
        for s in (1, -1):
            pipe(m, d * 3.155 + polar(0.05 * s, a + 90) + Vector((0, 0, 0.42)), d * 3.235 + polar(0.05 * s, a + 90) + Vector((0, 0, 0.83)), 0.022, None, ROPE, MATTE, 0, 5)
    # outlet hatches with gravel on two sides
    for a in (90, 270):
        d, t = polar(1, a), polar(1, a + 90)
        m.box((0.30, 0.72, 0.42), d * 3.02 + Vector((0, 0, 0.30)), (0, 0, a), "mustard", SATIN, 0, 0.03)
        m.box((0.06, 0.52, 0.26), d * 3.17 + Vector((0, 0, 0.28)), (0, 0, a), "#22273C", MATTE)
        hazard(m, d * 3.171 + Vector((0, 0, 0.46)), t, UP, 0.70, 0.08, 0.10)
        for k in range(8):
            m.rock(rr.uniform(0.05, 0.10), d * rr.uniform(3.14, 3.30) + t * rr.uniform(-0.24, 0.24) + Vector((0, 0, rr.uniform(0.02, 0.14))), rr.choice(("ore", "alloy", "rock_light", "crystal", "ice")), 0, 0.2, seed=k + a)
    # beacons, 0 and 180 degrees apart from the hatches
    for a in (0, 180):
        d = polar(1, a)
        m.box((0.34, 0.50, 0.46), d * 3.06 + Vector((0, 0, 0.28)), (0, 0, a), "sea", SATIN, 0, 0.04)
        gauge(m, d * 3.235 + Vector((0, 0, 0.32)), d, 0.13, 20 if a else -50)
    for i in range(4):
        d = polar(1, 45 + 90 * i)
        m.lathe([(0.10, 1.04), (0.10, 1.12), (0.075, 1.14)], d * 3.16, c="brass", mat=METAL, n=8)
        m.lathe([(0.075, 1.12), (0.080, 1.19), (0.045, 1.25), (0, 1.27)], d * 3.16, c=WARM, mat=GLOSS, glow=0.85, n=8)
    return m


@model
def machine_crusher_rotor():
    m = start("machine_crusher_rotor", 45, 0.25)
    m.ground = -0.02
    m.lathe([(0, 0.0), (1.02, 0.0), (1.06, 0.05), (1.02, 0.12), (0.80, 0.16)], c="steel_dark", mat=METAL, n=24)
    cone = m.lathe([(0.98, 0.10), (0.82, 0.22), (0.58, 0.48), (0.38, 0.80), (0.27, 1.02), (0.0, 1.04)], c="steel", mat=METAL, n=24)
    for f in cone.faces:  # spiral stripes
        ce = f.calc_center_median()
        i = int((math.degrees(math.atan2(ce.y, ce.x)) % 360) // 15)
        j = 0 if ce.z < 0.17 else 1 if ce.z < 0.36 else 2 if ce.z < 0.66 else 3
        f[m.lcol] = Vector(col("coral" if ((i + j) // 2) % 3 == 0 else "paper" if ((i + j) // 2) % 3 == 1 else "steel"))
    # three sweeping arms with teeth
    for k in range(3):
        a0 = 120 * k
        pts = [polar(0.50 + 0.52 * t, a0 + 46 * t, 0.40 - 0.18 * t) for t in (0, 0.25, 0.5, 0.75, 1.0)]
        sweep(m, pts, rect(0.24, 0.26, 0.05), UP, size=[1.2, 1.1, 1.0, 0.9, 0.7], c=NAVY, mat=SATIN)
        for t in (0.42, 0.70, 0.97):
            o = polar(0.50 + 0.52 * t, a0 + 46 * t, 0.50 - 0.18 * t)
            m.lathe([(0.105, -0.05), (0.09, 0.02), (0.0, 0.24)], o, c="brass", mat=METAL, n=6)
    # bull's eye on top
    m.lathe([(0.26, 0.97), (0.33, 1.02), (0.30, 1.09), (0.20, 1.12)], c="brass", mat=METAL, n=16)
    m.lathe([(0.225, 1.09), (0.185, 1.17), (0.10, 1.21), (0, 1.22)], c="mustard", mat=GLOSS, glow=0.35, n=16)
    return m


# ---------------------------------------------------------------- scrap magnet
@model
def machine_scrapper():
    m = start("machine_scrapper", 46)
    rr = random.Random(5)
    X = Vector((-0.35, 0, 0))
    m.lathe([(1.88, -0.6), (1.92, 0.0), (1.86, 0.10)] + disc_profile(1.86, 0.10, 4)[1:], c="#8C8795", n=22)
    stones(m, (0, 0, 0), 2.04, -0.42, 0.14, 19, 0.38, 21, c=("#A19AA6", "#8C8795", "#B9B2BC", "#7A7585"))
    # riveted mast on a stepped foot
    m.lathe([(0.98, 0.08), (0.98, 0.20), (0.90, 0.26), (0.62, 0.30), (0.40, 0.31)], X, c="steel_dark", mat=METAL, n=16)
    for i in range(8):
        rivet(m, X + polar(0.80, 45 * i + 22, 0.265), UP, 0.05, "brass")
    r = lambda z: 0.46 - 0.10 * (z - 0.28) / 2.4
    mast = m.lathe([(r(0.28), 0.28), (r(1.0), 1.0), (r(1.8), 1.8), (r(2.62), 2.62)], X, c="sea", mat=SATIN, n=12)
    vary(mast, 0.04, 3)
    for z in (0.62, 1.40, 2.10):
        m.lathe([(r(z) - 0.02, z - 0.06), (r(z) + 0.035, z - 0.05), (r(z) + 0.033, z + 0.05), (r(z) - 0.02, z + 0.06)], X, c="#1E655F", mat=SATIN, n=12)
        for i in range(12):
            if i % 2 == 0:
                rivet(m, X + polar((r(z) + 0.034) * math.cos(math.pi / 12) - 0.003, 30 * i + 15, z), polar(1, 30 * i + 15), 0.026, "brass")
    # slewing ring
    m.lathe([(0.40, 2.56), (0.60, 2.66), (0.62, 2.72), (0.62, 2.82), (0.56, 2.86), (0.28, 2.86), (0, 2.86)], X, c="brass", mat=METAL, n=20)
    for i in range(16):
        m.box((0.07, 0.07, 0.10), X + polar(0.63, 22.5 * i, 2.77), (0, 0, 22.5 * i), "brass", METAL)
    # struts
    for a in (45, 135, 225, 315):
        beam(m, X + polar(1.02, a, 0.14), X + polar(0.38, a, 1.36), 0.11, 0.11, "#1E655F", SATIN, bevel=0.02)
        m.box((0.26, 0.26, 0.10), X + polar(1.04, a, 0.15), (0, 0, a), "steel_dark", METAL, bevel=0.02)
    # ladder
    a = -90
    for s in (1, -1):
        pipe(m, X + polar(0.56, a, 0.16) + polar(0.13 * s, a + 90), X + polar(0.46, a, 2.60) + polar(0.13 * s, a + 90), 0.020, None, "mustard", SATIN, 0, 5)
    for i in range(9):
        z = 0.40 + i * 0.25
        q = 0.56 - 0.10 * (z - 0.16) / 2.44
        pipe(m, X + polar(q, a, z) + polar(0.13, a + 90), X + polar(q, a, z) + polar(-0.13, a + 90), 0.015, None, "mustard", SATIN, 0, 5)
    # switch box with a lever
    o = X + polar(0.52, 38, 0.90)
    m.box((0.18, 0.34, 0.42), o, (0, 0, 38), "mustard", SATIN, bevel=0.03)
    hazard(m, o + polar(0.092, 38, -0.13), polar(1, 128), UP, 0.30, 0.09, 0.10)
    m.cyl(0.035, 0.035, 0.03, o + polar(0.10, 38, 0.10) + polar(0.07, 128), aim_z(polar(1, 38)), "coral", GLOSS, 0.9, 8)
    m.cyl(0.035, 0.035, 0.03, o + polar(0.10, 38, 0.10) + polar(-0.07, 128), aim_z(polar(1, 38)), "life", GLOSS, 0.9, 8)
    # scrap heap: things that used to be useful
    def bolt(at, d, s, c="alloy"):
        m.cyl(s, s, s * 0.8, at, aim_z(d), c, METAL, 0, 6)
        m.cyl(s * 0.5, s * 0.5, s * 2.6, Vector(at) + Vector(d).normalized() * s * 1.5, aim_z(d), shade(c, 0.85), METAL, 0, 8)

    # fridge door and a toaster, front left
    m.box((0.50, 0.12, 0.86), (0.92, -1.16, 0.42), (24, 8, 28), "sky", GLOSS, 0, 0.05)
    m.box((0.035, 0.04, 0.30), (1.13, -1.20, 0.52), (24, 8, 28), "steel_light", METAL, 0, 0.012)
    m.box((0.46, 0.30, 0.30), (1.28, -0.66, 0.242), (0, 0, -18), "paper", GLOSS, 0, 0.07)
    for s in (0.06, -0.06):
        m.box((0.32, 0.05, 0.02), Vector((1.28, -0.66, 0.397)) + polar(s, 72), (0, 0, -18), "ink", MATTE)
    toast = m.box((0.24, 0.035, 0.20), Vector((1.28, -0.66, 0.462)) + polar(0.06, 72), (0, 0, -18), "#C98A4B", MATTE, 0, 0.012)
    # tyre, gears, pipes, spring, tin can, car horn
    m.torus(0.30, 0.115, (0.98, 0.98, 0.24), (14, 10, 0), "#343A52", MATTE, 0, 14, 7)
    m.cyl(0.19, 0.19, 0.10, (0.98, 0.98, 0.24), (14, 10, 0), "steel_light", METAL, 0, 10)
    gear(m, 0.34, 10, 0.10, (1.42, 0.40, 0.30), (62, 0, 60), "brass", METAL)
    gear(m, 0.22, 8, 0.09, (1.60, 0.02, 0.17), (8, 0, 10), "rust", METAL)
    pipe(m, (0.42, 1.52, 0.17), (1.10, 1.42, 0.52), 0.085, None, "copper", METAL, 0, 10)
    m.torus(0.088, 0.026, (1.10, 1.42, 0.52), aim_z((0.68, -0.10, 0.35)), "copper", METAL, 0, 10, 5)
    pipe(m, (0.10, 1.56, 0.16), (0.72, 1.62, 0.18), 0.075, None, "steel", METAL, 0, 8)
    spring = [Vector((1.62, -0.28, 0.10)) + polar(0.10, 45 * i, 0.012 * i) for i in range(29)]
    sweep(m, spring, ngon(0.020, 5), c="alloy", mat=METAL)
    can = m.lathe([(0, -0.12), (0.10, -0.12), (0.10, 0.12), (0.09, 0.12), (0.085, 0.06), (0, 0.06)], (0.62, -1.62, 0.20), (0, 78, 40), "alloy", METAL, 0, 10)
    bolt((0.36, -1.40, 0.18), (0.3, -0.6, 0.35), 0.12)
    bolt((1.10, 0.20, 0.17), (0.8, 0.5, 0.2), 0.10, "rust")
    bolt((-1.30, 1.02, 0.17), (-0.4, 0.7, 0.3), 0.13)
    m.rock(0.20, (-1.52, -0.62, 0.18), "rust", 1, 0.3, seed=3)
    gear(m, 0.30, 9, 0.10, (-1.42, 0.40, 0.20), (12, -14, 0), "steel", METAL)
    crate(m, (-1.05, -1.22, 0.10), 0.48, 24, seed=9, open_top=True)
    for k, (dx, dy, c) in enumerate(((0.05, 0.08, "brass"), (-0.10, -0.06, "alloy"), (0.09, -0.10, "copper"), (-0.05, 0.10, "steel_light"))):
        bolt((-1.05 + dx, -1.22 + dy, 0.42 + 0.02 * k), (dx * 6, dy * 5, 1.0 - k * 0.4), 0.07, c)
    return m


@model
def machine_scrapper_arm():
    m = Model("machine_scrapper_arm", 47)
    m.ao_dist = 0.18
    tx = 2.10  # the magnet hangs this far out
    m.lathe([(0, -0.06), (0.52, -0.06), (0.54, 0.0), (0.50, 0.06), (0, 0.06)], c="steel_dark", mat=METAL, n=18)
    # rounded cab with a big window, seat of a very small operator
    cab = m.lathe([(0, 0.04), (0.34, 0.04), (0.40, 0.10), (0.41, 0.52), (0.36, 0.74), (0.24, 0.88), (0, 0.93)], (0.06, 0, 0), c="mustard", mat=SATIN, n=14)
    cab.scale(1.0, 0.92, 1.0)
    cab.paint(NAVY, where=lambda c, n: c.z < 0.1)
    for a, rr_ in ((-58, 0.18), (58, 0.18)):
        porthole(m, Vector((0.06, 0, 0.47)) + polar(0.375, a), polar(1, a), rr_)
    lantern(m, (0.06, 0, 1.02), 0.085, light="coral", hang=False)
    # lattice boom, rising to the tip
    A, B = Vector((0.30, 0, 0.42)), Vector((tx + 0.08, 0, 1.06))
    for s in (1, -1):
        beam(m, A + Vector((0, s * 0.17, -0.10)), B + Vector((0, s * 0.10, -0.07)), 0.075, 0.075, "sea", SATIN)
        beam(m, A + Vector((0, s * 0.17, 0.24)), B + Vector((0, s * 0.10, 0.10)), 0.075, 0.075, "sea", SATIN)
        k = 5
        for i in range(k):
            t0, t1 = i / k, (i + 1) / k
            lo = lambda t: (A + Vector((0, s * 0.17, -0.10))).lerp(B + Vector((0, s * 0.10, -0.07)), t)
            hi = lambda t: (A + Vector((0, s * 0.17, 0.24))).lerp(B + Vector((0, s * 0.10, 0.10)), t)
            beam(m, lo(t0) if i % 2 == 0 else hi(t0), hi(t1) if i % 2 == 0 else lo(t1), 0.045, 0.045, "#1E655F", SATIN)
    for t in (0.2, 0.4, 0.6, 0.8, 1.0):
        w = 0.17 + (0.10 - 0.17) * t
        for z0, z1 in ((-0.10, -0.07), (0.24, 0.10)):
            q = A.lerp(B, t) + Vector((0, 0, z0 + (z1 - z0) * t))
            beam(m, q + Vector((0, w, 0)), q - Vector((0, w, 0)), 0.045, 0.045, "#1E655F", SATIN)
    # tip wheel, king post with stays, counterweight
    m.lathe([(0, -0.05), (0.15, -0.05), (0.15, -0.025), (0.115, 0), (0.15, 0.025), (0.15, 0.05), (0, 0.05)], (tx, 0, 1.13), (90, 0, 0), "brass", METAL, 0, 14)
    for s in (1, -1):
        pipe(m, (tx, s * 0.12, 1.06), (tx, s * 0.05, 1.14), 0.03, None, "steel_dark", METAL, 0, 6)
        beam(m, (-0.02, s * 0.16, 0.80), (-0.28, s * 0.05, 1.42), 0.065, 0.065, "mustard", SATIN)
        pipe(m, (-0.28, s * 0.05, 1.40), (tx - 0.05, s * 0.05, 1.18), 0.014, None, "steel_dark", METAL, 0, 4)
        pipe(m, (-0.28, s * 0.05, 1.40), (-1.12, s * 0.12, 0.62), 0.014, None, "steel_dark", METAL, 0, 4)
        beam(m, (-0.20, s * 0.17, 0.30), (-1.18, s * 0.17, 0.30), 0.09, 0.12, "sea", SATIN)
    m.ball(0.06, (-0.28, 0, 1.43), "brass", METAL, 0, 1)
    m.box((0.46, 0.62, 0.52), (-1.06, 0, 0.36), c="coral", mat=SATIN, bevel=0.05)
    hazard(m, (-1.29, 0, 0.36), (0, -1, 0), UP, 0.52, 0.38, 0.20, "paper", "coral", lift=0.006)
    for s in (1, -1):
        hazard(m, (-1.06, s * 0.31, 0.36), (-s, 0, 0), UP, 0.36, 0.38, 0.20, "paper", "coral", lift=0.006)
    # cable and the horseshoe magnet
    pipe(m, (tx + 0.13, 0, 1.13), (tx + 0.02, 0, 0.30), 0.020, None, "steel_dark", METAL, 0, 5)
    o = Vector((tx, 0, -0.28))
    mark = set(m.bm.verts)
    m.lathe([(0, 0.36), (0.12, 0.36), (0.12, 0.42), (0.07, 0.46), (0.07, 0.56), (0.05, 0.62), (0, 0.62)], o, c="brass", mat=METAL, n=8)
    path = [Vector((0, 0.31 * math.cos(math.radians(a)), 0.05 + 0.31 * math.sin(math.radians(a)))) for a in range(0, 181, 20)]
    path = [Vector((0, 0.31, -0.36)), Vector((0, 0.31, -0.20))] + path + [Vector((0, -0.31, -0.20)), Vector((0, -0.31, -0.36))]
    turn = Matrix.Rotation(math.radians(28), 3, "Z")
    side = turn @ Vector((1, 0, 0))
    u = sweep(m, [o + turn @ q for q in path], rect(0.20, 0.23, 0.035), side, c="#E2402F", mat=GLOSS)
    u.paint("steel_light", mat=METAL, where=lambda c, n: c.z < o.z - 0.20)
    # what it has caught
    lo = lambda y, z, x=0.0: o + turn @ Vector((x, y, z))
    gear(m, 0.20, 9, 0.07, lo(0.30, -0.56), aim_z(turn @ Vector((0.9, 0.2, 0.3))), "brass", METAL)
    can = m.lathe([(0, -0.13), (0.09, -0.13), (0.09, 0.13), (0, 0.13)], lo(-0.31, -0.483, 0.02), (68, 20, 40), "alloy", METAL, 0, 10)
    can.paint("coral", mat=SATIN, where=lambda c, n: abs((c - lo(-0.31, -0.483, 0.02)).dot(Vector((0, 0, 1)))) < 0.05)
    m.cyl(0.085, 0.085, 0.07, lo(-0.16, -0.443, 0.05), (20, 34, 0), "steel", METAL, 0, 6)
    m.cyl(0.045, 0.045, 0.27, lo(-0.13, -0.545, 0.08), (20, 34, 0), "steel_dark", METAL, 0, 8)
    pipe(m, lo(0.12, -0.42), lo(0.02, -0.86, 0.04), 0.030, None, "copper", METAL, 0, 6)
    # a fork, because there is always a fork
    f0, f1 = lo(0.33, -0.74, 0.02), lo(0.42, -1.02, 0.05)
    fd = (f1 - f0).normalized()
    pipe(m, f0, f1, 0.014, None, "steel_light", METAL, 0, 5)
    fs = fd.cross(side).normalized()
    beam(m, f0 - fs * 0.045, f0 + fs * 0.045, 0.02, 0.014, "steel_light", METAL, up=side)
    for k in (-1, 0, 1):
        beam(m, f0 + fs * 0.04 * k, f0 + fs * 0.04 * k - fd * 0.11, 0.013, 0.012, "steel_light", METAL, up=side)
    vs = [v for v in m.bm.verts if v not in mark]
    kit.Part(m, vs, []).scale(1.36, about=o + Vector((0, 0, 0.62)))
    return m


# ---------------------------------------------------------------- dew catcher
@model
def machine_condenser():
    m = start("machine_condenser", 48)
    rr = random.Random(6)
    m.lathe([(1.58, -0.6), (1.62, 0.0), (1.56, 0.10)] + disc_profile(1.56, 0.10, 4)[1:], c="rock", n=20)
    stones(m, (0, 0, 0), 1.76, -0.42, 0.14, 17, 0.38, 31, c=("#A8B7BC", "#8FA0A8", "#C4CFD0", "#7C8E98"))
    # tank made of staves
    zb, h, R = 0.12, 1.42, 0.88
    m.cyl(R + 0.10, R + 0.10, 0.12, (0, 0, zb + 0.02), c="wood_dark", n=16)
    staves = m.lathe([(R * 0.95, zb + 0.06), (R, zb + 0.5), (R, zb + 0.95), (R * 0.95, zb + h), (R * 0.86, zb + h), (R * 0.86, zb + h - 0.12)], c="wood_light", n=24)
    tones = [tone("#C98F58", 0.10, rr) for _ in range(24)]
    for f in staves.faces:
        c = f.calc_center_median()
        f[m.lcol] = Vector(tones[int((math.degrees(math.atan2(c.y, c.x)) % 360) // 15)])
    w = m.lathe(disc_profile(R * 0.87, zb + h - 0.10, 3), c="#3FAEDD", mat=GLASS, glow=0.32, n=24)
    for z in (0.28, 0.74, 1.20):
        q = R * (0.975 if z != 0.74 else 1.0) + 0.012
        m.lathe([(q - 0.03, zb + z - 0.045), (q + 0.012, zb + z - 0.045), (q + 0.012, zb + z + 0.045), (q - 0.03, zb + z + 0.045)], c="brass", mat=METAL, n=24)
    # glowing gauge on the front
    gx = R + 0.10
    m.box((0.10, 0.30, 0.98), (R + 0.02, 0, zb + 0.72), c="paper", mat=SATIN, bevel=0.03)
    g = m.cyl(0.062, 0.062, 0.76, (gx, 0, zb + 0.72), c="#2FA8F0", mat=GLASS, glow=0.85, n=10)
    m.cyl(0.063, 0.063, 0.20, (gx, 0, zb + 1.00), c="#B9DDEA", mat=GLASS, glow=0.10, n=10)
    for z in (0.30, 1.14):
        m.cyl(0.085, 0.085, 0.08, (gx, 0, zb + z), c="brass", mat=METAL, n=10, bevel=0.012)
    for i in range(5):
        m.box((0.012, 0.05 if i % 2 else 0.08, 0.016), (gx - 0.024, 0.105, zb + 0.44 + i * 0.13), c="ink")
    # tap with a bucket
    a = -42
    d = polar(1, a)
    pipe(m, d * (R - 0.02) + Vector((0, 0, 0.52)), d * (R + 0.24) + Vector((0, 0, 0.52)), 0.040, None, "brass", METAL, 0, 8)
    pipe(m, d * (R + 0.22) + Vector((0, 0, 0.54)), d * (R + 0.22) + Vector((0, 0, 0.42)), 0.034, 0.028, "brass", METAL, 0, 8)
    m.box((0.05, 0.15, 0.03), d * (R + 0.16) + Vector((0, 0, 0.60)), (0, 0, a), "coral", SATIN, 0, 0.008)
    pipe(m, d * (R + 0.16) + Vector((0, 0, 0.545)), d * (R + 0.16) + Vector((0, 0, 0.60)), 0.013, None, "brass", METAL, 0, 5)
    m.ball(0.032, d * (R + 0.22) + Vector((0, 0, 0.375)), "ice", GLASS, 0.6, 1, (1, 1, 1.4))
    bucket(m, d * (R + 0.24) + Vector((0, 0, 0.12)), 0.135, 0.20, "coral", "paper", "ice", 0.5)
    # mast through the tank, wooden braces
    zt = 3.74
    m.lathe([(0.105, zb + h - 0.14), (0.095, 2.4), (0.080, zt)], c="wood_dark", n=8)
    for z in (1.98, 2.92):
        m.lathe([(0.08, z - 0.06), (0.125, z - 0.05), (0.125, z + 0.05), (0.08, z + 0.06)], c="brass", mat=METAL, n=8)
    # three billowing fog sails with gutters
    for k, az in enumerate((62, 180, 298)):
        d, t = polar(1, az), polar(1, az + 90)
        top0, top1 = d * 0.12 + Vector((0, 0, 3.16)), d * 1.46 + Vector((0, 0, 3.34))
        bot0, bot1 = d * 0.12 + Vector((0, 0, 1.86)), d * 1.72 + Vector((0, 0, 1.96))
        nu, nv = 6, 6
        belly = 0.30
        P = lambda u, v: bot0.lerp(bot1, u).lerp(top0.lerp(top1, u), v) + t * belly * math.sin(math.pi * min(1.0, u * 1.02)) * math.sin(math.pi * v) * (1.15 - 0.3 * v)
        for side in (1, -1):
            bv, bf = m._snap()
            V = [[m.bm.verts.new(P(i / nu, j / nv) + t * 0.008 * side) for j in range(nv + 1)] for i in range(nu + 1)]
            for i in range(nu):
                for j in range(nv):
                    q = [V[i][j], V[i + 1][j], V[i + 1][j + 1], V[i][j + 1]]
                    m.bm.faces.new(q if side < 0 else q[::-1])
            cloth = m._add(bv, bf, "paper", MATTE, 0, False)
            for q, f in enumerate(cloth.faces):
                i, j = q // nv, q % nv
                f[m.lcol] = Vector(tone(("sky", "paper")[j % 2] if not (i == 4 and j == 2) else "mustard", 0.035, rr))
        # spars, leech rope with rings
        beam(m, top0 - d * 0.06, top1 + d * 0.10, 0.060, 0.060, "wood", MATTE, up=t)
        beam(m, bot0 - d * 0.06, bot1 + d * 0.10, 0.060, 0.060, "wood", MATTE, up=t)
        pipe(m, top1 + d * 0.03, bot1 + d * 0.03, 0.016, None, ROPE, MATTE, 0, 5)
        m.ball(0.050, top1 + d * 0.12, "coral", SATIN, 0, 0)
        m.ball(0.050, bot1 + d * 0.12, "coral", SATIN, 0, 0)
        # brass gutter back to the tank, with drops of dew
        g0, g1 = bot1 + Vector((0, 0, -0.10)) - d * 0.06, d * 0.62 + Vector((0, 0, zb + h + 0.05))
        beam(m, g0, g1, 0.12, 0.022, "brass", METAL)
        beam(m, g0 + t * 0.06 + Vector((0, 0, 0.026)), g1 + t * 0.06 + Vector((0, 0, 0.026)), 0.016, 0.06, "brass", METAL)
        beam(m, g0 - t * 0.06 + Vector((0, 0, 0.026)), g1 - t * 0.06 + Vector((0, 0, 0.026)), 0.016, 0.06, "brass", METAL)
        for f in (0.12, 0.42, 0.74):
            q = g0.lerp(g1, f) + Vector((0, 0, 0.035))
            m.ball(0.032, q, "ice", GLASS, 0.6, 0, (1, 1, 0.8))
        pipe(m, d * 1.44 + Vector((0, 0, 0.0)), g0 + Vector((0, 0, -0.02)), 0.032, 0.026, "wood_dark", MATTE, 0, 6)
    # head of the wind wheel with a tail fin
    m.box((0.62, 0.24, 0.24), (0.10, 0, zt), c="coral", mat=SATIN, bevel=0.05)
    m.lathe([(0.10, 0.36), (0.12, 0.40), (0.12, 0.44), (0.06, 0.46), (0, 0.46)], (0, 0, zt), (0, 90, 0), "brass", METAL, 0, 10)
    pipe(m, (-0.16, 0, zt), (-0.86, 0, zt + 0.10), 0.028, None, "steel_dark", METAL, 0, 6)
    tail = m.slab([(0.10, -0.06), (0.10, 0.06), (-0.12, 0.16), (-0.42, 0.34), (-0.34, 0.0), (-0.42, -0.34), (-0.12, -0.16)], 0.035, (-0.86, 0, zt + 0.10), (90, 0, 0), "coral", SATIN, 0, 0.008)
    tail.paint("paper", where=lambda c, n: c.x < -1.10)
    return m


@model
def machine_condenser_fan():
    m = Model("machine_condenser_fan", 49)
    m.ao = 0.4
    m.lathe([(0, -0.05), (0.13, -0.05), (0.15, 0.0), (0.12, 0.08), (0.05, 0.13), (0, 0.14)], (0, 0, 0), (0, 90, 0), "brass", METAL, 0, 12)
    n = 10
    for i in range(n):
        a = TAU * i / n
        d = Vector((0, math.cos(a), math.sin(a)))
        t = Vector((0, -math.sin(a), math.cos(a)))
        tw = (t * 0.90 + Vector((0.42, 0, 0))).normalized()
        nrm = d.cross(tw).normalized()
        q = [d * 0.13 - tw * 0.045, d * 0.13 + tw * 0.045, d * 0.66 + tw * 0.125, d * 0.70, d * 0.66 - tw * 0.125]
        b = m.hull([p + nrm * 0.007 for p in q] + [p - nrm * 0.007 for p in q], "paper" if i % 2 else "sky", SATIN)
    for r, c in ((0.40, "brass"), (0.60, "coral")):
        sweep(m, [Vector((-0.012 if r < 0.5 else 0.0, r * math.cos(TAU * i / 20), r * math.sin(TAU * i / 20))) for i in range(20)], ngon(0.014, 5), (1, 0, 0), True, c=c, mat=METAL if r < 0.5 else SATIN)
    return m


# ---------------------------------------------------------------- crystal kiln
@model
def machine_kiln():
    m = start("machine_kiln", 50)
    rr = random.Random(12)
    m.lathe([(1.82, -0.6), (1.86, 0.0), (1.80, 0.10)] + disc_profile(1.80, 0.10, 4)[1:], c="rock_dark", n=22)
    stones(m, (0, 0, 0), 1.98, -0.42, 0.14, 19, 0.38, 41, c=("#8E7F78", "#A3938A", "#766860", "#B5A79B"), skip=lambda a: a < 14 or a > 346)
    # beehive: courses of brick, each one stepping in a little
    courses, n = 12, 40
    z0, last = 0.10, 76.0
    ring_ = [(1.42 * math.cos(math.radians(last * i / courses)) ** 0.85, z0 + 2.42 * math.sin(math.radians(last * i / courses)) / math.sin(math.radians(last))) for i in range(courses + 1)]
    zs = [z for _, z in ring_]

    def R(z):
        for (ra, za), (rb, zz) in zip(ring_, ring_[1:]):
            if za <= z <= zz:
                return ra + (rb - ra) * (z - za) / (zz - za)
        return ring_[-1][0]

    prof = []
    for i in range(courses):
        prof += [(ring_[i][0] + 0.022, zs[i]), (ring_[i + 1][0] + 0.002, zs[i + 1] + 0.002)]
    prof += [(0.2, zs[-1] + 0.03), (0, zs[-1] + 0.03)]
    dome = m.lathe(prof, c="rust", n=n)
    tones = {}
    for f in dome.faces:
        c = f.calc_center_median()
        j = next((k for k in range(courses) if zs[k] - 0.001 <= c.z <= zs[k + 1] + 0.001), courses)
        i = int((math.degrees(math.atan2(c.y, c.x)) % 360) // (360 / n))
        key = ((i + (j % 2)) // 2, j)
        if key not in tones:
            tones[key] = tone(rr.choice(BRICKS), 0.05, rr)
        f[m.lcol] = Vector(tones[key] if j < courses else shade(BRICKS[2], 0.75))
    for z in (0.80, 1.72):  # iron hoops, open at the mouth
        q, q2 = R(z + 0.02) + 0.03, R(z + 0.12) + 0.03
        hoop = m.lathe([(q - 0.06, z + 0.02), (q + 0.018, z + 0.02), (q2 + 0.018, z + 0.12), (q2 - 0.06, z + 0.12)], c="steel_dark", mat=METAL, n=n)
        cut(m, hoop, lambda c, nn: c.x > 0 and abs(c.y) < 0.46 and c.z < 1.02)
        for i in range(0, 10):
            if z > 1 or 40 < 36 * i + 18 < 320:
                rivet(m, polar((q + q2) / 2 + 0.014, 36 * i + 18, z + 0.07), polar(1, 36 * i + 18), 0.028, "brass")
    # mouth
    w, h, x0, x1 = 0.76, 0.92, 0.86, 1.66
    cut(m, dome, lambda c, nn: c.x > 0 and abs(c.y) < 0.40 and c.z < 1.02)
    arch = [(-w / 2, 0.12), (-w / 2, h - w / 2)] + [(-w / 2 * math.cos(math.pi * i / 8), h - w / 2 + 0.12 + w / 2 * math.sin(math.pi * i / 8)) for i in range(0, 9)] + [(w / 2, h - w / 2), (w / 2, 0.12)]
    bv, bf = m._snap()
    a_ = [m.bm.verts.new((x1, y, z)) for y, z in arch]
    b_ = [m.bm.verts.new(((x0 + x1) / 2, y, z)) for y, z in arch]
    c_ = [m.bm.verts.new((x0, y, z)) for y, z in arch]
    for i in range(len(arch)):
        k = (i + 1) % len(arch)
        m.bm.faces.new([a_[i], b_[i], b_[k], a_[k]])
        m.bm.faces.new([b_[i], c_[i], c_[k], b_[k]])
    m.bm.faces.new(c_[::-1])
    tun = m._add(bv, bf, "#FF9A3C", MATTE, 0.9, False)
    tun.paint("#D9622E", glow=0.45, where=lambda c, nn: c.x > (x0 + x1) / 2 and abs(nn.x) < 0.5)
    tun.paint("#FFD27A", glow=1.0, where=lambda c, nn: abs(nn.x) > 0.9)
    for i in range(11):  # embers
        s = rr.uniform(0.06, 0.11)
        m.rock(s, (rr.uniform(1.0, 1.52), rr.uniform(-0.28, 0.28), 0.13 + s * 0.3), rr.choice(("#FF7A2E", "#FFB347", "#5A2A20", "#C2401F")), 0, 0.2, seed=i).paint(None, glow=0.8 if i % 3 else 0.2)
    # porch of big bricks
    k = 11
    for i in range(k):
        a = math.pi * (i + 0.5) / k
        q = w / 2 + 0.13
        m.box((0.40, 0.25, 0.165), (1.50, -q * math.cos(a), h - w / 2 + 0.12 + q * math.sin(a)), (math.degrees(math.pi - a), 0, 0), tone(("rock_light", "#D8C3A0", "#B9A88F")[i % 3], 0.04, rr), MATTE, 0, 0.022)
    for s in (1, -1):
        for i in range(3):
            m.box((0.40, 0.25, 0.185), (1.50, s * (w / 2 + 0.13), 0.21 + i * 0.193), (0, 0, 0), tone(("#D8C3A0", "rock_light", "#B9A88F")[i], 0.04, rr), MATTE, 0, 0.022)
    m.box((0.36, 1.30, 0.13), (1.60, 0, 0.06), c="rock_light", bevel=0.03)
    # three stubby chimneys and the cradle for the crystal
    for a, zc, rc in ((78, 2.62, 0.17), (180, 2.86, 0.20), (282, 2.62, 0.17)):
        o = polar(0.88, a)
        c = m.lathe([(rc * 1.12, 1.45), (rc * 1.02, zc - 0.22), (rc * 1.02, zc - 0.10)], o, c="rust", n=10)
        cs = c.faces
        for f in cs:
            f[m.lcol] = Vector(tone(rr.choice(BRICKS), 0.05, rr))
        t = m.lathe([(rc * 0.98, zc - 0.12), (rc * 1.32, zc - 0.10), (rc * 1.32, zc), (rc * 0.86, zc), (rc * 0.78, zc - 0.10), (0, zc - 0.10)], o, c="brass", mat=METAL, n=10)
        t.paint("lava", glow=0.9, mat=MATTE, where=lambda ce, nn: nn.z > 0.9 and ce.z < zc - 0.05)
    m.lathe([(0.50, 2.38), (0.52, 2.52), (0.42, 2.60), (0.30, 2.58), (0.24, 2.52), (0, 2.52)], c="brass", mat=METAL, n=14).paint("glow_pink", glow=0.9, mat=GLOSS, where=lambda c, nn: c.xy.length < 0.18)
    for i in range(4):
        d = polar(1, 90 * i + 45)
        sweep(m, catmull([d * 0.44 + Vector((0, 0, 2.55)), d * 0.68 + Vector((0, 0, 2.70)), d * 0.72 + Vector((0, 0, 2.94)), d * 0.60 + Vector((0, 0, 3.12))], 3), rect(0.075, 0.06, 0.014), d.cross(Vector(UP)), c="brass", mat=METAL,
              size=[1.2, 1.2, 1.15, 1.1, 1.05, 1.0, 0.9, 0.8, 0.65, 0.4])
    # logs, crate with crystals, bellows
    for i, (y, z) in enumerate(((-1.28, 0.20), (-1.50, 0.20), (-1.39, 0.385))):
        lg = m.cyl(0.105, 0.105, 0.70, (0.42 - 0.05 * i, y, z), (0, 90, -16), "wood_dark", MATTE, 0, 9)
        lg.paint("#E0B982", where=lambda c, nn: abs(nn.z) < 0.3 and abs(nn.dot(Vector((math.cos(math.radians(16)), -math.sin(math.radians(16)), 0)))) > 0.95)
    crate(m, (0.62, 1.42, 0.10), 0.46, 24, seed=3, open_top=True)
    for i, (dx, dy, t) in enumerate(((0.0, 0.0, 6), (0.12, 0.05, 24), (-0.11, 0.06, -20), (0.02, -0.12, 14), (-0.06, 0.13, -8))):
        m.gem(0.065 + 0.01 * (i % 2), 0.34 - 0.04 * i, (0.62 + dx, 1.42 + dy, 0.30), (t * 0.6, t, 0), "crystal", 6, 0.35, 0.35)
    # bellows on a stool, nozzle towards the fire
    o = Vector((1.36, 0.92, 0.10))
    mark = set(m.bm.verts)
    m.box((0.22, 0.26, 0.17), (0.24, 0, 0.08), c="wood_dark", bevel=0.02)
    leaf = [(-0.02, -0.045), (0.12, -0.12), (0.30, -0.17), (0.44, -0.13), (0.50, 0.0), (0.44, 0.13), (0.30, 0.17), (0.12, 0.12), (-0.02, 0.045)]
    m.slab(leaf, 0.030, (0, 0, 0.17), (0, 0, 0), "wood", MATTE, 0, 0.008)
    m.slab(leaf, 0.030, (0.01, 0, 0.35), (0, -17, 0), "wood", MATTE, 0, 0.008)
    for i in range(4):
        k = 1.0 - 0.04 * abs(i - 1.5)
        m.slab([(x * k * 0.93 + 0.01, y * k * 0.93) for x, y in leaf], 0.040, (0.01, 0, 0.202 + 0.040 * i), (0, -4.1 * (i + 1), 0), "coral" if i % 2 else LEATHER, MATTE)
    pipe(m, (-0.02, 0, 0.20), (-0.20, 0, 0.17), 0.034, 0.018, "brass", METAL, 0, 8)
    beam(m, (0.48, 0, 0.17), (0.66, 0, 0.17), 0.05, 0.03, "wood_light")
    beam(m, (0.46, 0, 0.50), (0.64, 0, 0.56), 0.05, 0.03, "wood_light")
    kit.Part(m, [v for v in m.bm.verts if v not in mark], []).rotate(rz=62).move(*o)
    return m


@model
def machine_kiln_crystal():
    m = Model("machine_kiln_crystal", 51)
    m.ao = 0.25
    rr = random.Random(5)
    base = col("crystal")

    def bigem(r, up, down, at=(0, 0, 0), rot=(0, 0, 0), n=6, waist=0.12, glow=0.45):
        g = m.lathe([(0, -down), (r, -waist), (r * 0.94, waist), (0, up)], at, rot, "crystal", GLOSS, glow, n)
        g.paint(lambda c, nn: mix(shade(base, 0.86), shade(base, 1.45), rr.random()))
        return g

    bigem(0.37, 0.66, 0.54, glow=0.38)
    bigem(0.085, 0.26, 0.20, (0.50, 0.10, 0.04), (8, 14, 0), 5, 0.03)
    bigem(0.095, 0.22, 0.25, (-0.30, 0.44, -0.12), (-10, 6, 0), 5, 0.03)
    bigem(0.075, 0.22, 0.18, (-0.24, -0.46, 0.16), (6, -12, 0), 5, 0.03)
    return m


# ---------------------------------------------------------------- greenhouse
@model
def machine_greenhouse():
    m = start("machine_greenhouse", 52)
    rr = random.Random(4)
    # planter: stones below, painted staves, soil
    m.lathe([(1.86, -0.6), (1.90, 0.0), (1.86, 0.10), (1.6, 0.10)], c="rock", n=22)
    stones(m, (0, 0, 0), 2.10, -0.42, 0.12, 20, 0.36, 51, c=("rock", "rock_light", "#8D9A7E", "#A9B08F"))
    st = m.lathe([(1.92, 0.08), (1.96, 0.46), (1.84, 0.46), (1.82, 0.30)], c="wood", n=40)
    for f in st.faces:
        c = f.calc_center_median()
        i = int((math.degrees(math.atan2(c.y, c.x)) % 360) // 9)
        f[m.lcol] = Vector(tone("wood_light" if i % 2 else "wood", 0.06, rr))
    m.lathe([(1.90, 0.40), (2.00, 0.41), (2.00, 0.50), (1.80, 0.50), (1.80, 0.40)], c="paper", mat=SATIN, n=40)
    so = m.lathe(disc_profile(1.84, 0.40, 5), c=SOIL, n=24)
    so.displace(lambda q: q + Vector((0, 0, 0.05 * math.sin(q.x * 5.1) * math.cos(q.y * 4.3) if q.xy.length < 1.7 else 0)))
    vary(so, 0.12, 6)
    # geodesic ribs: an icosphere cut at the equator, only its edges
    tmp = bmesh.new()
    bmesh.ops.create_icosphere(tmp, subdivisions=2, radius=1.0)
    R, zc = 1.88, 0.47
    # stand it on a flat ring of ten points
    P = {}
    for v in tmp.verts:
        q = Vector(v.co)
        P[v.index] = q
    tmp.verts.index_update()
    pts = {v.index: Vector(v.co) for v in tmp.verts}
    up = [i for i, q in pts.items() if q.z > -0.05]
    place = {i: Vector((pts[i].x, pts[i].y, max(0.0, pts[i].z))).normalized() * R + Vector((0, 0, zc)) for i in up}
    door = lambda q: q.x > 1.35 and abs(q.y) < 0.62 and q.z < 1.35
    for e in tmp.edges:
        i, j = e.verts[0].index, e.verts[1].index
        if i in place and j in place:
            a, b = place[i], place[j]
            if (a + b).length > 0 and a.z < zc + 0.02 and b.z < zc + 0.02:
                continue  # that one lies in the wooden rim
            c = (a + b) / 2 - Vector((0, 0, zc))
            beam(m, a, b, 0.070, 0.085, "paper", SATIN, up=c)
    for i in place:
        q = place[i]
        d = (q - Vector((0, 0, zc))).normalized()
        m.lathe([(0.0, -0.05), (0.085, -0.045), (0.085, 0.035), (0.050, 0.060), (0, 0.062)], q, aim_z(d), "brass" if q.z > zc + 0.05 else "sea", METAL, 0, 8)
    tmp.free()
    # finial
    m.lathe([(0, 2.33), (0.16, 2.34), (0.18, 2.42), (0.09, 2.48), (0.05, 2.60), (0.09, 2.67), (0.06, 2.75), (0, 2.80)], c="coral", mat=SATIN, n=10)
    # step and arched gate at the front
    m.box((0.40, 0.86, 0.20), (2.02, 0, 0.06), c="rock_light", bevel=0.04)
    for s in (1, -1):
        beam(m, (1.98, s * 0.42, 0.10), (1.98, s * 0.42, 0.96), 0.10, 0.10, "sea", SATIN)
        m.ball(0.075, (1.98, s * 0.42, 1.02), "brass", METAL, 0, 1)
        for i in range(2):
            y = s * (0.12 + i * 0.16)
            beam(m, (1.99, y, 0.16), (1.99, y, 0.80 - i * 0.05), 0.075, 0.035, "sea", SATIN, up=(1, 0, 0))
        beam(m, (2.01, s * 0.03, 0.62), (2.01, s * 0.38, 0.62), 0.05, 0.03, "paper", SATIN, up=(1, 0, 0))
        beam(m, (2.01, s * 0.03, 0.30), (2.01, s * 0.38, 0.30), 0.05, 0.03, "paper", SATIN, up=(1, 0, 0))
    # ---- plants
    z = 0.40
    # little tree at the back left
    tr = Vector((-0.62, 0.42, z))
    m.tube(catmull([tr, tr + Vector((0.03, 0.02, 0.35)), tr + Vector((-0.03, 0.0, 0.70)), tr + Vector((0.02, -0.02, 0.95))], 2), [0.105, 0.088, 0.078, 0.070, 0.062, 0.055, 0.045], "wood_dark", MATTE, 0, 7)
    for i, (dx, dy, dz, s, c) in enumerate(((0, 0, 1.18, 0.34, "leaf"), (0.24, 0.10, 0.98, 0.23, "leaf_dark"), (-0.22, -0.14, 1.02, 0.25, "leaf_light"), (0.02, -0.24, 0.90, 0.20, "leaf"), (-0.10, 0.22, 0.95, 0.20, "leaf_dark"))):
        blob(m, tr + Vector((dx, dy, dz)), s, c, 60 + i)
    for i, (dx, dy, dz) in enumerate(((0.26, -0.10, 1.06), (0.10, -0.32, 1.00), (0.30, 0.16, 1.24), (-0.06, -0.26, 1.30), (0.20, 0.0, 1.42), (-0.32, -0.20, 1.22))):
        m.ball(0.052, tr + Vector((dx, dy, dz)), "coral", GLOSS, 0.12, 0)
    # big leaves, bushes, a row of veg, flowers
    tuft(m, (0.10, -1.02, z - 0.025), 0.3, 9, 0.78, ("leaf", "leaf_light", "leaf_dark"), 3, 0.25, 0.42)
    tuft(m, (-1.18, -0.50, z - 0.025), 0.3, 8, 0.66, ("leaf_dark", "sea", "leaf"), 8, 0.22, 0.42)
    tuft(m, (0.62, 1.16, z - 0.025), 0.3, 8, 0.62, ("leaf_light", "life", "leaf"), 5, 0.17, 0.40)
    for i, (x, y, s, c) in enumerate(((-0.30, 1.30, 0.26, "leaf"), (-1.36, 0.42, 0.22, "leaf_dark"), (0.98, -0.94, 0.24, "life"), (-0.62, -1.22, 0.25, "leaf_light"), (0.32, 0.34, 0.20, "life"), (1.24, 0.78, 0.18, "leaf"))):
        blob(m, (x, y, z + s * 0.5), s, c, 80 + i)
    # banana plant, sunflowers and a hedge along the back: this place is thriving
    bp = Vector((-0.10, -0.38, z))
    pipe(m, bp, bp + Vector((0.02, 0, 0.62)), 0.075, 0.050, "life", MATTE, 0, 7)
    tuft(m, bp + Vector((0.02, 0, 0.55)), 0.2, 8, 0.74, ("leaf_light", "leaf", "life"), 17, 0.27, 0.62, 0.95)
    for k in range(5):
        q = bp + Vector((0.016, 0, 0))
        m.hull([q + polar(0.042, 72 * k, 0.53), q + polar(0.12, 72 * k + 14, 0.44), q + polar(0.12, 72 * k - 14, 0.44), q + polar(0.15, 72 * k, 0.50), q + polar(0.10, 72 * k, 0.34)], "mustard", SATIN)
    for x, y, h in ((0.52, 1.36, 1.02), (-1.42, -0.10, 0.98), (0.30, -1.44, 0.94)):
        pipe(m, (x, y, z), (x + 0.03, y, z + h), 0.024, 0.018, "leaf_dark", MATTE, 0, 5)
        face = Vector((0.75, -0.35, 0.55))
        daisy(m, (x + 0.04, y, z + h), face, 0.20, 9, "mustard", "wood_dark")
        m.ball(0.085, Vector((x + 0.04, y, z + h)) + face.normalized() * 0.03, "wood_dark", MATTE, 0, 1, (0.8, 0.8, 0.8))
        for q in range(3):
            leaf_blade(m, (x + 0.01, y, z + h * (0.25 + 0.2 * q)), polar(0.9, 130 * q, 0.45), 0.24, 0.13, "leaf", 0.4)
    for i, (a, q, s, c) in enumerate(((100, 1.50, 0.24, "leaf"), (125, 1.46, 0.20, "life"), (150, 1.52, 0.27, "leaf_dark"), (172, 1.50, 0.22, "leaf_light"), (196, 1.52, 0.25, "leaf"), (222, 1.50, 0.22, "leaf_dark"),
                                       (248, 1.50, 0.26, "life"), (274, 1.52, 0.20, "leaf"), (312, 1.52, 0.18, "leaf_light"), (52, 1.52, 0.20, "leaf_dark"))):
        o = polar(q, a, z + s * 0.45)
        b = blob(m, o, s, c, 200 + i)
        if i % 2:
            for k in range(3):
                v = Vector((0.55, -0.35, 0.75)).normalized() * 0.92 + polar(0.45, 120 * k + a)
                p, nn = touch(b, o, v)
                daisy(m, p - nn * 0.003, nn + Vector((0.25, -0.15, 0.45)), 0.065, 5, ("rose", "white", "mustard")[(i // 2) % 3], "paper")
    for i in range(3):  # pumpkins on the path side
        s = (0.15, 0.11, 0.09)[i]
        o = Vector((0.86 + 0.24 * i, -0.42 + 0.10 * i, z + 0.75 * s - 0.03))
        pk = m.globe(s, o, "ore", SATIN, 0.03, 10, 6, (1, 1, 0.75), (0, 0, 20 * i), False)
        pk.paint("#D9702B", where=lambda c, n: int((math.degrees(math.atan2(c.y - o.y, c.x - o.x)) % 360) // 36) % 2)
        pipe(m, o + Vector((0, 0, s * 0.62)), o + Vector((s * 0.2, 0, s * 1.15)), s * 0.16, s * 0.11, "leaf_dark", MATTE, 0, 5)
    for i, (x, y, h, c, mid) in enumerate(((1.02, 0.34, 0.42, "coral", "mustard"), (1.30, 0.16, 0.30, "white", "mustard"), (0.70, 0.62, 0.50, "crystal", "paper"), (0.52, -0.62, 0.46, "mustard", "wood_dark"),
                                           (-0.02, 0.86, 0.52, "sky", "paper"), (-0.18, -0.52, 0.58, "coral", "mustard"), (0.24, -0.20, 0.44, "white", "mustard"), (1.40, -0.30, 0.34, "crystal", "paper"),
                                           (-1.02, 1.00, 0.50, "white", "mustard"), (-0.94, -0.96, 0.54, "mustard", "wood_dark"))):
        lean = Vector((rr.uniform(-0.08, 0.10), rr.uniform(-0.08, 0.08), 0))
        pipe(m, (x, y, z - 0.03), Vector((x, y, z + h)) + lean, 0.016, 0.012, "leaf_dark", MATTE, 0, 5)
        daisy(m, Vector((x, y, z + h)) + lean, (0.45, -0.30, 1.0), 0.125, 6, c, mid)
        leaf_blade(m, Vector((x, y, z - 0.03)).lerp(Vector((x, y, z + h)) + lean, 0.36), polar(0.8, 50 * i, 0.5), 0.17, 0.07, "leaf", 0.3)
    # climbing vine on one rib, watering can by the gate
    vine = [polar(1.80, -72, z)]
    for i in range(9):
        a = math.radians(8 + i * 9.0)
        d = Vector((math.cos(a) * math.cos(math.radians(-72)), math.cos(a) * math.sin(math.radians(-72)), math.sin(a)))
        vine.append(d * R + Vector((0, 0, zc)))
        s = rr.uniform(0.07, 0.11)
        b = blob(m, d * (R + 0.02) + Vector((0, 0, zc)), s, rr.choice(("leaf", "leaf_light", "leaf_dark")), 120 + i, 0, 0.8)
        if i % 3 == 1:
            p, nn = touch(b, d * (R + 0.02) + Vector((0, 0, zc)), d)
            daisy(m, p - d * 0.004, d, 0.085, 5, "rose", "mustard")
    m.tube(vine, [0.018 - 0.0009 * i for i in range(len(vine))], "leaf_dark", MATTE, 0, 5)
    o = Vector((1.72, 0.98, 0.14))
    c = m.lathe([(0, 0), (0.13, 0), (0.12, 0.22), (0.10, 0.24), (0, 0.22)], o, c="mustard", mat=SATIN, n=10)
    pipe(m, o + Vector((0.08, -0.04, 0.07)), o + Vector((0.30, -0.14, 0.27)), 0.026, 0.020, "mustard", SATIN, 0, 6)
    m.lathe([(0.02, 0), (0.055, 0.045), (0, 0.055)], o + Vector((0.29, -0.135, 0.26)), aim_z((0.22, -0.10, 0.20)), "brass", METAL, 0, 8)
    m.torus(0.10, 0.014, o + Vector((-0.10, 0.045, 0.16)), (90, 0, -24), "mustard", SATIN, 0, 10, 4)
    return m


@model
def machine_greenhouse_sprinkler():
    m = Model("machine_greenhouse_sprinkler", 53)
    m.ao = 0.4
    pipe(m, (0, 0, 0.0), (0, 0, 0.34), 0.030, None, "brass", METAL, 0, 8)
    m.lathe([(0, -0.10), (0.05, -0.09), (0.10, -0.03), (0.10, 0.03), (0.05, 0.08), (0, 0.09)], c="coral", mat=SATIN, n=10)
    for i in range(3):
        a = 120 * i
        d, t = polar(1, a), polar(1, a + 90)
        arm = catmull([d * 0.06, d * 0.26 + Vector((0, 0, 0.035)), d * 0.46 + t * 0.03, d * 0.54 + t * 0.13 + Vector((0, 0, -0.03))], 3)
        sweep(m, arm, ngon(0.021, 6), c="brass", mat=METAL)
        e = arm[-1]
        q = (t + Vector((0, 0, -0.35)) + d * 0.2).normalized()
        m.lathe([(0.018, 0), (0.048, 0.05), (0.048, 0.07), (0, 0.075)], e, aim_z(q), "coral", SATIN, 0, 8)
        for k, (f, s) in enumerate(((0.16, 0.030), (0.27, 0.024), (0.37, 0.018))):
            m.ball(s, e + q * f + Vector((0, 0, -0.03 * k * k)), "ice", GLASS, 0.7, 0)
    return m


# ---------------------------------------------------------------- gravity press
@model
def machine_press():
    m = start("machine_press", 54)
    rr = random.Random(9)
    m.lathe([(1.84, -0.6), (1.88, 0.0), (1.82, 0.10)] + disc_profile(1.82, 0.10, 4)[1:], c="#6F7488", n=22)
    stones(m, (0, 0, 0), 2.02, -0.42, 0.14, 18, 0.40, 61, c=("#7D8298", "#6A6F85", "#9197AB", "#5C6178"))
    # bed plate with warning stripes around
    bx, by = 1.44, 2.24
    m.box((bx, by, 0.40), (0, 0, 0.28), c="mustard", mat=SATIN, bevel=0.03)
    for o, u, w in (((bx / 2, 0, 0.28), (0, 1, 0), by - 0.08), ((-bx / 2, 0, 0.28), (0, -1, 0), by - 0.08), ((0, by / 2, 0.28), (-1, 0, 0), bx - 0.08), ((0, -by / 2, 0.28), (1, 0, 0), bx - 0.08)):
        hazard(m, o, u, UP, w, 0.32, 0.26, lift=0.006)
    m.box((bx - 0.12, by - 0.12, 0.06), (0, 0, 0.50), c="steel_dark", mat=METAL, bevel=0.02)
    # columns with rails
    for s in (1, -1):
        y = s * 0.86
        m.box((0.62, 0.38, 2.42), (0, y, 1.70), c=NAVY, mat=SATIN, bevel=0.05)
        m.box((0.76, 0.46, 0.18), (0, y, 0.60), c="steel", mat=METAL, bevel=0.03)
        for q in (1, -1):
            for z in (0.95, 1.35, 1.75, 2.15, 2.55):
                rivet(m, (q * 0.31, y + 0.10, z), (q, 0, 0), 0.030, "brass")
                rivet(m, (q * 0.31, y - 0.10, z), (q, 0, 0), 0.030, "brass")
        m.box((0.16, 0.05, 2.30), (0, s * 0.650, 1.70), c="brass", mat=METAL)
        m.box((0.05, 0.16, 1.9), (0.315, y, 1.74), c=NAVY_L, mat=SATIN)
        m.box((0.05, 0.16, 1.9), (-0.315, y, 1.74), c=NAVY_L, mat=SATIN)
    # crosshead
    m.box((0.92, 2.36, 0.56), (0, 0, 3.10), c="coral", mat=SATIN, bevel=0.07)
    m.box((0.98, 2.42, 0.10), (0, 0, 2.85), c="steel", mat=METAL, bevel=0.025)
    for q in (1, -1):
        hazard(m, (q * 0.46, 0, 3.02), (0, q, 0), UP, 1.0, 0.20, 0.24, lift=0.006)
        for y in (-0.92, -0.68, 0.68, 0.92):
            m.cyl(0.075, 0.075, 0.05, (q * 0.475, y, 3.12), (0, 90, 0), "brass", METAL, 0, 6)
    gauge(m, (0.47, 0, 3.24), (1, 0, 0), 0.15, 62)
    # cylinder on top: long enough to swallow the piston
    cy = m.lathe([(0.40, 3.34), (0.44, 3.38), (0.44, 3.46), (0.34, 3.50), (0.34, 4.02), (0.42, 4.04), (0.42, 4.14), (0.30, 4.20), (0.18, 4.30), (0, 4.32)], c="paper", mat=SATIN, n=16)
    cy.paint("brass", mat=METAL, where=lambda c, n: c.z < 3.49 or 4.03 < c.z < 4.18)
    cy.paint("coral", where=lambda c, n: 3.70 < c.z < 3.92 and n.z < 0.5)
    m.lathe([(0.10, 4.28), (0.10, 4.36), (0.07, 4.38)], c="steel_dark", mat=METAL, n=8)
    m.lathe([(0.07, 4.36), (0.075, 4.43), (0.04, 4.49), (0, 4.50)], c="coral", mat=GLOSS, glow=1.0, n=8)
    for s in (1, -1):  # pressure pipes
        sweep(m, catmull([(-0.05, s * 0.30, 3.90), (-0.05, s * 0.62, 3.90), (-0.05, s * 0.80, 3.74), (-0.05, s * 0.80, 3.36)], 3), ngon(0.055, 7), (1, 0, 0), c="copper", mat=METAL)
        m.torus(0.062, 0.022, (-0.05, s * 0.80, 3.40), c="brass", mat=METAL, n=10, m=4)
    # tank at the back
    t = m.lathe([(0, 0.44), (0.24, 0.48), (0.32, 0.60), (0.32, 1.36), (0.24, 1.50), (0.08, 1.56), (0.08, 1.64), (0, 1.64)], (-1.02, 0, 0), c="sea", mat=SATIN, n=14)
    m.box((0.62, 0.70, 0.36), (-1.02, 0, 0.27), c="steel_dark", mat=METAL, bevel=0.03)
    for z in (0.72, 1.24):
        m.lathe([(0.30, z - 0.035), (0.335, z - 0.035), (0.335, z + 0.035), (0.30, z + 0.035)], (-1.02, 0, 0), c="brass", mat=METAL, n=14)
    sweep(m, catmull([(-1.02, 0, 1.60), (-1.02, 0, 1.95), (-0.86, 0, 2.30), (-0.62, 0, 2.86), (-0.40, 0, 3.10)], 3), ngon(0.045, 7), (0, 1, 0), c="copper", mat=METAL)
    # anvil with a cup, and the thing being pressed
    m.lathe([(0.62, 0.52), (0.62, 0.62), (0.50, 0.68), (0.40, 0.84), (0.46, 0.94), (0.46, 1.00), (0.30, 1.00), (0.24, 0.96), (0, 0.94)], c="steel_dark", mat=METAL, n=12)
    m.torus(0.29, 0.035, (0, 0, 1.00), c="brass", mat=METAL, n=16, m=5)
    o = Vector((0, 0, 1.16))
    hot, deep = col("#FF8A2A"), col("#D23A1E")
    m.ball(0.245, o, hot, GLOSS, 0.6, 2, smooth=True)
    m.vcol = lambda co, n_, c: mix(deep, "#FFB23E", max(0.0, min(1.0, (co.z - o.z) / 0.49 + 0.5)) ** 1.3) if max(abs(c[k] - hot[k]) for k in range(3)) < 0.004 else c
    for tilt, spin in ((68, 20), (68, 110)):  # two brass hoops keep it together
        m.torus(0.262, 0.016, (0, 0, 0), c="brass", mat=METAL, n=20, m=5).rotate(rx=tilt, rz=spin).move(*o)
    # control pedestal at the front corner
    o = Vector((1.18, -1.06, 0.10))
    m.box((0.26, 0.34, 0.74), o + Vector((0, 0, 0.36)), (0, 0, -40), "sea", SATIN, bevel=0.04)
    m.box((0.32, 0.40, 0.07), o + Vector((0.02, -0.02, 0.77)), (0, 18, -40), "paper", SATIN, bevel=0.015)
    d, s = polar(1, -40), polar(1, 50)
    m.cyl(0.055, 0.050, 0.06, o + d * 0.06 + s * 0.08 + Vector((0, 0, 0.80)), (0, 18, -40), "coral", GLOSS, 0.9, 10)
    m.cyl(0.035, 0.030, 0.05, o + d * 0.06 - s * 0.07 + Vector((0, 0, 0.80)), (0, 18, -40), "life", GLOSS, 0.9, 8)
    pipe(m, o - d * 0.05 - s * 0.02 + Vector((0, 0, 0.78)), o - d * 0.14 - s * 0.02 + Vector((0, 0, 1.06)), 0.016, None, "steel_dark", METAL, 0, 5)
    m.ball(0.042, o - d * 0.145 - s * 0.02 + Vector((0, 0, 1.08)), "coral", GLOSS, 0, 1)
    # finished marbles in a tray
    m.box((0.46, 0.46, 0.10), (1.16, 0.98, 0.15), (0, 0, 32), "wood", MATTE, bevel=0.015)
    for i, (dx, dy) in enumerate(((0.10, 0.08), (-0.10, 0.05), (0.02, -0.11), (0.0, 0.02))):
        m.ball(0.085, (1.16 + dx, 0.98 + dy, 0.27 + (0.10 if i == 3 else 0)), ("#4A3550", "ore", "#5B6CA6", "#4A3550")[i], GLOSS, 0.15 if i == 1 else 0.0, 1)
    return m


@model
def machine_press_hammer():
    m = Model("machine_press_hammer", 55)
    m.ao_dist = 0.2
    # origin at the middle of the lower face
    b = m.box((0.84, 1.18, 0.40), (0, 0, 0.24), c="steel", mat=METAL, bevel=0.05)
    m.box((0.62, 0.84, 0.10), (0, 0, 0.05), c="steel_light", mat=METAL, bevel=0.03)
    for q in (1, -1):
        hazard(m, (q * 0.42, 0, 0.24), (0, q, 0), UP, 1.06, 0.26, 0.24, lift=0.006)
        for y in (-0.52, 0.52):
            rivet(m, (q * 0.20, y, 0.44), UP, 0.05, "brass")
    for s in (1, -1):  # shoes that run on the rails
        m.box((0.30, 0.06, 0.34), (0, s * 0.605, 0.24), c="brass", mat=METAL, bevel=0.015)
    m.lathe([(0.30, 0.43), (0.30, 0.50), (0.22, 0.54), (0.155, 0.565)], c="brass", mat=METAL, n=14)
    rod_ = m.lathe([(0.165, 0.50), (0.165, 0.9), (0.165, 1.3), (0.165, 1.74), (0, 1.74)], c="steel_light", mat=POLISHED, n=14)
    return m


# ---------------------------------------------------------------- autocaster
@model
def machine_autocaster():
    m = start("machine_autocaster", 56)
    rr = random.Random(7)
    m.lathe([(1.42, -0.6), (1.46, 0.0), (1.40, 0.08)] + disc_profile(1.40, 0.08, 3)[1:], c="rock_dark", n=20)
    stones(m, (0, 0, 0), 1.62, -0.42, 0.12, 16, 0.36, 71)
    deck(m, (0, 0, 0), 1.24, 0.20, 0.21, 0.12, "wood_light", 0, 5)
    ring = m.lathe([(1.24, 0.10), (1.36, 0.10), (1.38, 0.24), (1.24, 0.26)], c="coral", mat=SATIN, n=24)
    ring.paint(lambda c, n: "coral" if int((math.degrees(math.atan2(c.y, c.x)) % 360) // 30) % 2 else "paper")
    # tripod
    hub = 1.50
    for a in (60, 180, 300):
        d = polar(1, a)
        beam(m, d * 1.06 + Vector((0, 0, 0.24)), d * 0.14 + Vector((0, 0, hub)), 0.17, 0.15, NAVY, SATIN, bevel=0.03)
        beam(m, d * 0.60 + Vector((0, 0, 0.90)), Vector((0, 0, 0.78)), 0.055, 0.055, "brass", METAL)
        m.box((0.36, 0.30, 0.10), d * 1.06 + Vector((0, 0, 0.23)), (0, 0, a), "brass", METAL, bevel=0.025)
        for s in (1, -1):
            rivet(m, d * 1.13 + polar(0.09 * s, a + 90) + Vector((0, 0, 0.28)), UP, 0.034, "steel_dark")
        q = (d * 1.06 + Vector((0, 0, 0.24))).lerp(d * 0.14 + Vector((0, 0, hub)), 0.30)
        band_ = (d * 0.14 + Vector((0, 0, hub)) - d * 1.06 - Vector((0, 0, 0.24))).normalized()
        beam(m, q - band_ * 0.07, q + band_ * 0.07, 0.19, 0.17, "coral", SATIN)
        beam(m, q + band_ * 0.07, q + band_ * 0.17, 0.188, 0.168, "paper", SATIN)
    pipe(m, (0, 0, 0.20), (0, 0, 1.45), 0.060, 0.060, "steel_dark", METAL, 0, 8)
    m.lathe([(0.12, 0.70), (0.13, 0.74), (0.13, 0.82), (0.06, 0.86)], c="brass", mat=METAL, n=10)
    # hub and socket for the ball joint
    m.lathe([(0, 1.36), (0.20, 1.38), (0.27, 1.46), (0.27, 1.62), (0.36, 1.68), (0.38, 1.74), (0.38, 1.82), (0.33, 1.90), (0.28, 1.90), (0.22, 1.84), (0, 1.82)], c="brass", mat=METAL, n=16).paint(
        NAVY, mat=SATIN, where=lambda c, n: 1.45 < c.z < 1.64 and n.z < 0.5)
    # rope drum feed: a big spool on the deck
    o = Vector((-0.70, -0.62, 0.20))
    m.cyl(0.24, 0.24, 0.05, o + Vector((0, 0, 0.03)), c="wood", n=14)
    m.cyl(0.24, 0.24, 0.05, o + Vector((0, 0, 0.36)), c="wood", n=14)
    for i in range(5):
        p = m.torus(0.155, 0.034, o + Vector((0, 0, 0.082 + i * 0.058)), (0, 0, 20 * i), ROPE, MATTE, 0, 12, 5)
        for k, f in enumerate(p.faces):
            f[m.lcol] = Vector(col(ROPE if (k // 5 + k) % 2 else ROPE_D))
    m.cyl(0.05, 0.05, 0.12, o + Vector((0, 0, 0.42)), c="brass", mat=METAL, n=8)
    rope(m, catmull([o + Vector((0.14, 0.02, 0.26)), o + Vector((0.34, 0.20, 0.10)), o + Vector((0.52, 0.42, 0.16)), Vector((-0.12, -0.06, 1.10)), Vector((-0.17, -0.02, 1.52))], 5), 0.026)
    # rack with spare harpoon hooks
    for s in (1, -1):
        beam(m, (0.62, 0.62 + s * 0.34, 0.20), (0.62, 0.62 + s * 0.34, 0.92), 0.07, 0.07, "wood_dark")
    for z in (0.46, 0.84):
        beam(m, (0.62, 0.24, z), (0.62, 1.00, z), 0.06, 0.05, "wood")
    for k in range(3):
        y = 0.40 + 0.22 * k
        a, b = Vector((0.72, y, 0.20)), Vector((0.64, y, 1.16))
        ax = (b - a).normalized()
        pipe(m, a, b, 0.020, None, "brass", METAL, 0, 6)
        m.lathe([(0.018, 0), (0.050, 0.015), (0.0, 0.17)], b, aim_z(ax), "steel_light", POLISHED, 0, 6)
        for q in (0, 120, 240):
            v = Vector((math.cos(math.radians(q)), math.sin(math.radians(q)), 0))
            v = (v - ax * v.dot(ax)).normalized()
            sweep(m, [b - ax * 0.02, b + v * 0.075 - ax * 0.005, b + v * 0.115 - ax * 0.075, b + v * 0.095 - ax * 0.150], ngon(0.014, 5), v.cross(ax), size=[1, 1, 0.8, 0.3], c="brass", mat=METAL)
        beam(m, a.lerp(b, 0.72), a.lerp(b, 0.80), 0.052, 0.052, "coral", SATIN, up=(1, 0, 0))
    # bucket with a fish
    bucket(m, (0.72, -0.72, 0.20), 0.16, 0.24, "sky", "paper", "#4FA9CF", 0.2)
    fish(m, (0.72, -0.72, 0.50), 0.17, (0.18, 0.1, -1), (1, -0.5, 0), c="coral", fin="mustard")
    return m


@model
def machine_autocaster_head():
    m = Model("machine_autocaster_head", 57)
    m.ao_dist = 0.18
    X = lambda prof, c, mat=SATIN, n=14, glow=0.0, at=(0, 0, 0.26): m.lathe(prof, at, (0, 90, 0), c, mat, glow, n)
    # ball joint and saddle
    m.ball(0.215, (0, 0, 0), "steel", METAL, 0, 2)
    m.box((0.46, 0.30, 0.16), (0.0, 0, 0.16), c=NAVY, mat=SATIN, bevel=0.035)
    # barrel
    zc = 0.32
    at = (0, 0, zc)
    X([(0, -0.62), (0.10, -0.62), (0.16, -0.56), (0.185, -0.46), (0.185, -0.18)], "coral", at=at)
    X([(0.175, -0.20), (0.215, -0.19), (0.215, -0.11), (0.175, -0.10)], "brass", METAL, at=at)
    X([(0.180, -0.12), (0.172, 0.16)], "paper", at=at)
    X([(0.165, 0.14), (0.205, 0.15), (0.205, 0.22), (0.165, 0.23)], "brass", METAL, at=at)
    X([(0.168, 0.21), (0.158, 0.44)], "coral", at=at)
    X([(0.156, 0.42), (0.148, 0.64)], "paper", at=at)
    X([(0.146, 0.62), (0.138, 0.84)], "coral", at=at)
    mz = X([(0.134, 0.82), (0.180, 0.83), (0.180, 0.88), (0.150, 0.92), (0.196, 1.04), (0.204, 1.06), (0.196, 1.08), (0.140, 0.98), (0, 0.98)], "brass", METAL, at=at)
    mz.paint("#22273C", mat=MATTE, where=lambda c, n: n.x > 0.2 and c.x > 0.9 and math.hypot(c.y, c.z - zc) < 0.17)
    X([(0, -0.74), (0.05, -0.73), (0.065, -0.68), (0.04, -0.62)], "brass", METAL, 10, at=at)
    # the loaded harpoon
    X([(0.022, 0.96), (0.022, 1.20), (0.044, 1.21), (0.050, 1.26), (0.030, 1.29), (0.060, 1.31), (0.0, 1.50)], "brass", METAL, 8, at=at).paint("steel_light", mat=POLISHED, where=lambda c, n: c.x > 1.31)
    for a in (90, 210, 330):
        d = Vector((0, math.cos(math.radians(a)), math.sin(math.radians(a))))
        o = Vector((1.24, 0, zc))
        x = Vector((1, 0, 0))
        path = catmull([o + d * 0.02, o + x * 0.03 + d * 0.09, o + d * 0.155, o - x * 0.07 + d * 0.185, o - x * 0.145 + d * 0.165], 2)
        sweep(m, path, ngon(0.022, 5), d.cross(x), size=[1, 1, 1, 0.95, 0.9, 0.85, 0.75, 0.6, 0.12], c="brass", mat=METAL)
    # one big friendly eye on top: it aims by itself
    o = Vector((0.10, 0, zc + 0.20))
    m.cyl(0.07, 0.06, 0.12, o, c="steel_dark", mat=METAL, n=8)
    e = o + Vector((0, 0, 0.18))
    m.lathe([(0, -0.17), (0.10, -0.17), (0.155, -0.10), (0.165, 0.02), (0.165, 0.10), (0.135, 0.12)], e, (0, 90, 0), "sea", SATIN, 0, 14)
    m.torus(0.150, 0.026, e + Vector((0.11, 0, 0)), (0, 90, 0), "brass", METAL, 0, 14, 5)
    m.lathe([(0.135, 0.10), (0.10, 0.145), (0.05, 0.165), (0, 0.170)], e, (0, 90, 0), "glow_blue", GLASS, 0.9, 14)
    m.lathe([(0.058, 0.158), (0.050, 0.178), (0, 0.184)], e + Vector((0, 0, 0)), (0, 90, 0), "ink", GLASS, 0, 10)
    m.cyl(0.018, 0.018, 0.012, e + Vector((0.182, 0.026, 0.030)), (0, 90, 0), "white", GLASS, 1.0, 6)
    lid = m.lathe([(0.176, 0.0), (0.186, 0.05), (0.176, 0.145), (0.160, 0.145), (0.166, 0.0), (0.176, 0.0)], (0, 0, 0), (0, 0, 0), NAVY, SATIN, 0, 8, arc=180)
    lid.rotate(rx=0, ry=0, rz=0).rotate(ry=90).rotate(rx=90).move(*e)
    pipe(m, e + Vector((-0.06, 0.09, 0.12)), e + Vector((-0.16, 0.13, 0.34)), 0.010, None, "steel_dark", METAL, 0, 5)
    m.ball(0.030, e + Vector((-0.162, 0.131, 0.35)), "coral", GLOSS, 0.9, 1)
    # rope drum on the right, crank on the left
    d = Vector((-0.06, -0.25, zc - 0.02))
    m.lathe([(0, -0.10), (0.17, -0.10), (0.17, -0.075), (0.11, -0.07), (0.12, 0.0), (0.11, 0.07), (0.17, 0.075), (0.17, 0.10), (0.05, 0.10), (0.04, 0.13), (0, 0.13)], d, (90, 0, 0), "brass", METAL, 0, 14).paint(
        ROPE, mat=MATTE, where=lambda c, n: abs(c.y - d.y) < 0.071 and math.hypot(c.x - d.x, c.z - d.z) > 0.09)
    k = Vector((-0.10, 0.20, zc))
    m.cyl(0.05, 0.05, 0.12, k, (90, 0, 0), "steel_dark", METAL, 0, 8)
    beam(m, k + Vector((0, 0.06, 0)), k + Vector((-0.10, 0.06, 0.20)), 0.045, 0.025, "brass", METAL, up=(0, 1, 0))
    pipe(m, k + Vector((-0.10, 0.05, 0.20)), k + Vector((-0.10, 0.19, 0.20)), 0.030, 0.034, "coral", SATIN, 0, 8)
    # pennant at the back
    pipe(m, (-0.52, 0, zc + 0.14), (-0.62, 0, zc + 0.72), 0.014, None, "steel_dark", METAL, 0, 5)
    pennant(m, (-0.617, 0, zc + 0.70), (-0.578, 0, zc + 0.47), 0.36, "mustard", (-0.98, 0.10, -0.16), 0.014)
    return m


# ---------------------------------------------------------------- empty plot
@model
def machine_plot():
    m = start("machine_plot", 58)
    m.ao = 0.4
    rr = random.Random(3)
    # trodden earth, a painted ring of dashes and a cross
    d = m.lathe([(2.12, -0.40), (2.20, -0.02), (2.14, 0.018), (1.70, 0.030), (1.15, 0.034), (0.57, 0.036), (0, 0.036)], c="#B98B5E", n=32)
    vary(d, 0.05, 2)
    d.paint("#A3764C", where=lambda c, n: c.xy.length > 2.09)
    for i in range(16):
        a = 22.5 * i
        bv, bf = m._snap()
        ring = []
        for r, q in ((1.57, a - 6.5), (1.74, a - 6.5), (1.74, a), (1.74, a + 6.5), (1.57, a + 6.5), (1.57, a)):
            ring.append(m.bm.verts.new(polar(r, q, 0.0335)))
        m.bm.faces.new(ring)
        m._add(bv, bf, "paper" if i % 2 else "coral", MATTE, 0.06, False)
    for a in (45, 135, 225, 315):
        m.box((0.44, 0.13, 0.014), polar(0.72, a, 0.040), (0, 0, a), "paper", MATTE, 0.06)
    # pegs with a rope
    n = 12
    pegs = [polar(2.095, 360 * i / n + 15) for i in range(n)]
    for i, p in enumerate(pegs):
        m.cyl(0.045, 0.040, 0.28, p + Vector((0, 0, -0.002)), (rr.uniform(-4, 4), rr.uniform(-4, 4), 0), "wood", MATTE, 0, 6)
        m.cyl(0.052, 0.052, 0.022, p + Vector((0, 0, 0.128)), (0, 0, 0), "coral", SATIN, 0, 6)
    loop = []
    for i in range(n):
        a, b = pegs[i] + Vector((0, 0, 0.098)), pegs[(i + 1) % n] + Vector((0, 0, 0.098))
        loop += sag(a, b, 0.040, 4)[:-1]
    p = sweep(m, loop, ngon(0.017, 5), UP, True, c=ROPE)
    for i, f in enumerate(p.faces):
        f[m.lcol] = Vector(col(ROPE if (i // 5) % 2 else ROPE_D))
    # a coral pennant pinned flat on the middle, so that it shows from above; a mallet left behind
    k = 10
    path = [Vector((-0.06 + 1.12 * i / k, 0.05 * math.sin(i * 0.55), 0.062 + 0.016 * math.sin(i * 1.35))) for i in range(k + 1)]
    fl = sweep(m, path, rect(0.50, 0.016), UP, size=[(1 - 0.86 * i / k) for i in range(k + 1)], c="coral", mat=MATTE)
    fl.paint("paper", where=lambda c, nn: 0.17 < c.x < 0.29)
    pipe(m, (0, 0, 0.0), (0, 0, 0.135), 0.042, 0.036, "wood_dark", MATTE, 0, 7)
    m.lathe([(0.028, 0.106), (0.056, 0.116), (0.056, 0.135), (0.030, 0.149), (0, 0.150)], c="brass", mat=METAL, n=8)
    pipe(m, (-0.70, 0.62, 0.062), (-0.42, 0.94, 0.062), 0.022, None, "wood_light", MATTE, 0, 6)
    m.box((0.11, 0.24, 0.09), (-0.40, 0.96, 0.080), (0, 0, 49 - 90 + 90), "wood", MATTE, 0, 0.012)
    return m


# ---------------------------------------------------------------- sheets and icons
IDS = list(MOUNT)


def whole(k):
    return [("machine_" + k, (0, 0, 0)), ("machine_%s_%s" % (k, MOUNT[k]["part"]), MOUNT[k]["mount"])]


FRONT, BACK, TOP = (1.0, -0.62, 0.55), (-1.0, 0.72, 0.42), (0.35, -0.2, 1.0)
PARTS = ["machine_%s_%s" % (k, MOUNT[k]["part"]) for k in IDS]
SHEETS = {
    "all": lambda: sheet("home_machines.png", [(k, whole(k)) for k in IDS] + ["machine_plot"], 5, 420, FRONT),
    "back": lambda: sheet("home_machines_back.png", [(k, whole(k)) for k in IDS] + ["machine_plot"], 5, 420, BACK),
    "top": lambda: sheet("home_machines_top.png", [(k, whole(k)) for k in IDS] + ["machine_plot"], 5, 420, TOP),
    "parts": lambda: sheet("home_machine_parts.png", PARTS, 5, 420, FRONT),
}
for _i in range(0, len(IDS), 3):
    SHEETS["big%d" % (_i // 3 + 1)] = lambda i=_i: sheet("home_machines_big%d.png" % (i // 3 + 1), [(k, whole(k)) for k in IDS[i:i + 3]], 3, 800, FRONT)
    SHEETS["bigback%d" % (_i // 3 + 1)] = lambda i=_i: sheet("home_machines_bigback%d.png" % (i // 3 + 1), [(k, whole(k)) for k in IDS[i:i + 3]], 3, 800, BACK)
THUMBS = {k: (lambda k=k: thumb("machine_" + k, whole(k))) for k in IDS}

if __name__ == "__main__":
    run(MODELS, SHEETS, THUMBS, write_rig)
