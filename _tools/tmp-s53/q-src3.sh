#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix || exit 1
sed -n '100,175p' commands/service/service.c
echo '== errno 215 =='
grep -rn '215' include/errno.h minix/include/errno.h 2>/dev/null | head -5
find . -name errno.h -maxdepth 3 | head