#!/bin/sh
B=/root/obj.i386/destdir.i386/usr/bin/girotron
echo "SCROLLBACK=$(strings "$B" | grep -c 'editor que se enche')"
echo "ALT=$(strings "$B" | grep -c 'FULLSCREEN')"
echo "NAOCONHECO=$(strings "$B" | grep -c 'nao conheco o comando')"
sha256sum /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/downloads/girotron-15b-llama2-final-menu7-model.img
