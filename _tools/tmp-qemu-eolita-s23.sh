#!/bin/sh
# Ensaio 2026-12-20 (S23): perfil HP EliteDesk 705 G1 (BIOS 2014, Radeon R7).
# Relatorio do PC real: 1366x768 no seletor do monitor, gravacao do BOOT.CFG
# (procura do ISO em c0d*p*/usb_disk*), botao FUNDO do Eolita, Associacoes com
# foco/X e o icone de som que tapava o "֍" (reiniciar/desligar).
# snapshot=on: a imagem entregavel nao e' tocada.
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
IMG=${1:-$T/downloads/girotron-15b-llama2-final-menu7-model.img}
cd "$T" || exit 1
pkill -9 -x qemu-system-i386 >/dev/null 2>&1
sleep 2
rm -f /tmp/s23.ser /tmp/s23.err /tmp/s23-helper.log

setsid nohup qemu-system-i386 -name GiroTronHP23 -machine q35 -m 1024M -smp 4 \
  -vga none -device ati-vga \
  -cpu "Opteron_G5,-avx,-fma,-f16c,-xop,-tbm,-fma4,-misalignsse,-3dnowprefetch,-nrip-save" \
  -drive file="$IMG",format=raw,if=ide,index=0,snapshot=on \
  -boot order=c,menu=off -accel tcg -device pci-ohci,id=ohci \
  -device usb-kbd -device usb-mouse \
  -display none -serial file:/tmp/s23.ser \
  -qmp tcp:127.0.0.1:5563,server=on,wait=off \
  -no-shutdown >/dev/null 2>/tmp/s23.err < /dev/null &

sleep 5
echo "== helper-key (estimulo USB/PS2) $(date +%H:%M:%S) =="
python3 helper-key.py --port 5563 --seconds 100 --interval 1.5 --mouse --quiet \
  > /tmp/s23-helper.log 2>&1
echo "== helper terminou $(date +%H:%M:%S) =="
sleep 45
echo "== interface pronta $(date +%H:%M:%S) =="
python3 tmp-qmp-shot.py test-results/s23-1.ppm 5563
python3 PpmToPng.py test-results/s23-1.ppm
echo s23-pronto
