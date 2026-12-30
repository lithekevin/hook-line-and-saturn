"""Helpers shared by the sky_*.py scripts: everything that floats in the sky is built with these on top of kit.py.

Sky      a kit Model with per-vertex gradients and a wrap() that fits, bakes and writes the mesh
Orb      a sphere triangulated around hand-placed points, so craters, outlines and canyons have clean edges
voronoi  irregular plates on a sphere (crusts, gem facets, armour)
loft     skin over a list of rings (creature bodies, fuselages)
Skin     raycasts against the model as it is now, to stick eyes, bolts and trees on surfaces
"""
import math
import os
import random
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import numpy as np
import bmesh
from mathutils import Euler, Matrix, Vector, geometry, noise
from mathutils.bvhtree import BVHTree

from kit import *  # noqa: F401,F403
from kit import MATTE, SATIN, GLOSS, GLASS, METAL, POLISHED, TAU, Model, Part, col, mix, shade

SOFTMETAL = (0.42, 0.2)    # metal that keeps its own colour under a dark sky
FOIL = (0.32, 0.3)
SHINY = (0.22, 0.1)

BUILD = {}                 # mesh name -> function


def model(fn):
    """Decorator: registers a function that builds the mesh with the same name."""
    BUILD[fn.__name__] = fn
    return fn


# ---------------------------------------------------------------- small maths
def lerp(a, b, t):
    return a + (b - a) * t


def clamp(v, lo=0.0, hi=1.0):
    return max(lo, min(hi, v))


def smooth(a, b, x):
    """0 below a, 1 above b, eased in between."""
    t = clamp((x - a) / (b - a)) if a != b else float(x > a)
    return t * t * (3 - 2 * t)


def unit(x, y=None, z=None):
    return (Vector(x) if y is None else Vector((x, y, z))).normalized()


def polar(lat, lon):
    """Direction from latitude and longitude in degrees. (0, 0) is +X, the front."""
    a, o = math.radians(lat), math.radians(lon)
    return Vector((math.cos(a) * math.cos(o), math.cos(a) * math.sin(o), math.sin(a)))


def frame(n, up=(0, 0, 1)):
    """Rotation whose Z column is n and whose X column points as far towards up as it can."""
    n = Vector(n).normalized()
    x = Vector(up) - n * Vector(up).dot(n)
    x = x.normalized() if x.length > 1e-4 else n.orthogonal().normalized()
    y = n.cross(x)
    return Matrix((x, y, n)).transposed()


def fbm(p, freq=1.0, off=0.0, octaves=4):
    return noise.fractal(Vector(p) * freq + Vector((off, off * 1.7, -off)), 1.0, 2.0, octaves)


def ramp(stops, t):
    """Colour ramp. stops: [(position, colour), ...] in rising order."""
    if t <= stops[0][0]:
        return col(stops[0][1])
    for (a, ca), (b, cb) in zip(stops, stops[1:]):
        if t <= b:
            return mix(ca, cb, (t - a) / max(1e-9, b - a))
    return col(stops[-1][1])


def bezier(p0, p1, p2, p3, n):
    p0, p1, p2, p3 = (Vector(p) for p in (p0, p1, p2, p3))
    out = []
    for i in range(n):
        t = i / (n - 1)
        s = 1 - t
        out.append(p0 * s ** 3 + p1 * 3 * s * s * t + p2 * 3 * s * t * t + p3 * t ** 3)
    return out


def spline(points, n):
    """Catmull-Rom through points, n samples."""
    p = [Vector(q) for q in points]
    p = [p[0] * 2 - p[1]] + p + [p[-1] * 2 - p[-2]]
    out, segs = [], len(p) - 3
    for i in range(n):
        u = i / (n - 1) * segs
        k = min(int(u), segs - 1)
        t = u - k
        a, b, c, d = p[k:k + 4]
        out.append(0.5 * ((2 * b) + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3))
    return out


def fibonacci(n, turn=0.0):
    """n evenly spread directions."""
    out = []
    for i in range(n):
        z = 1 - 2 * (i + 0.5) / n
        r = math.sqrt(max(0.0, 1 - z * z))
        a = i * 2.399963 + turn
        out.append(Vector((r * math.cos(a), r * math.sin(a), z)))
    return out


def rand_dir(r):
    return Vector((r.gauss(0, 1), r.gauss(0, 1), r.gauss(0, 1))).normalized()


# ---------------------------------------------------------------- model
def _key(co):
    return round(co[0], 5), round(co[1], 5), round(co[2], 5)


