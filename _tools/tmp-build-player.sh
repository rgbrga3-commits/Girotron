#!/bin/sh
# Compila o player independente (girotron_player) na arvore do MINIX.
set -eu

P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
S=/root/minix-src
O=/root/obj.i386
T=$O/tooldir.$(uname -s)-$(uname -r)-$(uname -m)
D=$O/destdir.i386
SRC=$P/minix/commands/girotron_player
DST=$S/minix/commands/girotron_player

mkdir -p "$DST"
cp "$SRC"/*.c "$SRC"/Makefile "$DST"/
for f in "$DST"/*.c "$DST"/Makefile; do
    sed -i 's/\r$//' "$f"
done

cd "$DST"
ARCH=i386 OBJ="$O" CROSS_TOOLS="$T/bin" DESTDIR="$D" \
    "$T/bin/nbmake-i386" -B all install 2>&1 | tail -n 30

echo "== binario =="
ls -l "$D/usr/bin/girotron_player"
sha256sum "$D/usr/bin/girotron_player"
