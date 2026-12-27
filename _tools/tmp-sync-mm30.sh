#!/bin/sh
set -eu
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
for f in minix/drivers/usb/usbd/base/usbd.c \
         minix/drivers/usb/usbd/base/i386/usbd_i386.c \
         minix/lib/libddekit/src/usb_server.c \
         minix/lib/libddekit/src/dde.c \
         minix/drivers/usb/usb_hid/usb_hid.c \
         minix/drivers/usb/usb_hid/usb_hid.cfg \
         minix/drivers/usb/usbd/hcd/xhci/xhci.c \
         minix/drivers/usb/usbd/include/usbd/usbd_common.h \
         minix/commands/girotron/girotron_desktop.c \
         minix/patches/apply-girotron-minix-patches.sh; do
	if cmp -s "$P/$f" "/root/minix-src/$f"; then
		echo "SINC_OK   $f"
	else
		echo "SINC_DIFF $f"
	fi
done
echo SYNC_MM30_DONE