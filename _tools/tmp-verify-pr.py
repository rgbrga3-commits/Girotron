#!/usr/bin/env python3
import io
P='/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c'
s=io.open(P,encoding='utf-8',errors='surrogateescape').read()
for m in ['static void draw_taskbar(void)','draw_taskbar();',
          'static int flush_framebuffer_region','flush_framebuffer_region(',
          'partial_window','partial_taskbar','partial_taskbar = 1;',
          'partial_window = i;','else if (!dirty && (partial_taskbar']:
    print('%-45s %d' % (m, s.count(m)))
print('--- linhas com draw_taskbar(); ---')
for i,l in enumerate(s.split('\n'),1):
    if 'draw_taskbar();' in l: print(i, l.strip())
