#!/usr/bin/env python3
"""Painted sky panoramas for Hook, Line & Saturn.

Everything is evaluated on the 3D direction of a pixel, so the left and right edges of the
panorama match and the poles do not pinch. Needs nothing but numpy.

    python make_skies.py                      all six skies, 4096 x 2048, next to this script
    python make_skies.py title reef           just these
    python make_skies.py rust --width 1024 --out C:/temp       a quick look
    python make_skies.py --views              camera views of the finished PNGs, into ../previews
    python make_skies.py --stats              luminance of the finished PNGs

Orientation: the middle of the picture is +X, u grows towards +Y (Unreal's right), the top is +Z.

How a sky is painted: a handful of cloud banks, front to back. Each bank is a field that is
positive inside the cloud. Its colour is one number, the tone, which is highest at the edge that
faces the light and falls off behind it. The tone is gathered into flat steps and looked up on a
short ramp of hand-picked colours. Brush hairs run along the contour lines of the bank.
"""
import argparse
import os
import struct
import time
import zlib
from multiprocessing import Pool

import numpy as np

F = np.float32
HERE = os.path.dirname(os.path.abspath(__file__))
PREVIEWS = os.path.normpath(os.path.join(HERE, "..", "previews"))


# ------------------------------------------------------------------------------------------------
# small helpers
# ------------------------------------------------------------------------------------------------
def rgb(h):
    return np.array([int(h[i:i + 2], 16) for i in (1, 3, 5)], F) / F(255)


def ramp_of(*hexes):
    return np.stack([rgb(h) for h in hexes])


def axis(lon, lat):
    """Unit vector for a longitude and latitude in degrees (0, 0 is the middle of the picture)."""
    lo, la = np.radians(lon), np.radians(lat)
    return np.array([np.cos(la) * np.cos(lo), np.cos(la) * np.sin(lo), np.sin(la)], F)


def unit(v):
    v = np.asarray(v, F)
    return v / np.sqrt((v * v).sum())


def dot(p, a):
    return p[0] * F(a[0]) + p[1] * F(a[1]) + p[2] * F(a[2])


def step(a, b, x):
    """Smooth step from 0 at a to 1 at b (a may be larger than b)."""
    t = np.clip((x - F(a)) * F(1.0 / (b - a)), 0, 1)
    return t * t * (F(3) - F(2) * t)


def mix(a, b, t):
    return a + (b - a) * t[..., None]


def luma(c):
    return c[..., 0] * F(0.2126) + c[..., 1] * F(0.7152) + c[..., 2] * F(0.0722)


# ------------------------------------------------------------------------------------------------
# noise
# ------------------------------------------------------------------------------------------------
_K = [np.uint32(k) for k in (0x8DA6B343, 0xD8163841, 0xCB1AB31F, 0x9E3779B9, 0x5BD1E995)]


def _hash(ix, iy, iz):
    h = ix ^ iy ^ iz
    h = h ^ (h >> np.uint32(13))
    h = h * _K[4]
    return h ^ (h >> np.uint32(15))


def _cell(v):
    fl = np.floor(v)
    return fl.astype(np.int32).view(np.uint32), v - fl


def noise(p, freq=1.0, seed=0):
    """3D gradient noise, roughly -1..1."""
    ix, fx = _cell(p[0] * F(freq) + F(seed * 7.13 + 3.7))
    iy, fy = _cell(p[1] * F(freq) - F(seed * 3.71 + 9.2))
    iz, fz = _cell(p[2] * F(freq) + F(seed * 5.37 + 1.3))
    one = np.uint32(1)
    hx = (ix * _K[0], (ix + one) * _K[0])
    hy = (iy * _K[1], (iy + one) * _K[1])
    hz = (iz * _K[2], (iz + one) * _K[2])
    u = fx * fx * fx * (fx * (fx * F(6) - F(15)) + F(10))
    v = fy * fy * fy * (fy * (fy * F(6) - F(15)) + F(10))
    w = fz * fz * fz * (fz * (fz * F(6) - F(15)) + F(10))
    dx = (fx, fx - F(1))
    dy = (fy, fy - F(1))
    dz = (fz, fz - F(1))
    m = np.uint32(1023)
    k = F(2.0 / 1023.0)

    def corner(i, j, l):
        h = _hash(hx[i], hy[j], hz[l])
        g = ((h & m).astype(F) * k - F(1)) * dx[i]
        g += (((h >> np.uint32(10)) & m).astype(F) * k - F(1)) * dy[j]
        g += (((h >> np.uint32(20)) & m).astype(F) * k - F(1)) * dz[l]
        return g

    def face(l):
        a = corner(0, 0, l)
        a += (corner(1, 0, l) - a) * u
        b = corner(0, 1, l)
        b += (corner(1, 1, l) - b) * u
        a += (b - a) * v
        return a

    n0 = face(0)
    n0 += (face(1) - n0) * w
    return n0 * F(1.55)


# a rotation between octaves hides the lattice
_R = np.array([[0.00, 0.80, 0.60], [-0.80, 0.36, -0.48], [-0.60, -0.48, 0.64]], F) * F(2.03)


def fbm(p, freq, octaves, seed=0, gain=0.5):
    """Fractal noise, roughly -1..1."""
    total, amp, norm = None, 1.0, 0.0
    q = tuple(c * F(freq) for c in p)
    for o in range(octaves):
        n = noise(q, 1.0, seed + o * 17) * F(amp)
        total = n if total is None else total + n
        norm += amp * amp
        amp *= gain
        if o + 1 < octaves:
            q = tuple(q[0] * _R[i, 0] + q[1] * _R[i, 1] + q[2] * _R[i, 2] for i in range(3))
    return total * F(1.0 / np.sqrt(norm))


