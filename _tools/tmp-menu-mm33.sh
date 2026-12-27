#!/bin/sh
set -eu
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
rm -f downloads/girotron-15b-final-20261129-mm33.img
python3 Patch-Girotron-Menu.py \
	downloads/girotron-15b-final-20261129-mm33-rawroot.img \
	downloads/girotron-15b-final-20261129-mm33.img 1
python3 Dump-GiroTron-BootConfig.py \
	downloads/girotron-15b-final-20261129-mm33.img \
	| grep -E 'timeout=|default='
sha256sum downloads/girotron-15b-final-20261129-mm33.img
ls -l downloads/girotron-15b-final-20261129-mm33.img
echo "== fonte sincronizada (espera com sono nos 3) =="
R=/root/minix-src/minix/drivers/usb/usbd/hcd
printf 'ehci spins -> %s\n' "$(grep -c 'spins <= 32u' "$R/ehci/ehci.c" || true)"
printf 'ohci spins -> %s\n' "$(grep -c 'spins <= 32u' "$R/ohci/ohci.c" || true)"
printf 'xhci spins -> %s\n' "$(grep -c 'spins <= 32u' "$R/xhci/xhci.c" || true)"
printf 'xhci ep_busy/ep_done (0) -> %s\n' "$(grep -c 'ep_busy\[\|ep_done\[' "$R/xhci/xhci.c" || true)"
printf 'tty00 no binario (0)     -> %s\n' "$(grep -a -c -F '/dev/tty00' /root/obj.i386/destdir.i386/service/usbd || true)"
echo MENU_MM33_DONE