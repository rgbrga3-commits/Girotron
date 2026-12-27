#!/bin/sh
echo "=== caminhos de rc.local / system.conf no ramroot ==="
strings -n 4 /tmp/probe-root.mfs | grep -e '\./etc/rc' -e '\./usr/etc' -e 'rc\.local' -e 'system\.conf' | head -20
echo "=== --info com caminho explicito ==="
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools || exit 1
python3 Patch-GiroTron-RamRootFile.py --info /tmp/probe-root.mfs etc/rc.local 2>&1 | head -6
python3 Patch-GiroTron-RamRootFile.py --info /tmp/probe-root.mfs /etc/rc.local 2>&1 | head -6
python3 Patch-GiroTron-RamRootFile.py --info /tmp/probe-root.mfs etc/system.conf 2>&1 | head -6
