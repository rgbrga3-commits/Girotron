#!/bin/sh
set -eu
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
rm -f downloads/girotron-15b-final-20261129-mm31.img
python3 Patch-Girotron-Menu.py \
	downloads/girotron-15b-final-20261129-mm31-rawroot.img \
	downloads/girotron-15b-final-20261129-mm31.img 1
python3 Dump-GiroTron-BootConfig.py \
	downloads/girotron-15b-final-20261129-mm31.img \
	| grep -E 'timeout=|default='
sha256sum downloads/girotron-15b-final-20261129-mm31.img
ls -l downloads/girotron-15b-final-20261129-mm31.img
echo "== destdir: correcao A5 no binario =="
D=/root/obj.i386/destdir.i386
printf 'marker per-endpoint   -> %s\n' "$(grep -a -c -F 'per-endpoint DMA buffers' "$D/service/usbd" || true)"
printf 'tty00 (deve ser 0)    -> %s\n' "$(grep -a -c -F '/dev/tty00' "$D/service/usbd" || true)"
echo "== fonte sincronizada =="
X=/root/minix-src/minix/drivers/usb/usbd/hcd/xhci/xhci.c
printf 'ep_buffer[            -> %s\n' "$(grep -c 'ep_buffer\[' "$X" || true)"
printf 'ep_busy[              -> %s\n' "$(grep -c 'ep_busy\[' "$X" || true)"
printf 'ep_done[              -> %s\n' "$(grep -c 'ep_done\[' "$X" || true)"
printf 'data_physical no bulk -> %s (0 = todos os endpoints com buffer proprio)\n' \
	"$(grep -c 'xhci_ring_enqueue(ring, controller->data_physical' "$X" || true)"
echo MENU_MM31_DONE