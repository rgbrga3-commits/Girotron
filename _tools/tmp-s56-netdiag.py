#!/usr/bin/env python3
"""S56 (2026-12-25): imagem de ENSAIO a partir da S56 (final-s56.img).

Corre o netinit como o `rede` do console e mostra no serial:
  - a lista de processos (girotron-cpu.status) -- para provar que o
    /usr/etc/rc chegou ao `random`/`pty`/`uds`/`ipc`/`log`/`syslogd`
    (o rc.local deixou de prender no worker do boot-log USB);
  - /var/log/messages (existe? tem as linhas dos drivers?);
  - o log do netinit inteiro (com `repor_log`, `RESUMO` e `rasto_driver`).

NAO toca na imagem entregavel.
"""
import subprocess
import sys
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parent
SOURCE_RC = ROOT / "minix/releasetools/girotron-15b-rc.local"
BASE = TOOLS / "tmp-s56/final-s56.img"
OUT = TOOLS / "downloads/tmp-s56-netdiag.img"
TMP = TOOLS / "tmp-s56"
TMP.mkdir(exist_ok=True)

BLOCK = r"""
    # ENSAIO S56 (2026-12-25): depois do desktop, espera que o /usr/etc/rc
    # acabe (o rc.local deixou de prender no worker do boot-log USB) e corre o
    # netinit como o `rede` do console, mostrando tudo no serial.
    (
        s56pci=0
        while [ -d /var/run/girotron-pci.lock ] && [ "$s56pci" -lt 150 ]; do
            sleep 1
            s56pci=$((s56pci + 1))
        done
        s56w=0
        while [ ! -f /var/run/girotron.desktop.ready ] && [ "$s56w" -lt 120 ]; do
            sleep 2
            s56w=$((s56w + 1))
        done
        sleep 90
        exec >>/dev/tty00 2>&1
        printf '\n===== S56 NETDIAG %s =====\n' "$(date)"
        printf -- '--- procs (girotron-cpu.status) ---\n'
        /usr/bin/tail -n 3 /var/run/girotron-cpu.status 2>&1
        printf -- '--- /var/log ---\n'
        /bin/ls -l /var/log 2>&1
        printf -- '--- messages antes (ultimos 1200 bytes) ---\n'
        /usr/bin/tail -c 1200 /var/log/messages 2>&1
        s56t0=$(date)
        GIROTRON_NET_REQUEST=1 /bin/sh /etc/girotron-netinit
        s56rc=$?
        printf 'S56 netinit exit=%s (inicio %s fim %s)\n' "$s56rc" "$s56t0" "$(date)"
        printf -- '--- log do netinit ---\n'
        /bin/cat /var/run/girotron-net.log 2>&1
        printf -- '--- rasto do rtl8169 ---\n'
        /bin/cat /var/run/girotron-rtl8169.log 2>&1
        printf -- '--- messages depois (ultimos 2500 bytes) ---\n'
        /usr/bin/tail -c 2500 /var/log/messages 2>&1
        printf '===== S56 FIM =====\n'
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
    cfg = TMP / "s56-netcfg"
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
    rc = TMP / "rc-s56.local"
    rc.write_bytes(patched.encode("utf-8"))
    print("rc.local de ensaio:", rc, len(patched), "bytes")

    py = sys.executable
    r = [TMP / ("droot%d.mfs" % i) for i in range(1, 5)]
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
