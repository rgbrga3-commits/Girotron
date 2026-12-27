#!/bin/sh
# O ciclo do desktop esta' vivo? A imagem AQUI nao pode ter a janela do Status
# aberta por teste: o protetor de ecra' anima (SCREENSAVER_STEP_TICKS), pelo que
# capturas seguidas TEM de ser diferentes se o ciclo estiver a correr.
set -u
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
IMG=${1:-$P/_tools/downloads/girotron-15b-llama2-final-menu7-model.img}
MEM=${2:-1024}
OUT=$P/_tools/test-results
mkdir -p "$OUT"
rm -f "$OUT"/vida-*.ppm /tmp/qemu-vida.ser /tmp/qemu-vida.qlog

(
  echo cont
  sleep 100
  echo "screendump $OUT/vida-100.ppm"
  sleep 30
  echo "screendump $OUT/vida-130.ppm"
  sleep 30
  echo "screendump $OUT/vida-160.ppm"
  sleep 30
  echo "screendump $OUT/vida-190.ppm"
  sleep 3
  echo quit
) | qemu-system-i386 -name GiroTronVida -machine q35 -m "${MEM}M" -smp 4 \
  -vga none -device ati-vga -cpu Opteron_G5 \
  -drive file="$IMG",format=raw,if=ide,index=0,snapshot=on \
  -boot order=c,menu=off -accel tcg -device pci-ohci,id=ohci \
  -display none -serial file:/tmp/qemu-vida.ser -monitor stdio \
  -no-reboot -no-shutdown >/tmp/qemu-vida.qlog 2>&1
echo "rc=$?"
md5sum "$OUT"/vida-*.ppm
python3 "$P/_tools/PpmToPng.py" "$OUT"/vida-100.ppm "$OUT"/vida-130.ppm \
    "$OUT"/vida-160.ppm "$OUT"/vida-190.ppm 2>&1
