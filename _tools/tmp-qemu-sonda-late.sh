#!/bin/sh
# Igual ao tmp-qemu-sonda.sh mas com capturas MAIS TARDE (o boot da QEMU
# demora ~110 s; o prazo de entrada da sonda e' 90 s DEPOIS do 1.º frame, logo
# os instantes 100-240 s caem quase todos antes do portao abrir).
# Uso: sh tmp-qemu-sonda-late.sh [imagem] [MB]
set -u
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
IMG=${1:-$P/_tools/downloads/girotron-15b-llama2-final-menu7-model.img}
MEM=${2:-1024}
OUT=$P/_tools/test-results
mkdir -p "$OUT"
rm -f "$OUT"/sonda-late-*.ppm /tmp/qemu-sonda-late.ser /tmp/qemu-sonda-late.qlog

(
  echo cont
  sleep 220
  echo "screendump $OUT/sonda-late-220.ppm"
  sleep 60
  echo "screendump $OUT/sonda-late-280.ppm"
  sleep 60
  echo "screendump $OUT/sonda-late-340.ppm"
  sleep 60
  echo "screendump $OUT/sonda-late-400.ppm"
  sleep 3
  echo quit
) | qemu-system-i386 -name GiroTronSondaLate -machine q35 -m "${MEM}M" -smp 4 \
  -vga none -device ati-vga -cpu Opteron_G5 \
  -drive file="$IMG",format=raw,if=ide,index=0,snapshot=on \
  -boot order=c,menu=off -accel tcg -device pci-ohci,id=ohci \
  -display none -serial file:/tmp/qemu-sonda-late.ser -monitor stdio \
  -no-reboot -no-shutdown >/tmp/qemu-sonda-late.qlog 2>&1
echo "rc=$?"
md5sum "$OUT"/sonda-late-*.ppm
python3 "$P/_tools/PpmToPng.py" "$OUT"/sonda-late-220.ppm \
    "$OUT"/sonda-late-280.ppm "$OUT"/sonda-late-340.ppm \
    "$OUT"/sonda-late-400.ppm 2>&1
