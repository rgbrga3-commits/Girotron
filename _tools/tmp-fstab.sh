#!/bin/sh
# Extrai /etc/fstab da RAM-root e mostra-o (o rc.local faz `mount -a`).
set -u
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools || exit 1
rm -f /tmp/giro-fstab
python3 Patch-GiroTron-RamRootFile.py --dump /tmp/loop-root.mfs etc/fstab \
    /tmp/giro-fstab >/dev/null 2>&1
if [ -f /tmp/giro-fstab ]; then
    echo "== /etc/fstab =="
    cat /tmp/giro-fstab
else
    echo "== /etc/fstab NAO EXISTE na RAM-root =="
fi