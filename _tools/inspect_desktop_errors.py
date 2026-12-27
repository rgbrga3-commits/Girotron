p = r'C:\Users\Windows\Downloads\projetos\girotron-minix\minix\commands\girotron\girotron_desktop.c'
lines = open(p, 'r', encoding='utf-8', errors='replace').read().split('\n')
for k, l in enumerate(lines):
    if 'console_probe' in l or 'sonda_child_poll' in l:
        print('%d: %s' % (k + 1, l[:200]))
print('=' * 40)
def show(lo, hi):
    print('\n'.join('%d: %s' % (i + 1, lines[i]) for i in range(lo - 1, hi)))
    print('-' * 40)
show(10070, 10100)
show(10245, 10270)
show(16215, 16235)