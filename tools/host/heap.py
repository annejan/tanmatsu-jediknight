#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
"""Names for the HEAP lines of a run with JKP_HEAP=1:   heap.py <program> <log> [report, or -1 for the last]"""
import subprocess
import sys
from collections import defaultdict

program, log = sys.argv[1:3]
wanted = sys.argv[3] if len(sys.argv) > 3 else None
reports, now = [], None
for line in open(log, encoding="latin-1"):
    if line.startswith("HEAP report"):
        reports.append((line.strip(), []))
    elif line.startswith("HEAP ") and reports:
        what, size, *stack = line[5:].replace(":", "").split()
        reports[-1][1].append((what, int(size), stack))
if wanted:
    reports = [reports[int(wanted)]]
addresses = sorted({a for _, lines in reports for _, _, stack in lines for a in stack})
answer = subprocess.run(["addr2line", "-f", "-e", program], input="\n".join(hex(int(a, 16) - 1) for a in addresses),
                        capture_output=True, text=True).stdout.split("\n")
names = {a: answer[2 * i] for i, a in enumerate(addresses)}
for title, lines in reports:
    print(title)
    sums = defaultdict(int)
    for what, size, stack in lines:
        sums[what, " < ".join(n for n in map(names.get, stack) if n not in ("??", "count"))[:230]] += size
    for (what, stack), size in sorted(sums.items(), key=lambda x: (x[0][0], -x[1])):
        print(f"  {what} {size >> 10:6} KB  {stack}")
