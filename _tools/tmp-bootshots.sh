#!/bin/sh
# Captura o menu de arranque em varios instantes (curtos e rapidos).
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
IMG=$P/_tools/downloads/girotron-15b-llama2-menu7.img
R=$P/_tools/test-results
for s in 40 50 60 75 90 110 130 150; do
    sh "$P/_tools/tmp-qemu-run.sh" "$IMG" 1024 "$s" >/dev/null 2>&1
    python3 "$P/_tools/ppm2png.py" /tmp/qshot.ppm "$R/menu7-$s.png" >/dev/null 2>&1
    printf 'shot %s -> ' "$s"
    python3 "$P/_tools/analyze_ppm.py" /tmp/qshot.ppm 2>/dev/null | tail -1
done
