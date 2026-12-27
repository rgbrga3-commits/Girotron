#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/servers/rs || exit 1
grep -n 'edit_slot\|do_start\|RSS_SYS_BASIC_CALLS\|rss_system' *.c | head -30