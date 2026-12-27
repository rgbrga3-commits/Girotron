#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix || exit 1
echo "== libsys sef: SIGTERM/exit =="
grep -rn "SIGTERM" lib/libsys/*.c lib/libsys/*.h 2>/dev/null | head -20
echo "== sef signal cb default =="
grep -rn "sef_cb_signal\\|signal_handler" lib/libsys/*.c | head -30
echo "== inet signal =="
grep -rn "signal\\|SIGTERM" net/inet/*.c | head -20
