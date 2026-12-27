#!/bin/sh
# Serie temporal de screendumps do GiroTron no QEMU (WSL), para encontrar a
# janela em que o DESKTOP esta' visivel (antes de o protetor de ecra' entrar).
# Nao envia teclas antes do ultimo shot (para nao mexer no estado).
#
# Uso: tmp-qemu-timeline.sh [img] [memMB]
set -u
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
IMG=${1:-$P/_tools/downloads/girotron-15b-llama2-final-menu7-model.img}
MEM=${2:-1024}
OUT=$P/_tools/test-results
mkdir -p "$OUT"
rm -f "$OUT"/tl-*.ppm "$OUT"/tl-*.png /tmp/qemu-tl.ser /tmp/qemu-tl.qlog

(
  echo cont
  sleep 70
  echo "screendump $OUT/tl-070.ppm"
  sleep 20
  echo "screendump $OUT/tl-090.ppm"
  sleep 20
  echo "screendump $OUT/tl-110.ppm"
  sleep 20
  echo "screendump $OUT/tl-130.ppm"
  sleep 20
  echo "screendump $OUT/tl-150.ppm"
  sleep 20
  # tecla qualquer acorda o protetor de ecra'
  echo "sendkey shift"
  sleep 3
  echo "screendump $OUT/tl-173-acordado.ppm"
  sleep 2
  echo quit
) | qemu-system-i386 -name GiroTronTL -machine q35 -m "${MEM}M" -smp 4 \
  -vga none -device ati-vga -cpu Opteron_G5 \
  -drive file="$IMG",format=raw,if=ide,index=0,snapshot=on \
  -boot order=c,menu=off -accel tcg -device pci-ohci,id=ohci \
  -display none -serial file:/tmp/qemu-tl.ser -monitor stdio \
  -no-reboot -no-shutdown >/tmp/qemu-tl.qlog 2>&1
echo "rc=$?"
ls -l "$OUT"/tl-*.ppm 2>/dev/null
python3 "$P/_tools/PpmToPng.py" "$OUT"/tl-*.ppm 2>&1