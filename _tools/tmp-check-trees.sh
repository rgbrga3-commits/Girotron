#!/bin/sh
# Diagnostico: comparar arvores MINIX para contamincao PAE no kernel.
for T in minix-src minix-src-nonpae minix-pristine minix-upstream; do
    F="/root/$T/minix/kernel/arch/i386/exception.c"
    echo "== $T =="
    ls -l "$F" 2>&1 | head -1
    printf 'pae-count=%s\n' "$(grep -c pae "$F" 2>/dev/null)"
    printf 'pae-pfctx=%s\n' "$(grep -c pae_pfctx_debugcon "$F" 2>/dev/null)"
done
echo "== nonpae VM dir =="
ls -l /root/minix-src-nonpae/minix/servers/vm 2>&1 | head -3
echo "== nonpae desktop =="
ls -l /root/minix-src-nonpae/minix/commands/girotron 2>&1 | head -5
