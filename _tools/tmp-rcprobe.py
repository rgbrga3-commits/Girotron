"""Procura no /tmp/rc.local (extraido da imagem) as linhas de montagem/procfs."""
import re

with open("/tmp/rc.local", errors="replace") as handle:
    lines = handle.readlines()

pattern = re.compile(r"procfs|/proc|mount |top -n|ps -", re.I)
for number, line in enumerate(lines, 1):
    if pattern.search(line):
        print("%d: %s" % (number, line.rstrip()))