#!/bin/sh
# ui5: botao vermelho corrigido + painel de arranque com percentagem.
set -eu
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix
cp minix/commands/girotron/girotron_desktop.c /root/minix-src/minix/commands/girotron/girotron_desktop.c
OUT=_tools/downloads/girotron-15b-ui5-20261129.img
rm -f "$OUT"
GIROTRON_IMGRD_COMPRESSED=1 ./_tools/Build-GiroTron-15b-UsbDrivers-Image.sh "$OUT" _tools/test-results/girotron-15b-restauracao-base-20261118.img
echo BUILD_EXIT=$?
ls -l "$OUT"
sha256sum "$OUT"