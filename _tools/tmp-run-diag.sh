#!/bin/bash
set -e
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
cd "$P/_tools"
IMG="$P/_tools/downloads/girotron-15b-ahci-diag.img"

echo "=== injetar system.conf (diag) na imagem"
python3 Patch-GiroTron-MemoryModule.py --replace "$IMG" /tmp/diag-root.mfs /tmp/x.img >/dev/null 2>&1 || true
# Extrair o root atual, substituir etc/system.conf, remontar
python3 Patch-GiroTron-MemoryModule.py --extract "$IMG" /tmp/diag2-root.mfs >/dev/null
python3 Patch-GiroTron-RamRootFile.py --replace /tmp/diag2-root.mfs etc/system.conf /tmp/diag-system-new.conf /tmp/diag2-root2.mfs
python3 Patch-GiroTron-MemoryModule.py --replace "$IMG" /tmp/diag2-root2.mfs "$P/_tools/downloads/girotron-15b-ahci-diag2.img"
sha256sum "$P/_tools/downloads/girotron-15b-ahci-diag2.img"

echo "=== arrancar QEMU manual AHCI (boot no ahci.0, dados no ahci.1)"
rm -f /tmp/ahdiag1-seabios.log /tmp/ahdiag1.serial.log
DATA=/tmp/girotron-hd-ps1ps2.img
[ -f "$DATA" ] || DATA="$P/_tools/test-results/hd-ps1ps2.img"
rm -f /tmp/girotron-eolita-mon.sock /tmp/girotron-eolita-qmp.sock
setsid nohup qemu-system-i386 \
  -name "Computador: HP EliteDesk 705 G1, BIOS de 2014 e Radeon R7" \
  -machine q35 -device ich9-ahci,id=ahci \
  -drive file="$P/_tools/downloads/girotron-15b-ahci-diag2.img",format=raw,if=none,id=boot0,snapshot=on \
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
  -serial file:/tmp/ahdiag1.serial.log \
  -monitor unix:/tmp/girotron-eolita-mon.sock,server,nowait \
  -qmp unix:/tmp/girotron-eolita-qmp.sock,server,nowait \
  -debugcon file:/tmp/ahdiag1-seabios.log -global isa-debugcon.iobase=0x402 \
  -no-reboot >/tmp/ahdiag1-qemu.out 2>&1 &
disown 2>/dev/null || true
echo "qemu pid $!"
sleep 90
echo "=== rasto debugcon (ahci:)"
grep -a "ahci:" /tmp/ahdiag1-seabios.log | head -n 120 || true
echo "=== serie: linhas HDC/ahci"
grep -n -e ahci -e particoes -e "at_wini" -e ENXIO /tmp/ahdiag1.serial.log | tail -n 40 || true
echo "=== fim ronda 1"
