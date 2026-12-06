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
# fm1-base numbers a build by the sources in app/, and the music is in core/ (app/core is a link, which it does not
# follow): so the sum of core/ is written into app/, where a change to the music changes the build's number too
python3 - <<'PY'
import glob, hashlib
h = hashlib.sha1()
for f in sorted(glob.glob("core/*.[ch]")):
    h.update(f.encode()); h.update(open(f, "rb").read())
new = "/* Made by build.sh: the sum of core/, so that the build's number follows the music. */\n#define LF_CORE_SUM \"%s\"\n" % h.hexdigest()
try: old = open("app/core_sum.h").read()
except OSError: old = ""
if old != new: open("app/core_sum.h", "w").write(new)
PY
exec python3 base/tools/build.py app "$@"
