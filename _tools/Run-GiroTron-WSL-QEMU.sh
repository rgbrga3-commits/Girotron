#!/bin/sh
# Corre uma imagem GiroTron no QEMU do WSL (TCG, sem KVM) com o perfil
# "HP EliteDesk 705 G1" e guarda capturas via `screendump`.
#
# Uso:
#   BOOT_SECONDS=95 bash _tools/Run-GiroTron-WSL-QEMU.sh [imagem] [saida] [prefixo]
set -eu

PROJECT=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
IMAGE=${1:-$PROJECT/_tools/downloads/girotron-15b-hid-proof-ohci-interrupt-idle-v1.img}
OUTDIR=${2:-$PROJECT/_tools/test-results}
PREFIX=${3:-wsl-15b}
BOOT_SECONDS=${BOOT_SECONDS:-95}
QEMU_MACHINE=${QEMU_MACHINE:-q35}

mkdir -p "$OUTDIR"
SERIAL=$OUTDIR/$PREFIX.serial.log
DEBUGCON=$OUTDIR/$PREFIX.debugcon.log
SHOT_A=$OUTDIR/$PREFIX-a.ppm
SHOT_B=$OUTDIR/$PREFIX-b.ppm
rm -f "$SERIAL" "$DEBUGCON" "$SHOT_A" "$SHOT_B"

echo "image=$IMAGE"
echo "boot_seconds=$BOOT_SECONDS"
qemu-system-i386 --version | head -1

{
	sleep "$BOOT_SECONDS"
	echo "screendump $SHOT_A"
	sleep 4
	echo "screendump $SHOT_B"
	sleep 1
	echo "quit"
} | qemu-system-i386 \
	-name "Computador: HP EliteDesk 705 G1 - BIOS 2014 - Radeon R7" \
	-machine "$QEMU_MACHINE" \
	-rtc base=localtime \
	-m 1024M -smp 4 \
	-vga none -device ati-vga \
	-drive "file=$IMAGE,format=raw,if=ide,index=0,snapshot=on" \
	-boot order=c,menu=off \
	-accel tcg,thread=multi \
	-cpu Opteron_G5 \
	-device pci-ohci,id=ohci \
	-device usb-kbd,bus=ohci.0,port=1,id=usbkbd \
	-device usb-mouse,bus=ohci.0,port=2,id=usbmouse \
	-display none \
	-serial "file:$SERIAL" \
	-debugcon "file:$DEBUGCON" \
	-global isa-debugcon.iobase=0xe9 \
	-monitor stdio \
	-no-reboot || echo "qemu saiu com codigo $?"

echo "--- ficheiros ---"
ls -l "$SERIAL" "$DEBUGCON" "$SHOT_A" "$SHOT_B" 2>&1 || true
echo "--- serial (primeiros 1500 bytes) ---"
head -c 1500 "$SERIAL" 2>/dev/null || true
echo
echo "--- debugcon (primeiros 1500 bytes) ---"
head -c 1500 "$DEBUGCON" 2>/dev/null || true
echo