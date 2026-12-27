#!/bin/sh
# Extrai do log serie de cada ensaio o que o desktop escreveu no arranque e no
# fecho do scan de fontes do Eolita.
cd "$(dirname "$0")/test-results" || exit 1
for prefix in "$@"; do
    echo "== $prefix =="
    grep -a -n -e 'sonda-eolite' -e 'GiroTron Desktop:' -e 'entrada completa' \
        -e 'entrada ausente' -e 'entrada parcial' -e 'primeiro frame' \
        -e 'scanning USB disks' -e 'block: nos de bloco' \
        "$prefix.serial.log" | tail -12
done
