#!/bin/bash
# MIDI input (kg_midi.c, ft2_midi.c with HAS_MIDI): the scenario's "midi" bytes = a USB MIDI keyboard. Edit mode,
# note on / off, running status, a note on with velocity 0 (= off), pitch bend, the modulation wheel, a SysEx and
# real time bytes in between; the notes of rows 0..5 printed (host, ISS) and the song saved as XM (host), its
# pattern 0 checked. Seconds.
# usage: src/sim/test_midi.sh   (from anywhere; a scratch directory under build/)
set -e
R=$(cd "$(dirname "$0")/../.." && pwd)
W=$R/build/test_midi
rm -rf "${W:?}"; mkdir -p "$W/host" "$W/iss"
cat > "$W/s.txt" <<'S'
wait 5
key space
wait 2
midi 90 3c 64
wait 2
midi 80 3c 00
wait 2
midi 90 3e 7f f8 3e 00
wait 2
midi f0 7e 7f f7 b0 01 00 e0 00 40 c0 05
wait 2
midi 90 40 20
wait 2
midi 50 7f
wait 2
midi 80 40 00 90 41 7f
wait 2
key space
wait 2
notes 6
save t.xm
wait 2
quit
S
cp "$W/s.txt" "$W/host/s.txt"
(cd "$W/host" && HOME=$PWD "$R/build/host/ft2" s.txt /dev/null > log 2>&1) || { tail "$W/host/log"; exit 1; }
# the ISS: the rv32 build takes the same bytes (no save there: no SD card image) and ends with exit 0
sed '/^save/d' "$W/s.txt" > "$W/iss/s.txt"
"$R/src/sim/iss" "$R/build/rv32/ft2.bin" --file scen.txt="$W/iss/s.txt" > "$W/iss/log" 2>&1 || { tail -3 "$W/iss/log"; echo "ISS failed"; exit 1; }
grep -q "exit 0" "$W/iss/log" || { tail -3 "$W/iss/log"; echo "ISS: no exit 0"; exit 1; }
h=$(grep "^notes:" "$W/host/log"); i=$(grep "^notes:" "$W/iss/log")
echo "host $h"; echo "ISS  $i"
[ "$h" = "notes: 49 51 53 69 54 0" ] && [ "$i" = "$h" ] || { echo "FAIL: notes"; exit 1; }
python3 - "$W/host/FT2 clone/t.xm" <<'PY'
import sys, struct
d = open(sys.argv[1], 'rb').read()
hs = struct.unpack_from('<I', d, 60)[0]
nch = struct.unpack_from('<H', d, 68)[0]
p = 60 + hs
plen, ptype, nrows, psize = struct.unpack_from('<IBHH', d, p)
q = p + plen; end = q + psize
rows = []
for r in range(nrows):
    row = []
    for c in range(nch):
        b = d[q]; q += 1
        n = i = v = e = x = 0
        if b & 0x80:
            if b & 1: n = d[q]; q += 1
            if b & 2: i = d[q]; q += 1
            if b & 4: v = d[q]; q += 1
            if b & 8: e = d[q]; q += 1
            if b & 16: x = d[q]; q += 1
        else:
            n = b; i, v, e, x = d[q], d[q+1], d[q+2], d[q+3]; q += 4
        row.append((n, i, v, e, x))
    rows.append(row)
names = ['C-','C#','D-','D#','E-','F-','F#','G-','G#','A-','A#','B-']
got = [(r, c, x) for r, row in enumerate(rows) for c, x in enumerate(row) if any(x)]
for r, c, (n, i, v, e, x) in got:
    print(f"row {r:2} ch {c}: {names[(n-1)%12]}{(n-1)//12 if n else ''} instr {i} vol {v:02x} efx {e:x}{x:02x}")
want = [49, 51, 53, 69, 54]   # C-4 (3c), D-4 (3e), E-4 (40), G#5 (50: running status), F-4 (41)
notes = [x[0] for r, c, x in got if x[0]]
print("notes", notes, "OK" if notes == want else f"WANT {want}")
sys.exit(0 if notes == want else 1)
PY
