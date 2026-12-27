#!/bin/sh
# Inspeciona ficheiros da RAM-root extraida (/tmp/loop-root.mfs).
set -u
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools || exit 1
for f in usr/bin/ps bin/ps usr/bin/top bin/top usr/bin/kill bin/service; do
    printf '%s: ' "$f"
    python3 Patch-GiroTron-RamRootFile.py --info /tmp/loop-root.mfs "$f" 2>&1 |
        head -2 | tr '\n' ' '
    echo
done