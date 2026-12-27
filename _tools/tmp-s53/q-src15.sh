#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/drivers/net || exit 1
ls
echo '== rtl8169 handler =='
grep -n 'SIGTERM\|sig_handler\|signal_handler\|exit(' rtl8169.c | head -20