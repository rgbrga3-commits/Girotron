#!/bin/sh
set -eu
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
python3 Patch-GiroTron-MemoryModule.py --extract \
    downloads/girotron-15b-llama2-final-menu7-model.img /tmp/f6.mfs >/dev/null 2>&1
echo "=== /proc"
python3 List-GiroTron-RamRoot.py /tmp/f6.mfs /proc 2>&1 | head -4
echo "=== /desktop"
python3 List-GiroTron-RamRoot.py /tmp/f6.mfs /desktop 2>&1 | head -4
echo "=== /  (primeiro nivel)"
python3 List-GiroTron-RamRoot.py /tmp/f6.mfs 2>&1 | grep -E "ino=" | awk -F/ 'NF==2 {print}' | head -20