#!/bin/sh
# Confere o que a imagem entregavel leva (2026-12-18): binarios e scripts.
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
IMG=$T/downloads/girotron-15b-llama2-final-menu7-model.img
cd "$T" || exit 1
rm -f /tmp/v-root.mfs
python3 Patch-GiroTron-MemoryModule.py --extract "$IMG" /tmp/v-root.mfs >/dev/null
for f in usr/bin/girotron usr/bin/sonda etc/girotron-netinit etc/girotron-devmand-run usr/etc/rc.local; do
    out=/tmp/v-$(basename "$f")
    rm -f "$out"
    python3 Patch-GiroTron-RamRootFile.py --dump /tmp/v-root.mfs "$f" "$out" >/dev/null 2>&1
    printf '%s' "$f"
    if [ -f "$out" ]; then
        printf ' %s ' "$(wc -c < "$out" | tr -d ' ')"
        sha256sum "$out" | cut -d' ' -f1
    else
        echo " AUSENTE"
    fi
done
sha256sum "$IMG"
