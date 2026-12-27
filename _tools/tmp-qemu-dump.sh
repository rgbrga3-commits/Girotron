#!/bin/sh
# Arranca o QEMU do perfil HP, espera, tira um retrato e despeja a RAM.
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
cd "$T" || exit 1
rm -f /tmp/ram.bin
echo "== 1) arrancar qemu =="
sh tmp-qemu-eolita-live.sh "" 110
echo "== 2) retrato =="
python3 tmp-scrdump.py /tmp/el-qmp.sock test-results/diag-k1.ppm
python3 PpmToPng.py test-results/diag-k1.ppm
echo "== 3) despejo da RAM =="
python3 tmp-dump-ram.py /tmp/el-qmp.sock /tmp/ram.bin
ls -l /tmp/ram.bin
pkill -x qemu-system-i386
echo dump-pronto
