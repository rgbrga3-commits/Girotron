#!/bin/bash
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
IMG="$P/_tools/downloads/girotron-15b-ahci-diag2.img"
DATA=/tmp/girotron-hd-ps1ps2.img
[ -f "$DATA" ] || DATA="$P/_tools/test-results/hd-ps1ps2.img"
pkill -9 -f '[q]emu-system-i386' 2>/dev/null; sleep 1
rm -f /tmp/ahdiag17-seabios.log /tmp/ahdiag17.serial.log /tmp/girotron-eolita-mon.sock /tmp/girotron-eolita-qmp.sock
setsid nohup qemu-system-i386 \
  -name "Computador: HP EliteDesk 705 G1,, BIOS de 2014 e Radeon R7" \
  -machine q35 -device ich9-ahci,id=ahci \
  -drive file="$IMG",format=raw,if=none,id=boot0,snapshot=on \
  -device ide-hd,drive=boot0,bus=ahci.0,id=boothd \
  -drive file="$DATA",format=raw,if=none,id=sata1 \
  -device ide-hd,drive=sata1,bus=ahci.1,id=ahcidata \
  -device intel-hda -device hda-duplex \
  -rtc base=localtime -m 1024M -smp 4 \
  -vga none -device ati-vga \
  -boot order=c,menu=off \
  -accel tcg,thread=multi -cpu Opteron_G5 \
  -device pci-ohci,id=ohci \
  -device usb-kbd,bus=ohci.0,port=2,id=usbkbd \
  -device usb-mouse,bus=ohci.0,port=3,id=usbmouse \
  -display none \
  -serial file:/tmp/ahdiag17.serial.log \
  -monitor unix:/tmp/girotron-eolita-mon.sock,server,nowait \
  -qmp unix:/tmp/girotron-eolita-qmp.sock,server,nowait \
  -debugcon file:/tmp/ahdiag17-seabios.log -global isa-debugcon.iobase=0x402 \
  -no-reboot >/tmp/ahdiag17-qemu.out 2>&1 &
disown 2>/dev/null || true
echo "pid $!"
sleep 5
pgrep -af '[q]emu-system-i386' | cut -c1-120 | head -2
cat /tmp/ahdiag17-qemu.out
