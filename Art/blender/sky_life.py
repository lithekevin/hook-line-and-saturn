"""Life class: Moon Jelly, Void Manta, Star Whale, Colossal Tardigrade, World Turtle."""
from sky_common import *


# ---------------------------------------------------------------- creature parts
def fin(m, pts, chord, thick, u=(1, 0, 0), n=8, c="sea", mat=SATIN, glow=0.05, smooth=True, p=2.0):
    """Flat fin along a path. chord and thick are half sizes per point, u is the direction of the chord."""
    pts = [Vector(q) for q in pts]
    rings = []
    for i, q in enumerate(pts):
        t = (pts[min(i + 1, len(pts) - 1)] - pts[max(0, i - 1)]).normalized()
        a = Vector(u) - t * Vector(u).dot(t)
        a.normalize()
        rings.append(oval(q, a, t.cross(a), chord[i], thick[i], n, p))
    return m.loft(rings, c, mat, glow, smooth)


def bead(m, pos, n, r, c="#231F3A", up=(0, 0, 1), glow=0.0):
    """Shiny black button eye with a highlight."""
    ball = m.ball(r, c=c, sub=1, scale=(1, 1, 0.62), mat=GLOSS, smooth=True, glow=glow)
    s = m.ball(r * 0.34, (r * 0.36, -r * 0.30, r * 0.44), c="white", sub=0, scale=(1, 1, 0.6), glow=0.9)
    s2 = m.ball(r * 0.16, (-r * 0.34, r * 0.32, r * 0.48), c="white", sub=0, scale=(1, 1, 0.6), glow=0.7)
    return m.aim(m.join(ball, s, s2), pos, n, up)


# ---------------------------------------------------------------- species
@model
def sky_jelly():
    m = Sky("sky_jelly")
    r = random.Random(3)
    n = 32
    prof = [(0.0, 0.10), (0.36, 0.08), (0.62, 0.0), (0.76, -0.10), (0.84, -0.16), (0.885, -0.06), (0.885, 0.10), (0.82, 0.30), (0.68, 0.50), (0.48, 0.645), (0.25, 0.725), (0.0, 0.75)]
    bell = m.lathe(prof, n=n, mat=GLOSS, glow=0.24, smooth=True)

    def frill(c):
        a = math.atan2(c.y, c.x)
        q = math.hypot(c.x, c.y)
        k = smooth(0.30, -0.16, c.z) if q > 0.7 else 0.0
        w = math.cos(a * 8)
        return Vector((c.x * (1 + 0.05 * k * w), c.y * (1 + 0.05 * k * w), c.z - 0.10 * k * (0.5 + 0.5 * w)))
    bell.displace(frill)

    def skin_c(c, nn):
        a = math.atan2(c.y, c.x)
        if math.hypot(c.x, c.y) < 0.80 and c.z < 0.12:
            return "#8A5FD0"
        base = ramp([(-0.26, "#6FF0F5"), (-0.08, "#8CC8FF"), (0.12, "#B79BFA"), (0.42, "#E6A2F5"), (0.72, "#FFC9EC")], c.z)
        return shade(base, 1.0 + 0.10 * math.cos(a * 16) * smooth(0.65, 0.2, c.z))
    m.vpaint(bell, skin_c)
    skin = Skin(m)
    # the four-leaf clover every moon jelly wears
    for k in range(4):
        d = polar(66, 45 + 90 * k)
        at, nn = skin.outer(d, (0, 0, 0.02))
        t = m.torus(0.125, 0.026, c="#FF6FC4", n=10, m=4, glow=0.75, arc=300)
        t.scale(1.15, 0.9, 0.8).rotate(0, 0, 30)
        m.aim(t, at + nn * 0.002, nn, (-d.x, -d.y, 0))
    # face
    for s in (-1, 1):
        at, nn = skin.outer(polar(7, 20 * s), (0, 0, 0.0))
        bead(m, at, nn, 0.082, c="#34265E")
        at, nn = skin.outer(polar(-1, 34 * s), (0, 0, 0.0))
        spot(m, at, nn, 0.055, "#FF8FC0", 0.55, 8, 0.008)
    trace(m, [skin.outer(polar(-1.5 + 4 * t * t, 7 * t)) for t in (-1, -0.5, 0, 0.5, 1)], 0.013, "#34265E", 0.0, 0.010)
    # frilly arms in the middle
    for k in range(4):
        a0 = math.radians(20 + 90 * k)
        steps, co, f = 10, [], []
        for i in range(steps):
            t = i / (steps - 1)
            q = 0.20 + 0.10 * math.sin(t * 5 + k)
            c = Vector((q * math.cos(a0 + t * 0.7), q * math.sin(a0 + t * 0.7), 0.06 - 1.12 * t))
            w = 0.160 * (1 - t) ** 0.6 * (1 + 0.28 * (1 if i % 2 else -1)) + 0.01
            side = Vector((-math.sin(a0 + t * 2.0), math.cos(a0 + t * 2.0), 0))
            out = Vector((math.cos(a0 + t * 2.0), math.sin(a0 + t * 2.0), 0)) * 0.045 * (1 if i % 2 else -1)
            co += [c - side * w, c + out, c + side * w]
            if i:
                b, d = 3 * i - 3, 3 * i
                f += [(b, b + 1, d + 1, d), (b + 1, b + 2, d + 2, d + 1), (d, d + 1, b + 1, b), (d + 1, d + 2, b + 2, b + 1)]
        p = m.raw(co, f, "#FFB3E6", SATIN, 0.32)
        p.paint(lambda ce, nn: shade(ramp([(-1.1, "#FFE3F6"), (-0.4, "#FFA9E0"), (0.1, "#C77BE8")], ce.z), r.uniform(0.94, 1.08)))
    # tentacles
    k = 14
    for i in range(k):
        a = TAU * (i + 0.5) / k
        L = r.uniform(0.75, 1.10)
        ph = r.uniform(0, 6)
        pts = []
        for j in range(8):
            t = j / 7
            q = 0.80 - 0.12 * t + 0.07 * math.sin(ph + t * 6.5) * t ** 0.5
            b = a + 0.10 * math.sin(ph * 2 + t * 5.0) * t ** 0.5
            pts.append((q * math.cos(b), q * math.sin(b), -0.12 - L * t))
        p = m.tube(pts, [lerp(0.040, 0.013, j / 7) for j in range(8)], c="#7FEAF5", n=4, glow=0.40, smooth=True)
        m.vpaint(p, lambda c, nn: ramp([(-1.2, "#D9FBFF"), (-0.5, "#7FE6F7"), (-0.12, "#6FB4FF")], c.z))
    m.ao = 0.25
    m.all().rotate(0, 13, 0)
    m.wrap()


