#!/bin/sh
# Imagem de TESTE: insere, no rc.local, o teste do LLM a ler a FAT, mesmo antes
# de lancar o desktop (foreground, saida para /dev/tty00 = serial do QEMU).
# Nao substitui o rc.local (os drivers tem de arrancar). NAO e' entregavel.
set -eu

T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
BASE=$T/downloads/girotron-15b-llama2.img
OUT=$T/downloads/girotron-15b-llama2-fat.img
RCLOCAL=$P/minix/releasetools/girotron-15b-rc.local
RC=/tmp/llama2-fat-rc.local
BLOCK=/tmp/llama2-fat-block.txt

sed 's/\r$//' "$RCLOCAL" > /tmp/llama2-rc-src

cat > "$BLOCK" <<'EOF'
            {
              echo "LLMFAT: inicio"
              /bin/ls -l /dev/c0d1p0 /dev/c0d1p1 /dev/c0d1 2>&1
              /usr/bin/girotron_llm serve-fat &
              srv=$!
              n=0
              while [ ! -f /var/run/girotron-llm.endpoint ] && [ "$n" -lt 120 ]; do
                sleep 2
                n=$((n + 1))
              done
              echo "LLMFAT: endpoint n=$n"
              /usr/bin/girotron_llm ask-fat 0.5 32 "Once upon a time"
              echo "LLMFAT: fim"
              kill "$srv" 2>/dev/null || true
            } >/dev/tty00 2>&1
EOF

awk -v block="$BLOCK" '
  /girotron --desktop/ && !done {
    while ((getline line < block) > 0) print line
    close(block)
    done = 1
  }
  { print }
' /tmp/llama2-rc-src > "$RC"

grep -n -e LLMFAT -e girotron_llm "$RC" | head -5

cd "$T"
rm -f "$OUT"
python3 Patch-GiroTron-MemoryModule.py --extract "$BASE" /tmp/fat-root.mfs >/dev/null
python3 Patch-GiroTron-RamRootFile.py --replace /tmp/fat-root.mfs \
    usr/etc/rc.local "$RC" /tmp/fat-root2.mfs
python3 Patch-GiroTron-MemoryModule.py --replace "$BASE" \
    /tmp/fat-root2.mfs "$OUT"
echo "fat image: $OUT"
sha256sum "$OUT"