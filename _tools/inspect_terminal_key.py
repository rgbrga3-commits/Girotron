import re
p = r'C:\Users\Windows\Downloads\projetos\girotron-minix\minix\commands\girotron\girotron_desktop.c'
lines = open(p, 'r', encoding='utf-8', errors='replace').read().split('\n')
start = None
for k, l in enumerate(lines):
    if re.match(r'static void terminal_key\(', l):
        start = k
        break
print('terminal_key at', start + 1)
if start is not None:
    depth = 0
    for k in range(start, min(start + 140, len(lines))):
        print('%d: %s' % (k + 1, lines[k]))
        depth += lines[k].count('{') - lines[k].count('}')
        if k > start and depth == 0:
            break
print('=== dock letters ===')
for k, l in enumerate(lines):
    if re.search(r'dock_letter|dock_open_menu|dock_focus_letter', l):
        print('%d: %s' % (k + 1, l.strip()[:160]))