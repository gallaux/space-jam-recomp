"""Fail if anything outside build/ could be content of the game: a file from the disc, generated code, or a type of file that
does not belong here. check_clean.py [--no-disc]

--no-disc: without comparing with the disc, where there is none (CI)
"""

from __future__ import annotations

import hashlib
import sys
from collections.abc import Iterator
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DISC = ROOT / "build/data"
NOT_OURS = {ROOT / "build", ROOT / "toolchain", ROOT / "recompdata", ROOT / "deps", ROOT / ".git"}
ENDINGS = {
    ".yml",
    ".py",
    ".c",
    ".cpp",
    ".asm",
    ".inc",
    ".h",
    ".md",
    ".txt",
    ".toml",
    ".bat",
    ".sh",
    ".manifest",
    ".DoubleTroubleRecomp",
}
NAMES = {"LICENSE", "COMMIT", ".gitignore", ".gitattributes", ".clang-format", "expected.json", "recomplauncher.json"}
IMAGES = ROOT / "docs/images"
DRAWN = {IMAGES / "banner.png", ROOT / "packaging/icon.png"}  # for this project, with nothing from the game
GENERATED = "int fz = 0; (void)fz;"  # in every function of a translation


def md5(path: Path) -> str:
    return hashlib.md5(path.read_bytes()).hexdigest()


def our_files(folder: Path = ROOT) -> Iterator[Path]:
    for path in sorted(folder.iterdir()):
        if path.is_file():
            yield path
        elif path not in NOT_OURS and path.name not in ("__pycache__", ".ruff_cache"):
            yield from our_files(path)


def problem(path: Path, disc: dict[str, str]) -> str | None:
    if from_disc := disc.get(md5(path)):
        return f"identical to {from_disc} of the disc"
    if path in DRAWN or (path.suffix == ".jpg" and path.parent == IMAGES):
        return None
    if path.suffix not in ENDINGS and path.name not in NAMES:
        return "unexpected type of file"
    if path.suffix in (".c", ".h") and GENERATED in path.read_text(encoding="utf-8"):
        return "looks like a translation of the game"
    return None


def main() -> None:
    disc = {md5(p): p.name for p in DISC.rglob("*") if p.is_file()}
    if not disc and "--no-disc" not in sys.argv:
        sys.exit("build/data is missing: build once first, so that files can be compared with the disc (or --no-disc)")
    files = list(our_files())
    problems = [f"{p.relative_to(ROOT)}: {what}" for p in files if (what := problem(p, disc))]
    print("\n".join(problems) or f"clean: {len(files)} files, none from the game")
    sys.exit(bool(problems))


if __name__ == "__main__":
    main()
