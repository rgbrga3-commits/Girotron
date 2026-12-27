import re
p = r'C:\Users\Windows\Downloads\projetos\girotron-minix\minix\commands\girotron\girotron_desktop.c'
d = open(p, 'r', encoding='utf-8', errors='replace').read()
lines = d.split('\n')
for k, l in enumerate(lines):
    if re.search(r'sonda_child|sonda_partial|sonda_resample|sonda_last|sonda_started|sonda_second', l):
        print('%d: %s' % (k + 1, l[:200]))
print('--- sonda_report_length/sonda_report ---')
for k, l in enumerate(lines):
    if 'sonda_report' in l:
        print('%d: %s' % (k + 1, l[:200]))