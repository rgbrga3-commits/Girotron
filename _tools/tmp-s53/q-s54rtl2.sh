#!/bin/bash
set -e
cd /root/minix-nonpae-fix-ps2/minix/drivers/net/rtl8169
cp rtl8169.c.orig-s54e rtl8169.c
echo REVERTIDO
python3 /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/tmp-s54-rtl-diag-patch.py
/root/obj.i386-nonpae/nbmake-i386 > /tmp/rtl-s54e2-build.log 2>&1 || { echo BUILD-FALHOU; tail -15 /tmp/rtl-s54e2-build.log; exit 1; }
echo BUILD-OK
cp /root/obj.i386-nonpae/minix/drivers/net/rtl8169/rtl8169 /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/tmp-s54/rtl8169-diag
echo COPIADO
ls -l /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/tmp-s54/rtl8169-diag