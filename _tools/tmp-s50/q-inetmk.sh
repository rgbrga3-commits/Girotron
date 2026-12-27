#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/net/inet || exit 1
head -30 Makefile
echo '== obj dir =='
ls -d /root/obj.i386-nonpae 2>/dev/null
ls -l inet 2>/dev/null