#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix || exit 1
echo '=== do_system inicio ==='
sed -n "$(grep -n '^static void do_system' commands/service/parse.c | cut -d: -f1),+40p" commands/service/parse.c