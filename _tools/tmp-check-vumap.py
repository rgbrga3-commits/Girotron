#!/usr/bin/env python3
import pathlib, re
def lines(p):
    try: return pathlib.Path(p).read_text(errors='replace').splitlines()
    except Exception as e: print('ERRO', p, e); return []
# MAX_TRANSFER / ATA_SECTOR_SIZE no ahci
for p in ['/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/drivers/storage/ahci/ahci.c',
          '/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/drivers/storage/ahci/ahci.h']:
    ls = lines(p)
    for i, ln in enumerate(ls, 1):
        if re.search(r'#define\s+(MAX_TRANSFER|ATA_SECTOR_SIZE|NR_PRDS|NR_IOREQS)\b', ln):
            print('AHCI', p.split('/')[-1], i, ln.strip())
print('=== sys_vumap.c')
for i, ln in enumerate(lines('/root/minix-src/minix/lib/libsys/sys_vumap.c'), 1):
    print('%d: %s' % (i, ln))
print('=== definicoes iovec_t / iovec_s_t')
import glob
for p in glob.glob('/root/minix-src/minix/include/**/*.h', recursive=True) + glob.glob('/root/minix-src/minix/lib/libblockdriver/*.h'):
    ls = lines(p)
    for i, ln in enumerate(ls, 1):
        if 'iovec_s' in ln or re.search(r'typedef struct.*\{?$', ln) and 'iovec' in ln:
            pass
    # bloco simples: procura 'iov_grant' e 'iov_addr'
    for i, ln in enumerate(ls, 1):
        if 'iov_grant' in ln or 'iov_addr' in ln:
            print(p.replace('/root/minix-src/',''), i, ln.strip())
