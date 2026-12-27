#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix || exit 1
echo '=== rs/manager.c 1390-1435 ==='
sed -n '1390,1435p' servers/rs/manager.c
echo '=== do_privctl.c 120-160 ==='
sed -n '120,160p' kernel/system/do_privctl.c