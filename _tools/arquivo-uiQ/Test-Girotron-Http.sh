#!/bin/sh
# Prova o cliente HTTP do GiroTron contra um servidor local (sem internet):
# ficheiro normal, redireccionamento, chunked, 404 e https recusado.
set -e

ROOT=$(cd "$(dirname "$0")/.." && pwd)
SRC="$ROOT/minix/commands/girotron"
WORK="${TMPDIR:-/tmp}/girotron-http"

rm -rf "$WORK"
mkdir -p "$WORK/servidor"
cd "$WORK"

echo "== compilar (avisos contam como erros) =="
cc -std=gnu99 -Wall -Wextra -Werror -O1 -I"$SRC" -o http_test \
    "$ROOT/_tools/tests/girotron_http_host_test.c" "$SRC/girotron_http.c"

python3 - <<'PY'
import random

random.seed(11)
with open('servidor/pacote.tgz', 'wb') as file:
    file.write(bytes(random.getrandbits(8) for _ in range(40000)))
PY

python3 "$ROOT/_tools/tests/serve_http_test.py" servidor porta.txt &
server_pid=$!
trap 'kill $server_pid 2>/dev/null || true' EXIT INT TERM

for _ in 1 2 3 4 5 6 7 8 9 10; do
    [ -s porta.txt ] && break
    sleep 0.3
done
if [ ! -s porta.txt ]; then
    echo "FALHA o servidor de teste nao arrancou"
    exit 1
fi
port=$(cat porta.txt)
echo "== servidor local na porta $port =="

status=0
./http_test "http://127.0.0.1:$port" servidor/pacote.tgz || status=1

echo
if [ "$status" -eq 0 ]; then
    echo "HTTP_TESTES_OK"
else
    echo "HTTP_TESTES_FALHARAM=1"
    exit 1
fi