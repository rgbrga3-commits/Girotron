#!/bin/sh
# Verifica a imagem entregavel depois da correcao do "loop" (2026-12-17):
#   - usr/bin/girotron e service/usbd sao os binarios recem-construidos;
#   - o rc.local e o KERNEL/VM/BOOT continuam os da base (regras do inventario).
set -u
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
cd "$T" || exit 1
IMG=downloads/girotron-15b-llama2-final-menu7-model.img
D=/root/obj.i386/destdir.i386

echo "== modulos: base vs entregavel =="
python3 tmp-modsha.py downloads/girotron-15b-eolita-noscan.img "$IMG" 2>&1 | head -20

echo "== extrair a RAM-root =="
rm -f /tmp/loop-root.mfs
python3 Patch-GiroTron-MemoryModule.py --extract "$IMG" /tmp/loop-root.mfs >/dev/null

for f in usr/bin/girotron service/usbd usr/etc/rc.local; do
    out=/tmp/loop-$(basename "$f")
    rm -f "$out"
    python3 Patch-GiroTron-RamRootFile.py --dump /tmp/loop-root.mfs "$f" \
        "$out" >/dev/null 2>&1
    if [ -f "$out" ]; then
        echo "== $f =="
        wc -c < "$out" | tr -d '\n'; echo " bytes"
        sha256sum "$out" | cut -d' ' -f1
    else
        echo "== $f: NAO EXISTE na RAM-root =="
    fi
done

echo "== destino (o que foi metido na imagem) =="
sha256sum "$D/usr/bin/girotron" "$D/service/usbd" 2>/dev/null | cut -d' ' -f1
ls -l "$D/usr/bin/girotron" "$D/service/usbd" | awk '{print $5, $9}'