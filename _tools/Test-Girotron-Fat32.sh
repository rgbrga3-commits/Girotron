#!/bin/sh
# Valida a biblioteca FAT do GiroTron no host (Linux/WSL) contra imagens reais.
#
# Cria imagens FAT12, FAT16 e FAT32 com ficheiros de nome longo (mkfs.vfat +
# mcopy + mmd), compila o teste host com -Wall -Wextra -Werror, exercita
# montagem/listagem/leitura e todo o caminho de escrita e, no fim, confirma a
# consistencia com fsck.vfat e com mdir (mtools).
#
# Nao substitui o teste em hardware: garante apenas que o formato em disco
# fica correto e que o codigo compila sem avisos antes de entrar na imagem.

set -e

ROOT=$(cd "$(dirname "$0")/.." && pwd)
SRC="$ROOT/minix/commands/girotron"
WORK="${TMPDIR:-/tmp}/girotron-fat-tests"

rm -rf "$WORK"
mkdir -p "$WORK"
cd "$WORK"

echo "== compilar o teste host (avisos contam como erros) =="
cc -std=gnu99 -Wall -Wextra -Werror -O1 -I"$SRC" \
    -o fat_test "$ROOT/_tools/tests/girotron_fat_host_test.c" \
    "$SRC/girotron_fat.c"

printf 'Ola GiroTron\n' > leia-me.txt
printf 'Relatorio longo\n' > relatorio.txt

prepare() {
    image=$1
    size_mb=$2
    fat=$3

    rm -f "$image"
    dd if=/dev/zero of="$image" bs=1048576 count="$size_mb" status=none
    mkfs.vfat -F "$fat" -n GIROTRON "$image" >/dev/null
    mcopy -i "$image" leia-me.txt "::/LEIAME.TXT"
    mcopy -i "$image" relatorio.txt "::/Relatorio Final 2026.txt"
    mmd -i "$image" ::/pasta
    mcopy -i "$image" leia-me.txt "::/pasta/Dentro da pasta.txt"
}

run_one() {
    image=$1
    status=0

    echo
    echo "===== $image ====="
    ./fat_test "$image" || status=1
    echo "-- fsck.vfat --"
    fsck.vfat -n "$image" || status=1
    echo "-- mdir (raiz) --"
    mdir -i "$image" ::/ | sed -n '1,16p'
    echo "-- espelho da FAT (FAT#1 == FAT#0) --"
    python3 "$ROOT/_tools/fat_mirror_check.py" "$image" || status=1
    echo "-- fsck.vfat do volume formatado pelo GiroTron --"
    for formatado in formatado-fat32.img formatado-auto16.img \
            formatado-auto12.img; do
        if [ -f "$formatado" ]; then
            fsck.vfat -n "$formatado" || status=1
        fi
    done
    echo "-- sonda.txt lido pelo mtools (o que o Windows ve) --"
    if [ -f "$image.esperado" ]; then
        if mtype -i "$image" ::/sonda.txt > "$image.sonda" &&
                cmp -s "$image.sonda" "$image.esperado"; then
            echo "ok    sonda.txt identico ao gravado"
        else
            echo "FALHA sonda.txt difere do gravado"
            status=1
        fi
        if mtype -i "$image" ::/sonda-unico.txt > "$image.unico" &&
                head -c 20000 "$image.esperado" > "$image.unico-esperado" &&
                cmp -s "$image.unico" "$image.unico-esperado"; then
            echo "ok    sonda-unico.txt identico (primeiros 20000 bytes)"
        else
            echo "FALHA sonda-unico.txt difere do gravado"
            status=1
        fi
    fi
    return $status
}

failures=0
for spec in "fat32.img 64 32" "fat16.img 32 16" "fat12.img 2 12"; do
    set -- $spec
    prepare "$1" "$2" "$3"
    run_one "$1" || failures=$((failures + 1))
done

echo
if [ "$failures" -eq 0 ]; then
    echo "FAT32_TESTES_OK"
else
    echo "FAT32_TESTES_FALHARAM=$failures"
    exit 1
fi
