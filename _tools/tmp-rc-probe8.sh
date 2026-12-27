#!/bin/sh
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
cd "$T/_tools" || exit 1
echo "=== ficheiro do projecto (tamanho/sha) ==="
ls -l "$T/minix/releasetools/girotron-15b-rc.local"
sha256sum "$T/minix/releasetools/girotron-15b-rc.local"
echo "=== rc.local dentro do ramroot da base ==="
python3 Patch-GiroTron-RamRootFile.py --info /tmp/probe-root.mfs 2>&1 | grep -i -e 'rc\.local' -e 'system\.conf' -e 'etc/rc' | head -20
