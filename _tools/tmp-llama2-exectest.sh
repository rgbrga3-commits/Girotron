#!/bin/sh
# Imagem de TESTE de execucao: substitui /usr/etc/rc.local por um script minimo
# que corre o utilitario girotron_llm e escreve o resultado no /dev/tty00
# (o serial do QEMU). No fim lanca o Eolita, para a interface continuar a
# aparecer. NAO e' a imagem entregavel.
set -eu

T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
BASE=$T/downloads/girotron-15b-llama2.img
OUT=$T/downloads/girotron-15b-llama2-exectest.img
RC=/tmp/llama2-exec-rc.sh

cat > "$RC" <<'EOF'
#!/bin/sh
# EXECTEST: prova de execucao do utilitario do llama2 no MINIX.
exec >/dev/tty00 2>&1
echo "EXECTEST: inicio"
/bin/ls -l /usr/bin/girotron_llm
/usr/bin/girotron_llm status
echo "EXECTEST: rc=$?"
echo "EXECTEST: fim"
exec /usr/bin/girotron
EOF

cd "$T"
rm -f "$OUT"
python3 Patch-GiroTron-MemoryModule.py --extract "$BASE" \
    /tmp/exec-root.mfs >/dev/null
python3 Patch-GiroTron-RamRootFile.py --replace /tmp/exec-root.mfs \
    usr/etc/rc.local "$RC" /tmp/exec-root2.mfs
python3 Patch-GiroTron-MemoryModule.py --replace "$BASE" \
    /tmp/exec-root2.mfs "$OUT"
echo "exectest: $OUT"
sha256sum "$OUT"