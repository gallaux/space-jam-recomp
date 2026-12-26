"""Build the Space Jam recompilation: build.py PATH...
Each PATH is a disc image or a folder to search. The DOS version's ISO is required. If the Saturn or
PlayStation versions (CUE/BIN) are there too, the best of each is used automatically. Looney Tunes B-Ball (SNES, SFC) adds costumes. Nothing derived from the game leaves build/. With no PATH: rebuild from build/."""
import hashlib, os, runpy, shutil, subprocess, sys
here = os.path.dirname(os.path.abspath(__file__))
SJ_MD5 = "3a6d647d326dcf289ce30e919c4acbaf"

def script(path, *args): return subprocess.run([sys.executable, "-I", os.path.join(here, path), *args]).returncode == 0

images = []
for p in map(os.path.abspath, sys.argv[1:]):
    if os.path.isdir(p): images += [os.path.join(d, f) for d, _, fs in os.walk(p) for f in fs]
    elif os.path.exists(p): images.append(p)
    else: sys.exit("not found: " + p)
os.chdir(here)
is_dos = lambda p: p.lower().endswith(".iso") and b"SJ.EXE" in open(p, "rb").read(1 << 20)
dos = next((p for p in images if is_dos(p)), None)
if images and not dos: sys.exit("the DOS version's ISO is required and was not found")
if dos:
    print("DOS disc:", dos); 
    if not script("tools/iso.py", dos, "build/data"): sys.exit("cannot read the DOS disc")
    shutil.rmtree("build/saturn", ignore_errors=True)           # regenerated below when a Saturn disc is supplied
    for p in (p for p in images if p.lower().endswith(".cue")):
        if script("tools/saturn.py", p, "build/saturn"): print("Saturn disc:", p); break
    else: print("no Saturn disc")
    shutil.rmtree("build/psx", ignore_errors=True)
    for p in (p for p in images if p.lower().endswith(".cue")):
        if script("tools/psx.py", p, "build/psx"): print("PlayStation disc:", p); break
    else: print("no PlayStation disc")
    shutil.rmtree("build/snes", ignore_errors=True)
    for p in (p for p in images if p.lower().endswith((".sfc", ".smc"))):
        if script("tools/snes.py", p, "build/snes"): print("Costumes from:", p); break
    else: print("no Looney Tunes B-Ball")
exe = "build/data/SJ.EXE"
if not os.path.exists(exe): sys.exit(__doc__)
got = hashlib.md5(open(exe, "rb").read()).hexdigest()
if got != SJ_MD5: sys.exit(f"unknown SJ.EXE version ({got}): override addresses would not match")
os.makedirs("build/saves", exist_ok=True); os.makedirs("build/gen", exist_ok=True)
if os.path.exists("build/data/SJAM.ICO"): open("build/gen/icon.rc", "w").write('1 ICON "../data/SJAM.ICO"\n')
sys.path.insert(0, os.path.join(here, "tools"))
sys.argv = ["recomp.py", exe, "build/gen", "sj"]
runpy.run_path("tools/recomp.py", run_name="__main__")
if os.name == "nt": cmds = [["cmd", "/c", os.path.join(here, "build.bat")]]
else: cmds = [["cmake", "-S", ".", "-B", "build/out", "-DCMAKE_BUILD_TYPE=Release"], ["cmake", "--build", "build/out", "-j"]]
for c in cmds: subprocess.run(c, check=True)
