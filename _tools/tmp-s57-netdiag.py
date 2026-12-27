#!/usr/bin/env python3
"""S57 (2026-12-25): imagem de ENSAIO a partir da S57 (tmp-s57/final-s57.img).

Igual ao ensaio S56 (bloco de diagnostico no rc.local + etc/s56-netcfg com
MODO=dhcp + netinit ao +90 s com o marcador "===== S56 NETDIAG"), mas por cima
da imagem S57 -- o que se quer ver aqui e' a barra de topo (USB estavel e NET a
mudar de cinza para amarelo) durante o netinit, com o binario novo do desktop.

NAO toca na imagem entregavel.
"""
import subprocess
import sys
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parent
SOURCE_RC = ROOT / "minix/releasetools/girotron-15b-rc.local"
BASE = TOOLS / "tmp-s57/final-s57.img"
OUT = TOOLS / "downloads/tmp-s57-netdiag.img"
TMP = TOOLS / "tmp-s57"
TMP.mkdir(exist_ok=True)

BLOCK = r"""
    # ENSAIO S57 (2026-12-25): o mesmo do S56 -- espera o /usr/etc/rc e corre o
    # netinit como o `rede` do console, mostrando tudo no serial.
    (
        s57pci=0
        while [ -d /var/run/girotron-pci.lock ] && [ "$s57pci" -lt 150 ]; do
            sleep 1
            s57pci=$((s57pci + 1))
        done
        s57w=0
        while [ ! -f /var/run/girotron.desktop.ready ] && [ "$s57w" -lt 120 ]; do
            sleep 2
            s57w=$((s57w + 1))
        done
        sleep 90
        exec >>/dev/tty00 2>&1
        printf '\n===== S56 NETDIAG %s =====\n' "$(date)"
        printf -- '--- procs (girotron-cpu.status) ---\n'
        /usr/bin/tail -n 3 /var/run/girotron-cpu.status 2>&1
        printf -- '--- /var/log ---\n'
        /bin/ls -l /var/log 2>&1
        s57t0=$(date)
        GIROTRON_NET_REQUEST=1 /bin/sh /etc/girotron-netinit
        s57rc=$?
        printf 'S57 netinit exit=%s (inicio %s fim %s)\n' "$s57rc" "$s57t0" "$(date)"
        printf -- '--- log do netinit ---\n'
        /bin/cat /var/run/girotron-net.log 2>&1
        printf -- '--- rasto do rtl8169 ---\n'
        /bin/cat /var/run/girotron-rtl8169.log 2>&1
        printf -- '--- ping ao gateway 10.0.2.2 (-w 3) ---\n'
        /sbin/ping -c 1 -w 3 10.0.2.2
        printf 'ping gw rc=%s\n' "$?"
        printf -- '--- ping 8.8.8.8 (-w 3) ---\n'
        /sbin/ping -c 1 -w 3 8.8.8.8
        printf 'ping publico rc=%s\n' "$?"
        printf -- '--- quando e que o 8.8.8.8 comeca a responder ---\n'
        s57i=0
        while [ "$s57i" -lt 14 ]; do
            if /sbin/ping -c 1 -w 2 8.8.8.8 >/tmp/s57-ping.txt 2>&1; then
                printf 'OK ao fim de %s x 5 s (%s)\n' "$s57i" "$(date)"
                break
            fi
            printf '%s: sem resposta\n' "$(date)"
            s57i=$((s57i + 1))
            sleep 5
        done
        printf -- '--- /var/run/girotron-ping.log ---\n'
        /bin/cat /var/run/girotron-ping.log 2>&1
        printf -- '--- estado da rede ---\n'
        /bin/cat /var/run/girotron-net.status 2>&1
        printf -- '--- fim do girotron-net.log ---\n'
        /usr/bin/tail -n 6 /var/run/girotron-net.log 2>&1
        printf '===== S57 FIM =====\n'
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
    if not BASE.exists():
        print("FALTA a imagem:", BASE)
        return 1
    cfg = TMP / "s57-netcfg"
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
    rc = TMP / "rc-s57.local"
    rc.write_bytes(patched.encode("utf-8"))
    print("rc.local de ensaio:", rc, len(patched), "bytes")

    py = sys.executable
    r = [TMP / ("dro%d.mfs" % i) for i in range(1, 5)]
    steps = [
        [py, str(TOOLS / "Patch-GiroTron-MemoryModule.py"), "--extract",
         str(BASE), str(r[0])],
        [py, str(TOOLS / "Patch-GiroTron-RamRootFile.py"), "--replace",
         str(r[0]), "usr/etc/rc.local", str(rc), str(r[1])],
        [py, str(TOOLS / "Patch-GiroTron-RamRootFile.py"), "--add",
         str(r[1]), "etc/s56-netcfg", str(cfg), str(r[2]), "644"],
        [py, str(TOOLS / "Patch-GiroTron-MemoryModule.py"), "--replace",
         str(BASE), str(r[2]), str(OUT)],
    ]
    for step in steps:
        if run(step) != 0:
            return 1
    print("imagem de ensaio:", OUT)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
