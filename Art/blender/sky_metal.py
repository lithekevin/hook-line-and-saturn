"""Metal class: Dead Satellite, Fridge, Somebody's Convertible, Spent Booster, Derelict Station, Iron Moon, Half a Dyson Sphere."""
from sky_common import *

CHROME = "#DCE4F2"
CREAM = "#FFF1D6"


# ---------------------------------------------------------------- shapes used more than once
def rrect(w, h, r, seg=3):
    """Rounded rectangle outline, counter-clockwise."""
    out = []
    for x, y, a0 in ((w / 2 - r, h / 2 - r, 0), (-w / 2 + r, h / 2 - r, 90), (-w / 2 + r, -h / 2 + r, 180), (w / 2 - r, -h / 2 + r, 270)):
        for i in range(seg + 1):
            a = math.radians(a0 + 90.0 * i / seg)
            out.append((x + r * math.cos(a), y + r * math.sin(a)))
    return out


def to_x(part):
    """Turn something modelled in the XY plane so that it faces +X (its x becomes Y, its y becomes Z)."""
    return part.displace(lambda c: Vector((c.z, c.x, c.y)))


def star_outline(r, inner=0.45, points=5):
    return [((r if k % 2 == 0 else r * inner) * math.sin(math.pi * k / points) * -1,
             (r if k % 2 == 0 else r * inner) * math.cos(math.pi * k / points)) for k in range(points * 2)]


def heart_outline(s, n=14):
    out = []
    for k in range(n):
        t = TAU * k / n
        out.append((-s * math.sin(t) ** 3, s * (13 * math.cos(t) - 5 * math.cos(2 * t) - 2 * math.cos(3 * t) - math.cos(4 * t)) / 16))
    return out


def solar(m, w, h, nx, ny, colours, skip=(), broken=(), frame=CHROME, t=0.034, glow=0.10, seed=1):
    """Solar wing in the XY plane, from y = 0 to y = w, h wide along X. skip: missing cells, broken: only a shard is left."""
    r = random.Random(seed)
    parts = []
    b = t * 0.9
    for i in range(nx + 1):
        x = -h / 2 + h * i / nx
        parts.append(m.box((b, w, t), (x, w / 2, 0), c=frame, mat=SOFTMETAL))
    for j in range(ny + 1):
        parts.append(m.box((h, b, t), (0, w * j / ny, 0), c=frame, mat=SOFTMETAL))
    g = b * 0.4
    for i in range(nx):
        for j in range(ny):
            if (i, j) in skip:
                continue
            x0, x1 = -h / 2 + h * i / nx + g, -h / 2 + h * (i + 1) / nx - g
            y0, y1 = w * j / ny + g, w * (j + 1) / ny - g
            quad = [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]
            if (i, j) in broken:
                quad = [(x0, y0), (x1, y0), (lerp(x0, x1, 0.35), lerp(y0, y1, 0.75))]
            k = len(quad)
            c = shade(r.choice(colours), r.uniform(0.93, 1.12))
            p = m.raw([Vector((x, y, t * 0.28)) for x, y in quad] + [Vector((x, y, -t * 0.28)) for x, y in quad],
                      [tuple(range(k)), tuple(reversed(range(k, 2 * k)))] + ([(a, k + a, k + (a + 1) % k, (a + 1) % k) for a in range(k)] if k == 3 else []), c, SHINY, glow)
            # a glint across the corner of some cells
            parts.append(p)
            if len(quad) == 4 and (i + j) % 2 == 0:
                q = [(x0, y1), (x0, lerp(y1, y0, 0.55)), (lerp(x0, x1, 0.55), y1)]
                parts.append(m.raw([Vector((x, y, t * 0.32)) for x, y in q] + [Vector((x, y, -t * 0.32)) for x, y in q],
                                   [(0, 1, 2), (5, 4, 3)], mix(c, "#FFFFFF", 0.35), SHINY, glow))
    return m.join(*parts)


def fish(m, c="coral", fin="#FFD9A0", belly="#FFE9CF"):
    """A fish about 1 m long, mouth at +X, not impressed."""
    prof = [(-0.42, 0.030, 0.055), (-0.30, 0.055, 0.095), (-0.10, 0.105, 0.185), (0.10, 0.130, 0.215), (0.28, 0.120, 0.190), (0.40, 0.085, 0.125),
            (0.47, 0.055, 0.070)]
    rings = [oval((x, 0, 0), Y, Z, a, b, 10, 2.2) for x, a, b in prof]
    body = m.loft(rings, c, SHINY, 0.10, True)
    m.vpaint(body, lambda q, n: mix(belly, c, smooth(-0.09, 0.0, q.z)))
    parts = [body, m.torus(0.055, 0.020, (0.475, 0, 0), (0, 90, 0), c="#FFB49B", n=9, m=5, glow=0.10)]
    mouth = m.cyl(0.045, 0.045, 0.012, (0.470, 0, 0), (0, 90, 0), c="#6B2A38", n=8)
    parts.append(mouth)
    tail = m.slab([(-0.36, 0.03), (-0.56, 0.20), (-0.62, 0.17), (-0.52, 0.0), (-0.62, -0.17), (-0.56, -0.20), (-0.36, -0.03)], 0.03, c=fin, glow=0.10)
    parts.append(tail.displace(lambda q: Vector((q.x, q.z, q.y))))
    bmesh.ops.reverse_faces(m.bm, faces=tail.faces)
    top = m.slab([(0.16, 0.18), (0.02, 0.33), (-0.20, 0.27), (-0.18, 0.13)], 0.028, c=fin, glow=0.10)
    parts.append(top.displace(lambda q: Vector((q.x, q.z, q.y))))
    bmesh.ops.reverse_faces(m.bm, faces=top.faces)
    for s in (-1, 1):
        parts.append(m.eye(Vector((0.29, 0.102 * s, 0.065)), unit(0.45, s, 0.25), 0.072, (0.0, 0.0), size=0.50, sub=1, glow=0.2))
    m.bm.normal_update()
    return m.join(*parts)


