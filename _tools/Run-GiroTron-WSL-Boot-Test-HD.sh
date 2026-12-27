#!/bin/sh
# Arranque no QEMU do WSL com disco AHCI (FAT32) e placa de rede opcional.
#
# Complementa o Run-GiroTron-WSL-Boot-Test.sh: acrescenta um disco de dados
# ligado ao AHCI (para validar a montagem do Eolita) e uma NIC emulada (para
# validar o netinit/inet). O WSL1 nao tem servidor X, por isso o QEMU corre com
# `-display none` e a prova visual sao as capturas do monitor (screendump).
#
# Uso:
#   sh _tools/Run-GiroTron-WSL-Boot-Test-HD.sh <imagem> <prefixo> [entrada]
#
# Variaveis: MENU_WAIT, BOOT_WAIT, CLOCK_GAP, DATA_IMAGE, NET_MODEL,
#            AHCI (1/0), MENU_SELECT
set -eu

PROJECT=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
IMAGE=${1:-$PROJECT/_tools/downloads/girotron-15b-kbd-mouse-fix.img}
PREFIX=${2:-hd}
ENTRY=${3:-2}
OUTDIR=$PROJECT/_tools/test-results
MENU_WAIT=${MENU_WAIT:-5}
BOOT_WAIT=${BOOT_WAIT:-300}
CLOCK_GAP=${CLOCK_GAP:-20}
MENU_SELECT=${MENU_SELECT:-0}
DATA_IMAGE=${DATA_IMAGE:-$OUTDIR/girotron-hd-fat32-64m.img}
NET_MODEL=${NET_MODEL:-e1000}
AHCI=${AHCI:-1}
AHCI_CTRL=""

mkdir -p "$OUTDIR"
SERIAL=$OUTDIR/$PREFIX.serial.log
MENU=$OUTDIR/$PREFIX-menu.ppm
S1=$OUTDIR/$PREFIX-s1.ppm
S2=$OUTDIR/$PREFIX-s2.ppm
S3=$OUTDIR/$PREFIX-s3.ppm
rm -f "$SERIAL" "$MENU" "$S1" "$S2" "$S3"

echo "image=$IMAGE prefix=$PREFIX data=$DATA_IMAGE net=$NET_MODEL ahci=$AHCI"

DISK_ARGS=""
if [ -n "$DATA_IMAGE" ] && [ -f "$DATA_IMAGE" ]; then
    if [ "$AHCI" = "1" ]; then
        # bootindex=9 no disco de dados: sem isto o SeaBIOS arranca do AHCI
        # (vazio) em vez da imagem no IDE -- foi o que aconteceu no 1.o teste.
        DISK_ARGS="-device ich9-ahci,id=ahci \
            -drive file=$DATA_IMAGE,format=raw,if=none,id=sata0,snapshot=on \
            -device ide-hd,drive=sata0,bus=ahci.0,id=ahcidata,bootindex=9"
    elif [ "$AHCI" = "2" ]; then
        # Imagem E disco de dados no mesmo AHCI (portas 0 e 1): e o caminho do
        # HP EliteDesk 705 G1 (SATA/AHCI) e a unica forma de o SeaBIOS arrancar
        # da imagem sem depender do IDE legacy do q35. O controlador tem de ser
        # declarado ANTES dos discos (o QEMU resolve os `bus=ahci.N` pela ordem
        # da linha de comando).
        BOOT_MODE=ahci
        AHCI_CTRL="-device ich9-ahci,id=ahci"
        DISK_ARGS="-drive file=$DATA_IMAGE,format=raw,if=none,id=sata0,snapshot=on \
            -device ide-hd,drive=sata0,bus=ahci.0,id=ahcidata,bootindex=2"
    else
        DISK_ARGS="-drive file=$DATA_IMAGE,format=raw,if=ide,index=1,snapshot=on"
    fi
fi

NET_ARGS=""
if [ -n "$NET_MODEL" ]; then
    NET_ARGS="-netdev user,id=net0 -device $NET_MODEL,netdev=net0"
fi

# Pendrive USB (opcional): usa o MESMO script /etc/devmand/scripts/block que os
# discos ATA/AHCI, pelo que valida a mesma cadeia (devman -> nos -> Eolita).
USB_ARGS=""
if [ "${USB_DISK:-0}" = "1" ] && [ -f "$DATA_IMAGE" ]; then
    USB_ARGS="-drive file=$DATA_IMAGE,format=raw,if=none,id=stick,snapshot=on \
        -device usb-storage,drive=stick,bus=ohci.0,port=3,id=usbstick"
fi

# Onde vive a imagem de arranque. No modo AHCI=2 fica tambem no AHCI (porta 0),
# com bootindex=1, para o BIOS arrancar sempre dela.
if [ "${BOOT_MODE:-}" = "ahci" ]; then
    BOOT_ARGS="-drive file=$IMAGE,format=raw,if=none,id=boot0,snapshot=on \
        -device ide-hd,drive=boot0,id=ideboot,bootindex=1"
else
    BOOT_ARGS="-drive file=$IMAGE,format=raw,if=ide,index=0,snapshot=on"
fi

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
	$AHCI_CTRL \
	$BOOT_ARGS \
	$DISK_ARGS \
	-boot order=c,menu=off \
	-accel tcg,thread=multi \
	-cpu Opteron_G5 \
	-device pci-ohci,id=ohci \
	-device usb-kbd,bus=ohci.0,port=1,id=usbkbd \
	-device usb-mouse,bus=ohci.0,port=2,id=usbmouse \
	$USB_ARGS \
	$NET_ARGS \
	-display none \
	-serial "file:$SERIAL" \
	-monitor stdio \
	-no-reboot || echo "qemu saiu com codigo $?"

echo "--- hashes das capturas ---"
sha256sum "$MENU" "$S1" "$S2" "$S3" 2>&1 || true
echo "--- serial: Eolita ---"
grep -aE "sonda-eolite|fontes" "$SERIAL" 2>/dev/null | head -12 || true
echo "--- serial: interface ---"
grep -aE "first framebuffer frame|launching desktop" "$SERIAL" 2>/dev/null | head -4 || true
echo "--- serial: ultimas linhas ---"
tail -8 "$SERIAL" 2>/dev/null || true
