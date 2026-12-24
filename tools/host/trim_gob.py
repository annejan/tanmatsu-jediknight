#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
"""A copy of the game's archives with only the files that a test opens.

    trim_gob.py <data folder> <out folder> <log with OPEN lines>...

To bring a test to the badge without copying all 150 MB. For your own copy of
the game only: the result is game data and must not be passed on.
"""
import os
import re
import struct
import sys

data, out, logs = sys.argv[1], sys.argv[2], sys.argv[3:]
wanted = set()
for log in logs:
    with open(log, encoding="latin-1") as f:
        wanted |= {m.group(1).lower() for m in re.finditer(r"OPEN (.+)$", f.read(), re.M)}
for folder in ("episode", "resource"):
    for name in sorted(os.listdir(os.path.join(data, folder))):
        if not name.lower().endswith(".gob"):
            continue
        with open(os.path.join(data, folder, name), "rb") as f:
            magic, version, table = struct.unpack("<4sII", f.read(12))
            assert magic == b"GOB " and version == 20, name
            f.seek(table)
            count = struct.unpack("<I", f.read(4))[0]
            entries = [struct.unpack("<II128s", f.read(136)) for _ in range(count)]
            # The test plays no sound: only the first bytes, where the format is.
            keep = [(o, min(s, 1024) if n.split(b"\0")[0].lower().endswith(b".wav") else s, n) for o, s, n in entries
                    if n.split(b"\0")[0].decode("latin-1").lower().replace("/", "\\") in wanted]
            if not keep:
                continue
            os.makedirs(os.path.join(out, folder), exist_ok=True)
            with open(os.path.join(out, folder, name), "wb") as g:
                g.write(struct.pack("<4sIII", b"GOB ", 20, 12, len(keep)))
                at = 16 + 136 * len(keep)
                for _, size, entry in keep:
                    g.write(struct.pack("<II128s", at, size, entry))
                    at += size
                for offset, size, _ in keep:
                    f.seek(offset)
                    g.write(f.read(size))
            print(f"{folder}/{name}: {len(keep)} of {count} files, {at} bytes")
