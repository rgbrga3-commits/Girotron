import re
p = r'C:\Users\Windows\Downloads\projetos\girotron-minix\minix\commands\girotron_sonda\sonda.c'
d = open(p, 'r', encoding='utf-8', errors='replace').read()
print('CAPS:', sorted(set(re.findall(r'\b[A-Z][A-Z0-9_]{2,}\b', d))))
print()
print('CALLS:', sorted(set(re.findall(r'\b([a-z_][a-z0-9_]*)\s*\(', d))))
print()
print('product_status lines:')
for k, l in enumerate(d.split('\n')):
    if 'product_status' in l:
        print('%d: %s' % (k + 1, l))