#!/bin/sh
# Prova, com o fsck.vfat como juiz, que uma gravacao interrompida nao deixa o
# volume FAT inconsistente. Era isto que o operador via no Windows: escrever no
# pendrive pelo GiroTron e o "scandisk" a seguir a "reparar" o volume.
#
# O teste tem duas metades:
#   1. gravacao que falha a meio (volume cheio) -> o volume tem de ficar limpo
#      para o fsck, com os ficheiros parciais legiveis;
#   2. controlo negativo: injecta-se um cluster orfao (o defeito antigo) e o
#      fsck TEM de o acusar -- sem isto nao se saberia se o juiz ve o defeito.
#
# Uso: _tools/Test-Girotron-Fat32-Consistencia.sh

set -e

ROOT=$(cd "$(dirname "$0")/.." && pwd)
SRC="$ROOT/minix/commands/girotron"
WORK="${TMPDIR:-/tmp}/girotron-fat-consistencia"

rm -rf "$WORK"
mkdir -p "$WORK"
cd "$WORK"

echo "== compilar o teste host (avisos contam como erros) =="
cc -std=gnu99 -Wall -Wextra -Werror -O1 -I"$SRC" \
    -o fat_consistencia \
    "$ROOT/_tools/tests/girotron_fat_write_consistency.c" \
    "$SRC/girotron_fat.c"

prepare() {
    image=$1
    size_mb=$2
    fat=$3

    rm -f "$image"
    dd if=/dev/zero of="$image" bs=1048576 count="$size_mb" status=none
    mkfs.vfat -F "$fat" -n GIROCONS "$image" >/dev/null
}

julgar() {
    imagem=$1
    esperado=$2
    motivo=$3

    echo "-- fsck.vfat -n $imagem --"
    if fsck.vfat -n "$imagem" > "$imagem.fsck.log" 2>&1; then
        echo "   fsck: sem erros"
        if [ "$esperado" = limpo ]; then
            echo "   ok    volume consistente depois da gravacao interrompida"
            return 0
        fi
        echo "FALHA o fsck devia ter visto $motivo"
        return 1
    fi
    sed -n '1,12p' "$imagem.fsck.log"
    echo "   fsck: ACUSOU erros"
    if [ "$esperado" = defeito ]; then
        echo "   ok    o fsck ve o defeito injectado ($motivo)"
        return 0
    fi
    echo "FALHA o volume ficou inconsistente"
    return 1
}

failures=0
for spec in "fat32.img 64 32" "fat16.img 32 16"; do
    set -- $spec
    image=$1
    prepare "$image" "$2" "$3"
    echo
    echo "===== $image (FAT$3, $2 MB) ====="
    # O controlo negativo sai da imagem vazia: depois do teste o volume pode
    # estar cheio e ja nao haver cluster livre para marcar.
    cp "$image" "$image.orfao"
    ./fat_consistencia "$image" || failures=$((failures + 1))
    julgar "$image" limpo nada || failures=$((failures + 1))

    if python3 "$ROOT/_tools/tests/poke_fat_orphan.py" "$image.orfao" \
            > "$image.cluster"; then
        echo "-- controlo negativo: cluster orfao $(cat "$image.cluster") --"
        julgar "$image.orfao" defeito orfao || failures=$((failures + 1))
    else
        echo "FALHA a injectar o cluster orfao"
        failures=$((failures + 1))
    fi
done

echo
if [ "$failures" -eq 0 ]; then
    echo "FAT32_CONSISTENCIA_OK"
else
    echo "FAT32_CONSISTENCIA_FALHOU=$failures"
    exit 1
fi