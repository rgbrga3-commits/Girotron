#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/commands/service || exit 1
grep -n 'progname' service.c | head -20
echo '== parse.c progname =='
grep -n 'progname' parse.c | head -20