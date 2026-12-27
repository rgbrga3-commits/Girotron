#!/bin/sh
# S44H..S44L (2026-12-22): reconstroi o libsys com o GET_CPUINFO corrigido e
# os drivers de rede que dependem dele (e1000, rtl8169).
#
# IMPORTANTE (descoberto apos varias voltas): o objdir real do MINIX nesta
# maquina e' /root/minix-src/obj (NAO o `obj/` dentro de cada pasta): os
# binarios ficam em /root/minix-src/obj/minix/...  As copias em
# <pasta>/obj/ estao paradas em 9 de novembro -- usar essas era o erro que
# fez o primeiro teste do e1000 parecer "sem efeito".
set -eu

NB=/root/minix-src/obj/tooldir.Linux-4.4.0-19041-Microsoft-x86_64/bin/nbmake-i386
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools

echo "== 1) patch a fonte do libsys (idempotente) =="
python3 "$T/tmp-patch-tscutil.py"
python3 "$T/tmp-tsc16.py"

echo "== 2) libsys =="
cd /root/minix-src/minix/lib/libsys
touch arch/i386/tsc_util.c
$NB >/tmp/libsys-build.log 2>&1
cp /root/minix-src/obj/minix/lib/libsys/libsys.a \
   /root/minix-src/obj/destdir.girotron/usr/lib/libsys.a
cp /root/minix-src/obj/minix/lib/libsys/libsys.a \
   /root/obj.i386/destdir.i386/usr/lib/libsys.a

echo "== 3) drivers (relink com o libsys novo) =="
for d in e1000 rtl8169; do
    cd "/root/minix-src/minix/drivers/net/$d"
    rm -f "/root/minix-src/obj/minix/drivers/net/$d/$d"
    $NB >"/tmp/$d-build.log" 2>&1
    ls -l "/root/minix-src/obj/minix/drivers/net/$d/$d"
done

echo "== fim: usar estes binarios em Make-Llama2Image.sh =="
