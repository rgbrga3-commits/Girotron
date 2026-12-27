#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/etc || exit 1
ls system.conf.d 2>/dev/null
for f in system.conf.d/*; do echo "== $f"; grep -n 'system' "$f"; done
echo '== system.conf (system keywords) =='
grep -n 'system' system.conf | head -20