def cells(p, freq, seed=0):
    """Distances to the nearest and second nearest of a set of scattered points."""
    ix, fx = _cell(p[0] * F(freq) + F(seed * 4.31 + 5.1))
    iy, fy = _cell(p[1] * F(freq) + F(seed * 6.17 + 2.6))
    iz, fz = _cell(p[2] * F(freq) - F(seed * 2.93 + 8.4))
    m = np.uint32(1023)
    k = F(1.0 / 1023.0)
    best = np.full(fx.shape, 9, F)
    second = np.full(fx.shape, 9, F)
    for i in (-1, 0, 1):
        hx = (ix + np.uint32(i & 0xFFFFFFFF)) * _K[0]
        for j in (-1, 0, 1):
            hxy = hx ^ ((iy + np.uint32(j & 0xFFFFFFFF)) * _K[1])
            for l in (-1, 0, 1):
                h = hxy ^ ((iz + np.uint32(l & 0xFFFFFFFF)) * _K[2])
                h = h ^ (h >> np.uint32(13))
                h = h * _K[4]
                h ^= h >> np.uint32(15)
                a = (h & m).astype(F) * k + F(i) - fx
                b = ((h >> np.uint32(10)) & m).astype(F) * k + F(j) - fy
                c = ((h >> np.uint32(20)) & m).astype(F) * k + F(l) - fz
                d = a * a + b * b + c * c
                np.minimum(second, np.maximum(best, d), out=second)
                np.minimum(best, d, out=best)
    return np.sqrt(best), np.sqrt(second)


def puffs(p, freq, seed=0):
    """Round billows: about 0.5 in the middle of a puff, falling to -0.5 in the creases."""
    return F(0.55) - cells(p, freq, seed)[0]


def billows(p, freq, seed=0):
    """Two sizes of puffs, big ones carrying small ones."""
    return puffs(p, freq, seed) * F(0.66) + puffs(p, freq * 2.3, seed + 4) * F(0.34)


def warp(p, freq, amount, seed=0, octaves=2):
    """Push the domain around with three independent noises."""
    a = F(amount)
    return (p[0] + a * fbm(p, freq, octaves, seed + 101),
            p[1] + a * fbm(p, freq, octaves, seed + 202),
            p[2] + a * fbm(p, freq, octaves, seed + 303))


def flatten(p, n, k):
    """Squash space along the axis n, so that shapes stretch out along the great circle around n."""
    s = dot(p, n) * F(k - 1.0)
    return tuple(p[i] + F(n[i]) * s for i in range(3))


def shift(p, d, e):
    return tuple(p[i] + d[i] * F(e) for i in range(3))


def around(p, n):
    """Unit direction along the circle around the axis n."""
    d = [F(n[1]) * p[2] - F(n[2]) * p[1], F(n[2]) * p[0] - F(n[0]) * p[2], F(n[0]) * p[1] - F(n[1]) * p[0]]
    k = F(1) / np.maximum(np.sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]), F(1e-3))
    return tuple(c * k for c in d)


# ------------------------------------------------------------------------------------------------
# paint
# ------------------------------------------------------------------------------------------------
def hairs(p, g, field, seed, freq=105, length=0.042, taps=15, eps=0.04, flat=0.62):
    """Brush hairs along the contour lines of a smooth field, roughly -1..1. They fade out where the
    field is flat, because there they would curl up into fingerprints."""
    c = dot(p, g)
    t = [F(g[i]) - p[i] * c for i in range(3)]
    inv = F(1) / np.maximum(np.sqrt(t[0] * t[0] + t[1] * t[1] + t[2] * t[2]), F(1e-3))
    t = tuple(k * inv for k in t)
    b = (p[1] * t[2] - p[2] * t[1], p[2] * t[0] - p[0] * t[2], p[0] * t[1] - p[1] * t[0])
    f0 = field(p)
    ft = (field(shift(p, t, eps)) - f0) * F(1 / eps)
    fb = (field(shift(p, b, eps)) - f0) * F(1 / eps)
    m = np.sqrt(ft * ft + fb * fb + F(1e-6))
    ct, cb = -fb / m, ft / m
    d = tuple(t[i] * ct + b[i] * cb for i in range(3))
    return streaks(p, d, seed, freq, length, taps) * step(0.06, flat, m)


def streaks(p, d, seed, freq=105, length=0.042, taps=15):
    """Noise smeared along the direction d."""
    total, wsum = np.zeros(p[0].shape, F), 0.0
    for s in np.linspace(-1, 1, taps):
        w = 1.0 - 0.7 * abs(s)
        total += noise(shift(p, d, s * length), freq, seed) * F(w)
        wsum += w
    return total * F(3.2 / wsum)


def tones(t, soft=0.16, keep=0.2):
    """Gather a smooth value into flat tones 0, 1, 2 ... with borders of a given softness.
    `keep` leaves a little of the original gradient inside each flat."""
    b = np.floor(t)
    e = np.clip((t - b - F(0.5)) * F(0.5 / soft) + F(0.5), 0, 1)
    e = e * e * (F(3) - F(2) * e)
    return (b + e) * F(1 - keep) + t * F(keep)


def shade(t, ramp):
    """Colour of a tone value on a ramp (tone 0 is the first colour)."""
    n = len(ramp)
    t = np.clip(t, 0, F(n - 1.001))
    i = t.astype(np.int32)
    f = (t - i)[..., None]
    return ramp[i] * (F(1) - f) + ramp[i + 1] * f


def lit(e, sharp=14.0, soft=4.5, share=0.5):
    """Light on the edge of a bank: a crisp rim plus a softer fall-off behind it."""
    e = np.maximum(e, 0)
    return F(share) * np.exp(e * F(-sharp)) + F(1 - share) * np.exp(e * F(-soft))


def rim(p, e, hair, seed, lost=0.07, tidy=0.016, soft=0.008):
    """Cover of a bank: crisp in most places, broken up by a dry brush in others."""
    dry = F(tidy) + F(lost) * step(0.10, 0.70, noise(p, 2.2, seed + 60))
    return step(-soft, soft, e + hair * dry)


