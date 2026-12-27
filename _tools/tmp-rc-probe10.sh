#!/bin/sh
echo "=== TODOS os labels 'service X' dentro do ramroot ==="
strings -n 4 /tmp/probe-root.mfs | grep -n '^service ' | head -60
echo "=== tokens soltos ==="
strings -n 4 /tmp/probe-root.mfs | grep -x -e hdaudio -e procfs -e devman -e pfs -e '[[:space:]]*hdaudio' | head -20
