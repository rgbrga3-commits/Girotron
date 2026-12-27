#!/bin/sh
# Prova o descompressor gzip do GiroTron contra o gzip real.
#
# Casos: vazio, pequeno, texto muito repetido (exercita a janela de 32K) e
# binario grande (exercita blocos dinamicos de varios MB), em tres niveis.
set -e

ROOT=$(cd "$(dirname "$0")/.." && pwd)
SRC="$ROOT/minix/commands/girotron"
WORK="${TMPDIR:-/tmp}/girotron-inflate"

rm -rf "$WORK"
mkdir -p "$WORK"
cd "$WORK"

echo "== compilar (avisos contam como erros) =="
cc -std=gnu99 -Wall -Wextra -Werror -O1 -I"$SRC" -o inflate_test \
    "$ROOT/_tools/tests/girotron_inflate_host_test.c" \
    "$SRC/girotron_inflate.c"

: > vazio.bin
printf 'Ola GiroTron\n' > pequeno.bin
python3 - <<'PY'
import random

with open('repetido.bin', 'wb') as file:
    file.write(b'linha de texto do GiroTron 0123456789\n' * 4000)
random.seed(7)
with open('grande.bin', 'wb') as file:
    file.write(bytes(random.getrandbits(8) for _ in range(300000)))
PY

failures=0
for base in vazio pequeno repetido grande; do
    for level in 1 6 9; do
        gzip -"$level" -c "$base.bin" > "$base-$level.gz"
        ./inflate_test "$base-$level.gz" "$base.bin" || failures=$((failures + 1))
    done
done

echo
if [ "$failures" -eq 0 ]; then
    echo "INFLATE_TESTES_OK"
else
    echo "INFLATE_TESTES_FALHARAM=$failures"
    exit 1
fi