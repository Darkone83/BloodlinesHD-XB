#!/usr/bin/env bash
# Linux host checks. No Xbox SDK or cartridge needed for the default run.
# Pass --game for the playback and CPU checks after preparing your dump.
set -euo pipefail
cd "$(dirname "$0")/.."
if (( $# > 1 )); then echo "Usage: bash tests/run.sh [--game]" >&2; exit 2; fi
case "${1:-}" in
    "") ;;
    --game) python3 -B tools/prepare.py --check ;;
    *) echo "Usage: bash tests/run.sh [--game]" >&2; exit 2 ;;
esac

python3 -B tests/test_tools.py
d=$(mktemp -d)
trap 'rm -rf -- "$d"' EXIT
c=src/core
cc=(gcc -std=c11 -O2 -I"$c" -fwrapv -ffunction-sections -fdata-sections)
cpp=(g++ -std=c++17 -O2 -Isrc -I"$c")
for f in "$c/sxp.c" "$c/util/sha1.c" "$c/hw/vdp_render.c"; do
    "${cc[@]}" -c "$f" -o "$d/$(basename "$f").o"
done
for f in bench launcher display; do
    "${cpp[@]}" -c "src/$f.cpp" -o "$d/$f.o"
done
ui=("$d"/{bench,launcher,display,sxp.c,sha1.c}.o)
"${cpp[@]}" -Itests/save_host tests/save_tests.cpp -o "$d/save"
"$d/save"
for suite in bench launcher; do
    "${cpp[@]}" "tests/${suite}_tests.cpp" "${ui[@]}" -o "$d/$suite"
    "$d/$suite"
    echo "$suite passed"
done
"${cc[@]}" tests/cost_tests.c -o "$d/cost"
python3 -B tests/cost_table.py | "$d/cost"
"${cc[@]}" tests/render_tests.c "$d/vdp_render.c.o" -o "$d/render"
"$d/render"
"${cc[@]}" tests/z80_tests.c "$c/hw/z80.c" -o "$d/z80"
"$d/z80"
"${cpp[@]}" -Itests/audio_host tests/audio_advance_tests.cpp "$d/bench.o" -o "$d/advance"
"$d/advance"
"${cpp[@]}" -pthread -Itests/thread_host tests/audio_handoff_tests.cpp "$d/bench.o" -o "$d/handoff"
"$d/handoff"
"${cpp[@]}" -Itests/video_host tests/video_tests.cpp "${ui[@]}" "$d/vdp_render.c.o" -Wl,--gc-sections -o "$d/video"
"$d/video" "" images

if [[ ${1:-} == --game ]]; then
    mkdir "$d/obj"
    for f in "$c"/*.c "$c"/*/*.c; do
        "${cc[@]}" -DBL_CORE_TIMING=1 -DNDEBUG -c "$f" -o "$d/obj/$(basename "$f").o"
    done
    for f in "$c"/hw/ym2612_ymfm.cpp "$c"/ymfm/ymfm_opn.cpp; do
        "${cpp[@]}" -I"$c/ymfm" -fno-exceptions -fno-rtti -DNDEBUG -c "$f" -o "$d/obj/$(basename "$f").o"
    done
    for f in generated/bloodlines/*.c; do
        "${cc[@]}" -O1 -DNDEBUG -c "$f" -o "$d/obj/$(basename "$f").o"
    done
    "${cpp[@]}" -DBL_CORE_TIMING=1 -Itests/audio_host tests/audio_stream_tests.cpp "$d/bench.o" "$d"/obj/*.o -o "$d/stream"
    "$d/stream" generated/data/bloodlines.sxp
    "${cpp[@]}" -Itests/save_host tests/shell_tests.cpp "$d"/{bench,launcher,display}.o "$d"/obj/*.o -o "$d/shell"
    "$d/shell" generated/data/bloodlines.sxp
    "${cc[@]}" tests/core_replay.c "$d"/obj/*.o -lstdc++ -o "$d/replay"
    "$d/replay" generated/data/bloodlines.sxp
fi
