#!/bin/sh
# Arranca o QEMU DESTACADO (setsid: nao morre com o SIGHUP da shell que o
# lancou) com QMP em /tmp/qhold.sock, para depois se despejar a RAM com
# tmp-dump-ram.py. Perfil HP EliteDesk 705 G1 (q35 + ATI + OHCI), com as
# features que o TCG nao implementa desligadas (AVX/FMA/XOP/TBM), senao o
# kernel e' derrubado em 16-85 s.
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools || exit 1
IMG=${1:-downloads/girotron-15b-llama2-final-menu7-model.img}
pkill -f "GiroTronHold" >/dev/null 2>&1
rm -f /tmp/qhold.sock /tmp/qhold.ser
setsid nohup qemu-system-i386 -name GiroTronHold -machine q35 -m 1024M -smp 4 \
  -vga none -device ati-vga \
  -cpu "Opteron_G5,-avx,-fma,-f16c,-xop,-tbm,-fma4,-misalignsse,-3dnowprefetch,-nrip-save" \
  -drive file="$IMG",format=raw,if=ide,index=0,snapshot=on \
  -boot order=c,menu=off -accel tcg -device pci-ohci,id=ohci \
  -device usb-kbd -device usb-mouse \
  -display none -serial file:/tmp/qhold.ser \
  -qmp unix:/tmp/qhold.sock,server=on,wait=off \
  -monitor none -no-shutdown \
  >/dev/null 2>/tmp/qhold.err < /dev/null &
sleep 3
echo "qemu lancado (pid $!)"
ps ax | grep GiroTronHold | grep -v grep | wc -l