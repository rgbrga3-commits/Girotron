#!/bin/sh
# Prova o gestor de pacotes do GiroTron contra um repositorio local:
# update (indice), list, install (http + gzip + tar) e remove.
#
# Nao toca em /usr/pkg nem em /etc do host: usa um prefixo e uma conf
# temporarios, indicados por variaveis de ambiente.
set -e

ROOT=$(cd "$(dirname "$0")/.." && pwd)
SRC="$ROOT/minix/commands/girotron"
WORK="${TMPDIR:-/tmp}/girotron-pkg"

rm -rf "$WORK"
mkdir -p "$WORK/ola/bin" "$WORK/ola/share/ola" "$WORK/repo" "$WORK/prefixo"
cd "$WORK"

echo "== compilar (avisos contam como erros) =="
cc -std=gnu99 -Wall -Wextra -Werror -O1 -I"$SRC" -o pkg_test \
    "$ROOT/_tools/tests/girotron_pkg_host_test.c" \
    "$SRC/girotron_pkg.c" "$SRC/girotron_http.c" "$SRC/girotron_inflate.c" \
    "$SRC/girotron_tar.c"

echo "== construir o pacote de teste (tar+gzip, como o pkgsrc) =="
printf '#!/bin/sh\necho Ola GiroTron\n' > ola/bin/ola
chmod 0755 ola/bin/ola
printf 'dados do pacote ola\n' > ola/share/ola/dados.txt
tar czf repo/ola-0.1.tgz -C ola .
size=$(wc -c < repo/ola-0.1.tgz | tr -d ' ')
printf '# indice do repositorio de teste\nola 0.1 %s ola-0.1.tgz\n' "$size" \
    > repo/indice.txt

python3 "$ROOT/_tools/tests/serve_http_test.py" repo porta.txt &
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

printf 'repositorio http://127.0.0.1:%s\nprefixo %s/prefixo\n' "$port" "$WORK" \
    > pkgin.conf
echo "== repositorio local na porta $port =="

status=0
./pkg_test "http://127.0.0.1:$port" "$WORK/prefixo" "$WORK/pkgin.conf" || status=1

echo
if [ "$status" -eq 0 ]; then
    echo "PKG_TESTES_OK"
else
    echo "PKG_TESTES_FALHARAM=1"
    exit 1
fi