class Canvas:
    """Paints from front to back: a layer is only worked out where the layers in front leave a gap."""

    def __init__(self, p):
        self.shape = p[0].shape
        self.p = tuple(c.reshape(-1) for c in p)
        self.colour = np.zeros((self.p[0].size, 3), F)
        self.gap = np.ones(self.p[0].size, F)

    def _put(self, i, colour, alpha):
        k = self.gap[i]
        self.colour[i] += colour * (k * alpha)[:, None]
        self.gap[i] = k * (F(1) - alpha)

    def bank(self, edge, paint, *args, margin=0.16):
        """edge(q, *args) is positive inside the bank; paint(q, e, *args) returns colour and cover."""
        i = np.flatnonzero(self.gap > 0.004)
        if not i.size:
            return
        q = tuple(c[i] for c in self.p)
        e = edge(q, *args)
        k = np.flatnonzero(e > -margin)
        if k.size:
            self._put(i[k], *paint(tuple(c[k] for c in q), e[k], *args))

    def ground(self, paint):
        """The last layer: paint(q) returns a colour."""
        i = np.flatnonzero(self.gap > 0.004)
        if i.size:
            self._put(i, paint(tuple(c[i] for c in self.p)), np.ones(i.size, F))

    def image(self):
        return self.colour.reshape(self.shape + (3,))


def shore(q, n, side, at, seed, fine=True, flat=1.8, rough=0.20, freq=2.2, peaks=0.0, puff=0.16, pfreq=4.2):
    """A bank on one side of the great circle around n, starting `at` away from it."""
    y = warp(flatten(q, n, flat), 1.1, 0.28, seed)
    e = F(side) * dot(q, n) - F(at) + F(rough) * fbm(y, freq, 5 if fine else 2, seed + 5)
    if peaks:
        e += F(peaks) * (F(1) - F(2) * np.abs(noise(y, 1.7, seed + 3)))
    if fine and puff:
        e += F(puff) * billows(y, pfreq, seed + 9)
    return e


# ------------------------------------------------------------------------------------------------
# the six skies: each returns the painted colour for the directions p
# ------------------------------------------------------------------------------------------------
def sky_title(p):
    """An opening in coral and mustard clouds with a cream glow behind it, in a navy night."""
    g, g2 = axis(18, -6), axis(-150, 24)
    n = unit(np.cross(g, axis(100, 38)))
    navy = ramp_of("#070B1D", "#0B112B", "#10183C", "#17204C", "#212A5C", "#30366C")
    warm = ramp_of("#10102A", "#201838", "#3F2142", "#702E44", "#A83F3E", "#C16038", "#BE863E", "#C2A068")

    def away(q):
        """Distance from the glow, stretched along a band; a second, weaker glow on the far side."""
        s = dot(q, n)
        r = np.sqrt(np.maximum((F(1) - dot(q, g)) * F(0.95) + s * s * F(2.2), 0))
        r2 = np.sqrt(np.maximum((F(1) - dot(q, g2)) * F(1.3) + s * s * F(3.2), 0)) + F(0.50)
        return -np.log(np.exp(r * F(-6)) + np.exp(r2 * F(-6))) * F(1 / 6)

    def edge(q, at, base, light, seed, fine=True):
        y = warp(q, 1.2, 0.30, seed)
        e = away(q) - F(at) + F(0.30) * fbm(y, 1.6, 5 if fine else 2, seed + 5)
        return e + F(0.30) * billows(y, 3.4, seed + 9) if fine else e

    def cloud(q, e, at, base, light, seed):
        hair = hairs(q, g, lambda x: edge(x, at, base, light, seed, False), seed + 7)
        tone = F(base) + F(light) * lit(e, 11, 3.4, 0.30) + hair * F(0.30) + fbm(q, 2.6, 3, seed + 40) * F(0.8)
        return shade(tones(tone), warm if base > 0.5 else navy), rim(q, e, hair, seed)

    def glow(q):
        hair = hairs(q, g, away, 25)
        tone = F(7.5) - away(q) * F(7.2) + fbm(q, 2.4, 3, 23) * F(0.45) + hair * F(0.22)
        return shade(tones(tone), warm)

    c = Canvas(p)
    for args in ((1.42, 0.3, 2.6, 93), (1.16, 0.8, 2.3, 71), (0.90, 1.1, 3.4, 57), (0.66, 1.6, 4.0, 31), (0.42, 2.3, 4.3, 3)):
        c.bank(edge, cloud, *args)
    c.ground(glow)
    return c.image()


