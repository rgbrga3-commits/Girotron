#!/bin/sh
# Arranque no QEMU do WSL com selecao do menu de arranque, capturas e teclas.
# Uso: sh _tools/Run-GiroTron-WSL-Boot-Test.sh [imagem] [prefixo] [entrada]
set -eu

PROJECT=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
IMAGE=${1:-$PROJECT/_tools/downloads/girotron-15b-eolita-subparticoes.img}
PREFIX=${2:-boot}
ENTRY=${3:-2}
OUTDIR=$PROJECT/_tools/test-results
MENU_WAIT=${MENU_WAIT:-5}
BOOT_WAIT=${BOOT_WAIT:-300}
CLOCK_GAP=${CLOCK_GAP:-20}
MENU_SELECT=${MENU_SELECT:-0}

mkdir -p "$OUTDIR"
SERIAL=$OUTDIR/$PREFIX.serial.log
MENU=$OUTDIR/$PREFIX-menu.ppm
S1=$OUTDIR/$PREFIX-s1.ppm
S2=$OUTDIR/$PREFIX-s2.ppm
S3=$OUTDIR/$PREFIX-s3.ppm
rm -f "$SERIAL" "$MENU" "$S1" "$S2" "$S3"

echo "image=$IMAGE prefix=$PREFIX entry=$ENTRY"

{
	sleep "$MENU_WAIT"
	if [ "$MENU_SELECT" = "1" ]; then
		echo "screendump $MENU"
		echo "sendkey spc"
		sleep 2
		echo "sendkey $ENTRY"
		sleep 2
		echo "sendkey ret"
	fi
	sleep "$BOOT_WAIT"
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
	-name "Computador: HP EliteDesk 705 G1,, BIOS de 2014 e Radeon R7" \
	-machine q35 \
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
sha256sum "$MENU" "$S1" "$S2" "$S3" 2>&1 || true
echo "--- serial: marcas de interface/entrada ---"
grep -E "launching desktop|first framebuffer frame|kbdmux|usb_hid|iniciando input|Eolita|girotron" "$SERIAL" 2>/dev/null | tail -8 || true
echo "--- serial: ultimas linhas ---"
tail -12 "$SERIAL" 2>/dev/null || true