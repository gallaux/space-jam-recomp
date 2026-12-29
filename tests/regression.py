"""Play scripted games without a window and compare everything with what is expected.

    python tests/regression.py [NAME ...] [--record] [--jobs N]

Each scenario ends with checksums: of the game itself (its screen, and which sounds it plays), of the pictures shown
and of the sound heard. The first must never change: online play depends on it. The others change when something is
improved on purpose: look or listen, then use --record.

Needs a build (build/out/sj_headless) and the discs it was made from. Nothing of the game is kept here: the
expected values are numbers, in expected.json.
"""

from __future__ import annotations

import argparse
import json
import os
import re
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass, field
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BUILD = ROOT / "build"
EXPECTED = Path(__file__).with_name("expected.json")
TIME_LIMIT = 300  # seconds for one scenario

# PC scancodes
ESC, ENTER, CTRL, SPACE = "01", "1c", "1d", "39"
UP, DOWN, LEFT, RIGHT = "e048", "e050", "e04b", "e04d"
# what a controller holds (runtime/input.h)
PAD_LEFT, PAD_RIGHT, PAD_A = "4", "8", "40"


def press(key: str, *frames: int, hold: int = 6) -> list[str]:
    return [f"{frame}:{key}:{hold}" for frame in frames]


def pad(player: int, bits: str, *frames: int, hold: int = 6) -> list[str]:
    return [f"p{player}:{frame}:{bits}:{hold}" for frame in frames]


# From the first video to a match that Play Game starts.
TO_MATCH = press(ENTER, 1100, 1900) + press(RIGHT, 2300) + press(ENTER, *range(2600, 4700, 250), 4900, 5200, 5500)
FOUR_PADS = (
    ["pads:f"]
    + press(ENTER, 1100, 3950)
    + pad(1, PAD_RIGHT, 4400)
    + pad(2, PAD_LEFT, 4400)
    + pad(3, PAD_RIGHT, 4420)
    + pad(4, PAD_LEFT, 4420)
    + press(ENTER, 4700)
    + [p for frame in range(4900, 9300, 160) for i in range(4) for p in pad(i + 1, PAD_A, frame + 40 * i)]
)
TO_TOURNAMENT = press(ENTER, 1100) + press(RIGHT, 1900, 1940) + press(ENTER, 2000)
RUN_AND_SHOOT = [p for frame in range(4300, 7000, 70) for p in press(LEFT, frame, hold=55) + press(CTRL, frame + 30)]
MINIGAME = (
    press(ENTER, 1100, 1900)
    + press(RIGHT, 2300)
    + press(ENTER, *range(2600, 5700, 100))
    + press(RIGHT, *range(3000, 6400, 90), hold=50)
)


@dataclass
class Scenario:
    frames: int
    script: list[str]
    options: list[str] = field(default_factory=list)
    every: int = 0  # pictures: one in this many frames, 0 = none
    same_game_as: str = ""  # the option must not change the game


BEST = ["--better", str(BUILD), "--wide"]
SCENARIOS = {
    # the game as it was
    "match": Scenario(9000, TO_MATCH),
    "four players": Scenario(9400, FOUR_PADS),
    "running and shooting": Scenario(7000, TO_MATCH + RUN_AND_SHOOT),
    "tournament": Scenario(12000, TO_TOURNAMENT + press(ENTER, *range(2400, 12000, 200)), ["--win"]),
    # everything on: other pictures, the same game
    "match, improved": Scenario(9000, TO_MATCH, BEST, 60, "match"),
    "match, costumes": Scenario(
        7000, TO_MATCH + RUN_AND_SHOOT, [*BEST, "--costumes", "--outlines"], 60, "running and shooting"
    ),
    "four players, PlayStation controllers": Scenario(5400, FOUR_PADS, [*BEST, "--ps-pads", "--letters"], 20),
    "four players, Saturn controllers": Scenario(5400, FOUR_PADS, [*BEST, "--sat-pads", "--solid"], 20),
    "widescreen without the other discs": Scenario(
        7000, TO_MATCH + RUN_AND_SHOOT, ["--wide", "--soft"], 60, "running and shooting"
    ),
    "pause": Scenario(6400, TO_MATCH + press(ESC, 6000, 6200), BEST, 20),
    "tournament, improved": Scenario(
        12000, TO_TOURNAMENT + press(ENTER, *range(2400, 12000, 200)), [*BEST, "--win"], 60, "tournament"
    ),
    # nobody but player 1, who only ever confirms: to the first game of a tournament
    "tournament, keyboards alone": Scenario(
        3800, ["pads:c", "keyed:c", *TO_TOURNAMENT, *press(ENTER, *range(2300, 3400, 120))], BEST, 20
    ),
    "tournament, controller alone": Scenario(
        3800,
        ["pads:1"] + pad(1, PAD_A, 1100, 2000, *range(2300, 3400, 120)) + pad(1, PAD_RIGHT, 1900, 1940),
        BEST,
        20,
    ),
    "tournament film": Scenario(
        5150, TO_TOURNAMENT + press(ENTER, *range(2300, 3100, 120)), [*BEST, "--film", "--rewind", "12"], 20
    ),
    "credits": Scenario(28600, TO_TOURNAMENT + press(ENTER, *range(2400, 21400, 200)), [*BEST, "--win"], 150),
    # going back and running again, all the time
    "match, rewound": Scenario(9000, TO_MATCH, [*BEST, "--rewind", "12"], 0, "match"),
    "four players, rewound": Scenario(9400, FOUR_PADS, ["--rewind", "12"], 0, "four players"),
}
SCENARIOS["Space Race after a quarter"] = Scenario(
    9400,
    TO_MATCH + press(RIGHT, 7060, 7120, 7180) + press(ENTER, 7400, 7700, 8000) + press(ESC, 8900) + press(ENTER, 9100),
    [*BEST, "--poke", "6000:138748:100"],  # the quarter's last seconds
    60,
)
SCENARIOS |= {f"mini-game {n}": Scenario(5000, MINIGAME, [*BEST, "--mini", str(n)], 60) for n in range(1, 7)}

