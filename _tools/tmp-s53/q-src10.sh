#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix || exit 1
grep -rn 'RSS_SYS_BASIC_CALLS' --include='*.c' --include='*.h' . | head -20
echo '== rss_flags em parse.c =='
grep -n 'rss_flags' commands/service/parse.c | head -20
echo '== basic_kc =='
grep -rn 'basic_kc' servers/rs/*.c | head