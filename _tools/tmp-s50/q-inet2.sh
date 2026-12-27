#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/net/inet || exit 1
echo '== inet.c 40-160 =='
sed -n '40,160p' inet.c
echo '== includes =='
sed -n '1,40p' inet.c