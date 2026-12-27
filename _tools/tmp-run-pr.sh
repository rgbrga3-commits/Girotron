#!/bin/sh
# tmp-run-pr.sh - normaliza CRLF e corre os 3 patches de redesenho parcial
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools || exit 1
for f in tmp-pr-a.py tmp-pr-b.py tmp-pr-c.py; do
  tr -d '\r' < "$f" > "$f.lf" && mv "$f.lf" "$f"
done
echo "===A==="; python3 tmp-pr-a.py || exit 1
echo "===B==="; python3 tmp-pr-b.py || exit 1
echo "===C==="; python3 tmp-pr-c.py || exit 1
echo "===FIM==="
