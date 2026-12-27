#!/bin/sh
# GT-S59: verifica que o netinit nao tem CRLF e que a sintaxe esta' boa
f=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/releasetools/girotron-netinit.sh
echo "CR: $(tr -cd '\r' < "$f" | wc -c)"
sh -n "$f" && echo "SINTAXE-OK"
ls -l "$f"
