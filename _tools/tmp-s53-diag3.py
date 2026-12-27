#!/usr/bin/env python3
"""S53c (2026-12-25): 3.a volta -- bissecta o `denied request 53` dentro do
`derrubar_driver()` com contagens ANTES de `service down inet`, DEPOIS desse e
DEPOIS de `service down <driver>_0` (no S53b a sonda caiu por engano no
`inet_apontar()`, onde o `service down inet` tambem existe).

So' imagem de ensaio.
"""
import subprocess
import sys
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parent
SOURCE_RC = ROOT / "minix/releasetools/girotron-15b-rc.local"
SOURCE_NETINIT = ROOT / "minix/releasetools/girotron-netinit.sh"
BASE = TOOLS / "downloads/girotron-15b-llama2-final-menu7-model.img"
OUT = TOOLS / "downloads/tmp-s53c-diag.img"
TMP = TOOLS / "tmp-s53"
TMP.mkdir(exist_ok=True)

BLOCK = r"""
    # ENSAIO S53c (2026-12-25): bissecta o `denied request 53` no
    # derrubar_driver() -- contagens antes/depois de `down inet` e de
    # `down <driver>_0`, com a hora em cada uma.
    (
        s53pci=0
        while [ -d /var/run/girotron-pci.lock ] && [ "$s53pci" -lt 150 ]; do
            sleep 1
            s53pci=$((s53pci + 1))
        done
        s53w=0
        while [ ! -f /var/run/girotron.desktop.ready ] && [ "$s53w" -lt 120 ]; do
            sleep 2
            s53w=$((s53w + 1))
        done
        sleep 60
        exec >>/dev/tty00 2>&1
        printf '\n===== S53C %s =====\n' "$(date)"
        s53t0=$(date)
        /bin/cat /etc/s53c-netcfg > /var/run/girotron-netcfg 2>/dev/null
        GIROTRON_NET_REQUEST=1 /bin/sh /etc/s53c-netinit
        s53rc=$?
        printf 'S53C netinit exit=%s (inicio %s fim %s)\n' "$s53rc" "$s53t0" "$(date)"
        printf -- '--- D) log do netinit (ultimos 5000 bytes) ---\n'
        tail -c 5000 /var/run/girotron-net.log 2>&1
        printf -- '--- E) messages: linhas com denied/panic/inet/rtl8169 ---\n'
        grep -E 'denied|panic|inet|rtl8169|e1000' /var/log/messages 2>&1 | tail -n 60
        printf '===== S53C FIM =====\n'
    ) &
"""

DHCP_CFG = "MODO=dhcp\n"

CONT = "$(grep -c 'denied request 53' /var/log/messages 2>/dev/null)"


def run(step):
    print(">", " ".join(str(s) for s in step[1:3]))
    result = subprocess.run(step, capture_output=True, text=True)
    if result.returncode != 0:
        print(result.stdout, result.stderr, file=sys.stderr)
    return result.returncode


def instrument(text):
    old = "if [ -r /proc/pci ]; then\n    # Nunca mais de uma leitura"
    new = ("if false; then  # S53c: sem inventario PCI (caminho do HP)\n"
           "    # Nunca mais de uma leitura")
    if old not in text:
        raise SystemExit("nao encontrei o `if [ -r /proc/pci ]` no netinit")
    text = text.replace(old, new, 1)

    a_old = ("    rm -f /var/run/girotron-inet.started 2>/dev/null\n"
             "    bounded 2 /bin/service down inet >/dev/null 2>&1 || :\n")
    a_new = ("    rm -f /var/run/girotron-inet.started 2>/dev/null\n"
             "    echo \"S53C antes de down inet: $(date) " + CONT + "\"\n"
             "    bounded 2 /bin/service down inet >/dev/null 2>&1 || :\n"
             "    echo \"S53C depois de down inet: $(date) " + CONT + "\"\n")
    if a_old not in text:
        raise SystemExit("nao encontrei o `down inet` do derrubar_driver")
    text = text.replace(a_old, a_new, 1)

    b_old = ('    bounded 2 /bin/service down "${1}_0" >/dev/null 2>&1\n'
             "    down_exit=$?\n")
    b_new = ('    bounded 2 /bin/service down "${1}_0" >/dev/null 2>&1\n'
             "    down_exit=$?\n"
             "    echo \"S53C depois de down ${1}_0: $(date) " + CONT + "\"\n")
    if b_old not in text:
        raise SystemExit("nao encontrei o `down ${1}_0` do derrubar_driver")
    return text.replace(b_old, b_new, 1)


def main():
    cfg = TMP / "s53c-netcfg"
    cfg.write_bytes(DHCP_CFG.encode("utf-8"))

    rc_text = SOURCE_RC.read_text()
    anchor = (
        '    if [ "$girotron_vga_ui" = "yes" ]; then\n'
        '        boot_status "GiroTron: interface reduzida em VGA texto; VBE desativado"\n'
        '    else\n'
        '        launch_desktop &\n'
        '    fi\n'
    )
    index = rc_text.find(anchor)
    if index < 0:
        print("nao encontrei o arranque do desktop no rc.local", file=sys.stderr)
        return 1
    index += len(anchor)
    rc = TMP / "rc-s53c.local"
    rc.write_bytes((rc_text[:index] + BLOCK + rc_text[index:]).encode("utf-8"))
    print("rc.local de ensaio:", rc, rc.stat().st_size, "bytes")

    netinit_src = SOURCE_NETINIT.read_text()
    netinit_c = TMP / "s53c-netinit.sh"
    netinit_c.write_bytes(instrument(netinit_src).encode("utf-8"))
    print("netinit instrumentado:", netinit_c, netinit_c.stat().st_size, "bytes")

    py = sys.executable
    r = [TMP / ("root%d.mfs" % i) for i in range(1, 6)]
    steps = [
        [py, str(TOOLS / "Patch-GiroTron-MemoryModule.py"), "--extract",
         str(BASE), str(r[0])],
        [py, str(TOOLS / "Patch-GiroTron-RamRootFile.py"), "--replace",
         str(r[0]), "usr/etc/rc.local", str(rc), str(r[1])],
        [py, str(TOOLS / "Patch-GiroTron-RamRootFile.py"), "--replace",
         str(r[1]), "etc/girotron-netinit", str(SOURCE_NETINIT), str(r[2])],
        [py, str(TOOLS / "Patch-GiroTron-RamRootFile.py"), "--add",
         str(r[2]), "etc/s53c-netinit", str(netinit_c), str(r[3]), "755"],
        [py, str(TOOLS / "Patch-GiroTron-RamRootFile.py"), "--add",
         str(r[3]), "etc/s53c-netcfg", str(cfg), str(r[4]), "644"],
        [py, str(TOOLS / "Patch-GiroTron-MemoryModule.py"), "--replace",
         str(BASE), str(r[4]), str(OUT)],
    ]
    for step in steps:
        code = run(step)
        if code != 0:
            return code
    print("imagem de ensaio:", OUT)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
