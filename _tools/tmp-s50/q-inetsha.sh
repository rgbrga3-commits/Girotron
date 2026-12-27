#!/bin/bash
cd /root/obj.i386-nonpae/minix/net/inet
ls -l inet inet.o 2>/dev/null
sha256sum inet
strings inet | grep -c 'GT-S51'
strings inet | grep 'GT-S51'