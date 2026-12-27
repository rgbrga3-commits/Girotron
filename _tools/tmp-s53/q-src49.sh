#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/commands/service || exit 1
sed -n '1060,1120p' parse.c
echo '== onde se chama do_system =='
grep -n 'do_system\|rs_start->rss_flags' parse.c | head -20