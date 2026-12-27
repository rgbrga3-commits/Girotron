#!/bin/sh
# Corre, por ordem, todas as provas da camada de rede/desempacotamento que
# suporta o pkgin: gzip, tar, HTTP e o gestor de pacotes.
#
# Uso: _tools/Test-Girotron-Internet.sh
set -e

ROOT=$(cd "$(dirname "$0")/.." && pwd)
failures=0

run() {
    nome=$1
    script=$2
    echo
    echo "############################################################"
    echo "# $nome"
    echo "############################################################"
    if sh "$ROOT/_tools/$script"; then
        echo "# $nome: OK"
    else
        echo "# $nome: FALHOU"
        failures=$((failures + 1))
    fi
}

run "gzip (descompressao)" Test-Girotron-Inflate.sh
run "tar (extracao e caminho hostil)" Test-Girotron-Tar.sh
run "HTTP (ficheiro, redirect, chunked, 404, https)" Test-Girotron-Http.sh
run "pkgin (update/list/install/remove)" Test-Girotron-Pkgin.sh

echo
if [ "$failures" -eq 0 ]; then
    echo "INTERNET_TESTES_OK"
else
    echo "INTERNET_TESTES_FALHARAM=$failures"
    exit 1
fi