class Sky(Model):
    def __init__(self, name, seed=1):
        super().__init__(name, seed)
        self.lvc = self.bm.verts.layers.float_vector.new("vc")
        self.lvf = self.bm.verts.layers.float.new("vcf")

    def vpaint(self, part, fn):
        """Gradient: fn(position, normal) -> colour (or None) for every vertex, blended across the faces."""
        part._alive()
        self.bm.normal_update()
        for v in part.verts:
            c = fn(v.co, v.normal)
            if c is not None:
                v[self.lvc] = Vector(col(c))
                v[self.lvf] = 1.0
        return part

    def wrap(self, fit=True, radius=1.0, centre=True):
        """Fit to the unit sphere, bake and write."""
        bmesh.ops.dissolve_degenerate(self.bm, edges=self.bm.edges[:], dist=1e-5)
        if fit:
            self.fit(radius, centre)
        table = {_key(v.co): tuple(v[self.lvc]) for v in self.bm.verts if v[self.lvf] > 0.5}
        if table:
            old = self.vcol
            self.vcol = lambda co, n, c: table.get(_key(co)) or (old(co, n, c) if old else c)
        return self.finish()

    def raw(self, coords, faces, c="rock", mat=MATTE, glow=0.0, smooth=False, fix=False):
        """Any mesh: positions and index lists. A face listed again the other way round makes a sheet two-sided:
        it gets its own points just below the first side, because one set of points can carry only one of them."""
        bv, bf = self._snap()
        vs = [self.bm.verts.new(p) for p in coords]
        twins = []
        for f in faces:
            ids = list(dict.fromkeys(f))
            if len(ids) >= 3:
                try:
                    self.bm.faces.new([vs[i] for i in ids])
                except ValueError:
                    twins.append(ids)
        if twins:
            self.bm.normal_update()
            under = {i: self.bm.verts.new(vs[i].co - vs[i].normal * 0.0006) for i in dict.fromkeys(i for ids in twins for i in ids)}
            for ids in twins:
                try:
                    self.bm.faces.new([under[i] for i in ids])
                except ValueError:
                    pass
        new_f = [f for f in self.bm.faces if f not in bf]
        if fix:
            bmesh.ops.recalc_face_normals(self.bm, faces=new_f)
        return self._add(bv, bf, c, mat, glow, smooth)

    def loft(self, rings, c="rock", mat=MATTE, glow=0.0, smooth=False, caps=(True, True), closed=True, fix=False):
        """Skin over rings of points (all the same length, or a single point for a tip).
        Rings run counter-clockwise when seen from the end that comes last."""
        coords, start, faces = [], [], []
        n = max(len(r) for r in rings)
        for r in rings:
            start.append(len(coords))
            coords += [Vector(p) for p in r]
        for i in range(len(rings) - 1):
            a, b, la, lb = start[i], start[i + 1], len(rings[i]), len(rings[i + 1])
            for k in range(n if closed else n - 1):
                j = (k + 1) % n
                if la == 1 and lb == 1:
                    continue
                if la == 1:
                    faces.append((a, b + j, b + k))
                elif lb == 1:
                    faces.append((a + k, a + j, b))
                else:
                    faces.append((a + k, a + j, b + j, b + k))
        if closed and caps[0] and len(rings[0]) > 1:
            faces.append(tuple(start[0] + k for k in reversed(range(n))))
        if closed and caps[1] and len(rings[-1]) > 1:
            faces.append(tuple(start[-1] + k for k in range(n)))
        return self.raw(coords, faces, c, mat, glow, smooth, fix)

    def mirror(self, *parts, axis=1):
        """A mirrored copy of parts (left and right fins)."""
        bv, bf = self._snap()
        done = {}
        for p in parts:
            p._alive()
            for f in p.faces:
                ring = []
                for v in f.verts:
                    if v not in done:
                        co = v.co.copy()
                        co[axis] = -co[axis]
                        w = self.bm.verts.new(co)
                        w[self.lvc], w[self.lvf] = v[self.lvc], v[self.lvf]
                        done[v] = w
                    ring.append(done[v])
                g = self.bm.faces.new(list(reversed(ring)))
                g.smooth = f.smooth
                g[self.lcol], g[self.lglow] = f[self.lcol], f[self.lglow]
                g[self.lrough], g[self.lmetal] = f[self.lrough], f[self.lmetal]
        self.bm.normal_update()
        return Part(self, [v for v in self.bm.verts if v not in bv], [f for f in self.bm.faces if f not in bf])

    def join(self, *parts):
        return Part(self, [v for p in parts for v in p.verts], [f for p in parts for f in p.faces])

    def aim(self, part, pos, n, up=(0, 0, 1)):
        """Take a part modelled at the origin along +Z and stand it on pos, pointing along n."""
        part._alive()
        m = frame(n, up)
        for v in part.verts:
            v.co = Vector(pos) + m @ v.co
        self.bm.normal_update()
        return part

    # ---- little things that sit on surfaces
    def dome(self, pos, n, r, h=None, c="white", glow=0.0, sides=8, mat=SATIN, up=(0, 0, 1), rings=1, sink=0.25):
        """Low round bump: rivets, glowing dots, warts."""
        h = r * 0.5 if h is None else h
        prof = [(r, -h * sink)] + [(r * math.cos(a), h * math.sin(a)) for a in
                                   (math.pi / 2 * i / (rings + 1) for i in range(rings + 1))][1 if sink <= 0 else 0:] + [(0, h)]
        if rings == 1 and sink > 0:
            prof = [(r, -h * sink), (r * 0.72, h * 0.72), (0, h)]
        p = self.lathe(prof, c=c, mat=mat, glow=glow, n=sides)
        return self.aim(p, pos, n, up)

    def spark(self, pos, n, r, c="white", glow=1.0, points=4, inner=0.32, h=None, up=(0, 0, 1), sink=0.02, mat=SATIN):
        """Flat little star lying on a surface."""
        h = r * 0.18 if h is None else h
        co = [Vector((0, 0, h))]
        for k in range(points * 2):
            a, q = math.pi * k / points, r if k % 2 == 0 else r * inner
            co.append(Vector((math.cos(a) * q, math.sin(a) * q, -sink)))
        m = points * 2
        p = self.raw(co, [(0, 1 + k, 1 + (k + 1) % m) for k in range(m)], c, mat, glow)
        return self.aim(p, pos, n, up)

    def eye(self, pos, n, r, look=(0, 0, 0), white="white", pupil="black", iris=None, size=0.55, bulge=0.75, glow=0.12,
            up=(0, 0, 1), sub=2, shine=True):
        """Toy eye: white dome, pupil turned towards look (an offset in the eye's own plane), a highlight."""
        ball = self.ball(r, c=white, mat=GLOSS, glow=glow, sub=sub, scale=(1, 1, bulge), smooth=True)
        d = Vector((look[0], look[1], 1.0)).normalized()
        parts = [ball]

        def disc(rad, lift, c, off, g=0.0):
            m = frame(off, (1, 0, 0))
            k = 14 if sub > 1 else 10
            co, fs = [off], [(0, 1 + i, 1 + (i + 1) % k) for i in range(k)]
            for j, f in enumerate((0.55, 1.0) if rad > 0.3 else (1.0,)):
                for i in range(k):
                    a = TAU * i / k
                    co.append(off + m @ Vector((math.cos(a) * rad * f, math.sin(a) * rad * f, 0)))
                    if j:
                        fs.append((1 + i, 1 + k + i, 1 + k + (i + 1) % k, 1 + (i + 1) % k))
            co = [q.normalized() * r * (1.0 + lift) for q in co]
            return self.raw([Vector((q.x, q.y, q.z * bulge)) for q in co], fs, c, GLOSS, g)

        if iris:
            parts.append(disc(size * 1.35, 0.02, iris, d))
        parts.append(disc(size, 0.04, pupil, d))
        if shine:
            parts.append(disc(size * 0.34, 0.07, "white", (d + Vector((0.30, -0.24, 0)) * (size / 0.55)).normalized(), 0.9))
        return self.aim(self.join(*parts), pos, n, up)

    def lid(self, pos, n, r, c, cover=20.0, bulge=0.75, up=(0, 0, 1), top=105.0, cols=9, rows=3, glow=0.05, mat=SATIN, tilt=0.0):
        """Upper eyelid for eye(): hangs down to cover degrees above the middle. tilt turns the edge (sleepy, stern)."""
        co, fs = [], []
        for j in range(rows + 2):
            q = math.radians(lerp(top, cover, min(j, rows) / rows))
            k = r * (1.11 if j <= rows else 1.02)              # last row: the thickness of the lid
            for i in range(cols + 1):
                p = math.pi * i / cols
                s = math.sin(p)
                a = q + math.radians(tilt) * math.cos(p) * (min(j, rows) / rows)
                co.append(Vector((math.sin(a) * s, math.cos(p), math.cos(a) * s * bulge)) * k)
        for j in range(rows + 1):
            for i in range(cols):
                a = j * (cols + 1) + i
                fs.append((a, a + cols + 1, a + cols + 2, a + 1))
        part = self.raw(co, fs, c, mat, glow, True)
        if sum(f.normal.dot(f.calc_center_median()) for f in part.faces) < 0:
            bmesh.ops.reverse_faces(self.bm, faces=part.faces)
            self.bm.normal_update()
        return self.aim(part, pos, n, up)

    def crystal(self, pos, d, r, h, c="crystal", n=6, tip=0.35, glow=0.25, mat=GLOSS, base=0.75, spin=0.0, seed=0, vary=(0.82, 1.35)):
        """A pointed crystal growing from pos along d."""
        prof = [(0.0, 0.0), (r * base, 0.0), (r, h * (1 - tip)), (0.0, h)]
        p = self.lathe(prof, c=c, mat=mat, glow=glow, n=n)
        rr = random.Random(seed * 7919 + int(h * 9973) + n)
        b = col(c)
        p.paint(lambda ce, nn: shade(b, rr.uniform(*vary)))
        if spin:
            p.rotate(0, 0, spin)
        return self.aim(p, pos, d, (0.3, 0.2, 1))


