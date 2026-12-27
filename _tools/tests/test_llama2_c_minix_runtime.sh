#!/bin/sh
set -eu

if [ "$#" -lt 3 ] || [ "$#" -gt 4 ]; then
	echo "usage: $0 LLAMA2_RUN CHECKPOINT TOKENIZER [STEPS]" >&2
	exit 2
fi

runner=$1
checkpoint=$2
tokenizer=$3
steps=${4:-2}

case $steps in
''|*[!0-9]*)
	echo "llama2 runtime test: STEPS must be a positive integer" >&2
	exit 2
	;;
esac
if [ "$steps" -lt 2 ]; then
	echo "llama2 runtime test: STEPS must be at least 2" >&2
	exit 2
fi
if [ ! -x "$runner" ] || [ ! -r "$checkpoint" ] || [ ! -r "$tokenizer" ]; then
	echo "llama2 runtime test: runner, checkpoint or tokenizer unavailable" >&2
	exit 2
fi

stdout_file=$(mktemp "${TMPDIR:-/tmp}/llama2-stdout.XXXXXX")
stderr_file=$(mktemp "${TMPDIR:-/tmp}/llama2-stderr.XXXXXX")
trap 'rm -f "$stdout_file" "$stderr_file"' 0 HUP INT TERM

if "$runner" "$checkpoint" -z "$tokenizer" -n "$steps" \
	-i "MINIX smoke test" -t 0 -p 1 -s 1 \
	>"$stdout_file" 2>"$stderr_file"; then
	echo "LLAMA2_C_MINIX_RUNTIME PASS steps=$steps"
else
	status=$?
	cat "$stdout_file"
	cat "$stderr_file" >&2
	echo "LLAMA2_C_MINIX_RUNTIME FAIL exit=$status" >&2
	exit "$status"
fi
