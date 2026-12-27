#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix || exit 1
echo '== libnetdriver =='
find . -type d -name 'libnetdriver' | head
ls lib/libnetdriver/src 2>/dev/null