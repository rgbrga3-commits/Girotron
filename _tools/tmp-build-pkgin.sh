#!/bin/sh
# Constroi o binario standalone /usr/bin/girotron_pkgin (pkgsrc/pkgin).
set -eu
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
S=/root/minix-src
O=/root/obj.i386
T=$O/tooldir.$(uname -s)-$(uname -r)-$(uname -m)
D=$O/destdir.i386
mkdir -p "$S/minix/commands/girotron_pkgin"
cp "$P"/minix/commands/girotron/girotron_pkgin_main.c "$S/minix/commands/girotron_pkgin/"
cp "$P"/minix/commands/girotron_pkgin/Makefile "$S/minix/commands/girotron_pkgin/"
cd "$S/minix/commands/girotron_pkgin"
ARCH=i386 OBJ="$O" CROSS_TOOLS="$T/bin" DESTDIR="$D" "$T/bin/nbmake-i386" -B all install 2>&1 | tail -n 20
ls -l "$D/usr/bin/girotron_pkgin"
sha256sum "$D/usr/bin/girotron_pkgin"
