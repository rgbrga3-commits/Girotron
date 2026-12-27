#!/bin/sh
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
cd "$T" || exit 1
python3 tmp-scrdump.py /tmp/el-qmp.sock test-results/diag-k1.ppm
python3 PpmToPng.py test-results/diag-k1.ppm
python3 tmp-dump-ram.py /tmp/el-qmp.sock /tmp/ram.bin
echo dump-pronto
