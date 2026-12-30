"""Measures everything in wav/ and flags what breaks the sound rules.

python check.py                        table for all files
python check.py cast title_theme       only these
python check.py --sheet out.png a b c  spectrogram contact sheet of short files
python check.py --view out.png name    overview of one track: spectrogram, level, notes per second, pitch classes
"""
import glob
import sys

from make_music import TRACKS, new_song
from make_sfx import SFX
from synth import *

LOOPS = {n for n, (_, o) in SFX.items() if o["loop"]} | {n for n in TRACKS if n != "finale"}
QUIET = {"chunk_pop", "step_1", "step_2", "step_3", "ui_hover", "reel_loop"}


def dbv(x):
    return 20 * np.log10(max(x, 1e-9))


def tonal_time(x):
    """Longest time (s) that a steady peak above 2.5 kHz dominates the sound."""
    w, h = 2048, 1024
    if len(x) < w:
        return 0.0
    fr = np.lib.stride_tricks.sliding_window_view(x, w)[::h] * np.hanning(w)
    p = np.abs(np.fft.rfft(fr, axis=1)) ** 2
    f = np.fft.rfftfreq(w, 1 / SR)
    tot = p.sum(axis=1)
    hi = p[:, f > 2500]
    k = hi.argmax(axis=1)
    peak = np.array([row[max(0, j - 2):j + 3].sum() for row, j in zip(hi, k)])
    on = (peak > 0.25 * tot) & (tot > tot.max() * 1e-3)
    best = run = 0
    for a in on:
        run = run + 1 if a else 0
        best = max(best, run)
    return best * h / SR


def loop_jump(x):
    """Largest step across the loop point against ordinary steps nearby: (ratio to the 99.5th percentile, kink ratio)."""
    k = ns(0.25)
    j = np.concatenate([x[-k:], x[:k]])
    d, d2 = np.abs(np.diff(j)), np.abs(np.diff(j, 2))
    return d[k - 1] / (np.percentile(d, 99.5) + 1e-6), d2[k - 2:k].max() / (np.percentile(d2, 99.5) + 1e-6)


