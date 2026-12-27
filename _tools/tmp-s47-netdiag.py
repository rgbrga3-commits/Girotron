#!/usr/bin/env python3
"""S47 (2026-12-24): imagem de ENSAIO que corre o netinit verdadeiro tal como o
comando `rede`/`inet` do console/Shell (GIROTRON_NET_REQUEST=1) e mostra o log
no serial. NAO toca na imagem entregavel (le-a e escreve noutra).

Uso:
    python tmp-s47-netdiag.py [dhcp|estatico]

`estatico` escreve /var/run/girotron-netcfg com IP=10.0.2.15 (o endereco que o
slirp do QEMU oferece no OFFER) e o netinit faz ifconfig + add_route + ping ao
gateway 10.0.2.2: e' a prova de RX do driver sem depender do dhcpd (se o
ping falhar e o pcap mostrar o echo-reply, o RX do driver/onet nao entrega).
"""
import subprocess
import sys
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parent
SOURCE_RC = ROOT / "minix/releasetools/girotron-15b-rc.local"
BASE = TOOLS / "downloads/girotron-15b-llama2-final-menu7-model.img"
OUT = TOOLS / "downloads/tmp-s47-netdiag.img"
TMP = TOOLS / "tmp-s47"
TMP.mkdir(exist_ok=True)

BLOCK = r"""
    # ENSAIO S47 (2026-12-24): o comando `rede`/`inet` do console/Shell corre
    # /etc/girotron-netinit com GIROTRON_NET_REQUEST=1. Aqui faz-se o mesmo a
    # partir do rc.local (sem teclado) e mostra-se o log no serial.
    (
        s47pci=0
        while [ -d /var/run/girotron-pci.lock ] && [ "$s47pci" -lt 150 ]; do
            sleep 1
            s47pci=$((s47pci + 1))
        done
        s47w=0
        while [ ! -f /var/run/girotron.desktop.ready ] && [ "$s47w" -lt 120 ]; do
            sleep 2
            s47w=$((s47w + 1))
        done
        sleep 5
        # S46: o desktop.ready sai no 1.o frame, ANTES de o rc.local acabar
        # (input/PCI/at_wini/ahci/usbd).  Correr o netinit nessa janela
        # saturado o RS -- no ensaio de 2026-12-23 15:00 o rc.local e o
        # netinit prenderam-se os dois.  Espera-se 60 s (no PC real o
        # operador corre `rede` depois de a interface estar calma).
        sleep 60
        exec >>/dev/tty00 2>&1
        printf '\n===== S47 NETDIAG %s =====\n' "$(date)"
        cat /etc/s47-netcfg > /var/run/girotron-netcfg 2>/dev/null
        printf -- '--- netcfg ---\n'; /bin/cat /var/run/girotron-netcfg 2>&1
        s47t0=$(date)
        GIROTRON_NET_REQUEST=1 /bin/sh /etc/girotron-netinit
        s47rc=$?
        printf 'S47 netinit exit=%s (inicio %s fim %s)\n' "$s47rc" "$s47t0" "$(date)"
        printf -- '--- status ---\n'; /bin/cat /var/run/girotron-net.status 2>&1
        printf -- '--- inet.conf ---\n'; /bin/cat /etc/inet.conf 2>&1
        printf -- '--- driver escolhido ---\n'; /bin/cat /var/run/girotron-net.driver 2>&1
        printf -- '--- log do netinit ---\n'; /bin/cat /var/run/girotron-net.log 2>&1
        printf -- '--- ping (netinit) ---\n'; /bin/cat /var/run/girotron-ping.log 2>&1
        printf -- '--- ping extra ao gateway ---\n'
        (/usr/bin/ping -c 1 -i 1 10.0.2.2 > /tmp/s47-ping.txt 2>&1) &
        s47p=$!
        sleep 8
        /bin/kill -KILL "$s47p" 2>/dev/null
        /bin/cat /tmp/s47-ping.txt 2>&1
        printf -- '--- ifconfig ---\n'
        (/usr/bin/ifconfig -I /dev/ip0 > /tmp/s47-ifconfig.txt 2>&1) &
        s47p=$!
        sleep 3
        /bin/kill -KILL "$s47p" 2>/dev/null
        /bin/cat /tmp/s47-ifconfig.txt 2>&1
        printf '===== S47 FIM =====\n'
    ) &
"""

DHCP_CFG = "MODO=dhcp\n"
STATIC_CFG = ("MODO=estatico\nIP=10.0.2.15\nMASCARA=255.255.255.0\n"
              "GATEWAY=10.0.2.2\n")


def run(step):
    print(">", " ".join(str(s) for s in step[1:3]))
    result = subprocess.run(step, capture_output=True, text=True)
    if result.returncode != 0:
        print(result.stdout, result.stderr, file=sys.stderr)
    return result.returncode


def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else "dhcp"
    if mode not in ("dhcp", "estatico"):
        print("modo invalido:", mode, file=sys.stderr)
        return 1
    cfg = TMP / "s47-netcfg"
    cfg.write_bytes((STATIC_CFG if mode == "estatico" else DHCP_CFG)
                    .encode("utf-8"))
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
    rc = TMP / "rc-s47.local"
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
         str(root3), "etc/s47-netcfg", str(cfg), str(root4), "644"],
        [py, str(TOOLS / "Patch-GiroTron-MemoryModule.py"), "--replace",
         str(BASE), str(root4), str(OUT)],
    ]
    for step in steps:
        code = run(step)
        if code != 0:
            return code
    print("imagem de ensaio:", OUT, "modo:", mode)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())