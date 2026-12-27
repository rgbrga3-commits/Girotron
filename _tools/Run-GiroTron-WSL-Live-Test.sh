#!/bin/sh
# Teste "ao vivo" no QEMU do WSL: arranca a imagem, captura o ecra, verifica se
# o relogio avanca (duas capturas separadas) e se uma tecla produz mudanca.
#
# Uso:
#   bash _tools/Run-GiroTron-WSL-Live-Test.sh [imagem] [prefixo]
set -eu

PROJECT=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
IMAGE=${1:-$PROJECT/_tools/downloads/girotron-15b-hid-proof-ohci-interrupt-idle-v1.img}
PREFIX=${2:-wsl-live}
OUTDIR=$PROJECT/_tools/test-results
BOOT_SECONDS=${BOOT_SECONDS:-100}
CLOCK_GAP=${CLOCK_GAP:-30}
QEMU_MACHINE=${QEMU_MACHINE:-q35}

mkdir -p "$OUTDIR"
SERIAL=$OUTDIR/$PREFIX.serial.log
S1=$OUTDIR/$PREFIX-s1.ppm
S2=$OUTDIR/$PREFIX-s2.ppm
S3=$OUTDIR/$PREFIX-s3.ppm
rm -f "$SERIAL" "$S1" "$S2" "$S3"

echo "image=$IMAGE prefix=$PREFIX boot=$BOOT_SECONDS gap=$CLOCK_GAP"

{
	sleep "$BOOT_SECONDS"
	echo "screendump $S1"
	sleep "$CLOCK_GAP"
	echo "screendump $S2"
	sleep 2
	echo "sendkey tab"
	sleep 2
	echo "sendkey a"
	sleep 3
	echo "screendump $S3"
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
	-monitor stdio \
	-no-reboot || echo "qemu saiu com codigo $?"

echo "--- hashes das capturas ---"
sha256sum "$S1" "$S2" "$S3" 2>&1 || true
echo "--- serial: marcas de interface/entrada ---"
grep -E "launching desktop|first framebuffer frame|kbdmux|usb_hid log|rato USB|iniciando input" "$SERIAL" 2>/dev/null | tail -8 || true
echo "--- serial: ultimas linhas ---"
tail -4 "$SERIAL" 2>/dev/null || true