#!/bin/sh
# Diagnostico RS 215 (somente leitura): corre dentro do WSL sobre /tmp/final-root.mfs
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
ROOT=$1
[ -n "$ROOT" ] && [ -f "$ROOT" ] || ROOT=/tmp/final-root.mfs
cd "$T" || exit 1

echo "=== LISTA: servicos candidatos ==="
python3 List-GiroTron-RamRoot.py "$ROOT" /service/procfs /service/pci /service/devman /service/hdaudio /service/rtl8169 /service/es1370 /service/e1000 2>&1
echo "=== LISTA: /proc e /sys (montagem) ==="
python3 List-GiroTron-RamRoot.py "$ROOT" proc sys 2>&1 | head -40

dump() {
  # $1 = caminho no MFS, $2 = saida local
  python3 tmp-dumpfile.py "$ROOT" "$1" "$2" 2>&1
}
for p in etc/system.conf etc/fstab etc/rc; do
  echo "=== $p ==="
  out=/tmp/rs-$(echo "$p" | tr / _)
  dump "$p" "$out" || continue
  echo "--- primeiras 200 linhas / greps uteis ---"
  grep -n -e procfs -e devman -e '^[^#]*pci' -e hdaudio -e rtl8169 -e e1000 -e es1370 -e es1371 -e '^[^#]*label' -e '^\[' -e 'type=' "$out" 2>/dev/null | head -120
done

echo "=== system.conf.d (lista + greps) ==="
python3 List-GiroTron-RamRoot.py "$ROOT" system.conf.d 2>&1
for p in etc/system.conf.d/procfs etc/system.conf.d/pci etc/system.conf.d/devman etc/system.conf.d/hdaudio etc/system.conf.d/rtl8169 etc/system.conf.d/es1370; do
  out=/tmp/rs-$(echo "$p" | tr / _)
  if dump "$p" "$out" >/dev/null 2>&1; then
    echo "--- $p ---"
    cat "$out"
  else
    echo "--- $p: AUSENTE ---"
  fi
done
echo "=== FIM PROBE ==="
