#!/bin/sh
B=/root/obj.i386/destdir.i386/usr/bin/girotron
echo "REBOOTFORC=$(strings "$B" | grep -c 'reboot forcado')"
echo "NAOCONHECO=$(strings "$B" | grep -c 'nao conheco o comando')"
echo "LOOPAUTO=$(strings "$B" | grep -c 'loop automatico')"
echo "SHELLTITULO=$(strings "$B" | grep -c 'Shell colorida')"
sha256sum /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/downloads/girotron-15b-llama2-final-menu7-model.img
