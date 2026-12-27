#!/bin/sh
# Sessao QEMU interactiva (fica a correr): QMP + monitor HMP em sockets unix,
# para se testar tecla a tecla sem reiniciar o guest (o arranque TCG leva ~150 s).
# Perfil HP EliteDesk 705 G1 (q35 + ati-vga + OHCI), Opteron_G5 sem AVX/FMA.
set -u
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools || exit 1
IMG=${1:-downloads/girotron-15b-llama2-final-menu7-model.img}
pkill -f qemu-system-i386 >/dev/null 2>&1
sleep 2
rm -f /tmp/sr2-qmp.sock /tmp/sr2-mon.sock /tmp/sr2.ser
setsid nohup qemu-system-i386 -name GiroTronLive -machine q35 -m 1024M -smp 4 \
  -vga none -device ati-vga \
  -cpu "Opteron_G5,-avx,-fma,-f16c,-xop,-tbm,-fma4,-misalignsse,-3dnowprefetch,-nrip-save" \
  -drive file="$IMG",format=raw,if=ide,index=0,snapshot=on \
  -boot order=c,menu=off -accel tcg -device pci-ohci,id=ohci \
  -device usb-kbd -device usb-mouse \
  -display none -serial file:/tmp/sr2.ser \
  -qmp unix:/tmp/sr2-qmp.sock,server=on,wait=off \
  -monitor unix:/tmp/sr2-mon.sock,server=on,wait=off \
  -no-shutdown >/dev/null 2>/tmp/sr2.err < /dev/null &
sleep 3
pgrep -f GiroTronLive | head -2
echo "sessao lancada"