def oval(c, u, v, a, b, n, p=2.0, phase=0.0, low=None):
    """n points of a superellipse around c in the plane of u and v, counter-clockwise from u towards v.
    p: 2 is an ellipse, 4 a rounded box. low: half height below the middle, when it differs."""
    c, u, v = Vector(c), Vector(u), Vector(v)
    out = []
    for k in range(n):
        t = TAU * k / n + phase
        ct, st = math.cos(t), math.sin(t)
        x = math.copysign(abs(ct) ** (2 / p), ct) * a
        y = math.copysign(abs(st) ** (2 / p), st) * (b if st >= 0 or low is None else low)
        out.append(c + u * x + v * y)
    return out


X, Y, Z = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1))


def facets(c, lo=0.9, hi=1.1, seed=1):
    """Paint function: every face its own slightly different shade."""
    r = random.Random(seed)
    base = col(c)
    return lambda ce, n: shade(base, r.uniform(lo, hi))


def patches(colours, freq=1.6, seed=1, jitter=0.06):
    """Paint function: coherent patches of several colours, by noise."""
    r = random.Random(seed)
    off = r.uniform(-90, 90)
    k = len(colours) - 1

    def fn(ce, n):
        d = ce.normalized() if ce.length > 1e-6 else ce
        t = clamp(0.5 + 0.95 * fbm(d, freq, off, 3)) * k
        i = min(int(t), k - 1) if k else 0
        c = mix(colours[i], colours[i + 1], t - i) if k else col(colours[0])
        return shade(c, 1.0 + r.uniform(-jitter, jitter))
    return fn


