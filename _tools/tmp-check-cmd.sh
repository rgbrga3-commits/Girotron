#!/bin/sh
B=/root/obj.i386/destdir.i386/usr/bin/girotron
echo "NAOCONHECO=$(strings "$B" | grep -c 'nao conheco o comando')"
echo "STARTUSO=$(strings "$B" | grep -c 'uso: start')"
echo "LOOPAUTO=$(strings "$B" | grep -c 'loop automatico')"
echo "MEMBARRA=$(strings "$B" | grep -c MEMBARRA)"
sha256sum /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/downloads/girotron-15b-llama2-final-menu7-model.img
