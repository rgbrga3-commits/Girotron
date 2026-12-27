#!/bin/sh
# Ensaio da imagem depois da correccao da sonda do console (2026-12-17):
#   - o desktop arranca e o relogio da barra anda (duas capturas separadas);
#   - o rasto do ciclo ("desktop loop: ...") continua a sair na RAM;
#   - (a sonda em si nao se injecta aqui: o console pede teclado/rato e o QEMU
#     deste ensaio e' sem janela -- ver _tools/tmp-qmp-keys.py).
#   uso: tmp-sonda-qemu.sh [imagem] [segundos]
set -u
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
IMG=${1:-$T/downloads/girotron-15b-llama2-final-menu7-model.img}
SECS=${2:-120}
OUT=$T/test-results
mkdir -p "$OUT"
cd "$T" || exit 1

pkill -f qemu-system-i386 >/dev/null 2>&1
sleep 2
rm -f /tmp/sq-qmp.sock /tmp/sq.ser /tmp/ram-sonda.bin "$OUT"/sonda-ro-*.ppm

setsid nohup qemu-system-i386 -name GiroTronSondaRO -machine q35 -m 1024M -smp 4 \
  -vga none -device ati-vga \
  -cpu "Opteron_G5,-avx,-fma,-f16c,-xop,-tbm,-fma4,-misalignsse,-3dnowprefetch,-nrip-save" \
  -drive file="$IMG",format=raw,if=ide,index=0,snapshot=on \
  -boot order=c,menu=off -accel tcg -device pci-ohci,id=ohci \
  -device usb-kbd -device usb-mouse \
  -display none -serial file:/tmp/sq.ser \
  -qmp unix:/tmp/sq-qmp.sock,server=on,wait=off \
  -monitor none -no-shutdown \
  >/dev/null 2>/tmp/sq.err < /dev/null &

sleep "$SECS"
python3 tmp-scrdump.py /tmp/sq-qmp.sock "$OUT/sonda-ro-1.ppm" >/dev/null 2>&1
sleep 25
python3 tmp-scrdump.py /tmp/sq-qmp.sock "$OUT/sonda-ro-2.ppm" >/dev/null 2>&1
python3 tmp-dump-ram.py /tmp/sq-qmp.sock /tmp/ram-sonda.bin
pkill -f GiroTronSondaRO >/dev/null 2>&1
echo "== capturas =="
ls -l "$OUT"/sonda-ro-*.ppm
python3 PpmToPng.py "$OUT/sonda-ro-1.ppm" "$OUT/sonda-ro-2.ppm" 2>&1 | tail -5
echo "== relogio da barra de tarefas =="
python3 Check-GiroTron-Taskbar-Clock.py "$OUT/sonda-ro-1.ppm" \
    "$OUT/sonda-ro-2.ppm" 2>&1 | tail -25
echo "== rasto do ciclo (RAM) =="
python3 tmp-scan-ram.py /tmp/ram-sonda.bin 2>&1 | tail -20
