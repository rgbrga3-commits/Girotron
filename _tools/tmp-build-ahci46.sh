#!/bin/bash
set -u
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools || exit 1
echo "=== matar QEMU antigo"
pkill -9 -f qemu-system-i386 2>/dev/null
sleep 2
pgrep -af qemu-system-i386 | head -2 || echo sem-qemu
echo "=== compilar driver ahci (arvore 15b)"
sh Build-GiroTron-AhciDriver.sh
echo "BUILD_RC=$?"
echo "=== remontar imagem noscan (base ahci-amd intocada)"
sh Make-EolitaNoScanImage.sh
echo "MAKE_RC=$?"
sha256sum downloads/girotron-15b-eolita-noscan.img downloads/girotron-15b-ahci-amd.img
