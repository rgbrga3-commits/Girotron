#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/net/inet || exit 1
grep -n 'static void inet_cb_signal_handler(int signo)' -A 20 inet.c | tail -22