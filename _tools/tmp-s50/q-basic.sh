#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix || exit 1
echo '== SYS_BASIC_CALLS =='
grep -n 'SYS_BASIC_CALLS' include/minix/com.h | head
grep -n 'SYS_BASIC_CALLS' -B 8 include/minix/com.h | head -30
echo '== rs edit_slot =='
grep -n 'SYS_BASIC_CALLS' servers/rs/*.c | head