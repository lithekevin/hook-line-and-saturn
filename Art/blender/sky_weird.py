"""Weird class: Old Boot, Russell's Teapot, Grand Piano, Rubber Duck, Suspicious Slab, Disco Planet."""
from sky_common import *


CHROME = "#DCE4F2"


@model
def sky_boot():
    m = Sky("sky_boot")
    r = random.Random(4)
    leather, light, dark = "#C47A45", "#E0A066", "#9C5A38"
    n = 18

    def foot(z, back, front, w, p=2.3, tilt=0.0, grow=0.0):
        """Horizontal section, broader at the toes."""
        cx, L = (back + front) / 2, (front - back) / 2 + grow
        out = []
        for k in range(n):
            t = TAU * k / n
            x = math.copysign(abs(math.cos(t)) ** (2 / p), math.cos(t))
            y = math.copysign(abs(math.sin(t)) ** (2 / p), math.sin(t))
            bulge = 1.0 + 0.10 * x * (front > 0.3)
            out.append(Vector((cx + L * x, (w + grow) * bulge * y, z + tilt * (cx + L * x))))
        return out
    lev = [(0.12, -0.37, 0.64, 0.195), (0.20, -0.375, 0.655, 0.212), (0.29, -0.37, 0.61, 0.208), (0.365, -0.36, 0.47, 0.196), (0.43, -0.35, 0.30, 0.186), (0.51, -0.335, 0.175, 0.176),
           (0.60, -0.340, 0.115, 0.172), (0.71, -0.325, 0.105, 0.176), (0.83, -0.345, 0.115, 0.186), (0.94, -0.350, 0.125, 0.196), (1.00, -0.362, 0.135, 0.206), (1.03, -0.352, 0.125, 0.196),
           (0.985, -0.315, 0.09, 0.163), (0.70, -0.29, 0.06, 0.14)]
    rings = [foot(*q) for q in lev]

    def slump(c):
        k = max(0.0, c.z - 0.45)
        return Vector((c.x - 0.18 * k * k - 0.02 * math.sin(c.z * 21) * smooth(0.35, 0.5, c.z) * smooth(0.95, 0.75, c.z), c.y + 0.10 * k * k, c.z))
    up = m.loft(rings, leather, SATIN, 0.05)
    up.displace(slump)

    def hide(ce, nn):
        j = ce.z
        if ce.x > 0.36 and j < 0.40:
            return shade(light, r.uniform(0.95, 1.10))                    # toe cap
        if ce.x < -0.22 and j < 0.45:
            return shade(light, r.uniform(0.90, 1.02))                    # heel counter
        if j > 0.93:
            return shade("#F0C48C", r.uniform(0.95, 1.05)) if nn.z > -0.5 else dark
        return shade(leather, r.uniform(0.90, 1.10))
    up.paint(hide)
    for j, f in enumerate(up.faces):
        if j >= 12 * n:
            f[m.lcol] = Vector(col("#6E4030"))
    # the sole has come loose in front and looks like it wants to say something
    out = foot(0.0, -0.40, 0.68, 0.215, grow=0.012)

    def sole_ring(z, g):
        return [Vector((q.x + (0.02 if q.x > 0 else -0.02) * g, q.y * (1 + 0.05 * g), z)) for q in out]
    sole = m.loft([sole_ring(-0.005, 0), sole_ring(0.02, 1), sole_ring(0.075, 1), sole_ring(0.10, 0)], "#8A5A44", MATTE, 0.05)
    sole.paint(lambda ce, nn: "#F2D9A8" if ce.z > 0.06 and abs(nn.z) < 0.8 else shade("#A06B4E" if nn.z < -0.5 else "#8A5A44", r.uniform(0.94, 1.06)))

    def flap(c):
        t = max(0.0, c.x - 0.16)
        return Vector((c.x - 0.10 * t * t, c.y, c.z - 0.62 * t * t - 0.10 * t))
    sole.displace(flap)
    heel = m.loft([[Vector((q.x * 0.98, q.y * 0.97, z)) for q in foot(0, -0.41, -0.10, 0.20, 3.2)] for z in (-0.12, 0.0)], "#7A4C3C", MATTE, 0.05)
    heel.paint(facets("#7A4C3C", 0.95, 1.1, 2))
    for i in range(7):      # nails like little teeth
        y = -0.15 + 0.05 * i
        x = 0.60 - 1.6 * y * y
        m.aim(m.lathe([(0.013, 0.0), (0.0, 0.062)], c="#F4F6FC", n=4, glow=0.15), (x, y, 0.125), (0, 0, -1))
    skin = Skin(m, [up])
    # patch under the sole and one on the side, both sewn by somebody in a hurry
    under = Skin(m, [sole])

    def patch(cast, w, h, c, rows=3):
        g = [[cast((i / rows - 0.5) * w * (1 + 0.10 * ((j % 2) - 0.5)), (j / rows - 0.5) * h) for j in range(rows + 1)] for i in range(rows + 1)]
        co = [q[0] + q[1] * 0.012 for row in g for q in row]
        k = rows + 1
        fs = [(i * k + j, (i + 1) * k + j, (i + 1) * k + j + 1, i * k + j + 1) for i in range(rows) for j in range(rows)]
        p = m.raw(co, fs, c, MATTE, 0.08)
        nn = g[1][1][1]
        if p.faces[0].normal.dot(nn) < 0:
            bmesh.ops.reverse_faces(m.bm, faces=p.faces)
            m.bm.normal_update()
        for t in range(4):
            for a in ((t + 0.5) / 4 - 0.5,):
                for s in (-0.5, 0.5):
                    for u, v in ((a * w, s * h), (s * w, a * h)):
                        q, nn = cast(u, v)
                        d = (Vector((0, 0, 1)) if abs(nn.z) < 0.7 else Vector((1, 0, 0)))
                        e = d if abs(v) == 0.5 * h else nn.cross(d)
                        e = (e - nn * e.dot(nn)).normalized() * 0.030
                        trace(m, [(q + e, nn), (q - e, nn)], 0.007, "#FFF6E0", 0.15, 0.020)
        return p
    patch(lambda u, v: skin.cast((-0.10 + u, -2, 0.62 + v), (0, 1, 0)), 0.20, 0.20, "#4FB0A6")
    patch(lambda u, v: under.cast((0.10 + u, v, -2), (0, 0, 1)), 0.26, 0.22, "#E9A820")
    # laces
    eye = {}
    for i, z in enumerate((0.47, 0.57, 0.68, 0.79, 0.90)):
        for s in (-1, 1):
            q = slump(Vector((0, 0.075 * s, z)))
            eye[i, s] = skin.cast((3, q.y, q.z), (-1, 0, 0))
            m.dome(*eye[i, s], 0.022, 0.012, c="#FFE08A", sides=6, sink=0, mat=SHINY)
    lace = "#FFF1CF"
    for i in range(4):
        for s in (-1, 1):
            a, b = eye[i, s], eye[i + 1, -s]
            mid = (a[0] + b[0]) / 2 + (a[1] + b[1]).normalized() * (0.040 if s > 0 else 0.028)
            m.tube([a[0] + a[1] * 0.012, mid, b[0] + b[1] * 0.012], 0.0155, c=lace, n=4, glow=0.08)
    top = (eye[4, -1][0] + eye[4, 1][0]) / 2 + Vector((0.035, 0, 0.0))
    for s in (-1, 1):
        m.tube(bezier(top, top + Vector((0.10, 0.20 * s, 0.14)), top + Vector((0.12, 0.30 * s, -0.06)), top + Vector((0.01, 0.02 * s, -0.005)), 8), 0.0165, c=lace, n=4, glow=0.08)
        m.tube(bezier(top, top + Vector((0.07, 0.08 * s, -0.04)), top + Vector((0.06, 0.13 * s, -0.16)), top + Vector((0.12, 0.17 * s, -0.24)), 6), 0.0155, c=lace, n=4, glow=0.08)
    m.ball(0.032, top + Vector((0.012, 0, 0)), c=lace, sub=0, glow=0.08)
    # tongue, looking out
    t0 = slump(Vector((0.115, 0, 0.93)))
    tongue = m.slab([(-0.085, 0.0), (0.085, 0.0), (0.100, 0.13), (0.060, 0.19), (-0.060, 0.19), (-0.100, 0.13)], 0.028, c="#D98F5A", glow=0.05)
    tongue.displace(lambda c: Vector((c.z + 0.35 * c.y * c.y * 4, c.x, c.y))).move(t0.x - 0.03, t0.y, t0.z)
    # passengers
    at, nn = skin.cast((0.45, -0.30, 2), (0, 0.12, -1))
    at, nn = skin.outer((0.75, -0.62, 0.42), (0.36, 0, 0.22))
    star = m.raw([Vector((0, 0, 0.055))] + [Vector((math.cos(math.pi * k / 5) * (0.165 if k % 2 == 0 else 0.066), math.sin(math.pi * k / 5) * (0.165 if k % 2 == 0 else 0.066), 0.012 if k % 2 == 0 else 0.0)) for k in range(10)],
                 [(0, 1 + k, 1 + (k + 1) % 10) for k in range(10)] + [tuple(reversed(range(1, 11)))], "#FF7A4A", SATIN, 0.15)
    star.paint(lambda ce, q: shade("#FF7F50", 1.18 if int((math.atan2(ce.y, ce.x) % TAU) / TAU * 10) % 2 else 0.95))
    m.aim(star, at + nn * 0.006, nn)
    for k in range(5):
        a = TAU * k / 5
        spot(m, at + frame(nn) @ Vector((math.cos(a) * 0.075, math.sin(a) * 0.075, 0.034)), nn, 0.014, "#FFE3B8", 0.3, 5)
    for x, z, q in ((-0.30, 0.34, 0.050), (-0.24, 0.42, 0.036), (-0.33, 0.45, 0.032)):
        h = skin.cast((x, -2, z), (0, 1, 0))
        b = m.lathe([(q, -0.01), (q * 0.62, q * 1.0), (q * 0.40, q * 1.0), (q * 0.25, q * 0.5), (0.0, q * 0.5)], c="#FFF3DC", n=7, glow=0.06)
        b.paint(lambda ce, nn: "#C98F7A" if ce.z < q * 0.8 and math.hypot(ce.x, ce.y) < q * 0.42 else shade("#FFF3DC", r.uniform(0.9, 1.0)))
        m.aim(b, *h)
    for a0, L in ((200, 0.62), (155, 0.44)):   # seaweed over the edge
        q = foot(1.02, -0.352, 0.125, 0.196)[int(a0 / 360 * n)]
        base = slump(q)
        d = Vector((math.cos(math.radians(a0)), math.sin(math.radians(a0)), 0))
        co, fs = [], []
        for i in range(8):
            t = i / 7
            c = base + d * (0.03 + 0.03 * math.sin(t * 9)) + Vector((0, 0, 0.02 - L * t))
            w = Vector((-d.y, d.x, 0)) * 0.040 * (1.0 if i % 2 else 0.6) * (1.15 - t)
            co += [c - w, c + w]
            if i:
                fs += [(2 * i - 2, 2 * i - 1, 2 * i + 1, 2 * i), (2 * i, 2 * i + 1, 2 * i - 1, 2 * i - 2)]
        m.raw(co, fs, "#8FDB62", SATIN, 0.20)
    m.all().rotate(-8, 6, 0)
    m.wrap()


