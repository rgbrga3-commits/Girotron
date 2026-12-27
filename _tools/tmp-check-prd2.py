#!/usr/bin/env python3
import pathlib, re, glob
roots = ['/root/minix-src/minix/include', '/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/drivers/storage']
seen = set()
for root in roots:
    for p in glob.glob(root + '/**/*.h', recursive=True):
        try: txt = pathlib.Path(p).read_text(errors='replace')
        except Exception: continue
        for i, ln in enumerate(txt.splitlines(), 1):
            if re.search(r'\b(prd_t|NR_PRDS)\b', ln) and ('typedef' in ln or '#define' in ln or 'struct' in ln):
                key = (p, i)
                if key not in seen:
                    seen.add(key)
                    print('%s:%d: %s' % (p.replace('/root/minix-src/','SRC/').replace('/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/','PROJ/'), i, ln.strip()))
print('--- includes do ahci.c (atuais)')
A = pathlib.Path('/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/drivers/storage/ahci/ahci.c').read_text(errors='replace').splitlines()
for i in range(111, 123):
    print('%d: %s' % (i+1, A[i]))
print('--- setup_prdt: pcount inicial / sys_vumap')
for i, ln in enumerate(A, 1):
    if 'pcount' in ln or 'sys_vumap' in ln:
        print('%d: %s' % (i, ln.strip()))
