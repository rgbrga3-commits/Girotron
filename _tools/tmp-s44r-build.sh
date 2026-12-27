#!/bin/sh
# S44R (2026-12-22): e1000 com marcas 0xE9 e system.conf.d/e1000 com `io e9:1`.
#
# O objdir real e' /root/minix-src/obj (ver tmp-build-netdrv-fix.sh). No fim o
# e1000.c volta ao original e o objdir fica com o e1000 limpo (sha256 tem de
# continuar 79ae401ab217b9996019af9db05048b9c16af4be31e4e0c3fafef8087efaecfa).
set -eu
NB=/root/minix-src/obj/tooldir.Linux-4.4.0-19041-Microsoft-x86_64/bin/nbmake-i386
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
OBJ=/root/minix-src/obj/minix/drivers/net/e1000/e1000

echo "== 1) instrumentar e1000.c =="
python3 "$T/tmp-s44r-e1000-trace.py"
cd /root/minix-src/minix/drivers/net/e1000
rm -f "$OBJ"
$NB > /tmp/e1000-s44r-build.log 2>&1 || { tail -30 /tmp/e1000-s44r-build.log; exit 1; }
ls -l "$OBJ"
cp "$OBJ" "$T/tmp-s44-e1000-trace.bin"

echo "== 2) imagem de ensaio (leva o e1000 instrumentado e io e9:1) =="
cd "$T"
python3 tmp-make-s44-diagimg.py

echo "== 3) restaurar e1000.c limpo e reconstruir =="
python3 "$T/tmp-s44r-e1000-trace.py" --restore
cd /root/minix-src/minix/drivers/net/e1000
rm -f "$OBJ"
$NB > /tmp/e1000-clean-build.log 2>&1 || { tail -30 /tmp/e1000-clean-build.log; exit 1; }
echo "== fim: sha256 do e1000 limpo (esperado 79ae401a...) =="
sha256sum "$OBJ"
