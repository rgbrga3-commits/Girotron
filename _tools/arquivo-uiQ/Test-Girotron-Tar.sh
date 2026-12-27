#!/bin/sh
# Prova o extrator tar do GiroTron contra o tar real do sistema.
#
# Casos: arvore com pastas aninhadas, nomes com espacos/acentos, ficheiro
# grande (>32K, forca varios blocos) e symlink. Depois verifica:
#   1. o conteudo extraido e igual a origem (diff -r);
#   2. um arquivo com "../fuga" e RECUSADO (nao escreve fora do destino).
set -e

ROOT=$(cd "$(dirname "$0")/.." && pwd)
SRC="$ROOT/minix/commands/girotron"
WORK="${TMPDIR:-/tmp}/girotron-tar"

rm -rf "$WORK"
mkdir -p "$WORK"
cd "$WORK"

echo "== compilar (avisos contam como erros) =="
cc -std=gnu99 -Wall -Wextra -Werror -O1 -I"$SRC" -o tar_test \
    "$ROOT/_tools/tests/girotron_tar_host_test.c" \
    "$SRC/girotron_tar.c" "$SRC/girotron_inflate.c"

mkdir -p origem/pasta/dentro
printf 'Ola GiroTron\n' > origem/leia-me.txt
printf 'Relatorio final\n' > "origem/pasta/Relatorio Final 2026.txt"
printf 'Acentuacao: copia, cao, relatorio\n' > "origem/pasta/dentro/Cópia Acentuada.txt"
python3 - <<'PY'
with open('origem/pasta/grande.bin', 'wb') as file:
    file.write(bytes((index * 37) & 0xFF for index in range(200000)))
PY
ln -s leia-me.txt origem/atalho.txt

tar czf pacote.tgz -C origem .

failures=0
rm -rf destino
if ./tar_test pacote.tgz destino; then
    echo "ok    extracao do pacote.tgz"
else
    echo "FALHA extracao do pacote.tgz"
    failures=$((failures + 1))
fi
if diff -r origem destino > diff.log 2>&1; then
    echo "ok    arvore extraida igual a origem (diff -r)"
else
    sed -n '1,10p' diff.log
    echo "FALHA arvore extraida difere da origem"
    failures=$((failures + 1))
fi

echo "== caminho hostil (../) tem de ser recusado =="
python3 - <<'PY'
import io, tarfile
buffer = io.BytesIO()
with tarfile.open(fileobj=buffer, mode='w') as tar:
    info = tarfile.TarInfo('../fuga.txt')
    data = b'nao devia sair do destino\n'
    info.size = len(data)
    tar.addfile(info, io.BytesIO(data))
open('hostil.tar', 'wb').write(buffer.getvalue())
PY
gzip -c hostil.tar > hostil.tgz
rm -rf destino-hostil
if ./tar_test hostil.tgz destino-hostil; then
    echo "FALHA o pacote hostil foi aceite"
    failures=$((failures + 1))
else
    echo "ok    pacote hostil recusado"
fi
if [ -e fuga.txt ]; then
    echo "FALHA o ficheiro hostil saiu para fora do destino"
    failures=$((failures + 1))
else
    echo "ok    nada foi escrito fora do destino"
fi

echo
if [ "$failures" -eq 0 ]; then
    echo "TAR_TESTES_OK"
else
    echo "TAR_TESTES_FALHARAM=$failures"
    exit 1
fi