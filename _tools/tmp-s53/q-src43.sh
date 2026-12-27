#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/net/inet || exit 1
grep -rn 'exit(' *.c generic/*.c 2>/dev/null | grep -v '\*' | head -20
echo '== ip_panic/panic sits =='
grep -rln 'ip_panic' *.c generic/*.c | head