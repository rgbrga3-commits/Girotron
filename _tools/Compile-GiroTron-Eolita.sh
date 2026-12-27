#!/bin/sh
# Compila o Eolita (girotron_desktop.c) e a biblioteca NTFS com o compilador do
# MINIX e os avisos como erros, para apanhar erros antes de construir a imagem.
# Sincroniza primeiro os ficheiros do projeto para a arvore do MINIX.
set -e

P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
SRC=$P/minix/commands/girotron
MINIX_SRC=${MINIX_SRC:-/root/minix-src}
OBJ=${MINIX_OBJ:-/root/obj.i386}
DEST=$MINIX_SRC/minix/commands/girotron
CC=$(ls "$OBJ"/tooldir*/bin/*-gcc | head -1)

echo "compilador: $CC"
for f in girotron_ntfs.h girotron_ntfs.c girotron_desktop.c girotron_fat.h \
        girotron_fat.c Makefile; do
    cp "$SRC/$f" "$DEST/$f"
done
echo "fontes sincronizados em $DEST"

INCLUDES="-I$DEST -I$OBJ/destdir.i386/usr/include"

cd "$DEST"
# Os cabecalhos do MINIX avisam de macros redefinidas entre si (ioc_disk.h e
# dkio.h); isso nao conta. Contam os avisos *nossos*, na linha do ficheiro.
for unit in girotron_ntfs.c girotron_desktop.c girotron_fat.c; do
    printf '%-22s ' "$unit"
    if $CC -O2 -Wall -Wextra -DGIROTRON_MINIX_IPC $INCLUDES \
            -c -o "/tmp/eolita-$unit.o" "$unit" 2>"/tmp/eolita-$unit.err"; then
        if grep -q "^$unit:[0-9]*:" "/tmp/eolita-$unit.err"; then
            echo "AVISOS"
            grep "^$unit:[0-9]*:" "/tmp/eolita-$unit.err" | head -20
            exit 1
        fi
        echo "ok"
    else
        echo "ERRO"
        head -30 "/tmp/eolita-$unit.err"
        exit 1
    fi
done
echo "EOLITA_COMPILA_OK"