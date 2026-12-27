#!/bin/sh
# Onde esta' o script de arranque do GiroTron na RAM-root e o que faz com o som?
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
cd "$T" || exit 1

python3 List-GiroTron-RamRoot.py /tmp/chk-root.mfs 2>/dev/null \
    | sort -k2 -rn | head -20

echo "=== ficheiros com 'boot_status' ou 'rc.local' na RAM-root ==="
for f in etc/rc etc/rc.subr usr/etc/rc.local etc/rc.girotron \
         etc/girotron-rc etc/girotron-boot; do
    rm -f /tmp/probe-file
    python3 Patch-GiroTron-RamRootFile.py --dump /tmp/chk-root.mfs "$f" \
        /tmp/probe-file >/dev/null 2>&1 || continue
    echo "--- $f ($(wc -c < /tmp/probe-file) bytes)"
    grep -c -e boot_status -e 'rc.local' /tmp/probe-file 2>/dev/null || true
done
