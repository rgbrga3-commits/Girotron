#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix || exit 1
echo '== quem declara sef_setcb_init_fresh =='
grep -rn 'sef_setcb_init_fresh' include/ | head
echo '== inet.h includes =='
grep -n '#include' net/inet/inet.h | head -30
echo '== proto.h sef =='
grep -n 'sef' net/inet/proto.h | head -20