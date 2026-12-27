#!/bin/sh
# Ronda de escrita sobre UMA imagem do banco, guardando a imagem e o log para
# inspecao (usada para investigar o que o ntfs-3g nao le).
#
#   sh _tools/Probe-Girotron-Ntfs-Uma-Imagem.sh ntfs-simples-16m-c1024.img
set -e

P=$(cd "$(dirname "$0")/.." && pwd)
BANK=$P/_tools/test-results/ntfs-bank
WORK=/tmp/girotron-uma
SRC=$P/minix/commands/girotron
name=${1:-ntfs-simples-16m-c1024.img}

rm -rf "$WORK"
mkdir -p "$WORK"
cc -std=gnu99 -Wall -Wextra -Werror -O1 -I"$SRC" -o "$WORK/ntfs_test" \
    "$P/_tools/tests/girotron_ntfs_host_test.c" "$SRC/girotron_ntfs.c"

cp "$BANK/$name" "$WORK/x.img"
"$WORK/ntfs_test" "$WORK/x.img" "$WORK" 0 write > "$WORK/log.txt" 2>&1 ||
    echo "(o teste devolveu erro)"
cat "$WORK/log.txt"

echo "=== ntfsls com numeros de registo ==="
ntfsls -f -l -i "$WORK/x.img" 2>&1 | head -12

echo "=== registos com \$DATA non-residente ==="
registo=16
while [ "$registo" -le 30 ]; do
    saida=$(python3 "$P/_tools/tests/dump_runs.py" "$WORK/x.img" "$registo" \
        2>/dev/null | sed -n '/0x80/,$p')
    case "$saida" in
        *nao_residente=1*) echo "  registo $registo:"; echo "$saida" | sed 's/^/    /' ;;
    esac
    registo=$((registo + 1))
done
echo "imagem guardada em $WORK/x.img"
