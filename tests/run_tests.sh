#!/bin/sh
# Lo-FM's checks: the core on its own, then the app in fm1-base's host simulator.
set -eu
cd "$(dirname "$0")/.."
mkdir -p build
[ -f core/lf_samples.c ] || { sh tools/samples/fetch.sh; python3 tools/samples/pack.py; }
python3 tools/track.py >/dev/null
cc -std=c99 -O2 -Wall -Wextra -ffp-contract=off -Ibase/include core/lofm.c core/lf_smp.c core/lf_samples.c build/lf_all_tracks.c tests/core_test.c -o build/core_test
build/core_test
sh tests/track_test.sh
python3 tests/sty_test.py
# a record's file against its track, and against thousands of wrong files (the sanitizers on; fm1-base's fastmath
# shifts a negative number, which is theirs to mend: that one check is off)
cc -std=c11 -O1 -g -Wall -Wextra -ffp-contract=off -fsanitize=address,undefined -fno-sanitize=shift-base -fno-sanitize-recover=undefined -Ibase/include -Icore core/lofm.c core/lf_smp.c core/lf_samples.c build/lf_all_tracks.c core/lf_rec.c core/lf_pic.c tests/rec_test.c -o build/rec_test
build/rec_test build/records/*.lfr
sh tests/pic_test.sh
python3 tools/crate.py test app/tests/store.txt build/records
mkdir -p build/records-test && python3 tools/crate.py bare build/records/01-midwinter.lfr build/records-test/no-cover.lfr
python3 tools/crate.py spoil build/records/92-ferry-wake.lfr build/records-test/spoiled-picture.lfr
# the store page's own code: against a model FM-1, and everything that passed between them written out for the
# simulator, where the firmware must answer as the model did (the page in a browser: store/test/page_test.js)
node store/test/sync_test.js build/records app/tests/store-js.txt
# the record maker's own code: the page's track compiler against tools/track.py, and its reader of style files
node store/test/track_test.js tracks build/records
node store/test/sty_test.js
./build.sh --host >/dev/null 2>&1 || { echo "the host build failed: ./build.sh --host"; exit 1; }
for t in app/tests/basic.txt app/tests/picture.txt app/tests/chop.txt app/tests/smooth.txt app/tests/midi.txt app/tests/alone.txt app/tests/rec.txt app/tests/store.txt app/tests/store-js.txt app/tests/who.txt; do app/build/host/lofm_host "$t" app/build/host | grep -v "^  ok"; done
python3 tests/who_check.py app/build/host/who.syx      # the firmware's answer to "which firmware?", read as the store reads it

# the tune, measured in the rendered sound
python3 tools/track.py >/dev/null
cc -std=c99 -O2 -ffp-contract=off -Ibase/include core/lofm.c core/lf_smp.c core/lf_samples.c build/lf_all_tracks.c port/host/render.c -lm -o build/lfwav
python3 tests/pitch_check.py
python3 tests/cowbell_check.py
