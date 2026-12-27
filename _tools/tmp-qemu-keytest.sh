#!/bin/sh
# O sendkey chega ao guest? Captura o ecra antes e depois de uma tecla e
# compara os dois PPM (tmp-diff-shots.py). Se forem diferentes, o teclado
# emulado chega ao GiroTron e da' para conduzir a interface sem monitor VNC.
set -u
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
IMG=${1:-$P/_tools/downloads/girotron-15b-llama2-final-menu7-model.img}
OUT=/tmp/qkey
mkdir -p "$OUT"
rm -f "$OUT"/*.ppm "$OUT"/serial.log "$OUT"/qlog

(
  echo cont
  sleep 88
  echo "screendump $OUT/antes.ppm"
  sleep 2
  echo "sendkey down"
  sleep 3
  echo "sendkey down"
  sleep 3
  echo "screendump $OUT/depois.ppm"
  sleep 2
  echo quit
) | qemu-system-i386 -name GiroTronKey -machine q35 -m 1024M -smp 4 \
  -vga none -device ati-vga -cpu Opteron_G5 \
  -drive file="$IMG",format=raw,if=ide,index=0,snapshot=on \
  -boot order=c,menu=off -accel tcg -device pci-ohci,id=ohci \
  -display none -serial file:"$OUT"/serial.log -monitor stdio \
  -no-reboot -no-shutdown >"$OUT"/qlog 2>&1
echo "rc=$?"
ls -l "$OUT"/*.ppm 2>/dev/null
cd "$P/_tools" || exit 1
python3 tmp-diff-shots.py "$OUT/antes.ppm" "$OUT/depois.ppm" 2>&1 | tail -12
