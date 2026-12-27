#!/bin/sh
F=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c
echo "draw_taskbar_def=$(grep -c 'static void draw_taskbar(void)' $F)"
echo "draw_taskbar_calls=$(grep -c 'draw_taskbar();' $F)"
echo "ffr_def=$(grep -c 'static int flush_framebuffer_region' $F)"
echo "ffr_calls=$(grep -c 'flush_framebuffer_region(' $F)"
echo "partial_window=$(grep -c 'partial_window' $F)"
echo "partial_taskbar=$(grep -c 'partial_taskbar' $F)"
echo "clock_partial=$(grep -c 'partial_taskbar = 1;' $F)"
echo "util_partial=$(grep -c 'partial_window = i;' $F)"
echo "=== contexto draw_taskbar (chamada em draw_desktop) ==="
grep -n 'draw_taskbar();' $F
echo "=== contexto else-if parcial ==="
grep -n 'else if (!dirty && (partial_taskbar' $F
