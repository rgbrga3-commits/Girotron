#!/bin/sh
# ui7: caixa MSX (modal com OK), texto com paragrafos (wrapping) na consola,
# na memoria e nos modais, scroll em linhas visuais e sonda contida na janela.
set -eu
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix
OUT=_tools/downloads/girotron-15b-ui7-20261129.img
rm -f "$OUT"
GIROTRON_IMGRD_COMPRESSED=1 ./_tools/Build-GiroTron-15b-UsbDrivers-Image.sh "$OUT" _tools/test-results/girotron-15b-restauracao-base-20261118.img
echo BUILD_EXIT=$?
ls -l "$OUT"
sha256sum "$OUT"