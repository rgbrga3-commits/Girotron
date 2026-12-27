#!/bin/sh
set -eu
D=/root/obj.i386/destdir.i386
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
echo "== binario do usbd (libddekit linkado) =="
printf 'girotron-usb-dispatch.log -> %s\n' "$(grep -a -c -F 'girotron-usb-dispatch.log' "$D/service/usbd" || true)"
printf 'tty00 no binario usbd    -> %s\n' "$(grep -a -c -F '/dev/tty00' "$D/service/usbd" || true)"
echo "== rc do projeto (o que entra na imagem) =="
printf 'girotron-desktop.log     -> %s\n' "$(grep -c 'girotron-desktop.log' "$P/minix/releasetools/girotron_x86.rc" || true)"
printf 'linhas com tty00         -> %s\n' "$(grep -c 'tty00' "$P/minix/releasetools/girotron_x86.rc" || true)"
grep -n 'tty00' "$P/minix/releasetools/girotron_x86.rc" || true
echo "== rawprobe =="
printf 'tty00                    -> %s\n' "$(grep -c 'tty00' "$P/minix/releasetools/girotron_rawprobe_rc.sh" || true)"
printf 'log proprio              -> %s\n' "$(grep -c 'girotron-rawprobe.log' "$P/minix/releasetools/girotron_rawprobe_rc.sh" || true)"
echo CHECK_MM30_DONE