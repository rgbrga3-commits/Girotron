#!/bin/sh
# Constroi o monitor de boot (modulo BOOT) a partir do projeto, com o comando
# "nextboot" (INT 0x18 + reset forcado).
set -eu
S=/root/minix-src
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
O=/root/obj.i386
T="$O/tooldir.$(uname -s)-$(uname -r)-$(uname -m)"
D="$O/destdir.i386"

echo "== normalizar CR e sincronizar fontes do monitor =="
python3 "$P/_tools/tmp-strip-cr.py" "$P/sys/arch/i386/stand/boot/boot2.c" >/dev/null 2>&1 || true
cp -f "$P/sys/arch/i386/stand/lib/biosnextboot.S" "$S/sys/arch/i386/stand/lib/"
cp -f "$P/sys/arch/i386/stand/lib/Makefile"        "$S/sys/arch/i386/stand/lib/"
cp -f "$P/sys/arch/i386/stand/lib/vbe.c"           "$S/sys/arch/i386/stand/lib/"
cp -f "$P/minix/upstream-stand/lib/vbe.h"          "$S/sys/arch/i386/stand/lib/"
cp -f "$P/sys/arch/i386/stand/boot/boot2.c"        "$S/sys/arch/i386/stand/boot/"

echo "== compilar stand (mbr boot bootxx cdboot) =="
cd "$S/sys/arch/i386/stand"
MAKEOBJDIR='${.CURDIR:C,^/root/minix-src,/root/obj.i386,}'
export MAKEOBJDIR
ARCH=i386 OBJ="$O" CROSS_TOOLS="$T/bin" DESTDIR="$D" \
    "$T/bin/nbmake-i386" -B all 2>&1 | tail -n 40

echo "== localizar o monitor (biosboot) =="
ls -l "$O"/sys/arch/i386/stand/boot/biosboot/biosboot 2>&1 || true
ls -l "$O"/sys/arch/i386/stand/boot/biosboot 2>&1 | head -10 || true
find "$O/sys/arch/i386/stand" -type f -name 'biosboot*' -o -type f -name '*boot' 2>/dev/null | head -10