@model
def sky_teapot():
    m = Sky("sky_teapot")
    white, blue, pale, gold = "#FFFDF6", "#3468D8", "#8FB8F5", "#F4C04A"
    n = 24
    prof = [(0.0, -0.47), (0.27, -0.47), (0.30, -0.45), (0.29, -0.41), (0.40, -0.35), (0.505, -0.25), (0.535, -0.205), (0.592, -0.06), (0.605, 0.05), (0.580, 0.17), (0.555, 0.225), (0.46, 0.33), (0.36, 0.385),
            (0.325, 0.395), (0.315, 0.43), (0.0, 0.43)]
    body = m.lathe(prof, n=n, c=white, mat=GLOSS, glow=0.07, smooth=True)

    def band(ce, nn):
        z = ce.z
        if -0.25 < z < -0.205 or 0.17 < z < 0.225:
            return blue
        if z < -0.41 or 0.385 < z < 0.45 and math.hypot(ce.x, ce.y) > 0.31:
            return gold
        return white
    body.paint(band)
    lid = m.lathe([(0.300, 0.425), (0.305, 0.455), (0.27, 0.500), (0.225, 0.530), (0.17, 0.555), (0.07, 0.585), (0.045, 0.600), (0.0, 0.600)], n=n, c=white, mat=GLOSS, glow=0.07, smooth=True)
    lid.paint(lambda ce, nn: gold if ce.z < 0.45 else (blue if 0.50 < ce.z < 0.53 else white))
    m.ball(0.080, (0, 0, 0.655), c=blue, sub=1, mat=GLOSS, smooth=True, glow=0.10, scale=(1, 1, 0.92))
    m.torus(0.052, 0.018, (0, 0, 0.600), c=gold, n=12, m=5, mat=SHINY, smooth=True)
    # spout and handle
    sp = bezier((0.47, 0, -0.16), (0.90, 0, -0.18), (0.72, 0, 0.26), (1.01, 0, 0.40), 10)
    rad = [0.175, 0.165, 0.150, 0.132, 0.115, 0.100, 0.088, 0.080, 0.078, 0.086]
    spout = m.tube(sp, rad, c=white, n=12, mat=GLOSS, glow=0.07, smooth=True, caps=False)
    for j, f in enumerate(spout.faces):
        if j // 12 == 6:
            f[m.lcol] = Vector(col(blue))
    d = (sp[-1] - sp[-2]).normalized()
    m.aim(m.torus(0.080, 0.017, c=gold, n=12, m=5, mat=SHINY, smooth=True), sp[-1], d)
    hole = m.lathe([(0.0, -0.03), (0.074, 0.0)], c="#7A5230", n=12)
    bmesh.ops.reverse_faces(m.bm, faces=[f for f in hole.faces if f.normal.z < 0])
    m.aim(hole, sp[-1] + d * 0.002, d)
    hp = spline([(-0.44, 0, 0.27), (-0.66, 0, 0.37), (-0.90, 0, 0.30), (-0.97, 0, 0.08), (-0.84, 0, -0.15), (-0.56, 0, -0.18)], 13)
    grip = m.tube(hp, [0.060, 0.056, 0.052, 0.050, 0.050, 0.050, 0.050, 0.050, 0.050, 0.050, 0.052, 0.056, 0.060], c=white, n=8, mat=GLOSS, glow=0.07, smooth=True)
    grip.paint(lambda ce, nn: blue if ce.x < -0.80 and ce.z > -0.02 and ce.z < 0.34 else white)
    # a painted sky between the bands: planets and stars, blue on white
    skin = Skin(m, [body])
    for k in range(12):
        a = 30 * k + 15
        if abs(a - 180) < 20:
            continue
        for z, what in ((-0.02, k % 3),):
            at, nn = skin.outer(polar(-2, a), (0, 0, z))
            if what == 0:
                spot(m, at, nn, 0.082, blue, 0.10, 12, 0.006)
                h = [skin.outer(polar(-2 + 5.5 * t, a + 13.0 * t), (0, 0, z)) for t in (-1, -0.5, 0.0, 0.5, 1)]
                trace(m, h, 0.015, "#F4C04A", 0.10, 0.013)
            elif what == 1:
                m.spark(at + nn * 0.004, nn, 0.100, blue, 0.10, 4, 0.36, h=0.008)
            else:
                m.spark(at + nn * 0.004, nn, 0.062, blue, 0.10, 4, 0.36, h=0.007)
                for dz, da in ((5.0, 5.0), (-6.0, -5.0)):
                    q = skin.outer(polar(-2 + dz, a + da), (0, 0, z))
                    spot(m, *q, 0.022, pale, 0.10, 6, 0.004)
    for k in range(18):     # dots above and below
        for z, q in ((0.29, 20 * k), (-0.315, 20 * k + 10)):
            h = skin.outer((math.cos(math.radians(q)), math.sin(math.radians(q)), 0), (0, 0, z))
            spot(m, *h, 0.017, blue, 0.10, 6, 0.003)
    # still hot. nobody can explain that either
    st = spline([sp[-1] + d * 0.05, sp[-1] + Vector((0.12, 0.03, 0.14)), sp[-1] + Vector((0.04, -0.02, 0.27)), sp[-1] + Vector((0.14, 0.02, 0.41)), sp[-1] + Vector((0.09, 0.0, 0.54)),
                 sp[-1] + Vector((0.0, 0.0, 0.52)), sp[-1] + Vector((0.02, 0.0, 0.45))], 17)
    m.tube(st, [0.012 + 0.034 * math.sin(math.pi * min(1.0, 0.10 + i / 16 * 0.94)) for i in range(17)], c="#EAF4FF", n=5, glow=0.40, smooth=True)
    m.ao = 0.4
    m.all().rotate(8, 9, 0).rotate(0, 0, 47)      # spout to the side, or it is just a white ball
    m.wrap()


