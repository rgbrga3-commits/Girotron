#!/bin/sh
# Cria um disco de dados SATA (FAT32, 64 MiB) com um ficheiro, para provar a
# montagem das unidades do HD no Eolita.
set -eu
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
D=$T/downloads/girotron-dados-sata.img
FAT=/tmp/giro-dados-fat.img
echo "ola girotron" > /tmp/giro-dados.txt
rm -f "$FAT" "$D"
dd if=/dev/zero of="$FAT" bs=1M count=64 status=none
mkfs.vfat -F 32 -n DADOS "$FAT" >/dev/null
export MTOOLS_SKIP_CHECK=1
mcopy -i "$FAT" /tmp/giro-dados.txt ::DADOS.txt
mdir -i "$FAT" ::
cp "$FAT" "$D"
ls -l "$D"