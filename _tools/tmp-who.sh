#!/bin/sh
# S44R: estado do WSL / fonte MINIX
echo "== uname =="
uname -a
echo "== minix-src =="
ls -d /root/minix-src/minix 2>&1
ls /root/minix-src/minix/net/inet/src 2>&1 | head -20
echo "== qemu =="
which qemu-system-i386 2>&1
qemu-system-i386 --version 2>&1 | head -2
echo "== obj =="
ls -la /root/minix-src/obj/minix/drivers/net/e1000/e1000 2>&1
ls -la /root/minix-src/obj/minix/drivers/net/rtl8169/rtl8169 2>&1
echo "== imagens =="
ls -la /root/minix-src/ | head -30
