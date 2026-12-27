#!/bin/bash
TAG=${1:-rt1}
WAIT=${2:-45}
D=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
sleep "$WAIT"
bash $D/tmp-status.sh "$TAG"
echo "=== captura fresca"
bash $D/tmp-capture.sh "$TAG"
echo "=== extrator HDC/AHCI"
python3 $D/tmp-extract18.py /tmp/$TAG-ram.bin