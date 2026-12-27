path = '/root/minix-src/minix/kernel/clock.c'
with open(path, 'r') as f:
    lines = f.readlines()
for i, l in enumerate(lines):
    if '#include "clock.h"' in l:
        lines.insert(i+1, '#include "kernel/smp.h"\n')
        break
else:
    raise SystemExit('clock.h include not found')
with open(path, 'w') as f:
    f.writelines(lines)
print('inserted kernel/smp.h')
