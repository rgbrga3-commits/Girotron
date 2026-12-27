#!/bin/sh
D=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/downloads
echo "=== sha da imagem final restaurada ==="
sha256sum "$D/girotron-15b-llama2-final-menu7-model.img" "$D/girotron-15b-llama2-final-menu7-model.QUEBRADA-f7902b30.img"
ls -l "$D/girotron-15b-llama2-final-menu7-model.img" "$D/girotron-15b-llama2-final-menu7-model.QUEBRADA-f7902b30.img"
