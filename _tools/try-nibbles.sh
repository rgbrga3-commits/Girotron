#!/bin/sh
# Qual e a regra dos nibbles no runlist? Testa variantes num ficheiro de UMA
# corrida (registo 65: 1024 clusters @ LCN 10243) e ve o que o ntfs-3g le.
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
orig=${1:-/tmp/girotron-uma/x.img}
registo=${2:-65}

probar()
{
    nome=$1
    bytes=$2

    cp "$orig" /tmp/v.img
    python3 "$P/_tools/tests/patch_runs.py" /tmp/v.img "$registo" "$bytes" \
        > /tmp/v.log 2>&1
    printf '%-22s %-26s -> ' "$nome" "$bytes"
    ntfscat -f -i "$registo" /tmp/v.img 2>/dev/null | wc -c
}

# Original do ntfscp: 0x22 = comprimento 2 bytes, offset 2 bytes
probar "original 0x22" "22 00 04 03 28"
# Nibble alto a dizer offset=1, baixo a dizer comprimento=2
probar "0x12 (alto=1 baixo=2)" "12 00 04 03 28"
# Nibble alto a dizer offset=2, baixo a dizer comprimento=1
probar "0x21 (alto=2 baixo=1)" "21 00 04 03 28"
# Os dois a 3 bytes
probar "0x33 (tres bytes)" "33 00 04 00 03 28 00"
# Os dois a 2 bytes mas com o comprimento em 1 byte de valor
probar "0x22 comprimento curto" "22 04 00 03 28"