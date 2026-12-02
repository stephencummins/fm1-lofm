#!/bin/sh
# tools/track.py must refuse a track that does not add up: each line below breaks tracks/01-midwinter.txt one way
# (in a copy), and the compiler has to stop with the message expected.
set -eu
cd "$(dirname "$0")/.."
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
mkdir -p "$T/tools" "$T/tracks" "$T/core"
cp tools/track.py "$T/tools/"
n=0; caught=0
try() {   # try 'sed expression' 'words the refusal must contain'
    n=$((n + 1))
    sed "$1" tracks/01-midwinter.txt > "$T/tracks/01-midwinter.txt"
    if cmp -s tracks/01-midwinter.txt "$T/tracks/01-midwinter.txt"; then echo "FAIL the break '$1' changed nothing"; return; fi
    if out=$(python3 "$T/tools/track.py" --check 2>&1); then echo "FAIL not refused: $1"
    elif printf %s "$out" | grep -q "$2"; then caught=$((caught + 1))
    else echo "FAIL '$1' refused for another reason: $out"; fi
}
try 's/G4:8 F4:8 | G4:6 A4:2 G4:4 D4:4/G4:8 F4:4 | G4:6 A4:2 G4:4 D4:4/' 'bar 2 is 12 steps long'
try 's/Gm9 C13 | C7sus4 C9/Gm9 C13 | C7sus4 Cwrong/' 'is not a chord'
try 's/Bb69 | Bb69 Am7/Bb69 | Bb69 Am7 Dm9/' 'one chord or two'
try 's/  kick  5.........3...../  kick  5.........3..../' 'must be 16 of'
try 's/  snare s...4...s...4.../  snare s...4...x...4.../' 'must be 16 of'
try 's/^loop    head/loop    nowhere/' "no section called 'nowhere'"
try 's/section again like head parts all/section again like chorus parts all/' 'is not written yet'
try 's/^tempo   72/tempo   400/' 'tempo is'
try 's/  bells  A6:16@5 | -:16/  bells  A6:16@5 | H6:16/' 'is not NOTE:STEPS'
try 's/section breath beat alone/section breath beat missing/' "no beat called 'missing'"
echo "track.py: breaks caught: $caught of $n"
[ "$caught" = "$n" ]
