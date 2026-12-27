#!/bin/sh
# S44U (2026-12-22): rasto 0xE9 no e1000 da ARVORE DA IMAGEM
# (/root/minix-nonpae-fix-ps2, objdir /root/obj.i386-nonpae).
#
# Contexto: com os drivers compilados nessa arvore (phys_bytes 32) o
# `service -c up /service/e1000` passou a dar 215 (EDEADEPT) -- o driver morre
# no arranque.  Estas marcas dizem se chega ao BOOT (sef_cb_init_fresh) e se
# passa do tsc_calibrate ("E1K announce").
set -eu
NB=/root/obj.i386-nonpae/nbmake-i386
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
OBJ=/root/obj.i386-nonpae/minix/drivers/net/e1000/e1000
E1000_SRC=/root/minix-nonpae-fix-ps2/minix/drivers/net/e1000/e1000.c
export E1000_SRC

echo "== 1) instrumentar e1000.c (arvore da imagem) =="
python3 "$T/tmp-s44r-e1000-trace.py"
cd /root/minix-nonpae-fix-ps2/minix/drivers/net/e1000
rm -f "$OBJ"
$NB > /tmp/nonpae-e1000-trace.log 2>&1 || { tail -30 /tmp/nonpae-e1000-trace.log; exit 1; }
ls -l "$OBJ"

echo "== 2) imagem de ensaio =="
cd "$T"
python3 tmp-make-s44-diagimg.py

echo "== 3) restaurar e1000.c e reconstruir =="
python3 "$T/tmp-s44r-e1000-trace.py" --restore
cd /root/minix-nonpae-fix-ps2/minix/drivers/net/e1000
rm -f "$OBJ"
$NB > /tmp/nonpae-e1000-clean.log 2>&1 || { tail -30 /tmp/nonpae-e1000-clean.log; exit 1; }
sha256sum "$OBJ"
