#!/bin/bash
set -e
cd /root/minix-nonpae-fix-ps2/minix/net/inet
cp mnx_eth.c.orig-s54 mnx_eth.c
cp generic/eth.c.orig-s54 generic/eth.c
echo MNX-ETH-REVERTIDO
grep -c 'GT-S54' mnx_eth.c generic/eth.c || true
/root/obj.i386-nonpae/nbmake-i386 > /tmp/inet-rev2.log 2>&1 || { echo BUILD-FALHOU; tail -10 /tmp/inet-rev2.log; exit 1; }
echo INET-BUILD-OK
sha256sum /root/obj.i386-nonpae/minix/net/inet/inet