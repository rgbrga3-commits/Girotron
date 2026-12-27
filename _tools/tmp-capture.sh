#!/bin/bash
TAG=${1:-rt1}
D=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
SOCK=/tmp/$TAG-qmp.sock
echo "=== screenshot"
python3 $D/tmp-qmp-shot-unix.py "$SOCK" /tmp/$TAG-shot.ppm
python3 $D/tmp-ppm2png.py /tmp/$TAG-shot.ppm $D/test-results/$TAG-shot.png
echo "=== ram dump"
python3 $D/tmp-dump-ram.py "$SOCK" /tmp/$TAG-ram.bin
ls -l /tmp/$TAG-shot.ppm $D/test-results/$TAG-shot.png /tmp/$TAG-ram.bin