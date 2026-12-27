#!/bin/sh
# Build mm23: xHCI com BSR=0 (SET_ADDRESS real), ERSTSZ compativel e
# diagnostico do output device context; RAM-root descomprimido (via A).
set -eu
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix
cp minix/drivers/usb/usbd/hcd/xhci/xhci.c \
	/root/minix-src/minix/drivers/usb/usbd/hcd/xhci/xhci.c
GIROTRON_IMGRD_COMPRESSED=0 \
	./_tools/Build-GiroTron-15b-UsbDrivers-Image.sh \
	_tools/downloads/girotron-15b-usb-controllers-20261128-mm23-rawroot.img \
	_tools/test-results/girotron-15b-restauracao-base-20261118.img
echo "BUILD_MM23_EXIT=$?"