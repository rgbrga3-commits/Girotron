#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/commands/service || exit 1
echo '== system_tab em parse.c =='
grep -n 'system_tab' -A 40 parse.c | head -60