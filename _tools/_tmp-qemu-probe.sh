#!/bin/sh
# Sonda rapida: arranca o QEMU 8s em foreground e mostra stderr (diagnostico).
IMG=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/downloads/girotron-15b-llama2-fat.img
DATA=/tmp/giro-llm-work.img
rm -f /tmp/probe-ser.log
timeout 30 qemu-system-i386 \
  -machine q35 -m 1024M -smp 4 \
  -vga none -device ati-vga -cpu Opteron_G5 \
  -drive file="$IMG",format=raw,if=ide,index=0,snapshot=on \
  -device ich9-ahci,id=ahci \
  -drive file="$DATA",format=raw,if=none,id=sata0 \
  -device ide-hd,drive=sata0,bus=ahci.0,id=ahcidata \
  -device pci-ohci -accel tcg -boot order=c,menu=off \
  -display none -serial file:/tmp/probe-ser.log -monitor none -no-reboot -no-shutdown
echo "RC=$?"
echo "=== SER bytes ==="
wc -c /tmp/probe-ser.log
tail -n 8 /tmp/probe-ser.log