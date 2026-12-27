#!/usr/bin/env python3
import pathlib
def show(p, a, b, label):
    ls = pathlib.Path(p).read_text(errors='replace').splitlines()
    print('===', label, p)
    for i in range(a-1, min(b, len(ls))):
        print('%d: %s' % (i+1, ls[i]))
show('/root/minix-src/minix/include/minix/type.h', 50, 85, 'type.h iovec')
# bloco get_part_table completo no build
ls = pathlib.Path('/root/minix-src/minix/lib/libblockdriver/drvlib.c').read_text(errors='replace').splitlines()
st = next(i for i,l in enumerate(ls) if 'static int get_part_table' in l and i > 100)
print('=== get_part_table (build) desde', st+1)
for i in range(st, min(st+40, len(ls))):
    print('%d: %s' % (i+1, ls[i]))
# MAX_TRANSFER no ahci.c atual
A = pathlib.Path('/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/drivers/storage/ahci/ahci.c').read_text(errors='replace').splitlines()
for i, ln in enumerate(A, 1):
    if 'MAX_TRANSFER' in ln and ('define' in ln or '=' in ln):
        print('AHCI_MAX', i, ln.strip())
for i, ln in enumerate(A, 1):
    if '#define' in ln and ('SECTOR' in ln or 'MAX_TRANSFER' in ln or 'NR_PRDS' in ln or 'NR_IOREQS' in ln):
        print('AHCI_DEF', i, ln.strip())
