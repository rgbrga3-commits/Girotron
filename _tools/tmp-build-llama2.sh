#!/bin/sh
# Compila o utilitario girotron_llm (llama2.c portado para o GiroTron) na
# arvore do MINIX e instala em destdir.i386/usr/bin/girotron_llm.
set -eu

P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
S=/root/minix-src
O=/root/obj.i386
T=$O/tooldir.$(uname -s)-$(uname -r)-$(uname -m)
D=$O/destdir.i386
SRC=$P/minix/commands/girotron_llm
DST=$S/minix/commands/girotron_llm

mkdir -p "$DST"
# A biblioteca FAT (girotron_fat.c/.h) vive no comando girotron; mantem-se uma
# copia sincronizada na pasta do modulo para o nbmake a compilar em conjunto.
cp "$P/minix/commands/girotron/girotron_fat.c" \
   "$P/minix/commands/girotron/girotron_fat.h" "$SRC/"
cp "$SRC"/*.c "$SRC"/*.h "$SRC"/Makefile "$DST"/

# O nbmake/gcc do MINIX nao gosta de CRLF: normaliza tudo para LF.
for f in "$DST"/*.c "$DST"/*.h "$DST"/Makefile; do
    sed -i 's/\r$//' "$f"
done

cd "$DST"
ARCH=i386 OBJ="$O" CROSS_TOOLS="$T/bin" DESTDIR="$D" \
    "$T/bin/nbmake-i386" -B all install 2>&1 | tail -n 45

echo "== binario =="
ls -l "$D/usr/bin/girotron_llm"
sha256sum "$D/usr/bin/girotron_llm"
