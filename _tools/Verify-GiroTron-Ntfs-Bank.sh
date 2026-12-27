#!/bin/sh
# Confere o banco de imagens NTFS sem o reconstruir: usa a biblioteca do
# GiroTron (montagem e listagem), o ntfsls/ntfscat do ntfs-3g e o ntfsfix -n.
#
# Este e o comando a correr ANTES e DEPOIS de o GiroTron escrever no volume: o
# antes prova que o banco esta intacto, o depois prova que a escrita nao
# estragou nada e que o ficheiro novo ficou legivel.
#
# Uso:
#   sh _tools/Verify-GiroTron-Ntfs-Bank.sh [--out DIR]

set -e

ROOT=$(cd "$(dirname "$0")/.." && pwd)
BANK="$ROOT/_tools/test-results/ntfs-bank"

if [ "$1" = "--out" ] && [ -n "$2" ]; then
    BANK=$2
fi
python3 "$ROOT/_tools/tests/ntfs_bank.py" --out "$BANK" verify