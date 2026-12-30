"""The boss catches, seen huge and close: Halley's Comet, Ceres, Pluto, Mars, Saturn and its ring."""
from sky_common import *
from sky_ice import banded, decal



def blotch(m, r, pos, n, size, c, glow, k=9, h=0.004):
    """Irregular flat patch lying on a surface."""
    a0 = r.uniform(0, TAU)
    rim = [size * r.uniform(0.72, 1.18) for _ in range(k)]
    co = [Vector((0, 0, h))] + [Vector((math.cos(a0 + TAU * i / k) * q, math.sin(a0 + TAU * i / k) * q, h * 0.4)) for i, q in enumerate(rim)]
    return m.aim(m.raw(co, [(0, 1 + i, 1 + (i + 1) % k) for i in range(k)], c, SATIN, glow), pos, n)


def walk(r, start, heading, steps, step, wander):
    """A wandering path of directions: start direction, heading direction, number and size of steps in radians."""
    d, out = Vector(start).normalized(), []
    t = (Vector(heading) - d * Vector(heading).dot(d)).normalized()
    for _ in range(steps):
        out.append(d.copy())
        side = d.cross(t)
        t = (t + side * r.uniform(-wander, wander)).normalized()
        d = (d * math.cos(step) + t * math.sin(step)).normalized()
        t = (t - d * t.dot(d)).normalized()
    return out


def near(d, path):
    return min(d.angle(q) for q in path)


# ---------------------------------------------------------------- Halley
@model
def whopper_halley():
    m = Sky("whopper_halley")
    r = random.Random(1986)
    # the outline of a peanut, walked from one end to the other at even speed (long axis is Y)
    A, RA, B, RB, neck = -0.46, 0.56, 0.60, 0.43, 0.335
    raw = []
    for i in range(400):
        y = lerp(A - RA, B + RB, i / 399)
        a = math.sqrt(max(0.0, RA * RA - (y - A) ** 2))
        b = math.sqrt(max(0.0, RB * RB - (y - B) ** 2))
        k = 9.0
        mid = neck * smooth(A - 0.1, A + 0.25, y) * smooth(B + 0.1, B - 0.25, y)
        raw.append((y, math.log(math.exp(k * a) + math.exp(k * b) + math.exp(k * mid) - 2 * math.exp(0) if max(a, b, mid) > 0.02 else 1.0) / k if max(a, b, mid) > 0.02 else 0.0))
    raw[0], raw[-1] = (raw[0][0], 0.0), (raw[-1][0], 0.0)
    run = [0.0]
    for p, q in zip(raw, raw[1:]):
        run.append(run[-1] + math.hypot(q[0] - p[0], q[1] - p[1]))

    def outline(u):
        s = clamp(u) * run[-1]
        i = max(1, min(len(run) - 1, int(np.searchsorted(run, s))))
        t = (s - run[i - 1]) / max(1e-9, run[i] - run[i - 1])
        y, q = lerp(raw[i - 1][0], raw[i][0], t), lerp(raw[i - 1][1], raw[i][1], t)
        dy, dq = raw[i][0] - raw[i - 1][0], raw[i][1] - raw[i - 1][1]
        n = math.hypot(dy, dq) or 1.0
        return y, q, -dq / n, dy / n      # position and outward normal

    def shape(d, h):
        u = 0.5 + math.asin(clamp(d.y, -1, 1)) / math.pi
        y, q, ny, nq = outline(u)
        s = math.hypot(d.x, d.z)
        e = Vector((d.x / s, 0, d.z / s)) if s > 1e-6 else Vector((1, 0, 0))
        p = e * (q + h * nq * (1 if s > 1e-6 else 0)) + Vector((0, y + h * ny, 0))
        return Vector((p.x * 1.08, p.y, p.z * 0.94 + 0.05 * math.sin(p.y * 2.2)))

    o = Orb(5)
    cracks = [walk(r, polar(34, -30), (-0.2, 1, -0.35), 13, 0.085, 0.55), walk(r, polar(2, -62), (0.4, 1, 0.55), 12, 0.080, 0.6), walk(r, polar(-34, 6), (0.1, 1, 0.5), 11, 0.080, 0.55),
              walk(r, polar(60, 120), (-1, 0.1, -0.4), 11, 0.085, 0.6), walk(r, polar(10, 160), (0.1, -1, -0.5), 12, 0.085, 0.6), walk(r, polar(-50, 200), (0.6, -0.8, 0), 10, 0.085, 0.6)]
    kept = []
    for c in cracks:
        for i, d in enumerate(c):         # stop before running into another crack
            if kept and near(d, kept) < 0.15:
                c = c[:i]
                break
        if len(c) < 5:
            continue
        n = len(c)
        w = [0.036 * math.sin(math.pi * i / (n - 1)) ** 0.6 * r.uniform(0.75, 1.3) for i in range(n)]
        o.band(c, w, [(-1.0, 0.012, 1), (0.05, -0.050, 2), (1.0, 0.012, 1)], 0.030)
        kept += c
    # vents on the side that has seen the sun
    vents = [polar(30, -46), polar(16, 34), polar(-14, -20), polar(52, 14), polar(-26, 58), polar(8, -84)]
    vents = [d for d in vents if near(d, kept) > 0.17]
    for d in vents:
        o.crater(d, 0.115, depth=0.62, rim=0.30, floor=0.52, n=10, skirt=1.35, tag=2)
    far = lambda s: (lambda d: near(d, kept) > s + 0.05)
    for s in (0.24, 0.21, 0.19, 0.17, 0.16, 0.15, 0.14, 0.13, 0.12, 0.11, 0.10, 0.10, 0.09, 0.09, 0.08, 0.08, 0.08, 0.07, 0.07, 0.07):
        d = o.free_spot(s * 1.36, ok=far(s * 1.36), gap=1.05)
        if d:
            o.crater(d, s, depth=0.36, rim=0.12, spacing=0.085)

    def rugged(d):
        q = Vector((d.x, d.y * 2.2, d.z))
        return 1.0 + 0.075 * fbm(q, 1.6, 4.0, 3) + 0.030 * fbm(q, 5.0, 9.0, 2)
    o.base = rugged
    o.fill(0.062, 14)
    p = o.build(m, shape=shape, glow=0.04)
    ground = patches(["#5F557E", "#786B97", "#9482A6", "#6B6089"], 1.7, 6, 0.05)
    snow_off = 31.0
    for i, f in enumerate(p.faces):
        d = o.face_dir(i)
        tags = o.face_tags(i)
        q = Vector((d.x, d.y * 2.2, d.z))
        c, g = ground(q, None), 0.07
        s = fbm(q, 1.15, snow_off, 3) + 0.30 * f.normal.z - 0.17
        k, a = o.where(d)
        if s > 0.13:
            c, g = mix("#C6DDF5", "#FFFFFF", smooth(0.13, 0.35, s)), 0.07
        elif s > 0.07:
            c = mix(c, "#CFE2F2", 0.45)
        if 2 in tags and (1 in tags or tags.count(2) > 1) and k < 0:
            c, g = "#3CCBFF", 0.75
        elif k >= 0:
            if o.craters[k][3] == 2:
                c, g = ("#B8F4FF", 1.0) if a < 0.53 else (("#3FB4F5", 0.55) if a < 1.0 else ("#E4F4FF", 0.10))
            elif a < 0.66:
                c = mix(c, "#5C5270", 0.55)
            elif 0.95 < a < 1.22:
                c = shade(mix(c, "#E9E2EE", 0.45), 1.0)
        f[m.lcol], f[m.lglow] = Vector(shade(c, r.uniform(0.96, 1.04))), g
    # jets of gas and glitter, all bending the same way
    wind = unit(-0.55, 0.30, 0.45)
    for i, v in enumerate(vents):
        at = shape(v, o.base(v) - 1 - 0.05)
        n = (shape(v, 0.3) - shape(v, 0.0)).normalized()
        a = n.orthogonal().normalized()
        b = n.cross(a)
        for j in range(13):
            q = 0.0 if j == 0 else math.sqrt((j - 0.5) / 12)
            t = j * 2.399963 + i
            d = (n + (a * math.cos(t) + b * math.sin(t)) * 0.52 * q).normalized()
            L = lerp(0.86, 0.40, q) * r.uniform(0.75, 1.2) * (1.0 if i < 4 else 0.8)
            s = at + (a * math.cos(t) + b * math.sin(t)) * 0.040 * q
            pts = [s, s + d * L * 0.30, s + d * L * 0.66 + wind * L * 0.035, s + d * L * 0.98 + wind * L * 0.14]
            w = lerp(0.044, 0.023, q)
            ray = m.tube(pts, [w * 0.62, w, w * 0.62, 0.0005], c="#C9F6FF", n=4, mat=SATIN, glow=0.55, caps=False)
            m.vpaint(ray, lambda c, nn, s=s, L=L: ramp([(0.0, "#FFFFFF"), (0.22, "#B4F0FF"), (0.55, "#4FC0FF"), (1.05, "#3A6CF0")], (c - s).length / L))
    m.ao = 0.5
    m.all().rotate(16, 0, 0)
    m.wrap()


