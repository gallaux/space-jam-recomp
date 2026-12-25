"""Extract a Saturn CUE/BIN: saturn.py DISC.cue OUTDIR  ->  OUTDIR/data/* and OUTDIR/music/trackNN.wav (stereo, 44.1 kHz)"""
import os, re, struct, sys, wave
cue, out = sys.argv[1], sys.argv[2]
tracks, mode, name = [], None, None
for line in open(cue, encoding="latin-1"):
    w = line.split()
    if not w: continue
    if w[0] == "FILE":
        if name: sys.exit("CUE sheets with several BIN files are not supported yet")
        name = re.search(r'"(.*)"', line).group(1)
    elif w[0] == "TRACK": num, mode = int(w[1]), w[2]
    elif w[0] == "INDEX" and w[1] == "01":
        m, s, f = map(int, w[2].split(":")); tracks.append((num, mode, (m * 60 + s) * 75 + f))
folder = os.path.dirname(os.path.abspath(cue))
path = next((os.path.join(folder, x) for x in os.listdir(folder) if x.lower() == os.path.basename(name).lower()), None)
if not path or not tracks or not tracks[0][1].startswith("MODE1/2352"): sys.exit("unsupported CUE sheet")
f = open(path, "rb"); total = os.path.getsize(path) // 2352
def sec(l, n):
    r = []
    for k in range(n): f.seek((l + k) * 2352 + 16); r.append(f.read(2048))
    return b"".join(r)
