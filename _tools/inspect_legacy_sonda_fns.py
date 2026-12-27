import re
p = r'C:\Users\Windows\Downloads\projetos\girotron-minix\minix\commands\girotron\girotron_desktop.c'
d = open(p, 'r', encoding='utf-8', errors='replace').read()
names = ['sonda_devices', 'sonda_verdict', 'sonda_timeline', 'sonda_errno_meaning',
         'sonda_write_probe', 'sonda_terminal', 'sonda_timeout_residues',
         'sonda_traces', 'sonda_report_header', 'sonda_mount_probe',
         'sonda_nodes_add', 'sonda_write_resample', 'sonda_report',
         'taskbar_clock_tick', 'console_probe']
for name in names:
    defined = len(re.findall(r'\bstatic\s+[^\n;]*\b' + name + r'\s*\([^;]*\)\s*\n?\s*\{', d))
    refs = len(re.findall(r'\b' + name + r'\s*\(', d))
    print('%-24s defs=%d refs=%d' % (name, defined, refs))