"""Numpy synthesis toolkit for Hook, Line & Saturn.

Oscillators, filters, reverbs, instruments and WAV output. Everything is generated, there are no samples.
Signals are float arrays at 48 kHz, mono (n,) or stereo (2, n). Phases are in cycles, not radians.
"""
import os

for _v in ("OPENBLAS_NUM_THREADS", "OMP_NUM_THREADS", "MKL_NUM_THREADS"):
    os.environ.setdefault(_v, "1")

import re
import struct
import wave
import zlib
from functools import lru_cache

import numpy as np

SR = 48000
TAU = 2 * np.pi
HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "wav")


# ------------------------------------------------------------------ basics

def rng(*key):
    """Random generator that depends only on the key, so every build is identical."""
    return np.random.default_rng(zlib.crc32(repr(key).encode()))


def ns(sec):
    return int(round(sec * SR))


def tt(n):
    return np.arange(n) / SR


def db(x):
    return 10.0 ** (x / 20.0)


_NOTE = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}


def midi(name):
    """'F#5' -> 78, with C4 = 60."""
    m = re.fullmatch(r"([A-G])([#b]?)(-?\d)", name)
    if not m:
        raise ValueError("bad note name: %r" % name)
    return _NOTE[m[1]] + {"#": 1, "b": -1, "": 0}[m[2]] + 12 * (int(m[3]) + 1)


def mtof(m):
    return 440.0 * 2.0 ** ((m - 69) / 12.0)


def hz(name):
    return mtof(midi(name))


def cents(c):
    return 2.0 ** (c / 1200.0)


