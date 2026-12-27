#!/bin/sh
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/tests || exit 1
python3 -m unittest test_girotron_sonda > /tmp/um.log 2>&1
python3 -c "t=open('/tmp/um.log',errors='replace').read();print('\n'.join(l for l in t.splitlines() if l.startswith(('Ran ','OK','FAILED','ERROR:','FAIL:'))))"
