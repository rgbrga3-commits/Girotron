#!/bin/sh
# GT-S59: descarrega referencias do tg3 (iPXE + Linux) para estudo offline
D=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/tmp-s59-ref
mkdir -p "$D/ipxe" "$D/linux"
curl -s https://api.github.com/repos/ipxe/ipxe/contents/src/drivers/net/tg3 > "$D/ipxe-lista.json"
grep -o '"download_url": "[^"]*"' "$D/ipxe-lista.json" | sed 's/.*: "//; s/"$//' | while read -r u; do
  [ -n "$u" ] || continue
  f=${u##*/}
  curl -s -L -o "$D/ipxe/$f" "$u"
done
curl -s -L -o "$D/linux/tg3.c" https://raw.githubusercontent.com/torvalds/linux/v6.6/drivers/net/ethernet/broadcom/tg3.c
curl -s -L -o "$D/linux/tg3.h" https://raw.githubusercontent.com/torvalds/linux/v6.6/drivers/net/ethernet/broadcom/tg3.h
ls -l "$D/ipxe" "$D/linux"
