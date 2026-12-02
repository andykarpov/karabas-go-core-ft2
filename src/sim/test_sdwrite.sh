#!/bin/sh
# Ф2: Disk Op saves on the SD2 card, in the ISS (seconds per volume). For FAT16, FAT32 and exFAT images:
# the song saved as XM: a new file, over an existing one (its clusters freed), into a directory of 300 files (the directory grows), also with --sd-err (damaged blocks both ways: every one retried). Then
# fsck of the image and the saved files compared byte for byte with the saves of the host build.
# Usage: test_sdwrite.sh <module.xm> [work dir]   (make rv32 host; make iss fatimg in src/sim first)
set -e
X=$(realpath "${1:?module}"); W=${2:-$(mktemp -d)}
R=$(cd "$(dirname "$0")/../.." && pwd)
ISS=$R/src/sim/iss; FI=$R/src/sim/fatimg; BIN=$R/build/rv32/ft2.bin; HOST=$R/build/host/ft2
mkdir -p "$W"; cd "$W"
cp "$X" song.xm
cat > s.txt <<EOF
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
# the host reference: the same saves (the Disk Op directory of the host build is $HOME/FT2 clone)
rm -rf host; mkdir -p "host/FT2 clone/DIR"; cp s.txt song.xm host/; head -c 300000 /dev/urandom > "host/FT2 clone/OLD.XM"
(cd host && HOME=$PWD "$HOST" s.txt /dev/null > host.log 2>&1)
fail=0
for fs in fat16 fat32 exfat; do
  for err in 0 7; do
    img=$fs.img; rm -f $img
    case $fs in
      fat16) truncate -s 64M $img; mkfs.vfat -F 16 -n KGT $img > /dev/null ;;
      fat32) truncate -s 256M $img; mkfs.vfat -F 32 -n KGT $img > /dev/null ;;
      exfat) truncate -s 256M $img; mkfs.exfat -L KGT $img > /dev/null ;;
    esac
    head -c 300000 /dev/urandom > old.bin
    if [ $fs != exfat ]; then
      M="env MTOOLS_SKIP_CHECK=1"
      $M mcopy -i $img old.bin ::OLD.XM; $M mmd -i $img ::DIR
      for i in $(seq 1 300); do echo $i > f.txt; $M mcopy -i $img f.txt ::DIR/LONG_NAME_FILE_$i.TXT; done
    else
      $FI $img put old.bin OLD.XM; $FI $img mkdir DIR
      for i in $(seq 1 300); do echo $i > f.txt; $FI $img put f.txt DIR/LONG_NAME_FILE_$i.TXT; done
    fi
    "$ISS" "$BIN" --file scen.txt=s.txt --file song.xm=song.xm --sd $img --sd-out out.img --sd-err $err \
      > iss.log 2>&1 || true
    sd=$(grep "^SD cmds" iss.log)
    if [ $fs = exfat ]; then ck=$(fsck.exfat -n out.img 2>&1 | tail -1); else ck=$(fsck.vfat -n out.img 2>&1 | tail -1); fi
    rm -rf ex; mkdir -p ex/DIR
    for f in NEW.XM OLD.XM DIR/SONG.XM; do
      if [ $fs = exfat ]; then $FI out.img get $f ex/$f 2> /dev/null || true
      else env MTOOLS_SKIP_CHECK=1 mcopy -i out.img ::$f ex/$f 2> /dev/null || true; fi
    done
    res=""
    for f in NEW.XM OLD.XM DIR/SONG.XM; do
      if [ -f ex/$f ] && cmp -s ex/$f "host/FT2 clone/$f"; then res="$res $f=ok"; else res="$res $f=BAD"; fail=1; fi
    done
    case "$ck" in *"0 bad"*|*"clean"*|*"files, "*) ;; *) fail=1 ;; esac
    echo "$fs err=$err:$res | fsck: $ck"
    echo "   $sd"
  done
done
[ $fail = 0 ] && echo PASS || { echo FAIL; exit 1; }
