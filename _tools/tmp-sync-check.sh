#!/bin/sh
set -eu
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
for f in minix/drivers/usb/usbd/base/i386/usbd_i386.c \
         minix/commands/girotron/girotron_desktop.c \
         minix/drivers/usb/usb_hid/usb_hid.cfg; do
	if cmp -s "$P/$f" "/root/minix-src/$f"; then
		echo "SINC_OK  $f"
	else
		echo "SINC_DIFF $f"
	fi
done
echo SYNC_CHECK_DONE