#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix || exit 1
grep -rn 'to RS failed' --include='*.c' . | head -5
echo '== errno 215 =='
grep -rn 'define E[A-Z]*[[:space:]]*215' include 2>/dev/null | head -3
echo '== strerror 215 =='
grep -rn 'not alive' include lib/libc 2>/dev/null | head -5