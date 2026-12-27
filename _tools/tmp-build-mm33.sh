#!/bin/sh
# Build mm33 — mm30 (rato OK, xhci revertido) + a correcao que faltava:
#   a espera de transferencia dos TRES controladores (ehci, ohci, xhci) deixa
#   de ser espera activa. A partir de 32 voltas dorme 1 ms por volta, para um
#   URB de interrupcao sem dados (teclado/rato parado, expira a cada 30 ms) nao
#   consumir a CPU toda numa thread de prioridade alta -- era isso que impedia
#   a dispatcher de servir o input/pckbd/desktop e travava teclado e rato
#   alguns segundos depois do arranque, em qualquer controlador.
# Raiz comprimida com zlib (default).
set -eu
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix
GIROTRON_IMGRD_COMPRESSED=1 \
	./_tools/Build-GiroTron-15b-UsbDrivers-Image.sh \
	_tools/downloads/girotron-15b-final-20261129-mm33-rawroot.img \
	_tools/test-results/girotron-15b-restauracao-base-20261118.img
echo "BUILD_MM33_EXIT=$?"