# ---------------------------------------------------------------- Ceres
@model
def whopper_ceres():
    m = Sky("whopper_ceres")
    r = random.Random(1801)
    o = Orb(3)
    o.base = lambda d: 1 + 0.020 * fbm(d, 1.8, 2.0, 3)
    main = polar(14, -16)
    # the famous one gets many rings, so that its floor can glitter
    size = 0.30
    o.ring(main, size * 1.38, 30, 0.0, 0.05, 0.03)
    o.ring(main, size * 1.12, 28, 0.020, 0.0, 0.03)
    o.ring(main, size, 28, 0.030, 0.1, 0.03)
    o.ring(main, size * 0.86, 26, -0.022, 0.0, 0.04)
    o.ring(main, size * 0.70, 24, -0.040, 0.1, 0.04)
    for k in range(3, 0, -1):
        o.ring(main, size * 0.175 * k, 6 * k + 2, -0.042 + (0.014 if k == 1 else 0.0), 0.3 * k, 0.10)
    o.add(main, -0.006)
    o.zones.append((main, size * 1.44))
    o.craters.append((main, size, 0.70, 7))
    # a lone mountain
    ahuna = polar(-20, 32)
    for a, h, n in ((0.150, 0.0, 16), (0.105, 0.052, 13), (0.055, 0.088, 9)):
        o.ring(ahuna, a, n, h, 0.2 * n, 0.05)
    o.add(ahuna, 0.094)
    o.zones.append((ahuna, 0.16))
    big = [(polar(-28, -56), 0.25), (polar(48, 34), 0.23), (polar(62, -70), 0.19), (polar(-58, 10), 0.21), (polar(20, 120), 0.29), (polar(-24, 170), 0.26), (polar(42, 220), 0.24), (polar(-52, 100), 0.20)]
    for d, s in big:
        o.crater(d, s, depth=0.20, rim=0.10, floor=0.70, peak=0.10, spacing=0.075)
    o.scatter(26, (0.095, 0.19), depth=0.25, rim=0.11, floor=0.64, spacing=0.070)
    o.scatter(80, (0.040, 0.085), depth=0.30, rim=0.12, floor=0.55, spacing=0.060)
    o.fill(0.074, 14)
    p = o.build(m, glow=0.04)
    land = patches(["#8E92AC", "#A9ACBF", "#C3C2CB", "#B2AEB6"], 1.5, 4, 0.035)
    lit = {}
    rr = random.Random(5)
    for i, f in enumerate(p.faces):
        d = o.face_dir(i)
        k, a = o.where(d)
        c, g = land(d, None), 0.04
        c = mix(c, "#C7AC98", smooth(0.10, 0.45, fbm(d, 1.3, 40.0, 2)) * 0.6)
        if k >= 0:
            s, tag = o.craters[k][1], o.craters[k][3]
            if tag == 7:
                if a < 0.74:
                    c, g = mix("#BFE0FA", "#8794BC", smooth(0.10, 0.66, a)), lerp(0.30, 0.08, smooth(0.1, 0.6, a))
                elif a < 1.0:
                    c = mix("#7E86A6", c, 0.35)
                else:
                    c = mix(c, "#E3EDF8", 0.60 * smooth(1.4, 1.0, a))
            else:
                lit.setdefault(k, rr.random())
                if a < 0.62:
                    c = mix(c, "#6E7493", 0.62)
                    if s > 0.11 and lit[k] < 0.24 and a < 0.30:
                        c, g = "#F4FCFF", 0.95
                elif a < 0.96:
                    c = mix(c, "#6E7493", 0.30)
                else:
                    c = mix(c, "#EDEDF2", 0.62)
        elif d.angle(ahuna) < 0.15:
            t = d.angle(ahuna) / 0.15
            c = mix("#F4F8FF", "#A9ACC4", smooth(0.25, 0.9, t + 0.35 * math.sin(math.atan2(d.z + 0.34, d.y - 0.5) * 9)))
        f[m.lcol], f[m.lglow] = Vector(shade(c, r.uniform(0.97, 1.03))), g
    # salt on the floor of the famous crater: a big spot, its smaller neighbours, and heaps on top
    skin = Skin(m, [p])
    B = frame(main)
    for a, q, s, h in ((0, 0.0, 0.060, 0.045), (25, 0.098, 0.032, 0.0), (62, 0.150, 0.022, 0.014), (105, 0.105, 0.026, 0.018), (150, 0.165, 0.028, 0.0), (188, 0.110, 0.021, 0.0), (222, 0.150, 0.034, 0.020),
                       (262, 0.098, 0.020, 0.014), (300, 0.160, 0.024, 0.0), (335, 0.125, 0.018, 0.0), (128, 0.062 + 0.150, 0.014, 0.0), (45, 0.205, 0.013, 0.0), (278, 0.205, 0.015, 0.0)):
        t = math.radians(a)
        d = (B @ Vector((math.sin(q) * math.cos(t), math.sin(q) * math.sin(t), math.cos(q)))).normalized()
        at, _ = skin.outer(d)
        blotch(m, rr, at + d * 0.004, d, s, "#EAF8FF", 0.95, 11 if s > 0.03 else 7)
        if h:
            m.dome(at + d * 0.004, d, s * 0.60, h, c="#FFFFFF", glow=1.0, sides=8)
    m.wrap(centre=False)