@model
def sky_piano():
    m = Sky("sky_piano")
    lacq, edge, inner = "#5560B6", "#B9C4FA", "#3D478C"
    gold = "#F6C452"
    # seen from above, keyboard at +x, straight spine at -y (turned towards the audience at the end)
    out = [(0.50, -0.72), (0.50, 0.72), (0.12, 0.72), (-0.08, 0.68), (-0.25, 0.55), (-0.38, 0.36), (-0.52, 0.17), (-0.70, 0.04), (-0.88, -0.08), (-0.98, -0.26), (-1.00, -0.46), (-0.94, -0.62), (-0.80, -0.72)]

    def shrink(o, d):
        n, res = len(o), []
        for i in range(n):
            a, b, c = (Vector(o[(i + k) % n]) for k in (-1, 0, 1))
            e, f = (b - a).normalized(), (c - b).normalized()
            n1, n2 = Vector((-e.y, e.x)), Vector((-f.y, f.x))
            res.append(tuple(b + (n1 + n2) * (d / max(0.5, 1 + n1.dot(n2)))))
        return res

    def lev(o, z):
        return [Vector((x, y, z)) for x, y in o]
    n = len(out)
    H = 0.27
    case = m.loft([lev(shrink(out, 0.03), 0.0), lev(out, 0.03), lev(out, H - 0.02), lev(shrink(out, 0.012), H), lev(shrink(out, 0.045), H), lev(shrink(out, 0.055), 0.13)], lacq, GLOSS, 0.14)
    for j, f in enumerate(case.faces):
        i = j // n
        f[m.lcol] = Vector(col({0: inner, 1: lacq, 2: edge, 3: edge, 4: "#E8533F"}.get(i, inner if j == len(case.faces) - 2 else gold)))
        if j == len(case.faces) - 1:
            f[m.lglow], f[m.lrough] = 0.16, 0.35
    # iron frame: ribs and strings
    for i in range(12):
        t = i / 11
        x0, y = 0.40, lerp(-0.60, 0.60, t)
        x1 = lerp(-0.86, 0.02, smooth(0.10, 1.0, t))
        m.tube([(x0, y, 0.165), (x1, y - 0.10 * (1 - t), 0.165)], 0.006, c="#FFF6DC", n=3, glow=0.30)
    for y0, y1, x1 in ((-0.34, -0.40, -0.80), (0.10, 0.0, -0.42)):
        m.tube([(0.40, y0, 0.175), (x1, y1, 0.175)], 0.022, c="#E0A23A", n=4, glow=0.12)
    m.box((0.05, 1.26, 0.07), (0.38, 0, 0.17), c="#E0A23A", glow=0.10)
    # keyboard
    m.box((0.34, 1.44, 0.07), (0.65, 0, 0.035), c=lacq, mat=GLOSS, bevel=0.012, glow=0.14)
    for s in (-1, 1):
        m.box((0.32, 0.075, 0.13), (0.655, 0.682 * s, 0.13), c=lacq, mat=GLOSS, bevel=0.014, glow=0.14)
        m.box((0.29, 0.060, 0.012), (0.655, 0.682 * s, 0.20), c=edge, mat=GLOSS, glow=0.14)
    m.box((0.03, 1.29, 0.13), (0.505, 0, 0.155), (0, 12, 0), c=inner, mat=GLOSS, glow=0.14)
    m.box((0.012, 1.0, 0.018), (0.525, 0, 0.175), (0, 12, 0), c=gold, glow=0.2)
    k = 15
    w = 1.28 / k
    for i in range(k):
        y = -0.64 + w * (i + 0.5)
        down = 0.022 if i in (4, 6, 8) else 0.0       # an invisible chord
        up = 11 if i == 12 else 0
        m.box((0.27, w * 0.90, 0.05), (0.665, y, 0.105 - down + (0.02 if up else 0)), (0, -up, 0), c="#FFFDF6", mat=GLOSS, glow=0.12)
    for i in range(k - 1):
        if i % 7 in (2, 6):
            continue
        m.box((0.165, w * 0.52, 0.045), (0.605, -0.64 + w * (i + 1), 0.150), c="#2B3166", mat=GLOSS)
    # music that nobody turned
    m.box((0.02, 0.62, 0.24), (0.36, 0, 0.385), (0, -16, 0), c=lacq, mat=GLOSS, glow=0.14)
    for s in (-1, 1):
        m.box((0.012, 0.20, 0.23), (0.378 + 0.012, 0.105 * s, 0.415), (0, -16, 4 * s), c="#FFF9E8", glow=0.18)
        for q in range(3):
            m.box((0.004, 0.15, 0.008), (0.401 - 0.018 * (q - 1), 0.105 * s, 0.415 + 0.058 * (q - 1)), (0, -16, 4 * s), c="#8A90B8")
    # lid, propped open towards the audience (+y)
    top = [(x, y) for x, y in shrink(out, -0.012)]
    top[0], top[1] = (0.36, top[0][1]), (0.36, top[1][1])
    lid = m.slab(top, 0.032, c=lacq, mat=GLOSS, glow=0.14, bevel=0.008)
    lid.paint(lambda ce, nn: edge if abs(nn.z) < 0.9 else (lacq if nn.z > 0 else "#7480D2"))
    # inlay on the lid, for those who only see it from behind
    zt = max(v.co.z for v in lid.verts)

    def inlay(pts, c, mid=None, g=0.22):
        pts = [Vector((x, y, zt + 0.003)) for x, y in pts]
        k = len(pts)
        ce = sum(pts, Vector()) / k if mid is None else Vector((*mid, zt + 0.003))
        return m.raw([ce] + pts, [(0, 1 + i, 1 + (i + 1) % k) for i in range(k)], c, SATIN, g)
    px, py = -0.20, -0.20
    bits = [inlay([(px + 0.155 * math.cos(TAU * i / 16), py + 0.155 * math.sin(TAU * i / 16)) for i in range(16)], gold)]
    band = []
    for i in range(17):
        a = math.pi * (0.10 + 1.80 * i / 16) + math.pi * 0.5
        band.append([(px + q * math.cos(a) * 0.86 - 0.30 * q * math.sin(a) * 0.52, py + q * math.cos(a) * 0.52 + 0.30 * q * math.sin(a) * 0.86) for q in (0.235, 0.300)])
    co = [Vector((x, y, zt + 0.006)) for pair in band for x, y in pair]
    bits.append(m.raw(co, [(2 * i, 2 * i + 1, 2 * i + 3, 2 * i + 2) for i in range(16)], "#FFF1CF", SATIN, 0.22, fix=False))
    if bits[-1].faces[0].normal.z < 0:
        bmesh.ops.reverse_faces(m.bm, faces=bits[-1].faces)
        m.bm.normal_update()
    for x, y, q in ((0.18, 0.44, 0.095), (0.20, -0.52, 0.075), (-0.62, -0.42, 0.080), (-0.08, 0.30, 0.055), (0.22, 0.06, 0.050), (-0.52, -0.08, 0.045), (-0.20, 0.50, 0.040), (-0.34, -0.60, 0.045), (0.02, -0.58, 0.035)):
        bits.append(inlay([(x + q * (1.0 if i % 2 == 0 else 0.34) * math.cos(TAU * i / 8), y + q * (1.0 if i % 2 == 0 else 0.34) * math.sin(TAU * i / 8)) for i in range(8)], "#FFF1CF" if q < 0.07 else gold, (x, y)))
    lid = m.join(lid, *bits)
    lid.move(0, 0.732, 0).rotate(41, 0, 0).move(0, -0.732, H + 0.012)
    a = math.radians(41)
    m.tube([(0.16, 0.66, H - 0.02), (0.10, -0.732 + 1.22 * math.cos(a), H + 1.22 * math.sin(a))], 0.014, c=edge, n=4, glow=0.1)
    flap = m.slab([(-0.155, -0.725), (0.0, -0.725), (0.0, 0.725), (-0.155, 0.725)], 0.030, c=lacq, mat=GLOSS, glow=0.14)
    flap.paint(lambda ce, nn: edge if abs(nn.z) < 0.9 else lacq)
    flap.move(0.38, 0.732, 0).rotate(41, 0, 0).move(0, -0.732, H + 0.046)
    # legs, casters, pedals
    for x, y in ((0.46, -0.58), (0.46, 0.58), (-0.78, -0.42)):
        leg = m.lathe([(0.030, -0.60), (0.045, -0.56), (0.040, -0.50), (0.060, -0.30), (0.082, -0.08), (0.095, -0.05), (0.095, 0.02)], (x, y, 0), c=lacq, mat=GLOSS, n=8, glow=0.14)
        leg.paint(lambda ce, nn: edge if -0.09 < ce.z < -0.045 or ce.z < -0.55 else lacq)
        m.ball(0.052, (x, y, -0.635), c=gold, sub=1, mat=SHINY, glow=0.1)
    for y in (-0.05, 0.05):
        m.box((0.03, 0.025, 0.44), (0.30, y, -0.20), c=lacq, mat=GLOSS, glow=0.14)
    m.box((0.10, 0.22, 0.05), (0.30, 0, -0.44), c=lacq, mat=GLOSS, bevel=0.01, glow=0.14)
    for y in (-0.06, 0, 0.06):
        m.box((0.13, 0.030, 0.018), (0.40, y, -0.45), (0, 8, 0), c=gold, mat=SHINY, glow=0.1)
    # keyboard to the side, the open lid towards the viewer
    m.all().rotate(0, 0, -92).rotate(0, -8, 0)
    m.ao = 0.45
    m.wrap()


