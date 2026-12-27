#!/bin/sh
# S59 (2026-12-26): monta e compila o driver bcm5762 (Broadcom BCM5762).
#
# Arvore: /root/minix-nonpae-fix-ps2   objdir: /root/obj.i386-nonpae
set -eu
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
NB=/root/obj.i386-nonpae/nbmake-i386
OBJ=/root/obj.i386-nonpae
TREE=/root/minix-nonpae-fix-ps2/minix

echo "== 1) montar (adapt) =="
python3 "$T/tmp-s59-adapt.py"

echo "== 2) construir =="
cd "$TREE/drivers/net/bcm5762"
if $NB > /tmp/s59-build.log 2>&1; then
	echo "ok bcm5762"
else
	echo "FALHOU bcm5762:"
	grep -E "error|Error|warning: .*\[-W" /tmp/s59-build.log | head -60
	tail -20 /tmp/s59-build.log
	exit 1
fi

echo "== 3) binario =="
OBJBIN="$OBJ/minix/drivers/net/bcm5762/bcm5762"
ls -l "$OBJBIN"
sha256sum "$OBJBIN"
echo "== fim =="
