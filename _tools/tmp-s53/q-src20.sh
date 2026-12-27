#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix || exit 1
grep -n 'priv' kernel/system/do_fork.c | head -30