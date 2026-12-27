#!/bin/sh
# Arranque no QEMU com Intel HDA e teste do Player de audio.
#
# Faz o mesmo que o script de arranque com intel-hda, mas depois do arranque
# abre a janela do Player (ALT+P), manda reproduzir (espaco), tira capturas e
# le o log do player no serial. Prova visual: o dock mostra a letra P, a janela
# do Player desenha botoes/progresso/volume e o estado muda para "tocando".
set -eu

PROJECT=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
IMAGE=${1:-/tmp/girotron-15b-audio-diag.img}
PREFIX=${2:-player}
OUTDIR=$PROJECT/_tools/test-results
MENU_WAIT=${MENU_WAIT:-12}
BOOT_WAIT=${BOOT_WAIT:-110}
net_args=""

mkdir -p "$OUTDIR"
SERIAL=$OUTDIR/$PREFIX.serial.log
P1=$OUTDIR/$PREFIX-p1.ppm
P2=$OUTDIR/$PREFIX-p2.ppm
P3=$OUTDIR/$PREFIX-p3.ppm
P4=$OUTDIR/$PREFIX-p4.ppm
P5=$OUTDIR/$PREFIX-p5.ppm
rm -f "$SERIAL" "$P1" "$P2" "$P3" "$P4" "$P5"

{
	sleep "$MENU_WAIT"
	sleep "$BOOT_WAIT"
	echo "screendump $P1"
	sleep 2
	# ALT+P abre o Player de audio (duas vezes: a primeira pode chegar antes
	# de o desktop estar pronto em maquinas lentas).
	echo "sendkey alt-p"
	sleep 5
	echo "sendkey alt-p"
	sleep 6
	echo "screendump $P2"
	# Espaco: play na janela do Player (tem de aparecer "tocando" e a barra a andar).
	echo "sendkey spc"
	sleep 1
	echo "screendump $P3"
	# Seta direita: volume +5% (prova que as setas chegam ao Player e nao ao dock).
	echo "sendkey right"
	sleep 1
	echo "sendkey right"
	sleep 1
	echo "sendkey right"
	sleep 5
	echo "screendump $P4"
	sleep 1
	# Rato: o monitor move o cursor (funciona com rato PS/2; com USB pode nao
	# chegar, mas a captura diz se o ponteiro se mexeu).
	echo "mouse_move 260 220"
	sleep 2
	echo "screendump $P5"
	sleep 1
	echo "quit"
} | qemu-system-i386 \
	-name "Computador: HP EliteDesk 705 G1,, BIOS de 2014 e Radeon R7" \
	-machine q35 \
	-device intel-hda \
	-device hda-duplex \
	-rtc base=localtime \
	-m 1024M -smp 4 \
	-vga none -device ati-vga \
	-drive file="$IMAGE",format=raw,if=ide,index=0,snapshot=on \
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

echo "--- capturas ---"
sha256sum "$P1" "$P2" "$P3" "$P4" 2>&1 || true
echo "--- serial: audio/player ---"
grep -aE "HDAudio|som de abertura|hdaudio: codec" "$SERIAL" 2>/dev/null | head -10 || true