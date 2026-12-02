#!/bin/sh
# Ф0: the measurements of docs/PLAN.md, about a minute. Modules are not in git: give a directory with je32.xm,
# an32.xm, bh32.xm and Synthdub.xm (the numbers of PLAN.md are for these).
#   src/sim/run_f0.sh [module dir]       (default build/bench)
set -e
cd "$(dirname "$0")/../.."
M=${1:-build/bench}
B=build/f0
mkdir -p "$B"
for f in je32.xm an32.xm bh32.xm Synthdub.xm; do test -f "$M/$f" || { echo "no $M/$f"; exit 2; }; cp "$M/$f" "$B/"; done
make -C src/sim -s iss
(cd src/fw && nice -n 19 make -s -j3 host ref rv32 >/dev/null)
cp src/sim/f0.txt "$B/scen.txt"
echo "== rv32 in the ISS, 75 MHz (module as je32.xm, I\$ D\$ ways, store cost, cycles per instruction)"
for cfg in "je32 16384 8192 1 0 1.5" "je32 32768 32768 2 0 1.5" "je32 16384 8192 1 2 1.5" "je32 16384 8192 1 0 1.9" \
           "an32 16384 8192 1 0 1.5" "an32 16384 8192 1 0 1.9" "an32 16384 8192 1 2 1.9"; do
    set -- $cfg
    echo "-- $1  I\$ $2 D\$ $3 ways $4 st $5 base $6"
    nice -n 19 src/sim/iss build/rv32/ft2.bin --file scen.txt=$B/scen.txt --file je32.xm=$B/$1.xm \
        --icache $2 --dcache $3 --ways $4 --st $5 --base $6 --shotdir $B 2>&1 | grep -E "^MARK [1-8]|^mem" | sed -E 's/  im .*//'
done
echo "== the voice engine model vs the float mixer of ft2-clone (linear), 20 s"
for m in an32 je32 bh32 Synthdub; do
    printf "interp 2\nload $m.xm\nwait 2\nplay\nwait 1200\nquit\n" > "$B/w_$m.txt"
    build/ref/ft2 "$B/w_$m.txt" "$B/ref_$m.wav" >/dev/null
    build/host/ft2 "$B/w_$m.txt" "$B/kg_$m.wav" 5 | grep VMODEL
    python3 src/tools/wavcmp.py "$B/ref_$m.wav" "$B/kg_$m.wav" 0.1
done
echo "== stop / load while playing: silence after stop (peak per 0.25 s)"
printf "interp 2\nload an32.xm\nwait 2\nplay\nwait 300\nstop\nwait 120\nplay\nwait 120\nload je32.xm\nwait 300\nquit\n" > "$B/w_stop.txt"
build/host/ft2 "$B/w_stop.txt" "$B/kg_stop.wav" 5 | grep triggers
python3 - "$B/kg_stop.wav" <<'PY'
import sys, wave, numpy as np
w = wave.open(sys.argv[1]); a = np.frombuffer(w.readframes(w.getnframes()), np.int16).reshape(-1, 2)
p = [int(np.abs(a[i:i + 12000]).max()) for i in range(0, len(a) - 11999, 12000)]
silent = all(v == 0 for v in p[22:27])   # 5.5..6.75 s: after stop
print("peaks:", " ".join(map(str, p)), "\nstop silent:", "yes" if silent else "NO")
PY
