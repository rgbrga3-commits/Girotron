#!/bin/sh
# Le a resposta gravada pelo guest no disco FAT de trabalho (RESPOSTA.TXT) e
# mostra o estado da FAT e o fim do serial.
set -eu
export MTOOLS_SKIP_CHECK=1
DATA=/tmp/giro-llm-work.img
PART=/tmp/giro-llm-part.img
dd if="$DATA" of="$PART" bs=512 skip=2048 count=196608 status=none
echo "== ficheiros na FAT =="
mdir -i "$PART" :: 2>/dev/null || true
echo "== RESPOSTA.TXT =="
if mtype -i "$PART" ::RESPOSTA.TXT 2>/dev/null; then echo; else echo "(sem RESPOSTA.TXT)"; fi
echo "== serial (tail) =="
tail -n 25 /tmp/llama2-fat-serial.log 2>/dev/null || true