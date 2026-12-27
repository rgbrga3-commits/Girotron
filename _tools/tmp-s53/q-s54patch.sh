#!/bin/bash
set -e
python3 /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/tmp-s54-inet-panic-patch.py
cd /root/minix-nonpae-fix-ps2/minix/net/inet
/root/obj.i386-nonpae/nbmake-i386 > /tmp/inet-s54-build.log 2>&1 || { echo BUILD-FALHOU; tail -20 /tmp/inet-s54-build.log; exit 1; }
echo BUILD-OK
ls -l /root/obj.i386-nonpae/minix/net/inet/inet
mkdir -p /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/tmp-s54
cp /root/obj.i386-nonpae/minix/net/inet/inet /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/tmp-s54/inet
echo COPIADO
sha256sum /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/tmp-s54/inet