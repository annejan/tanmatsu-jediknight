#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
r"""Plays the scripts of Mysteries of the Sith on the PC and says what is right.

    check_mots.py [--game build/host-asan/jediknight] <data folder> [script ...]

The data folder is one without resource/video: a film before a level moves the pictures that the scripts count. Music is
needed (MUSIC/). mots-tour.txt also runs with films.

A script is one of the engine's (port/jkp_script.c, jkp_tour.c, jkp_play.c) with lines that only this program reads:

    level s2l1_palace.jkl       where it starts; "none": in the menus
    each NAME BIN: fists 121, bryar 122
    ...                         these lines once for each, with $NAME and $BIN filled in
    end
    expect <condition>          about the lines in the log; every one must be true

In a condition, x is the NAME that the script gave to a line:
    player("x").health   view("x").fov   target("x").health   count("x").all   first("x").z   bins("x")[11]   on("x", 41)
    state("x").gui       seen("x").rooms   cog(3).z (the fourth line that begins with COG)   log("text")   all_seen_same()
    first_music()        log_number("lost (\d+)")

The players and saved games go to a folder that is thrown away. SHOTS=<folder> keeps the pictures and logs.
"""
import os
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from types import SimpleNamespace

HOST = Path(__file__).resolve().parent
SHAPES = {
    "PLAYER": r"PLAYER (?P<name>\S+): gui (?P<gui>\d+) \w+ pos (?P<x>\S+) (?P<y>\S+) (?P<z>\S+) yaw (?P<yaw>\S+) pitch (?P<pitch>\S+)"
              r" health (?P<health>\S+) weapon (?P<weapon>\d+) .*?energy (?P<energy>\S+) power (?P<power>\d+) .*?item (?P<item>\d+) ",
    "VIEW": r"VIEW (?P<name>\S+): camera (?P<camera>\d+) focus (?P<focus>\S+) fov (?P<fov>\S+) filter (?P<filter>\S+) tint (?P<tint>\S+)"
            r" add (?P<add>\S+) fade (?P<fade>\S+) sector (?P<sector>\S+) thing (?P<thing>\S+) actor (?P<actor>\S+) physics (?P<physics>\S+)"
            r" speed (?P<speed>\S+)",
    "TARGET": r"TARGET (?P<name>\S+): type (?P<type>\d+) health (?P<health>\S+) dead (?P<dead>\d+) away (?P<away>\S+)",
    "COUNT": r"COUNT (?P<name>\S+): \S+ all (?P<all>\d+) alive (?P<alive>\d+) health (?P<health>\S+)",
    "FIRST": r"FIRST (?P<name>\S+): thing (?P<thing>\d+) pos (?P<x>\S+) (?P<y>\S+) (?P<z>\S+) .* attach (?P<attach>\d+) to (?P<to>\S+)",
    "STATE": r"STATE (?P<name>\S+): gui (?P<gui>\d+) .* level (?P<level>\S+)",
    "SEEN": r"SEEN (?P<name>\S+): rooms (?P<rooms>\d+) without a frame (?P<whole>\d+) sum (?P<sum>\S+) openings (?P<openings>\d+)",
    "COG": r"COG (?P<name>\S+): message (?P<message>\d+) from (?P<what>\w+) (?P<number>\d+)(?: pos (?P<x>\S+) (?P<y>\S+) (?P<z>\S+))?",
}
TEXT = {"filter", "tint", "add", "sum", "sector", "thing", "actor", "physics", "level", "name"}


def expand(text):
    out, block, names, rows = [], None, [], []
    for line in text.splitlines():
        if found := re.match(r"each ([^:]*): *(.*)", line):
            names, block = found[1].split(), []
            rows = [row.split() for row in found[2].split(",")]
        elif line == "end" and block is not None:
            for row in rows:
                for one in block:
                    of = dict(zip(names, row))
                    out.append(re.sub(r"\$([A-Z]+)", lambda name: of[name[1]], one))
            block = None
        else:
            (out if block is None else block).append(line)
    return out


def number(key, value):
    if key in TEXT or value is None:
        return value
    try:
        return float(value)
    except ValueError:
        return value


