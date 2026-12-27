#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/net/inet || exit 1
grep -n 'inet_cb_signal_handler' -A 25 inet.c | head -45