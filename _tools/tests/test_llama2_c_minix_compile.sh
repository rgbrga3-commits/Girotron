#!/bin/sh
set -eu

if [ "$#" -ne 3 ]; then
	echo "usage: $0 LLAMA2_C_DIR MINIX_CC MINIX_SYSROOT" >&2
	exit 2
fi

source_dir=$1
compiler=$2
sysroot=$3
source_file=$source_dir/run.c

if [ ! -r "$source_file" ]; then
	echo "llama2 compile test: cannot read $source_file" >&2
	exit 2
fi
if [ ! -x "$compiler" ]; then
	echo "llama2 compile test: compiler is not executable: $compiler" >&2
	exit 2
fi

object_file=$(mktemp "${TMPDIR:-/tmp}/llama2-run.XXXXXX")
trap 'rm -f "$object_file"' 0 HUP INT TERM

"$compiler" --sysroot="$sysroot" -std=gnu99 \
	-c "$source_file" -o "$object_file"
echo "LLAMA2_C_MINIX_COMPILE PASS"
