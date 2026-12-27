#!/bin/bash
set -e
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
cd "$P/_tools"
pkill -9 -f '[q]emu-system-i386' 2>/dev/null || true
sleep 1
echo "=== compilar driver"
sh Build-GiroTron-AhciDriver.sh 2>&1 | tail -n 4
echo "=== montar imagem diag (base)"
sh Make-EolitaNoScanImage.sh "$P/_tools/downloads/girotron-15b-ahci-amd.img" "$P/_tools/downloads/girotron-15b-ahci-diag.img" 2>&1 | tail -n 6
IMG="$P/_tools/downloads/girotron-15b-ahci-diag.img"
echo "=== injetar system.conf diag"
python3 Patch-GiroTron-MemoryModule.py --extract "$IMG" /tmp/dg-root.mfs >/dev/null
python3 Patch-GiroTron-RamRootFile.py --replace /tmp/dg-root.mfs etc/system.conf /tmp/diag-system-new.conf /tmp/dg-root2.mfs
python3 Patch-GiroTron-MemoryModule.py --replace "$IMG" /tmp/dg-root2.mfs "$P/_tools/downloads/girotron-15b-ahci-diag2.img"
sha256sum "$P/_tools/downloads/girotron-15b-ahci-diag2.img"
echo "=== ok"