def sky_orbit(p):
    """The limb of a sleeping world: a warm glow along a tilted horizon, night clouds under it."""
    n = axis(-150, 64)
    sun = unit(np.cross(n, axis(-60, 0)))
    m = axis(-20, 26)
    cool = ramp_of("#050B18", "#071426", "#091F34", "#0C2D43", "#103F52", "#195863", "#287670", "#4A9684")
    dusk = ramp_of("#0A1A2E", "#1C2840", "#43324C", "#7C3E4B", "#B14F40", "#BE7039", "#BA8E43", "#BEA46D")

    def warmth(q):
        return step(-0.75, 0.95, dot(q, sun))

    def deck(q, at, base, light, seed, fine=True):
        return shore(q, n, -1, at, seed, fine, flat=2.3, rough=0.17, freq=1.7, puff=0.17, pfreq=3.9)

    def night_cloud(q, e, at, base, light, seed):
        hair = hairs(q, n, lambda x: deck(x, at, base, light, seed, False), seed + 7)
        w = warmth(q)
        l = lit(e, 15, 8, 0.4)
        tone = F(base) + fbm(flatten(q, n, 2.3), 2.2, 3, seed + 40) * F(0.8) + hair * F(0.28)
        hot = step(0.14, 0.52, w * l * F(1.2))
        cold = shade(tones(tone + l * F(light * 0.8) * (F(1) - F(0.6) * hot)), cool)
        return mix(cold, shade(tones(tone * F(0.5) + l * F(light + 1.6) * w), dusk), hot), rim(q, e, hair, seed, 0.03, 0.006)

    def wisp(q, height, seed):
        """Long thin clouds across the glow."""
        z = flatten(q, n, 6.5)
        h = dot(q, n) - F(height)
        e = F(0.05) + fbm(z, 1.6, 3, seed + 9) * F(0.13) - np.abs(noise(z, 1.3, seed)) - h * h * F(14)
        return e - (F(1) - warmth(q)) * F(0.22)

    def wisp_paint(q, e, height, seed):
        hair = noise(flatten(q, n, 11.0), 30, seed + 3)
        tone = F(3.6) - (dot(q, n) - F(height)) * F(7) - e * F(12) + hair * F(0.35)
        return shade(tones(tone), dusk), step(-0.010, 0.016, e + hair * F(0.02))

    def near(q):
        return np.exp(np.maximum(dot(q, n), 0) * F(-5.0)) * (F(0.30) + F(0.95) * warmth(q))

    def veil(q, side, at, base, light, seed, fine=True):
        return shore(q, m, side, at, seed, fine, flat=1.5, rough=0.26, freq=1.7, puff=0.22, pfreq=3.4) - near(q) * F(1.1)

    def veil_paint(q, e, side, at, base, light, seed):
        hair = hairs(q, m, lambda x: veil(x, side, at, base, light, seed, False), seed + 7)
        l = lit(e, 12, 4.0)
        k = near(q)
        tone = F(base) + F(light) * l + hair * F(0.3) + fbm(q, 2.4, 3, seed + 40) * F(0.7)
        cold = shade(tones(tone), cool)
        hot = step(0.16, 0.40, k * (F(0.35) + l))
        return mix(cold, shade(tones(F(0.8) + k * F(5.0) + l * F(1.2) + hair * F(0.3)), dusk), hot), rim(q, e, hair, seed, 0.07)

    def heaven(q):
        h, w = dot(q, n), warmth(q)
        r = dot(q, m)
        hair = noise(flatten(q, n, 8.0), 30, 29)
        drift = fbm(flatten(q, n, 3.2), 1.8, 4, 23)
        tone = F(7.5) - h * F(13.0) - (F(1) - w) * F(5.0) + drift * F(0.8) + hair * F(0.18)
        cold = F(2.4) + F(1.7) * np.exp(-r * r * F(9)) + np.exp(-h * F(5)) * F(1.1) + fbm(warp(q, 1.6, 0.3, 31), 2.4, 5, 33) * F(1.5)
        return mix(shade(tones(cold + streaks(q, around(q, m), 35) * F(0.34)), cool), shade(tones(tone), dusk), step(0.9, 2.2, tone))

    c = Canvas(p)
    for args in ((0.62, 0.6, 1.6, 93), (0.36, 1.0, 2.2, 71), (0.19, 1.3, 3.0, 57), (0.08, 1.6, 3.6, 31), (0.005, 2.2, 4.0, 3)):
        c.bank(deck, night_cloud, *args)
    c.bank(wisp, wisp_paint, 0.10, 211)
    c.bank(wisp, wisp_paint, 0.25, 227)
    for args in ((-1, 0.62, 0.8, 1.6, 131), (1, 0.60, 0.8, 1.8, 137), (-1, 0.36, 1.3, 2.2, 151), (1, 0.34, 1.4, 2.2, 157),
                 (-1, 0.14, 2.0, 2.6, 163), (1, 0.13, 2.1, 2.6, 167)):
        c.bank(veil, veil_paint, *args)
    c.ground(heaven)
    return c.image()


def sky_rust(p):
    """A canyon of dust: ridges below, curtains above, a dusty gold light between them."""
    n = axis(38, 57)
    g, g2 = unit(np.cross(n, axis(-60, 0))), unit(np.cross(n, axis(75, 10)))
    dust = ramp_of("#0E0A10", "#1C1013", "#321915", "#532516", "#7E3517", "#A64C1C", "#B87231", "#C09657")

    def light(q):
        return np.exp((dot(q, g) - F(1)) * F(1.9)) + F(0.8) * np.exp((dot(q, g2) - F(1)) * F(2.6))

    def edge(q, side, at, base, glow, seed, fine=True):
        return shore(q, n, side, at, seed, fine, flat=1.9, rough=0.20, freq=2.4, peaks=0.13, puff=0.13, pfreq=4.6)

    def ridge(q, e, side, at, base, glow, seed):
        hair = hairs(q, n, lambda x: edge(x, side, at, base, glow, seed, False), seed + 7)
        l = light(q)
        z = flatten(q, n, 1.9)
        strata = noise(z, 5.2, seed + 21) * F(0.4) + fbm(z, 2.4, 3, seed + 40) * F(0.7)
        tone = F(base) + F(glow) * lit(e, 15, 4.5) * (F(0.40) + l * F(0.85)) + strata + hair * F(0.34)
        return shade(tones(tone), dust), rim(q, e, hair, seed, 0.05, 0.014)

    def haze(q):
        drift = fbm(warp(flatten(q, n, 3.0), 1.3, 0.3, 21), 1.7, 4, 23)
        hair = noise(flatten(q, n, 8.0), 28, 29)
        h = dot(q, n)
        tone = F(2.8) + light(q) * F(4.9) - h * h * F(9) + drift * F(1.1) + hair * F(0.2)
        return shade(tones(tone), dust)

    c = Canvas(p)
    for args in ((-1, 0.68, 0.4, 2.0, 93), (1, 0.70, 0.3, 1.9, 97), (-1, 0.46, 0.7, 3.4, 71), (1, 0.47, 0.6, 3.0, 84),
                 (-1, 0.26, 1.0, 4.8, 57), (1, 0.28, 0.9, 4.3, 51), (-1, 0.10, 1.6, 5.4, 31), (1, 0.13, 1.6, 5.0, 37)):
        c.bank(edge, ridge, *args)
    c.ground(haze)
    return c.image()


