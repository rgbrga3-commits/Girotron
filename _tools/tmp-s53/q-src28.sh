#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/kernel || exit 1
grep -n 'priv\|s_k_call_mask\|USER' table.c | head -30