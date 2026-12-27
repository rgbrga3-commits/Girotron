#!/bin/sh
# S44AB: porque e' que o e1000 ligou o tsc_calibrate ANTIGO?
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
OUT=$T/tmp-s44ab-report.txt
{
    echo "== 1. todas as libsys.a / tsc_util.o no objdir =="
    find /root/obj.i386-nonpae -name 'libsys.a' -o -name 'tsc_util.o' \
        2>/dev/null | xargs ls -l 2>&1
    echo "== 2. tsc_calibrate dentro do libsys.a do objdir =="
    mkdir -p /tmp/s44ab && cd /tmp/s44ab && rm -f tsc_util.o
    ar x /root/obj.i386-nonpae/minix/lib/libsys/libsys.a tsc_util.o 2>&1
    objdump -d tsc_util.o 2>/dev/null | awk '/<tsc_calibrate>:/,/^$/' | head -12
    echo "== 3. log do build do libsys =="
    tail -25 /tmp/nonpae-libsys.log 2>&1
    echo "== 4. log do build do e1000 (link) =="
    grep -n 'tsc_util\|libsys\|cc ' /tmp/nonpae-e1000.log 2>&1 | tail -15
    echo "== 5. datas dos fontes =="
    ls -l /root/minix-nonpae-fix-ps2/minix/lib/libsys/arch/i386/tsc_util.c \
          /root/minix-nonpae-fix-ps2/minix/lib/libsys/Makefile 2>&1
    echo "== 6. Makefile libsys: SRCS/tsc =="
    grep -n 'tsc_util\|arch/i386\|SRCS' \
        /root/minix-nonpae-fix-ps2/minix/lib/libsys/Makefile | head -20
} > "$OUT" 2>&1
echo "relatorio ok"
