#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/commands/service || exit 1
grep -n 'parse_config(' service.c | head
sed -n "$(grep -n 'l= parse_config\|parse_config(' service.c | head -1 | cut -d: -f1),+30p" service.c