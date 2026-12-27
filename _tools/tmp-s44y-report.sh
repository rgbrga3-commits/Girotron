#!/bin/sh
# S44Y: sys_getinfo.c + do_getinfo (fim) + e1000.c (BOOT..announce) + trace S44U.
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
OUT=$T/tmp-s44y-report.txt
N=/root/minix-nonpae-fix-ps2/minix
{
    echo "== 1. lib/libsys/sys_getinfo.c =="
    cat $N/lib/libsys/sys_getinfo.c
    echo "== 2. do_getinfo.c linhas 225-260 =="
    sed -n '225,260p' $N/kernel/system/do_getinfo.c
    echo "== 3. e1000.c linhas 125-160 (nonpae) =="
    sed -n '125,160p' $N/drivers/net/e1000/e1000.c
    echo "== 4. grep E1K_DBG no e1000.c =="
    grep -n 'E1K_DBG\|E1K_DEBUG\|outb' $N/drivers/net/e1000/e1000.c | head -20
    echo "== 5. tmp-s44u-build.sh =="
    cat $T/tmp-s44u-build.sh
} > "$OUT" 2>&1
echo "relatorio ok"
