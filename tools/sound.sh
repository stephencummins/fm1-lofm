#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Renders every track to build/sound/NN-name.wav and prints its levels. Usage: sh tools/sound.sh [rounds] [seed]
# rounds: times round the track's loop (1). Seed 0, or none: every render the same, for measuring.
set -e
cd "$(dirname "$0")/.."
mkdir -p build/sound
[ -f core/lf_samples.c ] || { sh tools/samples/fetch.sh; python3 tools/samples/pack.py; }
python3 tools/track.py >/dev/null
cc -std=c99 -O2 -Wall -Wextra -ffp-contract=off -Ibase/include core/lofm.c core/lf_smp.c core/lf_samples.c build/lf_all_tracks.c port/host/render.c -lm -o build/lfwav
build/lfwav --list | while IFS="$(printf '\t')" read -r i name credit; do
    f="build/sound/$(printf '%02d' "$i")-$(printf %s "$name" | tr 'A-Z ' 'a-z-').wav"
    build/lfwav "$f" "$i" "${1:-1}" "${2:-0}" >/dev/null
    python3 tools/levels.py --brief "$f"
done