@model
def sky_manta():
    m = Sky("sky_manta")
    r = random.Random(8)
    # planform by distance from the middle: leading edge, trailing edge, half thickness, height
    plan = [(0.0, 0.50, -0.50, 0.150, 0.0), (0.10, 0.49, -0.50, 0.148, 0.0), (0.20, 0.455, -0.44, 0.125, 0.004), (0.34, 0.385, -0.33, 0.092, 0.03), (0.52, 0.27, -0.27, 0.060, 0.10),
            (0.72, 0.10, -0.25, 0.036, 0.21), (0.90, -0.10, -0.29, 0.020, 0.33), (1.02, -0.27, -0.36, 0.010, 0.40), (1.10, -0.40, -0.44, 0.004, 0.42)]
    span = [0.0, 0.10, 0.20, 0.31, 0.43, 0.56, 0.69, 0.81, 0.92, 1.02, 1.10]
    ys = [-s for s in reversed(span[1:])] + span
    nc = 8
    rings = []
    for y in ys:
        le, te, th, z = lerp_table(plan, abs(y))
        top, bot = [], []
        for i in range(nc + 1):
            u = (1 - math.cos(math.pi * i / nc)) / 2
            x = lerp(le, te, u)
            h = th * (math.sin(math.pi * min(1.0, u * 1.06) ** 0.72) ** 0.75 if 0 < i < nc else 0.0)
            top.append(Vector((x, y, z + h)))
            bot.append(Vector((x, y, z - h * 0.72)))
        rings.append(bot[1:-1] + list(reversed(top)))      # counter-clockwise seen from +Y
    body = m.loft(rings, "#5A5CC8", SATIN, 0.10, True)

    def tone(c, n):
        s = abs(c.y)
        le, te, th, z = lerp_table(plan, s)
        edge = min(le - c.x, c.x - te) / max(0.05, le - te)
        if n.z < -0.05:
            return mix("#F3ECFF", "#B9B0F2", smooth(0.45, 1.05, s) * 0.8)
        k = ramp([(0.0, "#4A4BB8"), (0.45, "#5F62D6"), (0.85, "#8A7BF0"), (1.10, "#B9A8FF")], s)
        return mix("#A9D8FF", k, smooth(0.0, 0.10, edge))
    m.vpaint(body, tone)
    # head paddles
    for s in (-1, 1):
        p = fin(m, [(0.42, 0.175 * s, -0.01), (0.56, 0.205 * s, -0.02), (0.68, 0.185 * s, -0.05), (0.76, 0.135 * s, -0.09)], [0.070, 0.064, 0.050, 0.020], [0.040, 0.034, 0.026, 0.012],
                (0, 0.3 * s, 1), 7, "#6E70E0", glow=0.10)
        m.vpaint(p, lambda c, n: mix("#6E70E0", "#D6CCFF", smooth(0.50, 0.76, c.x)))
    skin = Skin(m)
    for s in (-1, 1):
        at, n = skin.outer((0.36, 0.30 * s, 0.10))
        m.eye(at - n * 0.018, unit(0.55, s * 0.85, 0.30), 0.066, (0.05, 0.0), size=0.60, sub=1, glow=0.25)
    # wide polite mouth
    trace(m, [skin.cast((2, y, -0.035 - 0.02 * (y / 0.15) ** 2 * -1), (-1, 0, 0)) for y in (-0.15, -0.10, -0.05, 0, 0.05, 0.10, 0.15)], 0.014, "#2B2560", 0.0, 0.006)
    for s in (-1, 1):   # gills
        for k in range(4):
            q = [skin.cast((0.22 - 0.075 * k + 0.02 * t, s * (0.10 + 0.10 * t), -2), (0, 0, 1)) for t in (0.0, 0.5, 1.0)]
            trace(m, q, 0.012, "#8D7BD0", 0.05, 0.006)
    # its own night sky, on both sides
    stars = [(0.30, 0.05), (0.18, -0.10), (0.05, 0.12), (-0.10, -0.03), (-0.26, 0.10), (0.20, 0.26), (0.08, 0.38), (-0.05, 0.27), (-0.12, 0.46), (0.10, 0.56), (-0.02, 0.66), (-0.16, 0.62),
             (-0.10, 0.80), (-0.22, 0.90), (0.22, -0.24), (0.02, -0.32), (0.14, -0.45), (-0.14, -0.40), (-0.04, -0.56), (-0.18, -0.68), (0.03, -0.72), (-0.16, -0.86), (-0.30, -0.24), (-0.30, 0.28),
             (-0.27, -0.97), (-0.30, 1.0)]
    for i, (x, y) in enumerate(stars):
        at, n = skin.cast((x, y, 2), (0, 0, -1))
        q = r.uniform(0.020, 0.040)
        c = ("#FFF6C8", "#9FF3FF", "#FFFFFF", "#FFC6F0")[i % 4]
        if i % 4 == 0:
            m.spark(at + n * 0.004, n, q * 1.9, c, 1.0, 4, 0.34, up=(1, 0, 0))
        else:
            spot(m, at, n, q, c, 1.0)
    for x, y in ((0.12, 0.30), (-0.10, 0.44), (0.02, 0.62), (-0.18, 0.80), (0.12, -0.34), (-0.10, -0.48), (0.0, -0.66), (-0.20, -0.84)):
        at, n = skin.cast((x, y, -2), (0, 0, 1))
        spot(m, at, n, r.uniform(0.022, 0.034), "#8E7BE8", 0.5)
    # tail
    pts = bezier((-0.46, 0, 0.0), (-0.85, 0.02, 0.02), (-1.05, 0.22, 0.18), (-1.42, 0.02, 0.26), 10)
    tail = m.tube(pts, [0.050, 0.040, 0.033, 0.028, 0.024, 0.020, 0.018, 0.016, 0.014, 0.010], c="#5A5CC8", n=6, glow=0.10, smooth=True, mat=SATIN)
    m.vpaint(tail, lambda c, n: ramp([(-1.42, "#CFC4FF"), (-0.9, "#7F7BEA"), (-0.5, "#5254C2")], c.x))
    m.crystal(pts[-1] - Vector((-0.02, 0, 0)), pts[-1] - pts[-2], 0.042, 0.15, "#9FF3FF", n=4, tip=0.6, glow=1.0)
    fin(m, [(-0.40, 0, 0.04), (-0.47, 0, 0.13), (-0.53, 0, 0.19)], [0.07, 0.045, 0.01], [0.018, 0.012, 0.004], (1, 0, 0), 6, "#8A7BF0", glow=0.10)
    m.ao = 0.4
    m.all().rotate(12, -8, 0)
    m.wrap()