def seam_flux(x):
    """High-frequency energy in a short frame over the loop point against the same frame elsewhere (dB)."""
    w = 512
    j = np.concatenate([x[-ns(0.3):], x[:ns(0.3)]])
    c = ns(0.3)

    def hf(a):
        s = np.abs(np.fft.rfft(a * np.hanning(w))) ** 2
        return s[np.fft.rfftfreq(w, 1 / SR) > 6000].sum() + 1e-12
    here = hf(j[c - w // 2:c + w // 2])
    rest = [hf(j[i:i + w]) for i in range(0, len(j) - w, w // 2) if abs(i + w // 2 - c) > w]
    return 10 * np.log10(here / np.percentile(rest, 90))


def measure(name):
    x, sr, bits = read_wav(os.path.join(OUT, name + ".wav"))
    ch, n = x.shape
    m = x.mean(axis=0)
    music = name in TRACKS
    loop = name in LOOPS
    spec = sum(np.abs(np.fft.rfft(c, fast_len(n))) ** 2 for c in x)
    f = np.fft.rfftfreq(fast_len(n), 1 / SR)
    r = dict(name=name, len=n / sr, ch=ch, peak=dbv(np.abs(x).max()), rms=dbv(rms(x)), dc=max(abs(c.mean()) for c in x),
             cen=(spec * f).sum() / spec.sum(), hi=spec[f > 10000].sum() / spec.sum(), loop=loop, flags=[])
    fl = r["flags"]
    if sr != 48000 or bits != 16:
        fl.append("format")
    if ch != (2 if music else 1):
        fl.append("channels")
    if r["dc"] > 3e-4:
        fl.append("DC")
    if r["hi"] > 0.01:
        fl.append("bright>10k")
    if tonal_time(m) > 0.35:
        fl.append("tone>2.5k %.2fs" % tonal_time(m))
    if loop:
        r["jump"], r["kink"] = [max(v) for v in zip(*(loop_jump(c) for c in x))]
        r["seam"] = max(seam_flux(c) for c in x)
        if r["jump"] > 1.0 or r["kink"] > 1.5:
            fl.append("loop jump")
        if r["seam"] > 6:
            fl.append("loop seam")
        if np.abs(x[:, 0]).max() > 0.01:
            fl.append("tick at first play")
    else:
        ends = max(np.abs(x[:, 0]).max(), np.abs(x[:, -1]).max())
        if ends > 0.0015:
            fl.append("click at end")
    if music:
        if not -20.3 <= r["rms"] <= -17.7:
            fl.append("music rms")
        if r["peak"] > -3.0:
            fl.append("music peak")
    elif name in QUIET:
        if r["peak"] > -11.5:
            fl.append("too loud for a repeated sound")
    elif not loop and not -6.05 <= r["peak"] <= -1.95:
        fl.append("peak")
    return r


def table_out(names):
    print("%-15s %7s %2s %6s %6s %8s %6s %7s  %s" % ("file", "sec", "ch", "peak", "rms", "dc", "centr", ">10k", "loop jump/kink/seam   flags"))
    bad = 0
    for n in names:
        r = measure(n)
        lp = "%4.2f %4.2f %5.1f dB" % (r["jump"], r["kink"], r["seam"]) if r["loop"] else ""
        print("%-15s %7.2f %2d %6.1f %6.1f %8.5f %6.0f %6.3f%%  %-20s %s" % (
            n, r["len"], r["ch"], r["peak"], r["rms"], r["dc"], r["cen"], 100 * r["hi"], lp, ", ".join(r["flags"])))
        bad += bool(r["flags"])
    print("%d files, %d flagged" % (len(names), bad))


# ------------------------------------------------------------------ pictures

GLYPH = {  # 3x5 pixels, one digit per row
    "A": "25755", "B": "65656", "C": "34443", "D": "65556", "E": "74647", "F": "74644", "G": "34553", "H": "55755", "I": "72227",
    "J": "11152", "K": "55655", "L": "44447", "M": "57755", "N": "65555", "O": "25552", "P": "65644", "Q": "25563", "R": "65655",
    "S": "34216", "T": "72222", "U": "55557", "V": "55552", "W": "55775", "X": "55255", "Y": "55222", "Z": "71247", "0": "75557",
    "1": "26227", "2": "71747", "3": "71717", "4": "55711", "5": "74717", "6": "74757", "7": "71122", "8": "75757", "9": "75717",
    "_": "00007", "-": "00700", "#": "57575", ".": "00002", ":": "02020", " ": "00000"}


def text(img, s, x, y, col=(255, 255, 255), k=2):
    for c in s.upper():
        for j, row in enumerate(GLYPH.get(c, "00000")):
            for i in range(3):
                if int(row) >> (2 - i) & 1:
                    img[y + j * k:y + (j + 1) * k, x + i * k:x + (i + 1) * k] = col
        x += 4 * k


def heat(v):
    """0..1 to a dark-to-cream ramp."""
    v = np.clip(v, 0, 1)[..., None]
    stops = np.array([[14, 20, 48], [40, 60, 110], [44, 140, 132], [233, 168, 32], [255, 245, 215]], float)
    p = v * 4
    i = np.minimum(p.astype(int), 3)[..., 0]
    return (stops[i] * (1 - (p - i[..., None])) + stops[i + 1] * (p - i[..., None])).astype(np.uint8)


def spectrogram(x, w, h, lo=40.0, hi=16000.0, floor=-70.0, win=2048):
    """Log-frequency picture (h, w) in 0..1, 0 dB = loudest cell."""
    x = np.pad(x, win // 2)
    at = np.linspace(0, len(x) - win, w).astype(int)
    fr = np.stack([x[a:a + win] for a in at]) * np.hanning(win)
    p = np.abs(np.fft.rfft(fr, 4 * win, axis=1)) ** 2
    edges = np.geomspace(lo, hi, h + 1) / (SR / (4 * win))
    c = np.concatenate([np.zeros((w, 1)), np.cumsum(p, axis=1)], axis=1)
    a = edges[:-1].astype(int)
    b = np.maximum(edges[1:].astype(int), a + 1)
    v = ((c[:, b] - c[:, a]) / (b - a)).T[::-1]
    d = 10 * np.log10(v / v.max() + 1e-12)
    return 1 - d / floor


def sheet(path, names):
    cols, cw, chh = 4, 330, 210
    rows = -(-len(names) // cols)
    img = np.full((rows * chh, cols * cw, 3), 24, np.uint8)
    for k, n in enumerate(names):
        x = read_wav(os.path.join(OUT, n + ".wav"))[0].mean(axis=0)
        r, c = divmod(k, cols)
        y0, x0 = r * chh + 16, c * cw + 4
        w, h = cw - 8, 130
        img[y0:y0 + h, x0:x0 + w] = heat(spectrogram(x, w, h, win=1024 if len(x) > 6000 else 512))
        for fq in (100, 1000, 10000):
            yy = y0 + int(h * (1 - np.log(fq / 40) / np.log(16000 / 40)))
            img[yy, x0:x0 + w:4] = (120, 120, 120)
        env_ = np.array([np.abs(s).max() for s in np.array_split(x, w)])
        for i, e in enumerate(env_):
            q = int(28 * e / env_.max())
            img[y0 + h + 32 - q:y0 + h + 32 + q + 1, x0 + i] = (246, 233, 207)
        text(img, "%s %.2fS" % (n, len(x) / SR), x0, r * chh + 3)
    write_png(path, img)


def view(path, name):
    x = read_wav(os.path.join(OUT, name + ".wav"))[0]
    m = x.mean(axis=0)
    w, dur = 1500, len(m) / SR
    img = np.full((760, w + 60, 3), 24, np.uint8)
    img[16:376, 50:50 + w] = heat(spectrogram(m, w, 360, 40, 12000, -75, 8192))
    for fq in (100, 200, 500, 1000, 2000, 5000, 10000):
        yy = 16 + int(360 * (1 - np.log(fq / 40) / np.log(12000 / 40)))
        img[yy, 50:50 + w:6] = (150, 150, 150)
        text(img, "%d" % fq, 2, yy - 5)
    parts = np.array_split(m, w)                                                 # level: peak and rms, -48..0 dB
    for i, p in enumerate(parts):
        for v, col in ((np.abs(p).max(), (80, 100, 150)), (rms(p), (233, 168, 32))):
            q = int(np.clip((dbv(v) + 48) / 48, 0, 1) * 110)
            img[500 - q:500, 50 + i] = col
    win = 8192                                                                   # pitch classes
    at = np.linspace(0, len(m) - win, w).astype(int)
    p = np.abs(np.fft.rfft(np.stack([m[a:a + win] for a in at]) * np.hanning(win), axis=1)) ** 2
    f = np.fft.rfftfreq(win, 1 / SR)
    use = (f > 110) & (f < 2000)
    pc = np.round(69 + 12 * np.log2(f[use] / 440)).astype(int) % 12
    ch = np.stack([p[:, use][:, pc == k].sum(axis=1) for k in range(12)])
    ch = np.sqrt(ch / (ch.max(axis=0) + 1e-12))
    for k in range(12):
        img[520 + (11 - k) * 18:520 + (11 - k) * 18 + 17, 50:50 + w] = heat(ch[k])[None]
        text(img, ("C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B")[k], 20, 524 + (11 - k) * 18)
    if name in TRACKS:
        song = new_song(name)
        for b in range(1, song.bars + 2, 8):
            i = min(50 + int(w * song.t(song.b(b)) / dur), 49 + w)
            img[8:740, i] = (232, 83, 63)
            text(img, "%d" % b, min(i + 4, 24 + w), 744)
    text(img, "%s %.1fS" % (name, dur), 60, 2)
    write_png(path, img)


if __name__ == "__main__":
    a = sys.argv[1:]
    if a and a[0] == "--sheet":
        sheet(a[1], a[2:])
    elif a and a[0] == "--view":
        view(a[1], a[2])
    else:
        want = list(SFX) + list(TRACKS)
        have = {os.path.splitext(os.path.basename(p))[0] for p in glob.glob(os.path.join(OUT, "*.wav"))}
        for n in sorted(have - set(want)):
            print("unexpected file:", n)
        if not a:
            for n in want:
                if n not in have:
                    print("missing file:", n)
        table_out([n for n in (a or want) if n in have])
