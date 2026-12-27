#!/usr/bin/env python3
import pathlib, re
def scan(p):
    try: ls = pathlib.Path(p).read_text(errors='replace').splitlines()
    except Exception as e: print('ERRO', p, e); return
    for i, ln in enumerate(ls, 1):
        if re.search(r'(typedef struct|struct prd|prd_t|vumap_phys|phys_bytes|NR_PRDS|MAPVEC_NR)\b', ln):
            print('%s:%d: %s' % (p.split('/')[-1], i, ln.strip()))
        if 'vp_addr' in ln or 'vp_size' in ln:
            print('  %s:%d: %s' % (p.split('/')[-1], i, ln.strip()))
A='/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/drivers/storage/ahci/ahci.c'
scan(A)
for p in ['/root/minix-src/minix/include/minix/type.h',
          '/root/minix-src/minix/include/minix/syslib.h',
          '/root/minix-src/minix/lib/libsys/syslib.h']:
    scan(p)
# blocos completos
for p, key in [(A,'prd_t'), ('/root/minix-src/minix/include/minix/type.h','vumap_phys')]:
    ls = pathlib.Path(p).read_text(errors='replace').splitlines()
    for i,l in enumerate(ls):
        if key in l and ('struct' in l or 'typedef' in l):
            print('=== bloco', key, 'em', p, 'linha', i+1)
            for j in range(i, min(i+10, len(ls))): print('%d: %s'%(j+1,ls[j]))
            break
