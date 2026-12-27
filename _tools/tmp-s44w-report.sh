#!/bin/sh
# S44W: compara tsc_util/sys_getinfo/do_getinfo entre a arvore da imagem
# (nonpae) e o minix-src, para explicar porque morre entre BOOT e announce.
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
OUT=$T/tmp-s44w-report.txt
N=/root/minix-nonpae-fix-ps2/minix
S=/root/minix-src/minix
{
    echo "== A. tsc_util.c (nonpae) =="
    sed -n '1,140p' $N/lib/libsys/arch/i386/tsc_util.c
    echo "== B. sys_getinfo prototipo (nonpae) =="
    grep -n -A4 'sys_getinfo' $N/include/minix/syslib.h
    echo "== C. sys_getinfo implementacao (nonpae) =="
    grep -rn -A14 'sys_getinfo' $N/lib/libsys/ | head -60
    echo "== D. m_lsys_krn_sys_getinfo (nonpae ipc.h) =="
    grep -n -A10 'm_lsys_krn_sys_getinfo' $N/include/minix/ipc.h
    echo "== E. m_lsys_krn_sys_getinfo (minix-src ipc.h) =="
    grep -n -A10 'm_lsys_krn_sys_getinfo' $S/include/minix/ipc.h
    echo "== F. do_getinfo (nonpae) =="
    sed -n '1,90p' $N/kernel/system/do_getinfo.c
    echo "== G. e1000.c nonpae: BOOT/announce/tsc =="
    grep -n 'BOOT\|announce\|tsc_calibrate\|E1K_DBG\|panic' \
        $N/drivers/net/e1000/e1000.c | head -40
} > "$OUT" 2>&1
echo "relatorio ok"
