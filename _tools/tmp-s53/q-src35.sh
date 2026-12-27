#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/net/inet || exit 1
grep -n 'sef_setcb_signal_handler\|sef_local_startup\|sef_startup' inet.c | head
echo '== contexto =='
sed -n '120,170p' inet.c