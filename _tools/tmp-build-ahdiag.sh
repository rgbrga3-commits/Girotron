#!/bin/bash
set -e
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
cd "$P/_tools"
echo "=== compilar driver ahci"
sh Build-GiroTron-AhciDriver.sh
echo "=== montar imagem de diagnostico"
sh Make-EolitaNoScanImage.sh "$P/_tools/downloads/girotron-15b-ahci-amd.img" "$P/_tools/downloads/girotron-15b-ahci-diag.img"
echo "=== extrair system.conf da imagem"
python3 Patch-GiroTron-MemoryModule.py --extract "$P/_tools/downloads/girotron-15b-ahci-diag.img" /tmp/diag-root.mfs >/dev/null
python3 Patch-GiroTron-RamRootFile.py --dump /tmp/diag-root.mfs etc/system.conf /tmp/diag-system.conf
grep -n -A10 "^service ahci" /tmp/diag-system.conf