@model
def sky_duck():
    m = Sky("sky_duck")
    yel, hi, lo = "#FFCE2B", "#FFE768", "#F7A821"
    # body: an egg with a cocky tail
    rows = [(-0.86, 0.36, 0.045, 0.045, 0.040), (-0.78, 0.27, 0.120, 0.110, 0.105), (-0.64, 0.12, 0.245, 0.200, 0.230), (-0.42, 0.02, 0.385, 0.290, 0.370), (-0.12, -0.03, 0.475, 0.360, 0.430),
            (0.18, -0.03, 0.470, 0.390, 0.425), (0.42, -0.01, 0.370, 0.360, 0.350), (0.56, 0.0, 0.230, 0.250, 0.230), (0.635, 0.0, 0.09, 0.09, 0.09)]

    xs = [-0.86, -0.80, -0.70, -0.57, -0.42, -0.24, -0.04, 0.16, 0.33, 0.46, 0.56, 0.615, 0.635]
    rings = []
    for x in xs:
        z, w, up, dn = lerp_table(rows, x)
        rings.append(oval((x, 0, z), Y, Z, w, up, 20, 2.1, 0.0, dn))
    body = m.loft(rings, yel, GLOSS, 0.15, True)
    m.vpaint(body, lambda c, n: ramp([(-0.46, lo), (-0.12, yel), (0.30, hi)], c.z))
    body.displace(lambda c: Vector((c.x, c.y, max(c.z, -0.415))))
    head = m.ball(0.385, (0.245, 0, 0.665), c=yel, sub=2, mat=GLOSS, smooth=True, glow=0.15, scale=(1.0, 0.98, 0.95))
    m.vpaint(head, lambda c, n: ramp([(0.30, yel), (0.70, "#FFDA45"), (1.02, hi)], c.z))
    m.tube(bezier((0.20, 0, 1.00), (0.16, 0, 1.10), (0.06, 0, 1.12), (0.02, 0, 1.06), 6), [0.050, 0.046, 0.040, 0.032, 0.022, 0.006], c=hi, n=7, mat=GLOSS, smooth=True, glow=0.15)
    # beak: two lips and a smirk
    bill = [(0.545, 0.165, 0.075), (0.66, 0.190, 0.062), (0.77, 0.185, 0.045), (0.85, 0.135, 0.030), (0.885, 0.050, 0.014)]
    up = m.loft([oval((x, 0, 0.625 + 0.10 * (x - 0.545) + (0.05 if i == 4 else 0.0)), Y, Z, w, h, 14, 2.3, 0.0, h * 0.42) for i, (x, w, h) in enumerate(bill)], "#FF8A2B", GLOSS, 0.10, True)
    m.vpaint(up, lambda c, n: mix("#F56E1E", "#FFB054", smooth(0.60, 0.70, c.z)))
    m.loft([oval((x * 0.97 + 0.006, 0, 0.560 - 0.02 * i), Y, Z, w * 0.80, h * 0.62, 12, 2.3) for i, (x, w, h) in enumerate(bill[:4])], "#E8601C", GLOSS, 0.10, True)
    m.loft([oval((x * 0.96, 0, 0.592), Y, Z, w * 0.84, 0.016, 10, 2.2) for x, w, h in bill[:4]], "#8E2F2A", SATIN, 0.0)
    skin = Skin(m, [head])
    for s in (-1, 1):
        at, n = skin.outer(polar(18, 40 * s), (0.245, 0, 0.665))
        m.eye(at - n * 0.030, unit(0.92, 0.52 * s, 0.20), 0.125, (0.05, 0.10 * s), size=0.66, bulge=0.62, sub=2, glow=0.20)
        # wings
        w = m.loft([oval((x, s * y, z), Y, Z, t, h, 10) for x, y, z, h, t in ((0.24, 0.468, 0.04, 0.030, 0.020), (0.19, 0.480, 0.05, 0.110, 0.045), (0.06, 0.492, 0.06, 0.170, 0.056), (-0.12, 0.485, 0.08, 0.185, 0.058), (-0.29, 0.440, 0.13, 0.155, 0.050),
                                                                            (-0.45, 0.352, 0.21, 0.095, 0.040), (-0.58, 0.262, 0.29, 0.020, 0.014))], yel, GLOSS, 0.15, True, fix=True)
        m.vpaint(w, lambda c, n: ramp([(-0.10, lo), (0.10, "#FFC527"), (0.24, hi)], c.z))
    # the squeaker underneath
    m.aim(m.lathe([(0.085, -0.02), (0.085, 0.012), (0.060, 0.016), (0.052, -0.01), (0.0, -0.01)], c="#F7A821", n=12, mat=SATIN), (-0.05, 0, -0.415), (0, 0, -1))
    m.aim(m.cyl(0.026, 0.026, 0.01, c="#7A4A20", n=8), (-0.05, 0, -0.408), (0, 0, -1))
    m.ao = 0.45
    m.all().rotate(-7, -6, 0)
    m.wrap()


