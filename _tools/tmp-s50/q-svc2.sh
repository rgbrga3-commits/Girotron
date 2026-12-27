#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/commands/service || exit 1
ls -l parse.c /root/obj.i386-nonpae/minix/commands/service/service
strings /root/obj.i386-nonpae/minix/commands/service/service | grep -x 'EXIT'
grep -c 'GT-S49' parse.c