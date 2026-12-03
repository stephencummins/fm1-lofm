#!/bin/sh
# Build LoFM-1 with fm1-base (the submodule in base/, with felucca-bsp in base/bsp):
#   ./build.sh                    app/build/lofm.fwsc, a development build
#   ./build.sh --release 0.1.0    app/build/lofm-0.1.0.fwsc
#   ./build.sh --host             the app in fm1-base's host simulator (plain cc, no toolchain)
#   ./build.sh --web              the browser emulator: app/build/emu/
# The firmware itself needs JieLi's toolchain and the AC79 SDK: base/README.md.
set -eu
cd "$(dirname "$0")"
[ -f base/tools/build.py ] || git submodule update --init --recursive
[ -f core/lf_samples.c ] || { sh tools/samples/fetch.sh; python3 tools/samples/pack.py; }
case " $* " in *" --release "*) export LOFM_PUBLIC=1 ;; esac   # a release never carries tracks/private
python3 tools/track.py >/dev/null
exec python3 base/tools/build.py app "$@"
