"""Puts several PNG pictures on one sheet. Usage: sheet.py out.png columns width in1.png in2.png@x,y,width,height ... (the part after @ cuts out a piece)"""
import sys, zlib, struct
import numpy as np

def read(path):
    d = open(path, 'rb').read()
    assert d[:8] == b'\x89PNG\r\n\x1a\n', path
    i, idat = 8, b''
    while i < len(d):
        n, t = struct.unpack('>I4s', d[i:i+8])
        c = d[i+8:i+8+n]
        if t == b'IHDR': w, h, bits, kind, _, _, lace = struct.unpack('>IIBBBBB', c)
        if t == b'IDAT': idat += c
        i += 12 + n
    assert bits == 8 and lace == 0
    ch = {0: 1, 2: 3, 4: 2, 6: 4}[kind]
    raw = np.frombuffer(zlib.decompress(idat), np.uint8).reshape(h, w * ch + 1)
    filt, rows = raw[:, 0], raw[:, 1:].astype(np.int32)
    out = np.zeros((h, w * ch), np.int32)
    prev = np.zeros(w * ch, np.int32)
    for y in range(h):
        r, f = rows[y], filt[y]
        if f == 0: cur = r.copy()
        elif f == 2: cur = (r + prev) & 255
        elif f == 1:
            cur = r.reshape(w, ch).cumsum(0).reshape(-1) & 255
        else:
            cur = np.zeros(w * ch, np.int32)
            rl, pl = r.tolist(), prev.tolist()
            o = [0] * (w * ch)
            if f == 3:
                for x in range(w * ch): o[x] = (rl[x] + (((o[x-ch] if x >= ch else 0) + pl[x]) >> 1)) & 255
            else:
                for x in range(w * ch):
                    a = o[x-ch] if x >= ch else 0
                    b = pl[x]
                    c = pl[x-ch] if x >= ch else 0
                    p = a + b - c
                    pa, pb, pc = abs(p-a), abs(p-b), abs(p-c)
                    o[x] = (rl[x] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
            cur = np.array(o, np.int32)
        out[y] = prev = cur
    im = out.reshape(h, w, ch).astype(np.uint8)
    return im[:, :, :3] if ch >= 3 else np.repeat(im[:, :, :1], 3, 2)

def shrink(im, w):
    h = round(im.shape[0] * w / im.shape[1])
    f = im.astype(np.float32)
    for axis, n in ((0, h), (1, w)):
        m = f.shape[axis]
        c = np.concatenate([np.zeros_like(np.take(f, [0], axis)), np.cumsum(f, axis, dtype=np.float64)], axis)
        e = np.linspace(0, m, n + 1)
        lo = np.floor(e).astype(int); fr = (e - lo).reshape([-1 if a == axis else 1 for a in range(3)])
        v = np.take(c, lo, axis) * (1 - fr) + np.take(c, np.minimum(lo + 1, m), axis) * fr
        f = np.diff(v, axis=axis) / (m / n)
    return np.clip(f + 0.5, 0, 255).astype(np.uint8)

def write(path, im):
    h, w, _ = im.shape
    raw = b''.join(b'\0' + im[y].tobytes() for y in range(h))
    def part(t, c): return struct.pack('>I', len(c)) + t + c + struct.pack('>I', zlib.crc32(t + c))
    open(path, 'wb').write(b'\x89PNG\r\n\x1a\n' + part(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + part(b'IDAT', zlib.compress(raw, 6)) + part(b'IEND', b''))

if __name__ == '__main__':
    out, cols, w = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
    from concurrent.futures import ProcessPoolExecutor
    ims = []
    for p in sys.argv[4:]:
        # picture.png@x,y,width,height takes only that part
        p, _, box = p.partition('@')
        im = read(p)
        if box:
            x, y, bw, bh = map(int, box.split(','))
            im = im[y:y + bh, x:x + bw]
        ims.append(shrink(im, w) if im.shape[1] > w else im)
    h = max(i.shape[0] for i in ims)
    rows = (len(ims) + cols - 1) // cols
    sheet = np.full((rows * (h + 6), cols * (w + 6), 3), 24, np.uint8)
    for k, im in enumerate(ims):
        y, x = divmod(k, cols)
        sheet[y*(h+6):y*(h+6)+im.shape[0], x*(w+6):x*(w+6)+w] = im
    write(out, sheet)
    print(out, sheet.shape)
