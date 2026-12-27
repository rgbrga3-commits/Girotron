#!/bin/sh
# S44AG: como o S44AF mas SEM a segunda montagem da imagem (o
# tmp-s44u-build.sh ja' monta a imagem com o e1000 instrumentado no passo 2 e
# depois restaura/reconstroi o limpo no passo 3 -- chamar o
# tmp-make-s44-diagimg.py outra vez trocava o instrumentado pelo limpo, e o
# ensaio S44AF ficou sem trace).
set -eu
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
pkill -f GiroTronHP44 2>/dev/null || true
sleep 2
sh "$T/tmp-s44u-build.sh"
sh "$T/tmp-s44-watch.sh" 200
