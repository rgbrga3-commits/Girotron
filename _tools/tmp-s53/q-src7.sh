#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix || exit 1
grep -rn 's_k_call_mask' servers/rs lib/libsys kernel/*.c kernel/system/*.c 2>/dev/null | head -30