#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix || exit 1
grep -rn 'RSS_SYS_BASIC_CALLS' servers/rs lib/libsys include | head -20