p = r'C:\Users\Windows\Downloads\projetos\girotron-minix\minix\commands\girotron\girotron_desktop.c'
lines = open(p, 'r', encoding='utf-8', errors='replace').read().split('\n')
for k, l in enumerate(lines):
    if 'binario /usr/bin/sonda' in l or 'strcmp(command, "sonda")' in l:
        lo = max(0, k - 14)
        hi = min(len(lines), k + 40)
        print('\n'.join('%d: %s' % (i + 1, lines[i]) for i in range(lo, hi)))
        print('=' * 40)
