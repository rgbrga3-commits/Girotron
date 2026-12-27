#!/bin/sh
# Build mm26: corrige o usb_hid.cfg (o lexer do devmand nao tem comentarios:
# os comentarios com palavras soltas davam "parsing error" e o devmand
# rejeitava o ficheiro TODO, deixando o teclado e o rato USB sem driver) e
# melhora a modal de drivers (HCD + portas/dispositivos + URBs + alerta de
# erros de sintaxe nos .cfg).
set -eu
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix
GIROTRON_IMGRD_COMPRESSED=0 \
	./_tools/Build-GiroTron-15b-UsbDrivers-Image.sh \
	_tools/downloads/girotron-15b-final-20261128-mm26-rawroot.img \
	_tools/test-results/girotron-15b-restauracao-base-20261118.img
echo "BUILD_MM26_EXIT=$?"