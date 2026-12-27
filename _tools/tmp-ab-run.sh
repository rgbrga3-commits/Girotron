#!/bin/sh
# Ensaio A/B do rasto do usbd: arranca a imagem, espera, despeja a RAM e conta
# as linhas "setup device/endpoint" e as truncagens do girotron-hdc.log.
#   uso: tmp-ab-run.sh <imagem> <segundos> <etiqueta>
set -u
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
IMG=${1:-$T/downloads/girotron-15b-llama2-final-menu7-model.img}
SECS=${2:-90}
TAG=${3:-ab}
cd "$T" || exit 1

pkill -f qemu-system-i386 >/dev/null 2>&1
sleep 2
rm -f /tmp/ab-qmp.sock /tmp/ab.ser /tmp/ram-$TAG.bin

setsid nohup qemu-system-i386 -name GiroTronAB -machine q35 -m 1024M -smp 4 \
  -vga none -device ati-vga \
  -cpu "Opteron_G5,-avx,-fma,-f16c,-xop,-tbm,-fma4,-misalignsse,-3dnowprefetch,-nrip-save" \
  -drive file="$IMG",format=raw,if=ide,index=0,snapshot=on \
  -boot order=c,menu=off -accel tcg -device pci-ohci,id=ohci \
  -device usb-kbd -device usb-mouse \
  -display none -serial file:/tmp/ab.ser \
  -qmp unix:/tmp/ab-qmp.sock,server=on,wait=off \
  -monitor none -no-shutdown \
  >/dev/null 2>/tmp/ab-$TAG.err < /dev/null &

sleep "$SECS"
python3 tmp-scrdump.py /tmp/ab-qmp.sock /tmp/ab-$TAG.ppm >/dev/null 2>&1
python3 tmp-dump-ram.py /tmp/ab-qmp.sock /tmp/ram-$TAG.bin
pkill -f GiroTronAB >/dev/null 2>&1
echo "== resultado $TAG =="
python3 tmp-scan-ram.py /tmp/ram-$TAG.bin