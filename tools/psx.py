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
W = [(n, n, n) for n in "STAND STARLOSS STARWIN TOONLOSS TOONWIN PLCONT FINAL GAMESTND LCK1STAT LCK2STAT TRP1STAT TSN WELCOME TITLE0 TITLE".split()]
W += [(n + "LEAD", n + "LEAD" + s, n + "LEAD" + s) for n in ("LK1", "LK2", "LO", "SAM", "SP") for s in "LR"] + [("TRLEAD", "MTROPHY" + s, "MTROPHY" + s) for s in "LR"]
for met, tim, name in W:
    q = screen(os.path.join(B, met + ".MET"), [os.path.join(B, tim + ".TIM")], name)
    if q: open(os.path.join(out, "pic", name), "wb").write(q); made += 1
for met, tim, want, name in (("JUDD/SHOOTOUT/SHOOTOUT", "JUDD/SHOOTOUT/SHOOTBG", "SHOOTBG", "SHOOT"), ("MATT/FLUFF/PLAYER/METAFILE", "JUDD/FLUFF/SELECTBG", "SELECTBG", "SELECTBG"),
                             ("TOM/LOAD", "TOM/MISC/LOAD", "LOAD", "LOADING"), ("JUDD/TROPHY/TROPHYBG", "JUDD/TROPHY/TROPHYBG", "TROPHYBG", "TROPHYBG")):
    try: q = screen(os.path.join(out, "data", met + (".MET" if os.path.exists(os.path.join(out, "data", met + ".MET")) else ".BIN")), [os.path.join(out, "data", tim + ".TIM")], want)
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