def sky_reef(p):
    """Coral heads of cloud in violet and sea green, lit by aquamarine water light."""
    n = axis(150, 52)
    g, g2 = unit(np.cross(n, axis(-75, 0))), unit(np.cross(n, axis(110, 0)))
    sea = ramp_of("#050E1C", "#071C2C", "#0A2E3C", "#0F4650", "#1A6463", "#2C8478", "#50998A", "#7CB09E")
    violet = ramp_of("#0A0A20", "#141131", "#221A48", "#362663", "#4E387E", "#6B5196", "#8C72AC", "#A894BE")

    def light(q):
        return np.exp((dot(q, g) - F(1)) * F(2.2)) + F(0.75) * np.exp((dot(q, g2) - F(1)) * F(3.0))

    def edge(q, side, at, base, glow, seed, size, fine=True):
        y = warp(q, 1.0, 0.34, seed)
        e = F(side) * dot(q, n) - F(at) + puffs(y, size, seed + 9) * F(0.42)
        if fine:
            e += fbm(y, 1.3, 3, seed + 5) * F(0.26) + puffs(y, size * 2.4, seed + 13) * F(0.17) + puffs(y, size * 5.5, seed + 17) * F(0.06)
        return e

    def coral(q, e, side, at, base, glow, seed, size):
        hair = hairs(q, g, lambda x: edge(x, side, at, base, glow, seed, size, False), seed + 7)
        y = warp(q, 1.0, 0.34, seed)
        l = light(q)
        tone = F(base) + F(glow) * lit(e, 12, 4.5) * (F(0.45) + l * F(0.8))
        tone += puffs(y, size * 2.4, seed + 13) * F(1.7) + puffs(y, size * 5.5, seed + 17) * F(0.7) + hair * F(0.26)
        tone = tones(tone)
        hue = step(-0.45, 0.45, F(side) * F(-0.5) + noise(q, 1.1, seed + 70) * F(1.1) + (l - F(0.5)) * F(0.7))
        return mix(shade(tone, violet), shade(tone, sea), hue), rim(q, e, hair, seed, 0.03, 0.008)

    def water(q):
        h, l = dot(q, n), light(q)
        drift = fbm(warp(q, 1.2, 0.4, 25), 1.7, 4, 23)
        hair = streaks(q, np.cross(n, axis(0, 0)), 26, length=0.03, taps=11)
        y = warp(q, 3.0, 0.10, 21)
        a1, a2 = cells(y, 5.6, 27)
        b1, b2 = cells(y, 12.5, 28)
        net = np.exp((a1 - a2) * F(17)) * F(1.2) + np.exp((b1 - b2) * F(13)) * F(0.35)
        tone = F(1.8) + l * F(3.6) - h * h * F(5) + drift * F(1.3) + hair * F(0.16)
        tone += net * step(0.40, 1.0, l + drift * F(0.35)) * F(1.05)
        return shade(tones(tone, 0.18), sea)

    c = Canvas(p)
    for args in ((-1, 0.62, 0.6, 1.8, 93, 1.9), (1, 0.64, 0.5, 2.2, 97, 2.1), (-1, 0.38, 1.0, 3.2, 71, 2.3),
                 (1, 0.38, 1.0, 3.4, 77, 2.4), (-1, 0.16, 1.6, 4.0, 57, 2.9), (1, 0.18, 1.6, 4.0, 51, 2.8)):
        c.bank(edge, coral, *args)
    c.ground(water)
    return c.image()


def sky_rapids(p):
    """A river of light: coral, magenta and sun-yellow currents racing through deep plum."""
    n = axis(-60, 48)
    g, g2 = unit(np.cross(n, axis(-55, 0))), unit(np.cross(n, axis(140, 0)))
    hot = ramp_of("#12071A", "#230C2D", "#431240", "#741A54", "#AB2A5C", "#CA4A4E", "#C8773A", "#C6A24C")

    def light(q):
        return np.exp((dot(q, g) - F(1)) * F(1.5)) + F(0.7) * np.exp((dot(q, g2) - F(1)) * F(2.4))

    def course(q):
        """Distance from the middle of the river, which wanders."""
        return dot(q, n) - F(0.24) * noise(q, 1.25, 7) - F(0.07) * noise(q, 3.4, 8)

    def edge(q, side, at, base, glow, seed, fine=True):
        z = flatten(q, n, 3.0)
        e = F(side) * course(q) - F(at)
        return e + F(0.20) * fbm(warp(z, 1.2, 0.25, seed) if fine else z, 1.3, 5 if fine else 2, seed + 5)

    def bank(q, e, side, at, base, glow, seed):
        hair = hairs(q, n, lambda x: edge(x, side, at, base, glow, seed, False), seed + 7, length=0.06, taps=21)
        y = flatten(q, n, 3.0)
        tone = F(base) + F(glow) * lit(e, 14, 6) * (F(0.4) + light(q) * F(0.75))
        tone += fbm(y, 2.0, 3, seed + 40) * F(0.8) + hair * F(0.42)
        return shade(tones(tone), hot), rim(q, e, hair, seed, 0.06, 0.014)

    def river(q):
        m = course(q)
        hair = hairs(q, n, course, 25, length=0.07, taps=25)
        # straighten the river, then draw it out along its course
        s = m * F(4.2) - dot(q, n)
        z = tuple(q[i] + F(n[i]) * s for i in range(3))
        flow = fbm(warp(z, 1.4, 0.16, 21), 1.9, 5, 23)
        foam = np.exp(-np.abs(noise(z, 3.1, 27)) * F(15)) * step(-0.2, 0.5, flow)
        tone = F(2.6) + light(q) * F(2.9) + flow * F(2.2) + foam * F(1.5) - m * m * F(12) + hair * F(0.4)
        return shade(tones(tone), hot)

    c = Canvas(p)
    for args in ((-1, 0.70, 0.5, 1.7, 93), (1, 0.72, 0.5, 1.9, 97), (-1, 0.48, 0.9, 2.8, 71), (1, 0.50, 0.9, 3.0, 77),
                 (-1, 0.30, 1.4, 3.9, 57), (1, 0.31, 1.4, 3.7, 51)):
        c.bank(edge, bank, *args)
    c.ground(river)
    return c.image()