if b"T-8125H" not in sec(0, 1)[:256]: sys.exit("not the Saturn version of the game (product T-8125H)")
def walk(l, n, d_out):
    d = sec(l, (n + 2047) // 2048); i = 0; count = 0
    while i < n:
        k = d[i]
        if not k: i = (i // 2048 + 1) * 2048; continue
        e, s = struct.unpack_from("<I", d, i + 2)[0], struct.unpack_from("<I", d, i + 10)[0]; nm = d[i + 33:i + 33 + d[i + 32]]
        if nm not in (b"\0", b"\1") and not d[i + 25] & 2:
            nm = nm.decode("ascii").split(";")[0].rstrip(".")
            if any(c in nm for c in "/\\:") or not nm or nm.startswith("."): sys.exit("bad name " + nm)
            if e < tracks[1][2] if len(tracks) > 1 else True:      # skip entries that point at the audio tracks
                with open(os.path.join(d_out, nm), "wb") as o: o.write(sec(e, (s + 2047) // 2048)[:s])
                count += 1
        i += k
    return count
os.makedirs(out + "/data", exist_ok=True); os.makedirs(out + "/music", exist_ok=True)
r = sec(16, 1)[156:190]
n = walk(struct.unpack_from("<I", r, 2)[0], struct.unpack_from("<I", r, 10)[0], out + "/data")
audio = [t for t in tracks if t[1] == "AUDIO"]
# Common dumps of this disc mark every audio track after the first 150 sectors (2 s) late: the marks count the first track's
# pregap, which is not in the file. Shift them back when the sound agrees: silence just before the new place, none at the old.
def quiet(l, n): f.seek(l * 2352); return max(map(abs, memoryview(f.read(n * 2352)).cast("h")), default=0) < 4
if len(audio) > 2 and sum(quiet(t[2] - 153, 3) for t in audio[1:]) == len(audio) - 1 and not any(quiet(t[2] - 3, 3) for t in audio[2:4]):
    audio = audio[:1] + [(n_, m_, s_ - 150) for n_, m_, s_ in audio[1:]]
for k, (num, _, start) in enumerate(audio):
    end = audio[k + 1][2] if k + 1 < len(audio) else total
    f.seek(start * 2352); pcm = f.read((end - start) * 2352)
    with wave.open(f"{out}/music/track{num:02d}.wav", "wb") as o: o.setparams((2, 2, 44100, 0, "NONE", "")); o.writeframes(pcm)
print(f"Saturn: {n} files, {len(audio)} audio tracks")

# The controllers, AAAAAADK: six pictures, 1P to 6P. Packed pictures are strips of 4 x 3 blocks out of a shared book of blocks.
# Block book: 16-bit words, lowest bit first. Strips: 32-bit words, lowest bit first. Kept as width, height, then red green
# blue alpha; alpha 254 = the flat colour of the tag, which becomes the player's.
def pads(b):
    u16 = lambda o: struct.unpack_from(">H", b, o)[0]; u32 = lambda o: struct.unpack_from(">I", b, o)[0]
    p = b.find(b"SPAL"); pal = [0] + [u16(p + 8 + 2 * i) for i in range(min(255, u16(p + 4)))]; r = b""; o = 0
    for _ in range(4):
        o = b.find(b"SIMG", o + 1); e, t = u32(o + 12), u32(o + 16)
        if o < 0 or u16(o + 8) & 7 != 5: return None
        w, h = b[e] + 7 & ~7, b[e + 1]; sizes = b[t + 15], b[t + 16], b[t + 17]; at = t + 24 + (u32(e + 4) & 0xffffff); a = at & ~3; d = b[a:a + 4096]; d += bytes(-len(d) % 4)
        v = int.from_bytes(b"".join(d[i:i + 4][::-1] for i in range(0, len(d), 4)), "little") >> 8 * (at & 3); pic = bytearray(w * h)
        def bits(n):
            nonlocal v
            x = v & (1 << n) - 1; v >>= n; return x
        down = bits(1); strips = bits(6) + 1; ns = bits(3) + 1; nr = bits(2) + 4
        for k in range(strips):
            skip = bits(ns)
            for j in range(bits(nr)):
                if bits(1): i = bits(sizes[0])
                elif bits(1): i = bits(sizes[1]) + (1 << sizes[0])
                else: i = bits(sizes[2]) + (1 << sizes[0]) + (1 << sizes[1])
                y, x = (skip + 3 * j, 4 * k) if down else (3 * k, skip + 4 * j)
                for q in range(12):
                    Y, X = y + q // 4, x + q % 4
                    if Y < h and X < w: pic[Y * w + X] = b[t + 24 + (12 * i + q ^ 1)]
        flat = max(set(pic[w * y + x] for y in range(4, h - 4) for x in (1, 2)), key=lambda c: pic.count(c) if c else -1)
        r += struct.pack("<HH", w, h) + b"".join(bytes(((pal[c] & 31) * 255 // 31, (pal[c] >> 5 & 31) * 255 // 31, (pal[c] >> 10 & 31) * 255 // 31, 254 if c == flat else 255)) if c else bytes(4) for c in pic)
    return r
os.makedirs(out + "/pic", exist_ok=True)
try: q = pads(open(out + "/data/AAAAAADK", "rb").read())
except (OSError, IndexError, struct.error): q = None
if q: open(out + "/pic/PADS", "wb").write(q)

# Small pictures of the menus and mini-games, all sets of runtime/sprites.inc, unpacked (see runtime/sprites.c for the file made).
def unpacked(b, o, books):
    u16 = lambda o: struct.unpack_from(">H", b, o)[0]; u32 = lambda o: struct.unpack_from(">I", b, o)[0]; w, h, flags, size = struct.unpack_from(">4H", b, o + 4); deep = {2: 5, 3: 6, 4: 7, 5: 8}.get(flags & 7)
    if not deep:                                                # plain, 4 or 8 bits
        W = w + 7 & ~7; q = b[o + 12:o + 12 + size]
        if flags >> 11 & 7 < 2: q = bytes(x for c in q for x in (c >> 4, c & 15))
        return (W, h, q[:W * h]) if len(q) >= W * h else (0, 0, b"")
    e, t = u32(o + 12), u32(o + 16)
    if t not in books:
        n = u16(t + 20); d = b[t + 24:t + 24 + (n * 12 * deep + 15) // 16 * 2]; v = int.from_bytes(b"".join(d[i:i + 2][::-1] for i in range(0, len(d), 2)), "little")
        d = v.to_bytes(len(d) + 8, "little"); m = (1 << deep) - 1
        books[t] = bytes(int.from_bytes(d[i * deep >> 3:(i * deep >> 3) + 2], "little") >> (i * deep & 7) & m for i in range(n * 12))
    book = books[t]; w, h = b[e] + 7 & ~7, b[e + 1]; s1, s2, s3 = b[t + 15], b[t + 16], b[t + 17]; a = t + 24 + (u32(e + 4) & 0xffffff); d = b[a & ~3:(a & ~3) + 8192]; d += bytes(-len(d) % 4)
    d = b"".join(d[i:i + 4][::-1] for i in range(0, len(d), 4)) + bytes(8); at = 8 * (a & 3); W = w + 8; pic = bytearray(W * (h + 8))
    def bits(n):
        nonlocal at
        x = int.from_bytes(d[at >> 3:(at >> 3) + 4], "little") >> (at & 7) & (1 << n) - 1; at += n; return x
    down = bits(1); strips = bits(6) + 1; ns = bits(3) + 1; nr = bits(2) + 4
    for k in range(strips):
        skip = bits(ns)
        for j in range(bits(nr)):
            i = bits(s1) if bits(1) else bits(s2) + (1 << s1) if bits(1) else bits(s3) + (1 << s1) + (1 << s2)
            y, x = (skip + 3 * j, 4 * k) if down else (3 * k, skip + 4 * j)
            for r in range(3):
                if y + r < h + 8 and x + 4 <= W: pic[(y + r) * W + x:(y + r) * W + x + 4] = book[12 * i + 4 * r:12 * i + 4 * r + 4]
    return w, h, b"".join(bytes(pic[y * W:y * W + w]) for y in range(h))
def small_pictures():
    inc = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../runtime/sprites.inc")).read(); r = b""
    for name in sorted(set(re.findall(r'"([A-Z]{2})"', inc))):
        b = open(out + "/data/AAAAAA" + name, "rb").read(); o = 0; pals = []; pics = []; books = {}; sizes = []
        while (o := b.find(b"SPAL", o)) >= 0:
            n = struct.unpack_from(">H", b, o + 4)[0]; o += 4
            if 0 < n <= 256 and o + 4 + 2 * n <= len(b): sizes.append(n); c = (0,) + struct.unpack_from(f">{min(n, 255)}H", b, o + 4); pals.append(b"".join(bytes(((x & 31) * 255 // 31, (x >> 5 & 31) * 255 // 31, (x >> 10 & 31) * 255 // 31)) for x in c + (0,) * (256 - len(c))))
        if name == "KD":                                        # this version's Bupkus is pink; purple, as in the others and in the film
            def purple(r, g, b): return (min(255, b * 113 // 100), g, r) if r > b > g + 8 else (r, g, b)
            pals = [b"".join(bytes(purple(*p[i:i + 3])) for i in range(0, 768, 3)) for p in pals]
        o = 0
        while (o := b.find(b"SIMG", o)) >= 0: pics.append(unpacked(b, o, books)); o += 4
        most = max(sizes, default=0); pics = [(w, h, bytes(c if c <= most else 0 for c in p)) for w, h, p in pics]      # colours the palette does not have: the DOS pixel stays
        r += name.encode() + struct.pack("<HH", len(pals), len(pics)) + b"".join(pals) + b"".join(struct.pack("<HH", w, h) + p for w, h, p in pics)
    return r
try: q = small_pictures()
except (OSError, IndexError, struct.error) as e: q = None; print("not found: small pictures", e)
if q: open(out + "/pic/SPRITES", "wb").write(q)
