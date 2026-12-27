#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/minix/init || exit 1
grep -n 'exit(' init.c | head -20
echo '== contexto =='
for n in $(grep -n 'exit(' init.c | cut -d: -f1 | head -6); do echo "--- linha $n"; sed -n "$((n-6)),$((n+2))p" init.c; done