@model
def sky_slab():
    m = Sky("sky_slab")
    # 1 : 4 : 9, of course
    a, b, c = 0.5, 2.0, 4.5
    nx, ny, nz = 1, 6, 12
    size = (a, b, c)
    for axis in range(3):
        u, v = (axis + 1) % 3, (axis + 2) % 3
        nu, nv = (nx, ny, nz)[u], (nx, ny, nz)[v]
        for side in (-1, 1):
            co, fs = [], []
            for i in range(nu + 1):
                for j in range(nv + 1):
                    q = [0, 0, 0]
                    q[axis], q[u], q[v] = side * size[axis], (2 * i / nu - 1) * size[u], (2 * j / nv - 1) * size[v]
                    co.append(Vector(q))
            for i in range(nu):
                for j in range(nv):
                    k = i * (nv + 1) + j
                    quad = (k, k + nv + 1, k + nv + 2, k + 1)
                    fs.append(quad if side > 0 else tuple(reversed(quad)))
            p = m.raw(co, fs, "#2A3263", (0.12, 0.0), 0.10)
            # a night sky that is not quite the one behind you
            m.vpaint(p, lambda q, n: ramp([(-1.0, "#1D2350"), (-0.1, "#2C3570"), (0.45, "#46529A"), (0.62, "#5C6BB8"), (0.80, "#38437F"), (1.0, "#2C3570")], (q.z / c * 0.75 + q.y / b * 0.25)))
    glow = "#8FB4F5"
    w = 0.024
    for sx in (-1, 1):
        for sy in (-1, 1):
            m.box((w * 2, w * 2, 2 * c + 2 * w), (sx * a, sy * b, 0), c=glow, glow=0.50)
        for sz in (-1, 1):
            m.box((w * 2, 2 * b - 2 * w, w * 2), (sx * a, 0, sz * c), c=glow, glow=0.50)
    for sy in (-1, 1):
        for sz in (-1, 1):
            m.box((2 * a - 2 * w, w * 2, w * 2), (0, sy * b, sz * c), c=glow, glow=0.50)
    # someone left a note
    k, s = 6, 0.78
    co, fs = [], []
    for i in range(k + 1):
        for j in range(3):
            t = i / k                      # from the glued edge down to the curled corner
            y = (j / 2 - 0.5) * s
            lift = 0.02 + 0.30 * max(0.0, t - 0.35) ** 2 * (1.0 + 0.9 * (j / 2))
            co.append(Vector((a + lift, y, -t * s)))
    for i in range(k):
        for j in range(2):
            q = i * 3 + j
            fs += [(q, q + 3, q + 4, q + 1), (q + 1, q + 4, q + 3, q)]
    note = m.raw(co, fs, "#FFD84A", MATTE, 0.38)
    for f in note.faces:
        if f.calc_center_median().z > -0.14 * s:
            f[m.lcol] = Vector(col("#F2BE2E"))
    note.rotate(5, 0, 0).move(0, 0.55, 1.35)
    m.ao = 0.15
    m.all().rotate(7, -5, 0)
    m.wrap()


