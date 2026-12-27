#!/bin/sh
# A imagem final manteve o kernel/BOOT/VM da base e o rc.local da base?
# (regras do inventario §8.5 e do AVISO CRITICO do rc.local)
set -u
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
cd "$T" || exit 1
echo "== modulos: base vs entregavel =="
python3 tmp-modsha.py downloads/girotron-15b-eolita-noscan.img \
    downloads/girotron-15b-llama2-final-menu7-model.img 2>&1 | head -20
echo "== rc.local da imagem (tem de ser 109963 B / 10bf8f89…) =="
rm -f /tmp/final-root.mfs /tmp/final-rc.local
python3 Patch-GiroTron-MemoryModule.py --extract \
    downloads/girotron-15b-llama2-final-menu7-model.img /tmp/final-root.mfs \
    >/dev/null
python3 Patch-GiroTron-RamRootFile.py --dump /tmp/final-root.mfs \
    usr/etc/rc.local /tmp/final-rc.local >/dev/null
wc -c /tmp/final-rc.local
sha256sum /tmp/final-rc.local