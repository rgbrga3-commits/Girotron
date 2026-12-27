#!/bin/sh
# A imagem traz a ordem de tracos do usbd.c novo ou do antigo?
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
ROOT=/tmp/root-audit.mfs
[ -f "$ROOT" ] || python3 "$P/_tools/Extract-GiroTron-RamRoot.py" \
    "${1:-$P/_tools/downloads/girotron-15b-usb-controllers-20261125i.img}" "$ROOT" >/dev/null 2>&1
echo "== tracos presentes no RAM-root da imagem:"
for s in 'USBD: Initializing' 'after ddekit_init' 'after usbd_init' \
         'before HCD initialization' 'after HCD initialization' \
         'before devman initialization' 'before USB server loop' \
         'USBD_ACTIVE: HCD, devman' 'after ddekit_pci_init' \
         'xHCI event worker started' 'xHCI: command event seen' \
         'xHCI: control transfer submitted' 'xHCI: control transfer event completed' \
         'xHCI: device addressed and slot enabled' 'xHCI: no completion'; do
    printf '%-46s %s\n' "$s" "$(grep -c -a "$s" "$ROOT")"
done
echo "== sequencia a volta de 'Built:' (30 linhas):"
strings -a "$ROOT" | grep -a -A30 -B3 -E '^Built: ' | head -40