# Poses of the player selection that only this version has with their shadow, in the form of saturn.py's SPRITES. Packed .HUF, see docs/formats.md.
def packed(b, numbers=None):                                        # .HUF of kind 2: blocks of 8 x 8, a table of 4-bit steps
    table, runs, colours, _, count, ncol, _, mask, value = struct.unpack_from("<9h", b, 2); numbers = range(count) if numbers is None else numbers
    if b[0] != 2 or count <= max(numbers) or not 0 < ncol <= 256: raise ValueError("kind")
    pics = []
    for k in numbers:
        o = struct.unpack_from("<I", b, b[1] + 4 * k)[0]; w = b[o + 4] + 1; n, base = struct.unpack_from("<Ii", b, o + 12); cw = w // 8; ch = (n + cw - 1) // cw; q = o + 20 + (n + 31) // 32 * 4; pic = bytearray(cw * ch * 64)
        for i in range(n):
            if not b[o + 20 + i // 8] >> i % 8 & 1: continue
            a = struct.unpack_from("<H", b, q)[0]; q += 2
            if a == 0xffff: a = struct.unpack_from("<I", b, q)[0]; q += 4
            else: a = base + 2 * a
            px = []; state = 0; v = value
            while len(px) < 64:
                for x in (b[a] >> 4, b[a] & 15):
                    e = struct.unpack_from("<I", b, table + (state // 4 + x) * 4)[0]; state = e & 0xffff; run = runs + (e >> 16)
                    for j in range(b[run], 0, -1): v = v + b[run + j] & mask; px.append(v)
                a += 1
            for j in range(8): at = (i // cw * 8 + j) * cw * 8 + i % cw * 8; pic[at:at + 8] = bytes(px[8 * j:8 * j + 8])
        pics.append(struct.pack("<HH", cw * 8, ch * 8) + bytes(pic))
    return struct.unpack_from(f"<{ncol}H", b, colours), pics
def rgb(c): return bytes(x * 255 // 31 for x in (c & 31, c >> 5 & 31, c >> 10 & 31))
def group(tag, pal, pics): return tag + struct.pack("<HH", 1, len(pics)) + b"".join(map(rgb, pal)) + bytes(768 - 3 * len(pal)) + b"".join(pics)
def poses(d):
    r = b""
    for name, tag, numbers in (("BBINTRO", b"bb", range(81, 91)), ("FHINTRO", b"fh", [51]), ("SVINTRO", b"sv", [62])): r += group(tag, *packed(open(os.path.join(d, name + ".HUF"), "rb").read(), numbers))
    return r
# The furniture of Daffy's trophy room, in the same form; which piece is which of the DOS version's: runtime/sprites.inc.
def entries(b):
    p = 4; e = {}
    for _ in range(struct.unpack_from("<I", b)[0]): z = b.index(b"\0", p); n = b[p:z].decode("latin-1").upper(); p += len(n) + 4 & ~3; e[n] = struct.unpack_from("<I", b, p)[0]; p += 8
    return e
def grid(cw, ch, blocks):                                         # blocks of 4 x 4, None = empty
    pic = bytearray(cw * ch * 16)
    for i, k in enumerate(blocks):
        if k:
            for j in range(4): at = (i // cw * 4 + j) * cw * 4 + i % cw * 4; pic[at:at + 4] = k[4 * j:4 * j + 4]
    return struct.pack("<HH", cw * 4, ch * 4) + bytes(pic)
def plain(b):                                                     # .HUF of kind 0: blocks as they are
    first, _, ncol, _, count = struct.unpack_from("<5H", b, 2); pics = []
    for o in struct.unpack_from(f"<{count}I", b, 24):
        w, _, h, _, _, _, n = struct.unpack_from("<4BHHI", b, o + 4); cw, ch = (w + 3) // 4, (h + 3) // 4
        if cw * ch != n: cw, ch = (w + 4) // 4, (h + 4) // 4
        if cw * ch != n: raise ValueError("size")
        q = o + 16 + (n + 31) // 32 * 4; k = []
        for i in range(n):
            if b[o + 16 + i // 8] >> i % 8 & 1: a = first + 16 * struct.unpack_from("<H", b, q)[0]; q += 2; k.append(b[a:a + 16])
            else: k.append(None)
        pics.append(grid(cw, ch, k))
    return struct.unpack_from(f"<{ncol}H", b, 24 + 4 * count), pics
def book(b):                                                      # .LOS: blocks from a book, of 16, 32 or 64 colours
    _, blocks, colours, ncol, _, count, _, kind = struct.unpack_from("<8H", b); size = [bin(x).count("1") for x in struct.unpack_from("<4I", b, 40)]; base = struct.unpack_from("<4I", b, 56); pics = []
    def block(i):
        if kind == 0: return bytes(x for c in b[blocks + 8 * i:blocks + 8 * i + 8] for x in (c & 15, c >> 4))
        if kind == 1: a = blocks + 20 * (i // 2); h = struct.unpack_from("<I", b, a)[0]; h = h if i & 1 else h << 4; a += 4 + 8 * (i & 1); up = [h >> r & 0x10101010 for r in range(4)]
        else: a = blocks + 12 * i; h = struct.unpack_from("<I", b, a)[0]; a += 4; up = [x & 0x30303030 for x in (h << 4, h << 2, h, h >> 2)]
        w = struct.unpack_from("<2I", b, a); return struct.pack("<4I", *((w[r // 2] >> 4 * (r & 1) & 0x0f0f0f0f) | up[r] for r in range(4)))
    for o in struct.unpack_from(f"<{count}I", b, 72):
        _, _, w, _, h, _, _, _, n = struct.unpack_from("<hh4BHHH", b, o); cw, ch = (w + 4) // 4, (h + 4) // 4; k = []
        if cw * ch != n: pics.append(bytes(4)); continue
        v = int.from_bytes(b[o + 14:o + 22 + 2 * n], "little")
        for _ in range(n):
            if not v & 1: v >>= 1; k.append(None); continue
            c = v >> 1 & 3; v >>= 3; k.append(block(base[c] + (v & (1 << size[c]) - 1))); v >>= size[c]
        pics.append(grid(cw, ch, k))
    return struct.unpack_from(f"<{ncol}H", b, colours), pics
FIXED = (("COUCHBG", b"a0"), ("CHARMBG", b"a1"), ("RTABLEBG", b"a2"), ("LCHAIRBG", b"a3"), ("RCHAIRBG", b"a4"), ("CHRARMBG", b"a5"))
LOOSE = (("T_BAG", b"tg"), ("WINSHADE", b"ws"), ("LAMPTILT", b"lt"), ("COUCHCSN", b"cc"), ("LCHRCSN", b"lc"), ("RCHRCSN", b"rc"), ("FIRE", b"fi"), ("PNDULEM", b"pn"), ("DRESSER", b"dr"),
         ("LTROPHY", b"lp"), ("RTROPHY", b"rp"), ("TANKBL", b"tb"), ("TANKNC", b"tn"), ("SCRBRD1", b"sb"))
def furniture(d):
    b = open(os.path.join(d, "TROPHY.MET"), "rb").read(); e = entries(b); r = b""
    for name, tag in LOOSE: o = b[e[name + ".LOS"] + 12:]; r += group(tag, *{0: plain, 2: packed}.get(o[0], book)(o))
    b = open(os.path.join(d, "TROPHYBG.MET"), "rb").read(); t = open(os.path.join(d, "TROPHYBG.TIM"), "rb").read(); e = entries(b); c = e["TROPHYBG.CEL"]
    _, x, y, w, h = struct.unpack_from("<I4H", t, 8); v = array("H", bytes(1024 * 512 * 2))
    for k in range(h): v[(y + k) * 1024 + x:(y + k) * 1024 + x + w] = array("H", t[20 + k * w * 2:20 + (k + 1) * w * 2])
    for name, tag in FIXED:                                        # each fills the screen, and is empty but for the piece
        o = [0] * 76800
        for k in range(300):
            i = struct.unpack_from("<H", b, e[name + ".BGD"] + 20 + 2 * k)[0]
            if i == 0xffff: continue
            X, Y, _, _, page = struct.unpack_from("<BBHHH", b, c + 20 + 8 * (i & 0x3fff)); s = ((page >> 4 & 1) * 256 + Y) * 1024 + (page & 15) * 64 + X
            for j in range(16): at = (k // 20 * 16 + j) * 320 + k % 20 * 16; o[at:at + 16] = v[s + j * 1024:s + j * 1024 + 16]
        on = [i for i, p in enumerate(o) if p]; x0, x1, y0, y1 = min(i % 320 for i in on), max(i % 320 for i in on) + 1, on[0] // 320, on[-1] // 320 + 1
        pal = [0] + sorted(set(o) - {0}); n = {p: i for i, p in enumerate(pal)}
        if len(pal) > 256: raise ValueError("colours")
        r += group(tag, pal, [struct.pack("<HH", x1 - x0, y1 - y0) + bytes(n[o[y * 320 + x]] for y in range(y0, y1) for x in range(x0, x1))])
    return r
# What is drawn in a match besides the players (TOM/GAME.BIN), and the pieces of the locker room.
MATCH = (("CARDS", b"ca"), ("TURBOBAR", b"tu"), ("TRON", b"tr"), ("GUN", b"gu"), ("GUNNUMS", b"gn"), ("MSGS", b"ms"), ("BALL", b"ba"), ("MARVIN", b"mv"))
LOCKER = (("LOCKER/DOORS", b"do"), ("META/FRIDGE", b"fr"), ("META/BACROSS", b"bx"), ("META/BDOWN", b"bd"), ("META/STEAM", b"st"), ("META/GRAB", b"gr"), ("META/CRUSH", b"cr"), ("META/BOMB", b"bm"), ("META/FOOTBALL", b"ft"),
          ("META/DUCK", b"du"), ("META/BBALL", b"bk"), ("META/SOCCER", b"sc"), ("META/CARROT", b"ct"), ("META/ANVIL", b"an"), ("META/FROG", b"fg"), ("FLUFF/HUFS/POINTER", b"pt"))
LOCKER2 = (("SHOWER", b"s1"), ("SHOWER2", b"s2"), ("SHOWER3", b"s3"), ("BOXING", b"bo"), ("CLOSED", b"cl"))
def edge(c): r, g, b = c & 31, c >> 5 & 31, c >> 10 & 31; return b < 12 and (g > 27 and r < 10 or r > 27 and g < 4)
def outside(p, pal):                                              # one portrait has its own black for number 0, and pure black, which is see-through there, around it
    clear = [k for k, c in enumerate(pal) if not c & 0x7fff]
    if not clear or not pal[0] & 0x7fff: return p
    w, h = struct.unpack_from("<HH", p); q = bytearray(p[4:]); dark = {0, *clear}; gone = set(); todo = [i for y in range(h) for i in (y * w, y * w + w - 1)] + [i for x in range(w) for i in (x, (h - 1) * w + x)]
    while todo:
        i = todo.pop()
        if i in gone or q[i] not in dark: continue
        gone.add(i); todo += [j for j, ok in ((i - 1, i % w), (i + 1, i % w < w - 1), (i - w, i >= w), (i + w, i < w * h - w)) if ok]
    return p[:4] + bytes(0 if i in gone else c or clear[0] for i, c in enumerate(q))
def pieces(d):
    r = b""; b = open(os.path.join(d, "TOM/GAME.BIN"), "rb").read(); e = entries(b); m = open(os.path.join(d, "MATT/LOCKER2/L1ART.BIN"), "rb").read(); f = entries(m)
    for name, tag, o in [(n, t, b[e[n + ".HUF"] + 12:]) for n, t in MATCH] + [(n, t, open(os.path.join(d, "MATT", n + ".HUF"), "rb").read()) for n, t in LOCKER] + [(n, t, m[f[n + ".HUF"] + 12:]) for n, t in LOCKER2]:
        pal, pics = {0: plain, 2: packed}.get(o[0], book)(o); pal = list(pal)
        if tag == b"ba":                                            # three of the ball have white and green dots around them
            t = bytes(0 if k and k < len(pal) and (pal[k] & 0x7fff == 0x7fff or pal[k] >> 5 & 31 > pal[k] & 31) else k for k in range(256)); pics = [p[:4] + p[4:].translate(t) if 12 <= k <= 14 else p for k, p in enumerate(pics)]
        if tag == b"gr": pal = [0x001a if c & 31 == 31 and 4 < c >> 5 & 31 < 8 and 10 < c >> 10 & 31 < 14 else c for c in pal]      # the edge of his fur is pink in two pictures, red in the others
        r += group(tag, pal, pics)
    b = open(os.path.join(d, "MATT/FLUFF/BGS/TITLE0.MET"), "rb").read(); e = entries(b)              # the main menu: frames and buttons
    for name, tag in (("PANELS", b"mp"), ("BUTTEXTN", b"mb")): o = b[e[name + ".HUF"] + 12:]; r += group(tag, *{0: plain, 2: packed}.get(o[0], book)(o))
    b = open(os.path.join(d, "MATT/FLUFF/PLAYER/METAFILE.BIN"), "rb").read(); e = entries(b)          # the player selection: stats board and portraits, in the order of runtime/board.inc
    for k, name in enumerate(sorted(n for n in e if n.endswith(".LOS"))):
        o = b[e[name] + 12:]; pal, pics = {0: plain, 2: packed}.get(o[0], book)(o); r += group(b"q" + bytes([97 + k]), pal, [outside(p, pal) for p in pics])
    for k in range(3, 10):                                          # Space Race ships only this version has; the thick line around them, green or red, is not shown in the race
        pal, pics = plain(open(os.path.join(d, f"JOHN/SPACE/SHIP{k}.LOS"), "rb").read()); t = bytes(0 if i < len(pal) and edge(pal[i]) else i for i in range(256))
        r += group(b"h%d" % k, pal, [p[:4] + p[4:].translate(t) for p in pics])
    return r
try: q = poses(os.path.join(out, "data", "JUDD", "FLUFF"))
except (OSError, ValueError, struct.error, IndexError) as e: q = None; print("not found: player poses", e)
try: q = (q or b"") + furniture(os.path.join(out, "data", "JUDD", "TROPHY"))
except (OSError, KeyError, ValueError, struct.error, IndexError) as e: print("not found: trophy room furniture", e)
try: q = (q or b"") + pieces(os.path.join(out, "data"))
except (OSError, KeyError, ValueError, struct.error, IndexError) as e: print("not found: match and locker room pieces", e)
if q: open(os.path.join(out, "pic", "SPRITES"), "wb").write(q)
print(f"PlayStation: {count} files, {made} screens")
