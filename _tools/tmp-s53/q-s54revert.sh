#!/bin/bash
set -e
cd /root/minix-nonpae-fix-ps2/minix/net/inet
cp inet.c.orig-s54d inet.c
echo INET-C-REVERTIDO
/root/obj.i386-nonpae/nbmake-i386 > /tmp/inet-rev.log 2>&1 || { echo BUILD-FALHOU-inet; tail -10 /tmp/inet-rev.log; exit 1; }
echo INET-BUILD-OK
sha256sum /root/obj.i386-nonpae/minix/net/inet/inet
cd /root/minix-nonpae-fix-ps2/minix/drivers/net/rtl8169
cp rtl8169.c.orig-s54e rtl8169.c
echo RTL-C-REVERTIDO
/root/obj.i386-nonpae/nbmake-i386 > /tmp/rtl-rev.log 2>&1 || { echo BUILD-FALHOU-rtl; tail -10 /tmp/rtl-rev.log; exit 1; }
echo RTL-BUILD-OK
sha256sum /root/obj.i386-nonpae/minix/drivers/net/rtl8169/rtl8169
grep -c 'GT-S54' /root/minix-nonpae-fix-ps2/minix/net/inet/inet.c /root/minix-nonpae-fix-ps2/minix/net/inet/mnx_eth.c /root/minix-nonpae-fix-ps2/minix/net/inet/generic/eth.c /root/minix-nonpae-fix-ps2/minix/drivers/net/rtl8169/rtl8169.c || true