#!/bin/bash
set -e
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
cd "$P/_tools"
echo "=== hash fonte rc.local / block (LF?)"
file minix 2>/dev/null || true
python3 - <<'PY'
import pathlib
for f in ['minix/releasetools/girotron-15b-rc.local','minix/releasetools/girotron-devmadm-block.sh']:
    p=pathlib.Path('/mnt/c/Users/Windows/Downloads/projetos/girotron-minix')/f
    b=p.read_bytes()
    print(f, 'CRLF=%s' % (b'\r\n' in b), 'bytes=%d' % len(b))
PY
echo "=== driver ahci"
sh Build-GiroTron-AhciDriver.sh 2>&1 | tail -n 4
sha256sum /root/obj.i386/destdir.i386/service/ahci
echo "=== imagem hdfix1"
sh Make-EolitaNoScanImage.sh "$P/_tools/downloads/girotron-15b-ahci-amd.img" "$P/_tools/downloads/girotron-15b-hdfix1.img" 2>&1 | tail -n 16