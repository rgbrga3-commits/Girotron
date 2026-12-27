#!/bin/sh
# Build mm28: companheiro OHCI tambem no arranque automatico (menu 1), para que
# o pendrive (EHCI) e o teclado/rato (OHCI) convivam sem escolher menu.
# Mantem a raiz comprimida com zlib (mm27 ja o fez).
set -eu
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix
GIROTRON_IMGRD_COMPRESSED=1 \
	./_tools/Build-GiroTron-15b-UsbDrivers-Image.sh \
	_tools/downloads/girotron-15b-final-20261128-mm28-rawroot.img \
	_tools/test-results/girotron-15b-restauracao-base-20261118.img
echo "BUILD_MM28_EXIT=$?"