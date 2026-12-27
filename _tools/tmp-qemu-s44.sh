#!/bin/sh
# Ensao S44 (2026-12-22): arranca a imagem de diagnostico com NIC rtl8139
# (perfil QEMU do alvo: q35, Opteron_G5 sem AVX/FMA, ati-vga, pci-ohci,
# usb-kbd+usb-mouse) e rede user-mode (DHCP em 10.0.2.2/10.0.2.15).
# NAO mata QEMU nenhum: usa o nome GiroTronHP44 e o porto QMP 5584.
# $1 = imagem
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
IMG=${1:-$T/downloads/tmp-s44-diag.img}
cd "$T" || exit 1
rm -f /tmp/s44.ser /tmp/s44.e
# S44P: consola de debug (porta 0xE9 -> ficheiro no host). Os drivers de rede
# tem `system DEVIO` sem linhas `io` no system.conf (sem CHECK_IO_PORT), logo
# podem escrever aqui; e' o unico canal que sobrevive a um pendura do VFS/tty.
rm -f /tmp/s44.dbg
setsid nohup qemu-system-i386 -name GiroTronHP44 -machine q35 -m 1024M -smp 4 \
  -vga none -device ati-vga \
  -cpu "Opteron_G5,-avx,-fma,-f16c,-xop,-tbm,-fma4,-misalignsse,-3dnowprefetch,-nrip-save" \
  -drive file="$IMG",format=raw,if=ide,index=0,snapshot=on \
  -netdev user,id=n0 \
  -device e1000,netdev=n0,mac=52:54:00:12:34:56 \
  -object filter-dump,id=fdump,netdev=n0,file=/tmp/s44.pcap \
  -boot order=c,menu=off -accel tcg -device pci-ohci,id=ohci \
  -device usb-kbd -device usb-mouse \
  -chardev file,id=s44dbg,path=/tmp/s44.dbg \
  -device isa-debugcon,iobase=0xe9,chardev=s44dbg \
  -display none -serial file:/tmp/s44.ser \
  -qmp tcp:127.0.0.1:5584,server=on,wait=off \
  -no-shutdown >/dev/null 2>/tmp/s44.err < /dev/null &
echo "s44 qemu lancado (pid $!)"