# ---------------------------------------------------------------- Pluto
def heart_dir(t, s, centre, tilt):
    """Point t (0..1) of a heart drawn on the sphere around centre. s: size in radians of half its width."""
    a = TAU * t
    x = math.sin(a) ** 3
    y = (13 * math.cos(a) - 5 * math.cos(2 * a) - 2 * math.cos(3 * a) - math.cos(4 * a)) / 16 + 0.10
    x *= 1.0 + 0.07 * (x < 0)                                     # one half is a little bigger, as in the photograph
    c, q = math.cos(tilt), math.sin(tilt)
    return on_face(centre, (x * c - y * q) * s, (x * q + y * c) * s)


def on_face(centre, x, y):
    """Flat drawing coordinates (radians, x towards +Y, y up) to a direction."""
    n = Vector(centre).normalized()
    up = (Z - n * n.z).normalized()
    side = up.cross(n)
    a = math.hypot(x, y)
    if a < 1e-9:
        return n
    e = (side * x + up * y) / a
    return n * math.cos(a) + e * math.sin(a)


def in_heart(d, s, centre, tilt, poly=[]):
    n = Vector(centre).normalized()
    up = (Z - n * n.z).normalized()
    side = up.cross(n)
    a = d.angle(n)
    if a > 1.6 * s:
        return False
    e = d - n * d.dot(n)
    e = e.normalized() if e.length > 1e-9 else side
    x, y = e.dot(side) * a, e.dot(up) * a
    c, q = math.cos(-tilt), math.sin(-tilt)
    x, y = (x * c - y * q) / s, (x * q + y * c) / s
    if not poly:
        for i in range(120):
            t = TAU * i / 120
            px = math.sin(t) ** 3
            py = (13 * math.cos(t) - 5 * math.cos(2 * t) - 2 * math.cos(3 * t) - math.cos(4 * t)) / 16 + 0.10
            poly.append((px * (1.0 + 0.07 * (px < 0)), py))
    inside, j = False, len(poly) - 1
    for i in range(len(poly)):
        (xi, yi), (xj, yj) = poly[i], poly[j]
        if (yi > y) != (yj > y) and x < (xj - xi) * (y - yi) / (yj - yi) + xi:
            inside = not inside
        j = i
    return inside


