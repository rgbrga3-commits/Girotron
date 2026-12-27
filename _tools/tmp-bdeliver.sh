#!/bin/bash
set -e
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
cd "$P/_tools"
echo "=== imagem FINAL entregavel (HD-only boot, sem girotron_hdc, Eolita com retries)"
sh Make-EolitaNoScanImage.sh "$P/_tools/downloads/girotron-15b-ahci-amd.img" "$P/_tools/downloads/girotron-15b-eolita-noscan.img" 2>&1 | tail -n 20
echo "=== hashes"
sha256sum "$P/_tools/downloads/girotron-15b-eolita-noscan.img"