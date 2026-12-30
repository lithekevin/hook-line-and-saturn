"""Shared modelling kit for Hook, Line & Saturn.

Every model is built from code. A Model collects primitives; every face carries a colour, a glow amount,
a roughness and a metallic value. finish() bakes soft ambient occlusion into the corner colours and writes
Art/meshes/<name>.hlsm, which the Unreal import commandlet turns into a static mesh.

.hlsm layout, little endian:
    4 bytes  "HLSM"
    uint32   version (1)
    uint32   triangle count
    then for every triangle, 3 corners, each:
        3 x float32  position in metres (Blender axes: Z up, +X forward)
        3 x float32  normal
        4 x uint8    sRGB colour, alpha = glow
        2 x float32  uv (roughness, metallic) or real UVs for effect meshes
"""
import bpy
import bmesh
import json
import math
import os
import random
import struct
import sys

from mathutils import Euler, Matrix, Quaternion, Vector, noise
from mathutils.bvhtree import BVHTree

HERE = os.path.dirname(os.path.abspath(__file__))
ART = os.path.dirname(HERE)
MESHES = os.path.join(ART, "meshes")
THUMBS = os.path.join(ART, "thumbs")
PREVIEWS = os.path.join(ART, "previews")
for _d in (MESHES, THUMBS, PREVIEWS):
    os.makedirs(_d, exist_ok=True)

TAU = math.pi * 2.0

# ---------------------------------------------------------------- palette
PAL = {
    # interface colours that also appear in the world
    "ink": "#1B2240", "night": "#0E1430", "paper": "#F6E9CF", "papershade": "#E6D3AE",
    "coral": "#E8533F", "mustard": "#E9A820", "sea": "#2C8C84", "sky": "#7FC4D6", "rose": "#D9778B",
    # resources
    "ore": "#F08A3C", "ice": "#7FD6F2", "alloy": "#B9C0D9", "crystal": "#E85DB0", "life": "#7CCB5B",
    "stardust": "#FFD25E", "pearl": "#FBE3E6",
    # materials
    "rock": "#9A8C7E", "rock_dark": "#6E6259", "rock_light": "#C2B5A3", "rock_red": "#B0654A",
    "snow": "#EAF6FB", "ice_deep": "#3F9CC9", "ice_pale": "#BDEBF7",
    "steel": "#8D97B0", "steel_dark": "#4C556E", "steel_light": "#CDD4E3", "rust": "#A9512F",
    "brass": "#D9A441", "copper": "#C9713C", "wood": "#A8683C", "wood_dark": "#6F4227", "wood_light": "#D09A5E",
    "white": "#FFFDF6", "black": "#1A1C28", "suit": "#F3E6CC", "suit_shade": "#D9C6A2",
    "leaf": "#5DB04C", "leaf_dark": "#34803F", "leaf_light": "#A5D65A", "moss": "#7D9B45",
    "lava": "#FF7A2E", "glow_warm": "#FFE2A0", "glow_blue": "#9FE8FF", "glow_pink": "#FF9AD5",
}
TEAM = (1.0, 0.0, 1.0)  # replaced by the player's colour in game

# roughness, metallic
MATTE = (0.88, 0.0)
SATIN = (0.52, 0.0)
GLOSS = (0.16, 0.0)
GLASS = (0.05, 0.0)
METAL = (0.36, 0.9)
POLISHED = (0.14, 1.0)


def col(c):
    """Palette name, "#RRGGBB" or an (r, g, b) tuple of sRGB values 0..1."""
    if isinstance(c, str):
        c = PAL.get(c, c)
        c = c.lstrip("#")
        return tuple(int(c[i:i + 2], 16) / 255.0 for i in (0, 2, 4))
    return tuple(c[:3])


def mix(a, b, t):
    a, b = col(a), col(b)
    return tuple(a[i] + (b[i] - a[i]) * t for i in range(3))


def shade(c, f):
    """f < 1 darkens, f > 1 lightens towards white."""
    c = col(c)
    if f <= 1.0:
        return tuple(v * f for v in c)
    return mix(c, (1, 1, 1), min(1.0, f - 1.0))


def lin(c):
    return tuple((v / 12.92) if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4 for v in c)