@model
def whopper_pluto():
    m = Sky("whopper_pluto")
    r = random.Random(1930)
    centre, S, tilt = polar(6, -17), 0.62, 0.17
    # evenly spaced points along the heart
    dense = [heart_dir(i / 1000, S, centre, tilt) for i in range(1000)]
    run = [0.0]
    for a, b in zip(dense, dense[1:] + dense[:1]):
        run.append(run[-1] + a.angle(b))
    count = int(run[-1] / 0.052)
    edge = [dense[int(np.searchsorted(run, run[-1] * i / count)) % 1000] for i in range(count)]
    o = Orb(8)

    def rough(d):
        return 1 + 0.018 * fbm(d, 2.0, 6.0, 3)
    inner = [d.slerp(centre, 0.035 / max(0.05, d.angle(centre))) for d in edge]
    o.outline(edge, 0.010, 1)
    o.outline(inner, -0.020, 2)
    E = np.array([tuple(d) for d in edge + inner])
    o.keep.append(lambda d: bool((E @ np.array(tuple(d))).max() > math.cos(0.036)))

    def far(d, s=0.0):
        return not in_heart(d, S, centre, tilt) and math.acos(clamp(float((E @ np.array(tuple(d))).max()), -1, 1)) > s
    for lat, lon, s in ((48, 44, 0.17), (62, -30, 0.13), (30, 84, 0.20), (-34, 74, 0.18), (-52, -40, 0.19), (22, -84, 0.16), (-20, 130, 0.24), (30, 170, 0.22), (-40, 210, 0.2), (8, 236, 0.17)):
        d = polar(lat, lon)
        if far(d, s * 1.4) and all(d.angle(c) > a + s * 1.4 for c, a in o.zones):
            o.crater(d, s, depth=0.20, rim=0.10, floor=0.68, spacing=0.08)
    for s in sorted((r.uniform(0.045, 0.115) for _ in range(46)), reverse=True):
        d = o.free_spot(s * 1.36, ok=lambda q, s=s: far(q, s * 1.5), gap=1.1)
        if d:
            o.crater(d, s, depth=0.27, rim=0.11, spacing=0.066)
    flat = lambda d: in_heart(d, S * 0.955, centre, tilt)
    o.base = lambda d: 1.0 if flat(d) else rough(d)
    o.fill(0.078, 14)
    for i in range(len(o.d)):
        if o.tag[i] == 0 and o.h[i] == 0.0 and flat(o.d[i]):
            o.h[i] = -0.020 + 0.0035 * noise.noise(o.d[i] * 9)
    p = o.build(m, glow=0.05)
    tan = patches(["#CF9468", "#E3B385", "#F1CFA2", "#DBA577"], 1.7, 3, 0.03)
    for i, f in enumerate(p.faces):
        d = o.face_dir(i)
        tags = o.face_tags(i)
        k, a = o.where(d)
        lat = math.degrees(math.asin(d.z))
        g = 0.05
        if in_heart(d, S, centre, tilt):
            c, g = mix("#FFF7EA", "#FFE9D0", clamp(0.5 + 1.2 * noise.noise(d * 5.0))), 0.16
            if 1 in tags:
                c, g = "#F3D6B4", 0.10
        else:
            c = tan(d, None)
            c = mix(c, "#F5DC9C", smooth(38, 62, lat + 9 * noise.noise(d * 3)) * 0.8)             # yellowish cap
            belt = smooth(27, 9, abs(lat + 13 + 9 * noise.noise(d * 2.4 + Vector((4, 0, 0)))))
            dark = belt * smooth(0.02, 0.24, fbm(d, 1.3, 14.0, 2) + 0.16)
            c = mix(c, mix("#8E4433", "#B0573D", clamp(0.5 + noise.noise(d * 6))), dark * 0.92)      # rust coloured whale
            c = mix(c, "#D88C68", smooth(-45, -75, lat) * 0.6)
            if k >= 0:
                if a < 0.66:
                    c = mix(c, "#8A4B3C", 0.42)
                elif 0.95 < a < 1.25:
                    c = mix(c, "#FFF0D6", 0.55)
        f[m.lcol], f[m.lglow] = Vector(shade(c, r.uniform(0.97, 1.03))), g
    # ice mountains along the western shore of the heart
    skin = Skin(m, [p])
    for i, d in enumerate(edge):
        t = i / count
        if not (0.50 < t < 0.965):
            continue
        for _ in range(2):
            if r.random() < 0.55:
                continue
            out = (d - centre * d.dot(centre)).normalized()
            q = (d + out * r.uniform(-0.012, 0.085) + rand_dir(r) * 0.022).normalized()
            hit = skin.outer(q)
            s = r.uniform(0.026, 0.052)
            pk = m.lathe([(s * 1.2, -0.012), (s * 0.60, s * 0.80), (0.0, s * 1.55)], c="#C78E6C", n=5, glow=0.16)
            pk.rotate(0, 0, r.uniform(0, 72)).jitter(s * 0.13, i)
            pk.paint(lambda ce, nn: shade("#FFFDF6" if ce.z > s * 0.80 else r.choice(("#DDA680", "#CF9470", "#E9BB92")), r.uniform(0.95, 1.05)))
            m.aim(pk, hit[0], (q * 2 + hit[1]).normalized())
    # it was told that it is not a planet any more. somebody did what they could
    crack = []
    for i, (x, y) in enumerate(((0.0, 0.575), (-0.080, 0.46), (0.055, 0.35), (-0.060, 0.22), (0.050, 0.10), (-0.035, -0.02), (0.015, -0.12))):
        c, q = math.cos(tilt), math.sin(tilt)
        crack.append(on_face(centre, (x * c - y * q) * S, (x * q + y * c) * S))
    fine = []
    for a, b in zip(crack, crack[1:]):
        fine += [a.slerp(b, t) for t in (0.0, 0.33, 0.67)]
    fine.append(crack[-1])
    n = len(fine)
    stripe(m, fine, [0.024 * (1 - i / (n - 1)) ** 0.7 + 0.002 for i in range(n)], 0.9895, "#B8694F", glow=0.04)

    def strip(x0, y0, turn, L, W, r0, c, glow, k=9):
        """A sticking plaster lying on the ice."""
        co, fs = [], []
        a = tilt + math.radians(turn)
        for i in range(k + 1):
            u = 2 * i / k - 1
            w = W * (1.0 if abs(u) < 0.80 else math.sqrt(max(0.0, 1 - ((abs(u) - 0.80) / 0.22) ** 2)))
            for j, h in ((-1, -0.004), (-0.8, 0.006), (0, 0.008), (0.8, 0.006), (1, -0.004)):
                x, y = u * L, j * w
                x, y = x * math.cos(math.radians(turn)) - y * math.sin(math.radians(turn)) + x0, x * math.sin(math.radians(turn)) + y * math.cos(math.radians(turn)) + y0
                cc, q = math.cos(tilt), math.sin(tilt)
                co.append(on_face(centre, (x * cc - y * q) * S, (x * q + y * cc) * S) * (r0 + h))
        for i in range(k):
            for j in range(4):
                b = i * 5 + j
                fs.append((b, b + 5, b + 6, b + 1))
        pl = m.raw(co, fs, c, MATTE, glow)
        if sum((f.normal.dot(f.calc_center_median()) for f in pl.faces)) < 0:
            bmesh.ops.reverse_faces(m.bm, faces=pl.faces)
            m.bm.normal_update()
        return pl
    strip(0.0, 0.215, 24, 0.27, 0.078, 0.992, "#F0A184", 0.10)
    strip(0.0, 0.215, 24, 0.085, 0.066, 1.000, "#FFDCC4", 0.14, 4)
    for u, v in ((-0.19, 0.03), (-0.19, -0.03), (-0.145, 0.0), (0.19, 0.03), (0.19, -0.03), (0.145, 0.0)):
        a = math.radians(24)
        x, y = u * math.cos(a) - v * math.sin(a), 0.215 + u * math.sin(a) + v * math.cos(a)
        c, q = math.cos(tilt), math.sin(tilt)
        d = on_face(centre, (x * c - y * q) * S, (x * q + y * c) * S)
        spot(m, d * 1.0005, d, 0.0075, "#C9765E", 0.0, 6, 0.001)
    m.ao = 0.5
    m.wrap(centre=False)


