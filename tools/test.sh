#!/bin/bash
# Checks on the PC, at the same time: the whole show with the address and undefined-behaviour sanitizers, in three parts, a hires sample,
# the cards; and the module's player against libopenmpt. host itself fails on lost rows and tells of lost shapes.
cd "$(dirname "$0")/.." || exit 1
rc=0; declare -A pid
run() { build/host_san "${@:2}" > /dev/null 2> "build/e-$1" && [ ! -s "build/e-$1" ]; }
run first 0 75 .3 & pid[first]=$!
run second 75 135 .3 & pid[second]=$!
run third 135 214.4 .3 & pid[third]=$!
HIRES=1 run hires 1 206 3.1 & pid[hires]=$!
run cards 0 1 .5 card & pid[cards]=$!
( TICK=705 build/host audio music/intrinsic.mod 210 > build/own.raw &&
  ffmpeg -nostdin -loglevel error -y -f libopenmpt -i music/intrinsic.mod -t 210 -f s16le -ar 48000 build/ref.raw &&
  python3 tools/cmpplayer.py build/own.raw build/ref.raw ) > build/e-player 2>&1 & pid[player]=$!
for k in "${!pid[@]}"; do wait "${pid[$k]}" && echo "$k: ok" || { echo "$k FAILED"; tail -5 "build/e-$k"; rc=1; }; done
rm -f build/*.raw
exit $rc