# ---------------------------------------------------------------- species
@model
def sky_satellite():
    m = Sky("sky_satellite")
    r = random.Random(4)
    gold = ["#FFC94F", "#FFE28C", "#F0AE3A", "#FFF0B8", "#F8BC48"]
    # crinkled gold foil
    k, s = 4, (0.60, 0.62, 0.74)
    for axis in range(3):
        for side in (-1, 1):
            co, fs = [], []
            for i in range(k + 1):
                for j in range(k + 1):
                    q = [0, 0, 0]
                    q[axis] = side * s[axis] / 2
                    u, v = (axis + 1) % 3, (axis + 2) % 3
                    q[u], q[v] = (i / k - 0.5) * s[u], (j / k - 0.5) * s[v]
                    if 0 < i < k and 0 < j < k:
                        q[axis] += r.uniform(-0.030, 0.022)
                        q[u] += r.uniform(-0.035, 0.035)
                        q[v] += r.uniform(-0.035, 0.035)
                    co.append(Vector(q))
            for i in range(k):
                for j in range(k):
                    a = i * (k + 1) + j
                    quad = (a, a + k + 1, a + k + 2, a + 1)
                    quad = quad if side > 0 else tuple(reversed(quad))
                    fs += [(quad[0], quad[1], quad[2]), (quad[0], quad[2], quad[3])]
            m.raw(co, fs, "mustard", FOIL, 0.06).paint(lambda ce, n: shade(r.choice(gold), r.uniform(0.92, 1.1)))
    for z in (-0.385, 0.385):
        m.box((0.68, 0.70, 0.07), (0, 0, z), c="#E9EEF8", mat=SOFTMETAL, bevel=0.015)
    # wings: one still perfect, one not
    blues = ["#2F78DC", "#4B97F2", "#2563C4", "#3B86E8"]
    for side in (-1, 1):
        m.tube([(0, 0.30 * side, 0), (0, 0.47 * side, 0)], 0.045, c=CHROME, mat=SOFTMETAL, n=6)
    good = solar(m, 1.02, 0.62, 2, 4, blues, seed=3)
    good.rotate(0, -38, 0).rotate(0, 0, 180).move(0, -0.45, 0)
    inner = solar(m, 0.51, 0.62, 2, 2, blues, seed=5)
    outer = solar(m, 0.51, 0.62, 2, 2, blues, skip=((1, 1),), broken=((0, 1),), seed=6)
    outer.rotate(58, 0, 9).move(0.02, 0.535, 0.0)
    m.join(inner, outer).rotate(0, 38, 0).move(0, 0.45, 0)
    # dish
    dish = m.lathe([(0.0, -0.02), (0.13, 0.0), (0.25, 0.06), (0.33, 0.15), (0.345, 0.155), (0.33, 0.175), (0.24, 0.085), (0.12, 0.028), (0.0, 0.012)],
                   c="#F4F6FC", mat=SATIN, n=14, glow=0.05)
    dish.paint(lambda ce, n: "#F4F6FC" if n.z > 0 else "#C4CDE2")
    feed = [m.tube([(0.27 * math.cos(a), 0.27 * math.sin(a), 0.10), (0, 0, 0.32)], 0.012, c=CHROME, n=4) for a in (0.4, 2.5, 4.6)]
    tip = m.ball(0.045, (0, 0, 0.32), c="coral", sub=1, glow=0.5)
    m.tube([(0.02, 0, 0.40), (0.05, 0, 0.60)], 0.040, c=CHROME, mat=SOFTMETAL, n=6)
    m.aim(m.join(dish, tip, *feed), (0.06, 0.0, 0.60), unit(0.75, -0.20, 0.66))
    # odds and ends
    m.lathe([(0.0, 0.0), (0.075, 0.0), (0.14, -0.13), (0.165, -0.13), (0.10, 0.02), (0.07, 0.05), (0.0, 0.05)], (0, 0, -0.47), c="#C3CCE2", mat=SOFTMETAL, n=10, glow=0.05)
    m.box((0.06, 0.24, 0.20), (0.32, -0.10, 0.12), c="#F4F6FC", mat=SATIN, bevel=0.012)
    m.cyl(0.075, 0.075, 0.09, (0.355, -0.10, 0.12), (0, 90, 0), c="#46506E", mat=GLOSS, n=10)
    m.cyl(0.050, 0.050, 0.10, (0.360, -0.10, 0.12), (0, 90, 0), c="#7FE6FF", mat=GLOSS, n=8, glow=0.5)
    m.box((0.05, 0.14, 0.14), (0.32, 0.17, -0.18), c="coral", mat=SATIN, bevel=0.01)
    m.tube([(-0.24, 0.24, 0.40), (-0.30, 0.30, 0.86)], 0.012, c=CHROME, n=4)
    m.ball(0.036, (-0.30, 0.30, 0.87), c="#FF5A48", sub=0, glow=0.9)
    m.tube(bezier((0.02, 0.98, -0.05), (0.10, 1.12, -0.22), (0.02, 1.02, -0.34), (0.10, 1.10, -0.46), 6), 0.013, c="coral", n=4)
    m.all().rotate(-9, 0, 0)
    m.wrap()


