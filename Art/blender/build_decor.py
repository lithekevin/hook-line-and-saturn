"""Rocks, plants, props, clouds and the moon sheep.

blender --background --factory-startup --python build_decor.py -- [model names] [sheets | sheet:<name>]

Everything stands on z = 0 and is sunk a little below it. Grass, flowers and trees are drawn in large numbers, so they
have a triangle budget (BUDGET), which is checked on every build.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from homeprops import *

MODELS = {}
BUDGET = {"grass_a": 60, "grass_b": 60, "flower_a": 90, "flower_b": 90, "flower_c": 90, "tree_pine": 400, "tree_round": 400, "tree_palm": 400}


def model(fn):
    def build():
        m = fn()
        n = len(m.bake()) if m.data is None else len(m.data)
        if n >= BUDGET.get(fn.__name__, 10 ** 9):
            print("AUDIT %s: %d triangles, budget is under %d" % (fn.__name__, n, BUDGET[fn.__name__]))
        return m
    MODELS[fn.__name__] = build
    return build


def start(name, seed, ao_dist=0.35, ao=0.62):
    m = Model(name, seed)
    m.ground = 0
    m.ao_dist, m.ao = ao_dist, ao
    return m


def soft(m, up=1.0, out=0.45, keep=0.0, where=None):
    """Bend the baked normals up and outwards: thin plants then catch the light like the ground they stand on."""
    m.bake()
    data = []
    for tri in m.data:
        t = []
        for co, n, c, uv in tri:
            if where is None or where(co):
                v = Vector((co[0], co[1], 0))
                v = (v.normalized() * out if v.length > 1e-4 else Vector()) + Vector((0, 0, up)) + Vector(n) * keep
                n = tuple(v.normalized())
            t.append((co, n, c, uv))
        data.append(t)
    m.data = data
    return m


def raw(m, polys, c, mat=MATTE, glow=0.0, smooth=False):
    """Faces from lists of points, each with vertices of its own."""
    bv, bf = m._snap()
    for p in polys:
        m.bm.faces.new([m.bm.verts.new(Vector(q)) for q in p])
    return m._add(bv, bf, c, mat, glow, smooth)


def both(p):
    return [p, p[::-1]]


# ---------------------------------------------------------------- rocks, crystals, ice
def boulder(m, at, r, seed, c="rock", sub=1, rough=0.30, scale=(1, 1, 0.8), dust=None, rot=(0, 0, 0)):
    p = m.rock(r, (0, 0, 0), c, sub, rough, 1.1, seed, scale)
    if dust:
        d = col(dust)
        rr = random.Random(seed)
        p.paint(lambda ce, n: shade(d, rr.uniform(0.94, 1.06)), where=lambda ce, n: n.z > 0.66)
    p.rotate(*rot).move(*at)
    return p


@model
def rock_a():
    m = start("rock_a", 1)
    boulder(m, (0, 0, 0.135), 0.285, 3, "rock", dust="rock_light", scale=(1.1, 0.9, 0.85))
    boulder(m, (0.23, -0.19, 0.04), 0.115, 8, "rock_dark", 0, 0.2, dust="rock")
    boulder(m, (-0.05, -0.29, 0.02), 0.075, 9, "rock_light", 0, 0.2)
    return m


@model
def rock_b():
    """Split shards with slanted tops."""
    m = start("rock_b", 2)

    def shard(x, y, r, h, lean, az, seed, c, n=6):
        rr = random.Random(seed)
        a0 = rr.uniform(0, 60)
        pts = []
        for k in range(n):
            a = a0 + 360 * k / n + rr.uniform(-12, 12)
            q = r * rr.uniform(0.88, 1.12)
            cut_ = h * (0.80 + 0.20 * math.cos(math.radians(a - 200)))  # the top slopes away on one side
            pts += [polar(q, a, -0.20), polar(q * 1.03, a, cut_ * 0.52), polar(q * 0.66, a, cut_)]
        p = m.hull(pts, c, MATTE, 0, 0.018)
        vary(p, 0.07, seed)
        d = col("rock_light")
        p.paint(lambda ce, nn: shade(d, rr.uniform(0.95, 1.05)), where=lambda ce, nn: nn.z > 0.72)
        p.rotate(ry=lean).rotate(rz=az).move(x, y, 0)
    shard(0.02, 0.06, 0.36, 0.86, 9, 20, 4, "rock", 7)
    shard(0.30, -0.24, 0.26, 0.50, 17, -50, 9, "rock_dark")
    shard(-0.30, -0.18, 0.21, 0.36, 18, 200, 12, "#A8795F")
    boulder(m, (0.12, -0.50, 0.03), 0.10, 5, "rock_light", 0, 0.2)
    return m


@model
def rock_c():
    """Layered standing stone, a bit like a stack of pancakes that fell over once."""
    m = start("rock_c", 3)
    rr = random.Random(11)
    z, r, o = -0.16, 0.56, Vector((0, 0, 0))
    tones = ("rock_dark", "rock", "#A8795F", "rock_light", "rock", "#B98A6C")
    for i in range(6):
        h = (0.34, 0.22, 0.26, 0.20, 0.27, 0.23)[i]
        n = 8
        a0 = rr.uniform(0, 40)
        lo, hi = [], []
        for k in range(n):
            a = a0 + 360 * k / n + rr.uniform(-9, 9)
            q = r * rr.uniform(0.86, 1.10)
            lo.append(o + polar(q, a, z))
            hi.append(o + polar(q * rr.uniform(0.88, 0.98), a + rr.uniform(-3, 3), z + h + rr.uniform(-0.02, 0.02)))
        p = m.hull(lo + hi, tones[i], MATTE, 0, 0.018)
        vary(p, 0.06, i)
        z += h - 0.012
        r *= (0.94, 0.90, 0.93, 0.84, 0.80, 1)[i]
        o += Vector((0.045, rr.uniform(-0.03, 0.05), 0))
    boulder(m, (0.52, -0.40, 0.07), 0.20, 31, "rock", 1, 0.25, dust="rock_light")
    boulder(m, (-0.44, -0.46, 0.04), 0.12, 32, "rock_dark", 0, 0.2)
    return m


def cluster(m, spec, c, n=6, glow=0.32, tip=0.30):
    """Crystals: (x, y, radius, height, lean, azimuth)."""
    for i, (x, y, r, h, lean, az) in enumerate(spec):
        g = m.gem(r, h, (0, 0, 0), (0, 0, 17 * i), c, n, tip, glow, GLOSS, 0.82)
        base = col(c)
        rr = random.Random(i * 7 + 3)
        g.paint(lambda ce, nn: mix(shade(base, 0.78), shade(base, 1.45), rr.random()))
        g.rotate(ry=lean).rotate(rz=az).move(x, y, -0.06)


@model
def crystal_a():
    m = start("crystal_a", 4, ao=0.45)
    cluster(m, [(0, 0, 0.17, 1.12, 4, 40), (0.20, -0.08, 0.125, 0.78, 24, -20), (-0.16, -0.14, 0.115, 0.70, 26, 225), (-0.10, 0.19, 0.105, 0.62, 28, 120),
                (0.16, 0.17, 0.08, 0.46, 34, 45), (0.05, -0.24, 0.07, 0.38, 38, -80)], "crystal")
    for i in range(7):
        boulder(m, polar(0.30 + 0.05 * (i % 2), 51 * i + 12, 0.0), 0.10 + 0.025 * (i % 3), 40 + i, ("rock_dark", "rock")[i % 2], 0, 0.2)
    return m


@model
def crystal_b():
    m = start("crystal_b", 5, ao=0.45)
    c = "#7E8CF2"
    cluster(m, [(0, 0, 0.21, 1.42, 17, 200), (0.22, 0.06, 0.11, 0.66, 30, 20), (0.06, -0.24, 0.13, 0.54, 26, -75)], c, 5, 0.30, 0.24)
    cluster(m, [(-0.24, 0.20, 0.085, 0.42, 30, 140), (0.30, -0.22, 0.06, 0.28, 34, -35)], "glow_blue", 5, 0.40, 0.34)
    for i in range(6):
        boulder(m, polar(0.33 + 0.04 * (i % 2), 60 * i + 25, 0.0), 0.11 + 0.03 * (i % 3), 60 + i, ("rock_dark", "#5E5B78")[i % 2], 0, 0.2)
    return m


@model
def icicle_a():
    m = start("icicle_a", 6, ao=0.4)
    rr = random.Random(4)
    for x, y, r, k in ((0, 0, 0.37, 0.42), (0.26, 0.14, 0.18, 0.55), (-0.24, -0.20, 0.20, 0.50), (0.16, -0.27, 0.14, 0.55)):  # snow drift
        p = m.ball(r, (0, 0, 0), "snow", MATTE, 0, 1 if r > 0.3 else 0, (1.0, 0.92, k))
        p.displace(lambda q: q * rr.uniform(0.92, 1.08))
        vary(p, 0.03, int(r * 100))
        p.move(x, y, 0)
    for i, (x, y, r, h, lean, az) in enumerate(((0, 0, 0.135, 1.05, 3, 30), (0.17, -0.10, 0.10, 0.72, 12, -30), (-0.17, -0.06, 0.095, 0.62, 13, 200), (0.03, 0.19, 0.085, 0.54, 14, 85),
                                               (0.27, 0.10, 0.065, 0.36, 20, 20), (-0.12, -0.24, 0.07, 0.40, 20, 245), (-0.27, 0.13, 0.055, 0.28, 24, 150))):
        g = m.lathe([(r * 1.05, 0), (r * 0.80, h * 0.30), (r * 0.42, h * 0.68), (0, h)], (0, 0, 0), (0, 0, 23 * i), "ice", GLASS, 0.14, 6)
        a, b = col("ice_deep"), col("ice_pale")
        g.paint(lambda ce, nn: shade(mix(a, b, min(1.0, 0.25 + ce.z / h * 0.95)), rr.uniform(0.90, 1.10)))
        g.rotate(ry=lean).rotate(rz=az).move(x, y, 0.03)
    return m


# ---------------------------------------------------------------- small plants
def blade(at, az, h, w, lean, dip=0.0, twist=20):
    """Bent blade of grass, 6 triangles, seen from both sides. The twist and the opposite diagonals in front and
    behind turn the lower part into a thin solid, so it does not vanish when it is seen edge-on."""
    at, d = Vector(at), polar(1, az)
    s0, s1 = polar(w * 0.5, az + 90 - twist), polar(w * 0.40, az + 90 + twist)
    a = at + d * lean * h * 0.30 + Vector((0, 0, h * 0.58))
    t = at + d * lean * h + Vector((0, 0, h * (1 - dip)))
    b0, b1, m0, m1 = at - s0, at + s0, a - s1, a + s1
    return [[b0, b1, m0], [b1, m1, m0], [b1, b0, m1], [b0, m0, m1]] + both([m0, m1, t])


def fade(m, lo, hi, h, only=None):
    """Dark at the root, light at the tip."""
    lo, hi = col(lo), col(hi)

    def f(co, n, c):
        if only and not only(c):
            return c
        t = max(0.0, min(1.0, co.z / h))
        q = mix(lo, hi, t)
        return tuple(q[i] * c[i] for i in range(3))  # the face colour is a tint here
    m.vcol = f


@model
def grass_a():
    m = start("grass_a", 10, ao=0.35)
    rr = random.Random(5)
    for i in range(9):
        a = 40 * i + rr.uniform(-12, 12)
        inner = i % 3 == 0
        polys = blade(polar(0.02 if inner else 0.055, a, -0.03), a, rr.uniform(0.36, 0.43) if inner else rr.uniform(0.24, 0.35), 0.075, 0.25 if inner else rr.uniform(0.55, 0.85), 0.0 if inner else 0.10)
        q = rr.uniform(0.88, 1.0)
        raw(m, polys, (q, q, q * 0.95))
    fade(m, "#2F6F3E", "#A9DB5E", 0.36)
    return soft(m)


@model
def grass_b():
    m = start("grass_b", 11, ao=0.35)
    rr = random.Random(9)
    for i in range(6):
        a = 60 * i + rr.uniform(-14, 14)
        q = rr.uniform(0.88, 1.0)
        raw(m, blade(polar(0.04, a, -0.03), a, rr.uniform(0.40, 0.54), 0.065, rr.uniform(0.35, 0.7), 0.12), (q, q, q))
    fade(m, "#3B7A58", "#C9DB6C", 0.50, only=lambda c: c[2] > 0.5)
    for a, h, l in ((20, 0.66, 0.16), (200, 0.57, 0.20)):  # two ears of space wheat
        d, tip = polar(1, a), polar(l * h, a, h)
        s = [polar(0.010, 120 * k) for k in range(3)]
        raw(m, [[s[k] + Vector((0, 0, -0.03)), s[(k + 1) % 3] + Vector((0, 0, -0.03)), tip] for k in range(3)], "#8FAE4E")
        ax = (tip + d * 0.05).normalized()
        o = [tip + v for v in (polar(0.030, 0), polar(0.030, 120), polar(0.030, 240))]
        lo, hi = tip - ax * 0.075, tip + ax * 0.115
        e = raw(m, [[o[k], o[(k + 1) % 3], hi] for k in range(3)] + [[o[(k + 1) % 3], o[k], lo] for k in range(3)], "#E9B94A")
        vary(e, 0.10, a)
    return soft(m, keep=0.5)


def stem(m, a, b, r, c="leaf_dark"):
    a, b = Vector(a), Vector(b)
    lo, hi = [a + polar(r, 120 * k) for k in range(3)], [b + polar(r * 0.7, 120 * k) for k in range(3)]
    raw(m, [[lo[k], lo[(k + 1) % 3], hi[(k + 1) % 3], hi[k]] for k in range(3)], c)


def kite(at, d, n, L, w, lift=0.0, thick=0.005):
    """Petal or leaf: folded kite along d, 4 triangles."""
    at, d, n = Vector(at), Vector(d).normalized(), Vector(n).normalized()
    s = n.cross(d).normalized()
    m0, tip = at + d * L * 0.55, at + d * L + n * lift
    l, r = m0 + s * w / 2 + n * w * 0.16, m0 - s * w / 2 + n * w * 0.16
    k = -n * thick
    return [[at, r, tip], [at, tip, l], [at + k, tip + k, r + k], [at + k, l + k, tip + k]]


@model
def flower_a():
    """Daisy."""
    m = start("flower_a", 12, ao=0.3)
    h, lean = 0.34, Vector((0.05, -0.02, 0))
    top = Vector((0, 0, h)) + lean
    stem(m, (0, 0, -0.03), top, 0.011)
    for a in (30, 205):
        raw(m, kite((0, 0, 0.03), polar(0.8, a, 0.55), (0, 0, 1), 0.17, 0.075), "leaf")
    n = Vector((0.30, -0.16, 1)).normalized()
    u = n.orthogonal().normalized()
    w = n.cross(u)
    for i in range(8):
        a = TAU * i / 8
        d = u * math.cos(a) + w * math.sin(a)
        raw(m, kite(top + d * 0.018, d + n * 0.12, n, 0.118, 0.072, -0.010), "white" if i % 2 else "#F1E6F4")
    m.lathe([(0.0, -0.012), (0.036, 0.004), (0.026, 0.026), (0, 0.032)], top, aim_z(n), "mustard", MATTE, 0.06, 6)
    return m


@model
def flower_b():
    """Coral cup, like a tulip."""
    m = start("flower_b", 13, ao=0.35)
    h = 0.36
    top = Vector((0.02, 0.01, h))
    stem(m, (0, 0, -0.03), top + Vector((0, 0, 0.02)), 0.013)
    for a, q in ((60, 0.30), (235, 0.25)):
        raw(m, blade(polar(0.012, a, -0.02), a, q, 0.075, 0.55, 0.06), "leaf" if a < 100 else "leaf_light")
    n = 6
    r0 = [top + polar(0.011, 60 * k, -0.012) for k in range(n)]
    r1 = [top + polar(0.082, 60 * k, 0.050) for k in range(n)]
    r2 = [top + (polar(0.078, 60 * k, 0.165) if k % 2 == 0 else polar(0.066, 60 * k, 0.100)) for k in range(n)]
    out = [[r0[k], r0[(k + 1) % n], r1[(k + 1) % n], r1[k]] for k in range(n)] + [[r1[k], r1[(k + 1) % n], r2[(k + 1) % n], r2[k]] for k in range(n)]
    p = raw(m, out, "coral", SATIN)
    vary(p, 0.10, 3)
    ctr = top + Vector((0, 0, 0.02))
    raw(m, [[r1[(k + 1) % n], r1[k], ctr] for k in range(n)], "#8E2F35", SATIN)
    p = raw(m, [[r2[k], r2[(k + 1) % n], r1[(k + 1) % n], r1[k]][::-1][::-1] for k in range(n)], "#F58A6C", SATIN)
    for f in p.faces:  # the inside of the cup has to face the middle
        c = f.calc_center_median()
        f.normal_update()
        if f.normal.dot(Vector((top.x - c.x, top.y - c.y, 0))) < 0:
            f.normal_flip()
    o = top + Vector((0, 0, 0.085))
    q = [o + polar(0.020, 120 * k) for k in range(3)]
    raw(m, [[q[k], q[(k + 1) % 3], o + Vector((0, 0, 0.045))] for k in range(3)] + [[q[(k + 1) % 3], q[k], o - Vector((0, 0, 0.068))] for k in range(3)], "stardust", MATTE, 0.5)
    return m


@model
def flower_c():
    """Lantern flower: glowing bells on a bent stem."""
    m = start("flower_c", 14, ao=0.25)
    pts = [Vector(p) for p in ((0, 0, -0.03), (-0.035, 0, 0.26), (0.02, 0, 0.47), (0.16, 0, 0.54), (0.27, 0, 0.47))]
    m.tube(pts, [0.014, 0.012, 0.010, 0.008, 0.005], "leaf_dark", MATTE, 0, 3, caps=False)
    for (p, r, c) in ((pts[4], 1.0, "glow_pink"), (pts[3] - Vector((0.02, 0.0, 0.01)), 0.86, "#FFB08A"), (pts[2] + Vector((0.0, 0.0, -0.01)), 0.72, "glow_pink")):
        b = m.lathe([(0, -0.105 * r), (0.062 * r, -0.120 * r), (0.040 * r, -0.050 * r), (0, 0)], p, (0, 0, 13), c, SATIN, 0.45, 5)
        b.paint("stardust", glow=0.95, where=lambda ce, n: n.z < -0.6)
    raw(m, kite((0, 0, 0.02), polar(0.8, 200, 0.7), (0, 0, 1), 0.20, 0.08), "leaf")
    return m


# ---------------------------------------------------------------- bush and trees
def berry(m, at, r, c="coral", glow=0.08):
    """8 triangles."""
    at = Vector(at)
    e = [at + polar(r, 90 * k) for k in range(4)]
    raw(m, [[e[k], e[(k + 1) % 4], at + Vector((0, 0, r))] for k in range(4)] + [[e[(k + 1) % 4], e[k], at - Vector((0, 0, r))] for k in range(4)], c, GLOSS, glow)


def foliage(m, blobs, seed, squash=0.88):
    """blobs: (x, y, z, r, colour). Faces buried in a neighbour are removed."""
    for i, (x, y, z, r, c) in enumerate(blobs):
        p = blob(m, (x, y, z), r, c, seed + i, 1, squash, 0.10, 0.08, 1.14, 0.80)
        bury(m, p, [(b[:3], (b[3], b[3], b[3] * squash)) for j, b in enumerate(blobs) if j != i], 0.86)


def berry_on(m, b, d, r=0.06, c="coral", squash=0.88):
    """Berry sitting on the surface of a blob, in direction d."""
    d = Vector(d).normalized()
    berry(m, Vector(b[:3]) + Vector((d.x, d.y, d.z * squash)) * (b[3] * 0.97 + r * 0.3), r, c)


@model
def bush_a():
    m = start("bush_a", 20)
    light, dark = mix(col("leaf"), col("leaf_light"), 0.55), mix(col("leaf"), col("leaf_dark"), 0.55)
    b = [(0, 0.04, 0.30, 0.35, "leaf"), (0.27, -0.16, 0.19, 0.26, light), (-0.28, -0.12, 0.18, 0.25, dark), (0.10, 0.31, 0.17, 0.23, dark)]
    foliage(m, b, 1)
    for i, d in ((0, (0.3, -0.5, 1)), (0, (-0.5, 0.2, 0.9)), (1, (1, -0.3, 0.5)), (1, (0.1, -1, 0.5)), (2, (-0.2, -1, 0.7)), (0, (0.8, 0.5, 0.7)), (3, (0.4, 1, 0.6))):
        berry_on(m, b[i], d, 0.045)
    return m


@model
def tree_pine():
    m = start("tree_pine", 21)
    rr = random.Random(6)
    m.lathe([(0.17, -0.18), (0.115, 0.10), (0.085, 0.85)], c="wood_dark", n=6)
    n = 12
    layers = ((0.52, 1.30, 0.86), (0.96, 1.72, 0.74), (1.40, 2.14, 0.60), (1.84, 2.56, 0.45), (2.26, 3.06, 0.29))
    for i, (z0, z1, r) in enumerate(layers):
        o = Vector((0.018 * i, -0.012 * i, 0))
        a0 = rr.uniform(0, 60)
        apex = o + Vector((0.02 * (i == 4), 0, z1))
        mid = [o + polar(r * 0.58, a0 + 360 * k / n, z0 + (z1 - z0) * 0.40) for k in range(n)]
        rim = [o + polar(r * (rr.uniform(0.98, 1.08) if k % 2 == 0 else 0.80), a0 + 360 * k / n, z0 + (-0.05 if k % 2 == 0 else 0.05)) for k in range(n)]
        under = o + Vector((0, 0, z0 + 0.16))
        c = mix(col("#2B6E48"), col("leaf"), i / 6)
        a = raw(m, [[mid[k], mid[(k + 1) % n], apex] for k in range(n)], shade(c, 0.95))
        b = raw(m, [[rim[k], rim[(k + 1) % n], mid[(k + 1) % n], mid[k]] for k in range(n)], shade(c, 1.16))
        raw(m, [[rim[(k + 1) % n], rim[k], under] for k in range(n)], shade(c, 0.60))
        vary(a, 0.07, i)
        vary(b, 0.08, i + 9)
    return m


@model
def tree_round():
    m = start("tree_round", 22)
    m.tube([(0, 0, -0.18), (0.04, 0, 0.45), (-0.03, 0.02, 0.95), (0.02, 0, 1.50)], [0.17, 0.12, 0.10, 0.07], "wood_dark", MATTE, 0, 5)
    m.tube([(-0.02, 0.01, 0.80), (0.20, -0.17, 1.12), (0.30, -0.26, 1.40)], [0.06, 0.05, 0.035], "wood_dark", MATTE, 0, 3)
    light, dark = mix(col("leaf"), col("leaf_light"), 0.42), mix(col("leaf"), col("leaf_dark"), 0.50)
    b = [(0.02, 0.0, 2.02, 0.56, "leaf"), (0.42, -0.30, 1.66, 0.43, light), (-0.42, -0.14, 1.62, 0.44, dark), (0.12, 0.44, 1.64, 0.42, dark)]
    foliage(m, b, 5)
    for i, d in ((0, (0.6, -0.8, 0.5)), (1, (1, -0.1, 0.3)), (2, (-0.4, -1, 0.4)), (3, (0.5, 1, 0.2)), (2, (-1, 0.3, 0.3))):
        berry_on(m, b[i], d, 0.075)
    return m


@model
def tree_palm():
    m = start("tree_palm", 23, ao=0.5)
    rr = random.Random(8)
    path = [Vector(p) for p in ((0, 0, -0.18), (0.03, 0, 0.28), (0.10, 0, 0.74), (0.20, 0.0, 1.20), (0.34, 0, 1.64), (0.52, 0, 2.06), (0.70, 0, 2.40))]
    p = m.tube(path, [0.155, 0.125, 0.112, 0.103, 0.095, 0.088, 0.080], "#B98956", MATTE, 0, 6)
    for i, f in enumerate(p.faces):
        k = i // 6
        f[m.lcol] = Vector(tone(("#B98956", "#8E6238")[k % 2], 0.06, rr))
    top = path[-1] + Vector((0.02, 0, 0.0))
    for i in range(7):
        az = 360 * i / 7 + rr.uniform(-9, 9)
        d, s = polar(1, az), polar(1, az + 90)
        L = rr.uniform(0.98, 1.16)
        dz = (0.0, 0.20, 0.16, -0.10, -0.46)
        dr = (0.02, 0.28, 0.60, 0.88, 1.06)
        w = (0.05, 0.17, 0.20, 0.14, 0.0)
        c = col(("leaf", "leaf_light", "leaf_dark")[i % 3])
        spine = [top + d * dr[k] * L + Vector((0, 0, dz[k] * L + 0.03)) for k in range(5)]
        L_ = [spine[k] + s * w[k] - Vector((0, 0, w[k] * 0.55)) for k in range(5)]
        R_ = [spine[k] - s * w[k] - Vector((0, 0, w[k] * 0.55)) for k in range(5)]
        up, dn = [], []
        drop = Vector((0, 0, -0.008))
        for k in range(4):
            a, b = ([spine[k], spine[k + 1], L_[k + 1], L_[k]], [spine[k], R_[k], R_[k + 1], spine[k + 1]]) if k < 3 else ([spine[k], spine[k + 1], L_[k]], [spine[k], R_[k], spine[k + 1]])
            up += [a, b]
            dn += [[q + drop for q in a[::-1]], [q + drop for q in b[::-1]]]
        t = raw(m, up, c)
        vary(t, 0.10, i)
        raw(m, dn, shade(c, 0.72))
    for a in (10, 130, 250):
        m.ball(0.088, top + Vector((-0.055, 0, 0)) + polar(0.10, a, -0.10), "wood_dark", SATIN, 0, 0)
    return m


# ---------------------------------------------------------------- odd plants
@model
def mushroom_a():
    m = start("mushroom_a", 30, ao=0.4)
    rr = random.Random(3)
    for i, (x, y, h, r, lean, az) in enumerate(((0, 0, 0.44, 0.235, 5, 200), (0.21, -0.15, 0.25, 0.150, 14, -35), (-0.20, -0.10, 0.17, 0.115, 16, 215), (0.06, 0.22, 0.13, 0.090, 14, 80))):
        n = 9 if i < 2 else 7
        parts = [m.lathe([(r * 0.36, -0.06), (r * 0.27, h * 0.4), (r * 0.22, h)], c="#E9DCC6", n=6)]
        cap = m.lathe([(0, h - r * 0.10), (r * 0.55, h - r * 0.20), (r, h - r * 0.30), (r * 1.02, h - r * 0.10), (r * 0.78, h + r * 0.36), (r * 0.36, h + r * 0.62), (0, h + r * 0.68)], c="#35B5AE", mat=SATIN, glow=0.38, n=n)
        cap.paint("#B9FFF0", glow=0.95, where=lambda c, nn: nn.z < -0.35)
        vary(cap, 0.08, i, None)
        cap.paint("#B9FFF0", glow=0.95, where=lambda c, nn: nn.z < -0.35)
        parts.append(cap)
        for k in range(5 if i < 2 else 3):
            a = 72 * k + 25 * i if i < 2 else 120 * k + 40
            el = 52 if k % 2 else 28
            d = Vector((math.cos(math.radians(a)) * math.cos(math.radians(el)), math.sin(math.radians(a)) * math.cos(math.radians(el)), math.sin(math.radians(el))))
            q = Vector((d.x * r * 0.96, d.y * r * 0.96, h + d.z * r * 0.70 - r * 0.02))
            s = r * (0.17 if k % 2 else 0.13)
            nrm = Vector((d.x, d.y, d.z * 1.25)).normalized()
            parts.append(m.lathe([(s, -0.03), (s * 0.85, s * 0.32), (0, s * 0.45)], q - nrm * s * 0.10, aim_z(nrm), "#E8FFF8", SATIN, 0.9, 6))
        for p in parts:
            p.rotate(ry=lean).rotate(rz=az).move(x, y, 0)
    return m


@model
def coral_a():
    m = start("coral_a", 31, ao=0.5)
    rr = random.Random(12)
    base, tip = col("#D9486A"), col("#FFC2B0")

    def grow(p, d, L, r, depth):
        q = p + d * L * 0.55 + Vector((0, 0, 0.02))
        e = q + (d + Vector((rr.uniform(-0.2, 0.2), rr.uniform(-0.2, 0.2), 0.35))).normalized() * L * 0.5
        last = depth == 0
        t = m.tube([p, q, e], [r, r * 0.86, r * 0.80], base, MATTE, 0, 6, caps=False)
        if last:
            k = m.ball(r * 1.12, e, tip, MATTE, 0.22, 0)
            return
        a0 = rr.uniform(0, 360)
        kids = 3 if depth == 2 else 2
        for i in range(kids):
            a = a0 + 360 * i / kids + rr.uniform(-18, 18)
            side = polar(1, a)
            nd = (d * 0.75 + side * 0.72 + Vector((0, 0, 0.30))).normalized()
            grow(e - d * 0.01, nd, L * 0.80, r * 0.76, depth - 1)
    grow(Vector((0, 0, -0.08)), Vector((0.03, 0, 1)), 0.36, 0.095, 2)
    m.vcol = lambda co, n, c: tuple(mix(base, tip, max(0.0, min(1.0, (co.z - 0.15) / 0.62)) ** 1.4)) if abs(c[0] - base[0]) < 0.01 and abs(c[1] - base[1]) < 0.01 else c
    boulder(m, (0, 0, -0.01), 0.17, 4, "rock_dark", 0, 0.15, scale=(1.2, 1.1, 0.5))
    return m


@model
def coral_b():
    m = start("coral_b", 32, ao=0.5)
    rr = random.Random(2)
    for i, (x, y, r, h, lean, az) in enumerate(((0, 0, 0.115, 0.70, 4, 60), (0.18, -0.10, 0.095, 0.50, 14, -30), (-0.17, -0.08, 0.10, 0.44, 15, 205), (0.05, 0.19, 0.085, 0.38, 16, 75),
                                               (-0.02, -0.21, 0.075, 0.27, 20, -95), (0.27, 0.10, 0.065, 0.22, 22, 20))):
        c = ("#8C6BD6", "#6F86E0", "#A77BE0")[i % 3]
        t = m.lathe([(r * 0.62, -0.06), (r * 0.86, h * 0.35), (r * 0.80, h * 0.72), (r * 1.16, h), (r * 0.92, h + 0.012), (r * 0.62, h - r * 0.8), (0, h - r * 0.9)], c=c, mat=SATIN, n=8)
        vary(t, 0.07, i)
        t.paint("#D9C6FF", where=lambda ce, n: n.z > 0.75 and ce.z > h - 0.02)
        t.paint("#FF9ADB", glow=0.5, where=lambda ce, n: ce.z < h - 0.005 and ce.z > h - r and n.dot(Vector((ce.x, ce.y, 0))) <= 0.0 and ce.xy.length < r * 0.95)
        t.rotate(ry=lean).rotate(rz=az).move(x, y, 0)
    boulder(m, (0.02, -0.02, -0.02), 0.26, 6, "#5E5B78", 0, 0.15, scale=(1.2, 1.05, 0.35))
    return m


# ---------------------------------------------------------------- props
@model
def prop_deckchair():
    m = start("prop_deckchair", 40)
    for s in (1, -1):
        beam(m, (0.44, s * 0.27, -0.03), (-0.56, s * 0.27, 1.04), 0.045, 0.055, "wood_light", bevel=0.008)
        beam(m, (-0.40, s * 0.325, -0.03), (0.54, s * 0.325, 0.50), 0.045, 0.055, "wood", bevel=0.008)
        beam(m, (-0.36, s * 0.325, 0.80), (-0.70, s * 0.325, 0.10), 0.035, 0.045, "wood")
        beam(m, (-0.72, s * 0.325, 0.13), (-0.26, s * 0.325, 0.09), 0.041, 0.04, "wood")
        m.cyl(0.030, 0.030, 0.075, (0.063, s * 0.315, 0.232), (90, 0, 0), "brass", METAL, 0, 6)
        m.cyl(0.024, 0.024, 0.075, (-0.345, s * 0.30, 0.80), (90, 0, 0), "brass", METAL, 0, 6)
        beam(m, (-0.24, s * 0.345, 0.545), (0.36, s * 0.345, 0.60), 0.075, 0.032, "wood_light", bevel=0.008)
        beam(m, (0.33, s * 0.345, 0.37), (0.33, s * 0.345, 0.59), 0.035, 0.035, "wood")
    for x, z, w in ((-0.55, 1.03, 0.62), (0.53, 0.495, 0.72), (0.43, 0.0, 0.60), (-0.38, 0.0, 0.70)):
        beam(m, (x, -w / 2, z), (x, w / 2, z), 0.045, 0.045, "wood", bevel=0.008)
    path = catmull([(-0.57, 0, 1.06), (-0.42, 0, 0.76), (-0.22, 0, 0.47), (0.06, 0, 0.335), (0.32, 0, 0.395), (0.55, 0, 0.525)], 3)
    for i in range(6):
        y = -0.2 + i * 0.08
        sweep(m, [p + Vector((0, y, 0)) for p in path], rect(0.0795, 0.012), UP, c="paper" if i % 2 else "coral")
    p = m.box((0.10, 0.40, 0.19), (0, 0, 0), c="mustard", bevel=0.04)
    p.rotate(ry=-34).move(-0.42, 0, 0.90)
    # enamel mug on the arm rest
    m.lathe([(0, 0), (0.040, 0), (0.042, 0.075), (0.034, 0.075), (0.032, 0.058), (0, 0.058)], (0.25, 0.345, 0.607), c="sky", mat=GLOSS, n=9).paint("wood_dark", where=lambda c, n: n.z > 0.9 and math.hypot(c.x - 0.25, c.y - 0.345) < 0.03)
    m.torus(0.024, 0.007, (0.25, 0.398, 0.645), (0, 90, 0), "sky", GLOSS, 0, 8, 4)
    return m


@model
def prop_campfire():
    m = start("prop_campfire", 41)
    rr = random.Random(5)
    m.cyl(0.40, 0.40, 0.05, (0, 0, 0.0), c="#3A302E", n=12)
    for i in range(10):
        boulder(m, polar(0.44, 36 * i + rr.uniform(-5, 5), 0.05), rr.uniform(0.095, 0.125), 70 + i, ("rock", "rock_dark", "rock_light")[i % 3], 0, 0.18, scale=(1, 1, 0.85))
    for i in range(5):
        a = 72 * i + 14
        p0, p1 = polar(0.36, a, 0.05), polar(0.05, a + 40, 0.40)
        lg = m.cyl(0.055, 0.048, (p1 - p0).length, (p0 + p1) / 2, aim_z(p1 - p0), "wood_dark", MATTE, 0, 7)
        lg.paint("#D9A76C", where=lambda c, n: abs(n.dot((p1 - p0).normalized())) > 0.9)
        lg.paint("#FF7A2E", glow=0.7, where=lambda c, n: n.dot((p1 - p0).normalized()) > 0.9)
    for i, (x, y, r, h, lean, az, c, g) in enumerate(((0, 0, 0.17, 0.66, 5, 40, "#FF6A24", 0.75), (0.09, -0.07, 0.12, 0.46, 13, -40, "#FF8B2E", 0.8), (-0.10, 0.05, 0.12, 0.42, 14, 150, "#F4521E", 0.75),
                                                     (0.03, 0.11, 0.09, 0.34, 16, 80, "#FFB13E", 0.9), (-0.06, -0.11, 0.085, 0.30, 17, 230, "#FFC44E", 0.95), (0.15, 0.04, 0.07, 0.25, 22, 10, "#FFC44E", 0.95))):
        f = m.lathe([(0, 0), (r * 0.72, h * 0.06), (r, h * 0.26), (r * 0.62, h * 0.56), (r * 0.24, h * 0.80), (0, h)], (0, 0, 0), (0, 0, 31 * i), c, MATTE, g, 6)
        f.displace(lambda q: Vector((q.x + 0.05 * math.sin(q.z * 9 + i) * q.z / h, q.y + 0.04 * math.cos(q.z * 8 + i) * q.z / h, q.z)))
        f.paint("#FFD766", glow=1.0, where=lambda ce, n: ce.z < h * 0.30)
        f.rotate(ry=lean).rotate(rz=az).move(x, y, 0.06)
    # somebody is toasting a marshmallow
    a, b = Vector((0.68, -0.34, -0.03)), Vector((0.24, -0.12, 0.60))
    pipe(m, a, b, 0.014, 0.010, "wood", MATTE, 0, 5)
    d = (b - a).normalized()
    m.cyl(0.048, 0.048, 0.085, b + d * 0.01, aim_z(d), "white", SATIN, 0, 9, 0.012)
    m.cyl(0.044, 0.030, 0.018, b + d * 0.058, aim_z(d), "#C98A4B", SATIN, 0, 9)
    return m


@model
def prop_barrel():
    m = start("prop_barrel", 42)
    r, h = 0.31, 0.80
    barrel(m, (0, 0, -0.04), r, h, "wood", seed=3, hoop="brass")
    b = m.lathe([(r * 0.965, 0.33), (r * 1.012, 0.36), (r * 1.012, 0.46), (r * 0.965, 0.49)], c="coral", mat=SATIN, n=12)
    # rope round the middle with a float hanging on it
    for i in range(3):
        p = m.torus(r * 0.995, 0.020, (0, 0, 0.535 + i * 0.034), (0, 0, 0), ROPE, MATTE, 0, 12, 4)
        for k, f in enumerate(p.faces):
            f[m.lcol] = Vector(col(ROPE if (k // 4) % 2 else ROPE_D))
    pipe(m, (r * 0.90, -0.17, 0.56), (r * 0.93, -0.19, 0.40), 0.011, None, ROPE, MATTE, 0, 4)
    buoy_float(m, (r * 0.96, -0.195, 0.27), 0.062, 0.20, "mustard", NAVY)
    # starfish having a rest on the lid
    st = star2d(0.17, 0.075, 5, 25)
    s = m.slab(st, 0.045, (0.02, -0.02, h - 0.056), (0, 0, 0), "ore", MATTE, 0, 0.012)
    s.displace(lambda q: Vector((q.x, q.y, q.z + (0.030 if q.z > h - 0.056 and math.hypot(q.x - 0.02, q.y + 0.02) < 0.10 else 0))))
    for q in (0.03, -0.03):
        m.ball(0.017, (0.055, -0.02 + q, h + 0.002), "white", GLOSS, 0, 0)
        m.ball(0.009, (0.070, -0.02 + q, h + 0.006), "ink", GLOSS, 0, 0)
    return m


@model
def prop_crate():
    m = start("prop_crate", 43)
    rr = random.Random(7)
    s, h = 0.66, 0.46
    crate(m, (0, 0, -0.03), s, 0, "wood_light", "wood", h=h, open_top=True, seed=4)
    for i in range(22):  # crushed ice
        x, y = rr.uniform(-0.25, 0.25), rr.uniform(-0.25, 0.25)
        m.rock(rr.uniform(0.045, 0.075), (x, y, 0.35 + rr.uniform(-0.01, 0.03)), rr.choice(("ice_pale", "snow", "ice")), 0, 0.2, seed=i, mat=SATIN)
    for x, y, z, sz, d, up, c, f in ((0.10, -0.12, 0.47, 0.21, (0.75, -0.35, 0.55), (0, 0.4, 1), "coral", "mustard"), (-0.10, 0.10, 0.47, 0.20, (0.35, 0.65, 0.62), (0.4, -0.2, 1), "sky", "sea"),
                                     (-0.14, -0.14, 0.46, 0.19, (-0.45, -0.35, 0.75), (0, -1, 0.3), "mustard", "coral"), (0.15, 0.15, 0.42, 0.18, (0.7, 0.5, -0.45), (0, -0.4, 1), "#8E7BD8", "rose")):
        fish(m, (x, y, z), sz, d, up, c=c, fin=f)
    m.slab(star2d(0.07, 0.032, 5, 10), 0.03, (0.345, 0.12, 0.19), (0, 90, 0), "coral", MATTE, 0, 0.006)
    return m


@model
def prop_sign():
    m = start("prop_sign", 44)
    m.cyl(0.075, 0.060, 2.0, (0, 0, 0.82), c="wood", n=8, bevel=0.012).paint("wood_dark", where=lambda c, n: c.z < 0.2)
    m.cyl(0.085, 0.085, 0.10, (0, 0, 1.70), c="paper", mat=SATIN, n=8, bevel=0.012)
    m.cyl(0.055, 0.030, 0.07, (0, 0, 1.845), c="coral", mat=SATIN, n=8)

    def board(z, az, c, tip, flip, L=0.92, w=0.28, tilt=0.0):
        k = -1 if flip else 1
        o = [(-L * 0.42, -w / 2), (L * 0.36, -w / 2), (L * 0.56, 0), (L * 0.36, w / 2), (-L * 0.42, w / 2), (-L * 0.34, 0)]
        q = [(x * k, y) for x, y in o]
        if flip:
            q = q[::-1]
        at = polar(0.085, az, z)
        b = m.slab(q, 0.05, (0, 0, 0), (90, 0, 90), c, MATTE, 0, 0.012)
        b.rotate(rx=tilt).rotate(rz=az).move(*at)
        inner = m.slab([(x * 0.90 + 0.01 * k, y * 0.74) for x, y in q], 0.060, (0, 0, 0), (90, 0, 90), tip, MATTE)
        inner.rotate(rx=tilt).rotate(rz=az).move(*at)
        for y in (-0.05, 0.05):
            rivet(m, at + polar(0.030, az) + polar(y, az + 90), polar(1, az), 0.016, "steel_dark")

    board(1.46, 4, "wood", "paper", False, tilt=3)
    board(1.12, -14, "wood_dark", "sea", True, 0.84, 0.25, tilt=-4)
    # a small lamp so that it can be found at night
    pipe(m, (0, 0.02, 1.70), (0.02, -0.26, 1.78), 0.013, None, "steel_dark", METAL, 0, 5)
    lantern(m, (0.02, -0.25, 1.687), 0.062)
    for i in range(6):
        boulder(m, polar(0.15, 60 * i + 10, 0.02), 0.085 + 0.02 * (i % 2), 90 + i, ("rock", "rock_light", "rock_dark")[i % 3], 0, 0.2)
    raw(m, sum((blade(polar(0.17, a, -0.02), a, 0.20, 0.05, 0.6) for a in (-70, -30, 20, 150)), []), "leaf")
    return m


@model
def prop_flag():
    m = start("prop_flag", 45)
    p = m.lathe([(0.045, -0.20), (0.042, 0.6), (0.038, 1.5), (0.030, 3.0)], c="paper", mat=SATIN, n=8)
    p.paint("wood", where=lambda c, n: c.z < 0.8)
    for z, q in ((0.60, 0.036), (2.95, 0.026)):
        m.lathe([(q, z - 0.04), (0.056, z - 0.03), (0.056, z + 0.03), (q, z + 0.04)], c="brass", mat=METAL, n=8)
    m.ball(0.070, (0, 0, 3.06), "brass", METAL, 0, 1)
    # swallowtail pennant in the wind
    k = 9
    path = [Vector((-0.035 - 1.55 * i / k, 0.12 * math.sin(i * 1.05) * min(1, i / 3), 2.46 - 0.030 * i + 0.025 * math.sin(i))) for i in range(k + 1)]
    f = sweep(m, path, rect(0.88, 0.020), (0, 1, 0), size=[1 - 0.60 * i / k for i in range(k + 1)], c="coral")
    f.paint("paper", where=lambda c, n: -0.56 < c.x < -0.21)
    e, d = path[-1], (path[-1] - path[-2]).normalized()
    w = 0.88 * 0.40 / 2
    for s in (1, -1):
        m.hull([e + Vector((0.004, 0, s * w)) + Vector((0, y, 0)) for y in (0.004, -0.004)] + [e + Vector((0.004, y, 0)) for y in (0.004, -0.004)] + [e + d * 0.26 + Vector((0, y, s * w * 0.95)) for y in (0.004, -0.004)], "coral", MATTE)
    pipe(m, (0.052, 0.0, 0.60), (0.045, 0.0, 2.90), 0.007, None, ROPE, MATTE, 0, 4)
    beam(m, (0.06, 0, 0.90), (0.06, 0, 1.04), 0.022, 0.03, "steel_dark", METAL)
    for i in range(7):
        boulder(m, polar(0.16, 360 * i / 7, 0.03), 0.11 + 0.03 * (i % 2), 100 + i, ("rock", "rock_light", "rock_dark")[i % 3], 0, 0.2)
    boulder(m, (0.05, -0.06, 0.13), 0.09, 111, "rock_light", 0, 0.2)
    return m


@model
def prop_mailbox():
    m = start("prop_mailbox", 46)
    beam(m, (-0.02, 0, -0.14), (-0.02, 0, 0.88), 0.11, 0.11, "wood", bevel=0.015)
    beam(m, (-0.02, 0, 0.56), (0.17, 0, 0.84), 0.055, 0.06, "wood_dark")
    m.box((0.56, 0.30, 0.045), (0.02, 0, 0.875), c="wood_light", bevel=0.01)
    w, h, z0 = 0.30, 0.34, 0.90
    arch = lambda w, h: [(-w / 2, 0), (w / 2, 0)] + [(w / 2 * math.cos(math.pi * i / 8), h - w / 2 + w / 2 * math.sin(math.pi * i / 8)) for i in range(9)]
    bx = m.slab(arch(w, h), 0.52, (0.02, 0, z0), wall(0), "sea", GLOSS)
    vary(bx, 0.03, 2)
    for x in (-0.23, 0.265):
        m.slab([(y * 1.05, z * 1.025 - 0.002) for y, z in arch(w, h)], 0.035, (x, 0, z0), wall(0), "#1E655F" if x < 0 else "paper", SATIN)
    m.slab([(y * 0.86, z * 0.88 + 0.012) for y, z in arch(w, h)], 0.045, (0.268, 0, z0), wall(0), "sea", GLOSS)
    m.cyl(0.022, 0.026, 0.05, (0.305, 0, z0 + 0.225), (0, 90, 0), "brass", METAL, 0, 8)
    fish(m, (0.300, 0, z0 + 0.11), 0.070, (0, -1, 0), c="coral", fin="mustard", t=0.25)
    # flag up: there is post
    m.cyl(0.026, 0.026, 0.03, (0.10, -w / 2 - 0.012, z0 + 0.13), (90, 0, 0), "brass", METAL, 0, 8)
    beam(m, (0.10, -w / 2 - 0.022, z0 + 0.12), (0.10, -w / 2 - 0.022, z0 + 0.50), 0.026, 0.014, "brass", METAL, up=(0, 1, 0))
    m.slab([(0, -0.055), (0.17, -0.055), (0.13, 0), (0.17, 0.055), (0, 0.055)], 0.016, (0.09, -w / 2 - 0.022, z0 + 0.45), (90, 0, 180), "coral", SATIN)
    # two letters that did not fit
    for x, y, r, c in ((0.03, 0.035, 8, "paper"), (0.08, -0.03, -12, "sky")):
        q = m.box((0.20, 0.012, 0.15), (0, 0, 0), c=c)
        q.rotate(rx=6, ry=r).move(x - 0.06, y, z0 + h + 0.03)
    m.cyl(0.016, 0.016, 0.02, (0.0, 0.026, z0 + h + 0.065), (90, 0, 0), "coral", SATIN, 0, 7)
    raw(m, sum((blade(polar(0.09, a, -0.02), a, 0.18 + 0.03 * (a % 3), 0.05, 0.6) for a in (-60, 10, 70, 160, 230)), []), "leaf")
    daisy(m, (0.16, -0.12, 0.17), (0.4, -0.3, 1), 0.055, 6, "white", "mustard")
    pipe(m, (0.12, -0.10, -0.02), (0.16, -0.12, 0.165), 0.007, None, "leaf_dark", MATTE, 0, 3)
    return m


@model
def prop_lantern():
    m = start("prop_lantern", 47)
    stones(m, (0, 0, 0), 0.24, -0.10, 0.12, 6, 0.17, 4, bevel=0.025)
    m.cyl(0.075, 0.055, 2.16, (0, 0, 0.98), c="wood", n=8, bevel=0.012)
    m.lathe([(0.066, 0.70), (0.079, 0.71), (0.077, 0.86), (0.064, 0.87)], c="coral", mat=SATIN, n=8)
    m.lathe([(0.064, 0.87), (0.077, 0.87), (0.075, 0.96), (0.062, 0.97)], c="paper", mat=SATIN, n=8)
    m.lathe([(0.055, 2.02), (0.075, 2.03), (0.075, 2.08), (0.02, 2.14), (0, 2.14)], c="brass", mat=METAL, n=8)
    arm = catmull([(0.03, 0, 1.62), (0.13, 0, 1.84), (0.30, 0, 1.94), (0.45, 0, 1.90), (0.47, 0, 1.80)], 3)
    sweep(m, arm, ngon(0.018, 6), (0, 1, 0), c="steel_dark", mat=METAL)
    pipe(m, (0.03, 0, 1.86), (0.28, 0, 1.935), 0.013, None, "steel_dark", METAL, 0, 5)
    lantern(m, (0.47, 0, 1.585), 0.155)
    # coil of rope on a peg
    pipe(m, (0.0, -0.05, 1.32), (0.0, -0.14, 1.34), 0.016, None, "wood_dark", MATTE, 0, 5)
    for i in range(3):
        m.torus(0.105 - 0.008 * i, 0.016, (0.0, -0.085 - 0.022 * i, 1.235 - 0.006 * i), (90, 0, 0), (ROPE, ROPE_D, ROPE)[i], MATTE, 0, 12, 4)
    return m


@model
def prop_bollard():
    m = start("prop_bollard", 48)
    p = m.lathe([(0.20, -0.14), (0.185, 0.05), (0.165, 0.55), (0.165, 0.62)], c="wood_dark", n=10)
    vary(p, 0.10, 3)
    m.lathe([(0.165, 0.60), (0.215, 0.63), (0.225, 0.70), (0.19, 0.76), (0.09, 0.79), (0, 0.79)], c="paper", mat=SATIN, n=10)
    m.lathe([(0.160, 0.52), (0.180, 0.53), (0.180, 0.585), (0.160, 0.595)], c="brass", mat=METAL, n=10)
    for i in range(4):
        q = m.torus(0.197 - 0.003 * i, 0.028, (0.004 * (-1) ** i, 0, 0.245 + 0.050 * i), (3 * (-1) ** i, 0, 14 * i), ROPE, MATTE, 0, 14, 5)
        for k, f in enumerate(q.faces):
            f[m.lcol] = Vector(col(ROPE if (k // 5 + k) % 2 else ROPE_D))
    # tail of the rope, lying in a loop on the ground
    tail = catmull([(0.17, 0.12, 0.27), (0.30, 0.10, 0.12), (0.42, -0.04, 0.026), (0.36, -0.28, 0.026), (0.10, -0.40, 0.026), (-0.14, -0.34, 0.028), (-0.10, -0.24, 0.045), (0.12, -0.26, 0.070), (0.34, -0.46, 0.026)], 4)
    rope(m, tail, 0.026, n=5)
    m.ball(0.036, tail[-1], ROPE_D, MATTE, 0, 0)
    return m


@model
def prop_anchor():
    m = start("prop_anchor", 49)
    c = NAVY_L
    parts = [m.lathe([(0.055, 0.05), (0.070, 0.10), (0.052, 0.65), (0.045, 1.12), (0.0, 1.14)], c=c, mat=METAL, n=8)]
    path = [Vector((0, 0.44 * math.sin(math.radians(a)), 0.50 - 0.44 * math.cos(math.radians(a)))) for a in range(-78, 79, 13)]
    k = len(path)
    parts.append(sweep(m, path, rect(0.11, 0.10, 0.02), (1, 0, 0), size=[0.55 + 0.6 * math.sin(math.pi * i / (k - 1)) for i in range(k)], c=c, mat=METAL))
    for s in (1, -1):  # flukes
        e = path[-1] if s > 0 else path[0]
        parts.append(m.hull([e + Vector(q) for q in ((0.0, s * 0.02, 0.19), (0.085, s * 0.03, -0.05), (-0.085, s * 0.03, -0.05), (0.0, -s * 0.15, 0.015), (0, s * 0.045, 0.02), (0.02, -s * 0.02, -0.07), (-0.02, -s * 0.02, -0.07))], c, METAL))
    parts.append(m.cyl(0.036, 0.036, 0.72, (0, 0, 0.93), (0, 90, 0), "wood", MATTE, 0, 8))
    for s in (1, -1):
        parts.append(m.cyl(0.048, 0.048, 0.05, (s * 0.33, 0, 0.93), (0, 90, 0), "brass", METAL, 0, 8))
    parts.append(m.cyl(0.072, 0.072, 0.10, (0, 0, 0.93), c="brass", mat=METAL, n=8, bevel=0.012))
    parts.append(m.torus(0.105, 0.022, (0, 0, 1.225), (0, 90, 0), "brass", METAL, 0, 14, 5))
    vary(parts[1], 0.08, 4)
    rr = random.Random(6)
    parts[1].paint(mix(col(NAVY_L), col("rust"), 0.55), where=lambda ce, n: rr.random() < 0.16)
    for x, y, z, r in ((0.055, 0.10, 0.10, 0.032), (0.058, 0.17, 0.14, 0.024), (0.055, -0.25, 0.17, 0.030), (0.054, -0.02, 0.36, 0.024)):
        parts.append(m.lathe([(r, -0.012), (r * 0.55, r * 0.75), (r * 0.35, r * 0.60), (0, r * 0.45)], (x, y, z), (0, 90, 0), "papershade", MATTE, 0, 6))
    for p in parts:
        p.rotate(ry=-17).rotate(rz=-8).move(0.05, 0, -0.10)
    r_ = catmull([(-0.31, 0.03, 1.02), (-0.27, 0.16, 0.86), (-0.14, 0.30, 0.45), (0.0, 0.40, 0.10), (0.20, 0.46, 0.028), (0.34, 0.28, 0.028), (0.24, 0.10, 0.028), (0.40, -0.06, 0.028)], 4)
    rope(m, r_, 0.022, n=5)
    for i, (x, y, r) in enumerate(((0.10, -0.32, 0.12), (-0.12, 0.20, 0.13), (0.16, 0.12, 0.09), (-0.14, -0.20, 0.12))):
        boulder(m, (x, y, 0.0), r, 120 + i, ("rock", "rock_light")[i % 2], 0, 0.2, scale=(1, 1, 0.7))
    return m


@model
def prop_bench():
    m = start("prop_bench", 50)
    rr = random.Random(2)
    for s in (1, -1):  # iron sides
        y = s * 0.62
        sweep(m, catmull([(0.30, y, -0.05), (0.235, y, 0.10), (0.24, y, 0.30), (0.20, y, 0.43)], 3), rect(0.055, 0.05, 0.012), (0, 1, 0), c=NAVY, mat=METAL)
        sweep(m, catmull([(-0.32, y, -0.05), (-0.23, y, 0.14), (-0.20, y, 0.42), (-0.29, y, 0.70), (-0.38, y, 0.93)], 3), rect(0.055, 0.05, 0.012), (0, 1, 0), c=NAVY, mat=METAL)
        beam(m, (-0.21, y, 0.42), (0.25, y, 0.42), 0.055, 0.045, NAVY, METAL)
        sweep(m, catmull([(-0.25, y, 0.63), (-0.02, y, 0.68), (0.18, y, 0.64), (0.24, y, 0.52), (0.21, y, 0.43)], 3), rect(0.055, 0.045, 0.012), (0, 1, 0), c=NAVY, mat=METAL)
        m.ball(0.042, (-0.385, y, 0.95), "brass", METAL, 0, 1)
    for i, x in enumerate((-0.13, 0.02, 0.17)):
        m.box((0.135, 1.50, 0.045), (x, 0, 0.465 + (0.006 if i == 1 else 0)), c=tone("wood_light", 0.10, rr), bevel=0.012)
    for i, (x, z) in enumerate(((-0.255, 0.66), (-0.325, 0.83))):
        q = m.box((0.040, 1.50, 0.135), (0, 0, 0), c=tone("wood_light", 0.10, rr), bevel=0.012)
        q.rotate(ry=-21).move(x + 0.035, 0, z)
    # cushion, blanket over the back, thermos
    q = m.box((0.12, 0.36, 0.32), (0, 0, 0), c="coral", bevel=0.05)
    q.rotate(ry=-22, rx=6).move(-0.13, 0.46, 0.64)
    for i in range(5):
        y = -0.60 + i * 0.075
        cc = ("mustard", "paper", "sea", "paper", "mustard")[i]
        sweep(m, [(-0.128, y, 0.565), (-0.190, y, 0.72), (-0.262, y, 0.905), (-0.312, y, 0.930), (-0.362, y, 0.900), (-0.318, y, 0.72)], rect(0.016, 0.0745), (0, 1, 0), c=cc)
    m.lathe([(0, 0), (0.048, 0), (0.048, 0.17), (0.036, 0.19)], (0.06, -0.30, 0.494), c="sea", mat=GLOSS, n=10)
    m.lathe([(0.040, 0.185), (0.042, 0.245), (0.030, 0.255), (0, 0.255)], (0.06, -0.30, 0.494), c="paper", mat=GLOSS, n=10)
    return m


@model
def prop_buoy():
    m = start("prop_buoy", 51)
    parts = []
    b = m.lathe([(0.0, -0.22), (0.34, -0.20), (0.50, -0.06), (0.52, 0.10), (0.46, 0.22), (0.36, 0.26), (0.30, 0.52), (0.235, 0.78), (0.18, 0.98), (0, 0.98)], c="coral", mat=SATIN, n=14)
    b.paint("paper", where=lambda c, n: 0.36 < c.z < 0.70 and n.z < 0.9)
    b.paint(NAVY, where=lambda c, n: c.z < 0.08)
    parts.append(b)
    parts.append(m.torus(0.525, 0.045, (0, 0, 0.09), c=ROPE, mat=MATTE, n=16, m=5))
    parts.append(m.lathe([(0.16, 0.96), (0.235, 0.98), (0.235, 1.03), (0.16, 1.05), (0, 1.05)], c="brass", mat=METAL, n=12))
    for i in range(4):
        d = polar(1, 45 + 90 * i)
        parts.append(pipe(m, d * 0.20 + Vector((0, 0, 1.02)), d * 0.15 + Vector((0, 0, 1.40)), 0.017, None, "steel_dark", METAL, 0, 5))
        parts.append(m.torus(0.055, 0.014, polar(0.476, 90 * i, 0.235), (90, 0, 90 * i + 90), "brass", METAL, 0, 8, 4))
    parts.append(m.lathe([(0.075, 1.04), (0.105, 1.10), (0.105, 1.25), (0.05, 1.33), (0, 1.34)], c=WARM, mat=GLOSS, glow=0.85, n=10))
    parts.append(m.lathe([(0, 1.38), (0.20, 1.385), (0.21, 1.42), (0.10, 1.50), (0.03, 1.52), (0.03, 1.60), (0, 1.61)], c="coral", mat=SATIN, n=10))
    for p in parts:
        p.rotate(rx=7, ry=6)
    return m


# ---------------------------------------------------------------- clouds
def cloud(name, seed, balls, floor):
    """Round puffs, no buried faces, flattened below."""
    m = Model(name, seed)
    m.ao, m.ao_dist = 0.42, 0.22
    for i, (x, y, z, r) in enumerate(balls):
        o = Vector((x, y, z))
        if r > 0.40:
            p = m.ball(r, o, "white", MATTE, 0.15, 2, smooth=True)
        else:
            p = m.globe(r, o, "white", MATTE, 0.15, 12, 8, rot=(20 * i, 30 * i, 0))
        bury(m, p, [(b[:3], b[3]) for j, b in enumerate(balls) if j != i], 0.94)
    for v in m.bm.verts:
        if v.co.z < floor:
            v.co.z = floor + (v.co.z - floor) * 0.16
    a, b = m.size()
    mid, k = (a + b) / 2, 3.0 / (b.x - a.x)
    for v in m.bm.verts:
        v.co = (v.co - mid) * k
    m.bm.normal_update()
    a, b = m.size()
    low, rosy, high = col("#8F9BD2"), col("#DCCBE2"), col("#F2F0F8")

    def tint(co, n, c):
        t = 0.55 * (co.z - a.z) / (b.z - a.z) + 0.45 * (n.z * 0.5 + 0.5)
        return mix(low, rosy, max(0.0, min(1.0, t * 2.1))) if t < 0.476 else mix(rosy, high, min(1.0, (t - 0.476) * 2.6))
    m.vcol = tint
    return m


@model
def cloud_a():
    return cloud("cloud_a", 60, [(0.06, 0.0, 0.20, 0.62), (-0.60, 0.06, 0.02, 0.49), (0.70, -0.04, 0.00, 0.50), (-1.12, -0.02, -0.12, 0.34), (1.18, 0.05, -0.12, 0.33), (-0.26, -0.42, -0.10, 0.39), (0.38, -0.42, -0.10, 0.36),
                                 (0.26, 0.42, -0.06, 0.42), (-0.40, 0.40, -0.08, 0.37), (-0.36, 0.0, 0.44, 0.37), (0.46, 0.04, 0.40, 0.33)], -0.24)


@model
def cloud_b():
    return cloud("cloud_b", 61, [(-0.46, 0.0, 0.20, 0.60), (0.24, 0.05, 0.04, 0.50), (0.84, -0.04, -0.06, 0.40), (1.30, 0.03, -0.14, 0.28), (-1.08, -0.04, -0.04, 0.42), (-0.62, -0.42, -0.10, 0.38), (0.04, -0.40, -0.12, 0.36),
                                 (-0.22, 0.42, -0.08, 0.40), (0.56, 0.34, -0.12, 0.33), (-0.62, 0.05, 0.62, 0.36), (0.60, -0.32, -0.14, 0.28)], -0.24)


# ---------------------------------------------------------------- the moon sheep
@model
def critter():
    m = start("critter", 70, 0.22, 0.55)
    rr = random.Random(4)
    skin, skin_l = "#4B4368", "#6E639A"
    o, R = Vector((-0.03, 0, 0.275)), Vector((0.185, 0.165, 0.150))
    m.ball(1.0, o, "suit", MATTE, 0, 2, tuple(R))
    puffs = []
    n = 30
    for i in range(n):  # wool: puffs spread evenly over the body
        z = 1 - 2 * (i + 0.5) / n
        a = i * 137.5
        d = Vector((math.sqrt(1 - z * z) * math.cos(math.radians(a)), math.sqrt(1 - z * z) * math.sin(math.radians(a)), z))
        p = o + Vector((d.x * R.x, d.y * R.y, d.z * R.z)) * 0.98
        if d.x > 0.80 and abs(d.z) < 0.6:
            continue  # room for the face
        puffs.append((p, rr.uniform(0.074, 0.092)))
    puffs += [(Vector((-0.245, 0, 0.30)), 0.050), (Vector((0.125, 0.0, 0.452)), 0.050), (Vector((0.165, 0.040, 0.440)), 0.038), (Vector((0.160, -0.042, 0.438)), 0.040)]
    for i, (p, r) in enumerate(puffs):
        q = m.ball(r, p, "suit", MATTE, 0, 1, (1, 1, 1), (37 * i, 61 * i, 0))
        base = shade(col("suit"), rr.uniform(0.93, 1.05))
        q.paint(lambda ce, nn: shade(base, 0.90 + 0.13 * max(0.0, nn.z)))
        bury(m, q, [(o, R)] + [b for j, b in enumerate(puffs) if j != i], 0.90)
    # legs
    for x, y, a in ((0.085, 0.085, 8), (0.085, -0.085, 8), (-0.125, 0.085, -8), (-0.125, -0.085, -8)):
        m.lathe([(0.030, 0.0), (0.034, 0.045), (0.028, 0.17)], (x + a * 0.001, y, -0.01), c=skin, mat=SATIN, n=7)
        m.lathe([(0, -0.016), (0.036, -0.016), (0.036, 0.022), (0.028, 0.028)], (x + a * 0.001 + 0.004, y, 0.0), c="ink", mat=GLOSS, n=7)
    # head: long silly face
    h = Vector((0.200, 0, 0.325))
    m.ball(1.0, h, skin, SATIN, 0, 2, (0.088, 0.082, 0.105), (0, 14, 0))
    m.ball(1.0, h + Vector((0.052, 0, -0.050)), skin_l, SATIN, 0, 2, (0.062, 0.066, 0.050), (0, 10, 0))
    for s in (1, -1):
        m.ball(0.0085, h + Vector((0.107, s * 0.022, -0.036)), "ink", GLOSS, 0, 0)
        # ears stick out sideways
        e = h + Vector((-0.012, s * 0.070, 0.038))
        m.hull([e + Vector(q) for q in ((0.014, 0, 0.018), (0.014, 0, -0.016), (-0.012, 0, 0.0), (0.018, s * 0.062, 0.022), (0.014, s * 0.062, -0.030), (-0.010, s * 0.060, -0.004), (0.008, s * 0.108, -0.030))], skin, SATIN)
        m.hull([e + Vector(q) for q in ((0.0185, s * 0.012, 0.010), (0.0175, s * 0.012, -0.010), (0.0225, s * 0.056, 0.012), (0.0190, s * 0.056, -0.021), (0.0150, s * 0.088, -0.022), (0.004, s * 0.05, -0.002))], "rose", MATTE)
        # eyes that do not agree on where to look
        w = h + Vector((0.062, s * 0.040, 0.046))
        r = 0.040 if s > 0 else 0.034
        m.globe(r, w, "white", GLOSS, 0.12, 12, 8)
        look = Vector((0.86, 0.36, 0.30) if s > 0 else (0.92, 0.10, -0.32)).normalized()
        m.lathe([(r * 0.50, -r * 0.14), (r * 0.40, r * 0.02), (0, r * 0.07)], w + look * r * 0.94, aim_z(look), "ink", GLOSS, 0, 8)
        # feelers
        f0 = h + Vector((-0.005, s * 0.028, 0.115))
        f1 = f0 + Vector((0.030, s * 0.030, 0.085))
        pipe(m, f0 - Vector((0, 0, 0.03)), f1, 0.0065, 0.005, skin, SATIN, 0, 4)
        m.ball(0.019, f1 + Vector((0.003, s * 0.003, 0.012)), "stardust", GLOSS, 0.9, 1)
    # tongue out
    t = sweep(m, [h + Vector(q) for q in ((0.088, -0.012, -0.076), (0.112, -0.014, -0.082), (0.119, -0.016, -0.104))], rect(0.032, 0.010), (0, 1, 0) if False else UP, c="rose", mat=GLOSS)
    # little brass bell on a coral collar
    m.torus(0.080, 0.013, (0.140, 0, 0.268), (0, 58, 0), "coral", SATIN, 0, 14, 5)
    m.lathe([(0, -0.030), (0.025, -0.024), (0.022, -0.004), (0.010, 0.008), (0, 0.010)], (0.196, 0, 0.196), c="brass", mat=METAL, n=8)
    return m


# ---------------------------------------------------------------- sheets
VIEW, BACK, LOW = (1.0, -0.62, 0.55), (-1.0, 0.72, 0.42), (1.0, -0.55, 0.22)
NATURE = ["rock_a", "rock_b", "rock_c", "crystal_a", "crystal_b", "icicle_a", "grass_a", "grass_b", "flower_a", "flower_b", "flower_c", "bush_a",
          "tree_pine", "tree_round", "tree_palm", "mushroom_a", "coral_a", "coral_b"]
PROPS = ["prop_deckchair", "prop_campfire", "prop_barrel", "prop_crate", "prop_sign", "prop_flag", "prop_mailbox", "prop_lantern", "prop_bollard", "prop_anchor", "prop_bench", "prop_buoy"]
OTHER = ["cloud_a", "cloud_b", "critter"]
SHEETS = {
    "nature": lambda: sheet("home_nature.png", NATURE, 6, 380, VIEW),
    "nature_back": lambda: sheet("home_nature_back.png", NATURE, 6, 380, BACK),
    "props": lambda: sheet("home_props.png", PROPS, 4, 500, VIEW),
    "props_back": lambda: sheet("home_props_back.png", PROPS, 4, 500, BACK),
    "clouds": lambda: sheet("home_clouds_critter.png", OTHER, 3, 700, LOW),
    "clouds_back": lambda: sheet("home_clouds_critter_back.png", OTHER, 3, 700, BACK),
}

if __name__ == "__main__":
    run(MODELS, SHEETS, {}, None)
