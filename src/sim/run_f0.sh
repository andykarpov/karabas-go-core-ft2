#!/bin/sh
# Ф0: the measurements of docs/PLAN.md, about a minute. Modules are not in git: give a directory with je32.xm and
# an32.xm (any 32-channel XM works; the numbers of PLAN.md are for these two).
#   src/sim/run_f0.sh [module dir]       (default build/bench)
set -e
cd "$(dirname "$0")/../.."
M=${1:-build/bench}
B=build/f0
mkdir -p "$B"
for f in je32.xm an32.xm; do test -f "$M/$f" || { echo "no $M/$f"; exit 2; }; cp "$M/$f" "$B/"; done
make -C src/sim -s iss
(cd src/fw && nice -n 19 make -s -j3 host ref rv32 >/dev/null)
cp src/sim/f0.txt "$B/scen.txt"
echo "== rv32 in the ISS, 75 MHz (I\$ D\$ ways, store cost)"
for cfg in "16384 8192 1 0" "32768 32768 2 0" "16384 8192 1 2"; do
    set -- $cfg
    echo "-- I\$ $1 D\$ $2 ways $3 st $4"
    nice -n 19 src/sim/iss build/rv32/ft2.bin --file scen.txt=$B/scen.txt --file je32.xm=$B/je32.xm \
        --icache $1 --dcache $2 --ways $3 --st $4 --shotdir $B 2>&1 | grep -E "^MARK [1-8]|^mem" | sed -E 's/  im .*//'
done
echo "== the voice engine model vs the float mixer of ft2-clone (linear), 20 s"
for m in an32 je32; do
    printf "interp 2\nload $m.xm\nwait 2\nplay\nwait 1200\nquit\n" > "$B/w_$m.txt"
    build/ref/ft2 "$B/w_$m.txt" "$B/ref_$m.wav" >/dev/null
    build/host/ft2 "$B/w_$m.txt" "$B/kg_$m.wav" 4 | grep VMODEL
    python3 src/tools/wavcmp.py "$B/ref_$m.wav" "$B/kg_$m.wav" 0.1
done
