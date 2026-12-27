#!/bin/sh
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/tests || exit 1
python3 -m unittest discover -s . -p "test_*.py" > /tmp/testes.log 2>&1
tail -n 30 /tmp/testes.log
