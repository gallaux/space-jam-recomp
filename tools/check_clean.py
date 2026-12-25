"""Fail if anything outside build/ could be game content (--no-disc: without comparing with the disc, for CI): a file from the disc, generated code, or an unexpected type."""
import hashlib, os, sys
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ALLOWED = {".yml", ".py", ".c", ".cpp", ".asm", ".inc", "LICENSE", "COMMIT", ".h", ".md", ".txt", ".bat", ".sh", ".gitignore", ".gitattributes", ".DoubleTroubleRecomp"}
md5 = lambda p: hashlib.md5(open(p, "rb").read()).hexdigest()
data = os.path.join(root, "build", "data")
disc = {md5(os.path.join(d, f)): f for d, _, fs in os.walk(data) for f in fs}
if not disc and "--no-disc" not in sys.argv: sys.exit("build/data is missing: build once first, so files can be compared with the disc (or --no-disc)")
bad, n = [], 0
for d, ds, fs in os.walk(root):
    ds[:] = [x for x in ds if x not in (".git", "deps", "__pycache__") and os.path.join(d, x) != os.path.join(root, "build")]
    for f in fs:
        p = os.path.join(d, f); r = os.path.relpath(p, root); n += 1
        ext = os.path.splitext(f)[1] or f
        if md5(p) in disc: bad.append(f"{r}: identical to disc file {disc[md5(p)]}")
        elif ext not in ALLOWED and not (ext == ".jpg" and r.replace(os.sep, "/").startswith("docs/images/")): bad.append(f"{r}: unexpected file type")
        elif ext in (".c", ".h") and "int fz = 0; (void)fz;" in open(p, encoding="utf-8").read(): bad.append(f"{r}: looks like generated game code")
print("\n".join(bad) or f"clean: {n} files, none from the game"); sys.exit(bool(bad))
