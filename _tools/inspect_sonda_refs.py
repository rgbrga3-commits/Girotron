import re
p = r'C:\Users\Windows\Downloads\projetos\girotron-minix\minix\commands\girotron\girotron_desktop.c'
d = open(p, 'r', encoding='utf-8', errors='replace').read()
for name in ('compact_service_status', 'product_status', 'SONDA_CLIPBOARD_PATH', 'SONDA_CLIPBOARD_TMP', 'SONDA_CLOCK_FORMAT'):
    print('=' * 20, name)
    for m in re.finditer(r'^[^\n]*' + re.escape(name) + r'[^\n]*', d, re.M):
        line = d[:m.start()].count('\n') + 1
        print(f'  L{line}: {m.group(0)[:200]}')