@model
def sky_whale():
    m = Sky("sky_whale")
    # x, height of the middle, half width, half height above, half height below
    rows = [(-1.06, 0.330, 0.045, 0.040, 0.040), (-0.92, 0.245, 0.075, 0.085, 0.075), (-0.70, 0.135, 0.145, 0.165, 0.130), (-0.42, 0.045, 0.265, 0.270, 0.225), (-0.10, 0.0, 0.385, 0.375, 0.345),
            (0.24, -0.015, 0.450, 0.430, 0.410), (0.56, -0.02, 0.430, 0.400, 0.395), (0.82, -0.03, 0.330, 0.295, 0.310), (0.97, -0.045, 0.190, 0.165, 0.190), (1.03, -0.05, 0.075, 0.065, 0.075)]
    xs = [-1.06, -0.95, -0.80, -0.62, -0.42, -0.20, 0.04, 0.28, 0.50, 0.69, 0.84, 0.94, 1.00, 1.03]
    rings = []
    for x in xs:
        zc, w, up, dn = lerp_table(rows, x)
        rings.append(oval((x, 0, zc), Y, Z, w, up, 20, 2.15, 0.0, dn))
    body = m.loft(rings, "#4E8FE0", SATIN, 0.07, True)
    back, side, belly = "#3F74D6", "#62A6EE", "#FFF3DC"

    def line_z(x):
        """Height of the mouth line and, further back, of the belly's edge."""
        return ramp_f([(-0.95, 0.16), (-0.5, -0.10), (0.0, -0.17), (0.35, -0.10), (0.52, 0.0), (0.75, -0.06), (1.03, -0.07)], x)

    def ramp_f(st, x):
        return lerp_table([(a, b) for a, b in st], x)[0]

    def tone(c, n):
        z = line_z(c.x)
        return mix(belly, mix(side, back, smooth(0.0, 0.34, c.z)), smooth(-0.035, 0.03, c.z - z))
    m.vpaint(body, tone)
    skin = Skin(m)
    for s in (-1, 1):
        # smile
        q = [skin.cast((x, 3 * s, line_z(x) + dz), (0, -s, 0)) for x, dz in ((0.46, 0.055), (0.50, 0.015), (0.56, -0.004), (0.64, 0.0), (0.72, 0.0), (0.80, 0.0), (0.88, 0.0), (0.95, 0.0))]
        q += [skin.cast((3, y * s, line_z(1.0)), (-1, 0, 0)) for y in (0.170, 0.135, 0.100, 0.066, 0.033, 0.0)]
        trace(m, q if s < 0 else list(reversed(q)), 0.013, "#24407F", 0.0, 0.006)
        at, n = skin.cast((0.47, 3 * s, 0.115), (0, -s, 0))
        m.eye(at - n * 0.018, unit(0.45, s, 0.12), 0.066, (0.03, 0.10 * s), size=0.66, sub=1, glow=0.25)
        at, n = skin.cast((0.38, 3 * s, 0.01), (0, -s, 0))
        spot(m, at, n, 0.052, "#FF9FB4", 0.25, 8, 0.006)
        # flippers in mid-stroke
        a = fin(m, [(0.30, 0.36 * s, -0.20), (0.22, 0.54 * s, -0.27), (0.10, 0.74 * s, -0.26), (-0.02, 0.90 * s, -0.18), (-0.07, 0.96 * s, -0.13)], [0.135, 0.150, 0.130, 0.080, 0.02],
                [0.050, 0.040, 0.030, 0.020, 0.008], (1, 0.25 * s, 0.1), 8, side, glow=0.07)
        m.vpaint(a, lambda c, n: mix(belly if n.z < -0.2 else back, "#A9D4FF", smooth(0.45, 0.95, abs(c.y)) * 0.8))
        # flukes
        b = fin(m, [(-1.03, 0.0, 0.33), (-1.10, 0.13 * s, 0.37), (-1.17, 0.29 * s, 0.43), (-1.27, 0.43 * s, 0.47), (-1.35, 0.50 * s, 0.48)], [0.095, 0.165, 0.155, 0.095, 0.015],
                [0.040, 0.036, 0.028, 0.018, 0.006], (1, -0.2 * s, -0.2), 8, side, glow=0.07)
        m.vpaint(b, lambda c, n: mix(back, "#A9D4FF", smooth(0.10, 0.50, abs(c.y))))
    fin(m, [(-0.36, 0, 0.27), (-0.44, 0, 0.36), (-0.53, 0, 0.42)], [0.13, 0.075, 0.015], [0.035, 0.024, 0.008], (1, 0, 0), 8, "#5B9BEA", glow=0.07)
    # belly grooves
    for y in (-0.27, -0.165, -0.055, 0.055, 0.165, 0.27):
        x1 = 0.88 - 1.1 * y * y
        q = [skin.cast((lerp(-0.10 - 0.6 * y * y, x1, t / 6), y * (1 - 0.25 * (t / 6) ** 3), -3), (0, 0, 1)) for t in range(7)]
        trace(m, list(reversed(q)), 0.010, "#D9BE9E", 0.05, 0.005)
    # constellations: a fish hook on each flank, what else, and a dipper on the back
    hook = [(0.12, 0.27), (0.02, 0.19), (-0.08, 0.08), (-0.20, 0.0), (-0.36, 0.01), (-0.46, 0.09), (-0.42, 0.18)]
    glow = "#FFF3B5"

    def sew(hits, cast):
        for i, (at, n) in enumerate(hits):
            big = i in (0, len(hits) - 1) or i == 3
            if big:
                m.spark(at + n * 0.012, n, 0.058, glow, 1.0, 4, 0.36)
            else:
                spot(m, at + n * 0.004, n, 0.026, glow)
        for (a, _), (b, _) in zip(hits, hits[1:]):
            trace(m, [h for h in (cast(a.lerp(b, t)) for t in (0.12, 0.5, 0.88)) if h], 0.0055, "#BFE6FF", 0.8, 0.007)
    for s in (-1, 1):
        pts = hook if s > 0 else list(reversed(hook))
        sew([skin.cast((x, 3 * s, z), (0, -s, 0)) for x, z in pts], lambda q, s=s: skin.cast((q.x, 3 * s, q.z), (0, -s, 0)))
    dip = [(0.62, 0.10), (0.50, -0.05), (0.34, -0.08), (0.20, 0.03), (0.02, 0.05), (-0.04, -0.10), (0.16, -0.17)]
    sew([skin.cast((x, y, 3), (0, 0, -1)) for x, y in dip], lambda q: skin.cast((q.x, q.y, 3), (0, 0, -1)))
    # it breathes out stars
    at, n = skin.cast((0.40, 0.0, 3), (0, 0, -1))
    for s in (-1, 1):
        q = bezier(at - n * 0.02, at + Vector((0.0, 0.02 * s, 0.20)), at + Vector((-0.02, 0.13 * s, 0.33)), at + Vector((-0.04, 0.24 * s, 0.20)), 7)
        m.tube(q, [0.030, 0.030, 0.028, 0.027, 0.026, 0.022, 0.010], c="#BFF0FF", n=5, glow=0.65, smooth=True)
        m.ball(0.036, q[-1] + Vector((0, 0.01 * s, -0.055)), c="#FFF3B5", sub=0, glow=1.0)
    for x, y in ((0.93, 0.10), (0.90, 0.02), (0.95, -0.06), (0.86, -0.12)):   # barnacles
        h = skin.cast((x, y, -3), (0, 0, 1))
        m.dome(h[0], h[1], 0.026, 0.024, c="#F2E2C4", sides=6, sink=0)
    m.ao = 0.4
    m.all().rotate(7, -11, 0)
    m.wrap()


