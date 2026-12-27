#!/bin/sh
B=/root/obj.i386/destdir.i386/usr/bin/girotron
P=/root/obj.i386/destdir.i386/usr/bin/girotron_pkgin
echo "MEMBARRA=$(strings "$B" | grep -c MEMBARRA)"
echo "ATALHO=$(strings "$P" | grep -c 'atalho no ambiente')"
echo "GIROTRONEXT=$(strings "$P" | grep -c 'atalhos')"
sha256sum /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/downloads/girotron-15b-llama2-final-menu7-model.img
