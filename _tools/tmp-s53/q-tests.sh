#!/bin/bash
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix || exit 1
python3 -m pytest _tools/tests -q 2>&1 | tail -6