# ---------------------------------------------------------------- Mars
@model
def whopper_mars():
    m = Sky("whopper_mars")
    r = random.Random(1976)
    o = Orb(4)
    # Valles Marineris: four rows of points, two rims and two foot lines
    k = 27
    path, wid = [], []
    for i in range(k):
        t = i / (k - 1)
        path.append(polar(-7 + 5.0 * math.sin(t * 5.2) - 4 * t + r.uniform(-1.3, 1.3), lerp(-50, 46, t)))
        wid.append((0.020 + 0.078 * math.sin(math.pi * t) ** 1.2) * r.uniform(0.82, 1.22))
    o.band(path, wid, [(-1.0, 0.016, 1), (-0.50, -0.070, 2), (0.50, -0.074, 2), (1.0, 0.016, 1)], 0.034)
    side = [walk(r, polar(-15, 6), (0, 0.5, -1), 6, 0.050, 0.5), walk(r, polar(4, 26), (0, 0.4, 1), 6, 0.050, 0.5), walk(r, polar(-20, 30), (0, 0.6, -0.8), 5, 0.050, 0.4)]
    for s in side:
        while s and near(s[0], path) < max(wid) + 0.045:
            s.pop(0)
        if len(s) >= 4:
            o.band(s, [0.020 * math.sin(math.pi * i / (len(s) - 1)) + 0.004 for i in range(len(s))], [(-1.0, 0.008, 1), (0.0, -0.030, 2), (1.0, 0.008, 1)], 0.030)
            path = path + s
    # Olympus Mons and its three smaller colleagues
    def volcano(d, R, H, n):
        rows = [(1.0, 0.0), (0.90, 0.24), (0.62, 0.55), (0.36, 0.86), (0.225, 1.0), (0.165, 0.80)]
        for j, (a, h) in enumerate(rows):
            o.ring(d, R * a, max(7, int(n * (0.35 + 0.65 * a))), H * h, 0.31 * j, 0.035)
        o.add(d, H * 0.78)
        o.zones.append((d, R * 1.05))
        o.craters.append((d, R, 0.2, 9))
    volcano(polar(27, -48), 0.27, 0.120, 26)
    for la, lo in ((16, -20), (27, -9), (37, 5)):
        volcano(polar(la, lo), 0.098, 0.052, 13)
    # polar cap: a wavy raised edge
    capn = 46
    rim = []
    for i in range(capn):
        lo = 360 * i / capn
        rim.append((69.5 + 3.4 * math.sin(math.radians(lo * 3 + 40)) + 1.8 * math.sin(math.radians(lo * 7)) + r.uniform(-0.8, 0.8), lo))
    o.outline([polar(a - 1.3, b) for a, b in rim], 0.002, 3)
    o.outline([polar(a + 1.0, b) for a, b in rim], 0.022, 4)
    cap_edge = lambda lo: np.interp(lo % 360, [b for a, b in rim] + [360], [a for a, b in rim] + [rim[0][0]])

    def lat_lon(d):
        return math.degrees(math.asin(clamp(d.z, -1, 1))), math.degrees(math.atan2(d.y, d.x)) % 360

    def near_cap(d):
        la, lo = lat_lon(d)
        return abs(la - cap_edge(lo)) < 3.6
    o.keep.append(near_cap)
    clear = lambda s: (lambda d: near(d, path) > s + 0.10 and lat_lon(d)[0] < 62 - math.degrees(s))
    for la, lo, s in ((-38, -28, 0.17), (-46, 34, 0.15), (-24, -78, 0.19), (-16, 84, 0.18), (-60, -90, 0.15), (30, 74, 0.14), (-36, 128, 0.23), (18, 150, 0.17), (-20, 196, 0.2), (-52, 236, 0.17), (24, 226, 0.16)):
        d = polar(la, lo)
        if clear(s * 1.36)(d) and all(d.angle(c) > a + s * 1.4 for c, a in o.zones):
            o.crater(d, s, depth=0.22, rim=0.11, floor=0.66, spacing=0.078)
    for s in sorted((r.uniform(0.038, 0.11) for _ in range(52)), reverse=True):
        d = o.free_spot(s * 1.36, ok=lambda q, s=s: clear(s * 1.36)(q) and (q.z < 0.1 or r.random() < 0.35), gap=1.1)
        if d:
            o.crater(d, s, depth=0.28, rim=0.12, spacing=0.064)
    o.base = lambda d: 1 + 0.016 * fbm(d, 1.7, 3.0, 3)
    o.fill(0.078, 14)
    for i in range(len(o.d)):
        la, lo = lat_lon(o.d[i])
        if o.tag[i] == 0 and la > cap_edge(lo) + 1:
            o.h[i] = 0.026 + 0.006 * math.sin(math.radians(lo * 2 + la * 26))
    p = o.build(m, glow=0.05)
    dust = patches(["#C2502F", "#DC6A3C", "#F08C54", "#E2743F"], 1.5, 8, 0.03)
    for i, f in enumerate(p.faces):
        d = o.face_dir(i)
        tags = o.face_tags(i)
        la, lo = lat_lon(d)
        w, a = o.where(d)
        c, g = dust(d, None), 0.05
        plains = smooth(0.06, 0.30, fbm(d, 1.25, 55.0, 2) + 0.14 * math.sin(math.radians(la * 2 - 10)) - 0.02)
        c = mix(c, mix("#8C3A30", "#A44A36", clamp(0.5 + noise.noise(d * 7))), plains * 0.85)
        if 4 in tags or la > cap_edge(lo) + 1.0:
            swirl = math.sin(math.radians(lo * 2 + la * 26))
            c, g = mix("#FFFFFF", "#CFE6F5", 0.8 if 3 in tags else smooth(0.35, 0.9, swirl)), 0.14
        elif la > cap_edge(lo) - 6:
            c = mix(c, "#7E3A34", 0.45)
        elif la < -79:
            c, g = "#FFF8F0", 0.26
        elif w >= 0 and o.craters[w][3] == 9:
            if a < 0.17:
                c = "#7C2F2A"
            elif a < 0.25:
                c = "#FFC48A"
            elif a > 0.89:
                c = mix(c, "#9A4030", 0.65)
            else:
                c = mix("#F7A469", c, smooth(0.2, 0.9, a) * 0.75)
        elif w >= 0:
            if a < 0.66:
                c = mix(c, "#7E3430", 0.45)
            elif 0.95 < a < 1.25:
                c = mix(c, "#FFC694", 0.50)
        if 2 in tags:
            floor = tags.count(2) == 3
            c, g = ("#6B2838", 0.05) if floor else (shade("#A3443A", r.uniform(0.82, 1.18)), 0.05)
        f[m.lcol], f[m.lglow] = Vector(shade(c, r.uniform(0.97, 1.03))), g
    skin = Skin(m, [p])
    # population: one rover, which planted a flag for itself
    at, _ = skin.outer(polar(47, -26))
    n = at.normalized()
    parts = [m.box((0.085, 0.056, 0.026), (0, 0, 0.046), c="#FFF6E2", mat=SATIN, glow=0.12, bevel=0.004)]
    parts.append(m.box((0.108, 0.082, 0.007), (-0.006, 0, 0.066), c="#3C74D8", mat=SHINY, glow=0.14))
    parts.append(m.box((0.108, 0.006, 0.009), (-0.006, 0, 0.068), c="#DDE6F7", glow=0.12))
    parts.append(m.tube([(0.030, 0.012, 0.066), (0.030, 0.012, 0.118)], 0.0052, c="#DDE6F7", n=5, glow=0.1))
    parts.append(m.box((0.022, 0.046, 0.021), (0.032, 0.012, 0.126), (0, 10, 0), c="#FFF6E2", glow=0.12, bevel=0.003))
    for s in (-1, 1):
        parts.append(m.aim(m.lathe([(0.0092, 0.0), (0.0092, 0.004), (0.0, 0.0055)], c="#7FE6FF", n=8, glow=0.9), (0.043, 0.012 + 0.0125 * s, 0.1245), unit(1, 0, -0.17)))
        for x in (-0.036, 0.0, 0.036):
            parts.append(m.cyl(0.0180, 0.0180, 0.015, (x, 0.040 * s, 0.016), (90, 0, 0), c="#5B6488", n=9))
            parts.append(m.cyl(0.0085, 0.0085, 0.017, (x, 0.0405 * s, 0.016), (90, 0, 0), c="#DDE6F7", n=6, glow=0.1))
        parts.append(m.tube([(-0.036, 0.034 * s, 0.022), (0.0, 0.032 * s, 0.040), (0.036, 0.034 * s, 0.022)], 0.0045, c="#C9D3EA", n=4))
    parts.append(m.tube([(-0.045, -0.022, 0.066), (-0.050, -0.022, 0.108)], 0.0022, c="#DDE6F7", n=3))
    parts.append(m.tube([(0.042, -0.018, 0.045), (0.070, -0.026, 0.058), (0.086, -0.026, 0.030)], 0.0045, c="#C9D3EA", n=4))
    M = frame(n, (0.75, -0.62, 0.0))
    for v in m.join(*parts).verts:
        v.co = at - n * 0.002 + M @ v.co
    # wheel tracks leading up to it, and the flag
    at2, _ = skin.outer(polar(45, -13))
    n2 = at2.normalized()
    pole = m.tube([(0, 0, -0.01), (0, 0, 0.140)], 0.0046, c="#F4F7FF", n=5, glow=0.15)
    knob = m.ball(0.009, (0, 0, 0.142), c="#FFD25E", sub=0, glow=0.5)
    co, fs = [], []
    for i in range(6):
        t = i / 5
        for z in (0.136, 0.106, 0.076):
            co.append(Vector((0.014 * math.sin(t * 5.4) * t, 0.005 + 0.096 * t, z - 0.008 * t)))
    for i in range(5):
        for j in range(2):
            b = i * 3 + j
            fs += [(b, b + 1, b + 4, b + 3), (b + 3, b + 4, b + 1, b)]
    cloth = m.raw(co, fs, "coral", SATIN, 0.20)
    cloth.paint(lambda ce, nn: "#FFF6E2" if 0.033 < ce.y < 0.068 else "#2FA79C")
    M = frame(n2, (-0.5, -0.8, 0))
    for v in m.join(pole, knob, cloth).verts:
        v.co = at2 + M @ v.co
    m.ao = 0.55
    m.wrap(centre=False)