def sky_rings(p):
    """Enormous cream and honey rings that arch overhead, with a planet's shadow across one side."""
    hub = axis(24, 14)                                       # the rings circle around this direction
    e1 = unit(np.cross(np.cross(hub, axis(24, 90)), hub))    # towards their broad side: up
    e2 = np.cross(hub, e1)
    m = axis(-52, 38)                                        # the milky river
    g = unit(np.cross(m, axis(35, 0)))
    blue = ramp_of("#050819", "#080D25", "#0C1434", "#131D46", "#1C2958", "#2A396C", "#40507F", "#64708F")
    honey = ramp_of("#0A0F2C", "#1C1C38", "#3A2F3E", "#66493A", "#886334", "#A07D42", "#AA8F63", "#B2A380")
    # radius, tone, cover: the plan of the rings from the inside out
    plan = np.array([[1.12, 1.0, 0.0], [1.18, 1.6, 0.45], [1.40, 2.0, 0.7], [1.46, 3.2, 0.9], [1.66, 3.7, 1], [1.74, 5.4, 1],
                     [1.98, 6.3, 1], [2.05, 4.6, 1], [2.12, 5.9, 1], [2.42, 6.7, 1], [2.55, 4.8, 1], [2.64, 5.8, 1],
                     [2.78, 4.2, 1], [2.82, 0.6, 0.12], [2.98, 0.8, 0.12], [3.02, 4.0, 0.95], [3.30, 4.8, 1], [3.36, 3.3, 0.95],
                     [3.62, 4.4, 1], [3.66, 1.0, 0.25], [3.74, 1.0, 0.25], [3.78, 3.8, 0.9], [4.10, 2.9, 0.75],
                     [4.18, 0.5, 0.0], [4.50, 0.5, 0.0], [4.55, 3.2, 0.7], [4.66, 2.8, 0.6], [4.72, 0.5, 0.0]], F)

    def ring_edge(q):
        return dot(q, hub) - F(0.15)

    def ring(q, d):
        """The flat disc of the rings one unit in front of us, seen in true perspective."""
        far = F(1) / dot(q, hub)
        x = dot(q, e1) * far + F(0.66)
        y = dot(q, e2) * far
        r = np.sqrt(x * x + y * y)
        inv = F(1) / np.maximum(r, F(0.1))
        r = r + noise(q, 2.2, 5) * F(0.026) + noise(q, 7.0, 6) * F(0.008)
        along = tuple(F(e1[i]) * (-y * inv) + F(e2[i]) * (x * inv) for i in range(3))
        hair = streaks(q, along, 31, freq=80, length=0.055, taps=19)
        zero = np.zeros_like(r)
        fine = noise((r, zero, zero), 7.0, 41) * F(0.9) + noise((r, zero, zero), 19.0, 42) * F(0.7)
        tone = np.interp(r, plan[:, 0], plan[:, 1]).astype(F) + fine + hair * F(0.42) + fbm(q, 2.0, 3, 47) * F(0.5)
        cover = np.interp(r, plan[:, 0], plan[:, 2]).astype(F)
        # the shadow of the planet falls to one side
        w = np.abs(x - F(0.15)) - F(1.0) + noise(q, 5.0, 45) * F(0.035) + hair * F(0.03)
        dark = step(0.08, -0.05, w) * step(-0.1, 0.3, y)
        tone = tone * (F(1) - dark * F(0.84)) + dark * F(0.25)
        return shade(tones(tone, 0.18), honey), cover

    def light(q):
        return F(0.85) * np.exp((dot(q, g) - F(1)) * F(2.2)) + F(0.22)

    def edge(q, side, at, base, glow, seed, fine=True):
        return shore(q, m, side, at, seed, fine, flat=1.6, rough=0.26, freq=1.8, puff=0.24, pfreq=3.6) - F(0.62) * step(-0.05, 0.40, dot(q, hub))

    def cloud(q, e, side, at, base, glow, seed):
        hair = hairs(q, m, lambda x: edge(x, side, at, base, glow, seed, False), seed + 7)
        l, k = lit(e, 14, 4.0), light(q)
        tone = F(base) + F(glow) * l * (F(0.45) + k * F(0.6)) + hair * F(0.3) + fbm(q, 2.4, 3, seed + 40) * F(0.7)
        amber = step(0.24, 0.62, l * k)
        return mix(shade(tones(tone), blue), shade(tones(tone * F(0.75)), honey), amber), rim(q, e, hair, seed)

    def night(q):
        r = dot(q, m)
        k = light(q) * np.exp(-r * r * F(22)) * step(0.30, -0.05, dot(q, hub))
        drift = fbm(warp(q, 1.4, 0.3, 31), 2.0, 5, 33) + streaks(q, around(q, m), 35) * F(0.24)
        cold = shade(tones(F(1.9) + k * F(2.4) + drift * F(1.2)), blue)
        return mix(cold, shade(tones(F(0.7) + k * F(3.1) + drift * F(1.3)), honey), step(0.36, 0.72, k + drift * F(0.14)))

    c = Canvas(p)
    c.bank(ring_edge, ring, margin=0)
    for args in ((-1, 0.72, 0.6, 1.5, 131), (1, 0.70, 0.6, 1.6, 137), (-1, 0.46, 0.9, 2.4, 151), (1, 0.44, 1.0, 2.4, 157),
                 (-1, 0.24, 1.3, 3.2, 163), (1, 0.22, 1.4, 3.2, 167), (-1, 0.09, 1.8, 3.8, 173), (1, 0.08, 1.9, 3.8, 179)):
        c.bank(edge, cloud, *args)
    c.ground(night)
    return c.image()


# band: axis of the great circle along which the small stars crowd together. views: yaw and pitch.
SKIES = {
    "title": dict(paint=sky_title, seed=11, band=unit(np.cross(axis(18, -6), axis(100, 38))), views=((-20, 12), (150, 15), (18, 85))),
    "orbit": dict(paint=sky_orbit, seed=23, band=axis(-20, 26), views=((30, 24), (-120, 25), (-60, -82))),
    "rust": dict(paint=sky_rust, seed=37, band=axis(38, 57), stars=0.8, views=((38, -22), (-140, 25), (60, 84))),
    "reef": dict(paint=sky_reef, seed=41, band=axis(150, 52), views=((15, 28), (-100, 15), (120, -80))),
    "rapids": dict(paint=sky_rapids, seed=59, band=axis(-60, 48), stars=0.9, views=((25, 8), (-120, -10), (-80, 85))),
    "rings": dict(paint=sky_rings, seed=67, band=axis(-52, 38), stars=1.1, views=((24, 48), (-125, -5), (24, 86))),
}


# ------------------------------------------------------------------------------------------------
# stars
# ------------------------------------------------------------------------------------------------
STAR_TINTS = ramp_of("#FFF6E0", "#FFF6E0", "#FFF6E0", "#FFE9C2", "#FFD08A", "#FFB592", "#D6E8FF", "#BFE9EC")


