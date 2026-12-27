#!/bin/sh
# Imagem de TESTE: acrescenta ao rc.local um bloco que corre o utilitario a ler
# o modelo de uma particao FAT e grava a resposta na propria FAT (RESPOSTA.TXT).
# Nao substitui o rc.local (os drivers tem de arrancar). NAO e' entregavel.
set -eu

T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
BASE=$T/downloads/girotron-15b-llama2.img
OUT=$T/downloads/girotron-15b-llama2-fat.img
RCLOCAL=$P/minix/releasetools/girotron-15b-rc.local
RC=/tmp/llama2-fat-rc.local

sed 's/\r$//' "$RCLOCAL" > /tmp/llama2-rc-src
head -n 1 /tmp/llama2-rc-src > "$RC"
cat >> "$RC" <<'EOF'

# --- GiroTron LLM: teste FAT com os ficheiros REAIS (imagem de TESTE) ---
(
  exec >/dev/tty00 2>&1
  sleep 45
  echo "LLMFAT: inicio"
  echo "LLMFAT: nos /dev:"
  /bin/ls -l /dev/c0d0 /dev/c0d1 /dev/c0d2 2>&1
  /bin/ls -l /dev/c0d0p0 /dev/c0d0p1 /dev/c0d1p0 /dev/c0d1p1 /dev/c0d2p0 /dev/c0d2p1 2>&1
  /usr/bin/girotron_llm serve-fat &
  n=0
  while [ ! -f /var/run/girotron-llm.endpoint ] && [ "$n" -lt 200 ]; do
    sleep 2
    n=$((n + 1))
  done
  echo "LLMFAT: endpoint n=$n"
  /usr/bin/girotron_llm ask-fat 0.5 32 "Once upon a time"
  echo "LLMFAT: fim"
) &
EOF
tail -n +2 /tmp/llama2-rc-src >> "$RC"

cd "$T"
rm -f "$OUT"
python3 Patch-GiroTron-MemoryModule.py --extract "$BASE" /tmp/fat-root.mfs >/dev/null
python3 Patch-GiroTron-RamRootFile.py --replace /tmp/fat-root.mfs \
    usr/etc/rc.local "$RC" /tmp/fat-root2.mfs
python3 Patch-GiroTron-MemoryModule.py --replace "$BASE" \
    /tmp/fat-root2.mfs "$OUT"
echo "fat image: $OUT"
sha256sum "$OUT"