@model
def sky_fridge():
    m = Sky("sky_fridge")
    mint, light, deep = "#A9EFD6", "#E0FFF3", "#7CD0B4"
    W, H, D = 0.98, 1.84, 0.80
    out = rrect(W, H, 0.20, 4)
    n = len(out)

    def ring(x, f=1.0, w=None, h=None, dz=0.0, rad=0.20):
        o = out if w is None else rrect(w, h, rad, 4)
        return [Vector((x, y * f, z * f + dz)) for y, z in o]
    # shell with a real cavity: outside, front rim, lit walls, back wall
    ow, oh, oz = 0.76, 1.10, -0.27
    rings = [ring(-D / 2, 0.90), ring(-D / 2 + 0.05, 0.985), ring(-D / 2 + 0.10), ring(D / 2 - 0.02), ring(D / 2, 0.985),
             ring(D / 2, w=ow, h=oh, dz=oz, rad=0.09), ring(D / 2 - 0.05, w=ow - 0.04, h=oh - 0.04, dz=oz, rad=0.08),
             ring(-D / 2 + 0.14, w=ow - 0.10, h=oh - 0.10, dz=oz, rad=0.07)]
    p = m.loft(rings, mint, SATIN, 0.05)
    for j, f in enumerate(p.faces):
        band = j // n
        if j == len(p.faces) - 2:           # the back
            f[m.lcol] = Vector(col("#6CBFA5"))
        elif band >= 5:
            f[m.lcol] = Vector(col("#FFF3C4" if band == 6 else "#FFE9A6"))
            f[m.lglow] = 0.55
        elif band in (0, 1):
            f[m.lcol] = Vector(col(deep))
        elif band in (3, 4):
            f[m.lcol] = Vector(col(light))
    for y in (-0.34, 0.34):
        for x in (-0.28, 0.28):
            m.cyl(0.05, 0.065, 0.10, (x, y, -H / 2 - 0.04), c="#5C6684", n=8)

    def door(w, h, t):
        """Rounded door facing +X, its back at x = 0."""
        o, co = rrect(w, h, 0.15, 4), []
        for x, f in ((0.0, 0.97), (0.02, 1.0), (t - 0.035, 1.0), (t, 0.93)):
            sx, sz = f, 1 - (1 - f) * w / h
            co.append([Vector((x, y * sx, z * sz)) for y, z in o])
        d = m.loft(co, mint, SATIN, 0.05)
        k = len(o)
        for j, f in enumerate(d.faces):
            if j // k == 2:
                f[m.lcol] = Vector(col(light))
        d.faces[-2][m.lcol] = Vector(col("#FFF6DC"))  # lining
        return d

    def handle(z0, z1, y, x):
        g = m.tube([(x, y, z0), (x + 0.075, y, z0 + 0.03 * (1 if z1 > z0 else -1)), (x + 0.075, y, z1 - 0.03 * (1 if z1 > z0 else -1)), (x, y, z1)], 0.026,
                   c=CHROME, mat=SHINY, n=6, glow=0.05)
        return g
    # freezer door, closed, with the magnet collection
    fz = 0.62
    parts = [door(0.95, 0.50, 0.12).move(D / 2 + 0.005, 0, fz)]
    parts.append(handle(fz - 0.17, fz + 0.12, -0.38, D / 2 + 0.12))
    x = D / 2 + 0.13

    def magnet(outline, y, z, c, turn=0):
        g = m.slab(outline, 0.035, rot=(0, 0, turn), c=c, mat=SHINY, glow=0.12)
        return to_x(g).move(x, y, z)
    magnet(star_outline(0.115), -0.16, fz + 0.06, "#FFC83A", 12)
    magnet(heart_outline(0.095), 0.12, fz + 0.09, "coral", -10)
    magnet([(0.07 * math.cos(TAU * k / 10), 0.07 * math.sin(TAU * k / 10)) for k in range(10)], 0.33, fz - 0.04, "#4F9BE8")
    magnet([(-0.09, -0.05), (0.09, -0.07), (0.0, 0.09)], 0.05, fz - 0.13, "#8A6BD8", 8)
    m.box((0.02, 0.16, 0.12), (x - 0.008, -0.21, fz - 0.14), (4, 0, 0), c="#FFFDF6", glow=0.10)
    # main door, ajar
    d = [door(0.95, 1.20, 0.12), handle(0.20, 0.50, -0.38, 0.12)]
    d.append(m.box((0.10, 0.70, 0.16), (-0.055, 0.0, -0.36), c="#CFEFF6", mat=GLOSS, glow=0.10, bevel=0.012))
    d.append(m.box((0.10, 0.70, 0.13), (-0.055, 0.0, 0.10), c="#CFEFF6", mat=GLOSS, glow=0.10, bevel=0.012))
    d.append(m.lathe([(0.0, -0.30), (0.055, -0.30), (0.055, -0.10), (0.026, -0.02), (0.026, 0.03), (0.0, 0.03)], (-0.07, -0.18, 0.0), c="#FFFDF6", n=8, glow=0.10))
    d.append(m.lathe([(0.0, -0.30), (0.05, -0.30), (0.05, -0.12), (0.02, -0.05), (0.0, -0.03)], (-0.07, 0.03, 0.0), c="coral", n=8, glow=0.10))
    d.append(m.box((0.08, 0.12, 0.14), (-0.07, 0.10, 0.22), (0, 0, 8), c="#FFD25E", glow=0.10, bevel=0.012))
    d = m.join(*d).move(0, -0.475, 0)     # hinge at the origin
    g = [d]
    m.join(*g).rotate(0, 0, 58).move(D / 2 + 0.01, 0.475, -0.26)
    # shelves and what is on them
    for z in (-0.10, -0.46):
        m.box((0.50, 0.66, 0.03), (0.06, 0, z), c="#D9F6FB", mat=GLOSS, glow=0.35)
    guest = fish(m, "#FF6A4F")
    for f in guest.faces:
        f[m.lglow] = max(f[m.lglow], 0.22)
    guest.scale(0.80).rotate(0, -4, -10).move(0.22, -0.06, 0.055)
    cheese = m.slab([(-0.13, -0.10), (0.15, 0.0), (-0.13, 0.10)], 0.13, (0.10, 0.14, -0.375), (0, 0, -35), c="#FFCB45", glow=0.45)
    cheese.paint(facets("#FFD65E", 0.9, 1.2, 3))
    m.cyl(0.075, 0.075, 0.19, (0.16, -0.20, -0.35), c="#8FF06A", mat=GLOSS, n=8, glow=0.75)   # contents unknown
    m.cyl(0.080, 0.080, 0.035, (0.16, -0.20, -0.24), c="coral", n=8)
    m.lathe([(0.0, 0.0), (0.10, 0.0), (0.16, 0.05), (0.17, 0.12), (0.0, 0.14)], (0.12, 0.10, -0.77), c="#FF9E6A", n=9, glow=0.35)
    m.box((0.2, 0.16, 0.15), (0.12, -0.18, -0.71), c="#6FC4F2", glow=0.35, bevel=0.015)
    m.ball(0.05, (-0.02, 0.0, 0.235), c="#FFFBE0", sub=1, glow=1.0)
    # side and back trimmings
    m.box((0.02, 0.50, 0.70), (-D / 2 - 0.01, 0, -0.35), c="#5C6684")
    for i in range(6):
        m.box((0.03, 0.54, 0.03), (-D / 2 - 0.03, 0, -0.62 + i * 0.11), c="#8E98B4")
    m.all().rotate(0, -7, 0)
    m.wrap()