# ---------------------------------------------------------------- model
class Part:
    """A handle on the faces and vertices that one primitive added."""

    def __init__(self, model, verts, faces):
        self.m = model
        self.verts = list(verts)
        self.faces = list(faces)

    def _alive(self):
        self.verts = [v for v in self.verts if v.is_valid]
        self.faces = [f for f in self.faces if f.is_valid]

    def paint(self, c, glow=None, mat=None, where=None):
        """Recolour faces. c may be a colour or a function (centre, normal) -> colour or None.
        where(centre, normal) -> bool limits it to some faces."""
        self._alive()
        for f in self.faces:
            ce, n = f.calc_center_median(), f.normal
            if where and not where(ce, n):
                continue
            value = c(ce, n) if callable(c) else c
            if value is not None:
                f[self.m.lcol] = Vector(col(value))
            if glow is not None:
                f[self.m.lglow] = glow(ce, n) if callable(glow) else glow
            if mat is not None:
                f[self.m.lrough], f[self.m.lmetal] = mat
        return self

    def smooth(self, on=True):
        self._alive()
        for f in self.faces:
            f.smooth = on
        return self

    def move(self, x=0, y=0, z=0):
        self._alive()
        bmesh.ops.translate(self.m.bm, verts=self.verts, vec=Vector((x, y, z)))
        return self

    def rotate(self, rx=0, ry=0, rz=0, about=(0, 0, 0)):
        """Degrees, applied X then Y then Z about a point."""
        self._alive()
        mat = Euler((math.radians(rx), math.radians(ry), math.radians(rz))).to_matrix()
        bmesh.ops.rotate(self.m.bm, verts=self.verts, cent=Vector(about), matrix=mat)
        self.m.bm.normal_update()
        return self

    def scale(self, x=1, y=None, z=None, about=(0, 0, 0)):
        self._alive()
        y = x if y is None else y
        z = x if z is None else z
        c = Vector(about)
        for v in self.verts:
            d = v.co - c
            v.co = c + Vector((d.x * x, d.y * y, d.z * z))
        self.m.bm.normal_update()
        return self

    def displace(self, fn):
        """fn(co) -> new co, called with a copy of every vertex position."""
        self._alive()
        for v in self.verts:
            v.co = Vector(fn(v.co.copy()))
        self.m.bm.normal_update()
        return self

    def jitter(self, amount, seed=1):
        self._alive()
        r = random.Random(seed)
        for v in self.verts:
            v.co += Vector((r.uniform(-1, 1), r.uniform(-1, 1), r.uniform(-1, 1))) * amount
        self.m.bm.normal_update()
        return self