RESULT = re.compile(
    r"exit code (?P<code>-?\d+), .* speed (?P<speed>\d+) %, "
    r".* sound (?P<sound>\w{8}), pictures (?P<pictures>\w{8}), checksum (?P<game>\w{8})"
)


def program() -> Path:
    if chosen := os.environ.get("SJ_HEADLESS"):  # another compiler's (tools/compile.py)
        return Path(chosen).resolve()
    for name in ("sj_headless.exe", "sj_headless"):
        if (BUILD / "out" / name).exists():
            return BUILD / "out" / name
    sys.exit("build/out/sj_headless is missing: build first")


def run(exe: Path, scenario: Scenario) -> dict[str, str]:
    with tempfile.TemporaryDirectory() as saves:
        args = [exe, BUILD / "data", saves, saves, scenario.frames, scenario.every, "--hash"]
        done = subprocess.run(
            [*map(str, args), *scenario.options, *scenario.script],
            capture_output=True,
            text=True,
            errors="replace",
            timeout=TIME_LIMIT,
        )
    found = RESULT.search(done.stderr)
    if not found or found["code"] != "0":
        return {"error": done.stderr[-400:].strip() or f"exit code {done.returncode}"}
    if not 98 <= int(found["speed"]) <= 102:
        return {"error": f"it runs at {found['speed']} % of the game's speed"}
    return {what: found[what] for what in ("game", "sound", *(["pictures"] if scenario.every else []))}


def problems(name: str, result: dict[str, str], expected: dict[str, dict[str, str]]) -> list[str]:
    if "error" in result:
        return [result["error"]]
    if name not in expected:
        return ["nothing to compare with: look at it, then --record"]
    return [
        f"{what} {result[what]}, expected {expected[name].get(what)}"
        for what in result
        if result[what] != expected[name].get(what)
    ]


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("names", nargs="*", help="only these scenarios")
    parser.add_argument("--record", action="store_true", help="what is found now is right")
    parser.add_argument("--quick", action="store_true", help="leave out what takes minutes")
    parser.add_argument("--jobs", type=int, default=max(1, (os.cpu_count() or 2) // 2))
    options = parser.parse_args()
    if unknown := set(options.names) - set(SCENARIOS):
        parser.error(f"no such scenario: {', '.join(sorted(unknown))}. There are: {', '.join(SCENARIOS)}")
    exe = program()
    expected = json.loads(EXPECTED.read_text()) if EXPECTED.exists() else {}
    chosen = {name: SCENARIOS[name] for name in options.names or SCENARIOS}
    if options.quick:
        chosen = {name: s for name, s in chosen.items() if s.frames < 10000}
    failed = 0

    def timed(item: tuple[str, Scenario]) -> tuple[str, dict[str, str], float]:
        start = time.monotonic()
        return item[0], run(exe, item[1]), time.monotonic() - start

    longest_first = sorted(chosen.items(), key=lambda item: -item[1].frames)
    results = {}
    with ThreadPoolExecutor(options.jobs) as pool:
        for name, result, seconds in pool.map(timed, longest_first):
            results[name] = result
            wrong = problems(name, result, results if options.record else expected)
            failed += bool(wrong)
            print(f"{'FAIL' if wrong else 'ok':4} {seconds:5.0f} s  {name}", *wrong, sep="\n       ", flush=True)
    for name, result in results.items():
        other = SCENARIOS[name].same_game_as
        if other in results and results[other].get("game") != result.get("game"):
            failed += 1
            print(f'FAIL {name}: not the same game as "{other}"')
    if options.record and not failed:
        EXPECTED.write_text(json.dumps(dict(sorted((expected | results).items())), indent=1) + "\n")
    print(f"{len(results) - failed} of {len(results)} passed")
    return failed > 0


if __name__ == "__main__":
    sys.exit(main())
