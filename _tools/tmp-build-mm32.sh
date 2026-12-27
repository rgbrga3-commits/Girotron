#!/bin/sh
# Build mm32 — mm30 (rato OK) + correcao MINIMA do teclado intermitente:
#   xhci.c: ep_busy (nao duplica o TRB pendente) e ep_done (a conclusao que
#   chega enquanto o escalonador serve o rato e entregue no URB seguinte do
#   teclado, mas SO se o buffer DMA nao foi reutilizado -- data_generation).
#   O buffer DMA continua a ser o global do mm30 e o caminho do rato nao muda.
# Raiz comprimida com zlib (default).
set -eu
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix
GIROTRON_IMGRD_COMPRESSED=1 \
	./_tools/Build-GiroTron-15b-UsbDrivers-Image.sh \
	_tools/downloads/girotron-15b-final-20261129-mm32-rawroot.img \
	_tools/test-results/girotron-15b-restauracao-base-20261118.img
echo "BUILD_MM32_EXIT=$?"