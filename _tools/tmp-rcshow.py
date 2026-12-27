"""Imprime um intervalo de linhas do /tmp/rc.local: tmp-rcshow.py a b"""
import sys

first = int(sys.argv[1])
last = int(sys.argv[2])
with open("/tmp/rc.local", errors="replace") as handle:
    lines = handle.readlines()
for number in range(first, last + 1):
    if 1 <= number <= len(lines):
        print("%5d: %s" % (number, lines[number - 1].rstrip()[:170]))