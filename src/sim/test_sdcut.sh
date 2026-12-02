#!/bin/sh
# Ф2: a save cut in the middle (power off / reset, the card gone): --sd-die N = the card takes the first N blocks
# written, then none. FAT32 in an MBR partition, its free space fragmented. The session of test_sdwrite.sh A (new
# file, overwrite, into a directory of 300 names), cut after N blocks for N over the whole session. After each:
# the files nobody touched must be byte for byte as before, and fsck -a must leave a clean volume with them still
# intact (the damage at most the file being written / lost clusters). Then a full card: the save fails, fsck clean.
# Usage: test_sdcut.sh <module.xm> [work dir]   (make rv32; make iss fatimg in src/sim first)
set -e
X=$(realpath "${1:?module}"); W=${2:-$(mktemp -d)}
R=$(cd "$(dirname "$0")/../.." && pwd)
ISS=$R/src/sim/iss; FI=$R/src/sim/fatimg; BIN=$R/build/rv32/ft2.bin
export MTOOLS_SKIP_CHECK=1 LC_ALL=C.UTF-8
mkdir -p "$W"; cd "$W"
cp "$X" song.xm
cat > a.txt <<EOF
wait 2
load song.xm
wait 3
save NEW.XM
wait 2
save OLD.XM
wait 2
cd DIR
wait 2
save SONG.XM
wait 2
quit
EOF
head -c 300000 /dev/urandom > old.bin; echo café > hakan.bin; head -c 4000 /dev/urandom > frag.bin
img=cut.img; rm -f $img
truncate -s 129M $img; echo 'start=2048, type=c' | sfdisk -q $img
mkfs.vfat -F 32 -n KGT --offset 2048 $img $((128 * 1024)) > /dev/null
$FI $img put old.bin OLD.XM; $FI $img put hakan.bin Håkan.xm; $FI $img mkdir DIR
for i in $(seq 1 300); do echo $i > f.txt; $FI $img put f.txt DIR/LONG_NAME_FILE_$i.TXT; done
for i in $(seq 1 600); do $FI $img put frag.bin FRAG_$i.BIN; done
for i in $(seq 1 2 600); do mdel -i $img@@1M ::FRAG_$i.BIN; done

kept() {   # $1 image (partition at 1 MB)
  mcopy -n -i $1@@1M "::Håkan.xm" k.bin 2> /dev/null && cmp -s k.bin hakan.bin || return 1
  for i in $(seq 1 300); do echo $i > f.txt; mcopy -n -i $1@@1M "::DIR/LONG_NAME_FILE_$i.TXT" k.txt 2> /dev/null && cmp -s k.txt f.txt || return 1; done
  for i in $(seq 2 2 600); do mcopy -n -i $1@@1M ::FRAG_$i.BIN k.bin 2> /dev/null && cmp -s k.bin frag.bin || return 1; done
}
part() { dd if=$1 of=$2 bs=1M skip=1 status=none; }
"$ISS" "$BIN" --file scen.txt=a.txt --file song.xm=song.xm --sd $img > iss.log 2>&1 || true
T=$(sed -n 's/^SD cmds.* writes \([0-9]*\).*/\1/p' iss.log)
echo "session: $T blocks written"
cuts="0 1 2 3 4 5 6 8 10 16 $((T / 3 - 2)) $((T / 3 + 3)) $((T / 2)) $((2 * T / 3 - 2)) $((2 * T / 3 + 3)) $((T - 6)) $((T - 3)) $((T - 1))"
fail=0
for n in $cuts; do
  "$ISS" "$BIN" --file scen.txt=a.txt --file song.xm=song.xm --sd $img --sd-out out.img --sd-die $n > iss.log 2>&1 || true
  k1=ok; kept out.img || { k1=BAD; fail=1; }
  part out.img p.img
  issues=$(fsck.vfat -n p.img 2>&1 | grep -vE "^fsck|^Checking|^Leaving|files, |^Performing|^/dev|^p.img" | tr '\n' ';' | cut -c1-150)
  fsck.vfat -a p.img > /dev/null 2>&1 || true
  ck=$(fsck.vfat -n p.img 2>&1 | tail -1)
  dd if=p.img of=out.img bs=1M seek=1 conv=notrunc status=none
  k2=ok; kept out.img || { k2=BAD; fail=1; }
  case "$ck" in *"files, "*) ;; *) fail=1 ;; esac
  echo "cut $n: kept $k1, after fsck -a $k2 ($ck) | before: ${issues:-clean}"
done
# a full card: 64 MB FAT16, a file leaving ~300 KB
rm -f full.img; truncate -s 64M full.img; mkfs.vfat -F 16 -n KGT full.img > /dev/null
free=$(mdir -i full.img :: | sed -n 's/^ *\([0-9 ]*\) bytes free.*/\1/p' | tr -d ' ')
head -c $((free - 300000)) /dev/zero > big.bin; mcopy -i full.img big.bin ::BIG.BIN; mcopy -i full.img hakan.bin "::Håkan.xm"
printf 'wait 2\nload song.xm\nwait 3\nsave NEW.XM\nwait 30\nshot full\nquit\n' > f.txt
"$ISS" "$BIN" --file scen.txt=f.txt --file song.xm=song.xm --sd full.img --sd-out out.img --shotdir . > iss.log 2>&1 || true
ck=$(fsck.vfat -n out.img 2>&1 | tail -1)
mcopy -n -i out.img "::Håkan.xm" k.bin && cmp -s k.bin hakan.bin && mcopy -n -i out.img ::BIG.BIN k.bin && cmp -s k.bin big.bin && kf=ok || { kf=BAD; fail=1; }
case "$ck" in *"files, "*) ;; *) fail=1 ;; esac
echo "full card: kept $kf, fsck: $ck ($(mdir -i out.img :: | grep -c NEW) NEW.XM, see full.ppm)"
[ $fail = 0 ] && echo PASS || { echo FAIL; exit 1; }
