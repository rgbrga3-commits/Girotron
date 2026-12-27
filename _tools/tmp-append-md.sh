#!/bin/sh
# Anexa o AVISO CRITICO do rc.local a TODOS os ficheiros *.md do projeto
# (sem duplicar: procura o marcador).
set -eu
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
BLOCK=${1:-$P/_tools/tmp-aviso-rc.md}
MARKTXT=${2:-AVISO CRÍTICO}
[ -f "$BLOCK" ] || { echo "falta $BLOCK" >&2; exit 1; }
count=0
skip=0
find "$P" -type f -name '*.md' 2>/dev/null | while IFS= read -r f; do
    case "$f" in
        */test-results/*|*/tmp-aviso-rc.md) continue ;;
    esac
    if grep -qF "$MARKTXT" "$f" 2>/dev/null; then
        echo "ja tem : ${f#$P/}"
        continue
    fi
    cat "$BLOCK" >> "$f"
    echo "anexado: ${f#$P/}"
done