#!/usr/bin/env python3
import pathlib
A = pathlib.Path('/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/drivers/storage/ahci/ahci.c')
lines = A.read_text(errors='replace').splitlines()
keys = ('bdr_read','bdr_transfer','bdr_part','ahci_read','get_part_table','MINOR_d0p0s0','NR_MINORS','DEV_PER_DRIVE','ahci_transfer','port_transfer')
for i, ln in enumerate(lines, 1):
    if any(k in ln for k in keys):
        print('%d: %s' % (i, ln))
print('=== drvlib get_part_table')
D = pathlib.Path('/root/minix-src/minix/lib/libblockdriver/drvlib.c')
dl = D.read_text(errors='replace').splitlines()
for i in range(135, min(235, len(dl))):
    print('%d: %s' % (i+1, dl[i]))
