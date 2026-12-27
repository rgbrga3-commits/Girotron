#!/bin/sh
# Cria (ou reconstroi) o banco de imagens NTFS do GiroTron e confere-o.
#
# O banco cobre todos os tamanhos de cluster que o mkntfs aceita e os casos que
# um escritor NTFS tem de tratar (vazio, nomes longos, muitos ficheiros,
# ficheiro grande, volume quase cheio). Ver _tools/tests/ntfs_bank.py.
#
# Uso:
#   sh _tools/Make-GiroTron-Ntfs-Bank.sh [--full] [--out DIR] [--verify-only]
#
#   --full         matriz completa (3 tamanhos x 8 clusters): lento e volumoso
#   --out DIR      pasta do banco (por omissao _tools/test-results/ntfs-bank)
#   --verify-only  nao reconstroi: so confere o que ja existe

set -e

ROOT=$(cd "$(dirname "$0")/.." && pwd)
BANK="$ROOT/_tools/test-results/ntfs-bank"
FULL=0
VERIFY_ONLY=0

while [ $# -gt 0 ]; do
    case "$1" in
        --full) FULL=1 ;;
        --verify-only) VERIFY_ONLY=1 ;;
        --out)
            shift
            [ -n "$1" ] || { echo "--out precisa de uma pasta" >&2; exit 2; }
            BANK=$1
            ;;
        *)
            echo "opcao desconhecida: $1" >&2
            exit 2
            ;;
    esac
    shift
done

if [ "$VERIFY_ONLY" -eq 0 ]; then
    if [ "$FULL" -eq 1 ]; then
        python3 "$ROOT/_tools/tests/ntfs_bank.py" --out "$BANK" make --full
    else
        python3 "$ROOT/_tools/tests/ntfs_bank.py" --out "$BANK" make
    fi
fi
python3 "$ROOT/_tools/tests/ntfs_bank.py" --out "$BANK" verify