class Skin:
    """Raycasts against the model as it is at this moment."""

    def __init__(self, m, parts=None):
        if parts is None:
            self.t = BVHTree.FromBMesh(m.bm)
        else:
            vs, fs = [], []
            for p in parts:
                p._alive()
                for f in p.faces:
                    i = len(vs)
                    vs += [v.co.copy() for v in f.verts]
                    fs.append(tuple(range(i, i + len(f.verts))))
            self.t = BVHTree.FromPolygons(vs, fs)

    def cast(self, origin, d):
        """(position, normal) of the first hit, or None."""
        loc, n, _, _ = self.t.ray_cast(Vector(origin), Vector(d).normalized())
        return None if loc is None else (loc, n)

    def outer(self, d, centre=(0, 0, 0), far=20.0):
        """Outermost surface point seen from far away in direction d."""
        d = Vector(d).normalized()
        return self.cast(Vector(centre) + d * far, -d)


# ---------------------------------------------------------------- triangulating the sphere
def sphere_tris(dirs, edges=(), pole=None):
    """Delaunay triangulation of unit vectors that respects the given edges. Returns (dirs, triangles);
    dirs grows if edges cross. The pole must be a point that no edge uses."""
    dirs = [Vector(d) for d in dirs]
    pole = len(dirs) - 1 if pole is None else pole
    B = frame(-dirs[pole])
    Bt = B.transposed()
    flat, ids = [], []
    for i, d in enumerate(dirs):
        if i != pole:
            q = Bt @ d
            k = max(1e-9, 1 + q.z)
            flat.append(Vector((q.x / k, q.y / k)))
            ids.append(i)
    back = {i: k for k, i in enumerate(ids)}
    want = [(back[a], back[b]) for a, b in edges if a != pole and b != pole and a != b]
    vs, _, fs, ov, _, _ = geometry.delaunay_2d_cdt(flat, want, [], 0, 1e-7, True)
    names = []
    for i, src in enumerate(ov):
        if src:
            names.append(ids[src[0]])
        else:  # two edges crossed here
            p = vs[i]
            k = 1 + p.length_squared
            dirs.append((B @ Vector((2 * p.x / k, 2 * p.y / k, (2 - k) / k))).normalized())
            names.append(len(dirs) - 1)
    tris, count = [], {}
    for f in fs:
        t = [names[i] for i in f]
        a, b, c = (dirs[i] for i in t)
        if (b - a).cross(c - a).dot(a + b + c) < 0:
            t.reverse()
        tris.append(tuple(t))
        for i in range(3):
            e = (t[i], t[(i + 1) % 3])
            count[e] = count.get(e, 0) + 1
    for a, b in list(count):
        if (b, a) not in count:
            tris.append((b, a, pole))
    return dirs, tris


