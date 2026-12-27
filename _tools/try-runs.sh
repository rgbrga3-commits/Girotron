#!/bin/sh
# Experiencia: qual codificacao de runlist o ntfs-3g aceita?
# Copia a imagem, aplica uma variante ao registo 17 e tenta o ntfsinfo.
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
orig=${1:-/tmp/girotron-uma/x.img}
registo=${2:-17}

probar()
{
    nome=$1
    bytes=$2

    cp "$orig" /tmp/v.img
    python3 "$P/_tools/tests/patch_runs.py" /tmp/v.img "$registo" "$bytes" \
        > /tmp/v.log 2>&1 || { echo "$nome: patch falhou"; cat /tmp/v.log; return; }
    echo "== $nome: $bytes"
    ntfsinfo -f -i "$registo" /tmp/v.img 2>&1 |
        grep -e "couldn't decompress" -e "Total runs" -e "Highest VCN" |
        sed 's/^/   /'
    echo -n "   ntfscat: "
    ntfscat -f -i "$registo" /tmp/v.img 2>/dev/null | wc -c
}

# Variante actual (offset 1 byte, comprimento 2; depois offset 2, comprimento 1)
probar "V1 actual" "12 2c 01 5b 21 c8 5d 01"
# Variante com os dois campos a 2 bytes (como o ntfscp escreve)
probar "V2 dois bytes" "22 2c 01 5b 00 22 c8 00 5d 01"
# Variante com os nibbles trocados (comprimento no nibble alto)
probar "V3 trocado" "21 2c 01 5b 12 c8 5d 01"
# Variante so com a primeira corrida (para confirmar o comprimento longo)
probar "V4 so primeira" "12 2c 01 5b"