@model
def sky_tardigrade():
    m = Sky("sky_tardigrade")
    r = random.Random(2)
    skin_t, fold, belly = "#FFC29C", "#E98F70", "#FFEBD2"
    # five plump segments, one loft: every segment is a bump of the radius
    segs = [(-0.80, -0.50, 0.36), (-0.50, -0.14, 0.445), (-0.14, 0.23, 0.465), (0.23, 0.57, 0.430), (0.57, 0.86, 0.335)]
    n = 18
    rings, depth = [[Vector((-0.93, 0, -0.04))]], [0.0]
    for i, (a, b, q) in enumerate(segs):
        for t in (0.0, 0.18, 0.5, 0.82) if i else (0.12, 0.35, 0.6, 0.85):
            k = math.sin(math.pi * lerp(0.13, 0.87, t)) ** 0.55
            x = lerp(a, b, t)
            z = 0.05 * math.sin((x + 0.8) * 2.0) - 0.02
            w = q * (0.80 + 0.20 * k) if t else q * 0.845
            if i == 0:
                w *= (0.55, 0.82, 0.97, 1.0)[(0.12, 0.35, 0.6, 0.85).index(t)]
            rings.append(oval((x, 0, z), Y, Z, w, w * 1.0, n, 2.0, 0.0, w * 0.90))
            depth.append(1.0 if t == 0 else (0.35 if t in (0.18, 0.82) else 0.0))
    rings.append(oval((0.86, 0, 0.0), Y, Z, 0.25, 0.25, n, 2.0, 0.0, 0.235))
    rings.append(oval((0.95, 0, -0.01), Y, Z, 0.165, 0.165, n, 2.0, 0.0, 0.16))
    depth += [0.25, 0.5]
    body = m.loft(rings, skin_t, SATIN, 0.09, True, caps=(False, True))
    flat = [d for ring, d in zip(rings, depth) for _ in ring]
    for v, d in zip(body.verts, flat):
        c = mix(belly, skin_t, smooth(-0.30, -0.02, v.co.z))
        spots = smooth(0.10, 0.32, fbm(v.co, 2.6, 5.0, 2)) * smooth(-0.05, 0.25, v.co.z)
        c = mix(c, "#F29C74", 0.55 * spots)
        v[m.lvc], v[m.lvf] = Vector(mix(c, fold, d * 0.75)), 1.0
    # snout: a soft round tube with a surprised mouth
    snout = m.lathe([(0.165, 0.90), (0.150, 1.0), (0.150, 1.06), (0.128, 1.095), (0.085, 1.09), (0.070, 1.05), (0.0, 1.03)], n=14, smooth=True, mat=SATIN, glow=0.06)
    m.vpaint(snout, lambda c, nn: "#7A3A48" if math.hypot(c.x, c.y) < 0.075 else ("#FFC9B0" if c.z > 1.05 else mix(skin_t, "#F9A38C", smooth(0.95, 1.05, c.z))))
    snout.displace(lambda c: Vector((c.z, c.x, c.y - 0.01)))
    skin = Skin(m)
    for s in (-1, 1):
        at, nn = skin.outer((0.62, 0.40 * s, 0.24), (0.62, 0, 0))
        at, nn = skin.cast((0.80, 2 * s, 0.13), (0, -s, 0))
        bead(m, at - nn * 0.008, unit(0.75, s, 0.35), 0.064)
        at, nn = skin.cast((0.80, 2 * s, -0.035), (0, -s, 0))
        spot(m, at, nn, 0.050, "#FF8E8E", 0.25, 8, 0.006)
    # eight stubby legs
    legs = [(0.42, 0.33, -0.26, (0.35, 0.80, -0.75)), (0.05, 0.36, -0.28, (0.05, 0.85, -0.75)), (-0.32, 0.34, -0.27, (-0.22, 0.85, -0.70)), (-0.72, 0.17, -0.14, (-0.90, 0.55, -0.45))]
    for i, (x, y, z, d) in enumerate(legs):
        for s in (-1, 1):
            d2 = unit(d[0] + r.uniform(-0.12, 0.12), d[1] * s, d[2] + r.uniform(-0.10, 0.10))
            a = Vector((x, y * s, z)) - d2 * 0.06
            L = 0.36 if i < 3 else 0.33
            pts = [a, a + d2 * L * 0.40, a + d2 * L * 0.78 + Vector((0, 0, -0.01)), a + d2 * L * 1.0 + Vector((0, 0, -0.025))]
            leg = m.tube(pts, [0.155, 0.140, 0.120, 0.075], c=skin_t, n=9, smooth=True, mat=SATIN, glow=0.06)
            m.vpaint(leg, lambda c, nn, a=a: mix(skin_t, "#FFD2AE", smooth(0.10, 0.36, (c - a).length)))
            foot, t = pts[-1], d2.cross(Vector((1, 0, 0.2))).normalized()
            for k in (-1, 0, 1):
                side = d2.cross(t).normalized()
                e = (d2 + side * 0.55 * k).normalized()
                claw = m.lathe([(0.030, 0.0), (0.021, 0.055), (0.0, 0.125)], c="#FFF6DC", n=4, glow=0.15)
                m.aim(claw, foot + side * 0.040 * k - d2 * 0.012, e)
    # segment warts, because it is a colossal one
    for x, y in ((-0.33, 0.12), (-0.30, -0.16), (0.05, 0.15), (0.03, -0.12), (0.40, 0.10), (0.41, -0.13), (-0.62, 0.0)):
        at, nn = skin.cast((x, y, 2), (0, 0, -1))
        m.dome(at, nn, 0.042, 0.020, c="#FFD0A8", sides=7, sink=0)
    m.ao = 0.5
    m.all().rotate(0, -10, 0)
    m.wrap()


