#!/bin/sh
# Ensaio 2026-12-19 (S21): perfil HP EliteDesk 705 G1 (BIOS 2014, Radeon R7).
# Arranque com estimulo de teclado/rato (helper-key.py) e retrato da interface.
# Sem despejos de RAM (o pmemsave de 1 GB estica o relogio do convidado).
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
IMG=${1:-$T/downloads/girotron-s21-jpeg-test.img}
cd "$T" || exit 1
pkill -x qemu-system-i386 >/dev/null 2>&1
sleep 2
rm -f /tmp/el.ser /tmp/el.err /tmp/el-helper.log

setsid nohup qemu-system-i386 -name GiroTronHP21 -machine q35 -m 1024M -smp 4 \
  -vga none -device ati-vga \
  -cpu "Opteron_G5,-avx,-fma,-f16c,-xop,-tbm,-fma4,-misalignsse,-3dnowprefetch,-nrip-save" \
  -drive file="$IMG",format=raw,if=ide,index=0,snapshot=on \
  -boot order=c,menu=off -accel tcg -device pci-ohci,id=ohci \
  -device usb-kbd -device usb-mouse \
  -display none -serial file:/tmp/el.ser \
  -qmp tcp:127.0.0.1:5561,server=on,wait=off \
  -no-shutdown >/dev/null 2>/tmp/el.err < /dev/null &

sleep 5
echo "== helper-key (estimulo USB/PS2) $(date +%H:%M:%S) =="
python3 helper-key.py --port 5561 --seconds 100 --interval 1.5 --mouse --quiet \
  > /tmp/el-helper.log 2>&1
echo "== helper terminou $(date +%H:%M:%S) =="
sleep 45
echo "== interface pronta $(date +%H:%M:%S) =="
python3 tmp-qmp-shot.py test-results/s21-1.ppm 5561
python3 PpmToPng.py test-results/s21-1.ppm
echo s21-pronto
