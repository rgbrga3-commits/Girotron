#!/bin/sh
# S44AA: o e1000 liga o tsc_calibrate NOVO (buffer 256) ou o ANTIGO (16)?
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
OUT=$T/tmp-s44aa-report.txt
O=/root/obj.i386-nonpae/minix
{
    echo "== 1. objdump tsc_calibrate no e1000 do objdir =="
    objdump -d $O/drivers/net/e1000/e1000 | awk '/<tsc_calibrate>:/,/^$/' | head -40
    echo "== 2. objdump tsc_calibrate no e1000 de TRACE (63829 B)? =="
    ls -l $O/drivers/net/e1000/e1000
    echo "== 3. libsys.a e tsc_util.o =="
    ls -l $O/lib/libsys/libsys.a $O/lib/libsys/arch/i386/tsc_util.o 2>&1
    echo "== 4. tsc_util.o: frame do tsc_calibrate =="
    objdump -d $O/lib/libsys/arch/i386/tsc_util.o | \
        awk '/<tsc_calibrate>:/,/^$/' | head -25
    echo "== 5. membros de libsys.a com tsc_util =="
    ar t $O/lib/libsys/libsys.a | grep -i tsc
    echo "== 6. tmp-build-netdrv-nonpae.sh =="
    cat $T/tmp-build-netdrv-nonpae.sh
    echo "== 7. struct cpu_info (nonpae) =="
    grep -rn -A12 'struct cpu_info {' \
        /root/minix-nonpae-fix-ps2/minix/include/ | head -30
} > "$OUT" 2>&1
echo "relatorio ok"
