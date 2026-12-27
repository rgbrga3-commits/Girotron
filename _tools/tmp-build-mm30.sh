#!/bin/sh
# Build mm30 — regra "logs em ficheiro, terminal nunca requisito" (R1/R2) e
# "nada bloqueia" (R3), aplicada a todo o projeto:
#   usbd.c          - deixa de escrever em /dev/tty00 (so girotron-hdc.log)
#   usb_server.c    - dispatch vai para girotron-usb-dispatch.log
#   usb_hid.c       - so girotron-usb-hid.log
#   girotron_x86.rc - stdout do desktop para girotron-desktop.log;
#                     rawprobe escreve no proprio log
#   desktop/xhci/dde/usbd_common - comentarios alinhados com o procedimento
# Raiz comprimida com zlib (default).
set -eu
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix
GIROTRON_IMGRD_COMPRESSED=1 \
	./_tools/Build-GiroTron-15b-UsbDrivers-Image.sh \
	_tools/downloads/girotron-15b-final-20261129-mm30-rawroot.img \
	_tools/test-results/girotron-15b-restauracao-base-20261118.img
echo "BUILD_MM30_EXIT=$?"