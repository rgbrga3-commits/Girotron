#!/bin/sh
# Ensaio 2026-12-20 (S22): perfil HP EliteDesk 705 G1 (BIOS 2014, Radeon R7).
# Configuracao do monitor (VBE): janela no clique da resolucao, IMPLANTAR
# grava o BOOT.CFG (snapshot=on: a imagem entregavel nao e' tocada) e o modal
# de reinicio temporizado reinicia o convidado no modo escolhido.
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
IMG=${1:-$T/downloads/girotron-15b-llama2-final-menu7-model.img}
cd "$T" || exit 1
pkill -9 -x qemu-system-i386 >/dev/null 2>&1
sleep 2
rm -f /tmp/s22.ser /tmp/s22.err /tmp/s22-helper.log

setsid nohup qemu-system-i386 -name GiroTronHP22 -machine q35 -m 1024M -smp 4 \
  -vga none -device ati-vga \
  -cpu "Opteron_G5,-avx,-fma,-f16c,-xop,-tbm,-fma4,-misalignsse,-3dnowprefetch,-nrip-save" \
  -drive file="$IMG",format=raw,if=ide,index=0,snapshot=on \
  -boot order=c,menu=off -accel tcg -device pci-ohci,id=ohci \
  -device usb-kbd -device usb-mouse \
  -display none -serial file:/tmp/s22.ser \
  -qmp tcp:127.0.0.1:5562,server=on,wait=off \
  -no-shutdown >/dev/null 2>/tmp/s22.err < /dev/null &

sleep 5
echo "== helper-key (estimulo USB/PS2) $(date +%H:%M:%S) =="
python3 helper-key.py --port 5562 --seconds 100 --interval 1.5 --mouse --quiet \
  > /tmp/s22-helper.log 2>&1
echo "== helper terminou $(date +%H:%M:%S) =="
sleep 45
echo "== interface pronta $(date +%H:%M:%S) =="
python3 tmp-qmp-shot.py test-results/s22-1.ppm 5562
python3 PpmToPng.py test-results/s22-1.ppm
echo s22-pronto