class Model:
    def __init__(self, name, seed=1):
        self.name = name
        self.rnd = random.Random(seed)
        self.bm = bmesh.new()
        self.lcol = self.bm.faces.layers.float_vector.new("col")
        self.lglow = self.bm.faces.layers.float.new("glow")
        self.lrough = self.bm.faces.layers.float.new("rough")
        self.lmetal = self.bm.faces.layers.float.new("metal")
        self.luv = self.bm.loops.layers.uv.new("uv")
        self.real_uv = False  # effect meshes keep their own UVs
        self.vcol = None      # optional fn(position, normal, colour) -> colour, per corner, for gradients
        self.ao = 0.62        # how dark the darkest crease gets removed; 0 disables the bake
        self.ao_dist = 0.45   # reach of the occlusion rays relative to the model size
        self.ground = None    # z of a virtual ground plane that also occludes (machines, decor)
        self.data = None

    # ---- bookkeeping
    def _add(self, before_v, before_f, c, mat, glow, smooth):
        verts = [v for v in self.bm.verts if v not in before_v]
        faces = [f for f in self.bm.faces if f not in before_f]
        c = Vector(col(c))
        for f in faces:
            f[self.lcol] = c
            f[self.lglow] = glow
            f[self.lrough], f[self.lmetal] = mat
            f.smooth = smooth
        self.bm.normal_update()
        return Part(self, verts, faces)

    def _snap(self):
        return set(self.bm.verts), set(self.bm.faces)

    def _place(self, verts, loc, rot):
        m = Matrix.Translation(Vector(loc)) @ Euler([math.radians(a) for a in rot]).to_matrix().to_4x4()
        bmesh.ops.transform(self.bm, matrix=m, verts=verts)

    def _bevel(self, before_v, amount, segments):
        if amount <= 0:
            return
        edges = [e for e in self.bm.edges if e.verts[0] not in before_v and e.verts[1] not in before_v
                 and len(e.link_faces) == 2 and e.calc_face_angle(0) > 0.5]
        bmesh.ops.bevel(self.bm, geom=edges, offset=amount, segments=segments, profile=0.6, affect="EDGES",
                        clamp_overlap=True)

    # ---- primitives. loc in metres, rot in degrees
    def box(self, size, loc=(0, 0, 0), rot=(0, 0, 0), c="rock", mat=MATTE, glow=0.0, bevel=0.0, segs=1, smooth=False):
        bv, bf = self._snap()
        r = bmesh.ops.create_cube(self.bm, size=1.0)
        bmesh.ops.scale(self.bm, verts=r["verts"], vec=Vector(size))
        self._bevel(bv, bevel, segs)
        new = [v for v in self.bm.verts if v not in bv]
        self._place(new, loc, rot)
        return self._add(bv, bf, c, mat, glow, smooth)

    def cyl(self, r1, r2, h, loc=(0, 0, 0), rot=(0, 0, 0), c="rock", mat=MATTE, glow=0.0, n=12, bevel=0.0, segs=1,
            smooth=False, caps=True):
        """Cylinder or cone along Z, centred on loc. r1 is the bottom radius, r2 the top."""
        bv, bf = self._snap()
        bmesh.ops.create_cone(self.bm, cap_ends=caps, cap_tris=False, segments=n, radius1=max(r1, 1e-5),
                              radius2=max(r2, 1e-5), depth=h)
        self._bevel(bv, bevel, segs)
        new = [v for v in self.bm.verts if v not in bv]
        bmesh.ops.remove_doubles(self.bm, verts=new, dist=1e-4)
        new = [v for v in self.bm.verts if v not in bv]
        self._place(new, loc, rot)
        return self._add(bv, bf, c, mat, glow, smooth)

    def ball(self, r, loc=(0, 0, 0), c="rock", mat=MATTE, glow=0.0, sub=2, scale=(1, 1, 1), rot=(0, 0, 0), smooth=False):
        """Icosphere. sub 1 = 80 triangles, 2 = 320, 3 = 1280."""
        bv, bf = self._snap()
        # create_icosphere invalidates every existing vertex handle in Blender 5.3, so build it on the side and copy it in
        tmp = bmesh.new()
        bmesh.ops.create_icosphere(tmp, subdivisions=sub + 1, radius=r)
        tmp.verts.ensure_lookup_table()
        new = [self.bm.verts.new((v.co.x * scale[0], v.co.y * scale[1], v.co.z * scale[2])) for v in tmp.verts]
        tmp.verts.index_update()
        for f in tmp.faces:
            self.bm.faces.new([new[v.index] for v in f.verts])
        tmp.free()
        self._place(new, loc, rot)
        return self._add(bv, bf, c, mat, glow, smooth)

    def globe(self, r, loc=(0, 0, 0), c="rock", mat=MATTE, glow=0.0, u=24, v=14, scale=(1, 1, 1), rot=(0, 0, 0), smooth=True):
        """Latitude/longitude sphere, for banded planets and helmets."""
        bv, bf = self._snap()
        bmesh.ops.create_uvsphere(self.bm, u_segments=u, v_segments=v, radius=r)
        new = [w for w in self.bm.verts if w not in bv]
        for w in new:
            w.co = Vector((w.co.x * scale[0], w.co.y * scale[1], w.co.z * scale[2]))
        self._place(new, loc, rot)
        return self._add(bv, bf, c, mat, glow, smooth)

    def lathe(self, profile, loc=(0, 0, 0), rot=(0, 0, 0), c="rock", mat=MATTE, glow=0.0, n=16, smooth=False, arc=360.0):
        """Spin a profile [(radius, z), ...] about Z. Listed bottom to top gives outward normals."""
        bv, bf = self._snap()
        full = abs(arc - 360.0) < 1e-3
        steps = n if full else n + 1
        rings = []
        for i in range(steps):
            a = math.radians(arc) * i / n
            ring = [self.bm.verts.new((max(r, 0.0) * math.cos(a), max(r, 0.0) * math.sin(a), z)) for r, z in profile]
            rings.append(ring)
        count = n
        for i in range(count):
            a, b = rings[i], rings[(i + 1) % steps]
            for j in range(len(profile) - 1):
                quad = [a[j], b[j], b[j + 1], a[j + 1]]
                try:
                    self.bm.faces.new(quad)
                except ValueError:
                    pass
        new = [v for v in self.bm.verts if v not in bv]
        bmesh.ops.remove_doubles(self.bm, verts=new, dist=1e-5)
        bmesh.ops.dissolve_degenerate(self.bm, edges=[e for e in self.bm.edges if e.verts[0] not in bv], dist=1e-6)
        new = [v for v in self.bm.verts if v not in bv]
        self._place(new, loc, rot)
        return self._add(bv, bf, c, mat, glow, smooth)

    def torus(self, R, r, loc=(0, 0, 0), rot=(0, 0, 0), c="rock", mat=MATTE, glow=0.0, n=20, m=8, smooth=False, arc=360.0):
        prof = [(R + r * math.cos(TAU * j / m), r * math.sin(TAU * j / m)) for j in range(m + 1)]
        return self.lathe(prof, loc, rot, c, mat, glow, n, smooth, arc)

    def tube(self, points, r, c="rock", mat=MATTE, glow=0.0, n=8, smooth=False, caps=True):
        """Sweep a circle along points. r is a number or a list with one radius per point."""
        bv, bf = self._snap()
        pts = [Vector(p) for p in points]
        rad = r if isinstance(r, (list, tuple)) else [r] * len(pts)
        rings, up = [], None
        for i, p in enumerate(pts):
            t = (pts[min(i + 1, len(pts) - 1)] - pts[max(i - 1, 0)]).normalized()
            if up is None:
                up = Vector((0, 0, 1)) if abs(t.z) < 0.9 else Vector((1, 0, 0))
            side = t.cross(up)
            side = side.normalized() if side.length > 1e-6 else t.orthogonal().normalized()
            up = side.cross(t).normalized()
            rings.append([self.bm.verts.new(p + (side * math.cos(TAU * k / n) + up * math.sin(TAU * k / n)) * max(rad[i], 1e-4))
                          for k in range(n)])
        for i in range(len(rings) - 1):
            for k in range(n):
                self.bm.faces.new([rings[i][k], rings[i][(k + 1) % n], rings[i + 1][(k + 1) % n], rings[i + 1][k]])
        if caps:
            self.bm.faces.new(list(reversed(rings[0])))
            self.bm.faces.new(rings[-1])
        new_f = [f for f in self.bm.faces if f not in bf]
        bmesh.ops.recalc_face_normals(self.bm, faces=new_f)
        return self._add(bv, bf, c, mat, glow, smooth)

    def slab(self, outline, thick, loc=(0, 0, 0), rot=(0, 0, 0), c="rock", mat=MATTE, glow=0.0, bevel=0.0, segs=1, smooth=False):
        """Extrude a 2D outline [(x, y), ...] (counter-clockwise) along Z, centred on z = 0."""
        bv, bf = self._snap()
        bot = [self.bm.verts.new((x, y, -thick / 2)) for x, y in outline]
        top = [self.bm.verts.new((x, y, thick / 2)) for x, y in outline]
        self.bm.faces.new(list(reversed(bot)))
        self.bm.faces.new(top)
        k = len(outline)
        for i in range(k):
            self.bm.faces.new([bot[i], bot[(i + 1) % k], top[(i + 1) % k], top[i]])
        self.bm.normal_update()
        self._bevel(bv, bevel, segs)
        new = [v for v in self.bm.verts if v not in bv]
        self._place(new, loc, rot)
        return self._add(bv, bf, c, mat, glow, smooth)

    def hull(self, points, c="rock", mat=MATTE, glow=0.0, bevel=0.0, smooth=False, loc=(0, 0, 0), rot=(0, 0, 0)):
        """Convex hull of points: rocks, gems, shards."""
        bv, bf = self._snap()
        vs = [self.bm.verts.new(p) for p in points]
        r = bmesh.ops.convex_hull(self.bm, input=vs)
        junk = [g for g in r["geom_interior"] + r["geom_unused"] if isinstance(g, bmesh.types.BMVert)]
        if junk:
            bmesh.ops.delete(self.bm, geom=list(set(junk)), context="VERTS")
        new_f = [f for f in self.bm.faces if f not in bf]
        bmesh.ops.recalc_face_normals(self.bm, faces=new_f)
        bmesh.ops.dissolve_limit(self.bm, angle_limit=0.03, verts=[v for v in self.bm.verts if v not in bv],
                                 edges=[e for e in self.bm.edges if e.verts[0] not in bv and e.verts[1] not in bv])
        self._bevel(bv, bevel, 1)
        new = [v for v in self.bm.verts if v not in bv]
        self._place(new, loc, rot)
        return self._add(bv, bf, c, mat, glow, smooth)

    def rock(self, r, loc=(0, 0, 0), c="rock", sub=2, rough=0.22, freq=1.1, seed=1, scale=(1, 1, 1), mat=MATTE, smooth=False,
             craters=0, crater_size=(0.18, 0.42), crater_c=None, rot=(0, 0, 0)):
        """Noisy icosphere, optionally with craters. Faces get a little colour variation."""
        rr = random.Random(seed)
        off = Vector((rr.uniform(-50, 50), rr.uniform(-50, 50), rr.uniform(-50, 50)))
        pits = []
        for _ in range(craters):
            d = Vector((rr.gauss(0, 1), rr.gauss(0, 1), rr.gauss(0, 1))).normalized()
            pits.append((d, rr.uniform(*crater_size)))
        p = self.ball(r, (0, 0, 0), c, mat, 0.0, sub, (1, 1, 1), smooth=smooth)

        def push(co):
            d = co.normalized()
            h = 1.0 + rough * noise.fractal(d * freq + off, 1.0, 2.0, 4)
            for pd, ps in pits:
                a = d.angle(pd) / ps
                if a < 1.0:
                    h -= ps * 0.38 * (1.0 - a * a)
                elif a < 1.35:
                    h += ps * 0.10 * (1.0 - (a - 1.0) / 0.35)
            q = d * r * h
            return Vector((q.x * scale[0], q.y * scale[1], q.z * scale[2]))

        p.displace(push)
        base = col(c)
        pit = col(crater_c) if crater_c else shade(base, 0.72)

        def tint(ce, n):
            d = Vector((ce.x / scale[0], ce.y / scale[1], ce.z / scale[2])).normalized()
            t = noise.noise(d * 2.3 + off)
            v = mix(shade(base, 0.86), shade(base, 1.12), 0.5 + 0.5 * t)
            for pd, ps in pits:
                a = d.angle(pd) / ps
                if a < 0.95:
                    v = mix(pit, v, max(0.0, a) ** 3)
            return v

        p.paint(tint)
        self._place(p.verts, loc, rot)
        self.bm.normal_update()
        return p

    def gem(self, r, h, loc=(0, 0, 0), rot=(0, 0, 0), c="crystal", n=6, tip=0.35, glow=0.25, mat=GLOSS, base=0.75):
        """A pointed crystal column growing up from loc."""
        prof = [(0.0, 0.0), (r * base, 0.0), (r, h * (1 - tip)), (0.0, h)]
        p = self.lathe(prof, loc, rot, c, mat, glow, n)
        b = col(c)
        rr = random.Random(int(abs(loc[0] * 131 + loc[1] * 57 + h * 977)) + n)
        p.paint(lambda ce, nn: mix(shade(b, 0.82), shade(b, 1.35), rr.random()))
        return p

    # ---- whole model helpers
    def all(self):
        return Part(self, self.bm.verts, self.bm.faces)

    def size(self):
        self.bm.verts.ensure_lookup_table()
        lo = Vector((min(v.co.x for v in self.bm.verts), min(v.co.y for v in self.bm.verts), min(v.co.z for v in self.bm.verts)))
        hi = Vector((max(v.co.x for v in self.bm.verts), max(v.co.y for v in self.bm.verts), max(v.co.z for v in self.bm.verts)))
        return lo, hi

    def fit(self, radius=1.0, centre=True):
        """Centre on the origin and scale so the furthest vertex is at radius. Used by everything in the sky."""
        lo, hi = self.size()
        c = (lo + hi) / 2 if centre else Vector((0, 0, 0))
        far = max((v.co - c).length for v in self.bm.verts)
        for v in self.bm.verts:
            v.co = (v.co - c) * (radius / far)
        self.bm.normal_update()
        return self

    # ---- bake and export
    def bake(self):
        bm = self.bm.copy()
        lcol, lglow = bm.faces.layers.float_vector["col"], bm.faces.layers.float["glow"]
        lrough, lmetal = bm.faces.layers.float["rough"], bm.faces.layers.float["metal"]
        luv = bm.loops.layers.uv["uv"]
        bmesh.ops.triangulate(bm, faces=bm.faces[:], quad_method="BEAUTY", ngon_method="BEAUTY")
        bm.normal_update()
        lo, hi = self.size()
        diag = (hi - lo).length
        tree = BVHTree.FromBMesh(bm) if self.ao > 0 else None
        reach = diag * self.ao_dist
        rays = []
        rr = random.Random(7)
        for i in range(20):  # cosine weighted hemisphere, fixed pattern
            u = (i + 0.5) / 20
            ph = i * 2.399963
            s = math.sqrt(u)
            rays.append((s * math.cos(ph), s * math.sin(ph), math.sqrt(1 - u)))
        cache = {}

        def occlusion(co, n):
            key = (round(co.x, 4), round(co.y, 4), round(co.z, 4), round(n.x, 2), round(n.y, 2), round(n.z, 2))
            if key in cache:
                return cache[key]
            t = n.orthogonal().normalized()
            b = n.cross(t)
            start = co + n * (diag * 0.004)
            lost = 0.0
            for x, y, z in rays:
                d = t * x + b * y + n * z
                hit = tree.ray_cast(start, d, reach)
                dist = hit[3] if hit[0] is not None else None
                if self.ground is not None and d.z < -1e-4:
                    g = (self.ground - start.z) / d.z
                    if 0 <= g < reach and (dist is None or g < dist):
                        dist = g
                if dist is not None:
                    lost += 1.0 - dist / reach
            v = 1.0 - lost / len(rays)
            cache[key] = v
            return v

        out = []
        for f in bm.faces:
            c0, glow = tuple(f[lcol]), f[lglow]
            uvm = (f[lrough], f[lmetal])
            team = c0[0] > 0.995 and c0[1] < 0.005 and c0[2] > 0.995
            tri = []
            for loop in f.loops:
                co = loop.vert.co
                n = loop.vert.normal if f.smooth else f.normal
                c = c0
                if not team:
                    if self.vcol:
                        c = col(self.vcol(co, n, c0))
                    if tree is not None and glow < 0.9:
                        a = occlusion(co, n if n.length > 0 else Vector((0, 0, 1)))
                        a = 1.0 - (1.0 - a) * self.ao * (1.0 - glow)
                        # creases go darker and a touch cooler, like bounced night light
                        c = (c[0] * a, c[1] * (a ** 0.95), c[2] * (a ** 0.85))
                uv = tuple(loop[luv].uv) if self.real_uv else uvm
                tri.append((tuple(co), tuple(n), (c[0], c[1], c[2], glow), uv))
            out.append(tri)
        bm.free()
        self.data = out
        return out

    def finish(self):
        """Bake and write Art/meshes/<name>.hlsm."""
        if self.data is None:
            self.bake()
        path = os.path.join(MESHES, self.name + ".hlsm")
        blob = bytearray(b"HLSM" + struct.pack("<II", 1, len(self.data)))
        for tri in self.data:
            for co, n, c, uv in tri:
                blob += struct.pack("<6f4B2f", *co, *n, *[max(0, min(255, int(round(v * 255)))) for v in c], *uv)
        with open(path, "wb") as fh:
            fh.write(blob)
        lo, hi = self.size()
        print("MESH %-28s %6d tris  x %.2f..%.2f  y %.2f..%.2f  z %.2f..%.2f"
              % (self.name, len(self.data), lo.x, hi.x, lo.y, hi.y, lo.z, hi.z))
        return self


