#!/bin/sh
# Ф2: Disk Op writes on the SD2 card, in the ISS. Volumes: FAT16; FAT32 in an MBR partition with its free space
# fragmented (half of 600 small files deleted); exFAT. Each without and with --sd-err 7 (damaged blocks both ways:
# every one retried). Then fsck of the image, the files read out (mtools for FAT, fatimg for exFAT) and compared.
#  A: the song saved as XM: a new file, over an existing one (its clusters freed), into a directory of 300 long
#     names; compared byte for byte with the saves of the host build.
#  B: Disk Op itself (mouse, keys, text): Save with a typed long name (spaces, å), the overwrite request, Make dir,
#     Rename of a name with å, Delete, Rename to Final.xm.
#  C: the other saves of Disk Op through the write window (WAV / IFF fix their headers by fseek / ftell):
#     instrument, sample as RAW, IFF, WAV, pattern, track; then Save config (FT2.CFG): all equal the host's.
#  Files nobody touched (in DIR, the fragments) are checked byte for byte after every run; any protocol error of
#  the card model (a token or command the card would not take) fails the run.
# Usage: test_sdwrite.sh <module.xm> [work dir]   (make rv32 host; make iss fatimg in src/sim first)
set -e
X=$(realpath "${1:?module}"); W=${2:-$(mktemp -d)}
R=$(cd "$(dirname "$0")/../.." && pwd)
ISS=$R/src/sim/iss; FI=$R/src/sim/fatimg; BIN=$R/build/rv32/ft2.bin; HOST=$R/build/host/ft2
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
bs=$(for i in $(seq 24); do printf 'key backspace\nwait 1\n'; done)
cat > b.txt <<EOF
wait 2
load song.xm
wait 3
show diskop
wait 3
click 160 163
wait 2
$bs
text My Song å 1
wait 1
key return
wait 2
click 99 10
wait 30
click 160 163
wait 2
$bs
text OLD
wait 1
key return
wait 2
click 99 10
wait 10
key return
wait 30
click 99 61
wait 5
text New Dir
wait 1
key return
wait 10
click 99 44
wait 3
click 200 33
wait 5
key end
wait 1
text  2
wait 1
key return
wait 10
click 99 27
wait 3
click 200 44
wait 5
key return
wait 10
click 99 44
wait 3
click 200 33
wait 5
$bs
text Final.xm
wait 1
key return
wait 10
shot b_end
quit
EOF
sv() {   # $1 the Item radio y, $2 more clicks, $3 the name: one Disk Op save
  printf 'click 12 %d\nwait 3\n%s\nclick 160 163\nwait 2\n%s\ntext %s\nwait 1\nkey return\nwait 2\nclick 99 10\nwait 20\n' "$1" "$2" "$bs" "$3"
}
{ printf 'wait 2\nload song.xm\nwait 3\nshow diskop\nwait 3\n'; sv 35 "" INS1
  sv 49 "click 10 105
wait 2" SMP_RAW; sv 49 "click 10 119
wait 2" SMP_IFF; sv 49 "click 10 133
wait 2" SMP_WAV
  sv 64 "" PAT1; sv 78 "" TRK1; printf 'show config\nwait 3\nptn frm\nwait 2\nclick 50 146\nwait 5\nquit\n'; } > c.txt
CFILES="INS1.xi SMP_RAW.raw SMP_IFF.iff SMP_WAV.wav PAT1.xp TRK1.xt"
# the host reference of C: the files in its Disk Op directory (here), FT2.CFG in $HOME/FT2 clone
rm -rf hc; mkdir -p "hc/FT2 clone"; cp c.txt song.xm hc/
(cd hc && HOME=$PWD XDG_CONFIG_HOME=$PWD "$HOST" c.txt /dev/null > host.log 2>&1)
for f in $CFILES "FT2 clone/FT2.CFG"; do test -s "hc/$f" || { echo "host: no $f"; exit 1; }; done
# the host reference: the saves of A (the Disk Op directory of the host build is $HOME/FT2 clone)
rm -rf host; mkdir -p "host/FT2 clone/DIR"; cp a.txt song.xm host/; head -c 300000 /dev/urandom > "host/FT2 clone/OLD.XM"
(cd host && HOME=$PWD "$HOST" a.txt /dev/null > host.log 2>&1)
REF="host/FT2 clone"
head -c 300000 /dev/urandom > old.bin; echo café > hakan.bin; head -c 4000 /dev/urandom > frag.bin

