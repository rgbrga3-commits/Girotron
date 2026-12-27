#!/bin/sh
# Sonda 2 (so leitura) sobre o RAM-root extraido: system.conf completo + fstab/rc + MAKEDEV
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
cd "$T" || exit 1
ROOT=/tmp/final-root.mfs

get() {
  python3 tmp-dumpfile.py "$ROOT" "$1" "$2" >/dev/null 2>&1 || return 1
}

echo "=== /etc/system.conf (completo, numerado) ==="
get etc/system.conf /tmp/rs-system.conf && nl -ba /tmp/rs-system.conf | head -n 760

echo
echo "=== entradas de servico (nomes de topo) ==="
grep -n "^service " /tmp/rs-system.conf || true

echo
echo "=== /etc/rc (completo, numerado) ==="
get etc/rc /tmp/rs-etc-rc && nl -ba /tmp/rs-etc-rc

echo
echo "=== /etc/fstab ==="
cat /tmp/rs-etc_fstab 2>/dev/null || get etc/fstab /tmp/rs-fstab && cat /tmp/rs-fstab

echo
echo "=== /dev/MAKEDEV (audio/mixer) ==="
get dev/MAKEDEV /tmp/rs-makedev && grep -n -e audio -e mixer -e '^audio' -e '^(audio' /tmp/rs-makedev | head -40

echo
echo "=== /etc/girotron-devmand-run ==="
get etc/girotron-devmand-run /tmp/rs-devmand-run && cat /tmp/rs-devmand-run

echo
echo "=== HEAD: sombra de strings em services (labels pedidos pelo codigo) ==="
for s in procfs pci devman hdaudio rtl8169 es1370 es1371; do
  f=$(python3 tmp-dumpfile.py "$ROOT" "service/$s" "/tmp/rs-svc-$s" 2>/dev/null | awk '{print $2}')
  echo "--- service/$s ($f bytes extraidos) ---"
  strings -n 4 "/tmp/rs-svc-$s" 2>/dev/null | grep -i -e "^service" -e "rslabel" -e "not alive" -e "endpoint" | head -20
done

echo "=== FIM PROBE2 ==="
