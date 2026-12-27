#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/commands/service || exit 1
sed -n '875,900p' parse.c
echo '=== do_system fim ==='
sed -n '900,925p' parse.c