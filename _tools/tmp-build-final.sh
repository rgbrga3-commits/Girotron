#!/bin/sh
# Build final (mm24): entrada NAO BLOQUEANTE + correcoes xHCI, RAM-root via A.
# O menu final e aplicado a seguir por Patch-Girotron-Menu.py <img> <out> 4
# (default = USB forcado EHCI, o ramo que faz transferencias e da disco USB).
set -eu
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix
cp minix/drivers/usb/usbd/hcd/xhci/xhci.c \
	/root/minix-src/minix/drivers/usb/usbd/hcd/xhci/xhci.c
cp minix/commands/girotron/girotron_desktop.c \
	/root/minix-src/minix/commands/girotron/girotron_desktop.c
GIROTRON_IMGRD_COMPRESSED=0 \
	./_tools/Build-GiroTron-15b-UsbDrivers-Image.sh \
	_tools/downloads/girotron-15b-final-20261128-mm24-rawroot.img \
	_tools/test-results/girotron-15b-restauracao-base-20261118.img
echo "BUILD_MM24_EXIT=$?"