#!/bin/sh
# Build mm27:
#  - raiz comprimida com zlib outra vez (GIROTRON_IMGRD_COMPRESSED=1 e o
#    default do Build-GiroTron-RAMRoot-Image.sh): a mm26 saiu com 521 MB por
#    ter sido construida com =0;
#  - usbd com mascara de controladores: aceita "ehci+ohci" e acrescenta o
#    companheiro OHCI quando o EHCI sobe, para o teclado e o rato USB
#    (full/low-speed) conviverem com o pendrive high-speed.
set -eu
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix
GIROTRON_IMGRD_COMPRESSED=1 \
	./_tools/Build-GiroTron-15b-UsbDrivers-Image.sh \
	_tools/downloads/girotron-15b-final-20261128-mm27-rawroot.img \
	_tools/test-results/girotron-15b-restauracao-base-20261118.img
echo "BUILD_MM27_EXIT=$?"