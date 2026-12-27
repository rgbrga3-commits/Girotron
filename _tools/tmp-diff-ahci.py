#!/usr/bin/env python3
import pathlib, difflib
cur = pathlib.Path('/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/drivers/storage/ahci/ahci.c').read_text(errors='replace').splitlines()
pri = pathlib.Path('/root/minix-pristine/minix/drivers/storage/ahci/ahci.c').read_text(errors='replace').splitlines()
def extract(lines, startpat, maxlines=140):
    for i,l in enumerate(lines):
        if startpat in l:
            return lines[i:i+maxlines]
    return []
for name in ('ahci_transfer(devminor_t', 'port_transfer(struct port_state', 'ata_transfer(struct port_state', 'setup_prdt'):
    a = extract(pri, name); b = extract(cur, name)
    print('===', name, 'pristine', len(a), 'atual', len(b))
    d = list(difflib.unified_diff(a,b,lineterm='',n=3))
    print('\n'.join(d[:120]) if d else '(sem diff no bloco)')
print('=== ahci_map assignments (atual)')
for i,l in enumerate(cur,1):
    if 'ahci_map' in l or 'ps->device' in l and ('=' in l):
        print(i,l.rstrip())
