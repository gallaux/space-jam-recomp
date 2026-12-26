"""Copy the built game with everything it needs into one folder, to run it on another PC of yours: package.py FOLDER
It holds the contents of your own discs: for your own computers only, never to be shared."""
import os, shutil, sys
if len(sys.argv) != 2: sys.exit(__doc__)
here = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "build"); out = sys.argv[1]
if os.path.exists(out) and os.listdir(out) and not os.path.exists(os.path.join(out, "SpaceJam.exe")): sys.exit(out + " is not empty")
os.makedirs(out, exist_ok=True)
for name in ("SpaceJam.exe", "SDL2.dll", "librashader.dll", "shaders", "data", "saturn", "psx", "snes"):
    a, b = os.path.join(here, name), os.path.join(out, name)
    if os.path.isdir(a): shutil.copytree(a, b, dirs_exist_ok=True)
    elif os.path.exists(a): shutil.copy2(a, b)
open(os.path.join(out, "Play, PC version only.cmd"), "w", newline="\r\n").write('@start "" "%~dp0SpaceJam.exe" --dos-only\n')
size = sum(os.path.getsize(os.path.join(d, f)) for d, _, fs in os.walk(out) for f in fs)
print(f"{out}: {size / 1e6:.0f} MB")