def _window(s, reach, w, h):
    """Rows and columns of the pixels within an angle `reach` of the direction s."""
    lat, lon = np.arcsin(np.clip(s[2], -1, 1)), np.arctan2(s[1], s[0])
    r0 = max(0, int(np.floor((0.5 - (lat + reach) / np.pi) * h)))
    r1 = min(h, int(np.ceil((0.5 - (lat - reach) / np.pi) * h)) + 1)
    top = min(np.pi / 2, abs(lat) + reach)
    half = w if np.cos(top) * np.pi <= reach * 1.6 else int(np.ceil(reach / np.cos(top) / (2 * np.pi) * w)) + 1
    mid = int((lon / (2 * np.pi) + 0.5) * w)
    return np.arange(r0, r1), np.arange(w) if half * 2 >= w else np.arange(mid - half, mid + half + 1)


def _dirs(rows, cols, w, h):
    la = (0.5 - (rows + 0.5) / h) * np.pi
    lo = ((cols + 0.5) / w - 0.5) * 2 * np.pi
    return np.cos(la) * np.cos(lo), np.cos(la) * np.sin(lo), np.sin(la)


def stars(img, spec):
    """Round stars of a constant angular size and a few four-pointed ones, painted onto img."""
    h, w, _ = img.shape
    px = np.pi / h
    rng = np.random.default_rng(spec["seed"])
    band = np.asarray(spec["band"], np.float64)
    scale = spec.get("stars", 1.0)

    v = rng.normal(size=(60000, 3))
    v /= np.sqrt((v * v).sum(1, keepdims=True))
    crowd = 0.34 + 0.66 * np.exp(-((v @ band) / 0.24) ** 2)
    crowd *= np.clip(0.75 + 0.6 * fbm(tuple(v[:, i].astype(F) for i in range(3)), 3.0, 3, spec["seed"] + 5), 0.12, 1.4)
    v = v[rng.random(len(v)) < crowd * 0.62]
    lat, lon = np.arcsin(np.clip(v[:, 2], -1, 1)), np.arctan2(v[:, 1], v[:, 0])
    under = luma(img[np.clip(((0.5 - lat / np.pi) * h).astype(int), 0, h - 1), ((lon / (2 * np.pi) + 0.5) * w).astype(int) % w])
    clear = 1 - np.clip((under - 0.17) / 0.2, 0, 1)

    # small, medium, large: how many, radius in degrees, strength
    k = 0
    for count, size, power in ((int(6200 * scale), 0.062, 0.62), (int(820 * scale), 0.105, 0.86), (int(130 * scale), 0.175, 1.0)):
        for s, vis in zip(v[k:k + count], clear[k:k + count]):
            r = np.radians(size) * rng.uniform(0.86, 1.18)
            strength = power * vis * rng.uniform(0.6, 1.0)
            tint = STAR_TINTS[rng.integers(len(STAR_TINTS))]
            if strength < 0.04:
                continue
            rows, cols = _window(s, r + px, w, h)
            x, y, z = _dirs(rows[:, None], cols[None], w, h)
            d = np.sqrt((x - s[0]) ** 2 + (y - s[1]) ** 2 + (z - s[2]) ** 2)
            ix = np.ix_(rows, cols % w)
            img[ix] = mix(img[ix], tint, (np.clip((r - d) / px + 0.5, 0, 1) * strength).astype(F))
        k += count

    # four-pointed stars, well apart from each other and in dark places
    placed = []
    for s in v[k:][clear[k:] > 0.85]:
        if len(placed) >= spec.get("sparkles", 20):
            break
        if any(np.dot(s, o) > np.cos(np.radians(20)) for o in placed):
            continue
        up = np.cross(s, np.cross([0.13, 0.21, 0.97], s))
        up /= np.sqrt(np.dot(up, up))
        side = np.cross(s, up)
        long = np.radians((2.3, 1.7, 1.25, 1.25)[len(placed) % 4])
        placed.append(s)
        tint = STAR_TINTS[rng.integers(len(STAR_TINTS))]
        rows, cols = _window(s, long * 1.05, w, h)
        a = np.zeros((len(rows), len(cols)))
        halo = np.zeros_like(a)
        for dy in (np.arange(4) + 0.5) / 4 - 0.5:
            for dx in (np.arange(4) + 0.5) / 4 - 0.5:
                x, y, z = _dirs(rows[:, None] + dy, cols[None] + dx, w, h)
                front = x * s[0] + y * s[1] + z * s[2] > 0
                u = np.abs(x * up[0] + y * up[1] + z * up[2]) / long
                t = np.abs(x * side[0] + y * side[1] + z * side[2]) / long
                r = np.sqrt(u * u + t * t)
                a += front & ((u ** 0.44 + (t / 0.74) ** 0.44 < 1) | (r < 0.10))
                halo += front & (r < 0.30)
        ix = np.ix_(rows, cols % w)
        img[ix] = mix(img[ix], tint, (halo / 16 * 0.13).astype(F))
        img[ix] = mix(img[ix], tint, (a / 16).astype(F))
    return img


# ------------------------------------------------------------------------------------------------
# rendering
# ------------------------------------------------------------------------------------------------
def directions(width, r0, r1):
    height = width // 2
    lat = (F(0.5) - (np.arange(r0, r1, dtype=F) + F(0.5)) / F(height)) * F(np.pi)
    lon = ((np.arange(width, dtype=F) + F(0.5)) / F(width) - F(0.5)) * F(2 * np.pi)
    cl = np.cos(lat)[:, None]
    return (cl * np.cos(lon)[None], cl * np.sin(lon)[None], np.repeat(np.sin(lat)[:, None], width, 1))


def _rows(job):
    name, width, r0, r1 = job
    return r0, SKIES[name]["paint"](directions(width, r0, r1)).astype(F)


