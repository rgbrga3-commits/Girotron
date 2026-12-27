import re
p = r'C:\Users\Windows\Downloads\projetos\girotron-minix\minix\commands\girotron\girotron_desktop.c'
d = open(p, 'r', encoding='utf-8', errors='replace').read()
lines = d.split('\n')
for k, l in enumerate(lines):
    if re.search(r'KEY_F[0-9]|launch_console|KEY_.*CONSOLE|APP_TERMINAL', l):
        print('%d: %s' % (k + 1, l.strip()[:170]))