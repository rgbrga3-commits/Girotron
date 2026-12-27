#!/bin/sh
# Build mm31 — teclado e rato na mesma porta azul (xHCI):
#   xhci.c  - cada endpoint passa a ter o seu buffer DMA (antes todos
#             escreviam em controller->data_memory e o relatorio de um
#             sobrescrevia o do outro);
#           - um TRB pendente que expirou nao e duplicado (ep_busy), logo
#             deixam de existir TRBs orfaos a consumir as teclas;
#           - a conclusao que chega enquanto o escalonador serve o outro
#             dispositivo fica guardada (ep_done) e o URB seguinte entrega-a;
#           - no timeout, o evento acorda o dispositivo do URB (transfer_device)
#             e nao o "active_device".
# Raiz comprimida com zlib (default).
set -eu
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix
GIROTRON_IMGRD_COMPRESSED=1 \
	./_tools/Build-GiroTron-15b-UsbDrivers-Image.sh \
	_tools/downloads/girotron-15b-final-20261129-mm31-rawroot.img \
	_tools/test-results/girotron-15b-restauracao-base-20261118.img
echo "BUILD_MM31_EXIT=$?"