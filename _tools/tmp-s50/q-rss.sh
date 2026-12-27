#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix || exit 1
grep -rn 'RSS_SYS_BASIC_CALLS' commands/service/*.c | head
echo '== rs_start flags =='
grep -rn 'rss_flags' commands/service/*.c | head -20