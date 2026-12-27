#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix || exit 1
grep -rn 'psi_endpoint\|p_endpoint' include/ fs/ ../include 2>/dev/null | head -10
echo '== psinfo struct =='
grep -rn 'struct psinfo' -A 25 /root/minix-nonpae-fix-ps2/minix/../include 2>/dev/null | head -30
find /root/minix-nonpae-fix-ps2 -name 'psinfo.h' | head