def read(log):
    found = {kind: [] for kind in SHAPES}
    bags = {}
    for line in log.splitlines():
        kind = line.split(" ", 1)[0]
        if kind in SHAPES and (match := re.match(SHAPES[kind], line)):
            found[kind].append(SimpleNamespace(**{key: number(key, value) for key, value in match.groupdict().items()}))
        elif match := re.match(r"BINS (\S+):(.*)", line):
            bags[match[1]] = dict(part.split("=") for part in match[2].split() if "=" in part)

    def named(kind):
        def get(name):
            return next(one for one in found[kind] if one.name == name)
        return get

    class Bag:
        def __init__(self, name):
            self.of = bags[name]

        def __getitem__(self, number_of):
            return float(self.of.get(str(number_of), "0").rstrip("+"))

    def all_seen_same():
        """The lines NAME.0 and NAME.1 of "seen": without and with the port's short way."""
        pairs = {}
        for one in found["SEEN"]:
            name, way = one.name.rsplit(".", 1)
            pairs.setdefault(name, {})[way] = (one.rooms, one.whole, one.sum)
        return len(pairs) > 0 and all(pair.get("0") == pair.get("1") and pair["0"][0] > 0 for pair in pairs.values())

    def first_music():
        """The first track after each level of the tour was loaded."""
        tracks, level = {}, None
        for line in log.splitlines():
            if match := re.match(r"TOUR \d+ (s\w+?)_\S+ level:", line):
                level = match[1]
            elif (match := re.match(r"MUSIC MUSIC/Track(\d+)", line)) and level:
                tracks.setdefault(level, int(match[1]))
        return tracks

    names = {kind.lower(): named(kind) for kind in ("PLAYER", "VIEW", "TARGET", "COUNT", "FIRST", "STATE", "SEEN")}
    names |= {"bins": Bag, "on": lambda name, bin: bags[name].get(str(bin), "").endswith("+"), "log": lambda text: text in log,
              "times": log.count, "cog": lambda i: found["COG"][i], "all_seen_same": all_seen_same, "abs": abs, "len": len, "int": int, "all": all, "range": range,
              "log_number": lambda pattern: re.search(pattern, log)[1], "first_music": first_music,
              "most_openings": lambda: max(one.openings for one in found["SEEN"] if one.name.endswith(".1")), "levels": [one.level for one in found["STATE"]]}
    return names


def play(script, data, game):
    lines = expand(script.read_text())
    level = next((line.split()[1] for line in lines if line.startswith("level ")), "s1l1_rebelbase.jkl")
    with tempfile.TemporaryDirectory() as folder:
        for part in ("resource", "episode", "MUSIC"):
            if (data / part).exists():
                os.symlink(data / part, Path(folder, part))
        os.makedirs(Path(folder, "player" if level == "none" else "player/ServerDed"))
        own = Path(folder, "script.txt")
        own.write_text("\n".join(line for line in lines if not line.startswith(("level ", "expect ", "#"))) + "\n")
        shots = folder
        if os.environ.get("SHOTS"):
            shots = Path(os.environ["SHOTS"], script.stem)
            shots.mkdir(parents=True, exist_ok=True)
        try:
            done = subprocess.run([game, folder, own, level], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=100, cwd=shots)
        except subprocess.TimeoutExpired:
            return False, f"{script.name}: does not end"
    log = done.stdout.decode("latin-1")
    if os.environ.get("SHOTS"):
        Path(shots, "log.txt").write_text(log)
    names = read(log)
    good, wrong = 0, []
    for line in lines:
        if not line.startswith("expect "):
            continue
        try:
            right = eval(line[7:], {"__builtins__": {}} | names)
        except (KeyError, StopIteration, IndexError, TypeError, AttributeError) as error:
            right, line = False, f"{line}   ({type(error).__name__} {error})"
        if right:
            good += 1
        else:
            wrong.append("   NOT " + line[7:])
    wrong += ["   " + line for line in log.splitlines() if "runtime error" in line or "AddressSanitizer" in line or line.startswith("script: no ")]
    text = "\n".join([f"{script.name}: exit {done.returncode}, {good} right, {len(wrong)} wrong"] + wrong[:20])
    return done.returncode == 0 and good > 0 and not wrong, text


arguments = sys.argv[1:]
game = HOST.parent.parent / "build/host/jediknight"
if arguments[:1] == ["--game"]:
    game = Path(arguments[1]).resolve()
    arguments = arguments[2:]
data = Path(arguments[0]).resolve()
scripts = [Path(name).resolve() for name in arguments[1:]] or sorted(
    path for path in (HOST / "scripts").glob("mots-*.txt") if not path.name.startswith(("mots-menus-", "mots-input-")))  # those have their own runners
right = True
with ThreadPoolExecutor(4) as pool:
    for fine, text in pool.map(lambda script: play(script, data, game), scripts):
        right = right and fine
        print(text, flush=True)
sys.exit(0 if right else 1)
