#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
"""Plays the input scripts on the PC and checks what the player did.

    check_input.py <data folder> [script ...]

A script's "at N player NAME" writes a line about the player to the log. Its
lines "expect <condition>" compare them: turned.yaw > start.yaw + 20. The
engine passes over these lines. "log('text')" is true when the log has it.
With the data of Mysteries of the Sith it plays mots-input-*.txt. The players and saved games go to a folder that is thrown away.
"""
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path
from types import SimpleNamespace

HOST = Path(__file__).resolve().parent
GAME = HOST.parent.parent / "build/host/jediknight"
LINE = re.compile(
    r"PLAYER (?P<name>\S+): gui (?P<gui>\d+) (?P<where>\w+) pos (?P<x>\S+) (?P<y>\S+) (?P<z>\S+) yaw (?P<yaw>\S+) pitch (?P<pitch>\S+)"
    r" health (?P<health>\S+) weapon (?P<weapon>\d+) \S* ?energy (?P<energy>\S+) power (?P<power>\d+) .*?item (?P<item>\d+) .*?"
    r"mana (?P<mana>\S+) crouch (?P<crouch>\d) map (?P<map>\d+) camera (?P<camera>\S+) dead (?P<dead>\d)")


def number(text):
    try:
        return float(text)
    except ValueError:
        return text


def play(script, data):
    with tempfile.TemporaryDirectory() as folder:
        for part in ("resource", "episode"):
            os.symlink(data / part, Path(folder, part))
        # The name that a level without menus plays with.
        os.makedirs(Path(folder, "player/ServerDed"))
        done = subprocess.run([GAME, folder, script, "s1l1_rebelbase.jkl" if MOTS else "01narshadda.jkl"], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=120,
                              cwd=os.environ.get("SHOTS", folder))
    log = done.stdout.decode("latin-1")
    names = {"log": lambda text: text in log, "abs": abs}
    for line in log.splitlines():
        if found := LINE.match(line):
            names[found["name"]] = SimpleNamespace(**{key: number(value) for key, value in found.groupdict().items()})
    good = bad = 0
    for line in script.read_text().splitlines():
        if not line.startswith("expect "):
            continue
        try:
            right = eval(line[7:], {"__builtins__": {}}, names)
        except (NameError, AttributeError, TypeError) as error:
            right, line = False, f"{line}   ({error})"
        good += bool(right)
        bad += not right
        if not right:
            print("   NOT", line[7:])
    print(f"{script.name}: exit {done.returncode}, {good} right, {bad} wrong")
    if bad or done.returncode:
        for key, value in names.items():
            if isinstance(value, SimpleNamespace):
                print("  ", *(f"{k}={v}" for k, v in vars(value).items()))
    return done.returncode == 0 and good and not bad


data = Path(sys.argv[1]).resolve()
MOTS = (data / "resource/JKMRES.GOO").exists()
scripts = [Path(name).resolve() for name in sys.argv[2:]] or sorted((HOST / "scripts").glob("mots-input-*.txt" if MOTS else "input-*.txt"))
sys.exit(0 if all([play(script, data) for script in scripts]) else 1)
