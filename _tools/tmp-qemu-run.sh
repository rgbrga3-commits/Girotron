#!/bin/sh
# Corrida generica: tmp-qemu-run.sh <img> [memMB] [secs]
IMG=$1
MEM=${2:-1024}
SECS=${3:-255}
SHOT=/tmp/qshot.ppm
rm -f "$SHOT" /tmp/qshot.ser /tmp/qshot.qlog
( echo cont; sleep "$SECS"; echo "screendump $SHOT"; sleep 2; echo quit ) | \
qemu-system-i386 -name GiroTronCtrl -machine q35 -m "${MEM}M" -smp 4 \
  -vga none -device ati-vga -cpu Opteron_G5 \
  -drive file="$IMG",format=raw,if=ide,index=0,snapshot=on \
  -boot order=c,menu=off -accel tcg -device pci-ohci,id=ohci \
  -display none -serial file:/tmp/qshot.ser -monitor stdio -no-reboot -no-shutdown \
  >/tmp/qshot.qlog 2>&1
echo "rc=$?"
ls -l "$SHOT" 2>/dev/null
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools && \
  python3 analyze_ppm.py "$SHOT" 2>&1 | tail -6
