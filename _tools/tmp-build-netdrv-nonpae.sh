#!/bin/sh
# S44T (2026-12-22): recompila libsys + e1000 + rtl8169 na arvore DA IMAGEM
# (/root/minix-nonpae-fix-ps2, objdir /root/obj.i386-nonpae, phys_bytes 32).
#
# Porque nao /root/minix-src: essa arvore tem phys_bytes 64 bits desde o
# type.h de 2026-12-04 e o VM da imagem le' val_len=0 -> vm_map_phys EINVAL.
# Ver tmp-patch-tscutil-nonpae.py.
set -eu
NB=/root/obj.i386-nonpae/nbmake-i386
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
OBJ=/root/obj.i386-nonpae

echo "== 1) patch tsc_util.c (idempotente) =="
python3 "$T/tmp-patch-tscutil-nonpae.py"

echo "== 2) libsys =="
cd /root/minix-nonpae-fix-ps2/minix/lib/libsys
touch arch/i386/tsc_util.c
$NB >/tmp/nonpae-libsys.log 2>&1 || { tail -30 /tmp/nonpae-libsys.log; exit 1; }
ls -l "$OBJ/minix/lib/libsys/libsys.a"

echo "== 3) drivers =="
for d in e1000 rtl8169; do
    cd "/root/minix-nonpae-fix-ps2/minix/drivers/net/$d"
    rm -f "$OBJ/minix/drivers/net/$d/$d"
    $NB >"/tmp/nonpae-$d.log" 2>&1 || { tail -30 "/tmp/nonpae-$d.log"; exit 1; }
    ls -l "$OBJ/minix/drivers/net/$d/$d"
done

echo "== fim =="
sha256sum "$OBJ/minix/drivers/net/e1000/e1000" "$OBJ/minix/drivers/net/rtl8169/rtl8169"
