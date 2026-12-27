#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/lib/libsys || exit 1
echo '== onde se instala o handler por omissao =='
grep -rn 'sef_cb_signal_handler *=' . 2>/dev/null | head -20
echo '== inet: signal/sigaction? =='
cd /root/minix-nonpae-fix-ps2/minix/net/inet || exit 1
grep -n 'signal' *.c | head -20