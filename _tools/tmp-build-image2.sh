#!/bin/bash
set -e
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
cd "$P/_tools"
echo "=== imagem hdfix2 (rc sem dd)"
sh Make-EolitaNoScanImage.sh "$P/_tools/downloads/girotron-15b-ahci-amd.img" "$P/_tools/downloads/girotron-15b-hdfix2.img" 2>&1 | tail -n 16