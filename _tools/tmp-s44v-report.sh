#!/bin/sh
# S44V: recolhe o resultado do ensaio S44U num ficheiro do lado Windows (para
# ser lido com read_files, sem gastar o terminal do chat).
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
OUT=$T/tmp-s44v-report.txt
{
    echo "== /tmp/s44.dbg (strings) =="
    strings /tmp/s44.dbg 2>/dev/null | head -40
    echo "== /tmp/s44.dbg (hexdump, primeiros 64 bytes) =="
    od -An -tx1 -N 64 /tmp/s44.dbg 2>/dev/null
    echo "== serial: linhas S44 =="
    grep -n 'S44' /tmp/s44.ser 2>/dev/null | tail -12
    echo "== serial: ultimas 8 linhas =="
    tail -8 /tmp/s44.ser 2>/dev/null
    echo "== e1000 no objdir =="
    ls -l /root/obj.i386-nonpae/minix/drivers/net/e1000/e1000 \
          /root/obj.i386-nonpae/minix/drivers/net/rtl8169/rtl8169 2>&1
    echo "== sys_getinfo (arvore da imagem) =="
    grep -n 'sys_getinfo' \
        /root/minix-nonpae-fix-ps2/minix/include/minix/syslib.h | head -5
    echo "== CONFIG_MAX_CPUS do kernel =="
    sed -n '1,16p' /root/minix-nonpae-fix-ps2/minix/kernel/kernel.h
} > "$OUT" 2>&1
echo "relatorio: $OUT"
