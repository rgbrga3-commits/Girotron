#!/bin/sh
set -eu
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
rm -f downloads/girotron-15b-final-20261129-mm32.img
python3 Patch-Girotron-Menu.py \
	downloads/girotron-15b-final-20261129-mm32-rawroot.img \
	downloads/girotron-15b-final-20261129-mm32.img 1
python3 Dump-GiroTron-BootConfig.py \
	downloads/girotron-15b-final-20261129-mm32.img \
	| grep -E 'timeout=|default='
sha256sum downloads/girotron-15b-final-20261129-mm32.img
ls -l downloads/girotron-15b-final-20261129-mm32.img
echo "== binario: marcador e buffer global (mm30) =="
D=/root/obj.i386/destdir.i386
printf 'marker pending-TRB reuse -> %s\n' "$(grep -a -c -F 'pending-TRB reuse and out-of-turn' "$D/service/usbd" || true)"
printf 'marker per-endpoint (0)  -> %s\n' "$(grep -a -c -F 'per-endpoint DMA buffers' "$D/service/usbd" || true)"
printf 'tty00 (deve ser 0)       -> %s\n' "$(grep -a -c -F '/dev/tty00' "$D/service/usbd" || true)"
echo MENU_MM32_DONE