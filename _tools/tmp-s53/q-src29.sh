#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix || exit 1
grep -rn 'USER_PRIV_ID' include | head
grep -rn 'struct priv priv\[\|struct priv \*ppriv_addr' kernel/*.c kernel/*.h 2>/dev/null | head
echo '== onde esta o array priv =='
grep -rln 's_k_call_mask' kernel | head