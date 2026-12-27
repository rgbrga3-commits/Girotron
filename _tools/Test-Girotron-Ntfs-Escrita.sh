#!/bin/sh
# Ronda de escrita da fase 6 sobre todas as imagens do banco NTFS: cria, cresce,
# substitui e apaga ficheiros com a biblioteca do GiroTron e confirma tudo com o
# ntfs-3g (ntfsls/ntfscat/ntfsfix) e com o ntfscmp (o que mudou na imagem).
#
# Este e o comando a usar antes e depois de mexer na escrita:
#   sh _tools/Test-Girotron-Ntfs-Escrita.sh            # so o banco normal
#   sh _tools/Test-Girotron-Ntfs-Escrita.sh --keep     # guarda as imagens usadas
#
# As imagens de trabalho vao para /tmp (nunca se escreve nas do banco).

P=$(cd "$(dirname "$0")/.." && pwd)
BANK=$P/_tools/test-results/ntfs-bank
WORK="${TMPDIR:-/tmp}/girotron-ntfs-escrita"
CFLAGS="-std=gnu99 -Wall -Wextra -Werror -O1 -I$P/minix/commands/girotron"
KEEP=0

for arg in "$@"; do
    [ "$arg" = "--keep" ] && KEEP=1
done

if [ ! -f "$BANK/manifest.json" ]; then
    echo "sem banco em $BANK: corra _tools/Make-Girotron-Ntfs-Bank.sh" >&2
    exit 2
fi
rm -rf "$WORK"
mkdir -p "$WORK"

echo "== compilar o teste de hospedeiro (avisos contam como erros) =="
cc $CFLAGS -o "$WORK/ntfs_test" \
    "$P/_tools/tests/girotron_ntfs_host_test.c" \
    "$P/minix/commands/girotron/girotron_ntfs.c" || exit 1

# Conteudo esperado do ficheiro grande criado pela ronda de escrita: a versao
# completa (com o segundo pedaco) e a versao curta, quando o crescimento e
# recusado por a alocacao deixar de ser uma corrida unica.
python3 - "$WORK" <<'PY'
import pathlib
import sys

work = pathlib.Path(sys.argv[1])
big = bytes(((i * 7 + 1) & 0xff) for i in range(300 * 1024))
(work / "esperado-grande.bin").write_bytes(big + bytes([0x5A]) * (200 * 1024))
(work / "esperado-grande-curto.bin").write_bytes(big)
(work / "esperado-substituido.txt").write_bytes(
    "segunda versao, um pouco maior\n".encode())
PY

failures=0
checked=0
for image in "$BANK"/*.img; do
    case "$image" in
        *.work.img) continue ;;
    esac
    name=$(basename "$image")
    cp "$image" "$WORK/$name"
    work_image="$WORK/$name"

    echo
    echo "===== $name ====="
    printf 'antes:  '
    ntfsfix -n "$work_image" 2>&1 | tail -1

    if "$WORK/ntfs_test" "$work_image" "$WORK" 0 write > "$WORK/$name.log" \
            2>&1; then
        printf 'teste:  ok (%s)\n' "$(grep -c '^ok' "$WORK/$name.log")"
    else
        printf 'teste:  FALHOU\n'
        grep '^FALHA' "$WORK/$name.log"
        failures=$((failures + 1))
    fi

    echo "depois: $(ntfsfix -n "$work_image" 2>&1 | tail -1)"
    printf 'ntfscat do ficheiro grande: '
    if ntfscat -f "$work_image" "/grande da biblioteca.bin" 2>/dev/null > \
            "$WORK/obtido.bin"; then
        if cmp -s "$WORK/obtido.bin" "$WORK/esperado-grande.bin"; then
            echo "igual ao esperado (300+200 kB)"
        elif cmp -s "$WORK/obtido.bin" "$WORK/esperado-grande-curto.bin"; then
            echo "igual ao esperado (300 kB: crescimento recusado)"
        else
            echo "DIFERENTE ($(wc -c < "$WORK/obtido.bin") bytes)"
            failures=$((failures + 1))
        fi
    else
        echo "ILEGIVEL pelo ntfs-3g"
        failures=$((failures + 1))
    fi
    printf 'ntfscat do substituido:     '
    if ntfscat -f "$work_image" "/substituido.txt" 2>/dev/null |
            cmp -s - "$WORK/esperado-substituido.txt"; then
        echo "igual ao esperado"
    else
        echo "DIFERENTE"
        failures=$((failures + 1))
    fi
    printf 'ntfsls depois da escrita:   '
    ntfsls -f -l "$work_image" 2>/dev/null | tr '\n' '|' | cut -c1-160
    echo
    printf 'ntfscmp (o que mudou):      '
    ntfscmp -P -v "$image" "$work_image" 2>&1 | tail -2 | tr '\n' ' '
    echo
    checked=$((checked + 1))
    if [ "$KEEP" -eq 0 ]; then
        rm -f "$work_image"
    fi
done

echo
if [ "$failures" -eq 0 ]; then
    echo "NTFS_ESCRITA_OK ($checked imagens)"
else
    echo "NTFS_ESCRITA_FALHOU=$failures (de $checked imagens)"
    exit 1
fi
