#!/bin/sh
# Monta uma imagem de AUTO-TESTE (so' para prova) que corre o utilitario
# girotron_llm no arranque e escreve o resultado no serial/tty00.
# NAO e' a imagem entregavel: a entregavel e' girotron-15b-llama2.img.
set -eu

T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
BASE=$T/downloads/girotron-15b-llama2.img
OUT=$T/downloads/girotron-15b-llama2-selftest.img
RCLOCAL=$P/minix/releasetools/girotron-15b-rc.local
RC=/tmp/llama2-rc.local

cp "$RCLOCAL" "$RC.orig"
sed 's/\r$//' "$RC.orig" > /tmp/llama2-rc-src
head -n 1 /tmp/llama2-rc-src > "$RC"
cat >> "$RC" <<'EOF'

# --- GiroTron LLM: auto-teste do porte do llama2 (imagem de TESTE) ---
(
  sleep 30
  {
    echo "GIROTRON_LLM_SELFTEST: inicio"
    /usr/bin/girotron_llm status
    echo "GIROTRON_LLM_SELFTEST: rc=$?"
    echo "GIROTRON_LLM_SELFTEST: fim"
  } > /dev/console 2>&1
) &
EOF
tail -n +2 /tmp/llama2-rc-src >> "$RC"

cd "$T"
rm -f "$OUT"
python3 Patch-GiroTron-MemoryModule.py --extract "$BASE" \
    /tmp/llama-root-selftest.mfs >/dev/null
python3 Patch-GiroTron-RamRootFile.py --replace /tmp/llama-root-selftest.mfs \
    usr/etc/rc.local "$RC" /tmp/llama-root-selftest2.mfs
python3 Patch-GiroTron-MemoryModule.py --replace "$BASE" \
    /tmp/llama-root-selftest2.mfs "$OUT"
echo "selftest: $OUT"
sha256sum "$OUT"
