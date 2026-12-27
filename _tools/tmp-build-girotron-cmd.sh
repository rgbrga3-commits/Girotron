#!/bin/sh
# Compila so o comando girotron (desktop + FAT + NTFS) na arvore MINIX.
# Serve para apanhar erros de C em segundos, antes do build completo da imagem.
set -eu
PROJ=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
SRC=/root/minix-src/minix/commands/girotron
mkdir -p "$SRC"
for f in Makefile girotron_fat.h girotron_fat.c girotron_ntfs.h \
         girotron_ntfs.c girotron_desktop.c girotron_ipc_client.c; do
    cp "$PROJ/minix/commands/girotron/$f" "$SRC/$f"
done
TOOL=$(ls -d /root/obj.i386/tooldir.*)
cd "$SRC"
exec "$TOOL/bin/nbmake-i386" -B