def relax(free, fixed, spacing, steps, seed=1, avoid=None):
    """Spread the free unit vectors out until they are about evenly spaced."""
    P = np.array([tuple(d) for d in free], dtype=np.float32)
    F = np.array([tuple(d) for d in fixed], dtype=np.float32).reshape(-1, 3)
    R = spacing * 1.7
    for it in range(steps):
        A = np.vstack([P, F])
        dots = np.clip(P @ A.T, -1, 1)
        dist = np.sqrt(np.maximum(0.0, 2 - 2 * dots))
        w = np.clip(1 - dist / R, 0, None) ** 2
        n = len(P)
        w[np.arange(n), np.arange(n)] = 0
        w /= np.maximum(dist, 1e-5)
        push = P * w.sum(1, keepdims=True) - w @ A
        P = P + push * spacing * 0.42
        P /= np.linalg.norm(P, axis=1, keepdims=True)
        if avoid is not None:
            for c, a in avoid:
                c = np.array(tuple(c), dtype=np.float32)
                d = P @ c
                bad = d > math.cos(a)
                if bad.any():
                    side = P[bad] - d[bad, None] * c
                    side /= np.maximum(np.linalg.norm(side, axis=1, keepdims=True), 1e-5)
                    P[bad] = c * math.cos(a) + side * math.sin(a)
    return [Vector(p).normalized() for p in P.tolist()]


