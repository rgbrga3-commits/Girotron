#!/usr/bin/env python3
"""Monta uma imagem de ENSAIO (S43) que pede a rede sem teclado.

Copia a imagem entregavel e substitui usr/etc/rc.local por uma versao com um
bloco extra: espera pelo /var/run/girotron.desktop.ready, espera 10 s e corre
o /etc/girotron-netinit REAL com GIROTRON_NET_TEST=1. Serve para testar o
arranque da rede sem depender do teclado emulado (que perde teclas no QEMU).
NAO toca na imagem entregavel.
"""
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TOOLS = ROOT / "_tools"
SOURCE_RC = ROOT / "minix/releasetools/girotron-15b-rc.local"
BASE = TOOLS / "downloads/girotron-15b-llama2-final-menu7-model.img"
OUT = TOOLS / "downloads/tmp-s43-net.img"

BLOCK = """
    # ENSAIO S43 (2026-12-21): pede a rede sem teclado -- espera pelo
    # /var/run/girotron.desktop.ready, espera 10 s e corre o
    # /etc/girotron-netinit REAL com GIROTRON_NET_TEST=1. SO' no ensaio.
    (
        s43_espera=0
        while [ ! -f /var/run/girotron.desktop.ready ] &&
                [ "$s43_espera" -lt 150 ]; do
            sleep 2
            s43_espera=$((s43_espera + 1))
        done
        sleep 10
        printf 'e1000\n' >/var/run/girotron-net.driver
        GIROTRON_NET_TEST=1 /bin/sh /etc/girotron-netinit &
        s43_rel=0
        while [ "$s43_rel" -lt 10 ]; do
            sleep 20
            s43_rel=$((s43_rel + 1))
            {
                printf '===== S43 RELATORIO %s =====\\n' "$s43_rel"
                printf 'estado: '
                /bin/cat /var/run/girotron-net.status 2>&1
                printf -- '--- log (fim) ---\\n'
                /usr/bin/tail -n 14 /var/run/girotron-net.log 2>&1
            } >/dev/tty00 2>&1
        done
    ) &
"""


def main():
    text = SOURCE_RC.read_text()
    marker = "    ;;\nesac"
    index = text.rfind(marker)
    if index < 0:
        print("nao encontrei o fim do case no rc.local", file=sys.stderr)
        return 1
    patched = text[:index] + BLOCK + text[index:]
    rc = Path("/tmp/rc-s43.local")
    rc.write_text(patched)
    print("rc.local de ensaio:", rc, len(patched), "bytes")

    steps = [
        ["python3", str(TOOLS / "Patch-GiroTron-MemoryModule.py"), "--extract",
         str(BASE), "/tmp/s43-root.mfs"],
        ["python3", str(TOOLS / "Patch-GiroTron-RamRootFile.py"), "--replace",
         "/tmp/s43-root.mfs", "usr/etc/rc.local", str(rc), "/tmp/s43-root2.mfs"],
        ["python3", str(TOOLS / "Patch-GiroTron-MemoryModule.py"), "--replace",
         str(BASE), "/tmp/s43-root2.mfs", str(OUT)],
    ]
    for step in steps:
        print(">", " ".join(step[1:3]))
        result = subprocess.run(step, capture_output=True, text=True)
        if result.returncode != 0:
            print(result.stdout, result.stderr, file=sys.stderr)
            return result.returncode
    print("imagem de ensaio:", OUT)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())