# ---------------------------------------------------------------- Saturn
@model
def whopper_saturn():
    m = Sky("whopper_saturn")
    r = random.Random(2004)
    cream, honey, butter, amber, pale, rose = "#FCEBC6", "#F3C672", "#DFA04C", "#C98540", "#FFF6DE", "#E9B78C"
    belts = [(-84, "#C79458"), (-76, "#DDAE66"), (-68, "#CF9A52"), (-60, "#EBC47C"), (-53, butter), (-47, "#F3D193"), (-41, "#DDA656"), (-35, cream), (-29, "#EDBE74"), (-23, butter), (-18, amber),
             (-13.5, "#EBB568"), (-9, pale), (-3.5, "#FFEFC9"), (3, pale), (8.5, honey), (13, "#CF8D45"), (17.5, butter), (22, "#F5D08A"), (27.5, cream), (34, rose), (39, honey), (44.5, "#D99C50"), (50, "#F0CB88"),
             (56, "#DFAE66"), (62, "#EFCB8C"), (67.5, "#D3A05A"), (73, "#E6BC7A"), (76.6, "#B98247"), (79.4, "#D8B27C"), (83.5, "#C39A66"), (87, "#A87B4C")]
    rows = []
    for i, (a, c) in enumerate(belts):
        b = belts[i + 1][0] if i + 1 < len(belts) else 89.3
        e = min(0.55, (b - a) * 0.16)
        rows += [(a + e, c), (b - e, c)]

    def wave(la, lo):
        x = math.radians(lo)
        if la > 70:                                         # the hexagon: nobody ordered it
            t = smooth(70.0, 75.0, la)
            seg = ((lo + 30.0) % 60.0) - 30.0
            hexa = (90 - la) * (0.94 / math.cos(math.radians(seg)) - 1.0)
            return -hexa * t
        k = math.cos(math.radians(la)) * smooth(70, 60, la) * smooth(-80, -66, la)
        return k * (0.55 * math.sin(6 * x + la * 0.9) + 0.32 * math.sin(11 * x - la * 0.7) + 0.20 * math.sin(17 * x + la * 1.9))

    def vary(c, la, lo):
        x = math.radians(lo)
        return shade(c, 1.0 + 0.035 * math.sin(5 * x + la * 0.31) + 0.025 * math.sin(9 * x - la * 0.77))
    banded(m, 1.0, rows, 84, wave, vary, SATIN, 0.05)
    # a few long storms
    for la, lo, dla, dlo, c, tp in ((-31.5, -34, 2.3, 11.0, "#FFF9E8", 0.6), (-20.5, 22, 1.7, 9.0, "#FFF1D0", 1.0), (24.5, 4, 1.5, 13.0, "#FFFBEF", 0.7), (41.8, -48, 1.9, 9.5, "#FFF6E0", 0.6), (-44, 60, 1.8, 10.0, "#FFF1D0", 0.8),
                                    (15.2, 74, 1.2, 12.0, "#FFE9BC", 1.0), (30.5, 128, 2.0, 14.0, "#FFF9E8", 0.6), (-15.5, 156, 1.6, 12.0, "#FFF1D0", 0.8), (-38, 210, 2.2, 13.0, "#FFF9E8", 0.6), (10.6, 236, 1.3, 14.0, "#FFF3D6", 1.0),
                                    (47, 282, 1.8, 11.0, "#FFF6E0", 0.8), (-56, 300, 2.0, 12.0, "#FFF1D0", 0.8)):
        decal(m, la, lo, dla, dlo, 1.0016, c, 0.08, n=16, pointy=0.55, taper=tp)
    m.ao = 0.0
    m.wrap(fit=False)


