#!/bin/sh
# O rc.local da imagem tem a funcao de arranque do HDAudio?
F=/tmp/img-rc.local
echo "tamanho: $(wc -c < $F)"
echo "=== linhas com hdaudio/HDAudio:"
grep -n -e hdaudio -e HDAudio "$F" | head -30
echo "=== linhas com service up:"
grep -n 'service up' "$F" | head -20
echo "=== funcoes definidas:"
grep -n -e '^[a-z_]*()' "$F" | head -60
