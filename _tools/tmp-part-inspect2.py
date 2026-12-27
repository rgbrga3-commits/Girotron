#!/usr/bin/env python3
import pathlib
def dump(path, a, b, label):
    lines = pathlib.Path(path).read_text(errors='replace').splitlines()
    print('===', label)
    for i in range(a-1, min(b, len(lines))):
        print('%d: %s' % (i+1, lines[i]))
dump('/root/minix-src/minix/lib/libblockdriver/drvlib.c', 28, 135, 'drvlib partition()')
dump('/root/minix-src/minix/lib/libblockdriver/drvlib.c', 183, 260, 'drvlib get_part_table')
dump('/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/drivers/storage/ahci/ahci.c', 2764, 2782, 'ahci_part')