# ---------------------------------------------------------------- preview rendering
def load(name):
    """Read a finished .hlsm back: list of triangles of (co, normal, colour, uv)."""
    raw = open(os.path.join(MESHES, name + ".hlsm"), "rb").read()
    assert raw[:4] == b"HLSM"
    count = struct.unpack_from("<I", raw, 8)[0]
    rec = struct.Struct("<6f4B2f")
    out, pos = [], 12
    for _ in range(count):
        tri = []
        for _ in range(3):
            v = rec.unpack_from(raw, pos)
            pos += rec.size
            tri.append((v[0:3], v[3:6], tuple(x / 255 for x in v[6:10]), v[10:12]))
        out.append(tri)
    return out


_material = None


def _mat():
    global _material
    if _material:
        return _material
    m = bpy.data.materials.new("hls")
    try:
        m.use_nodes = True
    except Exception:
        pass
    nt = m.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    attr = nt.nodes.new("ShaderNodeAttribute"); attr.attribute_name = "Col"
    glow = nt.nodes.new("ShaderNodeAttribute"); glow.attribute_name = "Glow"
    surf = nt.nodes.new("ShaderNodeAttribute"); surf.attribute_name = "Surf"
    sep = nt.nodes.new("ShaderNodeSeparateColor")
    mul = nt.nodes.new("ShaderNodeMath"); mul.operation = "MULTIPLY"; mul.inputs[1].default_value = 2.2
    nt.links.new(attr.outputs["Color"], bsdf.inputs["Base Color"])
    nt.links.new(attr.outputs["Color"], bsdf.inputs["Emission Color"])
    nt.links.new(glow.outputs["Fac"], mul.inputs[0])
    nt.links.new(mul.outputs[0], bsdf.inputs["Emission Strength"])
    nt.links.new(surf.outputs["Color"], sep.inputs[0])
    nt.links.new(sep.outputs[0], bsdf.inputs["Roughness"])
    nt.links.new(sep.outputs[1], bsdf.inputs["Metallic"])
    nt.links.new(bsdf.outputs[0], out.inputs[0])
    _material = m
    return m