class Orb:
    """A unit sphere whose vertices are placed by hand where it matters and filled in evenly elsewhere."""

    def __init__(self, seed=1):
        self.rnd = random.Random(seed)
        self.d, self.h, self.tag, self.edges = [], [], [], []
        self.zones = []      # (direction, angle): kept free of filler
        self.keep = []       # functions direction -> True where filler is not wanted
        self.craters = []    # (direction, size, floor, tag)
        self.base = lambda d: 1.0
        self.tris = []

    def add(self, d, h=0.0, tag=0):
        self.d.append(Vector(d).normalized())
        self.h.append(h)
        self.tag.append(tag)
        return len(self.d) - 1

    def chain(self, ids, closed=False):
        self.edges += list(zip(ids, ids[1:]))
        if closed:
            self.edges.append((ids[-1], ids[0]))
        return ids

    def ring(self, centre, ang, n, h=0.0, phase=0.0, wobble=0.0, tag=0):
        m, ids = frame(centre), []
        for k in range(n):
            a = TAU * k / n + phase
            s = ang * (1 + wobble * self.rnd.uniform(-1, 1))
            ids.append(self.add(m @ Vector((math.sin(s) * math.cos(a), math.sin(s) * math.sin(a), math.cos(s))), h, tag))
        return self.chain(ids, True)

    def band(self, path, width, rows, room):
        """Rows of points along a path of directions: cracks, canyons. width: half width per path point.
        rows: [(sideways -1..1, height, tag), ...]. The ends run to a point. Filler stays room away from it."""
        n, lines = len(path), [[] for _ in rows]
        for i, d in enumerate(path):
            side = d.cross(path[min(i + 1, n - 1)] - path[max(0, i - 1)]).normalized()
            if i in (0, n - 1):
                tip = self.add(d, 0.0, rows[0][2])
                for ln in lines:
                    ln.append(tip)
                continue
            for ln, (s, h, tag) in zip(lines, rows):
                k = min(1.0, width[i] / max(width))
                ln.append(self.add(d + side * width[i] * s, h * k, tag))
        for ln in lines:
            self.chain(ln)
        P = np.array([tuple(d) for d in path])
        W = np.array(width) + room
        self.keep.append(lambda d: bool((np.arccos(np.clip(P @ np.array(tuple(d)), -1, 1)) < W).any()))

    def outline(self, ids_dirs, h=0.0, tag=0):
        """Closed line of points."""
        return self.chain([self.add(d, h, tag) for d in ids_dirs], True)

    def free_spot(self, size, tries=400, gap=1.0, ok=None):
        for _ in range(tries):
            d = rand_dir(self.rnd)
            if ok and not ok(d):
                continue
            if all(d.angle(c) > a + size * gap for c, a in self.zones):
                return d
        return None

    def crater(self, centre, size, depth=0.32, rim=0.12, floor=0.62, n=None, skirt=1.36, peak=0.0, wobble=0.05, tag=0,
               spacing=0.2):
        """Raised rim, sloping wall, flat floor. size is the angle of the rim crest in radians."""
        c = Vector(centre).normalized()
        n = n or max(6, min(26, int(round(TAU * size / spacing))))
        ph = self.rnd.uniform(0, 1)
        self.ring(c, size * skirt, n, 0.0, ph + math.pi / n, wobble)
        self.ring(c, size, n, rim * size, ph, wobble)
        self.ring(c, size * floor, max(5, n if size > spacing else n - 1), -depth * size, ph, wobble)
        if size * floor > spacing * 1.25:
            self.ring(c, size * floor * 0.5, max(5, n // 2), (-depth + peak * 0.3) * size, ph, wobble)
        self.add(c, (-depth + peak) * size)
        self.zones.append((c, size * skirt * 1.05))
        self.craters.append((c, size, floor, tag))
        return c

    def scatter(self, count, sizes, **kw):
        """Craters of random size at free places, big ones first. sizes: (min, max), squared towards small."""
        ok = kw.pop("ok", None)
        rs = sorted((sizes[0] + (sizes[1] - sizes[0]) * self.rnd.random() ** 2.2 for _ in range(count)), reverse=True)
        for s in rs:
            d = self.free_spot(s * kw.get("skirt", 1.36), ok=ok, gap=1.12)
            if d:
                self.crater(d, s, **kw)

    def fill(self, spacing, steps=22):
        area = 4 * math.pi - sum(TAU * (1 - math.cos(a)) for _, a in self.zones)
        n = max(12, int(area / (spacing * spacing * 0.87)))
        free = []
        while len(free) < n:
            d = rand_dir(self.rnd)
            if all(d.angle(c) > a for c, a in self.zones) and not any(k(d) for k in self.keep):
                free.append(d)
        free = relax(free, self.d, spacing, steps, avoid=self.zones)
        free = [d for d in free if not any(k(d) for k in self.keep)]
        # the last one becomes the pole of the projection: take one far from everything placed by hand
        if self.d:
            H = np.array([tuple(d) for d in self.d])
            far = max(range(len(free)), key=lambda i: -float((H @ np.array(tuple(free[i]))).max()))
            free.append(free.pop(far))
        for d in free:
            self.add(d, 0.0)

    def triangulate(self):
        k = len(self.d)
        self.d, self.tris = sphere_tris(self.d, self.edges)
        self.h += [0.0] * (len(self.d) - k)
        self.tag += [0] * (len(self.d) - k)
        return self

    def where(self, d):
        """(crater index or -1, distance from its centre in crater sizes)"""
        best, at = -1, 9.0
        for i, (c, s, f, t) in enumerate(self.craters):
            a = d.angle(c) / s
            if a < 1.4 and a < at:
                best, at = i, a
        return best, at

    def build(self, m, r=1.0, c="rock", mat=MATTE, glow=0.0, smooth=False, scale=(1, 1, 1), shape=None):
        """shape: optional function (direction, height) -> position for bodies that are not spheres."""
        if not self.tris:
            self.triangulate()
        self.scale = scale
        if shape:
            return m.raw([shape(d, self.base(d) - 1 + h) for d, h in zip(self.d, self.h)], self.tris, c, mat, glow, smooth)
        co = []
        for d, h in zip(self.d, self.h):
            q = d * (r * (self.base(d) + h))
            co.append(Vector((q.x * scale[0], q.y * scale[1], q.z * scale[2])))
        return m.raw(co, self.tris, c, mat, glow, smooth)

    def face_dir(self, i):
        """Direction of the middle of triangle i on the unit sphere (triangles keep their order in the Part)."""
        a, b, c = self.tris[i]
        return (self.d[a] + self.d[b] + self.d[c]).normalized()

    def face_tags(self, i):
        return [self.tag[k] for k in self.tris[i]]

    def dir_of(self, ce):
        s = self.scale
        return Vector((ce.x / s[0], ce.y / s[1], ce.z / s[2])).normalized()


# ---------------------------------------------------------------- plates
def voronoi(sites, smoothing=3, merge=0.16):
    """Cells around unit vectors: list of (centre, [corner directions counter-clockwise])."""
    sites = [Vector(s).normalized() for s in sites]
    for step in range(smoothing + 1):
        _, tris = sphere_tris(sites)
        around = [[] for _ in sites]
        for t in tris:
            a, b, c = (sites[i] for i in t)
            q = (b - a).cross(c - a)
            q = q.normalized() if q.length > 1e-9 else (a + b + c).normalized()
            if q.dot(a) < 0:
                q = -q
            for i in t:
                around[i].append(q)
        cells = []
        for s, qs in zip(sites, around):
            B = frame(s).transposed()
            qs = sorted(qs, key=lambda q: math.atan2((B @ q).y, (B @ q).x))
            cells.append((s, qs))
        if step < smoothing:
            sites = [sum((q for q in qs), Vector()).normalized() for s, qs in cells]
    out = []
    for s, qs in cells:
        size = sum(q.angle(s) for q in qs) / len(qs)
        keep = []
        for q in qs:
            if keep and q.angle(keep[-1]) < size * merge:
                keep[-1] = (keep[-1] + q).normalized()
            else:
                keep.append(q)
        if len(keep) > 3 and keep[0].angle(keep[-1]) < size * merge:
            keep[0] = (keep[0] + keep.pop()).normalized()
        out.append((s, keep))
    return out


def geodesic(freq):
    """Directions of a geodesic sphere: 10 * freq^2 + 2 points. Their voronoi cells are hexagons and 12 pentagons."""
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=1, radius=1.0)
    pts = {}
    for f in bm.faces:
        a, b, c = (v.co.copy() for v in f.verts)
        for i in range(freq + 1):
            for j in range(freq + 1 - i):
                d = (a * (freq - i - j) + b * i + c * j).normalized()
                pts[(round(d.x, 4), round(d.y, 4), round(d.z, 4))] = d
    bm.free()
    return list(pts.values())


def inset(centre, corners, dist):
    """Move every side of a cell inwards by the angle dist. The number of corners stays the same."""
    B = frame(centre)
    Bt = B.transposed()
    P = [Vector((q.x / q.z, q.y / q.z)) for q in (Bt @ c for c in corners)]
    n, out = len(P), []
    for i in range(n):
        a, b, c = P[i - 1], P[i], P[(i + 1) % n]
        e, f = (b - a).normalized(), (c - b).normalized()
        n1, n2 = Vector((-e.y, e.x)), Vector((-f.y, f.x))
        out.append(b + (n1 + n2) * (dist / max(0.5, 1 + n1.dot(n2))))
    for i in range(n):  # a side that turned round has vanished
        j = (i + 1) % n
        if (out[j] - out[i]).dot(P[j] - P[i]) < 0:
            out[i] = out[j] = (out[i] + out[j]) / 2
    return [(B @ Vector((p.x, p.y, 1.0))).normalized() for p in out]


def plate(m, centre, rings, c="rock", mat=MATTE, glow=0.0, cap=True, fan=None, back=False):
    """One plate. rings: [(corner directions, radius), ...] from the foot to the top.
    fan: radius of a raised middle point instead of a flat top."""
    pts = [[d * r for d in ds] for ds, r in rings]
    if fan is not None:
        pts.append([Vector(centre) * fan])
        cap = False
    return m.loft(pts, c, mat, glow, caps=(back, cap))


def ribbon(m, dirs, width, r=1.0, h=0.02, c="rust", mat=MATTE, glow=0.0, foot=0.01, smooth=False):
    """A raised line on a sphere of radius r. width: angle, a number or one per direction."""
    n = len(dirs)
    ws = width if isinstance(width, (list, tuple)) else [width] * n
    rows = []
    for i, d in enumerate(dirs):
        t = (dirs[min(i + 1, n - 1)] - dirs[max(i - 1, 0)])
        side = d.cross(t).normalized()
        w = ws[i]
        a, b = (d - side * w).normalized(), (d + side * w).normalized()
        # left to right when walking along the line, so that the skin faces outwards
        rows.append([b * (r - foot), b.lerp(d, 0.35).normalized() * (r + h), a.lerp(d, 0.35).normalized() * (r + h), a * (r - foot)])
    return m.loft(rows, c, mat, glow, smooth, closed=False)


def stripe(m, dirs, width, r=1.004, c="rust", mat=SATIN, glow=0.0):
    """A line painted on a smooth sphere, pointed at both ends. width: angle, a number or one per direction."""
    n = len(dirs)
    ws = width if isinstance(width, (list, tuple)) else [width] * n
    rows = []
    for i, d in enumerate(dirs):
        side = d.cross(dirs[min(i + 1, n - 1)] - dirs[max(i - 1, 0)]).normalized()
        rows.append([d * r] if i in (0, n - 1) else [(d + side * ws[i]).normalized() * r, (d - side * ws[i]).normalized() * r])
    co, f, at = [], [], []
    for row in rows:
        at.append(len(co))
        co += row
    for i in range(n - 1):
        a, b = at[i], at[i + 1]
        if len(rows[i]) == 1:
            f.append((a, b + 1, b))
        elif len(rows[i + 1]) == 1:
            f.append((a, a + 1, b))
        else:
            f.append((a, a + 1, b + 1, b))
    return m.raw(co, f, c, mat, glow, True)


def arc(a, b, n, bow=0.0):
    """Directions along the great circle from a to b, pushed sideways by bow in the middle."""
    a, b = Vector(a).normalized(), Vector(b).normalized()
    side = a.cross(b).normalized()
    out = []
    for i in range(n):
        t = i / (n - 1)
        out.append((a.slerp(b, t) + side * bow * math.sin(math.pi * t)).normalized())
    return out


# ---------------------------------------------------------------- small things on curved surfaces
def spot(m, pos, n, r, c="#FFF6CF", glow=1.0, sides=6, h=None):
    """Glowing dot."""
    h = r * 0.25 if h is None else h
    co = [Vector((0, 0, h))] + [Vector((math.cos(TAU * k / sides) * r, math.sin(TAU * k / sides) * r, 0)) for k in range(sides)]
    p = m.raw(co, [(0, 1 + k, 1 + (k + 1) % sides) for k in range(sides)], c, SATIN, glow)
    return m.aim(p, Vector(pos) + Vector(n) * 0.004, n)


def trace(m, hits, w, c="#FFF6CF", glow=0.9, lift=0.006, mat=SATIN, taper=False):
    """Thin flat line following a surface. hits: [(position, normal), ...]. taper: it runs out thin, like a crack."""
    co, f = [], []
    for i, (q, n) in enumerate(hits):
        a, b = hits[max(0, i - 1)][0], hits[min(len(hits) - 1, i + 1)][0]
        side = Vector(n).cross(b - a).normalized() * w * (1 - 0.88 * i / (len(hits) - 1) if taper else 1)
        co += [q + n * lift + side, q + n * lift - side]
        if i:
            f.append((2 * i - 2, 2 * i - 1, 2 * i + 1, 2 * i))
    return m.raw(co, f, c, mat, glow, True)


def lerp_table(rows, x):
    """rows: [(x, a, b, ...)] sorted by x, blended with a smooth curve."""
    if x <= rows[0][0]:
        return rows[0][1:]
    for i in range(len(rows) - 1):
        a, b = rows[i], rows[i + 1]
        if x <= b[0]:
            t = (x - a[0]) / (b[0] - a[0])
            p, q = rows[max(0, i - 1)], rows[min(len(rows) - 1, i + 2)]
            out = []
            for k in range(1, len(a)):
                m0 = (b[k] - p[k]) / max(1e-6, b[0] - p[0]) * (b[0] - a[0])
                m1 = (q[k] - a[k]) / max(1e-6, q[0] - a[0]) * (b[0] - a[0])
                t2, t3 = t * t, t * t * t
                out.append((2 * t3 - 3 * t2 + 1) * a[k] + (t3 - 2 * t2 + t) * m0 + (-2 * t3 + 3 * t2) * b[k] + (t3 - t2) * m1)
            return tuple(out)
    return rows[-1][1:]