@model
def sky_roadster():
    m = Sky("sky_roadster")
    red, dark, hi = "#E8393D", "#B3262F", "#FA7062"
    secs = [(-1.22, 0.34, 0.33, 0.17, 0), (-1.12, 0.46, 0.43, 0.10, 0), (-0.88, 0.53, 0.50, 0.06, 0), (-0.60, 0.55, 0.53, 0.05, 1),
            (-0.20, 0.55, 0.51, 0.05, 1), (0.18, 0.55, 0.53, 0.05, 1), (0.60, 0.53, 0.52, 0.06, 0), (0.92, 0.48, 0.45, 0.08, 0),
            (1.12, 0.41, 0.38, 0.11, 0), (1.20, 0.31, 0.30, 0.17, 0)]
    rings = []
    for x, w, top, bot, pit in secs:
        half = [(w * 0.80, bot), (w * 0.99, bot + 0.09), (w * 0.99, lerp(bot, top, 0.72)), (w * 0.86, top)]
        half += [(w * 0.76, top + 0.004), (w * 0.72, 0.17)] if pit else [(w * 0.62, top + 0.025), (w * 0.22, top + 0.042)]
        rings.append([Vector((x, y, z)) for y, z in half] + [Vector((x, -y, z)) for y, z in reversed(half)])
    n = len(rings[0])
    p = m.loft(rings, red, SHINY, 0.05)
    for j, f in enumerate(p.faces):
        i, k = divmod(j, n)
        if j < n * (len(rings) - 1):
            side = -1 if k == n - 1 else min(k, n - 2 - k)
            inside = (secs[i][4] and secs[i + 1][4] and side >= 4) or (secs[i][4] != secs[i + 1][4] and side >= 5)
            c = {-1: ("#7F8BB4", "#97A3C8")[i % 2], 0: dark, 1: red, 2: hi}.get(side, red)
            if side == 1 and 1 <= i <= 7:
                c = CREAM
            f[m.lcol] = Vector(col("#7A4A3C" if inside else c))
            if side == -1:
                f[m.lglow] = 0.14
    # fenders and wheels
    for x in (-0.76, 0.74):
        for s in (-1, 1):
            fen = m.ball(1.0, (x, 0.45 * s, 0.28), c=red, sub=1, scale=(0.37, 0.165, 0.25), mat=SHINY, glow=0.05)
            fen.paint(lambda ce, nn: red if nn.z > -0.3 else dark)
            wheel = m.lathe([(0.0, -0.075), (0.21, -0.07), (0.228, 0.02), (0.195, 0.075), (0.150, 0.080), (0.090, 0.085), (0.050, 0.110), (0.0, 0.125)], n=12)
            wheel.paint(lambda ce, nn: (lambda q: "coral" if q < 0.05 else (CHROME if q < 0.092 else ("#FFF8EA" if q < 0.152 and ce.z > 0 else "#4B5474")))(math.hypot(ce.x, ce.y)),
                        glow=0.05)
            m.aim(wheel, (x, 0.53 * s, 0.085), (0, s, 0), X)
    # chrome and lights
    for s in (-1, 1):
        lamp = m.lathe([(0.0, -0.12), (0.10, 0.0), (0.112, 0.03), (0.085, 0.032)], c=CHROME, mat=SHINY, n=10, glow=0.05)
        m.aim(lamp, (1.07, 0.33 * s, 0.375), unit(1, 0.10 * s, 0.10))
        m.dome((1.10, 0.333 * s, 0.378), unit(1, 0.10 * s, 0.10), 0.088, 0.04, c="#FFF3B8", glow=1.0, sides=10, sink=0)
        m.dome((-1.18, 0.29 * s, 0.31), (-1, 0.15 * s, 0), 0.06, 0.03, c="#FF4A3C", glow=0.9, sides=7, sink=0)
    for q in (1.0, -1.0):
        m.tube([(1.10 * q, -0.46, 0.17), (1.26 * q, -0.26, 0.17), (1.26 * q, 0.26, 0.17), (1.10 * q, 0.46, 0.17)], 0.040, c=CHROME, mat=SHINY, n=5, glow=0.05)
    grille = to_x(m.slab([(0.21 * math.cos(TAU * k / 12), 0.080 * math.sin(TAU * k / 12)) for k in range(12)], 0.05, c=CHROME, mat=SHINY, glow=0.05))
    grille.move(1.20, 0, 0.265)
    for k in range(-2, 3):
        m.box((0.02, 0.024, 0.125 - 0.012 * k * k), (1.228, 0.068 * k, 0.265), c="#4A5372")
    # the view most anglers get: axles, exhaust and tasteful neon
    neon = [(0.47, -0.33, 0.035), (0.47, 0.33, 0.035), (-0.50, 0.33, 0.035), (-0.50, -0.33, 0.035)]
    for a, b in zip(neon, neon[1:] + neon[:1]):
        m.tube([a, b], 0.030, c="#3FE4FF", n=3, glow=0.75)
    for x in (-0.76, 0.74):
        m.tube([(x, -0.46, 0.075), (x, 0.46, 0.075)], 0.036, c=CHROME, mat=SOFTMETAL, n=4, glow=0.05)
    m.ball(0.095, (-0.76, 0, 0.070), c="mustard", sub=0, mat=SATIN, glow=0.05)
    m.tube([(0.60, 0.10, 0.045), (-0.86, 0.17, 0.0), (-1.24, 0.20, 0.06)], [0.036, 0.040, 0.050], c="#EEF2FB", mat=SOFTMETAL, n=4, glow=0.05)
    # low windscreen
    low = [Vector((0.30 + dx, y, 0.535)) for dx, y in ((0.0, -0.40), (0.05, 0.0), (0.0, 0.40))]
    top = [Vector((0.17 + dx, y, 0.72)) for dx, y in ((0.0, -0.35), (0.05, 0.0), (0.0, 0.35))]
    m.raw(low + top, [(0, 1, 4, 3), (1, 2, 5, 4), (3, 4, 1, 0), (4, 5, 2, 1)], "#C9F1FA", GLASS, 0.30)
    m.tube([low[0], top[0], top[1], top[2], low[2]], 0.022, c=CHROME, mat=SHINY, n=4, glow=0.05)
    for s in (-1, 1):
        m.box((0.34, 0.33, 0.12), (-0.24, 0.19 * s, 0.24), c=CREAM, mat=SATIN)
        m.box((0.13, 0.34, 0.44), (-0.49, 0.19 * s, 0.46), (0, -14, 0), c=CREAM, bevel=0.04, mat=SATIN)
    m.torus(0.120, 0.018, (0.09, -0.19, 0.545), (0, -58, 0), c="#FFF8EA", n=10, m=4, glow=0.05)
    m.tube([(0.09, -0.19, 0.545), (0.24, -0.19, 0.44)], 0.018, c=CHROME, n=4)
    # the driver has been waiting for a while: elbow on the door, helmet in hand
    suit, glove = "#FBF6EA", "#8FA8DA"
    body = m.lathe([(0.0, 0.22), (0.14, 0.24), (0.165, 0.42), (0.145, 0.60), (0.08, 0.68), (0.0, 0.68)], c=suit, n=9, mat=SATIN, glow=0.04)
    body.scale(0.95, 1.10, 1.0).rotate(-4, -8, 0).move(-0.26, -0.19, 0.03)
    m.box((0.06, 0.16, 0.13), (-0.125, -0.19, 0.52), (0, -8, 0), c=glove)
    m.ball(0.026, (-0.090, -0.15, 0.545), c="#6BFF9A", sub=0, glow=0.9)
    head = [m.globe(0.235, c=suit, u=12, v=8, mat=GLOSS, glow=0.06)]
    visor = m.globe(0.215, (0.040, 0, -0.005), c="sky", u=12, v=6, scale=(1.0, 0.97, 0.70), mat=GLASS, glow=0.14)
    m.vpaint(visor, lambda q, nn: ramp([(-0.12, "#2A4A93"), (0.0, "#3F78C4"), (0.07, "#7FD3EE"), (0.13, "#E6FBFF")], q.z + 0.25 * q.y))
    head += [visor] + [m.cyl(0.066, 0.066, 0.05, (0, 0.228 * s, 0), (90, 0, 0), c="coral", n=8) for s in (-1, 1)]
    m.join(*head).rotate(19, 10, -8).move(-0.215, -0.255, 0.925)
    m.torus(0.115, 0.032, (-0.285, -0.20, 0.725), c=glove, n=9, m=4)
    m.tube([(-0.26, -0.34, 0.62), (-0.17, -0.56, 0.575), (-0.14, -0.55, 0.64), (-0.13, -0.45, 0.78)], [0.066, 0.064, 0.058, 0.052], c=suit, n=6, mat=SATIN, glow=0.04)
    m.ball(0.075, (-0.125, -0.43, 0.80), c=glove, sub=0)
    m.tube([(-0.26, -0.05, 0.61), (-0.13, -0.01, 0.51), (0.03, -0.09, 0.55)], [0.064, 0.058, 0.050], c=suit, n=6, mat=SATIN, glow=0.04)
    m.ball(0.066, (0.06, -0.105, 0.565), c=glove, sub=0)
    m.all().rotate(0, -9, 0)
    m.wrap()


