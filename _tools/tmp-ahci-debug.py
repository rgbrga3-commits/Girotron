#!/usr/bin/env python3
"""Depuracao: mostra porque o regex das marcas do ahci nao casa."""

import re

PATH = ("/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/drivers/"
    "storage/ahci/ahci.c")
CALL = re.compile(r'printf\(\s*"ahci: ([^"]*)"[^;]*?\);', re.S)

with open(PATH, "r", encoding="latin-1") as handle:
    text = handle.read()

print("ocorrencias de 'printf(\"ahci': %d" % text.count('printf("ahci'))
print("ocorrencias de 'ahci: '     : %d" % text.count('ahci: '))
found = CALL.findall(text)
print("regex: %d" % len(found))
for item in found[:5]:
    print("  %r" % item)
example = text.find('printf("ahci')
print("exemplo: %r" % text[example:example + 60])