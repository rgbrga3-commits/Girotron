#!/bin/sh
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
cd "$T" || exit 1
echo "=== opcoes dos utilitarios ==="
python3 Patch-GiroTron-RamRootFile.py --help 2>&1 | head -20
python3 Patch-GiroTron-MemoryModule.py --help 2>&1 | head -15
echo "=== extrair ramroot da base ==="
python3 Patch-GiroTron-MemoryModule.py --extract downloads/girotron-15b-eolita-noscan.img /tmp/probe-root.mfs >/dev/null 2>&1 && echo ok
ls -l /tmp/probe-root.mfs
echo "=== system.conf dentro do ramroot: labels ==="
strings -n 3 /tmp/probe-root.mfs 2>/dev/null | grep -n -e '^service ' -e procfs -e devman -e hdaudio | head -40
