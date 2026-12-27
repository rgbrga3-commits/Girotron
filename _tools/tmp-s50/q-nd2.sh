#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/lib/libnetdriver || exit 1
ls -R | head -30
echo '== exit na lib =='
grep -rn 'exit(\|sef_exit' . | head -20