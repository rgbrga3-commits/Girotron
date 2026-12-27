#!/bin/sh
# Auditoria: que usbd vai dentro da imagem? (marcadores vs data de build)
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
IMG=${1:-$P/_tools/downloads/girotron-15b-usb-controllers-20261125i.img}
ROOT=/tmp/root-audit.mfs
python3 "$P/_tools/Extract-GiroTron-RamRoot.py" "$IMG" "$ROOT" >/dev/null 2>&1
echo "== RAM-root: $(wc -c < "$ROOT") bytes"
for s in 'USBD: Starting USBD' 'Built: %s %s' 'PCI USB controller(s) visible' \
         'candidate %u is %s' 'xHCI: control submit' 'USBD: active host controller' \
         'using controller %u' 'no xHCI controller reports a device' \
         'xHCI root-port scan active' 'root port(s) report a device'; do
    printf '%-42s %s\n' "$s" "$(grep -c -a "$s" "$ROOT")"
done
echo "== datas (_DATE_) presentes:"
strings -a "$ROOT" | grep -aE '^(Jan|Feb|Mar|Apr|May|Jun|Jul|Aug|Sep|Oct|Nov|Dec) [ 0-9][0-9] 20[0-9][0-9]$' |
    sort | uniq -c
echo "== contexto das marcas 'Built:' (linhas vizinhas):"
strings -a "$ROOT" | grep -a -A2 -B2 -E '^Built: ' | head -40