def fast_len(n):
    """Smallest 2^a 3^b 5^c that is at least n."""
    best = 1 << max(1, (n - 1).bit_length())
    p5 = 1
    while p5 < best:
        p = p5
        while p < best:
            q = -(-n // p)
            c = p << max(0, (q - 1).bit_length())
            if n <= c < best:
                best = c
            p *= 3
        p5 *= 5
    return best


# ------------------------------------------------------------------ envelopes

def env(n, pts, shape="cos"):
    """Breakpoint envelope through (seconds, value) points. shape: lin, cos (smooth) or exp."""
    ts = np.array([p[0] for p in pts], float)
    vs = np.array([p[1] for p in pts], float)
    t = tt(n)
    k = np.clip(np.searchsorted(ts, t, side="right") - 1, 0, len(ts) - 2)
    p = np.clip((t - ts[k]) / np.maximum(ts[k + 1] - ts[k], 1e-9), 0, 1)
    if shape == "exp":
        return vs[k] * (vs[k + 1] / vs[k]) ** p
    if shape == "cos":
        p = 0.5 - 0.5 * np.cos(np.pi * p)
    return vs[k] + (vs[k + 1] - vs[k]) * p


def perc(n, attack, tau, hold=0.0):
    """Percussive envelope: rounded attack, then exponential decay with time constant tau. Always ends at zero."""
    e = np.exp(-np.maximum(tt(n) - attack - hold, 0) / tau)
    a = min(n, max(1, ns(attack)))
    e[:a] *= 0.5 - 0.5 * np.cos(np.pi * (np.arange(a) + 0.5) / a)
    b = max(1, min(n // 3, ns(0.03)))
    e[n - b:] *= 0.5 + 0.5 * np.cos(np.pi * (np.arange(b) + 1) / b)
    return e


def gate(n, dur, attack, release):
    """1 while the note is held, rounded ends; release is a time constant."""
    e = np.exp(-np.maximum(tt(n) - dur, 0) / release)
    a = min(n, max(1, ns(attack)))
    e[:a] *= 0.5 - 0.5 * np.cos(np.pi * (np.arange(a) + 0.5) / a)
    return e


def fade(x, fin=0.0005, fout=0.01):
    x = np.array(x, dtype=np.float64)
    n = x.shape[-1]
    a, b = min(n, ns(fin)), min(n, ns(fout))
    if a > 0:
        x[..., :a] *= 0.5 - 0.5 * np.cos(np.pi * np.arange(a) / a)
    if b > 0:
        x[..., n - b:] *= 0.5 + 0.5 * np.cos(np.pi * (np.arange(b) + 1) / b)
    return x


# ------------------------------------------------------------------ oscillators

def phase(freq, n=None, ph0=0.0):
    """Phase in cycles for a constant or a per-sample frequency."""
    if np.ndim(freq) == 0:
        return ph0 + freq * np.arange(n) / SR
    p = np.empty(len(freq))
    p[0] = 0.0
    np.cumsum(0.5 * (freq[1:] + freq[:-1]), out=p[1:])
    return ph0 + p / SR


def sin1(ph):
    """sin(2 pi ph), wrapped in double precision so long signals stay clean."""
    return np.sin(((ph - np.floor(ph)) * TAU).astype(np.float32))


def table(amps, phases=None, size=8192):
    """One cycle of a sum of harmonics: a band-limited wavetable."""
    k = min(len(amps), size // 2 - 1)
    spec = np.zeros(size // 2 + 1, complex)
    ph = np.zeros(k) if phases is None else np.asarray(phases)[:k]
    spec[1:k + 1] = -0.5j * size * np.asarray(amps, float)[:k] * np.exp(1j * ph)
    w = np.fft.irfft(spec, size)
    return np.append(w, w[0]).astype(np.float32)


def read(tab, ph):
    size = len(tab) - 1
    x = (ph - np.floor(ph)) * size
    i = x.astype(np.int32)
    f = (x - i).astype(np.float32)
    return tab[i] * (1 - f) + tab[i + 1] * f


def read_morph(tabs, ph, pos):
    """Read a stack of wavetables (b, size + 1), cross-fading along the stack with pos in 0..b-1."""
    b, w = tabs.shape
    x = (ph - np.floor(ph)) * (w - 1)
    i = x.astype(np.int32)
    f = (x - i).astype(np.float32)
    pos = np.clip(pos, 0, b - 1.0001)
    j = pos.astype(np.int32)
    g = (pos - j).astype(np.float32)
    flat = tabs.ravel()
    i = i + j * w
    lo = flat[i] * (1 - f) + flat[i + 1] * f
    i = i + w
    hi = flat[i] * (1 - f) + flat[i + 1] * f
    return lo * (1 - g) + hi * g


def saw_amps(f, fc=3000.0, order=2, top=14000.0, power=1.0):
    """Harmonic amplitudes of a saw through a low-pass at fc."""
    k = np.arange(1, max(2, int(top / f)) + 1)
    return k ** -power / np.sqrt(1 + (k * f / fc) ** (2 * order))


def schroeder(k):
    """Phases that keep a sum of k harmonics from spiking."""
    i = np.arange(1, k + 1)
    return -np.pi * i * (i - 1) / k


def _phases(k, amount, who):
    """Harmonic phases of one player. Players differ, or two of them in near-unison would sweep like a flanger."""
    p = schroeder(k) * amount
    return p if who == 0 else p + rng("who", who).uniform(-np.pi, np.pi, 200)[:k]


def voice(f0, formants, tilt=1.0, top=9000.0, amp=None, ph0=0.0, step=256):
    """Harmonic source through moving formants. f0 is per-sample.
    formants is a list of (freq, bandwidth, gain); each entry is a constant or a per-sample array."""
    n = len(f0)
    c = np.minimum(np.arange(0, n + step, step), n - 1)
    f0c = f0[c]
    fm = [[np.asarray(v)[c] if np.ndim(v) else v for v in f] for f in formants]
    ph = phase(f0, ph0=ph0)
    xs = np.arange(n)
    out = np.zeros(n)
    for k in range(1, int(top / f0.min()) + 1):
        fk = k * f0c
        if fk.min() > top:
            break
        a = np.zeros(len(c))
        for (ff, bw, g) in fm:
            a += g / np.sqrt(1 + ((fk - ff) / (0.5 * bw)) ** 2)
        a *= k ** -tilt * np.clip((top - fk) / (0.25 * top), 0, 1)
        out += np.interp(xs, c, a) * sin1(k * ph)
    return out if amp is None else out * amp


# ------------------------------------------------------------------ filters (applied as spectra)

def _biquad(kind, fc, q=0.7071, gain=0.0):
    w = TAU * min(fc, SR * 0.49) / SR
    c, s = np.cos(w), np.sin(w)
    al, a = s / (2 * q), 10 ** (gain / 40)
    if kind == "lp":
        return ((1 - c) / 2, 1 - c, (1 - c) / 2), (1 + al, -2 * c, 1 - al)
    if kind == "hp":
        return ((1 + c) / 2, -(1 + c), (1 + c) / 2), (1 + al, -2 * c, 1 - al)
    if kind == "bp":
        return (al, 0, -al), (1 + al, -2 * c, 1 - al)
    if kind == "notch":
        return (1, -2 * c, 1), (1 + al, -2 * c, 1 - al)
    if kind == "pk":
        return (1 + al * a, -2 * c, 1 - al * a), (1 + al / a, -2 * c, 1 - al / a)
    r = 2 * np.sqrt(a) * al
    if kind == "ls":
        return ((a * ((a + 1) - (a - 1) * c + r), 2 * a * ((a - 1) - (a + 1) * c), a * ((a + 1) - (a - 1) * c - r)),
                ((a + 1) + (a - 1) * c + r, -2 * ((a - 1) + (a + 1) * c), (a + 1) + (a - 1) * c - r))
    if kind == "hs":
        return ((a * ((a + 1) + (a - 1) * c + r), -2 * a * ((a - 1) + (a + 1) * c), a * ((a + 1) + (a - 1) * c - r)),
                ((a + 1) - (a - 1) * c + r, 2 * ((a - 1) - (a + 1) * c), (a + 1) - (a - 1) * c - r))
    raise ValueError(kind)


def response(stages, nfft):
    """Complex response of a chain of biquads at the bins of an nfft-point rfft.
    A stage is (kind, freq[, q[, gain dB]]); lp4 and hp4 are 4-pole Butterworth."""
    z = np.exp(-1j * TAU * np.arange(nfft // 2 + 1) / nfft)
    h = np.ones(len(z), complex)
    for st in stages:
        if st[0] in ("lp4", "hp4"):
            parts = [(st[0][:2], st[1], 0.5412), (st[0][:2], st[1], 1.3066)]
        else:
            parts = [st]
        for p in parts:
            b, a = _biquad(*p)
            h *= (b[0] + z * (b[1] + z * b[2])) / (a[0] + z * (a[1] + z * a[2]))
    return h


def filt(x, *stages, circ=False, tail=0.2):
    """Filter with biquad stages. circ treats x as a loop, so the result loops too."""
    n = x.shape[-1]
    m = n if circ else fast_len(n + ns(tail))
    return np.fft.irfft(np.fft.rfft(x, m) * response(stages, m), m)[..., :n]


def conv(x, h, circ=False, n=None):
    """Convolve. circ wraps the tail around the loop. n is the output length for one-shots."""
    nx, nh = x.shape[-1], h.shape[-1]
    if circ:
        if nh > nx:
            pad = -(-nh // nx) * nx - nh
            h = np.pad(h, [(0, 0)] * (h.ndim - 1) + [(0, pad)])
            h = h.reshape(h.shape[:-1] + (-1, nx)).sum(axis=-2)
        return np.fft.irfft(np.fft.rfft(x, nx) * np.fft.rfft(h, nx), nx)
    m = fast_len(nx + nh - 1)
    y = np.fft.irfft(np.fft.rfft(x, m) * np.fft.rfft(h, m), m)
    return y[..., :(nx + nh - 1 if n is None else n)]


def sweep(x, fc, q=1.0, kind="bp", slope=2, win=1024):
    """Filter whose frequency moves over time (fc per sample), done frame by frame. Meant for noise."""
    n, hop = len(x), win // 4
    w = np.sqrt(0.5 - 0.5 * np.cos(TAU * (np.arange(win) + 0.5) / win))
    pad = np.pad(x, (win, 2 * win))
    fr = np.lib.stride_tricks.sliding_window_view(pad, win)[::hop]
    centre = np.arange(len(fr)) * hop + win // 2 - win
    c = np.asarray(fc, float)[np.clip(centre, 0, n - 1)][:, None]
    f = np.maximum(np.fft.rfftfreq(win, 1 / SR), 1.0)[None, :]
    if kind == "bp":
        g = (1 + (q * (f / c - c / f)) ** 2) ** (-slope / 2)
    elif kind == "lp":
        g = 1 / np.sqrt(1 + (f / c) ** (2 * slope))
    else:
        g = 1 / np.sqrt(1 + (c / f) ** (2 * slope))
    y = np.fft.irfft(np.fft.rfft(fr * w, axis=1) * g, win, axis=1) * w * 0.5
    out = np.zeros((len(fr) + 4) * hop)
    for k in range(4):
        block = y[k::4]
        out[k * hop:k * hop + block.size] += block.ravel()
    return out[win:win + n]


# ------------------------------------------------------------------ noise and struck bodies

def noise(n, r, lo=None, hi=None, slope=0.0):
    """Noise with unit RMS. slope is in dB per octave (-3 pink, -6 brown). It loops, being built as a spectrum."""
    f = np.fft.rfftfreq(n, 1 / SR)
    f[0] = f[1] if len(f) > 1 else 1.0
    s = r.normal(size=len(f)) + 1j * r.normal(size=len(f))
    if slope:
        s *= (np.maximum(f, 15.0) / 1000.0) ** (slope / 6.0206)
    if lo:
        s /= np.sqrt(1 + (lo / f) ** 6)
    if hi:
        s /= np.sqrt(1 + (f / hi) ** 6)
    s[0] = 0
    x = np.fft.irfft(s, n)
    return x / (np.sqrt(np.mean(x * x)) + 1e-12)


def lfn(n, rate, r, circ=False):
    """Slow random movement in about -1..1, with energy up to rate Hz."""
    k = max(4, int(np.ceil(n / SR * rate * 2)))
    p = r.uniform(-1, 1, k + 1)
    if circ:
        p[-1] = p[0]
    x = np.linspace(0, k, n, endpoint=False)
    i = x.astype(int)
    f = 0.5 - 0.5 * np.cos(np.pi * (x - i))
    return p[i] * (1 - f) + p[i + 1] * f


def modal(n, modes, attack=0.0006, r=None):
    """Sum of decaying sines: (freq, amp, seconds to -60 dB). The body of every knock, clink and bell."""
    t = tt(n)
    y = np.zeros(n)
    for f, a, t60 in modes:
        if f > 15000:
            continue
        m = min(n, ns(t60 * 1.35) + 16)
        ph = 0.0 if r is None else r.uniform(-0.08, 0.08)
        y[:m] += a * np.exp(-6.908 * t[:m] / t60) * sin1(f * t[:m] + ph)
    k = max(1, ns(attack))
    y[:k] *= 0.5 - 0.5 * np.cos(np.pi * (np.arange(k) + 0.5) / k)
    return y


def burst(n, r, tau, lo=None, hi=None, attack=0.0004):
    """Short noise burst."""
    return noise(max(n, 64), r, lo, hi)[:n] * perc(n, attack, tau)


def thump(n, f0, f1, tglide, tau, attack=0.002, drive=0.0):
    """Falling sine: the weight in kicks, thuds and booms."""
    f = f1 + (f0 - f1) * np.exp(-tt(n) / tglide)
    y = sin1(phase(f)) * perc(n, attack, tau)
    return np.tanh(y * drive) / np.tanh(drive) if drive else y


def add(dst, x, t=0.0, gain=1.0):
    """Mix x into dst at t seconds. What does not fit is faded out, not chopped."""
    i = ns(t)
    m = min(x.shape[-1], dst.shape[-1] - i)
    if m > 0:
        x = x[..., :m] if m == x.shape[-1] else fade(x[..., :m], 0, min(0.06, m / SR / 3))
        dst[..., i:i + m] += gain * x
    return dst


def add_wrap(dst, x, t=0.0, gain=1.0):
    """Mix x into dst at t seconds; what runs past the end comes back at the start."""
    n = dst.shape[-1]
    i = ns(t) % n
    p = 0
    while p < x.shape[-1]:
        m = min(x.shape[-1] - p, n - i)
        dst[..., i:i + m] += gain * x[..., p:p + m]
        p, i = p + m, 0
    return dst


# ------------------------------------------------------------------ reverbs

def _primes_near(vals):
    out = []
    for v in vals:
        v = int(v) | 1
        while v in out or any(v % p == 0 for p in range(3, int(v ** 0.5) + 1, 2)):
            v += 2
        out.append(v)
    return out


def _fdn(dur, dmin, dmax, t60, t60_hi, fc, seed, lines=16):
    """Impulse response of a feedback delay network: 16 lines, Hadamard mixing, frequency-dependent decay."""
    r = rng("fdn", seed)
    n = ns(dur)
    d = _primes_near(np.geomspace(dmin, dmax, lines) * 0.001 * SR * r.uniform(0.97, 1.03, lines))
    had = np.ones((1, 1))
    while len(had) < lines:
        had = np.block([[had, had], [had, -had]])
    had /= np.sqrt(lines)
    half = 16
    f = np.fft.rfftfreq(512, 1 / SR)
    t = t60_hi + (t60 - t60_hi) / (1 + (f / fc) ** 2)
    win = np.hanning(2 * half + 3)[1:-1]
    fir = []
    for di in d:
        g = 10 ** (-3 * di / SR / t)
        h = np.roll(np.fft.irfft(g, 512), half)[:2 * half + 1] * win
        fir.append(h * g[0] / h.sum())
    pad = max(d) + half + 1
    lines_buf = np.zeros((lines, pad + n))
    out = np.zeros((2, n))
    taps = np.sign(r.normal(size=(2, lines)))
    taps[1] = taps[0] * np.where(np.arange(lines) % 2, 1, -1)
    inj = np.sign(r.normal(size=lines)) / np.sqrt(lines)
    block = min(d) - half
    for s in range(0, n, block):
        e = min(n, s + block)
        o = np.empty((lines, e - s))
        for i in range(lines):
            a = pad + s - d[i] - half
            o[i] = np.convolve(lines_buf[i, a:a + (e - s) + 2 * half], fir[i], "valid")
        lines_buf[:, pad + s:pad + e] = had @ o
        if s == 0:
            lines_buf[:, pad] += inj
        out[:, s:e] = taps @ o
    return out


def _allpass(ir, delays, g=0.62):
    n = ir.shape[-1]
    m = fast_len(n * 2)
    z = np.exp(-1j * TAU * np.arange(m // 2 + 1) / m)
    s = np.fft.rfft(ir, m)
    for d in delays:
        s = s * (-g + z ** d) / (1 - g * z ** d)
    return np.fft.irfft(s, m)[..., :n]


#                 dur  dmin dmax  t60  t60hi  fc   predelay  hp    lp
_ROOMS = {
    "box":       (0.30, 2.1, 9.0, 0.16, 0.08, 3500, 0.001, 160, 7000),
    "room":      (0.70, 6.0, 24., 0.42, 0.16, 3000, 0.004, 140, 6500),
    "shed":      (1.10, 9.0, 37., 0.80, 0.25, 2500, 0.007, 120, 6000),
    "plate":     (2.20, 11., 53., 1.60, 0.60, 4000, 0.008, 180, 7500),
    "hall":      (3.60, 27., 97., 2.70, 0.80, 2600, 0.022, 150, 6000),
    "space":     (6.00, 41., 149, 4.80, 1.10, 2200, 0.035, 160, 5000),
    "canyon":    (5.00, 60., 211, 4.00, 0.70, 1200, 0.060, 60, 2500),
}


@lru_cache(None)
def room(name):
    """Stereo impulse response with unit energy per channel."""
    if name == "spring":
        return _spring()
    dur, dmin, dmax, t60, hi, fc, pre, hp, lp = _ROOMS[name]
    ir = _fdn(dur, dmin, dmax, t60, hi, fc, name)
    ir = np.stack([_allpass(ir[0], (113, 191, 337)), _allpass(ir[1], (127, 173, 359))])
    p = ns(pre)
    ir = np.concatenate([np.zeros((2, p)), ir], axis=1)[:, :ns(dur)]
    ir = filt(ir, ("hp", hp, 0.6), ("lp", lp, 0.6))
    ir = fade(ir, 0.0, dur * 0.2)
    return ir / np.sqrt(np.sum(ir ** 2, axis=1, keepdims=True))


def _spring(dur=1.3):
    """Spring tank: delay loops in which high notes travel more slowly, which gives the 'boing'."""
    m = fast_len(ns(dur * 3))
    f = np.fft.rfftfreq(m, 1 / SR)
    out = []
    for ch in range(2):
        s = 0
        for delay, disp in ((0.0331 + 0.002 * ch, 0.017), (0.0417 - 0.0017 * ch, 0.021)):
            tau = delay + disp * np.minimum(f / 4200, 1.0) ** 2
            ph = -TAU * np.cumsum(tau) * (f[1] - f[0])
            loop = 0.66 / (1 + (f / 4200) ** 8) * np.exp(1j * ph)
            s = s + loop / (1 - loop)
        out.append(np.fft.irfft(s, m)[:ns(dur)])
    ir = fade(filt(np.array(out), ("hp", 170, 0.7), ("lp", 4600, 0.7)), 0.0, 0.3)
    return ir / np.sqrt(np.sum(ir ** 2, axis=1, keepdims=True))


def verb(x, name="room", wet=0.2, dry=1.0, tail=None, circ=False):
    """Add reverb. Mono in, mono out; stereo in, stereo out. tail extends the output (seconds)."""
    ir = room(name)
    if x.ndim == 1:
        ir = ir[0]
    n = x.shape[-1]
    if circ:
        return dry * x + wet * conv(x, ir, circ=True)
    x = fade(x, 0, 0.02)
    m = n + ns(ir.shape[-1] / SR if tail is None else tail)
    y = conv(x, ir)[..., :m]
    y = np.pad(y, [(0, 0)] * (y.ndim - 1) + [(0, m - y.shape[-1])]) * wet
    y[..., :n] += dry * x
    return y


# ------------------------------------------------------------------ dynamics and output

def sat(x, drive=1.5, over=4):
    """Soft tanh saturation, oversampled so that the new harmonics do not fold back. Unity gain for small signals."""
    n = x.shape[-1]
    m = fast_len(n + 64)
    s = np.fft.rfft(x, m)
    up = np.zeros(s.shape[:-1] + (m * over // 2 + 1,), complex)
    up[..., :s.shape[-1]] = s
    y = np.tanh(np.fft.irfft(up, m * over) * over * drive) / drive
    return np.fft.irfft(np.fft.rfft(y)[..., :s.shape[-1]] / over, m)[..., :n]


def limit(x, ceiling, win=0.006, release=0.09, circ=False):
    """Look-ahead limiter, transparent and click-free. ceiling is linear."""
    b = 64
    n = x.shape[-1]
    nb = -(-n // b)
    p = np.abs(np.atleast_2d(x)).max(axis=0)
    p = np.pad(p, (0, nb * b - n)).reshape(nb, b).max(axis=1)
    g = np.minimum(1.0, ceiling / np.maximum(p, 1e-9))
    if g.min() >= 1.0:
        return x
    w = max(2, ns(win) // b)
    mode = "wrap" if circ else "edge"
    q = np.pad(g, w, mode=mode)
    q = np.lib.stride_tricks.sliding_window_view(q, 2 * w + 1).min(axis=1)
    # after a peak the gain comes back slowly; a loop goes round twice so that its start knows about its end
    red = np.tile(1 - q, 2 if circ else 1)
    keep = np.exp(-b / (release * SR))
    for i in range(1, len(red)):
        red[i] = max(red[i], red[i - 1] * keep)
    red = red[-nb:]
    h = np.hanning(2 * w + 1)[1:-1]
    h /= h.sum()
    s = np.convolve(np.pad(red, w - 1, mode=mode), h, "valid")
    pos = (np.arange(n) - (b - 1) / 2) / b
    if circ:
        gain = 1 - np.interp(pos, np.arange(-1, nb + 1), np.concatenate([[s[-1]], s, [s[0]]]))
    else:
        gain = 1 - np.interp(pos, np.arange(nb), s)
    return x * gain


def zero_start(x, span=0.035):
    """Turn a loop by up to span seconds so that it begins where the wave crosses zero: no tick on the first play."""
    y = np.atleast_2d(x)
    n, k = y.shape[-1], ns(span)
    cost = np.abs(y).max(axis=0) + 0.5 * np.abs(y - np.roll(y, 1, axis=-1)).max(axis=0)
    return np.roll(x, -(n - k + int(np.argmin(cost[n - k:]))), axis=-1)


def rms(x):
    return float(np.sqrt(np.mean(np.square(x, dtype=np.float64))))


def write_wav(path, x, dither=None):
    """16-bit PCM. x is (n,) or (2, n) in -1..1."""
    y = np.asarray(x, float) * 32767.0
    if dither is not None:
        y = y + dither.random(y.shape) - dither.random(y.shape)
    y = np.clip(np.round(y), -32768, 32767).astype("<i2")
    if y.ndim == 2:
        y = y.T.copy()
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with wave.open(path, "wb") as w:
        w.setnchannels(1 if x.ndim == 1 else 2)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes(y.tobytes())


def read_wav(path):
    """Returns (float array (channels, n), rate, bits)."""
    with wave.open(path, "rb") as w:
        ch, bits, sr, n = w.getnchannels(), w.getsampwidth() * 8, w.getframerate(), w.getnframes()
        raw = w.readframes(n)
    if bits != 16:
        raise ValueError("%s is not 16-bit" % path)
    return np.frombuffer(raw, "<i2").reshape(-1, ch).T / 32768.0, sr, bits


def write_png(path, rgb):
    """rgb is (h, w, 3) uint8."""
    h, w, _ = rgb.shape
    raw = np.concatenate([np.zeros((h, 1), np.uint8), rgb.reshape(h, w * 3)], axis=1).tobytes()

    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data))
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b""))


# ------------------------------------------------------------------ instruments
# Each takes a midi note, a held length in seconds, a velocity 0..1 and a variant number (so that repeated
# notes differ a little) and returns stereo (2, n). Use play() to get them at matched loudness.

def _pan(x, p):
    """Equal-power pan, p in -1..1."""
    a = (p + 1) * np.pi / 4
    return np.stack([x * np.cos(a), x * np.sin(a)]) * np.sqrt(2)


def _partials(n, f, spec, r, limit_hz=7500.0, spread=0.0):
    """Additive plucked tone. spec: (ratio, amp, tau). The body is identical left and right, so nothing cancels in mono;
    a quieter copy, detuned by spread cents in opposite directions, gives the width."""
    t = tt(n)
    f = f * cents(r.normal(0, 0.4))
    out = np.zeros((2, n))
    for ratio, a, tau in spec:
        fk = f * ratio
        a = a * np.clip((limit_hz - fk) / (0.3 * limit_hz), 0, 1)
        if a <= 0:
            continue
        m = min(n, ns(tau * 9) + 32)
        e = a * np.exp(-t[:m] / tau)
        out[:, :m] += e * sin1(fk * t[:m] + r.uniform(-0.02, 0.02))
        if spread and a > 0.03:
            for ch in range(2):
                out[ch, :m] += 0.24 * e * sin1(fk * cents((ch * 2 - 1) * spread) * t[:m] + r.uniform(-0.1, 0.1))
    return out


def epiano(m, dur, vel=0.6, var=0):
    """Soft electric piano: nearly a sine when played gently, with a tine 'ting' and bark when hit harder."""
    f, r = mtof(m), rng("ep", m, var)
    tau = 1.75 * (261.6 / f) ** 0.5
    n = ns(min(dur + 0.55, tau * 6))
    v = vel * vel
    y = _partials(n, f, [
        (1, 1.0, tau), (2, 0.13 + 0.38 * v, tau * 0.62), (3, 0.05 + 0.20 * v, tau * 0.42),
        (4, 0.025 + 0.10 * v, tau * 0.30), (5, 0.015 + 0.06 * v, tau * 0.22),
        (6.27, 0.07 * vel + 0.09 * v, 0.12)], r, spread=3.5)
    k = min(n, ns(0.03))
    y[:, :k] += 0.05 * burst(k, r, 0.006, 60, 700)
    return y * gate(n, dur, 0.0045 - 0.002 * vel, 0.10) * (0.45 + 0.75 * vel)


def vibes(m, dur, vel=0.6, var=0, motor=4.7, depth=0.22):
    """Vibraphone with a slow motor and soft mallets."""
    f, r = mtof(m), rng("vb", m, var)
    tau = 1.9 * (440 / f) ** 0.6
    n = ns(min(dur + 0.9, tau * 6))
    y = _partials(n, f, [(1, 1.0, tau), (3.984, 0.09 + 0.20 * vel, 0.34), (9.95, 0.02 + 0.07 * vel, 0.07)], r,
                  spread=2.0)
    k = min(n, ns(0.03))
    y[:, :k] += 0.07 * burst(k, r, 0.005, 150, 1500)
    p0 = r.random()
    am = np.stack([1 - depth * (0.5 + 0.5 * sin1(motor * tt(n) + p0 + 0.12 * c)) for c in range(2)])
    return y * am * gate(n, dur, 0.003, 0.22) * (0.4 + 0.8 * vel)


def marimba(m, dur=0.5, vel=0.6, var=0):
    f, r = mtof(m), rng("mb", m, var)
    tau = 0.34 * (261.6 / f) ** 0.65
    n = ns(min(1.6, tau * 7))
    y = _partials(n, f, [(1, 1.0, tau), (3.93, 0.10 + 0.2 * vel, tau * 0.28), (9.4, 0.02 + 0.06 * vel, tau * 0.09)],
                  r, spread=2.0)
    k = min(n, ns(0.02))
    y[:, :k] += (0.06 + 0.12 * vel) * burst(k, r, 0.0028, 500, 2600)
    return y * gate(n, 9, 0.0016, 1) * (0.4 + 0.8 * vel)


def kalimba(m, dur=0.6, vel=0.6, var=0):
    """Thumb piano: round, quick and slightly buzzy."""
    f, r = mtof(m), rng("kl", m, var)
    tau = 0.42 * (440 / f) ** 0.5
    n = ns(min(2.0, tau * 7))
    y = _partials(n, f, [(1, 1.0, tau), (2.0, 0.10, tau * 0.5), (3.01, 0.05, tau * 0.3), (5.42, 0.09 * vel, 0.03)], r,
                  spread=2.5)
    k = min(n, ns(0.015))
    y[:, :k] += 0.10 * vel * burst(k, r, 0.002, 700, 3500)
    return y * gate(n, 9, 0.0014, 1) * (0.4 + 0.8 * vel)


def celesta(m, dur=0.8, vel=0.5, var=0):
    """Small soft bells: celesta or glockenspiel played with felt."""
    f, r = mtof(m), rng("cl", m, var)
    tau = 0.85 * (1047 / f) ** 0.6
    n = ns(min(3.0, tau * 7))
    y = _partials(n, f, [(1, 1.0, tau), (2.0, 0.13, tau * 0.5), (2.756, 0.10 * vel + 0.03, tau * 0.22),
                         (5.40, 0.05 * vel, 0.035)], r, limit_hz=6500, spread=2.5)
    return y * gate(n, dur, 0.0022, 0.35) * (0.4 + 0.8 * vel)


def bass(m, dur, vel=0.7, var=0):
    """Upright bass: finger thump, woody bloom, quick loss of the upper harmonics."""
    f, r = mtof(m), rng("bs", m, var)
    tau = 1.0 * (55 / f) ** 0.35
    n = ns(min(dur + 0.22, tau * 5))
    t = tt(n)
    ph = phase(f * (1 + 0.007 * np.exp(-t / 0.022)))
    y = np.zeros(n)
    for k in range(1, 15):
        a = abs(np.sin(np.pi * k * 0.23)) / k ** 0.75 / (1 + (k * f / (520 + 500 * vel)) ** 2)
        bloom = 1 - 0.45 * np.exp(-t / 0.05) if k > 1 else 1.0
        y += a * bloom * np.exp(-t * (1 + 0.30 * (k - 1)) / tau) * sin1(k * ph)
    k = min(n, ns(0.06))
    y[:k] += 0.30 * burst(k, r, 0.011, 70, 750)
    y = filt(y, ("pk", 105, 1.0, 2.5), ("pk", 240, 1.2, 2.0), ("hp", 32, 0.7))
    y *= gate(n, dur, 0.004, 0.045) * (0.4 + 0.75 * vel)
    return np.stack([y, y])


@lru_cache(192)
def _reed_table(f, kind, who=0):
    k = np.arange(1, max(3, int(min(9500 / f, 60))) + 1)
    fk = k * f
    if kind == "mel":        # melodica: hollow
        a = k ** -0.85 * np.where(k % 2, 1.0, 0.62) / (1 + (fk / 2300) ** 2)
    elif kind == "low":      # bass side of the accordion
        a = k ** -0.7 / (1 + (fk / 1300) ** 2)
    else:                    # treble side
        a = k ** -0.70 * (1 + 0.3 * np.cos(1.9 * k + 0.5)) / (1 + (fk / 2300) ** 2)
        a *= 1 + 0.45 * np.exp(-((fk - 1050) / 450) ** 2)
    return table(a / np.sqrt(np.sum(a * a)), _phases(len(k), 0.7, who))


def accordion(m, dur, vel=0.6, var=0, kind="acc", attack=0.035, beat=2.4, release=0.045):
    """Three reeds, the outer two tuned to beat gently against the middle one (beat in Hz at A4). They start in step,
    so that short notes always speak."""
    f, r = mtof(m), rng("ac", m, var)
    n = ns(dur + release * 6.5)
    t = tt(n)
    off = beat * (f / 440) ** 0.45
    out = np.zeros((2, n))
    p0 = r.random()
    for who, (df, a, p) in enumerate(((0, 1.0, 0.0), (off, 0.42, 0.6), (-off * 0.62, 0.30, -0.7))):
        tab = _reed_table(round(f, 3), kind, who)
        wob = 1 + 0.0006 * lfn(n, 3, r)
        out += _pan(a * read(tab, phase((f + df) * wob, ph0=p0 + r.uniform(-0.06, 0.06))), p)
    swell = 1 - 0.18 * np.exp(-t / 0.18) + 0.035 * lfn(n, 5, r)
    e = gate(n, dur, attack, release) * swell
    k = min(n, ns(0.03))
    out[:, :k] += 0.05 * burst(k, r, 0.004, 700, 3000)
    return out * e * (0.4 + 0.8 * vel)


def melodica(m, dur, vel=0.6, var=0):
    """Breathy single reed with a late vibrato."""
    f, r = mtof(m), rng("ml", m, var)
    n = ns(dur + 0.30)
    t = tt(n)
    vib = np.clip((t - 0.28) / 0.35, 0, 1)
    rate = 5.1 + r.uniform(-0.2, 0.2)
    c = -22 * np.exp(-t / 0.028) + 5.5 * vib * sin1(rate * t + r.random()) + 2.0 * lfn(n, 3, r)
    ph = phase(f * cents(c), ph0=r.random())
    tab = _reed_table(round(f, 3), "mel")
    y = read(tab, ph) + 0.35 * read(tab, ph * 1.0016 + 0.3)
    e = gate(n, dur, 0.045, 0.05) * (1 - 0.15 * np.exp(-t / 0.12)) * (1 + 0.07 * vib * sin1(rate * t + 0.2))
    air = 0.035 * noise(n, r, 1200, 5000)
    y = (y + air) * e * (0.4 + 0.8 * vel)
    return np.stack([y, 0.72 * y + 0.30 * np.roll(y, 23)])


def line(notes, kind="theremin", port=0.07, vib=0.28, rate=5.3, seed=0):
    """Connected solo line with glides. notes: (start, end, midi, velocity) in seconds. Returns stereo."""
    r = rng("line", kind, seed, len(notes))
    end = max(b for _, b, _, _ in notes)
    n = ns(end + 0.45)
    t = tt(n)
    p, amp, vd = np.empty(n), np.zeros(n), np.zeros(n)
    prev, glide = notes[0][2] - (1.2 if kind == "theremin" else 0.4), port
    for i, (a, b, m, v) in enumerate(notes):
        s = ns(a)
        e = ns(notes[i + 1][0]) if i + 1 < len(notes) else n
        if i == 0:
            p[:s] = prev
        gap = a - notes[i - 1][1] if i else 1.0
        x = t[s:e] - a
        if gap > 0.12:       # a new breath starts close to the note
            prev = m - (0.8 if kind == "theremin" else 0.25)
        p[s:e] = m + (prev - m) * np.exp(-x / glide)
        prev = p[e - 1] if e > s else m
        vd[s:e] = np.clip((x - 0.16) / 0.45, 0, 1)
        amp[s:e] = np.where(x < b - a, v, v * np.exp(-(x - (b - a)) / 0.07))
    # smooth amplitude and vibrato depth so that nothing steps
    w = np.hanning(ns(0.09) | 1)
    amp = conv(np.pad(amp, len(w) // 2, mode="edge"), w / w.sum())[len(w) - 1:len(w) - 1 + n]
    w = np.hanning(ns(0.15) | 1)
    vd = conv(np.pad(vd, len(w) // 2, mode="edge"), w / w.sum())[len(w) - 1:len(w) - 1 + n]
    rt = rate * (1 + 0.05 * lfn(n, 1.5, r))
    p = p + vib * vd * sin1(phase(rt)) + 0.03 * lfn(n, 4, r)
    f = mtof(p)
    ph = phase(f)
    if kind == "theremin":
        y = sin1(ph) + 0.30 * sin1(2 * ph) + 0.13 * sin1(3 * ph) + 0.05 * sin1(4 * ph) + 0.02 * sin1(5 * ph)
        y = y + 0.4 * (sin1(ph * 1.0012) + 0.3 * sin1(2 * ph * 1.0012))
    else:                    # whistle: almost a sine, with breath around the note
        y = sin1(ph) + 0.07 * sin1(2 * ph) + 0.02 * sin1(3 * ph)
        y = y + 0.10 * sweep(noise(n, r, 300, 6000), f, 7.0) * 3
    y = fade(y * amp * (1 + 0.10 * vd * sin1(phase(rt) + 0.2)), 0.004, 0.01)
    return np.stack([y, 0.72 * y + 0.30 * np.roll(y, 29)])


@lru_cache(192)
def brass_tables(f, kind, who=0):
    body, base, step = {"tuba": (300, 2.2, 1.6), "trombone": (520, 2.0, 2.4), "horn": (420, 1.7, 1.6),
                        "trumpet": (1000, 1.8, 2.0)}[kind]
    out = []
    k = np.arange(1, max(3, int(min(9000 / f, 70))) + 1)
    for b in range(6):
        fc = f * (base + step * b) + 60 * b
        a = 1 / np.sqrt(1 + (k * f / fc) ** 4.4)
        a *= 0.55 + np.exp(-((np.log2(k * f / body)) / 1.1) ** 2)
        a /= np.sqrt(np.sum(a * a))
        out.append(table(a * (0.55 + 0.09 * b), _phases(len(k), 0.8, who)))
    return np.array(out)


def brass(m, dur, vel=0.6, var=0, kind="trombone", players=2):
    """Brass section: the louder a note gets, the brighter it gets."""
    f, r = mtof(m), rng("br", m, var, kind)
    n = ns(dur + 0.30)
    t = tt(n)
    out = np.zeros((2, n))
    for i in range(players):
        tabs = brass_tables(round(f, 3), kind, i)
        lag = r.uniform(0, 0.012)
        x = np.maximum(t - lag, 0)
        at = {"tuba": 0.05, "trombone": 0.045, "horn": 0.06, "trumpet": 0.032}[kind] * (1.25 - 0.5 * vel)
        e = np.where(x < at, 0.5 - 0.5 * np.cos(np.pi * x / at), 0.80 + 0.20 * np.exp(-(x - at) / 0.09))
        e = e * np.exp(-np.maximum(x - dur, 0) / 0.055)
        vb = np.clip((x - 0.35) / 0.5, 0, 1) * 5 * sin1((4.9 + r.uniform(-0.3, 0.3)) * t + r.random())
        c = -28 * np.exp(-x / 0.028) + r.normal(0, 3.0) + vb + 2 * lfn(n, 4, r)
        pos = 5 * np.clip(e ** 1.6 * (0.25 + 0.75 * vel), 0, 1)
        out += _pan(read_morph(tabs, phase(f * cents(c), ph0=r.random()), pos) * e, r.uniform(-0.4, 0.4))
    return out / np.sqrt(players) * (0.35 + 0.85 * vel)


VOWELS = {
    "a": [(720, 110, 1.0), (1120, 130, 0.55), (2500, 200, 0.16), (3300, 300, 0.06)],
    "o": [(430, 90, 1.0), (830, 110, 0.42), (2450, 200, 0.06), (3200, 300, 0.03)],
    "u": [(320, 80, 1.0), (700, 100, 0.22), (2300, 200, 0.03)],
    "i": [(300, 70, 1.0), (2050, 160, 0.24), (2800, 220, 0.16)],
    "e": [(500, 90, 1.0), (1750, 150, 0.32), (2500, 200, 0.16)],
}


def _vowel_amps(f, vowel, tilt=1.0):
    k = np.arange(1, max(3, int(min(6500 / f, 90))) + 1)
    a = sum(g / np.sqrt(1 + ((k * f - ff) / (0.5 * bw)) ** 2) for ff, bw, g in VOWELS[vowel]) + 0.012
    a = a * k ** -tilt
    return a / np.sqrt(np.sum(a * a))


def crew(m, dur, vel=0.6, var=0, vowels="oa", voices=5, attack=0.07):
    """A few sailors singing one note, moving through the given vowels."""
    f, r = mtof(m), rng("cw", m, var, vowels)
    n = ns(dur + 0.35)
    t = tt(n)
    seq = vowels if len(vowels) > 1 else vowels * 2
    size = max(int(min(6500 / f, 90)), 3)
    ph = r.uniform(0, TAU, size)
    tabs = np.array([table(_vowel_amps(f, v), ph) for v in seq])
    out = np.zeros((2, n))
    for i in range(voices):
        lag = r.uniform(0, 0.035)
        x = np.maximum(t - lag, 0)
        vb = np.clip((x - 0.2) / 0.4, 0, 1) * r.uniform(10, 20) * sin1(r.uniform(4.7, 5.9) * t + r.random())
        c = -60 * np.exp(-x / 0.045) + r.normal(0, 8) + vb + 6 * lfn(n, 5, r)
        pos = np.clip(x / max(dur, 0.1) * 1.5, 0, 1) * (len(seq) - 1)
        y = read_morph(tabs, phase(f * cents(c), ph0=r.random()), pos)
        e = np.where(x < attack, 0.5 - 0.5 * np.cos(np.pi * x / attack), 1.0) * np.exp(-np.maximum(x - dur, 0) / 0.07)
        k = min(n, ns(0.09))
        y[:k] += 0.35 * vel * burst(k, r, 0.03, 500, 3000, 0.01)
        out += _pan(y * e, (i / max(voices - 1, 1) * 2 - 1) * 0.8)
    return out / np.sqrt(voices) * (0.35 + 0.85 * vel)


def pad(notes, dur, vel=0.6, var=0, attack=0.8, release=0.7, bright=0.5, spread=8.0, kind="saw"):
    """Warm ensemble pad for a whole chord. Every harmonic is smeared over a few cents directly in the spectrum, like a
    roomful of slightly detuned oscillators. notes is a tuple of midi numbers; release is a time constant."""
    r = rng("pd", tuple(notes), var, kind)
    n = ns(dur + release * 3.5)
    m = fast_len(n)
    f = np.fft.rfftfreq(m, 1 / SR)
    power = np.zeros((2, len(f)))
    for note in notes:
        f0 = mtof(note)
        fc = 380 + 1500 * bright
        if kind == "choir":
            amps = [_vowel_amps(f0, "u", 1.1), _vowel_amps(f0, "o", 1.05) * 0.9]
        else:
            amps = [saw_amps(f0, fc * 0.55 + f0 * 0.5, 2, 7000), saw_amps(f0, fc + f0 * 0.6, 2, 7000)]
        level = (262 / f0) ** 0.22
        for k in range(1, len(amps[0]) + 1):
            fk = k * f0
            bw = max(fk * (cents(spread) - 1), 0.4)
            lo, hi = np.searchsorted(f, (fk - 3.2 * bw, fk + 3.2 * bw))
            hi = max(hi, lo + 1)
            g = np.exp(-2 * ((f[lo:hi] - fk) / bw) ** 2)
            g /= g.sum() + 1e-12
            for i in range(2):
                power[i, lo:hi] += (amps[i][k - 1] * level) ** 2 * g
    mag = np.sqrt(power * 0.55) * m * 0.5
    th = r.uniform(0, TAU, len(f))
    wide = r.uniform(-1.05, 1.05, len(f)) * np.clip((f - 90) / 250, 0, 1)
    t = tt(n)
    mv = np.sin(np.pi * np.clip(t / max(dur * 1.15, 0.5), 0, 1)) ** 0.8 * 0.8 + 0.2                  # the filter breathes once a chord
    out = np.empty((2, n))
    core = np.zeros(n)                                                            # one steady voice per note, so the chord never thins out
    for note in notes:
        f0 = mtof(note)
        if kind == "choir":
            a = [_vowel_amps(f0, "u", 1.1), _vowel_amps(f0, "o", 1.05) * 0.9]
        else:
            fc = 380 + 1500 * bright
            a = [saw_amps(f0, fc * 0.55 + f0 * 0.5, 2, 7000), saw_amps(f0, fc + f0 * 0.6, 2, 7000)]
        ph = r.uniform(0, TAU, len(a[0]))
        core += (262 / f0) ** 0.22 * read_morph(np.array([table(x, ph) for x in a]), phase(f0, n, r.random()), mv)
    for ch in range(2):
        ph = np.exp(1j * (th + (wide if ch else -wide)))
        out[ch] = np.fft.irfft(mag[0] * ph, m)[:n] * (1 - mv) + np.fft.irfft(mag[1] * ph, m)[:n] * mv + 0.67 * core
    e = np.where(t < attack, 0.5 - 0.5 * np.cos(np.pi * np.minimum(t / attack, 1)), 1.0)
    e = e * np.exp(-np.maximum(t - dur, 0) / release) * np.clip((n - np.arange(n)) / ns(0.05), 0, 1)
    return out * e / np.sqrt(max(1, len(notes))) * (0.35 + 0.85 * vel)


# ------------------------------------------------------------------ drums (stereo, short)

def kick(vel=0.7, var=0, soft=True):
    r = rng("kk", var, soft)
    n = ns(0.45)
    y = thump(n, 125 if soft else 170, 49 if soft else 46, 0.028, 0.11 if soft else 0.15, 0.003, 1.3)
    y += 0.10 * burst(n, r, 0.006, 200, 1400)
    return np.stack([y, y]) * (0.35 + 0.85 * vel)


def stomp(vel=0.7, var=0):
    """Boot on a wooden deck."""
    r = rng("st", var)
    n = ns(0.5)
    j = r.uniform(0.97, 1.03)
    y = thump(n, 120 * j, 58 * j, 0.022, 0.085, 0.002, 1.5)
    y += modal(n, [(97 * j, 0.5, 0.26), (163 * j, 0.62, 0.20), (251 * j, 0.45, 0.13), (412 * j, 0.28, 0.08),
                   (690 * j, 0.13, 0.05)], 0.0015)
    y += 0.12 * burst(n, r, 0.010, 200, 2200) + 0.03 * burst(n, r, 0.05, 700, 3500)
    return np.stack([y, y]) * (0.35 + 0.85 * vel)


def brush_tap(vel=0.6, var=0):
    r = rng("bt", var)
    n = ns(0.32)
    j = r.uniform(0.98, 1.02)
    y = np.stack([burst(n, r, 0.045, 900, 6200, 0.003) + 0.4 * burst(n, r, 0.10, 2200, 6500, 0.008) for _ in range(2)])
    y = y * 0.45 + 0.30 * modal(n, [(186 * j, 1, 0.16), (287 * j, 0.5, 0.10)], 0.002)
    return y * (0.3 + 0.9 * vel)


def brush_swirl(dur, vel=0.5, var=0):
    """Brush dragged round the snare head for the given time."""
    r = rng("bw", var, round(dur, 3))
    n = ns(dur * 1.15)
    x = np.stack([noise(n, r, 1100, 5200) for _ in range(2)]) * 0.7 + 0.5 * noise(n, r, 700, 3800)
    e = env(n, [(0, 0), (dur * 0.38, 1.0), (dur * 0.62, 0.55), (dur * 1.13, 0)])
    return x * e * (1 + 0.18 * lfn(n, 30, r)) * (0.3 + 0.9 * vel) * 0.4


def hat(vel=0.5, var=0, open_=False):
    r = rng("ht", var, open_)
    n = ns(0.45 if open_ else 0.12)
    y = np.stack([burst(n, r, 0.11 if open_ else 0.020, 4200, 8200, 0.0012) for _ in range(2)])
    return y * (0.3 + 0.9 * vel) * 0.5


def shaker(vel=0.5, var=0):
    r = rng("sh", var)
    n = ns(0.16)
    e = env(n, [(0, 0), (0.028, 1), (0.05, 0.45), (0.13, 0), (0.16, 0)])
    return np.stack([noise(n, r, 3200, 7200) * e for _ in range(2)]) * (0.3 + 0.9 * vel) * 0.35


def tambourine(vel=0.5, var=0):
    r = rng("tb", var)
    n = ns(0.30)
    y = np.zeros((2, n))
    for ch in range(2):
        for d in (0, 0.011, 0.023):
            modes = [(f * r.uniform(0.97, 1.03), r.uniform(0.3, 1), r.uniform(0.05, 0.16))
                     for f in (3300, 4150, 4900, 5600, 6400, 7300)]
            add(y[ch], modal(n, modes, 0.001, r), d + r.uniform(0, 0.003), 0.16)
        y[ch] += 0.16 * burst(n, r, 0.03, 3500, 7500)
    return y * (0.3 + 0.9 * vel)


def clap(vel=0.6, var=0):
    """Several pairs of hands, not quite together."""
    r = rng("cp", var)
    n = ns(0.34)
    y = np.zeros((2, n))
    for i in range(5):
        fc = r.uniform(850, 1700)
        c = filt(burst(n, r, 0.011, 400, 5000), ("bp", fc, 1.1)) * 2.4
        y += add(np.zeros((2, n)), _pan(c, r.uniform(-0.7, 0.7)), r.uniform(0, 0.024), 0.55)
    return (y + 0.10 * burst(n, r, 0.05, 700, 3000)) * (0.3 + 0.9 * vel)


def woodblock(f=830.0, vel=0.6, var=0):
    r = rng("wb", var, round(f))
    n = ns(0.22)
    y = modal(n, [(f, 1, 0.10), (f * 1.51, 0.45, 0.06), (f * 2.42, 0.22, 0.035), (f * 0.5, 0.25, 0.07)], 0.0007)
    y += 0.25 * burst(n, r, 0.0018, 900, 5000)
    return np.stack([y, y]) * (0.3 + 0.9 * vel)


def rim(vel=0.5, var=0):
    r = rng("rm", var)
    n = ns(0.18)
    y = modal(n, [(410, 0.5, 0.07), (905, 1, 0.05), (1690, 0.5, 0.03), (2500, 0.18, 0.02)], 0.0006)
    y += 0.3 * burst(n, r, 0.0016, 900, 5000)
    return np.stack([y, y]) * (0.3 + 0.9 * vel)


def frame_drum(vel=0.7, var=0, f=92.0):
    """Bodhran-like: skin tone with a short rise in pitch when struck."""
    r = rng("fd", var, round(f))
    n = ns(0.8)
    t = tt(n)
    ph = phase(f * (1 + 0.22 * np.exp(-t / 0.02)))
    y = sum(a * np.exp(-t / tau) * sin1(ratio * ph) for ratio, a, tau in
            ((1, 1, 0.17), (1.59, 0.5, 0.11), (2.14, 0.32, 0.08), (2.65, 0.2, 0.06), (3.5, 0.1, 0.04)))
    y = y * perc(n, 0.0018, 5) + 0.35 * burst(n, r, 0.010, 200, 2400)
    return np.stack([y, y]) * (0.35 + 0.85 * vel)


def timpani(m, vel=0.7, var=0):
    f, r = mtof(m), rng("tp", m, var)
    n = ns(1.9)
    y = modal(n, [(f, 1.0, 1.9), (f * 1.504, 0.55, 1.5), (f * 1.742, 0.18, 0.8), (f * 2.0, 0.35, 1.1),
                  (f * 2.44, 0.18, 0.8), (f * 0.85, 0.3, 0.35)], 0.004)
    y += 0.35 * burst(n, r, 0.014, 80, 900)
    return np.stack([y, np.roll(y, 7)]) * (0.35 + 0.85 * vel)


def cymbal(vel=0.5, var=0, swell=0.0, tau=0.9):
    """Soft mallet cymbal; swell seconds of build-up first."""
    r = rng("cy", var, swell)
    n = ns(swell + tau * 4.5)
    e = env(n, [(0, 0), (swell, 1), (n / SR, 1)], "lin") ** 2 if swell else perc(n, 0.004, 99)
    e = e * np.exp(-np.maximum(tt(n) - swell, 0) / tau)
    out = np.zeros((2, n))
    for ch in range(2):
        x = noise(n, r, 2600, 7600)
        m = sum(r.uniform(0.3, 1) * sin1(f * tt(n) + r.random()) for f in r.uniform(1400, 7200, 26)) / 5
        out[ch] = (0.75 * x + 0.35 * m) * e
    return out * (0.3 + 0.9 * vel) * 0.4


# ------------------------------------------------------------------ matched loudness

def kweight(nfft):
    """Loudness weighting (power), close to ITU-R BS.1770."""
    return np.abs(response([("hs", 1500, 0.7, 4.0), ("hp", 38, 0.5)], nfft)) ** 2


def loudness(x):
    """K-weighted level of the loudest 300 ms, in dB."""
    x = np.atleast_2d(x)
    n = x.shape[-1]
    m = fast_len(n)
    y = np.fft.irfft(np.fft.rfft(x, m) * np.sqrt(kweight(m)), m)[..., :n]
    w = min(n, ns(0.3))
    c = np.cumsum(np.concatenate([[0], np.mean(y * y, axis=0)]))
    return 10 * np.log10(np.max(c[w:] - c[:-w]) / w + 1e-12)


INSTRUMENTS = {
    "epiano": epiano, "vibes": vibes, "marimba": marimba, "kalimba": kalimba, "celesta": celesta, "bass": bass,
    "accordion": accordion, "melodica": melodica, "brass": brass, "crew": crew,
}
_REF = {"bass": 40, "celesta": 74, "vibes": 69, "marimba": 66, "kalimba": 69, "brass": 55, "crew": 57}


@lru_cache(None)
def _ref_gain(name, extra):
    x = INSTRUMENTS[name](_REF.get(name, 64), 0.6, 0.6, 0, **dict(extra))
    return db(-20 - loudness(x))


@lru_cache(500)
def _play(name, m, dur, vel, var, extra):
    return (INSTRUMENTS[name](m, dur, vel, var, **dict(extra)) * _ref_gain(name, extra)).astype(np.float32)


def play(name, m, dur, vel=0.6, var=0, **extra):
    """A note at matched loudness (a medium note measures -20 dB). Cached, so treat the result as read-only."""
    return _play(name, m, round(dur, 3), round(vel, 2), var, tuple(sorted(extra.items())))
