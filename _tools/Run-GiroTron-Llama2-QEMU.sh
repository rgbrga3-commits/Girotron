#!/bin/sh
# Teste da imagem do PORTE DO LLAMA2 no QEMU do WSL, com o perfil do projeto:
#   Computador: HP EliteDesk 705 G1 - BIOS 2014 - GPU Radeon R7
# (machine q35, ati-vga, cpu Opteron_G5, 4 CPUs, 1024M, controlador OHCI).
# Headless: a interface e' provada pelo screendump (PPM) e pelo serial.
#
# Uso:
#   sh _tools/Run-GiroTron-Llama2-QEMU.sh [imagem] [segundos]
set -eu

P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
IMG=${1:-$P/_tools/downloads/girotron-15b-llama2.img}
SECS=${2:-150}
SER=/tmp/llama2-serial.log
SHOT=/tmp/llama2-screen.ppm
LOG=/tmp/llama2-qemu.log

QEMU=qemu-system-i386
command -v "$QEMU" >/dev/null || { echo "sem $QEMU no WSL" >&2; exit 1; }
[ -f "$IMG" ] || { echo "falta a imagem: $IMG" >&2; exit 1; }

DEV=$("$QEMU" -device help 2>&1 || true)
CPU=$("$QEMU" -cpu help 2>&1 || true)

VGA_ARGS="-vga none -device ati-vga"
echo "$DEV" | grep -q ati-vga || VGA_ARGS="-vga std"
CPU_ARGS=""
echo "$CPU" | grep -q Opteron_G5 || CPU_ARGS="-cpu qemu32"

echo "== QEMU WSL: $IMG (${SECS}s) =="
echo "perfil: HP EliteDesk 705 G1 / BIOS 2014 / Radeon R7"
echo "vga: $VGA_ARGS | cpu: ${CPU_ARGS:-Opteron_G5}"
rm -f "$SER" "$SHOT" "$LOG"

( echo 'cont'; sleep "$SECS"; echo "screendump $SHOT"; sleep 3; \
  echo 'info status'; echo 'quit' ) | \
"$QEMU" \
  -name "GiroTron-15b-llama2 (HP EliteDesk 705 G1 - BIOS 2014 - Radeon R7)" \
  -machine q35 -rtc base=localtime -m 1024M -smp 4 \
  $VGA_ARGS $CPU_ARGS \
  -drive file="$IMG",format=raw,if=ide,index=0,snapshot=on \
  -boot order=c,menu=off -accel tcg -device pci-ohci,id=ohci \
  -display none -serial file:"$SER" -monitor stdio -no-reboot -no-shutdown \
  >"$LOG" 2>&1 || true

echo "== serial (tail) =="
tail -n 40 "$SER" 2>/dev/null || echo "(sem serial)"
echo "== qemu log (tail) =="
tail -n 8 "$LOG" 2>/dev/null || true
echo "== screenshot =="
ls -l "$SHOT" 2>/dev/null || echo "(sem screenshot)"
