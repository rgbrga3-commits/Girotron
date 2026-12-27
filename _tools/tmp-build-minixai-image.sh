#!/bin/sh
# tmp-build-minixai-image.sh -- imagem 15b com o subsistema minixai dentro.
set -eu
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix
OUT=_tools/downloads/girotron-15b-minixai-20261129.img
rm -f "$OUT"
GIROTRON_IMGRD_COMPRESSED=1 \
	./_tools/Build-GiroTron-15b-UsbDrivers-Image.sh \
	"$OUT" \
	_tools/test-results/girotron-15b-restauracao-base-20261118.img
echo "BUILD_MINIXAI_IMAGE_EXIT=$?"
ls -l "$OUT"
sha256sum "$OUT"