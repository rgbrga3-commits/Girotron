#!/bin/sh
# S44O: reconstroi o ethprobe (sonda da rede) e copia-o para o destdir usado
# pela montagem da imagem de ensaio (tmp-make-s44-diagimg.py).
# O objdir real e' /root/minix-src/obj (ver tmp-build-netdrv-fix.sh).
set -eu
NB=/root/minix-src/obj/tooldir.Linux-4.4.0-19041-Microsoft-x86_64/bin/nbmake-i386
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
D=/root/minix-src/minix/commands/ethprobe
cp "$T/tmp-s44-ethprobe.c" "$D/ethprobe.c"
cd "$D"
rm -f ethprobe ethprobe.o
$NB > "$T/tmp-ethprobe-build.log" 2>&1
ls -l ethprobe
cp ethprobe /root/minix-src/obj/destdir.girotron/usr/bin/ethprobe
cp ethprobe "$T/tmp-s44-ethprobe.bin"
tail -5 "$T/tmp-ethprobe-build.log"
