#!/bin/sh
set -eu
F=/root/minix-src/sys/arch/i386/stand/lib/bootmenu.c
echo "=== linhas: $(wc -l < "$F")"
echo "=== trechos de interacao"
grep -n -e 'showmenu' -e 'cons_getc' -e 'getchar' -e 'KEY' -e 'timeout' \
    -e 'sleep' -e 'delay' -e 'default' "$F" | head -40
echo "=== showmenu (inicio) ==="
awk '/showmenu/{f=1} f{print; n++} n>70{exit}' "$F"