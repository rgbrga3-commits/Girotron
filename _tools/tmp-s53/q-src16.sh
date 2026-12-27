#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/drivers/net/rtl8169 || exit 1
ls
f=$(ls *.c | head -1); echo "ficheiro: $f"
grep -n 'SIGTERM\|sig_handler\|signal_handler\|exit(' "$f" | head -20