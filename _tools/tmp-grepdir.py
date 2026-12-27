"""grep recursivo numa pasta (sem quoting do PowerShell).

Uso: python3 tmp-grepdir.py <pasta> <regex> [tamanho_max_bytes]
"""
import os
import re
import sys

if len(sys.argv) < 3:
    sys.exit("uso: tmp-grepdir.py pasta regex [max_bytes]")
root = sys.argv[1]
rx = re.compile(sys.argv[2])
limit = int(sys.argv[3]) if len(sys.argv) > 3 else 400000
skip_dirs = {".git", "obj.i386", "__pycache__", "test-results", "downloads"}
hits = 0
for dirpath, dirnames, filenames in os.walk(root):
    dirnames[:] = [d for d in dirnames if d not in skip_dirs]
    for name in filenames:
        path = os.path.join(dirpath, name)
        try:
            if os.path.getsize(path) > limit:
                continue
            with open(path, "r", encoding="utf-8", errors="ignore") as handle:
                for number, line in enumerate(handle, 1):
                    if rx.search(line):
                        print("%s:%d: %s" % (path, number, line.rstrip()[:200]))
                        hits += 1
                        if hits > 200:
                            sys.exit(0)
        except OSError:
            continue
