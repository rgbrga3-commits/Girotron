path = '/root/minix-src/minix/kernel/clock.c'
with open(path, 'r') as f:
    lines = f.readlines()
newlines = []
removed = False
for l in lines:
    if '#include "kernel/smp.h"' in l:
        print('removed:', l.strip())
        removed = True
        continue
    newlines.append(l)
with open(path, 'w') as f:
    f.writelines(newlines)
print('removed=' + str(removed))
