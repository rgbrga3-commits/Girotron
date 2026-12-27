#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/lib/libsys || exit 1
grep -n "couldn't exit\|sef_exit" sef.c | head -20
echo '== sef_exit =='
sed -n "$(grep -n 'void sef_exit' sef.c | head -1 | cut -d: -f1),+35p" sef.c