def to_object(name, tris, team="coral", flat_surf=False):
    me = bpy.data.meshes.new(name)
    verts, faces, norms, cols, glows, surf = [], [], [], [], [], []
    tc = col(team)
    for t in tris:
        i = len(verts)
        for co, n, c, uv in t:
            verts.append(co)
            norms.append(Vector(n).normalized() if Vector(n).length > 0 else Vector((0, 0, 1)))
            rgb = c[:3]
            if rgb[0] > 0.99 and rgb[1] < 0.01 and rgb[2] > 0.99:
                rgb = tc
            cols.append((*lin(rgb), 1.0))
            glows.append(c[3])
            surf.append((0.8, 0.0, 0.0, 1.0) if flat_surf else (max(0.0, min(1.0, uv[0])), max(0.0, min(1.0, uv[1])), 0.0, 1.0))
        faces.append((i, i + 1, i + 2))
    me.from_pydata(verts, [], faces)
    a = me.attributes.new("Col", "FLOAT_COLOR", "CORNER")
    a.data.foreach_set("color", [x for c in cols for x in c])
    b = me.attributes.new("Surf", "FLOAT_COLOR", "CORNER")
    b.data.foreach_set("color", [x for c in surf for x in c])
    g = me.attributes.new("Glow", "FLOAT", "CORNER")
    g.data.foreach_set("value", glows)
    for p in me.polygons:
        p.use_smooth = True
    me.normals_split_custom_set(norms)
    ob = bpy.data.objects.new(name, me)
    me.materials.append(_mat())
    bpy.context.scene.collection.objects.link(ob)
    return ob


