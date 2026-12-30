"""Astronaut angler (rigid pieces), harpoon rod, hook and the fourteen hats.

blender --background --factory-startup --python build_characters.py -- [model names] [sheets | sheet:<name>] [thumbs | thumb:<name>]
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from homekit import *

MODELS = {}


def model(fn):
    MODELS[fn.__name__] = fn
    return fn


# ---------------------------------------------------------------- where the pieces go (metres)
HIP = 0.40                       # body origin above the soles
NECK = (0.0, 0.0, 0.48)
SHOULDER = (0.0, 0.288, 0.325)
HIP_JOINT = (0.0, 0.126, -0.02)
HEAD_C, HEAD_R = Vector((0, 0, 0.29)), 0.31
VISOR_R, EYE_R = 0.3165, 0.326
EYES = (EYE_R, 0.0, 0.282)
HAT = (0.0, 0.0, 0.60)
HAND = (0.0, 0.0, -0.362)
ROD_TIP = (1.15, 0.0, 0.0)
ROD_REEL = (0.205, 0.0, 0.104)
NOZZLES = [(-0.345, 0.10, -0.062), (-0.345, -0.10, -0.062)]

LEATHER, LEATHER_D = "#8A5533", "#5E3822"
NAVY = "#3B4672"
HELMET = "#FBF1DC"
CORK = "#DDB27E"


def write_rig():
    side = lambda p: [round(v, 4) for v in p]
    rig({"character": {
        "hip_height": HIP, "neck": side(NECK), "shoulder": side(SHOULDER), "hip_joint": side(HIP_JOINT),
        "eyes": side(EYES), "hat": side(HAT), "hand": side(HAND), "rod_tip": side(ROD_TIP), "rod_reel": side(ROD_REEL),
        "pack_nozzles": [side(p) for p in NOZZLES]}})


# ---------------------------------------------------------------- body
TORSO = [(0.0, -0.140), (0.130, -0.135), (0.205, -0.098), (0.250, -0.040), (0.264, 0.015), (0.258, 0.050), (0.276, 0.080),
         (0.286, 0.125), (0.278, 0.170), (0.260, 0.195), (0.268, 0.220), (0.262, 0.265), (0.238, 0.315), (0.200, 0.370),
         (0.156, 0.425), (0.0, 0.435)]
TSX = 0.90


def torso_r(z):
    for (r0, z0), (r1, z1) in zip(TORSO, TORSO[1:]):
        if z0 <= z <= z1 and z1 > z0:
            return r0 + (r1 - r0) * (z - z0) / (z1 - z0)
    return 0.15


def torso_top(x, y):
    """Height of the shoulder slope above (x, y)."""
    r = math.hypot(x / TSX, y)
    for (r0, z0), (r1, z1) in list(zip(TORSO, TORSO[1:]))[10:]:
        if r1 <= r <= r0:
            return z0 + (z1 - z0) * (r0 - r) / (r0 - r1)
    return 0.3


def on_torso(az, z, out=0.0):
    r = torso_r(z) + out
    a = math.radians(az)
    return Vector((r * TSX * math.cos(a), r * math.sin(a), z))


@model
def char_body():
    m = Model("char_body", 1)
    p = m.lathe(TORSO, c="suit", n=20, mat=MATTE).scale(TSX, 1, 1)
    p.paint("suit_shade", where=lambda c, n: c.z < -0.06 or 0.03 < c.z < 0.065 or 0.17 < c.z < 0.208)
    p.paint(TEAM, where=lambda c, n: c.z > 0.29, mat=SATIN)
    # neck ring
    m.lathe([(0.10, 0.415), (0.170, 0.415), (0.184, 0.432), (0.184, 0.455), (0.168, 0.474), (0.10, 0.474)], c="brass",
            mat=METAL, n=20)
    # belt with buckle and pouches
    belt = m.lathe([(0.23, 0.002), (0.273, 0.005), (0.279, 0.018), (0.279, 0.044), (0.274, 0.057), (0.23, 0.06)],
                   c=LEATHER, n=20).scale(TSX, 1, 1)
    belt.paint(LEATHER_D, where=lambda c, n: abs(n.z) > 0.5)
    bx = 0.279 * TSX
    m.box((0.02, 0.084, 0.070), (bx - 0.001, 0, 0.031), c="brass", mat=METAL, bevel=0.008)
    m.box((0.012, 0.050, 0.036), (bx + 0.007, 0, 0.031), c=LEATHER_D, bevel=0.004)
    m.box((0.014, 0.012, 0.052), (bx + 0.009, 0, 0.031), c="brass", mat=METAL)
    for az, w in ((47, 0.088), (-47, 0.088), (126, 0.074), (-126, 0.074)):
        at = on_torso(az, 0.024, 0.027)
        rot = (0, 0, math.degrees(math.atan2(at.y, at.x * 1.15)))
        out = polar(1, rot[2])
        m.box((0.054, w, 0.086), at - Vector((0, 0, 0.012)), rot, LEATHER, bevel=0.012)
        m.box((0.062, w + 0.008, 0.036), at + Vector((0, 0, 0.018)), rot, LEATHER_D, bevel=0.01)
        rivet(m, at + out * 0.030 + Vector((0, 0, 0.006)), out, 0.0095, "brass")
    # chest control box
    z = 0.250
    x = on_torso(0, z).x
    m.box((0.075, 0.190, 0.118), (x + 0.018, 0, z), (0, -6, 0), "steel_light", SATIN, bevel=0.014)
    m.box((0.012, 0.162, 0.090), (x + 0.056, 0, z + 0.004), (0, -6, 0), NAVY, SATIN, bevel=0.004)
    fx = x + 0.063
    for y, c, g in ((-0.056, "coral", 0.75), (-0.021, "stardust", 0.75), (0.014, "#7BE0A8", 0.75)):
        m.cyl(0.0140, 0.0118, 0.016, (fx, y, z - 0.019), (0, 84, 0), c, GLOSS, g, 8)
    m.cyl(0.028, 0.028, 0.014, (fx - 0.001, 0.050, z + 0.010), (0, 84, 0), "brass", METAL, 0, 12)
    m.cyl(0.0225, 0.0225, 0.014, (fx + 0.001, 0.050, z + 0.010), (0, 84, 0), "paper", GLOSS, 0.35, 12)
    m.box((0.004, 0.005, 0.021), (fx + 0.009, 0.054, z + 0.014), (-35, -6, 0), "coral", SATIN)
    m.box((0.010, 0.068, 0.018), (fx - 0.002, -0.022, z + 0.024), (0, -6, 0), "steel", SATIN, bevel=0.003)
    for i in range(3):
        m.box((0.012, 0.013, 0.011), (fx + 0.001, -0.044 + i * 0.022, z + 0.0245), (0, -6, 0), "ink", SATIN)
    # air hose from the box under the arm to the pack
    for s in (1, -1):
        h = catmull([(x + 0.01, s * 0.090, z - 0.01), (0.198, s * 0.170, z - 0.035), (0.10, s * 0.258, z - 0.065),
                     (-0.05, s * 0.278, z - 0.07), (-0.18, s * 0.214, z - 0.05), (-0.25, s * 0.17, z - 0.04)], 3)
        t = m.tube(h, 0.0155, NAVY, SATIN, n=6)
        for i, f in enumerate(t.faces[:-2]):
            if (i // 6) % 2:
                f[m.lcol] = Vector(col("steel"))
    # shoulder straps
    for s in (1, -1):
        y = 0.166
        path = [Vector((math.sqrt(max(0, torso_r(zz) ** 2 - yy ** 2)) * TSX + 0.006, s * yy, zz))
                for zz, yy in ((0.07, 0.124), (0.13, 0.127), (0.195, 0.132), (0.24, 0.139), (0.29, 0.149))]
        path += [Vector((xx, s * y, torso_top(xx, y) + 0.008)) for xx in (0.10, 0.05, 0.0, -0.05, -0.10)]
        path += [Vector((-0.20, s * 0.16, 0.345))]
        sweep(m, path, rect(0.044, 0.016), lambda q: (q.x * 1.3, q.y * 0.35, max(0.0, q.z - 0.22) * 1.2), c=LEATHER)
        b = path[3]
        m.box((0.014, 0.056, 0.038), b + Vector((0.010, 0, 0)), (0, -8, s * 32), "brass", METAL, bevel=0.005)

    # backpack
    px, back = -0.330, -0.4375
    m.box((0.215, 0.385, 0.335), (px, 0, 0.205), c=TEAM, mat=SATIN, bevel=0.034, segs=2)
    m.box((0.055, 0.225, 0.145), (px - 0.110, -0.030, 0.138), c="suit", mat=MATTE, bevel=0.020)
    m.box((0.064, 0.239, 0.052), (px - 0.111, -0.030, 0.198), c="suit_shade", mat=MATTE, bevel=0.014)
    rivet(m, (px - 0.144, -0.030, 0.194), (-1, 0, 0), 0.014, "brass")
    m.box((0.235, 0.405, 0.078), (px, 0, 0.378), c="suit", mat=MATTE, bevel=0.026)
    for s in (1, -1):  # brass corner feet
        m.box((0.06, 0.05, 0.05), (px - 0.080, s * 0.170, 0.062), c="brass", mat=METAL, bevel=0.012)
    # air bottle on the right, enamel mug on the left
    bpx, bpy_ = px + 0.01, -0.215
    b = m.lathe([(0, 0.075), (0.032, 0.082), (0.048, 0.105), (0.048, 0.262), (0.032, 0.292), (0.017, 0.300), (0.017, 0.318),
                 (0.0, 0.322)], (bpx, bpy_, 0), c="mustard", mat=SATIN, n=10)
    b.paint("brass", mat=METAL, where=lambda c, n: c.z > 0.286)
    for zz in (0.135, 0.235):
        m.torus(0.049, 0.0075, (bpx, bpy_, zz), c=LEATHER_D, n=10, m=4)
    mug = m.lathe([(0, 0.155), (0.036, 0.155), (0.040, 0.162), (0.042, 0.235), (0.045, 0.238), (0.042, 0.241), (0.036, 0.236), (0.035, 0.175),
                   (0, 0.175)], (px + 0.02, 0.245, 0), c="sky", mat=GLOSS, n=10)
    mug.paint("paper", where=lambda c, n: math.hypot(c.x - px - 0.02, c.y - 0.245) < 0.0385 and c.z > 0.16)
    mug.paint(NAVY, where=lambda c, n: 0.234 < c.z)
    m.torus(0.022, 0.0055, (px + 0.02, 0.292, 0.200), (0, 90, 0), "sky", GLOSS, 0, 8, 4)
    pipe(m, (px + 0.02, 0.185, 0.262), (px + 0.02, 0.296, 0.250), 0.006, None, "brass", METAL, 0, 5)
    pipe(m, (px + 0.02, 0.294, 0.254), (px + 0.02, 0.294, 0.222), 0.005, None, "brass", METAL, 0, 5)
    # rolled blanket, held by two straps
    bz, bx, br = 0.484, px + 0.006, 0.070
    prof = [(0, -0.222), (0.020, -0.226), (0.036, -0.220), (0.052, -0.225), (br, -0.210), (br, -0.160), (br, -0.138), (br, 0.138),
            (br, 0.160), (br, 0.210), (0.052, 0.225), (0.036, 0.220), (0.020, 0.226), (0, 0.222)]
    r = m.lathe(prof, (bx, 0, bz), (90, 0, 0), "mustard", MATTE, 0, 12)
    r.paint("coral", where=lambda c, n: 0.135 < abs(c.y) < 0.162 or (abs(c.y) > 0.215 and 0.02 < math.hypot(c.x - bx, c.z - bz) < 0.038))
    r.paint("paper", where=lambda c, n: abs(c.y) > 0.215 and math.hypot(c.x - bx, c.z - bz) > 0.038)
    for s in (1, -1):
        y = s * 0.095
        ring = [Vector((bx + (br + 0.006) * math.cos(math.radians(a)), y, bz + (br + 0.006) * math.sin(math.radians(a))))
                for a in range(-50, 216, 28)]
        down = [Vector((back - 0.008, y, 0.408)), Vector((back - 0.017, y, 0.345)), Vector((back - 0.006, y, 0.298))]
        sweep(m, ring + down, rect(0.036, 0.012), lambda q: (q.x - bx, 0, q.z - bz), c=LEATHER)
        m.box((0.014, 0.048, 0.034), (back - 0.023, y, 0.352), c="brass", mat=METAL, bevel=0.005)
    # landing net stuck behind the pack
    lean = math.radians(-17)
    ax, sd = Vector((0, -math.sin(lean), math.cos(lean))), Vector((0, math.cos(lean), math.sin(lean)))
    foot = Vector((back - 0.012, 0.118, 0.045))
    pipe(m, foot, foot + ax * 0.345, 0.0125, 0.0105, "wood_light", SATIN, 0, 7)
    pipe(m, foot - ax * 0.012, foot + ax * 0.055, 0.0165, 0.0165, LEATHER, MATTE, 0, 7)
    pipe(m, foot + ax * 0.315, foot + ax * 0.355, 0.0165, 0.0150, "brass", METAL, 0, 7)
    hc, hr = foot + ax * 0.445, 0.098
    sweep(m, [hc + (sd * math.cos(TAU * i / 16) * 0.92 + ax * math.sin(TAU * i / 16)) * hr for i in range(16)], ngon(0.0085, 5),
          (1, 0, 0), True, c="wood", mat=SATIN)
    bag = lambda u, v: hc + (sd * u * 0.92 + ax * v) * hr - Vector((0.062 * max(0.0, 1 - u * u - v * v), 0, 0))
    for q in (-0.62, -0.2, 0.2, 0.62):
        e = math.sqrt(1 - q * q)
        for line in ([bag(q, e * t) for t in (-1, -0.5, 0, 0.5, 1)], [bag(e * t, q) for t in (-1, -0.5, 0, 0.5, 1)]):
            sweep(m, line, ngon(0.0034, 3), (1, 0, 0), c="paper")
    # thruster nozzles
    for x0, y0, z0 in NOZZLES:
        t = m.lathe([(0, z0 + 0.040), (0.026, z0 + 0.040), (0.052, z0), (0.061, z0), (0.036, z0 + 0.080), (0.043, z0 + 0.082),
                     (0.043, z0 + 0.115)], (x0, y0, 0), c="steel_dark", mat=METAL, n=12)
        t.paint("lava", glow=0.9, where=lambda c, n: n.z < -0.9 and c.z > z0 + 0.02)
        t.paint("#B5522B", glow=0.35, where=lambda c, n: -0.9 < n.z < -0.2)
        t.paint("brass", mat=METAL, where=lambda c, n: c.z > z0 + 0.081 or (n.z < -0.9 and c.z < z0 + 0.01))
    return m


# ---------------------------------------------------------------- head
def visor_limit(phi):
    c, s = abs(math.cos(math.radians(phi))), math.sin(math.radians(phi))
    b = 37.5 if s > 0 else 43.5
    p = 2.5
    return ((c / 63.0) ** p + (abs(s) / b) ** p) ** (-1 / p)


@model
def char_head():
    m = Model("char_head", 2)
    # the sphere has its poles at the ears, so the racing stripe is simply painted on its middle rows
    h = m.globe(HEAD_R, (0, 0, 0), HELMET, SATIN, 0, 28, 18, rot=(90, 0, 0)).move(*HEAD_C)
    h.paint(TEAM, where=lambda c, n: abs(c.y) < 0.053)
    cut(m, h, lambda c, n: (c - HEAD_C).angle(Vector((1, 0, 0))) < math.radians(33))  # hidden behind the visor
    # visor and its rim
    dark = col("#1A2348")
    v, edge = dome_patch(m, VISOR_R, HEAD_C, visor_limit, 36, 6, dark, GLASS)
    sky_c, low = col("#2E5C86"), col("#121936")

    def glass(co, n, c):
        if abs(c[0] - dark[0]) < 0.004 and abs(c[1] - dark[1]) < 0.004 and abs(c[2] - dark[2]) < 0.004:
            t = max(0.0, min(1.0, (co.z - 0.10) / 0.40))
            return mix(low, sky_c, t * t)
        return c

    m.vcol = glass
    rim = [HEAD_C + (Vector(p) - HEAD_C).normalized() * (HEAD_R + 0.008) for p in edge]
    sweep(m, rim, rect(0.046, 0.036, 0.011), lambda p: p - HEAD_C, closed=True, c=TEAM, mat=SATIN)
    # reflections
    arc_patch(m, VISOR_R + 0.0022, HEAD_C, visor_limit, 98, 158, 0.67, 0.85, 9, "#A9DCEB", GLASS, 0.12, 0.32)
    arc_patch(m, VISOR_R + 0.0022, HEAD_C, visor_limit, 166, 178, 0.71, 0.83, 4, "#A9DCEB", GLASS, 0.12, 0.4)
    # ear caps
    for sgn in (1, -1):
        y = sgn * 0.306
        rot = (-90 * sgn, 0, 0)
        m.cyl(0.110, 0.100, 0.052, (0, y, HEAD_C.z), rot, "suit_shade", SATIN, 0, 18, 0.010)
        m.cyl(0.076, 0.070, 0.02, (0, y + sgn * 0.031, HEAD_C.z), rot, TEAM, SATIN, 0, 16)
        m.cyl(0.034, 0.028, 0.02, (0, y + sgn * 0.045, HEAD_C.z), rot, "brass", METAL, 0, 10)
    # stubby antenna on the left, lamp on the right; both stay outside the hat brims
    base = Vector((-0.035, 0.338, 0.362))
    tip = base + Vector((-0.040, 0.082, 0.112))
    pipe(m, base - (tip - base) * 0.12, base + (tip - base) * 0.32, 0.021, 0.016, "brass", METAL, 0, 8)
    pipe(m, base, tip, 0.0085, 0.007, "steel_dark", METAL, 0, 6)
    m.ball(0.026, tip, "coral", GLOSS, 0.7, 1)
    lamp = Vector((0.045, -0.352, 0.368))
    pipe(m, lamp + Vector((-0.045, 0, 0)), lamp + Vector((0.030, 0, 0)), 0.026, 0.042, "brass", METAL, 0, 12)
    pipe(m, lamp + Vector((0.028, 0, 0)), lamp + Vector((0.044, 0, 0)), 0.045, 0.045, "steel_dark", METAL, 0, 12)
    m.lathe([(0.036, 0.0), (0.028, 0.010), (0.0, 0.015)], lamp + Vector((0.044, 0, 0)), (0, 90, 0), "glow_warm", GLOSS, 1.0, 12)
    pipe(m, lamp + Vector((-0.01, 0.005, -0.03)), lamp + Vector((-0.02, 0.02, -0.085)), 0.013, 0.013, "steel_dark", METAL, 0, 6)
    # breathing vents low at the back
    for sgn in (1, -1):
        for i in range(3):
            d = Vector((-0.83, sgn * 0.44, -0.28 - i * 0.13)).normalized()
            m.box((0.012, 0.060, 0.015), HEAD_C + d * (HEAD_R + 0.001), aim_x(d), NAVY, SATIN, bevel=0.003)
    return m


GLOWCREAM = "#FFF4D6"
EYE_Y = 0.080


@model
def char_eyes():
    m = Model("char_eyes", 3)
    m.ao = 0
    for s in (1, -1):
        pts = [(s * EYE_Y + 0.034 * math.cos(TAU * i / 20), 0.062 * math.sin(TAU * i / 20)) for i in range(20)]
        sphere_poly(m, EYE_R, pts, 0.010, GLOWCREAM, SATIN, 1.0)
    return m


@model
def char_eyes_happy():
    m = Model("char_eyes_happy", 3)
    m.ao = 0
    for s in (1, -1):
        arc = [(s * EYE_Y + 0.044 * math.cos(math.radians(a)), -0.018 + 0.050 * math.sin(math.radians(a))) for a in range(180, -1, -18)]
        sphere_poly(m, EYE_R, list(stroke(arc, 0.028, 4)), 0.010, GLOWCREAM, SATIN, 1.0)
    return m


@model
def char_eyes_x():
    m = Model("char_eyes_x", 3)
    m.ao = 0
    for s in (1, -1):
        a, w = 0.052, 0.0138  # half length and half width of a plus sign, turned by 45 degrees
        plus = [(w, w), (w, a), (-w, a), (-w, w), (-a, w), (-a, -w), (-w, -w), (-w, -a), (w, -a), (w, -w), (a, -w), (a, w)]
        k = math.sqrt(0.5)
        pts = [(s * EYE_Y + (y - z) * k, (y + z) * k) for y, z in plus]
        sphere_poly(m, EYE_R, pts, 0.010, GLOWCREAM, SATIN, 1.0)
    return m


# ---------------------------------------------------------------- limbs
@model
def char_arm():
    m = Model("char_arm", 4)
    s = m.lathe([(0.0, -0.302), (0.056, -0.300), (0.076, -0.280), (0.085, -0.245), (0.081, -0.205), (0.068, -0.180), (0.083, -0.155),
                 (0.097, -0.110), (0.103, -0.055), (0.102, 0.0), (0.088, 0.050), (0.054, 0.084), (0.0, 0.095)], c="suit", n=14)
    s.paint("suit_shade", where=lambda c, n: -0.206 < c.z < -0.158)
    # team band on the upper arm, ring joint at the wrist
    m.lathe([(0.090, -0.102), (0.1065, -0.100), (0.110, -0.058), (0.094, -0.054)], c=TEAM, mat=SATIN, n=14)
    m.lathe([(0.050, -0.320), (0.074, -0.318), (0.081, -0.307), (0.081, -0.290), (0.073, -0.279), (0.050, -0.279)], c="brass",
            mat=METAL, n=14)
    # mitten with a thumb in front
    g = m.lathe([(0.0, -0.440), (0.036, -0.436), (0.064, -0.414), (0.078, -0.380), (0.077, -0.346), (0.062, -0.318), (0.0, -0.314)],
                c=TEAM, mat=SATIN, n=12)
    g.scale(1.06, 0.88, 1.0, about=(0, 0, -0.36))
    m.ball(0.033, (0.074, 0, -0.350), TEAM, SATIN, 0, 1, (0.85, 0.85, 1.35), (0, 32, 0))
    return m


@model
def char_leg():
    m = Model("char_leg", 5)
    s = m.lathe([(0.0, -0.245), (0.080, -0.243), (0.095, -0.215), (0.099, -0.185), (0.086, -0.158), (0.103, -0.130), (0.117, -0.080),
                 (0.121, -0.030), (0.111, 0.020), (0.080, 0.058), (0.0, 0.070)], c="suit", n=14)
    s.paint("suit_shade", where=lambda c, n: -0.187 < c.z < -0.132)
    # boot: shaft, round toe, thick sole
    b = m.lathe([(0.0, -0.350), (0.100, -0.350), (0.104, -0.300), (0.098, -0.250), (0.107, -0.242), (0.107, -0.208), (0.080, -0.200)],
                c=NAVY, mat=SATIN, n=14)
    b.paint(TEAM, where=lambda c, n: -0.246 < c.z < -0.205 or n.z > 0.9)
    f = m.globe(1.0, (0.066, 0, -0.343), NAVY, SATIN, 0, 16, 10, (0.134, 0.104, 0.086), (0, 90, 0), False)
    cut(m, f, lambda c, n: c.z < -0.352)
    f.paint("suit", where=lambda c, n: c.x > 0.128)
    m.lathe([(0.094, -0.352), (0.112, -0.350), (0.112, -0.336), (0.098, -0.332)], c=LEATHER_D, mat=SATIN, n=14)
    outline = [(-0.116, -0.052), (-0.090, -0.088), (-0.015, -0.108), (0.085, -0.115), (0.160, -0.094), (0.200, -0.050), (0.210, 0.0)]
    outline = outline + [(x, -y) for x, y in reversed(outline[:-1])]
    so = m.slab(outline, 0.038, (0, 0, -0.361), c="paper", mat=MATTE, bevel=0.007)
    so.paint("papershade", where=lambda c, n: n.z < -0.5)
    for x in (-0.060, 0.0, 0.060, 0.120):  # treads
        m.box((0.024, 0.165, 0.008), (x, 0, -0.378), c="papershade")
    return m


# ---------------------------------------------------------------- rod, reel, hook
def lx(m, prof, c, mat=MATTE, n=10, glow=0.0, at=(0, 0, 0), k=1.0):
    """Lathe along +X: profile (radius, x). k scales the radii."""
    return m.lathe([(r * k, x) for r, x in prof], at, (0, 90, 0), c, mat, glow, n)


@model
def rod():
    m = Model("rod", 6)
    m.ao_dist = 0.10
    K = 1.18
    lx(m, [(0, -0.345), (0.020, -0.342), (0.032, -0.325), (0.032, -0.305), (0.022, -0.295)], "coral", SATIN, k=K)
    w = lx(m, [(0.021, -0.300), (0.0225, -0.260), (0.0245, -0.200), (0.0225, -0.140), (0.021, -0.100)], "wood", SATIN, k=K)
    vary(w, 0.05, 3)
    lx(m, [(0.018, -0.306), (0.0285, -0.304), (0.0285, -0.286), (0.018, -0.284)], "brass", METAL, k=K)
    k = lx(m, [(0.020, -0.100), (0.029, -0.096), (0.031, -0.050), (0.032, 0.0), (0.031, 0.050), (0.029, 0.092), (0.020, 0.096)], CORK, MATTE, 12, k=K)
    vary(k, 0.10, 5)
    lx(m, [(0.018, -0.114), (0.0315, -0.112), (0.0315, -0.096), (0.018, -0.094)], "brass", METAL, 12, k=K)
    lx(m, [(0.018, 0.092), (0.0315, 0.094), (0.0315, 0.112), (0.018, 0.114)], "brass", METAL, 12, k=K)
    # reel seat
    vary(lx(m, [(0.023, 0.108), (0.023, 0.310)], "wood_dark", SATIN, k=K), 0.06, 4)
    lx(m, [(0.020, 0.300), (0.0300, 0.302), (0.0300, 0.320), (0.020, 0.322)], "brass", METAL, 12, k=K)
    vary(lx(m, [(0.020, 0.316), (0.0285, 0.320), (0.0290, 0.370), (0.0225, 0.425), (0.018, 0.430)], CORK, MATTE, 12, k=K), 0.10, 6)
    # bamboo pole with swollen nodes and coral bindings
    x0, x1 = 0.42, 1.085
    rad = lambda x: 0.0245 + (0.0145 - 0.0245) * (x - x0) / (x1 - x0)
    nodes = [0.42, 0.565, 0.715, 0.855, 0.975, 1.085]
    prof = []
    for a, b in zip(nodes, nodes[1:]):
        prof += [(rad(a) * 1.17, a), (rad(a), a + 0.012), (rad(b), b - 0.010)]
    prof += [(rad(x1) * 1.1, x1)]
    pole = lx(m, prof, "#E3B15A", SATIN, 9)
    vary(pole, 0.05, 8)
    pole.paint("#B98238", where=lambda c, n: any(-0.011 < c.x - q < 0.013 for q in nodes))
    for a, b in ((0.452, 0.505), (0.650, 0.690), (0.900, 0.930)):
        lx(m, [(rad(a) * 0.9, a), (rad(a) + 0.0038, a + 0.002), (rad(b) + 0.0038, b - 0.002), (rad(b) * 0.9, b)], "coral", SATIN, 9)
    # line guides on top
    for x, r in ((0.478, 0.024), (0.670, 0.021), (0.822, 0.018), (0.945, 0.0155)):
        z = rad(x) + r + 0.009
        m.torus(r, 0.0044, (x, 0, z), (0, 90, 0), "brass", METAL, 0, 10, 4)
        m.box((0.044, 0.012, 0.008), (x, 0, rad(x) + 0.004), c="brass", mat=METAL)
        m.box((0.009, 0.010, 0.014), (x, 0, rad(x) + 0.008), c="brass", mat=METAL)
    # launcher ring
    tx = ROD_TIP[0]
    lx(m, [(0.010, 1.045), (0.0215, 1.048), (0.0240, 1.078), (0.0170, 1.096), (0, 1.098)], "brass", METAL, 10)
    m.torus(0.054, 0.0110, (tx, 0, 0), (0, 90, 0), "brass", METAL, 0, 16, 6)
    m.torus(0.054, 0.0085, (tx - 0.022, 0, 0), (0, 90, 0), "coral", SATIN, 0, 16, 5)
    for a in (90, 210, 330):
        d = Vector((0, math.cos(math.radians(a)), math.sin(math.radians(a))))
        beam(m, Vector((1.062, 0, 0)) + d * 0.014, Vector((tx - 0.008, 0, 0)) + d * 0.055, 0.015, 0.011, "brass", METAL, up=d)
    # reel housing: foot, two rings, pillars, enamel cap on the left
    rx, _, rz = ROD_REEL
    m.box((0.130, 0.026, 0.016), (rx, 0, 0.031), c="brass", mat=METAL, bevel=0.004)
    m.box((0.046, 0.080, 0.022), (rx, 0, 0.040), c="brass", mat=METAL, bevel=0.005)
    for s in (1, -1):
        m.torus(0.068, 0.0095, (rx, s * 0.044, rz), (90, 0, 0), "brass", METAL, 0, 16, 5)
    for a in (35, 90, 145, 215, 325):
        d = Vector((math.cos(math.radians(a)), 0, math.sin(math.radians(a)))) * 0.068
        pipe(m, Vector((rx, -0.044, rz)) + d, Vector((rx, 0.044, rz)) + d, 0.0068, None, "brass", METAL, 0, 6)
    cap = m.lathe([(0, 0.039), (0.068, 0.039), (0.068, 0.046), (0.051, 0.051), (0.046, 0.054), (0.024, 0.055), (0.019, 0.062), (0, 0.064)],
                  (rx, 0, rz), (-90, 0, 0), "paper", SATIN, 0, 16)
    cap.paint("coral", where=lambda c, n: 0.026 < math.hypot(c.x - rx, c.z - rz) < 0.047 and n.y > 0.5)
    cap.paint("brass", mat=METAL, where=lambda c, n: math.hypot(c.x - rx, c.z - rz) < 0.023 and c.y > 0.05)
    return m


@model
def boomerang():
    """Two painted wooden blades and a brass elbow. Lies in the XY plane, turns about the origin."""
    m = Model("boomerang", 9)
    tip, elbow = Vector((-0.30, 0.46, 0)), Vector((0.27, 0, 0))
    arm = catmull([tip, Vector((0.02, 0.255, 0)), Vector((0.205, 0.095, 0)), elbow, Vector((0.205, -0.095, 0)), Vector((0.02, -0.255, 0)), Vector((tip.x, -tip.y, 0))], 4)
    k = len(arm) - 1
    # thicker in the middle, flat underneath like a wing
    blade = [(-0.075, 0.0), (0.075, 0.0), (0.052, 0.024), (0.0, 0.034), (-0.052, 0.022)]
    size = [0.60 + 0.42 * math.sin(math.pi * min(1.0, 0.16 + 0.68 * i / k)) for i in range(k + 1)]
    p = sweep(m, arm, blade, UP, size=size, c="coral", mat=SATIN)
    far = lambda c: math.hypot(c.x - 0.27, c.y)
    p.paint("paper", where=lambda c, n: 0.30 < far(c) < 0.42)
    p.paint("brass", mat=METAL, where=lambda c, n: far(c) > 0.62 or far(c) < 0.07)
    p.paint(NAVY, where=lambda c, n: 0.47 < far(c) < 0.55)
    m.lathe([(0.0, -0.012), (0.040, -0.010), (0.044, 0.030), (0.030, 0.046), (0.0, 0.050)], (0.245, 0, 0), (0, 0, 0), "brass", METAL, 0, 10)
    return m


@model
def rod_reel():
    m = Model("rod_reel", 7)
    y = (90, 0, 0)  # +Z of the lathe becomes -Y: the crank is on the right hand side
    spool = m.lathe([(0, -0.034), (0.056, -0.034), (0.058, -0.030), (0.056, -0.026), (0.046, -0.022), (0.048, -0.008), (0.047, 0.004), (0.048, 0.015),
                     (0.046, 0.022), (0.056, 0.026), (0.058, 0.030), (0.056, 0.034), (0, 0.034)], (0, 0, 0), y, "brass", METAL, 0, 14)
    spool.paint(lambda c, n: mix("paper", "suit_shade", 0.5 + 0.5 * math.sin(c.y * 900)), mat=MATTE,
                where=lambda c, n: abs(c.y) < 0.0215 and math.hypot(c.x, c.z) > 0.03)
    for a in (0, 90, 180, 270):  # holes in the flange, so that the spinning shows
        d = polar(0.037, a)
        m.cyl(0.0095, 0.0095, 0.003, (d.x, -0.0345, d.y), y, "ink", SATIN, 0, 8)
    m.lathe([(0.011, 0.030), (0.011, 0.072), (0.016, 0.074), (0.016, 0.086), (0, 0.089)], (0, 0, 0), y, "steel_dark", METAL, 0, 8)
    m.box((0.092, 0.008, 0.020), (0.030, -0.0775, 0), c="brass", mat=METAL, bevel=0.003)
    m.ball(0.013, (-0.020, -0.0775, 0), "brass", METAL, 0, 0)
    m.lathe([(0.007, 0.076), (0.007, 0.092), (0.015, 0.096), (0.019, 0.114), (0.0170, 0.131), (0.0, 0.138)], (0.065, 0, 0), y, "coral", SATIN, 0, 8)
    return m


@model
def hook():
    m = Model("hook", 8)
    m.torus(0.023, 0.0072, (0, 0, 0), (90, 0, 0), "brass", POLISHED, 0, 12, 6)
    lx(m, [(0.0, 0.016), (0.0145, 0.018), (0.0155, 0.030), (0.0120, 0.036), (0.0120, 0.205), (0.0, 0.205)], "brass", METAL, 10)
    for a, b in ((0.046, 0.078), (0.092, 0.124)):
        lx(m, [(0.008, a), (0.0190, a + 0.002), (0.0190, b - 0.002), (0.008, b)], "coral" if a < 0.06 else "paper", SATIN, 10)
    # crown and spear tip
    crown = lx(m, [(0.008, 0.180), (0.026, 0.188), (0.031, 0.212), (0.024, 0.232), (0.0150, 0.240), (0.0300, 0.250), (0.0320, 0.262), (0.0, 0.352)],
               "brass", METAL, 8)
    crown.paint("coral", mat=SATIN, where=lambda c, n: 0.190 < c.x < 0.212)
    crown.paint("steel_light", mat=POLISHED, where=lambda c, n: c.x > 0.250)
    # three curved prongs with barbs
    for a in (90, 210, 330):
        d = Vector((0, math.cos(math.radians(a)), math.sin(math.radians(a))))
        x = Vector((1, 0, 0))
        w = d.cross(x).normalized()
        path = [x * 0.212 + d * 0.012, x * 0.232 + d * 0.047, x * 0.222 + d * 0.086, x * 0.188 + d * 0.112, x * 0.146 + d * 0.119,
                x * 0.108 + d * 0.109]
        path = catmull(path, 3)
        k = len(path) - 1
        size = [1.0 - 0.42 * (i / k) for i in range(k + 1)]
        sweep(m, path, rect(0.024, 0.022, 0.006), lambda q: (q - x * 0.150), size=size, c="brass", mat=METAL)
        # arrow shaped barb, point at the end, one long spur towards the shank
        t = (path[-1] - path[-3]).normalized()
        n_in = (-d - t * (-d).dot(t)).normalized()
        o = path[-1]
        m.hull([o + t * 0.052, o + n_in * 0.036 - t * 0.016, o - n_in * 0.013 - t * 0.004, o + w * 0.013 - t * 0.004, o - w * 0.013 - t * 0.004,
                o + n_in * 0.012 - t * 0.010], "steel_light", POLISHED)
    return m


# ---------------------------------------------------------------- hats
def dome_z(r):
    """Height of the helmet surface at radius r, relative to the hat origin on top of it."""
    return math.sqrt(HEAD_R ** 2 - r * r) - HEAD_R


def band(m, prof_r, z0, z1, t, c, n=16, mat=MATTE, rot=(0, 0, 0)):
    """Ribbon around a crown. prof_r(z) = radius of the crown."""
    return m.lathe([(prof_r(z0) - 0.004, z0), (prof_r(z0) + t, z0 + 0.003), (prof_r(z1) + t, z1 - 0.003), (prof_r(z1) - 0.004, z1)], (0, 0, 0), rot, c, mat, 0, n)


def lerp_prof(prof):
    def r(z):
        for (r0, z0), (r1, z1) in zip(prof, prof[1:]):
            if min(z0, z1) <= z <= max(z0, z1) and z1 != z0:
                return r0 + (r1 - r0) * (z - z0) / (z1 - z0)
        return prof[0][0]
    return r


def feather(m, base, d, length, width, c, c2="paper", up=UP, bend=0.18):
    """A flat curved feather with a pale quill."""
    base, d, u = Vector(base), Vector(d).normalized(), Vector(up).normalized()
    s = d.cross(u).normalized()
    u = s.cross(d).normalized()
    pts, size = [], []
    for i, w in enumerate((0.25, 0.75, 1.0, 0.95, 0.7, 0.12)):
        t = i / 5
        pts.append(base + d * (length * t) - u * (bend * length * t * t))
        size.append(w)
    p = sweep(m, pts, [(-width / 2, 0), (0, -0.006), (width / 2, 0), (0, 0.006)], u, size=size, c=c)
    vary(p, 0.10, 3)
    sweep(m, [q + u * 0.002 for q in pts], [(-0.004, 0), (0, -0.007), (0.004, 0), (0, 0.007)], u, c=c2)
    return p


@model
def hat_bucket():
    m = Model("hat_bucket", 20)
    cloth, dark, light = "#A9A662", "#87854A", "#C7C384"
    crown = [(0.240, -0.118), (0.232, -0.045), (0.218, 0.035), (0.203, 0.085), (0.178, 0.112), (0.150, 0.117), (0.085, 0.121), (0.034, 0.123), (0.0, 0.123)]
    r = lerp_prof(crown)
    c = m.lathe(crown, c=cloth, n=16)
    c.paint(lambda ce, n: light if int((math.degrees(math.atan2(ce.y, ce.x)) % 360) // 45) % 2 else cloth, where=lambda ce, n: ce.z < 0.10)
    c.paint(light, where=lambda ce, n: ce.z > 0.112)
    m.lathe([(0.180, 0.106), (0.190, 0.111), (0.181, 0.119), (0.170, 0.117)], c=dark, n=16)  # piping around the top
    m.lathe([(0.0, 0.112), (0.020, 0.119), (0.018, 0.131), (0.0, 0.135)], c=dark, n=8)  # button
    # floppy brim, a bit higher in front so that the face stays visible
    br = m.lathe([(0.226, -0.112), (0.262, -0.126), (0.310, -0.147), (0.356, -0.166), (0.374, -0.170), (0.377, -0.160), (0.358, -0.151), (0.310, -0.130),
                  (0.262, -0.107), (0.226, -0.092)], c=cloth, n=28)

    def flop(q):
        a, rr = math.atan2(q.y, q.x), math.hypot(q.x, q.y)
        k = max(0.0, (rr - 0.226) / 0.15)
        return Vector((q.x, q.y, q.z + k * (0.030 * max(-0.2, math.cos(a)) + 0.013 * math.sin(3 * a + 0.6) + 0.007 * math.sin(5 * a) + 0.016)))

    br.displace(flop)
    for lo, hi, tint in ((0.262, 0.310, light), (0.356, 0.40, dark), (0.0, 0.262, dark)):
        br.paint(tint, where=lambda ce, n: lo < math.hypot(ce.x, ce.y) < hi)
    band(m, r, -0.094, -0.030, 0.008, LEATHER, 16)
    for a in (150, 162, 198, 210):  # breathing holes
        z = 0.045
        rivet(m, polar(r(z) - 0.002, a, z), polar(1, a), 0.013, "brass", METAL, 8, 0.4)

    def spot(a, z, out):
        return polar(r(z) + out, a, z), polar(1, a), polar(1, a + 90)

    # painted fish lure, front right
    o, d, s = spot(-34, -0.056, 0.026)
    f = m.slab(fish2d(0.062), 0.028, o, (0, 0, 0), "coral", GLOSS, 0, 0.006)
    f.rotate(90, 0, -34 + 90, about=o)
    f.paint("paper", where=lambda ce, n: ce.z < o.z - 0.006)
    f.paint("mustard", where=lambda ce, n: (ce - o).dot(s) < -0.034)
    m.cyl(0.0088, 0.0088, 0.006, o + s * 0.034 + d * 0.0145 + Vector((0, 0, 0.007)), aim_z(d), "white", GLOSS, 0, 8)
    m.cyl(0.0046, 0.0046, 0.006, o + s * 0.035 + d * 0.0170 + Vector((0, 0, 0.007)), aim_z(d), "ink", GLOSS, 0, 6)
    sweep(m, catmull([o + Vector((0, 0, -0.016)) + d * 0.004, o + Vector((0, 0, -0.036)) + d * 0.014, o + s * 0.014 + Vector((0, 0, -0.050)) + d * 0.020,
                      o + s * 0.030 + Vector((0, 0, -0.038)) + d * 0.022, o + s * 0.030 + Vector((0, 0, -0.026)) + d * 0.022], 3), ngon(0.0042, 5), d, c="steel_light", mat=METAL)
    # red and white float
    o, d, s = spot(20, -0.050, 0.030)
    b = m.ball(0.034, o, "white", GLOSS, 0, 1)
    b.paint("coral", where=lambda ce, n: ce.z > o.z - 0.002)
    pipe(m, o - Vector((0, 0, 0.044)), o + Vector((0, 0, 0.060)), 0.0055, None, "mustard", SATIN, 0, 6)
    # feather fly with a gold bead
    o, d, s = spot(-88, -0.058, 0.014)
    for k, (tilt, cc) in enumerate(((-26, "sea"), (0, "mustard"), (24, "coral"), (44, "sky"))):
        q = (s * math.sin(math.radians(tilt)) * 0.9 + Vector((0, 0, math.cos(math.radians(tilt)))) + d * 0.35).normalized()
        m.hull([o, o + q * 0.066 + s * 0.017, o + q * 0.066 - s * 0.017, o + q * 0.066 + d * 0.009, o + q * 0.125], cc, SATIN)
    m.ball(0.0165, o, "brass", POLISHED, 0, 0)
    # big hook pinned to the band
    o, d, s = spot(64, -0.060, 0.013)
    j = catmull([o - s * 0.034 + Vector((0, 0, 0.032)), o + s * 0.012 + Vector((0, 0, 0.026)), o + s * 0.040 + Vector((0, 0, 0.004)), o + s * 0.034 + Vector((0, 0, -0.026)),
                 o + s * 0.006 + Vector((0, 0, -0.030)), o - s * 0.008 + Vector((0, 0, -0.012))], 3)
    sweep(m, j, ngon(0.0068, 5), d, c="steel_light", mat=METAL)
    m.torus(0.009, 0.0036, o - s * 0.042 + Vector((0, 0, 0.032)), aim_z(d), "steel_light", METAL, 0, 8, 4)
    # spoon spinner at the back
    o, d, s = spot(-140, -0.060, 0.016)
    m.lathe([(0, -0.034), (0.014, -0.022), (0.017, -0.004), (0.010, 0.020), (0, 0.028)], o, c="brass", mat=POLISHED, n=8)
    m.ball(0.0105, o + Vector((0, 0, 0.034)), "coral", GLOSS, 0, 0)
    m.all().rotate(ry=-3).move(-0.004, 0, 0.009)  # pushed back a little, the face stays visible
    return m


@model
def hat_cone():
    m = Model("hat_cone", 21)
    q = 0.215
    pts = []
    for sx, sy in ((1, 1), (-1, 1), (-1, -1), (1, -1)):
        near = ((q, q - 0.055), (q - 0.018, q - 0.018), (q - 0.055, q))
        for a, b in near if sx * sy > 0 else reversed(near):
            pts.append((sx * a, sy * b))
    base = m.slab(pts, 0.034, (0, 0, -0.012), c="#D9502E", mat=SATIN, bevel=0.009)
    base.paint("#B23E22", where=lambda c, n: n.z < 0.5)
    zs = [0.0, 0.028, 0.050, 0.140, 0.225, 0.300, 0.365, 0.460, 0.468, 0.468]
    rs = [0.168, 0.162, 0.146, 0.116, 0.092, 0.072, 0.055, 0.032, 0.026, 0.0]
    c = m.lathe(list(zip(rs, zs)), c="#F0612F", mat=SATIN, n=16)
    c.paint("white", glow=0.12, where=lambda ce, n: 0.142 < ce.z < 0.224 or 0.302 < ce.z < 0.364)
    c.paint("#7E2B18", where=lambda ce, n: ce.z > 0.466)
    vary(c, 0.035, 5)
    # scuffs: this one has seen things
    for a, z, w in ((-50, 0.085, 0.05), (110, 0.255, 0.04)):
        r = lerp_prof(list(zip(rs, zs)))(z)
        m.box((0.006, w, 0.030), polar(r + 0.001, a, z), (0, -18, a), "steel_dark", MATTE, bevel=0.002)
    m.all().rotate(rx=6, ry=-5)
    return m


@model
def hat_crown():
    m = Model("hat_crown", 22)
    fur = m.torus(0.204, 0.034, (0, 0, -0.052), c="#FBF4E6", n=20, m=7)
    fur.displace(lambda q: q + Vector((0, 0, 0.004 * math.sin(9 * math.atan2(q.y, q.x)))))
    for i in range(10):
        a = 36 * i + 9
        m.hull([polar(0.2375, a - 2.6, -0.050), polar(0.2375, a + 2.6, -0.050), polar(0.2360, a, -0.030), polar(0.2340, a, -0.072), polar(0.243, a, -0.052)],
               "ink", MATTE)
    # velvet cap with a gathered top
    v = m.lathe([(0.190, -0.04), (0.196, 0.030), (0.180, 0.085), (0.130, 0.118), (0.060, 0.120), (0.0, 0.112)], c="#A8323B", n=16)
    v.displace(lambda q: q + Vector((0, 0, 0.012 * math.cos(8 * math.atan2(q.y, q.x)) * (1 if q.z > 0.05 and math.hypot(q.x, q.y) > 0.01 else 0))))
    vary(v, 0.08, 4)
    m.lathe([(0, 0.112), (0.026, 0.118), (0.030, 0.138), (0.018, 0.154), (0, 0.158)], c="brass", mat=METAL, n=8)
    # gold wall with eight points
    n = 32
    bv, bf = m._snap()
    top = [0.210, 0.112, 0.070, 0.112]
    rows = []
    for i in range(n):
        a = 360 * i / n
        h = top[i % 4]
        flare = 0.215 + 0.20 * h
        rows.append([m.bm.verts.new(p) for p in (polar(0.215, a, -0.032), polar(0.219, a, 0.030), polar(flare, a, h), polar(flare - 0.014, a, h),
                                                 polar(0.203, a, 0.030), polar(0.200, a, -0.032))])
    for i in range(n):
        a, b = rows[i], rows[(i + 1) % n]
        for j in range(5):
            m.bm.faces.new([a[j], b[j], b[j + 1], a[j + 1]])
    wall = m._add(bv, bf, "stardust", POLISHED, 0.06, False)
    wall.paint("brass", where=lambda c, nn: nn.x * c.x + nn.y * c.y < 0)
    m.torus(0.219, 0.0085, (0, 0, -0.016), c="brass", mat=METAL, n=20, m=5)
    m.torus(0.2215, 0.0070, (0, 0, 0.038), c="brass", mat=METAL, n=20, m=5)
    for i in range(8):
        a = 45 * i
        m.ball(0.0175, polar(0.215 + 0.20 * 0.21 - 0.006, a, 0.216), "pearl", GLOSS, 0.12, 1)
        g = ("coral", "sky", "crystal", "life")[i % 4]
        m.hull([polar(0.2185, a, 0.010) + Vector((0, 0, dz)) + polar(1, a + 90) * dy for dy, dz in ((0.020, 0), (-0.020, 0), (0, 0.020), (0, -0.020))]
               + [polar(0.236, a, 0.010) + Vector((0, 0, dz)) + polar(1, a + 90) * dy for dy, dz in ((0.009, 0), (-0.009, 0), (0, 0.009), (0, -0.009))],
               g, GLOSS, 0.25)
    m.all().rotate(ry=-5)
    return m


@model
def hat_tophat():
    m = Model("hat_tophat", 23)
    felt, sheen = "#2E3763", "#46528A"
    prof = [(0.190, -0.070), (0.180, -0.030), (0.172, 0.080), (0.176, 0.200), (0.194, 0.318), (0.190, 0.332), (0.168, 0.334), (0.0, 0.322)]
    r = lerp_prof(prof)
    c = m.lathe(prof, c=felt, mat=SATIN, n=20)
    c.paint(sheen, where=lambda ce, n: ce.z > 0.31 and math.hypot(ce.x, ce.y) > 0.165)
    vary(c, 0.05, 2)
    br = m.lathe([(0.180, -0.072), (0.250, -0.074), (0.310, -0.066), (0.330, -0.052), (0.326, -0.040), (0.306, -0.050), (0.250, -0.058), (0.180, -0.054)],
                 c=felt, mat=SATIN, n=28)

    def curl(q):
        a, rr = math.atan2(q.y, q.x), math.hypot(q.x, q.y)
        k = max(0.0, (rr - 0.18) / 0.15)
        s = math.sin(a) ** 2
        return Vector((q.x * (1 + 0.06 * k * (1 - s)), q.y * (1 - 0.06 * k * s), q.z + k * k * (0.085 * s - 0.022 * (1 - s))))

    br.paint(sheen, where=lambda ce, n: math.hypot(ce.x, ce.y) > 0.316)
    br.displace(curl)
    band(m, r, -0.052, 0.022, 0.007, "coral", 20, SATIN)
    # brass buckle in front
    x = r(-0.015) + 0.006
    m.box((0.016, 0.082, 0.070), (x, 0, -0.015), c="brass", mat=METAL, bevel=0.006)
    m.box((0.012, 0.050, 0.040), (x + 0.005, 0, -0.015), c="coral", mat=SATIN)
    m.box((0.010, 0.010, 0.050), (x + 0.009, 0, -0.015), c="brass", mat=METAL)
    # feather, and a daisy in the ribbon
    feather(m, polar(r(0) + 0.012, -66, -0.030), (-0.62, -0.42, 1.0), 0.34, 0.086, "paper", "mustard", (0.55, -1.0, 0.25), 0.16)
    o, d = polar(r(-0.01) + 0.014, -62, -0.012), polar(1, -62)
    s = polar(1, 28)
    for i in range(7):
        a = TAU * i / 7
        p = o + (s * math.cos(a) + Vector((0, 0, 1)) * math.sin(a)) * 0.024
        m.ball(0.016, p, "white", MATTE, 0, 0, (1, 1, 1))
    m.ball(0.0155, o + d * 0.012, "mustard", MATTE, 0, 0)
    return m


@model
def hat_chef():
    m = Model("hat_chef", 24)
    cloth, fold = "#FFFBF0", "#E9DFCB"
    b = m.lathe([(0.212, -0.088), (0.216, -0.080), (0.206, 0.060), (0.190, 0.066)], c=cloth, n=32)
    b.paint(fold, where=lambda c, n: int((math.degrees(math.atan2(c.y, c.x)) % 360) // 11.25) % 2 == 0)
    m.lathe([(0.205, -0.094), (0.223, -0.092), (0.223, -0.066), (0.207, -0.062)], c="coral", mat=SATIN, n=32)
    # puffy top
    rr = random.Random(5)
    for i in range(8):
        a = 45 * i + rr.uniform(-6, 6)
        s = rr.uniform(0.112, 0.130)
        vary(m.ball(s, polar(0.170, a, 0.158 + rr.uniform(-0.012, 0.022)), cloth, MATTE, 0, 1, (1, 1, 0.86)), 0.02, i)
    vary(m.ball(0.200, (0.01, -0.012, 0.205), cloth, MATTE, 0, 1, (1, 1, 0.66), (0, 0, 20)), 0.02, 9)
    m.lathe([(0.0, 0.05), (0.205, 0.052), (0.225, 0.10), (0.205, 0.15), (0, 0.18)], c=cloth, n=16)
    # wooden spoon in the band and a sprig of green
    o = polar(0.219, -30, -0.040)
    up = (polar(1.0, -120) + polar(0.42, -30) + Vector((0, 0, 0.52))).normalized()
    pipe(m, o - up * 0.060, o + up * 0.150, 0.0090, 0.0105, "wood", MATTE, 0, 6)
    m.ball(0.046, (0, 0, 0), "wood_light", MATTE, 0, 1, (0.78, 0.34, 1.15)).rotate(*aim_z(up, polar(1, -30))).move(*(o + up * 0.185))
    o = polar(0.214, 38, -0.030)
    for k, (dy, dz) in enumerate(((-0.022, 0.028), (0.0, 0.046), (0.022, 0.028), (-0.012, 0.012), (0.014, 0.010))):
        s = polar(1, 128)
        o = polar(0.214 + 0.0018 * k, 38, -0.030)
        m.hull([o + s * dy * 0.2, o + s * (dy + 0.014) + Vector((0, 0, dz)), o + s * (dy - 0.014) + Vector((0, 0, dz)), o + s * dy + polar(0.012, 38) + Vector((0, 0, dz)),
                o + s * dy * 1.3 + Vector((0, 0, dz + 0.026))], "leaf" if k % 2 else "leaf_light", MATTE)
    return m


@model
def hat_propeller():
    m = Model("hat_propeller", 25)
    prof = [(0.242, -0.118), (0.240, -0.085), (0.224, -0.030), (0.186, 0.022), (0.128, 0.056), (0.060, 0.073), (0.0, 0.078)]
    c = m.lathe(prof, c="coral", n=16)
    cols = ("coral", "paper", "mustard", "sea")
    c.paint(lambda ce, n: cols[int((math.degrees(math.atan2(ce.y, ce.x)) % 360) // 45) % 4])
    m.torus(0.243, 0.017, (0, 0, -0.112), c=NAVY, n=20, m=6)
    # short peak in front
    peak = m.lathe([(0.226, -0.122), (0.300, -0.128), (0.352, -0.142), (0.356, -0.134), (0.302, -0.112), (0.226, -0.104), (0.226, -0.122)], c=NAVY, mat=SATIN, n=10, arc=100)
    peak.rotate(rz=-50)
    # button, spindle and two twisted blades
    m.lathe([(0.0, 0.066), (0.034, 0.070), (0.030, 0.088), (0.012, 0.094), (0.010, 0.140), (0.0, 0.142)], c="brass", mat=METAL, n=10)
    for s, cc in ((1, "coral"), (-1, "sky")):
        pts = [Vector((0, s * y, 0.142)) for y in (0.010, 0.050, 0.110, 0.170, 0.205)]
        ups = [Vector((s * t, 0, 1)) for t in (0.75, 0.70, 0.60, 0.48, 0.42)]
        sweep(m, pts, [(-0.030, 0), (0, -0.006), (0.030, 0), (0, 0.006)], ups, size=[0.45, 1.0, 1.35, 1.25, 0.55], c=cc, mat=SATIN)
    m.lathe([(0, 0.122), (0.020, 0.128), (0.022, 0.150), (0.012, 0.166), (0, 0.170)], c="mustard", mat=SATIN, n=8)
    m.all().rotate(ry=-3)
    return m


@model
def hat_pirate():
    m = Model("hat_pirate", 26)
    felt, inner = "#333A5E", "#262C4A"
    c = m.lathe([(0.224, -0.104), (0.214, -0.020), (0.196, 0.070), (0.150, 0.118), (0.070, 0.136), (0, 0.138)], c=felt, n=18)
    vary(c, 0.05, 3)
    # brim folded up on three sides, one of them in front
    n = 48
    bv, bf = m._snap()
    rows = []
    for i in range(n):
        a = 360.0 * i / n
        k = 0.5 + 0.5 * math.cos(math.radians(3 * a))       # 1 in the middle of a fold, 0 at a corner
        k = k * k * (3 - 2 * k)
        front = max(0.0, math.cos(math.radians(a))) ** 2
        rm, zm = 0.262 + 0.040 * (1 - k), -0.098 + 0.012 * (1 - k)
        re, ze = 0.282 + 0.128 * (1 - k), -0.055 + (0.200 + 0.070 * front) * k
        t = 0.016
        out = polar(1, a)
        lean = Vector((ze - zm, 0, -(re - rm)))
        lean.normalize()
        off = out * (lean.x * t) + Vector((0, 0, lean.z * t))
        rows.append([m.bm.verts.new(p) for p in (polar(0.212, a, -0.112), polar(rm, a, zm - 0.010), polar(re, a, ze) + off * 0.5, polar(re, a, ze) + Vector((0, 0, 0.012)),
                                                 polar(re, a, ze) - off * 0.5, polar(rm, a, zm) - off * 0.9 + Vector((0, 0, 0.004)), polar(0.212, a, -0.090))])
    for i in range(n):
        a, b = rows[i], rows[(i + 1) % n]
        for j in range(6):
            m.bm.faces.new([a[j], b[j], b[j + 1], a[j + 1]])
    brim = m._add(bv, bf, felt, MATTE, 0, False)
    for i, f in enumerate(brim.faces):
        f[m.lcol] = Vector(col((felt, felt, "brass", "brass", inner, inner)[i % 6]))
        if i % 6 in (2, 3):
            f[m.lrough], f[m.lmetal] = METAL
    # fish skeleton on the front fold
    lean = math.degrees(math.atan2(0.020, 0.27))
    o = Vector((0.291, 0, 0.055))
    em = []
    white = "#FFF8E6"
    em.append(m.ball(0.036, (0, 0.066, 0.004), white, MATTE, 0.05, 1, (0.45, 1.0, 0.86)))
    em.append(m.hull([(0.004, 0.084, -0.020), (0.004, 0.055, -0.024), (-0.004, 0.084, -0.020), (-0.004, 0.055, -0.024), (0.004, 0.082, -0.042), (0.004, 0.060, -0.040),
                      (-0.004, 0.082, -0.042), (-0.004, 0.060, -0.040)], white, MATTE, 0.05))
    for y in (0.056, 0.080):
        em.append(m.cyl(0.0095, 0.0095, 0.010, (0.014, y, 0.006), (0, 90, 0), "ink", MATTE, 0, 8))
    em.append(beam(m, (0, 0.034, 0), (0, -0.074, 0), 0.010, 0.010, white, MATTE, 0.05))
    for y, h in ((0.018, 0.040), (-0.006, 0.034), (-0.030, 0.026)):
        for s in (1, -1):
            em.append(beam(m, (0, y, 0), (0, y - 0.012, s * h), 0.010, 0.0095, white, MATTE, 0.05, up=(1, 0, 0)))
    for s in (1, -1):
        em.append(m.hull([(0.004, -0.066, 0), (-0.004, -0.066, 0), (0.004, -0.106, s * 0.034), (-0.004, -0.106, s * 0.034), (0.004, -0.092, 0), (-0.004, -0.092, 0)], white, MATTE, 0.05))
    for p in em:
        p.rotate(ry=lean).move(*o)
    # coral plume
    feather(m, (-0.010, -0.205, -0.010), (-0.26, -0.20, 1.0), 0.40, 0.120, "coral", "paper", (0.80, -0.62, 0.35), 0.55)
    m.lathe([(0, -0.006), (0.026, 0), (0.026, 0.010), (0, 0.018)], (-0.006, -0.206, 0.030), aim_z((0.45, -1, 0.35)), "brass", METAL, 0, 8)
    return m


@model
def hat_wizard():
    m = Model("hat_wizard", 27)
    cloth, light = "#34508F", "#4B6BB0"
    br = m.lathe([(0.205, -0.090), (0.300, -0.104), (0.385, -0.112), (0.404, -0.104), (0.386, -0.096), (0.300, -0.084), (0.205, -0.066)], c=cloth, n=28)
    br.paint(light, where=lambda c, n: math.hypot(c.x, c.y) > 0.386)

    def wave(q):
        a, rr = math.atan2(q.y, q.x), math.hypot(q.x, q.y)
        k = max(0.0, (rr - 0.205) / 0.2)
        return Vector((q.x, q.y, q.z + k * (0.026 * math.sin(3 * a + 1.0) + 0.012 * math.sin(5 * a) + 0.018 * math.cos(a) + 0.012)))

    br.displace(wave)
    vary(br, 0.04, 2)
    path = [Vector(p) for p in ((0, 0, -0.10), (0, 0, -0.02), (0.004, 0, 0.07), (0.006, 0, 0.155), (0.000, 0.010, 0.235), (-0.012, 0.036, 0.310), (-0.030, 0.082, 0.372),
                                (-0.050, 0.142, 0.408), (-0.068, 0.202, 0.408), (-0.080, 0.246, 0.376))]
    size = [0.232, 0.212, 0.186, 0.170, 0.138, 0.118, 0.090, 0.066, 0.040, 0.010]
    p = sweep(m, path, ngon(1.0, 14), (1, 0.2, 0), size=size, c=cloth)
    vary(p, 0.06, 4)
    for i, f in enumerate(p.faces[:-2]):
        if (i // 14) in (3, 5):
            f[m.lcol] = Vector(shade(f[m.lcol], 0.82))
    # belt and buckle
    r = lambda z: 0.232 + (0.186 - 0.232) * (z + 0.10) / 0.17
    band(m, r, -0.075, -0.012, 0.008, "mustard", 14, SATIN)
    x = r(-0.044) + 0.008
    m.box((0.014, 0.084, 0.074), (x, 0, -0.044), (0, -14, 0), "brass", METAL, bevel=0.006)
    m.box((0.012, 0.052, 0.042), (x + 0.005, 0, -0.044), (0, -14, 0), LEATHER_D)

    # stars and a moon that glow a little
    def pin(i, ang, outline, c, turn=0.0, lift=0.004):
        a, b = path[i], path[i + 1]
        ctr, mid = a.lerp(b, 0.5), (size[i] + size[i + 1]) / 2
        ax = (b - a).normalized()
        u = polar(1, ang)
        u = (u - ax * u.dot(ax)).normalized()
        n = (u + ax * ((size[i] - size[i + 1]) / (b - a).length)).normalized()
        m.slab(outline, 0.012, (0, 0, 0), (0, 0, turn), c, SATIN, 0.55).rotate(*aim_z(n, ax)).move(*(ctr + u * (mid * 0.985 + lift)))

    pin(3, -8, star2d(0.050, 0.023), "stardust", 8)
    pin(2, -62, star2d(0.036, 0.017), "stardust", -14)
    pin(4, -72, star2d(0.028, 0.013), "stardust", 20)
    pin(2, 48, star2d(0.032, 0.015), "stardust", 10)
    pin(2, 150, star2d(0.044, 0.020), "stardust", 0)
    pin(4, 175, star2d(0.032, 0.015), "stardust", 12)
    pin(3, -140, star2d(0.038, 0.018), "stardust", 0)
    pin(5, 5, star2d(0.026, 0.012), "stardust", 0)
    moon = [(0.040 * math.cos(math.radians(a)), 0.040 * math.sin(math.radians(a))) for a in range(60, 301, 24)]
    moon += [(0.017 + 0.032 * math.cos(math.radians(a)), 0.032 * math.sin(math.radians(a))) for a in range(282, 77, -26)]
    pin(3, 96, moon, "paper", 0)
    m.ball(0.022, path[-1], "stardust", SATIN, 0.55, 1)
    return m


@model
def hat_viking():
    m = Model("hat_viking", 28)
    prof = [(0.246, -0.124), (0.243, -0.070), (0.226, 0.005), (0.186, 0.066), (0.120, 0.106), (0.050, 0.124), (0.0, 0.128)]
    c = m.lathe(prof, c="steel", mat=METAL, n=16)
    vary(c, 0.06, 3)
    r = lerp_prof(prof)
    band(m, r, -0.122, -0.066, 0.010, "brass", 16, METAL)
    # crossing straps
    for turn in (0, 90, 180, 270):
        pts = [Vector((rr + 0.002, 0, z)) for rr, z in prof[1:]]
        p = sweep(m, pts, rect(0.050, 0.014), lambda q: (q.x * 0.9, 0, q.z + 0.13), c="brass", mat=METAL)
        p.rotate(rz=turn)
        for rr, z in ((0.236, -0.030), (0.208, 0.036), (0.155, 0.088)):
            rivet(m, polar(rr + 0.007, turn, z), polar(rr, turn, z + 0.13), 0.011, "steel_light", METAL)
    for i in range(8):
        rivet(m, polar(0.254, 22.5 + 45 * i, -0.094), polar(1, 22.5 + 45 * i), 0.012, "steel_light", METAL)
    m.lathe([(0.030, 0.118), (0.034, 0.130), (0.016, 0.144), (0.0, 0.176)], c="brass", mat=METAL, n=8)
    # horns
    for s in (1, -1):
        path = catmull([(0, s * 0.195, -0.010), (0.004, s * 0.268, 0.004), (0.010, s * 0.334, 0.050), (0.014, s * 0.362, 0.125), (0.008, s * 0.350, 0.200), (-0.004, s * 0.318, 0.262)], 3)
        k = len(path) - 1
        size = [0.056 * (1 - (i / k) ** 1.5) + 0.003 for i in range(k + 1)]
        h = sweep(m, path, ngon(1.0, 9), (1, 0, 0), size=size, c="#F4E3C0", mat=SATIN)
        for i, f in enumerate(h.faces[:-2]):
            t = (i // 9) / k
            q = max(0.0, (t - 0.45) / 0.55)
            f[m.lcol] = Vector(mix("#F4E3C0", "#8C5A35", q ** 1.2) if (i // 9) % 3 else mix("#E3CC9F", "#7C4E2E", q))
        d = (path[2] - path[1]).normalized()
        m.lathe([(0.050, -0.016), (0.066, -0.014), (0.066, 0.012), (0.050, 0.014)], path[2], aim_z(d), "brass", METAL, 0, 10)
    return m


@model
def hat_party():
    m = Model("hat_party", 29)
    zs = [-0.040, 0.010, 0.070, 0.135, 0.205, 0.280, 0.350, 0.395]
    r0 = 0.158
    prof = [(r0 * (0.395 - z) / 0.435, z) for z in zs]
    c = m.lathe(prof, c="sky", mat=SATIN, n=12)
    for f in c.faces:
        ce = f.calc_center_median()
        i = int((math.degrees(math.atan2(ce.y, ce.x)) % 360) // 30)
        j = next((k for k in range(7) if zs[k] <= ce.z <= zs[k + 1]), 0)
        f[m.lcol] = Vector(col(("sea", "coral", "paper", "mustard")[(i + j) % 4]))
    # paper frill at the bottom
    n = 24
    bv, bf = m._snap()
    rows = []
    for i in range(n):
        a = 360 * i / n
        out = 0.200 if i % 2 else 0.182
        rows.append([m.bm.verts.new(q) for q in (polar(0.146, a, -0.046), polar(out, a, -0.066 if i % 2 else -0.040), polar(out - 0.004, a, -0.056 if i % 2 else -0.030), polar(0.146, a, -0.024))])
    for i in range(n):
        a, b = rows[i], rows[(i + 1) % n]
        for j in range(3):
            m.bm.faces.new([a[j], b[j], b[j + 1], a[j + 1]])
    vary(m._add(bv, bf, "coral", MATTE, 0, False), 0.10, 3)
    # pompom
    rr = random.Random(4)
    for i in range(26):
        d = Vector((rr.gauss(0, 1), rr.gauss(0, 1), rr.gauss(0, 1))).normalized()
        s = d.orthogonal().normalized() * 0.020
        t = d.cross(s).normalized() * 0.020
        o = Vector((0, 0, 0.402))
        m.hull([o, o + d * 0.050 + s * 1.3, o + d * 0.050 - s * 0.65 + t * 1.17, o + d * 0.050 - s * 0.65 - t * 1.17, o + d * 0.076], ("mustard", "coral", "paper")[i % 3], MATTE)
    m.ball(0.052, (0, 0, 0.402), "mustard", MATTE, 0, 0)
    # elastic down to the ear caps
    for s in (1, -1):
        pts = []
        for a in range(28, 77, 8):
            q = Vector((0.02, s * math.sin(math.radians(a)), math.cos(math.radians(a)))).normalized() * (HEAD_R + 0.004)
            pts.append(q + Vector((0, 0, -HEAD_R)))
        sweep(m, pts, ngon(0.0045, 4), lambda q: (q.x, q.y, q.z + HEAD_R), c="paper")
    return m


@model
def hat_straw():
    m = Model("hat_straw", 30)
    a_, b_, c_ = "#E9C46A", "#D3A648", "#F4DB95"
    crown = [(0.232, -0.108), (0.226, -0.060), (0.220, -0.015), (0.214, 0.030), (0.202, 0.072), (0.176, 0.104), (0.134, 0.122), (0.080, 0.130), (0.0, 0.134)]
    r = lerp_prof(crown)
    c = m.lathe(crown, c=a_, n=18)

    def weave(ce, n):
        i = int((math.degrees(math.atan2(ce.y, ce.x)) % 360) // 20)
        j = int((ce.z + 0.2) * 24) if ce.z < 0.1 else int(math.hypot(ce.x, ce.y) * 22)
        return (a_, b_, c_)[(i + 2 * j) % 3] if (i + j) % 2 else a_

    c.paint(weave)
    rad = [0.222, 0.265, 0.305, 0.345, 0.382, 0.412]
    lo = [(q, -0.116 - 0.018 * ((q - 0.222) / 0.19) ** 2) for q in rad]
    up = [(q, z + 0.016) for q, z in reversed(lo)]
    br = m.lathe(lo + [(0.424, -0.128)] + up, c=a_, n=30)

    def wave(q):
        an, rr = math.atan2(q.y, q.x), math.hypot(q.x, q.y)
        k = max(0.0, (rr - 0.222) / 0.2)
        return Vector((q.x, q.y, q.z + k * (0.030 * math.cos(an) + 0.016 * math.sin(4 * an + 0.5) + 0.018)))

    def weave2(ce, n):
        i = int((math.degrees(math.atan2(ce.y, ce.x)) % 360) // 12)
        j = next((k for k in range(5) if rad[k] <= math.hypot(ce.x, ce.y) < rad[k + 1]), 5)
        return (b_ if j % 2 else a_) if (i + j) % 2 else (a_ if j % 2 else c_)

    br.paint(weave2)
    br.displace(wave)
    # loose straws at the edge
    rr = random.Random(9)
    for i in range(16):
        an = 360 * i / 16 + rr.uniform(-9, 9)
        p0 = wave(polar(0.400, an, -0.126))
        p1 = wave(polar(rr.uniform(0.445, 0.475), an + rr.uniform(-5, 5), -0.128)) + Vector((0, 0, rr.uniform(-0.012, 0.018)))
        m.hull([p0 + polar(0.008, an + 90), p0 - polar(0.008, an + 90), p0 + Vector((0, 0, 0.012)), p1], (a_, b_, c_)[i % 3], MATTE)
    band(m, r, -0.094, -0.040, 0.008, "coral", 18, SATIN)
    # ribbon tails and a daisy
    for tilt, ln in ((-18, 0.125), (16, 0.105)):
        o = polar(r(-0.06) + 0.012, 148, -0.068)
        s = polar(1, 58)
        d = (polar(0.95, 148) + s * math.sin(math.radians(tilt)) * 0.9 + Vector((0, 0, -0.10))).normalized()
        sweep(m, [o, o + d * ln * 0.5 + Vector((0, 0, 0.006)), o + d * ln], rect(0.036, 0.006), c="coral", mat=SATIN)
    o, d, s = polar(r(-0.06) + 0.012, -46, -0.058), polar(1, -46), polar(1, 44)
    for i in range(9):
        a = TAU * i / 9
        q = s * math.cos(a) + Vector((0, 0, 1)) * math.sin(a)
        t = -s * math.sin(a) + Vector((0, 0, 1)) * math.cos(a)
        m.hull([o, o + q * 0.034 + t * 0.013 + d * 0.004, o + q * 0.034 - t * 0.013 + d * 0.004, o + q * 0.056 + d * 0.002, o + q * 0.034 + d * 0.012], "white", MATTE)
    m.ball(0.018, o + d * 0.008, "mustard", MATTE, 0, 1)
    for s2 in (1, -1):
        m.hull([o - d * 0.004, o + s * s2 * 0.05 + Vector((0, 0, -0.030)), o + s * s2 * 0.036 + Vector((0, 0, -0.050)), o + s * s2 * 0.075 + Vector((0, 0, -0.052)) + d * 0.004], "leaf", MATTE)
    return m


@model
def hat_teacosy():
    m = Model("hat_teacosy", 31)
    pot, trim = "#8CCBD6", "#FFF6E2"
    m.lathe([(0.0, -0.030), (0.150, -0.030), (0.156, -0.018), (0.140, -0.004), (0.0, 0.0)], c=trim, mat=GLOSS, n=20)
    m.lathe([(0.120, -0.010), (0.186, 0.030), (0.206, 0.085), (0.196, 0.140), (0.150, 0.190), (0.0, 0.205)], c=pot, mat=GLOSS, n=20)
    # knitted cosy: ribbed and striped
    prof = [(0.176, 0.006), (0.206, 0.018), (0.216, 0.044), (0.222, 0.072), (0.221, 0.100), (0.213, 0.128), (0.196, 0.156), (0.168, 0.182), (0.130, 0.202), (0.088, 0.214), (0.060, 0.220)]
    cosy = m.lathe(prof, c="coral", n=40)
    zs = [p[1] for p in prof]

    def stripe(ce, nn):
        j = next((k for k in range(10) if zs[k] <= ce.z <= zs[k + 1]), 0)
        return ("coral", "coral", "paper", "coral", "mustard", "mustard", "coral", "paper", "coral", "coral")[j]

    cosy.paint(stripe)
    cosy.displace(lambda q: Vector((q.x * (1 + 0.022 * math.cos(20 * math.atan2(q.y, q.x))), q.y * (1 + 0.022 * math.cos(20 * math.atan2(q.y, q.x))), q.z)))
    vary(cosy, 0.05, 6)
    m.torus(0.194, 0.018, (0, 0, 0.012), c="paper", n=24, m=6)
    # spout to the front, handle at the back
    sp = [Vector(p) for p in ((0.150, 0, 0.060), (0.235, 0, 0.070), (0.285, 0, 0.115), (0.305, 0, 0.165), (0.345, 0, 0.196))]
    sweep(m, catmull(sp, 2), ngon(1.0, 10), (0, 1, 0), size=[0.056, 0.053, 0.050, 0.044, 0.037, 0.032, 0.028, 0.026, 0.029], c=pot, mat=GLOSS)
    m.torus(0.052, 0.012, (0.216, 0, 0.068), (0, 84, 0), "paper", MATTE, 0, 12, 5)
    t = (sp[-1] - sp[-2]).normalized()
    m.lathe([(0.018, 0.0), (0.0315, 0.0), (0.0315, 0.010), (0.022, 0.010), (0.020, 0.004), (0, 0.004)], sp[-1] - t * 0.003, aim_z(t), trim, GLOSS, 0, 10)
    m.cyl(0.021, 0.021, 0.004, sp[-1] + t * 0.004, aim_z(t), "#5A3B28", GLOSS, 0, 10)
    hd = catmull([(-0.186, 0, 0.140), (-0.262, 0, 0.162), (-0.312, 0, 0.128), (-0.304, 0, 0.070), (-0.252, 0, 0.034), (-0.186, 0, 0.042)], 3)
    sweep(m, hd, rect(0.036, 0.026, 0.008), (0, 1, 0), c=pot, mat=GLOSS)
    # lid and pompom
    m.lathe([(0.0, 0.206), (0.078, 0.212), (0.084, 0.222), (0.060, 0.240), (0.022, 0.250), (0.0, 0.252)], c=pot, mat=GLOSS, n=14)
    rr = random.Random(2)
    pom = m.ball(0.052, (0, 0, 0.285), "paper", MATTE, 0, 1)
    pom.displace(lambda q: Vector((0, 0, 0.285)) + (q - Vector((0, 0, 0.285))) * rr.uniform(0.84, 1.18))
    vary(pom, 0.06, 3)
    m.all().move(0, 0, -0.012).rotate(rx=-4)
    return m


@model
def hat_ducky():
    m = Model("hat_ducky", 32)
    y0, y1, beak = "#FFD045", "#F2B22E", "#F0783A"
    # body: a boat shaped lathe with the tail pulled up
    b = m.lathe([(0.0, -0.034), (0.110, -0.030), (0.170, 0.005), (0.188, 0.055), (0.172, 0.105), (0.120, 0.142), (0.0, 0.156)], c=y0, mat=GLOSS, n=18)

    def boat(q):
        x = q.x
        lift = max(0.0, -x - 0.06) ** 1.4 * 1.25
        narrow = 1.0 - 0.38 * max(0.0, -x) / 0.19 - 0.10 * max(0.0, x) / 0.19
        return Vector((x * (1.12 if x > 0 else 1.30), q.y * narrow, q.z + lift * (0.6 + 2.2 * max(0.0, q.z))))

    b.displace(boat)
    b.paint(y1, where=lambda c, n: n.z < -0.25)
    # head
    h = Vector((0.082, 0, 0.232))
    m.ball(0.112, h, y0, GLOSS, 0, 2, (1.0, 0.96, 0.98))
    # beak, open in a grin
    m.hull([h + Vector(p) for p in ((0.090, 0.052, -0.008), (0.090, -0.052, -0.008), (0.100, 0.034, 0.024), (0.100, -0.034, 0.024), (0.176, 0.040, 0.010), (0.176, -0.040, 0.010),
                                    (0.170, 0.030, -0.006), (0.170, -0.030, -0.006), (0.150, 0.0, 0.026))], beak, GLOSS, bevel=0.004)
    m.hull([h + Vector(p) for p in ((0.088, 0.042, -0.014), (0.088, -0.042, -0.014), (0.088, 0.034, -0.038), (0.088, -0.034, -0.038), (0.146, 0.026, -0.026), (0.146, -0.026, -0.026),
                                    (0.140, 0.018, -0.036), (0.140, -0.018, -0.036))], shade(beak, 0.84), GLOSS, bevel=0.003)
    for s in (1, -1):
        d = Vector((0.80, s * 0.56, 0.24)).normalized()
        m.cyl(0.024, 0.020, 0.012, h + d * 0.108, aim_z(d), "white", GLOSS, 0, 10)
        m.cyl(0.015, 0.013, 0.012, h + d * 0.114 + Vector((0.002, 0, 0)), aim_z(d), "ink", GLOSS, 0, 8)
        m.cyl(0.0048, 0.0048, 0.010, h + d * 0.119 + Vector((0.0, 0, 0.006)), aim_z(d), "white", GLOSS, 0.2, 5)
        # wing
        w = m.ball(0.090, (0, 0, 0), y1, GLOSS, 0, 1, (1.12, 0.32, 0.62))
        w.displace(lambda q: Vector((q.x, q.y, q.z + max(0.0, -q.x) ** 1.3 * 0.9)))
        w.rotate(rx=-s * 12, rz=s * 14).move(-0.030, s * 0.158, 0.070)
    # quiff
    for a, l in ((20, 0.055), (-14, 0.045), (48, 0.040)):
        d = Vector((-math.sin(math.radians(a)), 0, math.cos(math.radians(a))))
        o = h + Vector((-0.010, 0, 0.100))
        m.hull([o + Vector((0.012, 0.010, 0)), o + Vector((0.012, -0.010, 0)), o + Vector((-0.014, 0, 0)), o + d * l], y0, GLOSS)
    return m


@model
def hat_saturn():
    m = Model("hat_saturn", 33)
    m.lathe([(0.0, -0.034), (0.092, -0.034), (0.096, -0.016), (0.070, 0.000), (0.026, 0.012), (0.0, 0.014)], c="brass", mat=METAL, n=14)
    m.torus(0.090, 0.012, (0, 0, -0.020), c="coral", mat=SATIN, n=14, m=5)
    spring = [polar(0.024, 360 * i / 8, 0.006 + 0.0062 * i) for i in range(17)]
    sweep(m, spring, ngon(0.0062, 5), c="steel_light", mat=METAL)
    o = Vector((0, 0, 0.245))
    bands = ["#D8A860", "#E9C98C", "#F6E3B4", "#E4B86E", "#F9ECC8", "#EBCB8E", "#D99E55", "#F3DCA6", "#E6BE7A", "#CF9A54"]
    p = m.globe(0.145, (0, 0, 0), "mustard", SATIN, 0.22, 20, 10, smooth=True)
    p.paint(lambda c, n: bands[min(9, int((c.z + 0.145) / 0.029))])
    # ring: three colours with a gap, thick enough to have an edge
    parts = [p]
    for r0, r1, c in ((0.182, 0.214, "#C98F55"), (0.214, 0.252, "#F4DDAA"), (0.262, 0.292, "#E08A63")):
        parts.append(m.lathe([(r0, -0.004), (r1, -0.004), (r1, 0.004), (r0, 0.004), (r0, -0.004)], c=c, mat=SATIN, glow=0.22, n=36))
    for q in parts:
        q.rotate(rx=24, ry=-14).move(*o)
    m.lathe([(0.0, 0.096), (0.030, 0.100), (0.036, 0.112), (0.0, 0.120)], c="brass", mat=METAL, n=8)
    # a tiny moon on a wire
    d = Vector((-0.55, 0.62, 0.62)).normalized()
    sweep(m, [o + d * 0.13, o + d * 0.19 + Vector((0, 0, 0.012)), o + d * 0.235], ngon(0.0045, 4), c="steel_light", mat=METAL)
    m.rock(0.032, o + d * 0.250, "rock_light", 1, 0.15, seed=4)
    return m


HATS = [n for n in MODELS if n.startswith("hat_")]


# ---------------------------------------------------------------- sheets
def add(a, b):
    return tuple(Vector(a) + Vector(b))


def person(hat="hat_bucket", eyes="char_eyes", rod_y=-1):
    flip = lambda p: (p[0], -p[1], p[2])
    o = (0, 0, HIP)
    head = add(o, NECK)
    parts = [("char_body", o), ("char_head", head), (eyes, add(head, EYES)),
             ("char_leg", add(o, HIP_JOINT)), ("char_leg", add(o, flip(HIP_JOINT))),
             ("char_arm", add(o, SHOULDER)), ("char_arm", add(o, flip(SHOULDER)))]
    if hat:
        parts.append((hat, add(head, HAT)))
    if rod_y:
        s = SHOULDER if rod_y > 0 else flip(SHOULDER)
        hand = add(add(o, s), HAND)
        parts += [("rod", hand), ("rod_reel", add(hand, ROD_REEL)), ("hook", add(hand, ROD_TIP))]
    return parts


FRONT, BACK, SIDE = (1.0, -0.62, 0.55), (-1.0, -0.75, 0.45), (0.05, -1.0, 0.12)
PARTS = ["char_body", "char_head", "char_arm", "char_leg", "char_eyes", "char_eyes_happy", "char_eyes_x", "rod", "rod_reel", "hook", "boomerang"]


def bust(hat, eyes="char_eyes"):
    return [("char_head", (0, 0, 0)), (eyes, EYES), (hat, HAT)]


SHEETS = {
    "parts": lambda: sheet("home_char_parts.png", PARTS, 5, 420, FRONT),
    "parts_back": lambda: sheet("home_char_parts_back.png", PARTS, 5, 420, BACK),
    "person": lambda: sheet("home_char_front.png", [("front, with rod", person()), ("face", person(rod_y=0))], 2, 900, FRONT),
    "person_back": lambda: sheet("home_char_back.png", [("back", person(rod_y=0)), ("no hat", person(None, "char_eyes_happy", 0))], 2, 900, BACK),
    "hats": lambda: sheet("home_hats.png", HATS, 5, 400, FRONT),
    "hats_back": lambda: sheet("home_hats_back.png", HATS, 5, 400, BACK),
    "hats_worn": lambda: sheet("home_hats_worn.png", [(h, bust(h, ("char_eyes", "char_eyes_happy", "char_eyes_x")[i % 3])) for i, h in enumerate(HATS)], 5, 400, FRONT),
    "hats_worn_back": lambda: sheet("home_hats_worn_back.png", [(h, bust(h)) for h in HATS], 5, 400, BACK),
}
THUMBS = {h[4:]: (lambda h=h: thumb(h, [(h, (0, 0, 0))])) for h in HATS}

if __name__ == "__main__":
    run(MODELS, SHEETS, THUMBS, write_rig)
