#!/bin/sh
# Corre a suite completa e resume OK/falhas (2026-12-21).
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix || exit 1
python3 -m unittest discover -s _tools/tests > /tmp/suite.log 2>&1
echo "codigo: $?"
grep -a -E '^Ran |^OK|^FAILED' /tmp/suite.log | tail -n 3
grep -a -E '^(FAIL|ERROR):' /tmp/suite.log | head -n 8