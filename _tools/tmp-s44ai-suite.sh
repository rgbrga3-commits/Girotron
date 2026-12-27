#!/bin/sh
# S44AI: suite de testes depois da imagem reconstruida (S44AG).
set -eu
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
cd "$T"
sh tmp-suite.sh > "$T/tmp-s44suite.txt" 2>&1 || true
tail -18 "$T/tmp-s44suite.txt"
