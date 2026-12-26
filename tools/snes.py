"""Costumes from Looney Tunes B-Ball (SNES, USA): snes.py ROM.sfc OUTDIR -> OUTDIR/COSTUMES. How they are kept in the ROM: docs/formats.md"""
import hashlib, os, struct, sys
SHA1 = "83affabb0d0c3d01bdb0969359df4570e457fb4e"
rom_, out = sys.argv[1], sys.argv[2]; b = open(rom_, "rb").read()
if len(b) % 1024 == 512: b = b[512:]                       # a copier's header
if hashlib.sha1(b).hexdigest() != SHA1: sys.exit("not the USA version of Looney Tunes B-Ball")
word = lambda o: b[o] | b[o + 1] << 8
at = lambda a: (a >> 16 & 0x7f) * 0x8000 + (a & 0x7fff)
ANIMS, CHUNKS, MOVES = 0xb8000, 0x8bcd, range(-36, 88)

def unpack(a):
    """Written from the last byte to the first."""
    o = at(a); n = word(o); o += 3; r = bytearray()
    while len(r) < n:
        c = b[o]
        if c & 128:
            back = (c << 8 | b[o + 1]) & 0x7ff; o += 2
            for _ in range((c >> 3 & 15) + 3): r.append(r[-back - 1])
        elif c & 64: k = (c & 63) + 1; r += b[o + 1:o + 1 + k][::-1]; o += 1 + k
        elif c & 32: r.append(r[-(c & 31) - 1]); o += 1
        elif c & 31: r += bytes([b[o + 1]]) * ((c & 31) + 2); o += 2
        else: sys.exit("unexpected end")
    return bytes(r[::-1])
def pixels(d): return [[sum((d[(y * 2 + (p & 1) + (p >> 1) * 16)] >> (7 - x) & 1) << p for p in range(4)) for x in range(8)] for y in range(8)]
def colours(d): return bytes((w >> s & 31) * 255 // 31 for (w,) in struct.iter_unpack("<H", d) for s in (0, 5, 10))
tiles = {}
def tile(t):
    if t in tiles: return tiles[t]
    e = CHUNKS + 4 * (t >> 8); o = at(word(e) | b[e + 2] << 16); size = b[e + 3]
    if size & 128: d = b[o + (t & 255) * 32:][:32]
    else:                                                  # which of the 32 bytes are not 0, then those
        o += (t & 255) * size; q = o + 4; d = bytearray(32)
        for i in range(32):
            if b[o + i // 8] >> (7 - i % 8) & 1: d[i] = b[q]; q += 1
    tiles[t] = pixels(d) if t else [[0] * 8] * 8
    return tiles[t]
def moves(who, k):
    o = ANIMS + word(ANIMS + who * 0xf8 + 2 * k) - 0x8000; r = []
    while b[o] != 0xff and len(r) < 64: r.append((b[o] & 0x3f | 0x80) << 16 | word(o + 1)); o += 3
    return r
def pose(a):
    """rows of numbers, or None. Pieces of 16 x 16, then of 8 x 8; the first one lies on top"""
    o = at(a); n, big = b[o], b[o + 1]; o += 3; parts = []
    if not 0 < n <= 60 or big > n: return None
    for k in range(n):
        yb, xb = b[o], b[o + 1]; o += 2; x = (xb & 63) - (xb & 64); y = (yb & 127) - 99
        if k >= big and xb & 127 == 0x3f: break            # where the ball is
        if k < big: q = [tile(word(o + 2 * i)) for i in range(4)]; o += 8; t = [l + r for l, r in zip(q[0], q[1])] + [l + r for l, r in zip(q[2], q[3])]
        else: t = tile(word(o)); o += 2
        if xb & 128: t = [r[::-1] for r in t]
        parts.append((x, y, t[::-1] if yb & 128 else t))
    if not parts: return None
    x0 = min(p[0] for p in parts); y0 = min(p[1] for p in parts); w = max(p[0] + len(p[2][0]) for p in parts) - x0; h = max(p[1] + len(p[2]) for p in parts) - y0
    im = [[0] * w for _ in range(h)]
    for x, y, t in reversed(parts):
        for j, r in enumerate(t):
            for i, c in enumerate(r):
                if c: im[y - y0 + j][x - x0 + i] = c
    return im if any(map(any, im)) else None
def no_shadow(im):                                         # the shadow is dots that touch nothing
    h, w = len(im), len(im[0]); on = lambda x, y: 0 <= x < w and 0 <= y < h and im[y][x]
    return [[c if c and (on(x - 1, y) or on(x + 1, y) or on(x, y - 1) or on(x, y + 1)) else 0 for x, c in enumerate(r)] for y, r in enumerate(im)]
def packed(im): return struct.pack("<HH", len(im[0]), len(im)) + b"".join(map(bytes, im))

kits = unpack(0x87f827); r = []
for who in range(7):
    seen, poses = set(), []
    for k in MOVES:
        for a in moves(who + 1, k):
            if a in seen: continue
            try: im = pose(a)
            except IndexError: im = None
            if im: seen.add(a); poses.append(packed(no_shadow(im)))
    r.append(colours(kits[who * 128:][:32]) + struct.pack("<H", len(poses)) + b"".join(poses) + packed(pose(moves(who + 1, 81)[0])))
os.makedirs(out, exist_ok=True); open(os.path.join(out, "COSTUMES"), "wb").write(b"BBALL3" + b"".join(r))
