#!/bin/sh
# Teste QEMU do ADIAMENTO da sonda de volumes (2026-12-16): capturas em varios
# instantes, para ver o painel do Gerenciador de Status ANTES e DEPOIS do prazo
# de seguranca (EOLITE_BOOT_SCAN_DELAY = 90 s contados do inicio da interface).
# Usa a imagem de teste (com a janela do Status aberta no arranque).
set -u
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
IMG=${1:-$P/_tools/downloads/girotron-15b-llama2-final-menu7-model.img}
MEM=${2:-1024}
OUT=$P/_tools/test-results
mkdir -p "$OUT"
rm -f "$OUT"/sonda-*.ppm /tmp/qemu-sonda.ser /tmp/qemu-sonda.qlog

(
  echo cont
  sleep 100
  echo "screendump $OUT/sonda-100.ppm"
  sleep 40
  echo "screendump $OUT/sonda-140.ppm"
  sleep 60
  echo "screendump $OUT/sonda-200.ppm"
  sleep 40
  echo "screendump $OUT/sonda-240.ppm"
  sleep 3
  echo quit
) | qemu-system-i386 -name GiroTronSonda -machine q35 -m "${MEM}M" -smp 4 \
  -vga none -device ati-vga -cpu Opteron_G5 \
  -drive file="$IMG",format=raw,if=ide,index=0,snapshot=on \
  -boot order=c,menu=off -accel tcg -device pci-ohci,id=ohci \
  -display none -serial file:/tmp/qemu-sonda.ser -monitor stdio \
  -no-reboot -no-shutdown >/tmp/qemu-sonda.qlog 2>&1
echo "rc=$?"
ls -l "$OUT"/sonda-*.ppm 2>/dev/null
python3 "$P/_tools/PpmToPng.py" "$OUT"/sonda-100.ppm "$OUT"/sonda-140.ppm \
    "$OUT"/sonda-200.ppm "$OUT"/sonda-240.ppm 2>&1
