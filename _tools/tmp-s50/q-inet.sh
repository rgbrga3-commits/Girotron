#!/bin/bash
# S50: perguntas ao inet (quem chama exit, se e' SEF) -- so' leitura.
cd /root/minix-nonpae-fix-ps2/minix/net/inet || exit 1
echo "== sef/sys_whoami =="
grep -nE 'sef_|sys_whoami|init_service' *.c | head -20
echo "== exit/fatal =="
grep -nE 'exit\(|fatal\(' *.c | head -30
echo "== dl_conf/mnx_eth =="
grep -nE 'dl_conf|ENXIO|NWIOGETHSTAT' *.c | head -20
