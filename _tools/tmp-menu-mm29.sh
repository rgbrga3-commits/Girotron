#!/bin/sh
set -eu
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
rm -f downloads/girotron-15b-final-20261128-mm29.img
python3 Patch-Girotron-Menu.py \
	downloads/girotron-15b-final-20261128-mm29-rawroot.img \
	downloads/girotron-15b-final-20261128-mm29.img 1
python3 Dump-GiroTron-BootConfig.py \
	downloads/girotron-15b-final-20261128-mm29.img \
	| grep -E 'timeout=|default='
sha256sum downloads/girotron-15b-final-20261128-mm29.img
ls -l downloads/girotron-15b-final-20261128-mm29.img
echo "== destdir: marcadores novos =="
D=/root/obj.i386/destdir.i386
printf 'usbd forced-keeps-up   -> %s\n' "$(grep -a -c -F 'forced and active with no device yet' "$D/service/usbd" || true)"
printf 'usbd companion OHCI   -> %s\n' "$(grep -a -c -F 'companion OHCI active' "$D/service/usbd" || true)"
printf 'usb_hid log to file   -> %s\n' "$(grep -a -c -F 'girotron-usb-hid.log' "$D/service/usb_hid" || true)"
printf 'usb_hid announce      -> %s\n' "$(grep -a -c -F 'announcing input device as' "$D/service/usb_hid" || true)"
printf 'rc resumo hid         -> %s\n' "$(grep -c 'usb_hid log linhas=' /root/minix-src/minix/releasetools/girotron_x86.rc || true)"
echo MENU_MM29_DONE