mkimg() {   # $1 fs -> $img (+ $off for mtools)
  rm -f $img; off=""
  case $1 in
    fat16) truncate -s 64M $img; mkfs.vfat -F 16 -n KGT $img > /dev/null ;;
    fat32) truncate -s 129M $img; echo 'start=2048, type=c' | sfdisk -q $img
           mkfs.vfat -F 32 -n KGT --offset 2048 $img $((128 * 1024)) > /dev/null; off=@@1M ;;
    exfat) truncate -s 256M $img; mkfs.exfat -L KGT $img > /dev/null ;;
  esac
  $FI $img put old.bin OLD.XM; $FI $img put hakan.bin Håkan.xm; $FI $img mkdir DIR
  for i in $(seq 1 300); do echo $i > f.txt; $FI $img put f.txt DIR/LONG_NAME_FILE_$i.TXT; done
  if [ $1 = fat32 ]; then
    for i in $(seq 1 600); do $FI $img put frag.bin FRAG_$i.BIN; done
    for i in $(seq 1 2 600); do mdel -i $img$off ::FRAG_$i.BIN; done
  fi
}
get() {   # $1 fs, $2 image, $3 path, $4 local
  if [ $1 = exfat ]; then $FI $2 get "$3" "$4" 2> /dev/null; else mcopy -n -i $2$off "::$3" "$4" 2> /dev/null; fi
}
has() {   # $1 fs, $2 image, $3 name in the root (a directory with /): 0 if listed
  if [ $1 = exfat ]; then $FI $2 ls / | grep -qxF "$3"
  else mdir -i $2$off "::${3%/}" > /dev/null 2>&1; fi
}
kept() {   # the files nobody touched
  for i in 1 150 300; do echo $i > f.txt; get $1 out.img "DIR/LONG_NAME_FILE_$i.TXT" k.txt && cmp -s k.txt f.txt || return 1; done
  [ $1 != fat32 ] && return 0
  for i in $(seq 2 2 600); do get $1 out.img FRAG_$i.BIN k.bin && cmp -s k.bin frag.bin || return 1; done
}
fsck_of() {
  if [ $1 = exfat ]; then fsck.exfat -n out.img 2>&1 | tail -1
  else
    ci=out.img; [ $1 = fat32 ] && { dd if=out.img of=p.img bs=1M skip=1 status=none; ci=p.img; }
    fsck.vfat -n $ci 2>&1 | tail -1
  fi
}
fail=0
for fs in fat16 fat32 exfat; do
  img=$fs.img; mkimg $fs
  for err in 0 7; do
    # A
    "$ISS" "$BIN" --file scen.txt=a.txt --file song.xm=song.xm --sd $img --sd-out out.img --sd-err $err > iss.log 2>&1 || true
    sd=$(grep "^SD cmds" iss.log); ck=$(fsck_of $fs); res=""
    rm -rf ex; mkdir -p ex/DIR
    for f in NEW.XM OLD.XM DIR/SONG.XM; do
      if get $fs out.img $f ex/$f && cmp -s ex/$f "$REF/$f"; then res="$res $f=ok"; else res="$res $f=BAD"; fail=1; fi
    done
    if kept $fs; then res="$res kept=ok"; else res="$res kept=BAD"; fail=1; fi
    case "$ck" in *"clean"*|*"files, "*) ;; *) fail=1 ;; esac
    echo "$fs err=$err A:$res | fsck: $ck"; echo "   $sd"
    case "$sd" in *"protocol-errors 0"*) ;; *) fail=1 ;; esac
    # B
    "$ISS" "$BIN" --file scen.txt=b.txt --file song.xm=song.xm --sd $img --sd-out out.img --sd-err $err --shotdir . > iss.log 2>&1 || true
    sd=$(grep "^SD cmds" iss.log); ck=$(fsck_of $fs); res=""
    if get $fs out.img Final.xm k.bin && cmp -s k.bin "$REF/NEW.XM"; then res="$res Final.xm=ok"; else res="$res Final.xm=BAD"; fail=1; fi
    if get $fs out.img "Håkan.xm 2" k.bin && cmp -s k.bin hakan.bin; then res="$res Håkan.xm_2=ok"; else res="$res Håkan.xm_2=BAD"; fail=1; fi
    if has $fs out.img "New Dir/"; then res="$res New_Dir=ok"; else res="$res New_Dir=BAD"; fail=1; fi
    for f in OLD.XM "My Song å 1.xm" Håkan.xm; do
      if has $fs out.img "$f"; then res="$res '$f'=LEFT"; fail=1; fi
    done
    if kept $fs; then res="$res kept=ok"; else res="$res kept=BAD"; fail=1; fi
    case "$ck" in *"clean"*|*"files, "*) ;; *) fail=1 ;; esac
    echo "$fs err=$err B:$res | fsck: $ck"; echo "   $sd"
    case "$sd" in *"protocol-errors 0"*) ;; *) fail=1 ;; esac
    # C
    "$ISS" "$BIN" --file scen.txt=c.txt --file song.xm=song.xm --sd $img --sd-out out.img --sd-err $err > iss.log 2>&1 || true
    sd=$(grep "^SD cmds" iss.log); ck=$(fsck_of $fs); res=""
    for f in $CFILES FT2.CFG; do
      ref="hc/$f"; [ $f = FT2.CFG ] && ref="hc/FT2 clone/FT2.CFG"
      if get $fs out.img $f k.bin && cmp -s k.bin "$ref"; then res="$res $f=ok"; else res="$res $f=BAD"; fail=1; fi
    done
    if kept $fs; then res="$res kept=ok"; else res="$res kept=BAD"; fail=1; fi
    case "$ck" in *"clean"*|*"files, "*) ;; *) fail=1 ;; esac
    case "$sd" in *"protocol-errors 0"*) ;; *) fail=1 ;; esac
    echo "$fs err=$err C:$res | fsck: $ck"; echo "   $sd"
  done
done
[ $fail = 0 ] && echo PASS || { echo FAIL; exit 1; }
