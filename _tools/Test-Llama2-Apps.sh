#!/bin/sh
# Testa no HOST os novos comandos do utilitario (gestor de ficheiros + carregar
# modelo do "HD" (FAT) + servidor em segundo plano com endpoint).
set -eu

P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
SRC=$P/minix/commands/girotron_llm
DISK=$P/_tools/downloads/girotron-llm-model-disk.img
PART=/tmp/giro-llm-part.img
BIN=/tmp/girotron_llm_apps

pkill -f girotron_llm_apps 2>/dev/null || true
rm -f /var/run/girotron-llm* 2>/dev/null || true
rm -rf /tmp/girotron-llm
dd if="$DISK" of="$PART" bs=512 skip=2048 count=196608 status=none

gcc -std=gnu99 -O2 -DGIROTRON_LLM_FAT -I"$SRC" -o "$BIN" \
    "$SRC/girotron_llm_main.c" "$SRC/girotron_llm_client.c" \
    "$SRC/girotron_fat.c" -lm

echo "== gestor de ficheiros: ls (FAT) =="
"$BIN" ls "$PART"

echo "== carregar modelo do HD (FAT) para o llama2 =="
"$BIN" load "$PART"
ls -l /tmp/girotron-llm

echo "== servidor em segundo plano (daemon + endpoint) =="
"$BIN" daemon "$PART"

i=0
while [ ! -f /var/run/girotron-llm.endpoint ] && [ "$i" -lt 120 ]; do
    sleep 1
    i=$((i + 1))
done
echo "endpoint pronto apos ${i}s"

echo "== cliente do llama2 (ask-fat) =="
"$BIN" ask-fat 0.5 48 "Once upon a time" "$PART"

pkill -f girotron_llm_apps 2>/dev/null || true
echo "== RESPOSTA.TXT na FAT =="
MTOOLS_SKIP_CHECK=1 mtype -i "$PART" ::RESPOSTA.TXT 2>/dev/null || echo "(sem)"