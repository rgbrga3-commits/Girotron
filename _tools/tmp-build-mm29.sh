#!/bin/sh
# Build mm29:
#  - corrige a regressao da mm27/mm28: um controlador FORCADO sem dispositivos
#    fazia o usbd falhar ("Initializing HCDs, failed") e sem usbd nao ha URBs,
#    nem devman, nem enumeracao -- o rato nunca aparecia. Agora o forcado fica
#    sempre vivo (require_devices=0) e o auto/companheiro continuam a exigir
#    dispositivos.
#  - usb_hid escreve o diagnostico em /var/run/girotron-usb-hid.log (o
#    /dev/tty00 da errno 5 nesta maquina) e o rc resume teclado/rato.
#  - raiz comprimida com zlib (mm27/mm28 ja o faziam).
set -eu
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix
GIROTRON_IMGRD_COMPRESSED=1 \
	./_tools/Build-GiroTron-15b-UsbDrivers-Image.sh \
	_tools/downloads/girotron-15b-final-20261128-mm29-rawroot.img \
	_tools/test-results/girotron-15b-restauracao-base-20261118.img
echo "BUILD_MM29_EXIT=$?"