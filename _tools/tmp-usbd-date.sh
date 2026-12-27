#!/bin/sh
# Confirmar que data de build (_DATE_) trazem os usbd das imagens.
# Uso: sh _tools/tmp-usbd-date.sh imagem.img [...]
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
for IMG in "$@"; do
    ROOT=/tmp/root-$(basename "$IMG" .img).mfs
    python3 "$P/_tools/Extract-GiroTron-RamRoot.py" "$IMG" "$ROOT" >/dev/null 2>&1
    echo "== $IMG ($(wc -c < "$ROOT") bytes de RAM-root)"
    strings -a "$ROOT" |
        grep -aE '^(Jan|Feb|Mar|Apr|May|Jun|Jul|Aug|Sep|Oct|Nov|Dec) [ 0-9][0-9] 2026' |
        sort | uniq -c | sed 's/^/   /'
done
