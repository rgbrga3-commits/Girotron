#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix || exit 1
sed -n '870,900p' commands/service/parse.c
echo '== 780-800 =='
sed -n '780,800p' commands/service/parse.c