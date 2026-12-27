#!/bin/sh
# Onde e' que o entregavel injeta o driver hdaudio na RAM-root?
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
for f in "$T/tmp-make-deliverable.sh" "$T/Make-Llama2Image.sh"; do
    echo "=== $f ($(wc -l < $f) linhas)"
    grep -n hdaudio "$f"
    grep -n 'service' "$f" | head -20
    grep -n 'destdir' "$f" | head -20
done
