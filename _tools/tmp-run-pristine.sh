#!/bin/bash
# Arranca uma imagem dada com o perfil HP (boot AHCI porta0, disco dados porta1).
# Uso: tmp-run-pristine.sh <prefixo> <imagem>
PREF=${1:-ahpris1}
IMG=${2:-downloads/girotron-15b-ahci-pristine-test.img}
DATA=/tmp/girotron-hd-ps1ps2.img
SER=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/test-results/$PREF.serial.log
DBG=/tmp/$PREF-seabios.log
rm -f "$SER" "$DBG" /tmp/girotron-eolita-mon.sock /tmp/girotron-eolita-qmp.sock
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools || exit 1
setsid nohup qemu-system-i386 \
  -name "Computador: HP EliteDesk 705 G1,, BIOS de 2014 e Radeon R7" \
  -machine q35 \
  -device ich9-ahci,id=ahci \
  -drive file=$IMG,format=raw,if=none,id=boot0,snapshot=on \
  -device ide-hd,drive=boot0,bus=ahci.0,id=boothd \
  -drive file=$DATA,format=raw,if=none,id=sata1 \
  -device ide-hd,drive=sata1,bus=ahci.1,id=ahcidata \
  -device intel-hda -device hda-duplex -rtc base=localtime \
  -m 1024M -smp 4 -vga none -device ati-vga \
  -boot order=c,menu=off -accel tcg,thread=multi -cpu Opteron_G5 \
  -device pci-ohci,id=ohci -device usb-kbd,bus=ohci.0,port=2,id=usbkbd \
  -device usb-mouse,bus=ohci.0,port=3,id=usbmouse \
  -display none -serial file:$SER \
  -monitor unix:/tmp/girotron-eolita-mon.sock,server,nowait \
  -qmp unix:/tmp/girotron-eolita-qmp.sock,server,nowait \
  -debugcon file:$DBG -global isa-debugcon.iobase=0x402 -no-reboot \
  > /tmp/$PREF-qemu.log 2>&1 < /dev/null &
sleep 2
pgrep -af qemu-system-i386 | head -1
echo "lancado $PREF img=$IMG"
