#!/bin/sh
# S44P (2026-12-22): e1000 instrumentado com rasto na porta 0xE9, imagem de
# ensaio com esse driver, e reposicao do e1000.c limpo no fim.
#
# O objdir real e' /root/minix-src/obj (ver tmp-build-netdrv-fix.sh).
# O e1000 limpo tem de ficar com sha256
# 79ae401ab217b9996019af9db05048b9c16af4be31e4e0c3fafef8087efaecfa
# (o que esta' na entregavel) -- o script imprime o sha no fim.
set -eu
NB=/root/minix-src/obj/tooldir.Linux-4.4.0-19041-Microsoft-x86_64/bin/nbmake-i386
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
OBJ=/root/minix-src/obj/minix/drivers/net/e1000/e1000

echo "== 1) instrumentar e1000.c =="
python3 "$T/tmp-e1000-dbgcon.py"
cd /root/minix-src/minix/drivers/net/e1000
rm -f "$OBJ"
$NB > /tmp/e1000-dbg-build.log 2>&1 || { tail -30 /tmp/e1000-dbg-build.log; exit 1; }
ls -l "$OBJ"
cp "$OBJ" "$T/tmp-s44-e1000-dbg.bin"

echo "== 2) imagem de ensaio (leva o e1000 instrumentado) =="
cd "$T"
python3 tmp-make-s44-diagimg.py

echo "== 3) restaurar e1000.c limpo e reconstruir =="
python3 "$T/tmp-e1000-dbgcon.py" --restore
cd /root/minix-src/minix/drivers/net/e1000
rm -f "$OBJ"
$NB > /tmp/e1000-clean-build.log 2>&1 || { tail -30 /tmp/e1000-clean-build.log; exit 1; }
echo "== fim: sha256 do e1000 limpo (esperado 79ae401a...) =="
sha256sum "$OBJ"