def paint(name, width, workers=4):
    height = width // 2
    rows = max(4, 131072 // width)
    jobs = [(name, width, r, min(height, r + rows)) for r in range(0, height, rows)]
    img = np.empty((height, width, 3), F)
    with Pool(workers) as pool:
        for r0, part in pool.imap_unordered(_rows, jobs):
            img[r0:r0 + len(part)] = part
    return img


def finish(img, spec):
    """Stars, then a trace of paper grain."""
    img = stars(np.clip(img, 0, 1), spec)
    g = np.random.default_rng(spec["seed"] + 1).normal(size=img.shape[:2]).astype(F)
    g = (g + np.roll(g, 1, 0) + np.roll(g, 1, 1) + np.roll(g, (1, 1), (0, 1))) * F(0.5)
    return img * (F(1) + F(0.013) * g[..., None])


def to_bytes(img, seed=0):
    """Float to 8 bit with a triangular dither of one step."""
    rng = np.random.default_rng(seed)
    d = rng.random(img.shape, F) - rng.random(img.shape, F)
    return np.clip(img * F(255) + d + F(0.5), 0, 255).astype(np.uint8)


def camera(img, yaw, pitch, fov=90.0, w=1280, h=720):
    """What a camera inside the sky sphere sees: a normal perspective view, bilinear like the game."""
    ya, pi_ = np.radians(yaw), np.radians(pitch)
    fw = np.array([np.cos(pi_) * np.cos(ya), np.cos(pi_) * np.sin(ya), np.sin(pi_)])
    rt = np.array([-np.sin(ya), np.cos(ya), 0.0])
    up = np.cross(fw, rt)
    k = np.tan(np.radians(fov) / 2)
    x = ((np.arange(w) + 0.5) / w * 2 - 1) * k
    y = (1 - (np.arange(h) + 0.5) / h * 2) * k * h / w
    d = fw + x[None, :, None] * rt + y[:, None, None] * up
    d /= np.sqrt((d * d).sum(-1, keepdims=True))
    ih, iw = img.shape[:2]
    u = (np.arctan2(d[..., 1], d[..., 0]) / (2 * np.pi) + 0.5) * iw - 0.5
    v = np.clip((0.5 - np.arcsin(np.clip(d[..., 2], -1, 1)) / np.pi) * ih - 0.5, 0, ih - 1.001)
    u0, v0 = np.floor(u).astype(int), np.floor(v).astype(int)
    fu, fv = (u - u0)[..., None], (v - v0)[..., None]

    def at(r, c):
        return img[r, c % iw].astype(np.float64)

    out = (at(v0, u0) * (1 - fu) + at(v0, u0 + 1) * fu) * (1 - fv) + (at(v0 + 1, u0) * (1 - fu) + at(v0 + 1, u0 + 1) * fu) * fv
    return np.clip(out + 0.5, 0, 255).astype(np.uint8)


# ------------------------------------------------------------------------------------------------
# PNG in and out
# ------------------------------------------------------------------------------------------------
def write_png(path, img, level=6):
    """8-bit RGB PNG with the better of the Sub and Up filters for each row."""
    h, w, _ = img.shape
    a = img.astype(np.int16)
    sub = a.copy()
    sub[:, 1:] -= a[:, :-1]
    up = a.copy()
    up[1:] -= a[:-1]
    cost = [np.abs(((c + 128) & 255) - 128).sum((1, 2)) for c in (sub, up)]
    pick = cost[1] < cost[0]
    raw = np.empty((h, 1 + w * 3), np.uint8)
    raw[:, 0] = np.where(pick, 2, 1)
    raw[:, 1:] = (np.where(pick[:, None, None], up, sub) & 255).astype(np.uint8).reshape(h, w * 3)

    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data))

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)))
        f.write(chunk(b"sRGB", b"\x00"))
        f.write(chunk(b"IDAT", zlib.compress(raw.tobytes(), level)))
        f.write(chunk(b"IEND", b""))


def read_png(path):
    """Reads back a PNG written by write_png."""
    data = open(path, "rb").read()
    pos, idat, size = 8, [], None
    while pos < len(data):
        n, tag = struct.unpack(">I4s", data[pos:pos + 8])
        if tag == b"IHDR":
            size = struct.unpack(">II", data[pos + 8:pos + 16])
        elif tag == b"IDAT":
            idat.append(data[pos + 8:pos + 8 + n])
        pos += 12 + n
    w, h = size
    raw = np.frombuffer(zlib.decompress(b"".join(idat)), np.uint8).reshape(h, 1 + w * 3)
    out = np.zeros((h, w, 3), np.uint8)
    prev = np.zeros((w, 3), np.uint8)
    for y in range(h):
        row = raw[y, 1:].reshape(w, 3)
        out[y] = prev = np.cumsum(row, 0, dtype=np.uint8) if raw[y, 0] == 1 else row + prev
    return out


def stats(b):
    """Brightness of 8-bit pixels: mean as stored (0..1), the same weighted by true sky area, mean in
    linear light, and the level that only the brightest 0.5 % exceed."""
    c = b.astype(F) / F(255)
    l = luma(c)
    area = np.cos((0.5 - (np.arange(len(b)) + 0.5) / len(b)) * np.pi)
    lin = luma(np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4))
    rows = l.mean(1)
    return l.mean(), (rows * area).sum() / area.sum(), lin.mean(), np.percentile(l, 99.5)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("names", nargs="*", help="title orbit rust reef rapids rings (default: all)")
    ap.add_argument("--width", type=int, default=4096)
    ap.add_argument("--out", default=HERE)
    ap.add_argument("--workers", type=int, default=4)
    ap.add_argument("--views", action="store_true", help="only make camera views of finished skies")
    ap.add_argument("--stats", action="store_true", help="only measure finished skies")
    args = ap.parse_args()
    for name in args.names or SKIES:
        t0 = time.time()
        path = os.path.join(args.out, "sky_%s.png" % name)
        if args.views or args.stats:
            b = read_png(path)
        else:
            b = to_bytes(finish(paint(name, args.width, args.workers), SKIES[name]))
            write_png(path, b)
        if args.views:
            os.makedirs(PREVIEWS, exist_ok=True)
            for i, (yaw, pitch) in enumerate(SKIES[name]["views"]):
                write_png(os.path.join(PREVIEWS, "sky_%s_view%d.png" % (name, i + 1)), camera(b, yaw, pitch))
        print("%-7s %5.1f s   mean %.3f   by sky area %.3f   linear %.3f   brightest 0.5%% %.3f" % (
            (name, time.time() - t0) + tuple(float(x) for x in stats(b))))


if __name__ == "__main__":
    main()
