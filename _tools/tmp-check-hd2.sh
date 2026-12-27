#!/bin/sh
# Conteudo relevante da RAM-root das imagens (service/, etc/system.conf.d/).
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
cd "$T" || exit 1

for f in downloads/girotron-15b-eolita-noscan.img \
         downloads/girotron-15b-llama2-final-menu7-model.img; do
    echo "=== $f"
    rm -f /tmp/chk-root.mfs
    python3 Patch-GiroTron-MemoryModule.py --extract "$f" /tmp/chk-root.mfs \
        >/dev/null 2>&1 || { echo "extract falhou"; continue; }
    echo "--- service/ e system.conf.d/"
    python3 List-GiroTron-RamRoot.py /tmp/chk-root.mfs service/ etc/system.conf.d 2>/dev/null | head -40
    echo "--- nos c*d* (quantos) e usb_disk em /dev"
    python3 List-GiroTron-RamRoot.py /tmp/chk-root.mfs /dev/c0d /dev/c1d /dev/c2d /dev/c3d usb_disk 2>/dev/null | wc -l
done
