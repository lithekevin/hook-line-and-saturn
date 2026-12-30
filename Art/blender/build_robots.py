"""The two helpers: the magpie drone (body and one wing) and the deckhand.

blender --background --factory-startup --python build_robots.py -- [model names] [sheets | sheet:<name>]
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from homeprops import *

MODELS = {}
BUDGET = 2500
WING = (0.018, 0.088, 0.042)      # left shoulder joint of the drone, from its body centre
ROD_TIP = (0.690, 0.150, 0.655)   # where the deckhand's line starts, from the ground point under it


def model(fn):
    def build():
        m = fn()
        n = len(m.bake())
        if n >= BUDGET:
            print("AUDIT %s: %d triangles, budget is under %d" % (fn.__name__, n, BUDGET))
        return m
    MODELS[fn.__name__] = build
    return build


def write_rig():
    rig({"drone": {"wing_mount": list(WING)}, "deckhand": {"rod_tip": list(ROD_TIP)}})


SHEEN = (0.27, 0.50)
BLACK, BLUE, TEAL = "#20274A", "#2E62A8", "#2C8C84"


def plate(m, pts, z, t, c, mat=SHEEN):
    """Thin flat plate over points (x, y), centred on height z (a number, or a function of x and y)."""
    h = z if callable(z) else (lambda x, y: z)
    return m.hull([(x, y, h(x, y) + s * t / 2) for x, y in pts for s in (1, -1)], c, mat)


# ---------------------------------------------------------------- magpie drone
@model
def drone():
    m = Model("drone", 1)
    m.ao, m.ao_dist = 0.5, 0.25
    # egg-shaped body, cream below, blue sheen on the back
    b = m.lathe([(0, -0.152), (0.048, -0.138), (0.086, -0.080), (0.102, -0.005), (0.093, 0.065), (0.066, 0.112), (0, 0.130)], (0, 0, 0), (0, 90, 0), BLACK, SHEEN, 0, 16)
    vary(b, 0.08, 3)
    b.paint(lambda c, n: shade(mix(col(BLACK), col(BLUE), 0.62), 1.0 + 0.18 * n.y), where=lambda c, n: n.z > 0.55 and -0.12 < c.x < 0.06)
    b.paint("paper", mat=SATIN, where=lambda c, n: n.z < -0.12 and c.x > -0.115)
    # head
    h = Vector((0.118, 0, 0.064))
    q = m.globe(0.078, h, BLACK, SHEEN, 0, 14, 9, smooth=False)
    vary(q, 0.07, 5)
    # one big eye
    d = Vector((1, 0, 0.06)).normalized()
    e = h + d * 0.062 + Vector((0, 0, 0.010))
    m.lathe([(0.044, -0.026), (0.060, -0.016), (0.062, 0.008), (0.052, 0.017), (0.046, 0.006)], e, aim_z(d), "brass", METAL, 0, 14)
    m.lathe([(0.047, 0.003), (0.040, 0.018), (0.024, 0.028), (0, 0.032)], e, aim_z(d), "#7FDcFF", GLASS, 0.85, 14, smooth=True)
    p = e + d * 0.029 + Vector((0, 0, 0.002))
    m.lathe([(0.021, -0.004), (0.015, 0.005), (0, 0.007)], p, aim_z(d), "ink", GLASS, 0, 10)
    m.cyl(0.0065, 0.0065, 0.004, p + d * 0.007 + Vector((0, 0.008, 0.009)), aim_z(d), "white", GLASS, 1.0, 6)
    # beak, crest
    m.hull([(0.150, s * 0.024, 0.026) for s in (1, -1)] + [(0.150, s * 0.021, 0.000) for s in (1, -1)] + [(0.200, s * 0.012, 0.012) for s in (1, -1)] + [(0.236, 0, 0.000)], "mustard", SATIN)
    m.hull([(0.150, s * 0.017, -0.001) for s in (1, -1)] + [(0.150, s * 0.013, -0.016) for s in (1, -1)] + [(0.212, 0, -0.009)], "#C48A1C", SATIN)
    for x, z, L, c in ((0.105, 0.134, 0.075, BLACK), (0.085, 0.128, 0.060, BLUE)):
        m.hull([(x + 0.020, s * 0.007, z) for s in (1, -1)] + [(x - 0.022, s * 0.007, z - 0.006) for s in (1, -1)] + [(x - 0.030, 0, z + L * 0.42), (x - L, 0, z + L * 0.52)], c, SHEEN)
    # team scarf: collar and two tails that fly over the back
    ax = Vector((0.88, 0, 0.47)).normalized()
    m.torus(0.077, 0.0185, (0.070, 0, 0.038), aim_z(ax), TEAM, MATTE, 0, 14, 6)
    m.ball(0.022, (0.034, 0.012, 0.112), TEAM, MATTE, 0, 0, (1, 1, 0.8))
    for y, dy, L, w, k in ((0.020, 0.050, 0.160, 0.044, 0.0), (0.002, -0.046, 0.125, 0.038, 0.9)):
        path = [Vector((0.030 - L * t, y + dy * t + 0.006 * math.sin(4.2 * t + k), 0.112 - 0.022 * t + 0.014 * math.sin(5.0 * t + k * 1.6) * min(1.0, 3 * t))) for t in (0, 0.25, 0.5, 0.75, 1)]
        sweep(m, path, rect(w, 0.009), UP, size=[0.45, 0.8, 0.95, 1.0, 1.0], c=TEAM)
    # stubby tail: three plates, slightly raised
    for az, L, c, z in ((180, 0.120, BLUE, 0.036), (159, 0.106, BLACK, 0.027), (201, 0.106, BLACK, 0.027)):
        r, s = polar(1, az), polar(1, az + 90)
        o = Vector((-0.120, 0, z))
        up = Vector((0, 0, 0.04))
        pts = [o + s * 0.018, o - s * 0.018, o + (r + up) * L * 0.74 + s * 0.034, o + (r + up) * L * 0.74 - s * 0.034, o + (r + up) * L]
        m.hull([v + Vector((0, 0, t)) for v in pts for t in (0.005, -0.005)], c, SHEEN)
    m.lathe([(0.014, -0.012), (0.026, 0.004), (0.030, 0.030), (0.022, 0.030), (0.018, 0.014), (0, 0.014)], (-0.128, 0, -0.022), (0, -98, 0), "brass", METAL, 0, 10).paint("glow_blue", 0.9, GLOSS, where=lambda c, n: math.hypot(c.y, c.z + 0.024) < 0.014 and n.x < -0.8)
    # shoulder sockets, rivets
    for s in (1, -1):
        m.lathe([(0.032, -0.022), (0.032, 0.000), (0.024, 0.006), (0, 0.006)], (WING[0], s * (WING[1] - 0.008), WING[2]), aim_z((0, s, 0.30)), "brass", METAL, 0, 10)
        for x, y, z in ((-0.045, 0.0905, 0.016), (-0.090, 0.077, 0.012), (0.062, 0.093, -0.008)):
            rivet(m, (x, s * y, z), (x * 0.8, s, 0.1), 0.007, "brass", n=5)
    # tiny claw on a piston
    pipe(m, (0.0, 0, -0.085), (0.0, 0, -0.130), 0.010, None, "steel_light", METAL, 0, 6)
    m.lathe([(0, -0.148), (0.017, -0.146), (0.021, -0.132), (0.014, -0.122), (0, -0.122)], c="brass", mat=METAL, n=8)
    for i in range(3):
        v = polar(1, 120 * i)
        sweep(m, [v * 0.012 + Vector((0, 0, -0.138)), v * 0.042 + Vector((0, 0, -0.146)), v * 0.050 + Vector((0, 0, -0.170)), v * 0.026 + Vector((0, 0, -0.194))],
              rect(0.011, 0.013), v.cross(Vector(UP)), size=[1, 1.1, 0.95, 0.35], c="steel_dark" if i else "steel", mat=METAL)
    return m


@model
def drone_wing():
    """Left wing: shoulder on the origin, spar along +Y, feathers towards -X."""
    m = Model("drone_wing", 2)
    m.ao, m.ao_dist = 0.4, 0.2
    m.ball(0.021, (0, 0, 0), "brass", METAL, 0, 1)
    spar = [Vector(p) for p in ((0.0, 0.008, 0.0), (0.026, 0.085, 0.012), (0.026, 0.170, 0.014), (0.004, 0.260, 0.008), (-0.030, 0.325, 0.0))]
    sweep(m, spar, rect(0.026, 0.018, 0.004), UP, size=[0.85, 1.05, 1.0, 0.8, 0.45], c=BLACK, mat=SHEEN)
    m.lathe([(0.013, -0.010), (0.019, -0.006), (0.019, 0.008), (0.012, 0.012), (0, 0.012)], (0.026, 0.130, 0.018), (0, 0, 0), "brass", METAL, 0, 8)
    # feathers from the body outwards: cream ones first, like a magpie
    f = [(0.030, 184, 0.105, 0.052, "paper", BLACK), (0.078, 178, 0.128, 0.054, "paper", BLACK), (0.128, 170, 0.140, 0.052, "paper", BLACK), (0.178, 158, 0.142, 0.050, BLUE, BLACK),
         (0.226, 143, 0.138, 0.046, BLUE, BLACK), (0.268, 124, 0.120, 0.040, TEAL, BLACK)]
    for i, (y, az, L, w, c, c2) in enumerate(f):
        k = next(j for j in range(4) if spar[j].y <= y <= spar[j + 1].y)
        o = spar[k].lerp(spar[k + 1], (y - spar[k].y) / (spar[k + 1].y - spar[k].y))
        d, s = polar(1, az), polar(1, az + 90)
        o = Vector((o.x + 0.006 - 0.42 * w * abs(s.x), o.y, 0))
        z = lambda x, yy, i=i: 0.003 - 0.0020 * i - 0.05 * max(0.0, -x)
        a = [o - s * w * 0.42, o + s * w * 0.42, o + d * L * 0.62 + s * w * 0.50, o + d * L * 0.62 - s * w * 0.50]
        b = [o + d * L * 0.62 + s * w * 0.50, o + d * L * 0.62 - s * w * 0.50, o + d * L * 0.88 + s * w * 0.36, o + d * L * 0.88 - s * w * 0.36, o + d * L]
        plate(m, [(p.x, p.y) for p in a], z, 0.007, c, SATIN if c == "paper" else SHEEN)
        plate(m, [(p.x, p.y) for p in b], z, 0.007, c2)
    # short coverts over the roots
    for y, az, L, w, c in ((0.052, 182, 0.058, 0.060, BLUE), (0.104, 176, 0.062, 0.060, BLACK), (0.155, 166, 0.062, 0.058, BLUE), (0.204, 152, 0.056, 0.052, BLACK)):
        d, s = polar(1, az), polar(1, az + 90)
        o = Vector((0.026 - 0.45 * w * abs(s.x), y, 0))
        plate(m, [(p.x, p.y) for p in (o - s * w * 0.45, o + s * w * 0.45, o + d * L * 0.7 + s * w * 0.48, o + d * L * 0.7 - s * w * 0.48, o + d * L)], lambda x, yy: 0.0125 - 0.05 * max(0.0, -x), 0.006, c)
    return m


# ---------------------------------------------------------------- deckhand
@model
def deckhand():
    m = Model("deckhand", 3)
    m.ground = 0
    m.ao, m.ao_dist = 0.55, 0.22
    brass, soft_brass = "brass", (0.40, 0.25)
    # boots and short legs
    for s in (1, -1):
        y = s * 0.078
        m.lathe([(0.046, 0.050), (0.043, 0.170)], (0, y, 0), c=NAVY_L, mat=SATIN, n=8)
        m.lathe([(0.040, 0.106), (0.055, 0.121), (0.040, 0.136)], (0, y, 0), c=brass, mat=METAL, n=8)
        foot = [(-0.056, 0.036), (-0.056, -0.036), (0.052, -0.050), (0.099, -0.020), (0.099, 0.020), (0.052, 0.050)]
        m.hull([(x, y + v, z) for x, v in foot for z in (0.0, 0.022)], "paper", MATTE)
        m.hull([(x * 0.94, y + v * 0.92, 0.020) for x, v in foot] + [(x * 0.80, y + v * 0.86, 0.052) for x, v in foot] + [(x * 0.45 - 0.004, y + v * 0.74, 0.072) for x, v in foot], NAVY, SATIN)
    # round belly
    belly = [(0, 0.128), (0.085, 0.134), (0.150, 0.178), (0.176, 0.250), (0.166, 0.330), (0.120, 0.396), (0.070, 0.420)]

    def on(z, y, lift):
        """Point on the front of the belly."""
        r = next(a + (b - a) * (z - z0) / (z1 - z0) for (a, z0), (b, z1) in zip(belly, belly[1:]) if z0 <= z <= z1) + lift
        return Vector((math.sqrt(r * r - y * y), y, z))
    b = m.lathe(belly, c="sea", mat=SATIN, n=14)
    vary(b, 0.04, 2)
    b.paint(brass, mat=soft_brass, where=lambda c, n: c.z > 0.335)
    m.lathe([(0.166, 0.232), (0.183, 0.236), (0.183, 0.262), (0.166, 0.266)], c=brass, mat=METAL, n=14)
    for i in (1, 5, 8, 12):  # in the middle of a flat side
        a = 360 / 14 * (i + 0.5)
        rivet(m, polar(0.183 * math.cos(math.pi / 14), a, 0.249), polar(1, a), 0.0095, "steel_dark", n=5)
    # battery dial on the belly: nearly empty
    d = Vector((1, 0, 0.10)).normalized()
    o = Vector((0.181, 0, 0.270))
    m.lathe([(0.052, -0.030), (0.056, 0.004), (0.049, 0.014), (0.043, 0.006), (0, 0.006)], o, aim_z(d), brass, METAL, 0, 11).paint("paper", 0.35, GLOSS, where=lambda c, n: n.dot(d) > 0.95 and (c - o).length < 0.034)
    up = (Vector(UP) - d * d.z).normalized()
    side = up.cross(d)
    f = o + d * 0.008
    for a in (-70, 0, 70):
        v = up * math.cos(math.radians(a)) + side * math.sin(math.radians(a))
        beam(m, f + v * 0.026, f + v * 0.036, 0.006, 0.003, "ink", SATIN, up=d)
    v = up * math.cos(math.radians(-58)) + side * math.sin(math.radians(-58))
    beam(m, f - v * 0.008 + d * 0.002, f + v * 0.031 + d * 0.002, 0.007, 0.004, "coral", SATIN, up=d)
    # neckerchief with two tails lying on the belly
    n = m.lathe([(0.096, 0.398), (0.130, 0.418), (0.094, 0.447)], c="coral", mat=MATTE, n=12)
    vary(n, 0.08, 7)
    m.ball(0.025, (0.128, 0.003, 0.412), "coral", MATTE, 0, 0, (0.8, 1, 0.9))
    for s, L, c in ((1, 0.056, "coral"), (-1, 0.044, "#D9503F")):
        m.hull([on(z, s * y, k) for z, y in ((0.408, 0.004), (0.408, 0.022), (0.402 - L, 0.066), (0.394 - L, 0.044), (0.402 - L, 0.026)) for k in (-0.004, 0.010)], c, MATTE)
    # head: a brass drum with a friendly, rather sleepy face
    hd = m.lathe([(0.092, 0.434), (0.122, 0.458), (0.127, 0.510), (0.121, 0.562), (0.098, 0.594), (0, 0.600)], c=brass, mat=soft_brass, n=14)
    vary(hd, 0.03, 6)
    m.lathe([(0.098, 0.440), (0.134, 0.455), (0.121, 0.477)], c="sea", mat=SATIN, n=14)
    for s in (1, -1):
        d = polar(1, s * 21)
        e = Vector((0, 0, 0.528)) + d * 0.119
        m.lathe([(0.041, -0.012), (0.045, 0.004), (0.034, 0.0095)], e, aim_z(d), "steel_dark", METAL, 0, 12)
        m.lathe([(0.0350, 0.0085), (0, 0.0125)], e, aim_z(d), "glow_warm", GLOSS, 0.80, 12)
        lk = e + d * 0.0110 + polar(-0.004 * s, s * 21 + 90) - Vector((0, 0, 0.010))
        m.lathe([(0.0140, -0.003), (0.010, 0.004), (0, 0.0045)], lk, aim_z(d), "ink", GLOSS, 0, 8)
        # heavy eyelid, lower on the outside
        lid = m.slab([(0.0375 * math.cos(math.radians(a)), 0.0375 * math.sin(math.radians(a))) for a in range(0, 181, 30)], 0.016, (0, 0, 0), (90, 0, 90), "sea", SATIN)
        lid.move(0, 0, 0.001).rotate(rx=-13 * s).rotate(rz=s * 21).move(*(e + d * 0.010))
        # bag under the eye
        bag = [e + d * 0.004 + polar(0.032 * math.cos(math.radians(a)), s * 21 + 90) + Vector((0, 0, -0.050 + 0.011 * (1 - math.sin(math.radians(-a))))) for a in (-150, -90, -30)]
        m.tube(bag, 0.0036, "#A9762A", MATTE, 0, 4)
        m.cyl(0.0140, 0.0140, 0.006, Vector((0, 0, 0.484)) + polar(0.125, s * 41), (0, 90, s * 41), "coral", MATTE, 0, 7)
        # ears: little cans
        m.lathe([(0.034, -0.016), (0.034, 0.012), (0, 0.021)], (0, s * 0.122, 0.518), aim_z((0, s, 0)), "sea", SATIN, 0, 9)
    smile = [polar(0.1275, a, 0.486 - 0.012 * math.cos(math.radians(a * 5.0))) for a in (-16, -8, 0, 8, 16)]
    m.tube(smile, 0.0050, "ink", MATTE, 0, 4)
    # sailor's cap, a little askew: band, soft crown, bobble, two ribbons behind
    cap = [m.lathe([(0.088, 0.592), (0.120, 0.580), (0.125, 0.614)], c=NAVY, mat=SATIN, n=14),
           m.lathe([(0.108, 0.606), (0.151, 0.620), (0.162, 0.645), (0.142, 0.669), (0, 0.681)], c="paper", mat=MATTE, n=14)]
    vary(cap[1], 0.03, 4)
    cap.append(m.globe(0.030, (0, 0, 0.698), "coral", MATTE, 0, 7, 4, smooth=False))
    for y in (0.018, -0.018):
        cap.append(m.hull([(-0.119, y + w, z) for w in (0.010, -0.010) for z in (0.606, 0.594)] + [(-0.123, y + w, z) for w in (0.010, -0.010) for z in (0.606, 0.594)]
                          + [(-0.150 - abs(y), y * 2.2 + w, 0.520 + 0.4 * abs(y)) for w in (0.013, -0.013)] + [(-0.154 - abs(y), y * 2.2 + w, 0.520 + 0.4 * abs(y)) for w in (0.013, -0.013)], NAVY, SATIN))
    for p in cap:
        p.rotate(rx=6, ry=-7, about=(0, 0, 0.590)).move(0, 0, -0.008)
    # wind-up key in the back
    pipe(m, (-0.155, 0, 0.300), (-0.225, 0, 0.300), 0.012, None, "steel_dark", METAL, 0, 4)
    for s in (1, -1):
        m.torus(0.031, 0.0100, (-0.226, 0, 0.300 + s * 0.037), (0, 90, 0), brass, METAL, 0, 8, 3)
    # arms of hose: the left one holds the rod, the right one a mug
    hand_l, hand_r = Vector((0.215, 0.150, 0.300)), Vector((0.150, -0.185, 0.262))
    for s, pts in ((1, [(-0.004, 0.150, 0.352), (0.030, 0.205, 0.318), (0.105, 0.205, 0.268), hand_l - Vector((0.030, -0.006, 0.012))]),
                   (-1, [(-0.004, -0.150, 0.352), (-0.002, -0.215, 0.300), (0.050, -0.225, 0.238), hand_r - Vector((0.036, 0.008, 0.006))])):
        path = catmull(pts, 2)
        m.tube(path, [0.0250 - 0.0009 * i for i in range(len(path))], NAVY_L, SATIN, 0, 6)
        m.lathe([(0.045, -0.020), (0.043, 0.008), (0, 0.027)], (0, s * 0.143, 0.356), aim_z((0.1, s, 0.25)), brass, METAL, 0, 9)
        c = path[-1]
        d = (path[-1] - path[-2]).normalized()
        m.lathe([(0.021, -0.016), (0.032, -0.008), (0.032, 0.010), (0, 0.014)], c, aim_z(d), brass, METAL, 0, 7)
    # small rod
    tip = Vector(ROD_TIP)
    d = (tip - hand_l).normalized()
    n = Vector((0, 1, 0)).cross(d).normalized()  # up, square to the rod
    if n.z < 0:
        n = -n
    m.torus(0.024, 0.0140, hand_l, aim_z(d), "sea", SATIN, 0, 8, 4)
    pipe(m, hand_l - d * 0.110, hand_l - d * 0.012, 0.016, 0.015, "#C9966B", MATTE, 0, 6)
    m.lathe([(0, -0.013), (0.021, -0.009), (0.020, 0.011), (0.010, 0.014)], hand_l - d * 0.112, aim_z(d), "coral", SATIN, 0, 6)
    pipe(m, hand_l - d * 0.012, hand_l + d * 0.090, 0.015, 0.012, "wood", MATTE, 0, 6)
    L = (tip - hand_l).length
    pipe(m, hand_l + d * 0.085, tip - d * 0.012, 0.0105, 0.0050, "wood_light", MATTE, 0, 5)
    for t, c in ((0.095, brass), (0.34, "coral")):
        r = 0.0105 - 0.0055 * (t - 0.085) / (L - 0.085)
        m.lathe([(r * 0.8, -0.013), (r + 0.0040, -0.010), (r + 0.0040, 0.010), (r * 0.8, 0.013)], hand_l + d * t, aim_z(d), c, METAL if c == brass else SATIN, 0, 5)
    for t in (0.24, 0.42):
        m.torus(0.0115, 0.0032, hand_l + d * t + n * 0.017, aim_z(d), brass, METAL, 0, 6, 3)
    m.torus(0.014, 0.0050, tip, (90, 0, 0), brass, METAL, 0, 7, 3)
    rl = hand_l + d * 0.050 + n * 0.034
    m.cyl(0.024, 0.024, 0.030, rl, (90, 0, 0), ROPE, MATTE, 0, 8)
    for s in (1, -1):
        m.cyl(0.033, 0.033, 0.006, rl + Vector((0, s * 0.017, 0)), (90, 0, 0), brass, METAL, 0, 8)
    beam(m, rl + Vector((0, 0.024, 0)), rl + Vector((0.020, 0.024, 0.020)), 0.009, 0.006, "steel_dark", METAL, up=(0, 1, 0))
    pipe(m, rl + Vector((0.020, 0.022, 0.020)), rl + Vector((0.020, 0.044, 0.020)), 0.007, None, "coral", SATIN, 0, 5)
    # mug with a coral band: it has been a long shift
    k = hand_r + Vector((0.018, 0, -0.022))
    mug = m.lathe([(0, 0), (0.027, 0), (0.0277, 0.014), (0.0283, 0.028), (0.029, 0.052), (0.024, 0.052), (0.022, 0.040), (0, 0.040)], k, c="paper", mat=GLOSS, n=8)
    mug.paint("coral", where=lambda c, nn: abs(nn.z) < 0.5 and 0.014 < c.z - k.z < 0.028).paint("wood_dark", where=lambda c, nn: nn.z > 0.9 and (c - k).xy.length < 0.018)
    m.globe(0.030, hand_r - Vector((0.014, 0, 0)), "sea", SATIN, 0, 7, 4, (0.85, 1, 0.9), smooth=False)
    return m


# ---------------------------------------------------------------- sheets
_load = kit.load


def load_any(name):
    """'<mesh>|left-right' is the mesh mirrored in Y: only for looking at the drone with both wings."""
    if not name.endswith("|mirror"):
        return _load(name)
    flip = lambda v: ((v[0][0], -v[0][1], v[0][2]), (v[1][0], -v[1][1], v[1][2]), v[2], v[3])
    return [[flip(v) for v in t[::-1]] for t in _load(name[:-7])]


kit.load = load_any
BIRD = ("drone", [("drone", (0, 0, 0)), ("drone_wing", WING), ("drone_wing|mirror", (WING[0], -WING[1], WING[2]))])
ITEMS = [BIRD, "drone_wing", "deckhand"]
SHEETS = {
    "front": lambda: sheet("home_robots.png", ITEMS, 3, 700, (1.0, -0.62, 0.62)),
    "back": lambda: sheet("home_robots_back.png", ITEMS, 3, 700, (-1.0, 0.72, 0.60)),
}

if __name__ == "__main__":
    run(MODELS, SHEETS, {}, write_rig)
