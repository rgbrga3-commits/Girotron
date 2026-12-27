#!/bin/sh
# S44AC: porque e' que o link usa o destdir do minix-src? Qual o libsys certo?
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
OUT=$T/tmp-s44ac-report.txt
{
    echo "== 1. wrapper nbmake-i386 =="
    cat /root/obj.i386-nonpae/nbmake-i386
    echo "== 2. topo do obj.i386-nonpae =="
    ls /root/obj.i386-nonpae/ | head -30
    echo "== 3. destdir do nonpae? =="
    ls -ld /root/obj.i386-nonpae/destdir* 2>&1
    ls -l /root/obj.i386-nonpae/destdir*/usr/lib/libsys.a 2>&1
    echo "== 4. libsys.a do destdir do minix-src =="
    ls -l /root/minix-src/obj/destdir.i386/usr/lib/libsys.a 2>&1
    mkdir -p /tmp/s44ac && cd /tmp/s44ac && rm -f tsc_util.o
    ar x /root/minix-src/obj/destdir.i386/usr/lib/libsys.a tsc_util.o 2>&1
    objdump -d tsc_util.o 2>/dev/null | awk '/<tsc_calibrate>:/,/^$/' | head -10
    echo "== 5. build.sh / Makefile.inc do obj.i386-nonpae =="
    grep -n 'DESTDIR\|sysroot\|destdir' /root/obj.i386-nonpae/Makefile.inc \
        /root/obj.i386-nonpae/build.sh 2>&1 | head -20
    echo "== 6. sysroot no log do e1000 =="
    head -3 /tmp/nonpae-e1000.log 2>&1
} > "$OUT" 2>&1
echo "relatorio ok"