@model
def whopper_saturn_ring():
    m = Sky("whopper_saturn_ring")
    r = random.Random(1610)
    n = 120
    # (outer edge of the band, colour, height above the middle)
    bands = [(1.335, "#B89A8C", 0.0050), (1.385, "#CDB09A", 0.0070), (1.425, "#B49084", 0.0060), (1.490, "#EBCFA8", 0.0100), (1.555, "#FBE9C8", 0.0125), (1.605, "#E6C195", 0.0105), (1.690, "#FFF4DC", 0.0135),
             (1.745, "#F0D2A4", 0.0115), (1.815, "#FFEFD0", 0.0140), (1.895, "#E7BE96", 0.0120), (1.995, "#62567A", 0.0045), (2.060, "#F1D3AE", 0.0120), (2.125, "#DFAE95", 0.0105), (2.200, "#F7E0BE", 0.0125),
             (2.225, "#8C7488", 0.0060), (2.290, "#E5B9A2", 0.0105), (2.350, "#F8E5CB", 0.0075)]
    edges = [1.28] + [b[0] for b in bands]

    def rim(i, q, z, s):
        a = TAU * i / n
        return Vector((q * math.cos(a), q * math.sin(a), z * s))
    for s in (1, -1):
        co, fs, cols = [], [], []
        # one circle of points per border; heights go up and down from border to border, which gives soft ridges
        for b, q in enumerate(edges):
            h = bands[min(b, len(bands) - 1)][2]
            for i in range(n):
                k = 0.0 if b in (0, len(bands)) else 1.0
                co.append(rim(i, q + k * r.uniform(-0.0025, 0.0025), h * (0.62 if b % 2 else 1.0) + k * r.uniform(-0.0014, 0.0014), s))
        for b, (e, c, h) in enumerate(bands):
            o = n * b
            for i in range(n):
                j = (i + 1) % n
                f = (o + i, o + n + i, o + n + j, o + j)
                fs.append(f if s > 0 else tuple(reversed(f)))
                x = TAU * i / n
                t = 1.0 + 0.045 * math.sin(3 * x + b * 1.7) + 0.03 * math.sin(8 * x - b * 2.3) + r.uniform(-0.022, 0.022)
                cols.append(shade(c, t))
        p = m.raw(co, fs, "white", MATTE, 0.05)
        for f, c in zip(p.faces, cols):
            f[m.lcol] = Vector(c)
    for q, h, out in ((1.28, bands[0][2], False), (2.35, bands[-1][2] * (0.62 if len(bands) % 2 else 1.0), True)):
        co = [rim(i, q, h, s) for i in range(n) for s in (1, -1)]
        fs = []
        for i in range(n):
            j = (i + 1) % n
            f = (2 * i, 2 * i + 1, 2 * j + 1, 2 * j)
            fs.append(f if out else tuple(reversed(f)))
        m.raw(co, fs, "#FFF1D6", MATTE, 0.05)
    # boulders of ice, most of them minding their lane
    for i in range(62):
        b = r.choice((1, 3, 4, 6, 6, 8, 8, 9, 10, 11, 12, 13, 13, 15, 16))
        q = r.uniform(edges[b] + 0.012, edges[b + 1] - 0.012)
        a, s = r.uniform(0, TAU), r.choice((-1, 1))
        size = r.uniform(0.009, 0.021)
        c = shade(r.choice(("#FFF8E8", "#F3D9B8", "#E8C2A8", "#FFFFFF")), r.uniform(0.9, 1.05))
        k = m.ball(size, sub=0, c=c, glow=0.06, scale=(1.0, r.uniform(0.9, 1.5), r.uniform(0.6, 0.9)))
        k.jitter(size * 0.16, i).rotate(0, 0, math.degrees(a)).move(q * math.cos(a), q * math.sin(a), s * (bands[b][2] + size * 0.20))
    m.ao = 0.0
    m.wrap(fit=False)
