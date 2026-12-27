#!/bin/bash
set -e
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
cd "$P/_tools"
echo "=== imagem hdfix3 (sem girotron_hdc no boot)"
sh Make-EolitaNoScanImage.sh "$P/_tools/downloads/girotron-15b-ahci-amd.img" "$P/_tools/downloads/girotron-15b-hdfix3.img" 2>&1 | tail -n 6
sha256sum "$P/_tools/downloads/girotron-15b-hdfix3.img"