def scene(w, h, transparent=False, bg="#26345C", ortho=None, cam=(6, -6, 5), look=(0, 0, 0), lens=50, samples=24):
    sc = bpy.context.scene
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o, do_unlink=True)
    sc.render.engine = "BLENDER_EEVEE"
    try:
        sc.eevee.taa_render_samples = samples
        sc.eevee.use_raytracing = False
    except Exception:
        pass
    sc.render.resolution_x, sc.render.resolution_y = w, h
    sc.render.film_transparent = transparent
    sc.view_settings.view_transform = "Standard"
    world = bpy.data.worlds.new("w")
    sc.world = world
    try:
        world.use_nodes = True
        node = world.node_tree.nodes.get("Background")
        node.inputs[0].default_value = (*lin(col(bg)), 1)
        node.inputs[1].default_value = 1.0
    except Exception:
        world.color = lin(col(bg))
    for energy, ang, tint in ((3.4, (48, 8, 38), (1.0, 0.95, 0.86)), (0.9, (68, 0, 215), (0.62, 0.78, 1.0)), (0.5, (170, 0, 0), (0.75, 0.7, 1.0))):
        d = bpy.data.lights.new("sun", "SUN")
        d.energy, d.color, d.angle = energy, tint, 0.06
        o = bpy.data.objects.new("sun", d)
        o.rotation_euler = [math.radians(a) for a in ang]
        sc.collection.objects.link(o)
    c = bpy.data.cameras.new("cam")
    c.lens = lens
    if ortho:
        c.type, c.ortho_scale = "ORTHO", ortho
    co = bpy.data.objects.new("cam", c)
    co.location = cam
    co.rotation_euler = (Vector(look) - Vector(cam)).to_track_quat("-Z", "Y").to_euler()
    c.clip_end = 2000
    sc.collection.objects.link(co)
    sc.camera = co
    return sc


