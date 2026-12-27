#!/bin/sh
# Verifica o endpoint da IA (llama2/TinyChat15M) no HOST, usando a particao FAT
# do modelo extraida da IMAGEM FINAL (part4, FAT32, LBA 577536) -- prova que o
# utilitario IA responde ("A gerar" resolve) depois das alteracoes ao desktop.
set -u

P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
SRC=$P/minix/commands/girotron_llm
IMG=$P/_tools/downloads/girotron-15b-llama2-final-menu7-model.img
PART=/tmp/giro-llm-part.img
BIN=/tmp/girotron_llm_apps

pkill -f girotron_llm_apps 2>/dev/null || true
rm -f /var/run/girotron-llm* 2>/dev/null || true
rm -rf /tmp/girotron-llm

echo "== extracao da particao do modelo (LBA 577536, 96 MiB) =="
dd if="$IMG" of="$PART" bs=512 skip=577536 count=196608 status=none

echo "== compilacao (harnes do HOST, -DGIROTRON_LLM_FAT) =="
( cd "$SRC" && gcc -std=gnu99 -O2 -DGIROTRON_LLM_FAT -I. -o "$BIN" \
    girotron_llm_main.c girotron_llm_client.c girotron_fat.c -lm ) || exit 1

echo "== modelo na FAT (gestor de ficheiros) =="
"$BIN" ls "$PART"

echo "== load (FAT -> /tmp/girotron-llm) =="
"$BIN" load "$PART"
ls -l /tmp/girotron-llm

echo "== daemon (endpoint /var/run/girotron-llm.endpoint) =="
"$BIN" daemon "$PART"

i=0
while [ ! -f /var/run/girotron-llm.endpoint ] && [ "$i" -lt 180 ]; do
    sleep 1
    i=$((i + 1))
done
echo "endpoint pronto apos ${i}s"
cat /var/run/girotron-llm.endpoint 2>/dev/null || true

echo "== cliente ask-fat (48 tokens) =="
"$BIN" ask-fat 0.5 48 "Once upon a time" "$PART"
RC=$?
echo "ask-fat rc=$RC"

pkill -f girotron_llm_apps 2>/dev/null || true

echo "== RESPOSTA.TXT na FAT =="
MTOOLS_SKIP_CHECK=1 mtype -i "$PART" ::RESPOSTA.TXT 2>/dev/null || echo "(sem RESPOSTA.TXT)"
