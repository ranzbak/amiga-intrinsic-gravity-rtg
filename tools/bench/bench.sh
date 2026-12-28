#!/bin/bash
# bench.sh SIMULATOR TIMES [gcc flags]: clocks for the pictures at these times (seconds, with commas), on an AP68080 in RTL.
# SIMULATOR: tb_ap68080 with 8 MB: in a copy of the core's repository set mem_port_model's AW to 23 in tb/tb_ap68080.sv, then
# DEFS="+define+PIPES=2 +define+FUSE=1" tb/build_sim.sh. SRC: other sources; ACK: clocks before the first beat of the memory (10);
# PROFILE=1: where the clocks go, instead; IRQ=1: with interrupts at random
set -e -o pipefail
cd "$(dirname "$0")/../.."
T=$(ls -d ~/.vscode/extensions/bartmanabyss.amiga-debug-*/bin/linux/opt/bin | tail -1)/m68k-amiga-elf-
sim=$1 times=$2; shift 2
[ -z "$IRQ" ] || { set -- "$@" -DIRQ; more="+irq=rand +seed=${SEED:-1}"; }
d=$(mktemp -d); trap 'rm -r "$d"' EXIT
${T}gcc -m68060 -mhard-float -malign-int -mno-strict-align -Ofast -fsingle-precision-constant -nostdlib -fomit-frame-pointer -fno-tree-loop-distribute-patterns -fno-jump-tables -w \
  -g -flto -flto-partition=one -fwhole-program -DBENCH "-DTIMES=$times" "$@" -Isrc -Wl,--defsym=OFF=${OFF:-0},-T,tools/bench/ld.x ${SRC:-tools/bench/main.c src/show.c src/draw.c src/ammx.S} -o "$d/x.elf" 2>&1 | { grep -v RWX || true; }
python3 tools/bench/elf2bin.py "$d/x.elf" "$d/x.bin"
python3 -c 'import sys; b = open(sys.argv[1], "rb").read(); print(*(b[i:i + 2].hex() for i in range(0, len(b), 2)), sep="\n")' "$d/x.bin" > "$d/x.hex"
if [ -n "$PROFILE" ]; then
  nice -n 19 "$sim" "+prog=$d/x.hex" +timeout=${CLOCKS:-60000000} +slowack=${ACK:-10} $more +commits | python3 tools/bench/prof.py "$d/x.elf" "$T" $FUNCS; exit
fi
[ -z "$ELF" ] || cp "$d/x.elf" "$ELF"
nice -n 19 "$sim" "+prog=$d/x.hex" +timeout=${CLOCKS:-60000000} +slowack=${ACK:-10} $more > "$d/log" || true
tr , '\n' <<< "$times" > "$d/t"
awk 'NR == FNR { t[n++] = $1; next } /^STAMP/ { sub(/.*cycles=/, ""); c[k++ % 3] = $0; if (k % 3 == 0) { a = c[1] + c[2]
  printf "%7s s  shapes %6.2f + picture %6.2f = %6.2f M clocks  %5.1f a second at 113.44 MHz\n", t[k / 3 - 1], c[1] / 1e6, c[2] / 1e6, a / 1e6, 113.44e6 / a } } /  log/ && !/^STAMP/ { print } /FAIL/ { print; bad = 1 } END { exit bad }' "$d/t" "$d/log"
