#!/bin/sh
set -eu
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
cd "$P"
echo "=== *.md na raiz"
ls -1 *.md 2>/dev/null || echo "(nenhum)"
echo "=== total recursivo (fora test-results)"
find . -name '*.md' -not -path './_tools/test-results/*' 2>/dev/null | wc -l
echo "=== lista recursiva"
find . -name '*.md' -not -path './_tools/test-results/*' 2>/dev/null | head -40
echo "=== correr append"
sh _tools/tmp-append-md.sh 2>&1 | tail -40
echo "=== ficheiros com o marcador"
grep -rl "AVISO CRÍTICO" --include='*.md' . 2>/dev/null | wc -l