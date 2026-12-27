#!/bin/sh
# tmp-check-avx.sh -- prova que a instancia AVX tem ymm/FMA e a escalar nao.
set -eu
O=${1:-/root/obj.i386/minix/usr.bin/minixai}
OBJ=/root/obj.i386/tooldir.$(uname -s)-$(uname -r)-$(uname -m)/bin/i586-elf32-minix-objdump

echo "objs: $O"
for f in kernels_avx.o kernels_scalar.o; do
	n=$("$OBJ" -d "$O/$f" | grep -cE 'ymm|vfmadd' || true)
	echo "  $f: instrucoes ymm/FMA = $n"
done
echo "--- exemplo (kernels_avx.o) ---"
"$OBJ" -d "$O/kernels_avx.o" | grep -E 'vfmadd|ymm' | head -n 8 || true