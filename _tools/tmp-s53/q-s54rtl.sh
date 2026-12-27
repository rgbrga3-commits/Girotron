#!/bin/bash
set -e
python3 /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/tmp-s54-rtl-diag-patch.py
cd /root/minix-nonpae-fix-ps2/minix/drivers/net/rtl8169
/root/obj.i386-nonpae/nbmake-i386 > /tmp/rtl-s54e-build.log 2>&1 || { echo BUILD-FALHOU; tail -20 /tmp/rtl-s54e-build.log; exit 1; }
echo BUILD-OK
ls -l /root/obj.i386-nonpae/minix/drivers/net/rtl8169/rtl8169
cp /root/obj.i386-nonpae/minix/drivers/net/rtl8169/rtl8169 /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/tmp-s54/rtl8169-diag
echo COPIADO
sha256sum /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/tmp-s54/rtl8169-diag