def render(path):
    bpy.context.scene.render.filepath = path
    bpy.context.scene.render.image_settings.file_format = "PNG"
    bpy.ops.render.render(write_still=True)
    print("RENDER", path)


def sheet(filename, items, cols=6, cell=300, view=(1.0, -0.62, 0.55)):
    """Contact sheet. items: list of (label, [(mesh name, (x, y, z) offset), ...]) or plain mesh names.
    Every item is scaled to fill its cell. Seen from the front right, slightly above (+X faces the viewer)."""
    items = [(i, [(i, (0, 0, 0))]) if isinstance(i, str) else i for i in items]
    rows = (len(items) + cols - 1) // cols
    pitch, w, h = 2.5, cols * cell, rows * int(cell * 1.12)
    fwd = -Vector(view).normalized()
    right = fwd.cross(Vector((0, 0, 1))).normalized()
    up = right.cross(fwd).normalized()
    ortho = cols * pitch if w >= h else rows * pitch * 1.12
    mid = Vector((0, 0, 0))
    scene(w, h, ortho=ortho, cam=mid - fwd * 200, look=mid)
    for i, (label, parts) in enumerate(items):
        cx = (i % cols - (cols - 1) / 2) * pitch
        cy = ((rows - 1) / 2 - i // cols) * pitch * 1.12
        at = right * cx + up * cy
        tris = []
        for name, off in parts:
            for t in load(name):
                tris.append([((co[0] + off[0], co[1] + off[1], co[2] + off[2]), n, c, uv) for co, n, c, uv in t])
        xs = [Vector(v[0]) for t in tris for v in t]
        lo = Vector((min(p.x for p in xs), min(p.y for p in xs), min(p.z for p in xs)))
        hi = Vector((max(p.x for p in xs), max(p.y for p in xs), max(p.z for p in xs)))
        c = (lo + hi) / 2
        far = max((p - c).length for p in xs) or 1.0
        ob = to_object(label, tris, flat_surf=label.startswith(("fx_", "chunk_fx")))
        s = 1.02 / far
        ob.matrix_world = Matrix.Translation(at) @ Matrix.Scale(s, 4) @ Matrix.Translation(-c)
        t = bpy.data.curves.new("t", "FONT")
        t.body, t.size, t.align_x = label, 0.2, "CENTER"
        to = bpy.data.objects.new("t", t)
        to.location = at - up * 1.27 - fwd * 20
        to.rotation_euler = bpy.context.scene.camera.rotation_euler
        tm = bpy.data.materials.new("tm")
        tm.use_nodes = True
        tm.node_tree.nodes.clear()
        e = tm.node_tree.nodes.new("ShaderNodeEmission")
        e.inputs[0].default_value = (0.95, 0.88, 0.72, 1)
        o2 = tm.node_tree.nodes.new("ShaderNodeOutputMaterial")
        tm.node_tree.links.new(e.outputs[0], o2.inputs[0])
        t.materials.append(tm)
        bpy.context.scene.collection.objects.link(to)
    render(os.path.join(PREVIEWS, filename))


def thumb(filename, parts, size=256, view=(1.0, -0.62, 0.5), team="coral", margin=1.06):
    """Transparent icon of one or more finished meshes. parts: [(mesh name, (x, y, z) offset), ...]"""
    tris = []
    for name, off in parts:
        for t in load(name):
            tris.append([((co[0] + off[0], co[1] + off[1], co[2] + off[2]), n, c, uv) for co, n, c, uv in t])
    fwd = -Vector(view).normalized()
    right = fwd.cross(Vector((0, 0, 1))).normalized()
    up = right.cross(fwd).normalized()
    pts = [Vector(v[0]) for t in tris for v in t]
    us, vs = [p.dot(right) for p in pts], [p.dot(up) for p in pts]
    c = right * (min(us) + max(us)) / 2 + up * (min(vs) + max(vs)) / 2 + fwd * (sum(p.dot(fwd) for p in pts) / len(pts))
    span = max(max(us) - min(us), max(vs) - min(vs)) * margin
    scene(size, size, transparent=True, bg="#5A6A96", ortho=span, cam=c - fwd * (span * 20 + 50), look=c)
    to_object("t", tris, team)
    render(os.path.join(THUMBS, filename + ".png"))


def args():
    """Command line words after "--"."""
    return sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