@model
def sky_turtle():
    m = Sky("sky_turtle")
    r = random.Random(19)
    hide, light, dark = "#62C9A2", "#BFF2D4", "#3F9F85"
    # shell: rim plates, big scutes, and a hollow in which the little world sits
    n = 20
    prof = [(0.0, -0.18), (0.50, -0.16), (0.80, -0.08), (0.95, 0.0), (0.93, 0.08), (0.80, 0.26), (0.61, 0.40), (0.45, 0.47), (0.40, 0.44), (0.0, 0.40)]
    shell = m.lathe(prof, n=n, mat=SATIN, glow=0.05)
    shell.scale(1.0, 0.86, 1.0)

    def plates(ce, nn):
        a = (math.atan2(ce.y / 0.86, ce.x) % TAU) / TAU * n
        k = int(a)
        if ce.z < 0.0 and nn.z < 0:
            q = math.hypot(ce.x, ce.y / 0.86)
            if q < 0.45:
                return ("#FFF0CF", "#FFDFAC")[(k // 5) % 2]
            if q < 0.75:
                return ("#FFDDA6", "#FFEBC6")[((k + 2) // 5) % 2]
            return "#F0AC5C" if k % 2 else "#FFD08A"
        q = math.hypot(ce.x, ce.y / 0.86)
        if q > 0.85:
            return "#F0AC5C" if k % 2 else "#FFD08A"
        if q < 0.44:
            return "#FFD9A0"
        if q > 0.68:
            return ("#B86A42", "#CE7F4E")[(k // 2) % 2]
        if q > 0.52:
            return ("#DB9159", "#C27748")[(k // 2) % 2]
        return "#F0B070"
    shell.paint(plates, glow=lambda ce, nn: 0.14 if nn.z < -0.3 else 0.06)
    # the world on top
    R, at = 0.47, Vector((0.0, 0, 0.66))
    o = Orb(5)
    hgt = lambda d: 0.60 * fbm(d, 1.05, 41.7, 2) + 0.02
    o.base = lambda d: 1.0 + (0.045 + 0.10 * max(0.0, hgt(d) - 0.10) + 1.5 * max(0.0, hgt(d) - 0.25) if hgt(d) > 0 else 0.0)
    o.fill(0.205)
    world = o.build(m, R, glow=0.08)

    def geo(ce, nn):
        h = hgt(ce.normalized())
        if h < 0.0:
            return shade(mix("#2F8FDC", "#5CC8F2", smooth(-0.18, 0.0, h)), r.uniform(0.96, 1.05))
        if h > 0.34:
            return "#FFFFFF"
        return shade(mix("#9BE26A", "#4DB25A", smooth(0.02, 0.24, h)), r.uniform(0.96, 1.06))
    world.paint(geo)
    world.move(*at)
    skin = Skin(m, [world])
    # somebody else's lighthouse goes where it can be seen in profile
    spot_on = unit(0.05, 0.34, 0.94)
    light_d = max((q for q in fibonacci(500) if 0.05 < hgt(q) < 0.27), key=lambda q: q.dot(spot_on))
    trees = 0
    tries = 0
    while trees < 16 and tries < 600:
        tries += 1
        d = rand_dir(r)
        if d.z < -0.25 or not 0.05 < hgt(d) < 0.27 or d.angle(light_d) < 0.42:
            continue
        hit = skin.outer(d, at)
        up = (hit[1] + d * 2).normalized()
        s = r.uniform(1.0, 1.45)
        if trees % 3 == 0:
            m.aim(m.lathe([(0.012, 0.0), (0.012, 0.06)], c="#8A5A3C", n=4), hit[0] - up * 0.01, up)
            b = m.ball(0.048 * s, sub=0, c="#A5E05F", glow=0.06)
            b.move(*(hit[0] + up * (0.05 + 0.04 * s)))
        else:
            m.aim(m.lathe([(0.0, 0.02), (0.052 * s, 0.02), (0.0, 0.17 * s)], c="#2F9A52", n=5, glow=0.06), hit[0] - up * 0.01, up)
        trees += 1
    d = light_d
    hit = skin.outer(d, at)
    up = (hit[1] + d * 3).normalized()
    tower = m.lathe([(0.050, -0.01), (0.043, 0.07), (0.038, 0.14), (0.033, 0.20), (0.048, 0.206), (0.0, 0.21)], c="#FFFDF6", n=7, glow=0.08)
    tower.paint(lambda ce, nn: "coral" if 0.065 < ce.z < 0.138 else "#FFFDF6")
    lamp = m.cyl(0.029, 0.029, 0.054, (0, 0, 0.236), c="#FFE27A", n=6, glow=1.0)
    roof = m.lathe([(0.044, 0.262), (0.0, 0.312)], c="coral", n=6)
    m.aim(m.join(tower, lamp, roof), hit[0], up)
    # neck and head
    neck = m.loft([oval((x, 0, z), Y, Z, w, h, 12) for x, z, w, h in ((0.66, -0.05, 0.21, 0.115), (0.86, -0.02, 0.165, 0.125), (1.02, 0.05, 0.150, 0.130), (1.13, 0.11, 0.185, 0.160),
                                                                 (1.27, 0.125, 0.205, 0.170), (1.41, 0.10, 0.165, 0.130), (1.49, 0.07, 0.095, 0.080), (1.515, 0.055, 0.03, 0.03))],
                  hide, SATIN, 0.06, True)
    m.vpaint(neck, lambda c, nn: mix(light, mix(hide, dark, smooth(0.05, 0.28, c.z) * 0.55 * smooth(1.45, 1.1, c.x)), smooth(-0.02, 0.06, c.z - 0.06 * smooth(0.9, 1.4, c.x))))
    head = Skin(m, [neck])
    for s in (-1, 1):
        p, nn = head.cast((1.32, 2 * s, 0.150), (0, -s, 0))
        m.eye(p - nn * 0.012, unit(0.62, s, 0.10), 0.062, (-0.14, 0.0), size=0.62, sub=1, glow=0.25)
        # heavy eyelids: it has carried this for some time
        m.lid(p - nn * 0.012, unit(0.62, s, 0.10), 0.062, "#4FB596", cover=24, tilt=-9 * s)
        q = [head.cast((x, 2 * s, z), (0, -s, 0)) for x, z in ((1.24, 0.030), (1.32, 0.024), (1.40, 0.030), (1.47, 0.040))]
        trace(m, q if s < 0 else list(reversed(q)), 0.009, "#24594C", 0.0, 0.005)
    # flippers, mid-stroke
    for s in (-1, 1):
        f = fin(m, [(0.54, 0.60 * s, -0.05), (0.58, 0.82 * s, -0.10), (0.46, 1.02 * s, -0.06), (0.24, 1.17 * s, 0.05), (0.09, 1.22 * s, 0.11)], [0.165, 0.185, 0.165, 0.110, 0.025], [0.065, 0.052, 0.040, 0.026, 0.008],
                (1, 0.45 * s, 0), 9, hide, glow=0.06)
        m.vpaint(f, lambda c, nn: mix(hide, light, clamp(0.5 + 1.6 * fbm(c, 3.6, 2.0, 2)) * 0.8) if nn.z > -0.1 else light)
        g = fin(m, [(-0.62, 0.42 * s, -0.06), (-0.82, 0.58 * s, -0.09), (-1.00, 0.68 * s, -0.06), (-1.12, 0.70 * s, -0.03)], [0.125, 0.125, 0.085, 0.02], [0.050, 0.036, 0.024, 0.008],
                (0.4, 1.0 * s, 0), 8, hide, glow=0.06)
        m.vpaint(g, lambda c, nn: mix(hide, light, clamp(0.5 + 1.6 * fbm(c, 3.6, 2.0, 2)) * 0.8) if nn.z > -0.1 else light)
    tail = m.lathe([(0.0, 0.0), (0.085, 0.0), (0.05, 0.10), (0.0, 0.24)], c=hide, n=7, smooth=True, mat=SATIN, glow=0.06)
    m.aim(tail, (-0.88, 0, -0.05), unit(-1, 0, -0.12))
    m.ao = 0.45
    m.all().rotate(6, -9, 0)
    m.wrap()
