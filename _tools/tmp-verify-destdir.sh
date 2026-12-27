#!/bin/sh
set -eu
D=/root/obj.i386/destdir.i386
echo "== usbd (multi-HCD) =="
for m in "companion OHCI active" "OHCI companion" "EHCI companion" "no forced host controller available"; do
	printf '%s -> %s\n' "$m" "$(grep -a -c -F "$m" "$D/service/usbd" || true)"
done
echo "== desktop (modal) =="
for m in "portas/disp" "erro(s) de sintaxe" "ALERTA: %d erro(s)" "Portas AZUIS sao do xHCI"; do
	printf '%s -> %s\n' "$m" "$(grep -a -c -F "$m" "$D/usr/bin/girotron" || true)"
done
echo "== cfg (deve ter 0 comentarios) =="
printf 'linhas com # -> %s\n' "$(grep -c '^#' "$D/etc/devmand/usb_hid.cfg" || true)"
printf 'usb_hid_any -> %s\n' "$(grep -c 'usb_hid_any' "$D/etc/devmand/usb_hid.cfg" || true)"
echo "== memory comprimido =="
printf 'GIROTRON_IMGRD marcador -> %s\n' "$(grep -a -c -F 'imgrd inflate' "$D/service/memory" || true)"
echo VERIFY_DESTDIR_DONE