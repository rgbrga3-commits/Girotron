"""Procura um padrao (regex) no fonte do desktop e imprime as linhas."""
import re
import sys

PATH = ("/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/"
        "minix/commands/girotron/girotron_desktop.c")

pattern = re.compile(sys.argv[1])
with open(PATH, errors="replace") as handle:
    for number, line in enumerate(handle, 1):
        if pattern.search(line):
            print("%d: %s" % (number, line.rstrip()))