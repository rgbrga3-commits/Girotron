#!/bin/sh
# Compara o rc.local da imagem atual com o da eolita-noscan (HD a funcionar).
set -eu
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
python3 Patch-GiroTron-MemoryModule.py --extract \
    downloads/girotron-15b-eolita-noscan.img /tmp/rc-eol.mfs >/dev/null 2>&1
python3 Patch-GiroTron-MemoryModule.py --extract \
    downloads/girotron-15b-llama2-final-menu7-model.img /tmp/rc-my.mfs >/dev/null 2>&1
python3 tmp-dumpfile.py /tmp/rc-eol.mfs usr/etc/rc.local /tmp/rc-eol.local
python3 tmp-dumpfile.py /tmp/rc-my.mfs usr/etc/rc.local /tmp/rc-my.local
echo "=== DIFF (eolita -> minha) ==="
diff -u /tmp/rc-eol.local /tmp/rc-my.local | head -100 || true
echo "=== HDC/AHCI/AT_WINI na MINHA rc ==="
grep -n -e "girotron_hdc" -e "start_ahci" -e "at_wini" /tmp/rc-my.local | head -20