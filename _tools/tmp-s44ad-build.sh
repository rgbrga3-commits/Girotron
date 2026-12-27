#!/bin/sh
# S44AD (2026-12-22): o link dos drivers usa -L $DESTDIR/usr/lib com
# DESTDIR=/root/minix-src/obj/destdir.i386 (wrapper nbmake-i386) e esse
# libsys.a era de Dec 5 17:47 -- ainda com o tsc_calibrate ANTIGO
# (sub $0x38,%esp, val_len=0 -> o kernel copia 64 B para 16 B -> crash).
# O libsys.a corrigido ficou em /root/obj.i386-nonpae/... e nunca era usado.
# Aqui: backup, instala o corrigido no destdir, refaz o link dos drivers.
set -eu
NB=/root/obj.i386-nonpae/nbmake-i386
OBJ=/root/obj.i386-nonpae
DEST=/root/minix-src/obj/destdir.i386/usr/lib

echo "== 1) backup + instalar libsys corrigido no destdir =="
[ -f "$DEST/libsys.a.s44ad-bak" ] || cp -p "$DEST/libsys.a" "$DEST/libsys.a.s44ad-bak"
cp -p "$OBJ/minix/lib/libsys/libsys.a" "$DEST/libsys.a"
ls -l "$DEST/libsys.a"

echo "== 2) drivers =="
for d in e1000 rtl8169; do
    cd "/root/minix-nonpae-fix-ps2/minix/drivers/net/$d"
    rm -f "$OBJ/minix/drivers/net/$d/$d"
    $NB >"/tmp/nonpae-$d.log" 2>&1 || { tail -30 "/tmp/nonpae-$d.log"; exit 1; }
    ls -l "$OBJ/minix/drivers/net/$d/$d"
done

echo "== 3) tsc_calibrate dentro do e1000 =="
objdump -d "$OBJ/minix/drivers/net/e1000/e1000" | \
    awk '/<tsc_calibrate>:/,/^$/' | head -20
echo "== 4) sha256 =="
sha256sum "$OBJ/minix/drivers/net/e1000/e1000" \
          "$OBJ/minix/drivers/net/rtl8169/rtl8169"
