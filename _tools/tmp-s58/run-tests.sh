#!/bin/sh
# S58: corre a suite de testes do projecto (unittest discover) e mostra o resumo.
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/tests || exit 1
python3 -m unittest discover >/tmp/s58-tests.out 2>/tmp/s58-tests.err
echo "rc=$?"
grep -E '^(Ran|OK|FAILED)' /tmp/s58-tests.err
grep -E '^(FAIL|ERROR):' /tmp/s58-tests.err | head -30
