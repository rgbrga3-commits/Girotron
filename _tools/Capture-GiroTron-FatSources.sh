#!/bin/sh
# Arranca a captura das unidades FAT/NTFS do Eolita destacada da sessao WSL.
#
# O QEMU termina com SIGHUP quando a consola WSL fecha, pelo que a captura corre
# em `setsid` (sessao propria) e escreve o log em /tmp/fata.log. Uso:
#
#   Capture-GiroTron-FatSources.sh <imagem.img> [prefixo] [--ahci]
#
# `--ahci` poe o disco PS1/PS2 numa porta do controlador AHCI emulado (o unico
# caminho em que o driver `ahci` do projeto tem um disco para publicar).
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools || exit 1
pkill -9 -f qemu-system 2>/dev/null || true
sleep 2
rm -f /tmp/fata.log
image=$1
prefix=${2:-fata}
shift 2 2>/dev/null || true
setsid nohup python3 -u Capture-GiroTron-FatSources.py \
    "$image" "$prefix" "$@" > /tmp/fata.log 2>&1 < /dev/null &
sleep 5
echo "captura lancada; log: /tmp/fata.log"
