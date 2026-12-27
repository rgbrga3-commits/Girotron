#!/bin/sh
# Diagnostico: a imagem nova arranca com MAIS RAM? (-m 1536)
IMG=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/downloads/girotron-15b-menu7-llama2.img
rm -f /tmp/m1536.ppm /tmp/m1536.ser /tmp/m1536.qlog
( echo cont; sleep 285; echo 'screendump /tmp/m1536.ppm'; sleep 2; echo quit ) | \
qemu-system-i386 -name GiroTron1536 -machine q35 -m 1536M -smp 4 \
  -vga none -device ati-vga -cpu Opteron_G5 \
  -drive file="$IMG",format=raw,if=ide,index=0,snapshot=on \
  -boot order=c,menu=off -accel tcg -device pci-ohci,id=ohci \
  -display none -serial file:/tmp/m1536.ser -monitor stdio -no-reboot -no-shutdown \
  >/tmp/m1536.qlog 2>&1
echo "rc=$?"
ls -l /tmp/m1536.ppm 2>/dev/null
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools && \
  python3 analyze_ppm.py /tmp/m1536.ppm 2>&1 | tail -6
echo '=== serial ==='
tail -n 10 /tmp/m1536.ser 2>/dev/null
