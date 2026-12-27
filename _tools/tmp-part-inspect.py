#!/usr/bin/env python3
import pathlib
P = pathlib.Path('/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/drivers/storage/ahci/ahci.c')
lines = P.read_text(errors='replace').splitlines()
def dump(a, b):
    for i in range(a-1, min(b, len(lines))):
        print('%d: %s' % (i+1, lines[i]))
print('=== ahci_part / part table helpers')
for i, ln in enumerate(lines):
    if 'ahci_part' in ln or 'get_part_table' in ln or 'part_table' in ln.lower():
        print('%d: %s' % (i+1, ln))
print('=== ahci_transfer')
dump(2927, 2957)
print('=== ahci_open (partition fill)')
dump(2831, 2854)
