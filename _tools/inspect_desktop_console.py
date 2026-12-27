import re
p = r'C:\Users\Windows\Downloads\projetos\girotron-minix\minix\commands\girotron\girotron_desktop.c'
d = open(p, 'r', encoding='utf-8', errors='replace').read()
lines = d.split('\n')
for name in ('console_output_paths', 'waitpid', 'sonda_report_length', 'sonda_report', 'status_log_write', 'STATUS_LOG_PATH'):
    print('=' * 25, name)
    for k, l in enumerate(lines):
        if name in l:
            print('%d: %s' % (k + 1, l[:180]))
