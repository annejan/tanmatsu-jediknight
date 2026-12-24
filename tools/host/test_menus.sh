#!/bin/sh
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
#
# Goes through the menus on the PC and compares what they say with scripts/menus.log.
#     tools/host/test_menus.sh <data folder> <folder for the pictures> [-u]
# The data folder's player/ is emptied before each script: give it a folder of
# its own, with links to resource/ and a real JK1.gob in episode/ (the engine
# does not list a link), and without resource/video. With the data of Mysteries
# of the Sith (JKM.goo) it plays scripts/mots-menus-*.txt and compares with
# mots-menus.log. -u writes the log anew: look at the pictures first.
set -eu
[ $# -ge 2 ] || { sed -n '5,12p' "$0"; exit 2; }
here=$(cd "$(dirname "$0")" && pwd)
data=$(cd "$1" && pwd)
out=$(mkdir -p "$2" && cd "$2" && pwd)
scripts=menus
[ ! -f "$data/episode/JKM.goo" ] || scripts=mots-menus
[ $scripts != menus ] || [ -f "$data/episode/JK1.gob" ] || { echo "no episode/JK1.gob in $data"; exit 2; }
cd "$out"
for name in start main setup mouse game end; do
    rm -rf "${data:?}/player" "${data:?}/controls"
    mkdir "$data/player"
    echo "== $name"
    result=0
    timeout 60 "$here/../../build/host/jediknight" "$data" "$here/scripts/$scripts-$name.txt" none 320x200 25 > "$name.out" 2>&1 || result=$?
    grep -E '^(MENU|STATE|DIALOG|FATAL|UNREACHABLE|NO ESCAPE|script:)' "$name.out" | grep -v '^STATE wait' || true
    echo "exit $result"
done > menus.log
[ "${3:-}" != -u ] || cp menus.log "$here/scripts/$scripts.log"
diff "$here/scripts/$scripts.log" menus.log && echo "The menus are as before."
