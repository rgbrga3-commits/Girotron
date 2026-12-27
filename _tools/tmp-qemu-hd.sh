#!/bin/sh
# Corre a imagem com um disco de dados SATA (index=1) e captura o ecra.
set -eu
IMG=$1
DATA=$2
SECS=${3:-110}
rm -f /tmp/qhd.ppm
( echo cont; sleep "$SECS"; echo "screendump /tmp/qhd.ppm"; sleep 2; echo quit ) | \
qemu-system-i386 -name GiroTronHD -machine q35 -m 1024M -smp 4 \
  -vga none -device ati-vga -cpu Opteron_G5 \
  -drive file="$IMG",format=raw,if=ide,index=0,snapshot=on \
  -drive file="$DATA",format=raw,if=ide,index=1,snapshot=on \
  -boot order=c,menu=off -accel tcg -device pci-ohci,id=ohci \
  -display none -serial file:/tmp/qhd.ser -monitor stdio \
  -no-reboot -no-shutdown >/tmp/qhd.qlog 2>&1 || true
ls -l /tmp/qhd.ppm 2>/dev/null
python3 /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/ppm2png.py /tmp/qhd.ppm \
  /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/test-results/hd-test.png 2>&1 | tail -1
python3 /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/analyze_ppm.py /tmp/qhd.ppm 2>&1 | tail -3