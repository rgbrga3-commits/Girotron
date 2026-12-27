#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix || exit 1
grep -rn 'ROOT_USR_PROC_NR' include | head
grep -n 'static_priv_id' include/minix/priv.h | head -5