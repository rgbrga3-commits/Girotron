#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/commands/service || exit 1
sed -n '1120,1175p' parse.c
echo '== chamada a do_config =='
grep -n 'do_config(' parse.c | head