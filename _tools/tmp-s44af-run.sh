#!/bin/sh
# S44AF: mata QEMU antigos, instrumenta o e1000 (trace 0xE9), monta a imagem
# de ensaio e arranca o QEMU.  O ensaio S44AE (e1000 limpo, libsys corrigido)
# pendurou o sistema no `service up /service/e1000` -- o trace diz onde.
set -eu
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
pkill -f GiroTronHP44 2>/dev/null || true
sleep 2
sh "$T/tmp-s44u-build.sh"
cd "$T"
python3 tmp-make-s44-diagimg.py
sh "$T/tmp-s44-watch.sh" 200
