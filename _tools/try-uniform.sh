#!/bin/sh
# Hipotese: o ntfs-3g exige o mesmo tamanho de campo em TODAS as corridas.
# Testa no registo 17 da imagem c2048 (que falha) varias codificacoes.
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
orig=${1:-/tmp/girotron-uma/x.img}

probar()
{
    nome=$1
    bytes=$2

    cp "$orig" /tmp/w.img
    python3 "$P/_tools/tests/patch_runs.py" /tmp/w.img 17 "$bytes" \
        > /tmp/w.log 2>&1
    printf '%-28s %-32s -> ' "$nome" "$bytes"
    ntfscat -f -i 17 /tmp/w.img 2>/dev/null | wc -c
    ntfsinfo -f -i 17 /tmp/w.img 2>&1 |
        grep -e "couldn't decompress" | sed 's/^/   /'
}

# Como ficou (1 byte na primeira corrida, 2 na segunda)
probar "actual (1 depois 2)" "11 96 2e 22 64 00 ca 00"
# Tudo a 2 bytes
probar "tudo 2 bytes" "22 96 00 2e 00 22 64 00 ca 00"
# Tudo a 3 bytes
probar "tudo 3 bytes" "33 96 00 00 2e 00 00 33 64 00 00 ca 00 00"
# Tudo a 1 byte nao cabe (150 clusters cabe, mas 248 de LCN nao)
probar "tudo 1 byte (invalido)" "11 96 2e 11 64 f8"