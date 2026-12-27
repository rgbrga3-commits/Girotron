import os

# Combine tmp-sonda-p1..p5 and add main()
parts = []
for i in range(1, 6):
    p = f'C:/Users/Windows/Downloads/projetos/girotron-minix/_tools/tmp-sonda-p{i}.txt'
    with open(p, 'r') as f:
        parts.append(f.read())

combined = ''.join(parts)

# The combined content is the embedded version. We need to make it standalone.
# 1. Add constants at the top (after includes)
# 2. Fix sonda_emit to not use sonda_report
# 3. Fix sonda_stamp to use SONDA_CLOCK_FORMAT
# 4. Add main() at the end
# 5. Fix sonda_publish to print to stdout

# For now, just write the combined version - we'll fix it in next step
path = 'C:/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron_sonda/sonda.c'
with open(path, 'w') as f:
    f.write(combined)
print('Combined written')
