#!/bin/sh
# Conteudo do documento de som existente (o nome tem espaco).
D=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
wc -l "$D/som HD.md"
sed -n '1,70p' "$D/som HD.md"