#!/usr/bin/env python3
"""S48 (2026-12-24): imagem de ENSAIO que corre o netinit do repo (como o
comando `rede`) e mostra no serial o que o S47 nao mostrava:

  - /var/log/messages (o `log` do MINIX: printf dos drivers e do inet);
  - o /var/run/girotron-devmand.status antes e depois (saber se o netinit
    mata o devmand -- a queixa "teclado/rato instaveis depois do rede");
  - o log do netinit e o fim do girotron-desktop.log.

NAO toca na imagem entregavel (le-a e escreve noutra).
"""
import subprocess
import sys
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parent
SOURCE_RC = ROOT / "minix/releasetools/girotron-15b-rc.local"
BASE = TOOLS / "downloads/girotron-15b-llama2-final-menu7-model.img"
OUT = TOOLS / "downloads/tmp-s48-netdiag.img"
TMP = TOOLS / "tmp-s48"
TMP.mkdir(exist_ok=True)

BLOCK = r"""
    # ENSAIO S48 (2026-12-24): o `rede`/`inet` do console corre
    # /etc/girotron-netinit com GIROTRON_NET_REQUEST=1. Aqui faz-se o mesmo a
    # partir do rc.local (sem teclado) e mostra-se o que o S47 nao mostrava:
    # o /var/log/messages (printf dos drivers/inet), o estado do devmand antes
    # e depois (o teclado/rato ficam instaveis?) e o log do netinit.
    (
        s48pci=0
        while [ -d /var/run/girotron-pci.lock ] && [ "$s48pci" -lt 150 ]; do
            sleep 1
            s48pci=$((s48pci + 1))
        done
        s48w=0
        while [ ! -f /var/run/girotron.desktop.ready ] && [ "$s48w" -lt 120 ]; do
            sleep 2
            s48w=$((s48w + 1))
        done
        sleep 60
        exec >>/dev/tty00 2>&1
        printf '\n===== S48 NETDIAG %s =====\n' "$(date)"
        printf -- '--- devmand antes ---\n'
        /bin/cat /var/run/girotron-devmand.status 2>&1
        printf -- '--- /var/log antes ---\n'
        /bin/ls -l /var/log 2>&1
        printf -- '--- messages antes (ultimos 1200 bytes) ---\n'
        /usr/bin/tail -c 1200 /var/log/messages 2>&1
        s48t0=$(date)
        /bin/cat /etc/s48-netcfg > /var/run/girotron-netcfg 2>/dev/null
        GIROTRON_NET_REQUEST=1 /bin/sh /etc/girotron-netinit
        s48rc=$?
        printf 'S48 netinit exit=%s (inicio %s fim %s)\n' "$s48rc" "$s48t0" "$(date)"
        printf -- '--- devmand depois ---\n'
        /bin/cat /var/run/girotron-devmand.status 2>&1
        printf -- '--- log do netinit ---\n'
        /bin/cat /var/run/girotron-net.log 2>&1
        printf -- '--- messages depois (ultimos 2500 bytes) ---\n'
        /usr/bin/tail -c 2500 /var/log/messages 2>&1
        printf -- '--- desktop log (ultimos 700 bytes) ---\n'
        /usr/bin/tail -c 700 /var/run/girotron-desktop.log 2>&1
        printf '===== S48 FIM =====\n'
    ) &
"""

DHCP_CFG = "MODO=dhcp\n"


def run(step):
    print(">", " ".join(str(s) for s in step[1:3]))
    result = subprocess.run(step, capture_output=True, text=True)
    if result.returncode != 0:
        print(result.stdout, result.stderr, file=sys.stderr)
    return result.returncode


def main():
    cfg = TMP / "s48-netcfg"
    cfg.write_bytes(DHCP_CFG.encode("utf-8"))
    text = SOURCE_RC.read_text()
    anchor = (
        '    if [ "$girotron_vga_ui" = "yes" ]; then\n'
        '        boot_status "GiroTron: interface reduzida em VGA texto; VBE desativado"\n'
        '    else\n'
        '        launch_desktop &\n'
        '    fi\n'
    )
    index = text.find(anchor)
    if index < 0:
        print("nao encontrei o arranque do desktop no rc.local", file=sys.stderr)
        return 1
    index += len(anchor)
    patched = text[:index] + BLOCK + text[index:]
    rc = TMP / "rc-s48.local"
    rc.write_bytes(patched.encode("utf-8"))
    print("rc.local de ensaio:", rc, len(patched), "bytes")

    py = sys.executable
    root1 = TMP / "root1.mfs"
    root2 = TMP / "root2.mfs"
    root3 = TMP / "root3.mfs"
    root4 = TMP / "root4.mfs"
    netinit = ROOT / "minix/releasetools/girotron-netinit.sh"
    steps = [
        [py, str(TOOLS / "Patch-GiroTron-MemoryModule.py"), "--extract",
         str(BASE), str(root1)],
        [py, str(TOOLS / "Patch-GiroTron-RamRootFile.py"), "--replace",
         str(root1), "usr/etc/rc.local", str(rc), str(root2)],
        [py, str(TOOLS / "Patch-GiroTron-RamRootFile.py"), "--replace",
         str(root2), "etc/girotron-netinit", str(netinit), str(root3)],
        [py, str(TOOLS / "Patch-GiroTron-RamRootFile.py"), "--add",
         str(root3), "etc/s48-netcfg", str(cfg), str(root4), "644"],
        [py, str(TOOLS / "Patch-GiroTron-MemoryModule.py"), "--replace",
         str(BASE), str(root4), str(OUT)],
    ]
    for step in steps:
        code = run(step)
        if code != 0:
            return code
    print("imagem de ensaio:", OUT)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
