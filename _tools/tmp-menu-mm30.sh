#!/bin/sh
set -eu
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
rm -f downloads/girotron-15b-final-20261129-mm30.img
python3 Patch-Girotron-Menu.py \
	downloads/girotron-15b-final-20261129-mm30-rawroot.img \
	downloads/girotron-15b-final-20261129-mm30.img 1
python3 Dump-GiroTron-BootConfig.py \
	downloads/girotron-15b-final-20261129-mm30.img \
	| grep -E 'timeout=|default='
sha256sum downloads/girotron-15b-final-20261129-mm30.img
ls -l downloads/girotron-15b-final-20261129-mm30.img
echo "== destdir: regra R1/R2 aplicada =="
D=/root/obj.i386/destdir.i386
for f in service/usbd service/usb_hid; do
	printf '%s tty00=%s\n' "$f" "$(grep -a -c -F '/dev/tty00' "$D/$f" || true)"
done
printf 'usbd ficheiro painel      -> %s\n' "$(grep -a -c -F 'girotron-hdc.log' "$D/service/usbd" || true)"
printf 'usb_hid ficheiro proprio  -> %s\n' "$(grep -a -c -F 'girotron-usb-hid.log' "$D/service/usb_hid" || true)"
printf 'libddekit dispatch file   -> %s\n' "$(grep -a -c -F 'girotron-usb-dispatch.log' "$D/usr/lib/libddekit.a" 2>/dev/null || echo '(lib .a: ver objectos)')"
printf 'rc: desktop log           -> %s\n' "$(grep -c 'girotron-desktop.log' /root/minix-src/minix/releasetools/girotron_x86.rc || true)"
printf 'rc: tty00 restante        -> %s\n' "$(grep -c 'tty00' /root/minix-src/minix/releasetools/girotron_x86.rc || true)"
echo MENU_MM30_DONE