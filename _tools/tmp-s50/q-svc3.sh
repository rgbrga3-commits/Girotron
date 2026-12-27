#!/bin/bash
B=/root/obj.i386-nonpae/minix/commands/service/service
off=$(grep -aob PRIVCTL $B | head -1 | cut -d: -f1)
echo "off=$off"
dd if=$B bs=1 skip=$((off-8)) count=72 2>/dev/null | od -c | head -8