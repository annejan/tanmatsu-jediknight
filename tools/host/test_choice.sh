#!/bin/sh
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
#
# The choice between the two games at the start, on the PC, with its pictures.
#     tools/host/test_choice.sh <Jedi Knight's data> <data of Mysteries of the Sith> <folder for the pictures>
set -eu
[ $# -eq 3 ] || { sed -n '5,7p' "$0"; exit 2; }
game=$(cd "$(dirname "$0")/../.." && pwd)/build/host/jediknight
jk=$(cd "$1" && pwd)
mots=$(cd "$2" && pwd)
out=$(mkdir -p "$3" && cd "$3" && pwd)
cd "$out"
bad=0

card() { # name: a card with both games
    rm -rf "${out:?}/$1"
    for part in resource episode; do
        mkdir -p "$1/jediknight/$part" "$1/jediknight-mots/$part"
        ln -s "$jk/$part"/* "$1/jediknight/$part/"
        ln -s "$mots/$part"/* "$1/jediknight-mots/$part/"
    done
}
expect() { # text, card, keys
    if timeout 20 "$game" choose "$2" "$3" 2>&1 | grep -q "$1"; then echo "right: $1"; else echo "WRONG: not '$1' with $2, $3"; bad=1; fi
}

card both
expect 'CHOICE Jedi' both "shot:jk enter"
expect 'CHOSEN jediknight-mots' both "right shot:mots enter"
expect 'CHOICE Mysteries' both "esc"
expect 'CHOSEN none' both "left esc"
expect 'CHOSEN jediknight$' both "padleft pada"
expect 'CHOSEN jediknight-mots' both "mouse:200,0 shot:mouse mouse1"
card part
rm part/jediknight-mots/episode/* part/jediknight-mots/resource/JKMRES.GOO
head -c 3000000 "$mots/episode/JKM.goo" > part/jediknight-mots/episode/JKM.goo
expect 'CHOSEN jediknight$' part "right shot:part enter"
rm part/jediknight/resource/Res2.gob
expect 'JKM.goo *is cut off' part x
expect 'Res2.gob *is missing' part x
card one
rm -r one/jediknight
expect 'CHOSEN jediknight-mots' one x
rm -r one/jediknight-mots
expect 'jediknight/episode/JK1.gob *is missing' one x
rm -rf both part one
exit $bad
