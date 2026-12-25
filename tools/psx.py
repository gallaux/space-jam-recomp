"""Extract the PlayStation version: psx.py DISC.cue OUTDIR -> OUTDIR/data/... ; videos and streamed audio (.STR, .IXA) keep whole
2336-byte sectors, because picture, sound and channel numbers live in the sector headers. Track 2 -> OUTDIR/track02.wav"""
import os, re, struct, sys, wave
cue, out = sys.argv[1], sys.argv[2]; folder = os.path.dirname(os.path.abspath(cue))
files = re.findall(r'FILE\s+"(.*?)"', open(cue, encoding="latin-1").read()); have = {x.lower(): os.path.join(folder, x) for x in os.listdir(folder)}
paths = [have.get(os.path.basename(x).lower()) for x in files]
if not paths or None in paths: sys.exit("track files missing")
f = open(paths[0], "rb")
if os.path.getsize(paths[0]) % 2352 or f.read(12) != b"\0" + b"\xff" * 10 + b"\0": sys.exit("not a raw disc image")
def sec(l, n, whole=False):
    o, s = (16, 2336) if whole else (24, 2048); r = []
    for k in range(n): f.seek((l + k) * 2352 + o); r.append(f.read(s))
    return b"".join(r)
v = sec(16, 1)
if v[1:6] != b"CD001" or b"PLAYSTATION" not in v[:128] or b"SPACE_JAM" not in v[40:72]: sys.exit("not the PlayStation version of the game")
count = 0
def walk(l, n, path):
    global count
    d = sec(l, (n + 2047) // 2048); i = 0
    while i < n:
        k = d[i]
        if not k: i = (i // 2048 + 1) * 2048; continue
        e, s = struct.unpack_from("<I", d, i + 2)[0], struct.unpack_from("<I", d, i + 10)[0]; nm = d[i + 33:i + 33 + d[i + 32]]
        if nm not in (b"\0", b"\1"):
            nm = nm.decode("ascii").split(";")[0].rstrip(".")
            if any(c in nm for c in "/\\:") or not nm or nm.startswith("."): sys.exit("bad name " + nm)
            t = os.path.join(path, nm)
            if d[i + 25] & 2: walk(e, s, t)
            elif nm != "1KHZTONE.WAV":                          # the CD audio track seen through the file system
                os.makedirs(path, exist_ok=True); whole = nm.endswith((".STR", ".IXA")); q = sec(e, (s + 2047) // 2048, whole)
                open(t, "wb").write(q if whole else q[:s]); count += 1
        i += k
r = v[156:190]; walk(struct.unpack_from("<I", r, 2)[0], struct.unpack_from("<I", r, 10)[0], os.path.join(out, "data"))
if len(paths) > 1:
    pcm = open(paths[1], "rb").read()[150 * 2352:]
    with wave.open(os.path.join(out, "track02.wav"), "wb") as o: o.setparams((2, 2, 44100, 0, "NONE", "")); o.writeframes(pcm)

# Screens are kept as shuffled 16 x 16 tiles: NAME.TIM in video memory, tile map (BGD) and tile positions (CEL) in NAME.MET.
# Put them together as raw big-endian 15-bit pictures of 320 x 240, like the Saturn's; bit 15 set where the picture is opaque.
from array import array
def screen(met, tims, want):
    vram = array("H", bytes(1024 * 512 * 2))
    for t in tims:
        b = open(t, "rb").read(); p = 8
        if b[:4] != b"\x10\0\0\0" or b[4] & 15 != 2: return None                                   # only 15-bit pictures
        _, x, y, w, h = struct.unpack_from("<I4H", b, p)
        if x + w > 1024 or y + h > 512: return None
        for r in range(h): vram[(y + r) * 1024 + x:(y + r) * 1024 + x + w] = array("H", b[p + 12 + r * w * 2:p + 12 + (r + 1) * w * 2])
    b = open(met, "rb").read(); p = 4; e = {}
    for _ in range(struct.unpack_from("<I", b)[0]):
        z = b.index(b"\0", p); n = b[p:z].decode("latin-1").upper(); p += len(n) + 4 & ~3; e[n] = struct.unpack_from("<I", b, p)[0]; p += 8
    m, c = e[want + ".BGD"], e[want + ".CEL"]
    if b[m + 16:m + 20] != b"\x14\x0f\x10\x10": return None                                       # 20 x 15 tiles of 16 x 16
    o = array("H", bytes(320 * 240 * 2))
    for k in range(300):
        i = struct.unpack_from("<H", b, m + 20 + 2 * k)[0]
        if i == 0xffff: continue
        u, v, _, _, page = struct.unpack_from("<BBHHH", b, c + 20 + 8 * i); s = ((page >> 4 & 1) * 256 + v) * 1024 + (page & 15) * 64 + u
        for r in range(16): d = (k // 20 * 16 + r) * 320 + k % 20 * 16; o[d:d + 16] = vram[s + r * 1024:s + r * 1024 + 16]
    o = array("H", (q | 0x8000 if q else 0 for q in o)); o.byteswap()
    return o.tobytes()
os.makedirs(os.path.join(out, "pic"), exist_ok=True); B = os.path.join(out, "data", "MATT", "FLUFF", "BGS"); made = 0
W = [(n, n, n) for n in "STAND STARLOSS STARWIN TOONLOSS TOONWIN PLCONT FINAL LCK1STAT LCK2STAT TRP1STAT TSN WELCOME".split()]
W += [(n + "LEAD", n + "LEAD" + s, n + "LEAD" + s) for n in ("LK1", "LK2", "LO", "SAM", "SP") for s in "LR"] + [("TRLEAD", "MTROPHY" + s, "MTROPHY" + s) for s in "LR"]
for met, tim, name in W:
    q = screen(os.path.join(B, met + ".MET"), [os.path.join(B, tim + ".TIM")], name)
    if q: open(os.path.join(out, "pic", name), "wb").write(q); made += 1
for met, tim, want, name in (("JUDD/SHOOTOUT/SHOOTOUT", "JUDD/SHOOTOUT/SHOOTBG", "SHOOTBG", "SHOOT"),):
    try: q = screen(os.path.join(out, "data", met + ".MET"), [os.path.join(out, "data", tim + ".TIM")], want)
    except (OSError, KeyError, struct.error) as e: q = None; print("not found:", name, e)
    if q: open(os.path.join(out, "pic", name), "wb").write(q); made += 1
def locker():                                                    # 448 x 320: larger than the screen, it scrolls
    b = open(os.path.join(out, "data", "MATT/LOCKER/LOCKERBG.MET"), "rb").read(); t = open(os.path.join(out, "data", "MATT/LOCKER/LOCKER.TIM"), "rb").read(); p = 4; e = {}
    for _ in range(struct.unpack_from("<I", b)[0]):
        z = b.index(b"\0", p); n = b[p:z].decode("latin-1").upper(); p += len(n) + 4 & ~3; e[n] = struct.unpack_from("<I", b, p)[0]; p += 8
    m, c = e["LOCKERBK.BGD"], e["LOCKER.CEL"]; _, x, y, w, h = struct.unpack_from("<I4H", t, 8)
    if b[m + 16:m + 20] != b"\x1c\x14\x10\x10" or t[4] & 15 != 2 or x + w > 1024 or y + h > 512: return None
    v = array("H", bytes(1024 * 512 * 2)); o = array("H", bytes(448 * 320 * 2))
    for r in range(h): v[(y + r) * 1024 + x:(y + r) * 1024 + x + w] = array("H", t[20 + r * w * 2:20 + (r + 1) * w * 2])
    for k in range(560):
        i = struct.unpack_from("<H", b, m + 20 + 2 * k)[0]
        if i == 0xffff: continue
        X, Y, _, _, page = struct.unpack_from("<BBHHH", b, c + 20 + 8 * i); s = ((page >> 4 & 1) * 256 + Y) * 1024 + (page & 15) * 64 + X
        for r in range(16): d = (k // 28 * 16 + r) * 448 + k % 28 * 16; o[d:d + 16] = v[s + r * 1024:s + r * 1024 + 16]
    o.byteswap(); return o.tobytes()
try: q = locker()
except (OSError, KeyError, ValueError, struct.error) as e: q = None; print("not found: LOCKER", e)
if q: open(os.path.join(out, "pic", "LOCKER"), "wb").write(q); made += 1
# The controller of the team selection, HUFS/CONTRL.HUF: 4 x 4 blocks shared by three sizes. Per size: which places of the grid
# are used (one bit each, whole 32-bit words), then the block of each. Kept as width, height, then red green blue alpha;
# alpha 254 = the outline, which has the player's colour.
def pads(path):
    b = open(path, "rb").read(); _, blocks, _, colours, _, count, _ = struct.unpack_from("<7H", b); at = 24 + 4 * count
    pal = struct.unpack_from(f"<{colours}H", b, at); r = b""
    for k in range(2):
        o = struct.unpack_from("<I", b, 24 + 4 * k)[0]; w, _, h, _, _, _, n = struct.unpack_from("<4BHHI", b, o + 4); cw, ch = (w + 3) // 4, (h + 3) // 4
        if n != cw * ch: return None
        used = o + 16; q = used + (n + 31) // 32 * 4; pic = bytearray(cw * ch * 64)
        for i in range(n):
            if not b[used + i // 8] >> i % 8 & 1: continue
            t = blocks + 16 * struct.unpack_from("<H", b, q)[0]; q += 2
            for j in range(16):
                c = b[t + j]
                if c: v = pal[c]; d = ((i // cw * 4 + j // 4) * cw * 4 + i % cw * 4 + j % 4) * 4; pic[d:d + 4] = bytes(((v & 31) * 255 // 31, (v >> 5 & 31) * 255 // 31, (v >> 10 & 31) * 255 // 31, 254 if c >= OUTLINE else 255))
        r += struct.pack("<HH", cw * 4, ch * 4) + pic
    return r
OUTLINE = 116
q = pads(os.path.join(out, "data", "MATT", "FLUFF", "HUFS", "CONTRL.HUF"))
if q: open(os.path.join(out, "pic", "PADS"), "wb").write(q)
# The lettering of its menus: the 6 button texts of HUFS/BUTTEXT.HUF, then the letters 32 to 127 of FFONTH (yellow) and FFONT (orange).
# A font is a 16-bit TIM and a table: letter, width, height, x, y. Kept as width, height, then red green blue alpha.
def letters(d):
    col = lambda v: bytes(((v & 31) * 255 // 31, (v >> 5 & 31) * 255 // 31, (v >> 10 & 31) * 255 // 31, 255 if v else 0)); r = b""
    b = open(os.path.join(d, "FLUFF", "HUFS", "BUTTEXT.HUF"), "rb").read(); _, blocks, _, colours, _, count, _ = struct.unpack_from("<7H", b); at = 24 + 4 * count
    pal = struct.unpack_from(f"<{colours}H", b, at)
    if count != 6: return None
    for k in range(6):
        o = struct.unpack_from("<I", b, 24 + 4 * k)[0]; w, _, h, _, _, _, n = struct.unpack_from("<4BHHI", b, o + 4); cw, ch = (w + 3) // 4, (h + 3) // 4
        if n != cw * ch: cw, ch = (w + 4) // 4, (h + 4) // 4
        if n != cw * ch: return None
        used = o + 16; q = used + (n + 31) // 32 * 4; pic = bytearray(n * 64)
        for i in range(n):
            if not b[used + i // 8] >> i % 8 & 1: continue
            t = blocks + 16 * struct.unpack_from("<H", b, q)[0]; q += 2
            for j in range(16):
                if b[t + j]: e = ((i // cw * 4 + j // 4) * cw * 4 + i % cw * 4 + j % 4) * 4; pic[e:e + 4] = col(pal[b[t + j]] | 0x8000)
        r += struct.pack("<HH", cw * 4, ch * 4) + pic
    for name in ("FFONTH", "FFONT"):
        b = open(os.path.join(d, "FONT", name + ".TIM"), "rb").read(); t = open(os.path.join(d, "FONT", name + ".BIN"), "rb").read()
        _, _, W, H = struct.unpack_from("<4H", b, 12); v = struct.unpack_from(f"<{W * H}H", b, 20); at = {}
        for i in range(0, len(t) - 9, 10): c, w, h, x, y = struct.unpack_from("<5H", t, i); at[c] = (w, h, x, y)
        for c in range(32, 128): w, h, x, y = at.get(c, (0, 0, 0, 0)); r += struct.pack("<HH", w, h) + b"".join(col(v[(y + j) * W + x + i]) for j in range(h) for i in range(w))
    return r
try: q = letters(os.path.join(out, "data", "MATT"))
except (OSError, struct.error, IndexError) as e: q = None; print("not found: LETTERS", e)
if q: open(os.path.join(out, "pic", "LETTERS"), "wb").write(q)
print(f"PlayStation: {count} files, {made} screens")
