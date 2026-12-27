#!/bin/sh
# Mostra os Makefiles do stand da arvore MINIX.
set -eu
S=/root/minix-src/sys/arch/i386/stand
for f in "$S/Makefile" "$S/boot/Makefile" "$S/boot.mk" "$S/lib/Makefile"; do
    echo "===== $f"
    if [ -f "$f" ]; then
        wc -l "$f"
        sed -n '1,30p' "$f"
    else
        echo "(nao existe)"
    fi
done