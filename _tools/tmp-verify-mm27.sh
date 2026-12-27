#!/bin/sh
set -eu
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/downloads
IMG=girotron-15b-final-20261128-mm27.img
for marker in "companion OHCI active" "OHCI companion" "host controller forced by boot option" "usb_hid_any" "portas/disp" "erro(s) de sintaxe" "Compressed root image"; do
	count=$(grep -a -c -F "$marker" "$IMG" || true)
	echo "$marker -> $count"
done
echo "comentario antigo no cfg (deve ser 0):"
grep -a -c -F "teclados e ratos de marca" "$IMG" || true
echo VERIFY_MM27_DONE