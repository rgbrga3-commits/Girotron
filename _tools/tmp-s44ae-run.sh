#!/bin/sh
# S44AE: imagem de ensaio com os drivers corrigidos (libsys no destdir) + QEMU.
set -eu
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
cd "$T"
python3 tmp-make-s44-diagimg.py
sh "$T/tmp-s44-watch.sh" 210
