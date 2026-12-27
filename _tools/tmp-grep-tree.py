"""Procura um padrao (regex) em ficheiros .c/.h de uma arvore.

Uso: tmp-grep-tree.py <raiz> <padrao>
"""
import os
import re
import sys

root = sys.argv[1]
pattern = re.compile(sys.argv[2])
for directory, _, names in os.walk(root):
    for name in names:
        if not (name.endswith(".c") or name.endswith(".h")):
            continue
        path = os.path.join(directory, name)
        try:
            with open(path, errors="replace") as handle:
                for number, line in enumerate(handle, 1):
                    if pattern.search(line):
                        print("%s:%d: %s" % (path, number, line.rstrip()[:160]))
        except OSError:
            continue