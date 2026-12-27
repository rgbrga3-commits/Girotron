#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix || exit 1
sed -n '272,290p' include/minix/com.h
echo '== rs manager 1350-1370 / 1410-1430 =='
sed -n '1352,1368p' servers/rs/manager.c
sed -n '1412,1426p' servers/rs/manager.c