#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix || exit 1
echo '== sef_setcb_signal_handler em include =='
grep -rn 'sef_setcb_signal_handler' include/ | head
echo '== RS: r_stop_tm / SIGKILL =='
grep -n 'r_stop_tm\|SIGKILL\|crash_service' servers/rs/request.c servers/rs/manager.c | head -40