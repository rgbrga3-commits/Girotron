#!/bin/sh
B=/root/obj.i386/destdir.i386/usr/bin/girotron
echo "CPUINST=$(strings "$B" | grep -c 'INSTANTANEO')"
echo "WINSIZE=$(strings "$B" | grep -c 'TIOCSWINSZ')"
echo "NAOCONHECO=$(strings "$B" | grep -c 'nao conheco o comando')"
echo "LOOPAUTO=$(strings "$B" | grep -c 'loop automatico')"
sha256sum /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/downloads/girotron-15b-llama2-final-menu7-model.img