@model
def sky_booster():
    m = Sky("sky_booster")
    r = random.Random(5)
    n = 16
    white, ink = "#FBF6EA", "#4A5788"
    R = 0.33
    # (z, radius); every row between two heights gets its own paint job
    rows = [(-0.84, 0.0), (-0.86, R * 0.72), (-0.78, R), (-0.62, R), (-0.46, R), (-0.30, R), (-0.10, R), (0.04, R), (0.18, R), (0.32, R), (0.35, R * 1.06), (0.42, R * 1.06), (0.45, R),
            (0.66, R), (0.70, R * 1.05), (0.76, R * 1.05), (0.78, R), (0.98, R)]
    hull = m.lathe([(q, z) for z, q in rows], n=n, mat=SATIN, glow=0.05)

    def paint(ce, nn):
        k = int((math.atan2(ce.y, ce.x) % TAU) / TAU * n)
        z = ce.z
        if z > 0.77:
            c = "#C6CEE2" if (k % 2) else "#DDE4F2"
        elif 0.66 < z < 0.77 or 0.33 < z < 0.45:
            c = "coral"
        elif 0.45 < z < 0.66:
            c = white
        elif 0.04 < z < 0.33:
            c = ink if (k // 2 + int((z - 0.04) / 0.14)) % 2 else white
        else:
            c = white
        soot = smooth(-0.05, -0.75, z + 0.10 * math.sin(k * 2.4) + r.uniform(-0.04, 0.04))
        c = mix(c, "#80666A", soot * 0.86)
        return shade(c, r.uniform(0.94, 1.05))
    hull.paint(paint)
    # torn open top: ragged skirt with a dark inside
    top = []
    for k in range(n):
        a = TAU * k / n
        top.append((math.cos(a), math.sin(a), 0.98 + (0.13 if k % 3 == 0 else 0.0) + r.uniform(-0.02, 0.08)))
    outer = [Vector((x * R, y * R, z)) for x, y, z in top]
    lowo = [Vector((x * R, y * R, 0.975)) for x, y, z in top]
    inner = [Vector((x * R * 0.93, y * R * 0.93, z - 0.01)) for x, y, z in top]
    lowi = [Vector((x * R * 0.90, y * R * 0.90, 0.72)) for x, y, z in top]
    p = m.loft([lowo, outer, inner, lowi], "#C6CEE2", SOFTMETAL, caps=(False, True))
    p.paint(lambda ce, nn: "#8E7B86" if (ce.x * nn.x + ce.y * nn.y) < 0 or nn.z > 0.9 else shade("#D2D9EA", r.uniform(0.92, 1.05)))
    m.dome((0, 0, 0.72), Z, R * 0.80, 0.16, c="#F0B14A", sides=12, mat=SOFTMETAL, sink=0)     # the empty tank
    # engine
    bell = [(0.10, -0.86), (0.095, -0.93), (0.15, -1.02), (0.225, -1.14), (0.275, -1.28), (0.255, -1.28), (0.205, -1.14), (0.13, -1.02), (0.07, -0.95), (0.0, -0.93)]
    e = m.lathe(list(reversed(bell)), n=14, c="#B7774E", mat=SOFTMETAL)
    e.paint(lambda ce, nn: ramp([(-1.28, "#FF8A3C"), (-1.10, "#FFB347"), (-0.93, "#FFF0B0")], ce.z) if (ce.x * nn.x + ce.y * nn.y) < 0 or abs(ce.z + 0.94) < 0.02
            else shade(mix("#C98455", "#7A5A60", smooth(-1.28, -0.90, ce.z)), r.uniform(0.9, 1.12)),
            glow=lambda ce, nn: 0.60 if (ce.x * nn.x + ce.y * nn.y) < 0 else 0.03)
    for z, q in ((-1.06, 0.180), (-1.17, 0.243)):
        m.torus(q, 0.016, (0, 0, z), c="#D9A07A", n=14, m=4)
    for k in range(4):
        a = math.radians(45 + 90 * k)
        m.tube([(0.24 * math.cos(a), 0.24 * math.sin(a), -0.80), (0.15 * math.cos(a), 0.15 * math.sin(a), -1.03)], 0.018, c="#A9B3CC", n=4)
    # fins
    for k in range(4):
        fin = m.slab([(0.0, 0.12), (0.0, -0.36), (0.36, -0.58), (0.39, -0.32)], 0.050, c="coral", mat=SATIN, bevel=0.010, glow=0.05)
        fin.paint(lambda ce, nn: shade(mix("#F2604B", "#8E5058", smooth(-0.10, -0.60, ce.y) * 0.6), r.uniform(0.95, 1.06)))
        fin.displace(lambda q: Vector((q.x, q.z, q.y)))
        bmesh.ops.reverse_faces(m.bm, faces=fin.faces)
        m.bm.normal_update()
        fin.move(R - 0.02, 0, -0.42).rotate(0, 0, 90 * k + 22)
    # cable tunnel and hatch
    m.box((0.05, 0.075, 1.02), (R + 0.01, 0, -0.10), c="#E2E7F3", mat=SOFTMETAL, bevel=0.012).rotate(0, 0, -67)
    m.dome((R * math.cos(math.radians(-22)), R * math.sin(math.radians(-22)), 0.555), polar(0, -22), 0.075, 0.02, c="#8FA2C8", sides=8)
    m.dome((R * math.cos(math.radians(-22)) * 1.03, R * math.sin(math.radians(-22)) * 1.03, 0.555), polar(0, -22), 0.045, 0.02, c="#FFE08A", sides=8, glow=0.9)
    # lie across the picture with the engine turned towards the viewer
    axis = unit(-0.62, 0.62, 0.62)
    m.aim(m.all(), (0, 0, 0), axis, (1, 0, 0))
    m.wrap()


@model
def sky_station():
    m = Sky("sky_station")
    r = random.Random(3)
    shell = ["#FBF8EE", "#E4E9F4", "#FFFDF6", "#D3DBEB"]

    def can(L, R, stripe, n=10):
        """Module along X, centred on the origin."""
        e = R * 0.42
        prof = [(R * 0.55, -L / 2), (R, -L / 2 + e), (R, -L * 0.17), (R * 1.05, -L * 0.16), (R * 1.05, -L * 0.04), (R, -L * 0.03), (R, L / 2 - e), (R * 0.55, L / 2)]
        p = m.lathe(prof, n=n, mat=SATIN, glow=0.05)
        p.paint(lambda ce, nn: shade(stripe if -L * 0.165 < ce.z < -L * 0.035 else r.choice(shell), r.uniform(0.95, 1.05)))
        caps = [m.cyl(R * 0.55, R * 0.55, 0.03, (0, 0, s * L / 2), c="#8E98B4", n=n) for s in (-1, 1)]
        return m.join(p, *caps).displace(lambda q: Vector((q.z, q.x, q.y)))
    can(1.30, 0.36, "coral", 12)
    can(0.95, 0.27, "#3FB0A4").rotate(0, 80, 0).move(0.12, 0.0, -0.62)
    can(0.72, 0.25, "mustard").rotate(0, 0, 90).rotate(18, 0, 0).move(-0.42, 0.50, 0.12)
    node = m.ball(0.40, (-0.66, 0, 0), sub=1, mat=SATIN, glow=0.05)
    node.paint(lambda ce, nn: shade(r.choice(shell), r.uniform(0.92, 1.03)))
    # docking port in front, somebody left the light on
    m.lathe([(0.20, 0.62), (0.26, 0.67), (0.26, 0.74), (0.17, 0.80), (0.0, 0.80)], c="#AEB9D4", n=10, mat=SOFTMETAL).displace(lambda q: Vector((q.z, q.x, q.y)))
    m.dome((0.803, 0, 0), X, 0.135, 0.03, c="#FFE08A", glow=1.0, sides=10, sink=0)
    skin = Skin(m)
    for o, d in (((0.36, 0, 0), (0.0, -1, 0.42)), ((0.10, 0, 0), (0.0, -1, 0.42)), ((0.40, 0, 0), (0, 0.75, 0.7)), ((-0.68, 0, 0), (-0.35, -0.9, 0.3)),
                 ((0.10, 0, -0.74), (0.30, -1, 0.1)), ((0.14, 0, -0.60), (0.9, 0.55, 0.1)), ((-0.40, 0.62, 0.16), (0.8, 0.1, 0.65))):
        at, nn = skin.cast(Vector(o) + unit(d) * 5, -unit(d))
        m.dome(at, nn, 0.100, 0.026, c="#8E9ABA", sides=8, sink=0)
        m.dome(at + nn * 0.016, nn, 0.074, 0.026, c="#FFDF7E", glow=1.0, sides=8, sink=0)
    # a hole that should not be there
    at, nn = skin.cast((-0.20, -5, 0.2), (0, 5, -0.2))
    m.spark(at + nn * 0.006, nn, 0.20, c="#7D86A8", points=7, inner=0.62, h=0.006)
    m.spark(at + nn * 0.016, nn, 0.135, c="#2C3358", points=6, inner=0.6, h=0.004)
    # truss
    ty, tz = 1.40, 0.50
    a, b, top = Vector((-0.12, 0, 0)), Vector((0.12, 0, 0)), Vector((0, 0, 0.20))
    for q in (a, b, top):
        m.tube([q + Vector((0, -ty, tz)), q + Vector((0, ty, tz))], 0.026, c="#DCE3F1", mat=SOFTMETAL, n=4, glow=0.05)
    k = 6
    for i in range(k):
        y0, y1 = -ty + 2 * ty * i / k, -ty + 2 * ty * (i + 1) / k
        up, dn = (y0, y1) if i % 2 else (y1, y0)
        for q in (a, b):
            m.tube([q + Vector((0, dn, tz)), top + Vector((0, up, tz))], 0.017, c="#B7C1D9", n=3)
    m.box((0.22, 0.26, 0.28), (0, 0, 0.42), c="#B7C1D9", mat=SOFTMETAL)
    # solar wings in several states of despair
    amber = ["#FFAE42", "#FFCB6B", "#F0922F", "#FFBC55"]
    for i, (y, s, skip, broken, bend, twist) in enumerate(((-1.17, 1, (), (), 48, 0), (-1.17, -1, ((0, 2), (1, 2)), ((0, 1),), 40, 13), (1.17, 1, ((1, 2),), ((0, 2),), 62, -15),
                                                           (1.17, -1, ((0, 1),), ((1, 2),), 48, 0))):
        w = solar(m, 0.78, 0.50, 2, 3, amber, skip, broken, frame="#EEF1F9", t=0.036, seed=10 + i)
        w.displace(lambda q: Vector((q.y + 0.13, -q.x, q.z))).rotate(0, twist, 0 if s > 0 else 180)
        w.rotate(bend, 0, 0).move(0, y, tz + 0.05)
    # radiator, mast, loose cable
    m.box((0.52, 0.035, 0.34), (-0.30, 0.02, 0.86), c="#FFFDF6", mat=SATIN, glow=0.05)
    for i in range(3):
        m.box((0.02, 0.05, 0.34), (-0.43 + i * 0.13, 0.02, 0.86), c="#B8C2D8")
    m.tube([(-0.74, 0, 0.34), (-0.80, -0.05, 0.82)], 0.018, c="#DCE3F1", n=4)
    m.ball(0.055, (-0.80, -0.05, 0.84), c="#FF5A48", sub=0, glow=1.0)
    m.tube(bezier((0.20, 0.02, -1.08), (0.30, -0.10, -1.24), (0.06, 0.05, -1.28), (0.22, 0.0, -1.42), 6), 0.022, c="coral", n=4)
    m.all().rotate(8, -10, 0)
    m.wrap()


@model
def sky_ironmoon():
    m = Sky("sky_ironmoon")
    r = random.Random(14)
    m.ball(0.965, sub=1, c="#56618A", mat=SOFTMETAL)
    tones = ["#A9B6D2", "#C0CBE1", "#94A3C4", "#D3DBEB", "#B2BEDA"]
    odd = ["#E39A66", "#5FBDB0", "#D27A48", "#F0BE5E"]

    def rivet(d, q):
        s = 0.030
        n = d.normalized()
        t = n.cross(Z).normalized() * s
        u = n.cross(t)
        m.raw([n * q + t, n * q + u, n * q - t, n * q - u, n * (q + 0.024)], [(0, 1, 4), (1, 2, 4), (2, 3, 4), (3, 0, 4)], "#F4F7FD", SOFTMETAL, 0.05)

    def patch(la0, la1, lo0, lo1, c, seed, lift, nu=3):
        """Curved plate with light bevelled edges and a rivet in every corner."""
        k = 1 / max(0.25, math.cos(math.radians((la0 + la1) / 2)))

        def at(u, v, q, e):
            return polar(lerp(la0 + e, la1 - e, v), lerp(lo0 + e * k, lo1 - e * k, u)) * q
        border = [(i / nu, 0) for i in range(nu + 1)] + [(1 - i / nu, 1) for i in range(nu + 1)]
        n = len(border)
        co = [at(u, v, 0.955, 0.6) for u, v in border] + [at(u, v, lift, 2.3) for u, v in border]
        fs = [(a, (a + 1) % n, (a + 1) % n + n, a + n) for a in range(n)] + [(n + i, n + i + 1, 2 * n - 2 - i, 2 * n - 1 - i) for i in range(nu)]
        p = m.raw(co, fs, c, SOFTMETAL, 0.04)
        rr = random.Random(seed)
        for j, f in enumerate(p.faces):
            f[m.lcol] = Vector(shade(c, 1.30 if j < n else rr.uniform(0.95, 1.07)))
        for u, v in ((0, 0), (1, 0), (1, 1), (0, 1)):
            rivet(at(u, v, 1.0, 5.4), lift - 0.004)
    bands = [(-68, -38, 7), (-38, -9, 9), (9, 38, 9), (38, 68, 7)]
    lit = [(2, 0), (1, 7), (3, 5), (0, 2), (2, 4)]
    lamps = []
    for bi, (a, b, k) in enumerate(bands):
        off = (0, 21, -8, 13)[bi]
        for i in range(k):
            lo0, lo1 = off + 360 / k * i, off + 360 / k * (i + 1)
            c = r.choice(tones) if r.random() > 0.26 else r.choice(odd)
            patch(a, b, lo0, lo1, tones[3] if (bi, i) in lit else c, bi * 20 + i, 1.0 + r.uniform(-0.006, 0.014))
            if (bi, i) in lit:
                lamps.append(polar((a + b) / 2, (lo0 + lo1) / 2) * 0.985)
    for s in (-1, 1):  # caps with a valve
        cap = m.lathe([(0.41, 0.0), (0.385, 0.085), (0.0, 0.125)], c=tones[1], mat=SOFTMETAL, n=12, glow=0.04)
        cap.paint(lambda ce, nn: shade(tones[1], 1.25 if ce.z < 0.08 else r.uniform(0.94, 1.05)))
        m.aim(cap, (0, 0, 0.885 * s), (0, 0, s))
        for i in range(6):
            rivet(polar(71.0 * s, 60 * i + 10), 0.996)
        m.aim(m.lathe([(0.14, 0.0), (0.12, 0.07), (0.0, 0.07)], c="#F0BE5E", mat=SOFTMETAL, n=8), (0, 0, 1.0 * s), (0, 0, s))
        m.torus(0.09, 0.024, (0, 0, 1.085 * s), c="#FF7A55", n=8, m=4)
    belt = m.lathe([(0.94, -0.150), (1.035, -0.118), (1.035, 0.118), (0.94, 0.150)], n=24, mat=SOFTMETAL, glow=0.05)
    belt.paint(lambda ce, nn: shade("#EBB24E", 1.28 if abs(ce.z) > 0.118 else r.uniform(0.94, 1.06)))
    for i in range(12):
        d = polar(0, 30 * i + 7.5)
        if i % 4 == 0:
            lamps.append(d * 1.020)
        else:
            m.aim(m.lathe([(0.055, 0.0), (0.045, 0.045), (0.0, 0.045)], c="#FFEDBE", mat=SOFTMETAL, n=6, glow=0.05), d * 1.022, d)
    for i, d in enumerate(lamps):
        n, R = d.normalized(), d.length
        c = ("#FFD96A", "#7DF0FF", "#FFD96A", "#FF9A5C", "#FFD96A")[i % 5]
        m.aim(m.lathe([(0.150, 0.0), (0.128, 0.060), (0.094, 0.030)], c="#FFCF6B", mat=SOFTMETAL, n=10, glow=0.05), n * R, n)
        m.dome(n * (R + 0.026), n, 0.098, 0.022, c=c, glow=1.0, sides=10, sink=0)
    m.wrap()


@model
def sky_dyson():
    m = Sky("sky_dyson")
    r = random.Random(6)
    star = m.ball(0.33, sub=1, c="#FFF2B0", glow=1.0)
    star.paint(lambda ce, n: r.choice(["#FFF6C8", "#FFE07A", "#FFEFA6", "#FFD257"]))
    for d in fibonacci(12, 0.5):               # little flares
        t = d.orthogonal().normalized() * 0.085
        u = d.cross(t)
        m.raw([d * 0.28 + t, d * 0.28 - t * 0.5 + u * 0.87, d * 0.28 - t * 0.5 - u * 0.87, d * r.uniform(0.43, 0.54)], [(0, 1, 3), (1, 2, 3), (2, 0, 3)], "#FFC23E", glow=1.0)
    axis = unit(-0.42, 0.10, -0.78)            # the finished half is a bowl, open towards the viewer
    gold = ["#FFCB62", "#FFE096", "#F5B64C", "#E6ECF8", "#C9D6F0"]
    for s, q in voronoi(geodesic(3), 0):
        k = s.dot(axis)
        edge = k + 0.30 * noise.noise(s * 2.3 + Vector((3.1, 0, 0)))
        if edge < -0.06:
            continue
        lattice = edge < 0.16 and r.random() < 0.55
        a, b, n = inset(s, q, 0.012), inset(s, q, 0.056), len(q)
        rows = [[d * 0.945 for d in b], [d * 0.945 for d in a], [d * 1.0 for d in a], [d * 1.004 for d in b]]
        if lattice:
            rows.append(rows[0])
        p = m.loft(rows, "#F6F8FD", SOFTMETAL, 0.10, caps=(not lattice, not lattice))
        base = r.choice(gold)
        for j, f in enumerate(p.faces):
            if j // n == 0 or j // n == 3 and lattice:
                f[m.lcol], f[m.lglow] = Vector(col("#FFC56A")), 0.42
            if not lattice and j == len(p.faces) - 2:          # inside, lit by the star
                f[m.lcol], f[m.lglow] = Vector(shade("#FF9F47", r.uniform(0.92, 1.18))), 0.55
            if not lattice and j == len(p.faces) - 1:
                f[m.lcol] = Vector(shade(base, r.uniform(0.94, 1.1)))
                f[m.lrough] = 0.25
        if edge < 0.05 and r.random() < 0.6:                   # drifting apart at the broken edge
            p.rotate(r.uniform(-18, 18), r.uniform(-18, 18), 0, about=s).move(*((s - axis * 0.7) * r.uniform(0.04, 0.12)))
    m.ao = 0.3
    m.wrap()
