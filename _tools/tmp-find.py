"""Procura ficheiros/pastas por substring no nome (sem quoting do PowerShell).

Uso: python3 tmp-find.py <pasta> <substring> [profundidade]
"""
import os
import sys

if len(sys.argv) < 3:
    sys.exit("uso: tmp-find.py pasta substring [profundidade]")
root = sys.argv[1]
needle = sys.argv[2].lower()
depth = int(sys.argv[3]) if len(sys.argv) > 3 else 6
base = root.rstrip("/\\").count(os.sep)
for dirpath, dirnames, filenames in os.walk(root):
    if dirpath.count(os.sep) - base >= depth:
        dirnames[:] = []
        continue
    for name in dirnames + filenames:
        if needle in name.lower():
            print(os.path.join(dirpath, name))
