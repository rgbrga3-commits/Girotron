#!/bin/sh
# Arranca a imagem de teste FAT no QEMU do WSL com DOIS discos:
#   index 0: imagem do sistema (snapshot, nunca grava no ficheiro)
#   index 1: disco FAT32 com o modelo (GRAVAVEL, para o guest gravar RESPOSTA.TXT)
set -eu

P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
IMG=$P/_tools/downloads/girotron-15b-llama2-fat.img
SRC=$P/_tools/downloads/girotron-llm-model-disk.img
DATA=/tmp/giro-llm-work.img
SER=/tmp/llama2-fat-serial.log
LOG=/tmp/llama2-fat-qemu.log

[ -f "$IMG" ] || { echo "falta $IMG" >&2; exit 1; }
[ -f "$SRC" ] || { echo "falta $SRC" >&2; exit 1; }

cp -f "$SRC" "$DATA"
rm -f "$SER" "$LOG"

setsid qemu-system-i386 \
  -name "GiroTron-15b-llama2-FAT (HP EliteDesk 705 G1 - BIOS 2014 - Radeon R7)" \
  -machine q35 -rtc base=localtime -m 1024M -smp 4 \
  -vga none -device ati-vga -cpu Opteron_G5 \
  -drive file="$IMG",format=raw,if=ide,index=0,snapshot=on \
  -drive file="$DATA",format=raw,if=ide,index=1 \
  -boot order=c,menu=off -accel tcg -device pci-ohci \
  -display none -serial file:"$SER" -monitor none -no-reboot -no-shutdown \
  >"$LOG" 2>&1 </dev/null &
echo "qemu pid=$!"
echo "serial: $SER"
echo "disco FAT gravavel: $DATA"