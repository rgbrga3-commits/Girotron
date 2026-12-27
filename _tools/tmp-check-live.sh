#!/bin/sh
B=/root/obj.i386/destdir.i386/usr/bin/girotron
echo "SHELLWIN=$(strings "$B" | grep -c 'editor no grid')"
echo "LOOPLIVE=$(strings "$B" | grep -c 'Loop automatico')"
echo "MEMBARRA=$(strings "$B" | grep -c MEMBARRA)"
echo "CPULINE=$(strings "$B" | grep -c 'cpu\[0-9\]')"
sha256sum /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/downloads/girotron-15b-llama2-final-menu7-model.img
