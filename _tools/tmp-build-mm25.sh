#!/bin/sh
# Build final mm25: entrada nao bloqueante + ABNT2 + modal de drivers +
# usb_hid universal (teclado/rato USB de qualquer HID) + correcoes xHCI.
set -eu
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix
GIROTRON_IMGRD_COMPRESSED=0 \
	./_tools/Build-GiroTron-15b-UsbDrivers-Image.sh \
	_tools/downloads/girotron-15b-final-20261128-mm25-rawroot.img \
	_tools/test-results/girotron-15b-restauracao-base-20261118.img
echo "BUILD_MM25_EXIT=$?"