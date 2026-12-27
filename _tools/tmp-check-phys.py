#!/usr/bin/env python3
import pathlib
for label,p in [('build type.h','/root/minix-src/minix/include/minix/type.h'),
                ('pristine type.h','/root/minix-pristine/minix/include/minix/type.h')]:
    ls = pathlib.Path(p).read_text(errors='replace').splitlines()
    print('===',label)
    for i in range(0,60):
        print('%d: %s'%(i+1,ls[i]))
# quem define vumap_phys no kernel?
import subprocess
print(subprocess.run(['grep','-rn','vumap_phys','/root/minix-src/minix/kernel','/root/minix-src/minix/include'],capture_output=True,text=True).stdout[:3000])
print('--- phys_bytes usos kernel system ---')
print(subprocess.run(['grep','-rn','phys_bytes','/root/minix-src/minix/include/minix/type.h'],capture_output=True,text=True).stdout)
