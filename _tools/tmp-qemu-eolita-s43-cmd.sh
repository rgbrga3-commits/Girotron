#!/bin/sh
# Ensaio S43: corre comandos no Terminal do GiroTron (consola do desktop) e
# captura o ecra. O console executa linhas arbitrarias em /bin/sh -c.
#   sh tmp-qemu-eolita-s43-cmd.sh <porta> <prefixo> <comando...>
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
cd "$P" || exit 1
PORT=${1:-5582}
PREFIX=${2:-test-results/s43c}
CMDFILE=${3:-tmp-s43-cmd.txt}
BLOCK=${4:-6}
PAUSE=${5:-14}
CLEAN=${6:-}
LINE=$(cat "$CMDFILE")
echo "comando: $LINE"
python3 tmp-qmp-slowline.py "$PORT" "$PREFIX.ppm" "$LINE" "$BLOCK" "$PAUSE" "$CLEAN" \
    2>&1 | tail -n 6
python3 PpmToPng.py "$PREFIX.ppm"
echo "captura: $PREFIX.png"