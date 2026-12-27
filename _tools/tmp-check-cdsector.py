#!/usr/bin/env python3
import pathlib
for label, p in [
 ('build drvlib', '/root/minix-src/minix/lib/libblockdriver/drvlib.c'),
 ('pristine drvlib', '/root/minix-pristine/minix/lib/libblockdriver/drvlib.c'),
]:
    lines = pathlib.Path(p).read_text(errors='replace').splitlines()
    print('===', label)
    for i, ln in enumerate(lines, 1):
        if 'get_part_table' in ln or 'CD_SECTOR_SIZE' in ln or 'tmp_buf[510]' in ln or 'iov_size' in ln:
            print('%d: %s' % (i, ln))
    print('--- bloco get_part_table')
    st = next(i for i,l in enumerate(lines) if 'static int get_part_table' in l)
    for i in range(st, min(st+35, len(lines))):
        print('%d: %s' % (i+1, lines[i]))
print('=== blockdriver.h (build)')
lines = pathlib.Path('/root/minix-src/minix/include/minix/blockdriver.h').read_text(errors='replace').splitlines()
for i, ln in enumerate(lines, 1):
    if 'CD_SECTOR_SIZE' in ln or 'SECTOR_SIZE' in ln and 'define' in ln:
        print('%d: %s' % (i, ln))
