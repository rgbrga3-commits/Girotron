#!/bin/bash
set -e
cd /root/minix-nonpae-fix-ps2/minix/net/inet
cp inet.c.orig-s54d inet.c
echo REVERTIDO-PARA-GT-S54
python3 /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/tmp-s54-inet-diag-patch.py
/root/obj.i386-nonpae/nbmake-i386 > /tmp/inet-s54d2-build.log 2>&1 || { echo BUILD-FALHOU; tail -20 /tmp/inet-s54d2-build.log; exit 1; }
echo BUILD-OK
cp /root/obj.i386-nonpae/minix/net/inet/inet /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/tmp-s54/inet-diag
echo COPIADO
sha256sum /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/tmp-s54/inet-diag