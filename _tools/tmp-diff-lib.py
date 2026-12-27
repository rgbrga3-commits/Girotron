#!/usr/bin/env python3
import pathlib, hashlib
def h(p):
    try: return hashlib.sha256(pathlib.Path(p).read_bytes()).hexdigest()[:16]
    except Exception as e: return 'ERR:'+str(e)
cur='/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/lib/libblockdriver/drvlib.c'
pri='/root/minix-pristine/minix/lib/libblockdriver/drvlib.c'
print('drvlib atual ', h(cur))
print('drvlib prist ', h(pri))
for p in (cur, pri):
    txt = pathlib.Path(p).read_text(errors='replace')
    print('---', p)
    for ln in txt.splitlines():
        s=ln.strip()
        if ('CD_SECTOR_SIZE' in s and 'define' in s) or 'PART_TABLE_OFF' in s or 'SECTOR_SIZE' in s and 'define' in s:
            print(s)
print('=== const.h atual')
txt = pathlib.Path('/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/lib/libblockdriver/const.h').read_text(errors='replace')
for ln in txt.splitlines():
    if 'SECTOR' in ln or 'PART' in ln: print(ln.strip())
