#!/bin/sh
# LoFM-1's checks: the core on its own, then the app in fm1-base's host simulator.
set -eu
cd "$(dirname "$0")/.."
mkdir -p build
[ -f core/lf_samples.c ] || { sh tools/samples/fetch.sh; python3 tools/samples/pack.py; }
python3 tools/track.py >/dev/null
cc -std=c99 -O2 -Wall -Wextra -ffp-contract=off -Ibase/include core/lofm.c core/lf_smp.c core/lf_samples.c core/lf_tracks.c tests/core_test.c -o build/core_test
build/core_test
sh tests/track_test.sh
python3 tests/sty_test.py
./build.sh --host >/dev/null 2>&1 || { echo "the host build failed: ./build.sh --host"; exit 1; }
for t in app/tests/basic.txt app/tests/picture.txt app/tests/chop.txt app/tests/midi.txt app/tests/alone.txt; do app/build/host/lofm_host "$t" app/build/host | grep -v "^  ok"; done

# the tune, measured in the rendered sound
python3 tools/track.py >/dev/null
cc -std=c99 -O2 -ffp-contract=off -Ibase/include core/lofm.c core/lf_smp.c core/lf_samples.c core/lf_tracks.c port/host/render.c -lm -o build/lfwav
python3 tests/pitch_check.py
