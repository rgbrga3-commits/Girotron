#!/bin/sh
# Teste QEMU da ORDEM DE ARRANQUE da entrada (HP EliteDesk 705 G1 / BIOS 2014 /
# Radeon R7): captura a pagina inicial e o serial, para ver quando e' que a
# sonda de volumes do Eolita arranca.
#
# Prova esperada (2026-12-16): a sonda NAO arranca no inicio do arranque --
# so' aos EOLITE_BOOT_SCAN_DELAY segundos, ou quando houver evento de entrada.
# Ficheiros: /tmp/qemu-entrada.ser (serial) e test-results/entrada-home.ppm.
set -u
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
IMG=${1:-$P/_tools/downloads/girotron-15b-llama2-final-menu7-model.img}
MEM=${2:-1024}
BOOT=${3:-115}
EXTRA=${4:-75}
OUT=$P/_tools/test-results
mkdir -p "$OUT"
rm -f "$OUT"/entrada-home.ppm /tmp/qemu-entrada.ser /tmp/qemu-entrada.qlog

(
  echo cont
  sleep "$BOOT"
  echo "screendump $OUT/entrada-home.ppm"
  sleep "$EXTRA"
  echo quit
) | qemu-system-i386 -name GiroTronEntrada -machine q35 -m "${MEM}M" -smp 4 \
  -vga none -device ati-vga -cpu Opteron_G5 \
  -drive file="$IMG",format=raw,if=ide,index=0,snapshot=on \
  -boot order=c,menu=off -accel tcg -device pci-ohci,id=ohci \
  -display none -serial file:/tmp/qemu-entrada.ser -monitor stdio \
  -no-reboot -no-shutdown >/tmp/qemu-entrada.qlog 2>&1
echo "rc=$?"
grep -n -e "sonda de volumes" -e "leitor de entrada" -e "kbdmux" \
    -e "entrada completa" /tmp/qemu-entrada.ser | tail -14