@model
def sky_disco():
    m = Sky("sky_disco")
    r = random.Random(77)
    m.globe(0.982, u=32, v=16, c="#7C83C4", mat=SHINY, glow=0.10)
    plain = ["#EEF2FF", "#CFDBFF", "#FFD6F0", "#BFF4FF", "#FFF0B4", "#DCC9FF", "#A9B8F2", "#F7F9FF", "#C3CCEE"]
    hot = ["#FFFFFF", "#FF9FE0", "#8FF4FF", "#FFE774", "#C6A8FF"]
    rainbow = ["#FF5D5D", "#FF9A3D", "#FFD93D", "#7EE06A", "#3FD6D0", "#4FA0FF", "#9B7BFF", "#FF6FCB"]
    step = 11.25
    for row in range(-7, 8):
        la = row * step
        count = max(6, int(round(360 * math.cos(math.radians(la)) / step)))
        band = row == 0
        if band:
            count = 32
        for i in range(count):
            lo = 360 / count * (i + 0.5 * (row % 2))
            d = polar(la, lo)
            half = math.radians(step) * 0.5 * 0.90
            wide = math.radians(360 / count) * math.cos(math.radians(la)) * 0.5 * 0.90
            tilt = (d + rand_dir(r) * (0.0 if band else 0.045)).normalized()
            B = frame(tilt)
            q = d * (0.991 if not band else 0.998)
            p = m.raw([q + B @ Vector((x * half, y * wide, 0)) for x, y in ((-1, -1), (1, -1), (1, 1), (-1, 1))], [(0, 1, 2, 3)], "white", (0.12, 0.12), 0.12)
            f = p.faces[0]
            if f.normal.dot(d) < 0:
                f.normal_flip()
            v = r.random()
            if band:
                c, g = rainbow[(i // 2) % 8], 0.75 if i % 2 else 0.45
            elif v < 0.17:
                c, g = r.choice(hot), 0.90
            else:
                c, g = shade(r.choice(plain), r.uniform(0.90, 1.08)), 0.18
            f[m.lcol], f[m.lglow] = Vector(col(c)), g
    m.bm.normal_update()
    for s in (-1, 1):
        belt = m.lathe([(0.965, -0.022), (1.030, -0.016), (1.030, 0.016), (0.965, 0.022)], (0, 0, 0.118 * s), c="#FFE9A8", n=32, mat=SHINY, glow=0.15)
        belt.paint(facets("#FFDF8C", 0.92, 1.2, 5))
    # hook it could hang from, if there were a ceiling
    m.lathe([(0.20, 0.965), (0.19, 1.03), (0.07, 1.06), (0.0, 1.06)], c=CHROME, n=12, mat=SHINY, glow=0.08)
    m.torus(0.075, 0.020, (0, 0, 1.12), (90, 0, 0), c="#FFE9A8", n=12, m=5, mat=SHINY, glow=0.15)
    m.ao = 0.0
    m.all().rotate(10, 9, 0)
    m.wrap()
