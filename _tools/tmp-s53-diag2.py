#!/usr/bin/env python3
"""S53b (2026-12-25): 2.a volta do diagnostico do `denied request 53`, agora
SEM procfs (o procfs morre ao arrancar: `service up /service/procfs` devolve
215 e o `init_tree()` do VTreeFS sai logo -- ver S44 sec. 18).

O que o ensaio S53 provou:
  * o `printf` do kernel CHEGA ao syslogd -> /var/log/messages
    (`Dec 25 15:15:54 minix kernel: SYSTEM: denied request 53 from 163910.`);
  * o netinit pela lista cega reproduz o caminho do HP: rtl8169 falha no
    DL_CONF (hostaddr pendurado) -> `derrubar_driver rtl8169`
    (`service down inet` + `service down rtl8169_0`, exit=124) -> denied 53.

Agora bisecta-se: o netinit de ensaio (`/etc/s53b-netinit`) e' o do repo com
  (1) `if [ -r /proc/pci ]` -> `if false` (lista cega, como no HP) e
  (2) duas linhas em `derrubar_driver()`: a contagem de `denied request 53` no
      /var/log/messages depois de `service down inet` e depois de
      `service down <driver>_0`.
Se a contagem subir no primeiro -> e' o inet (ou o que a morte dele provoca);
se subir no segundo -> e' o driver.  No fim imprimem-se o log inteiro do
netinit e as ultimas 220 linhas do /var/log/messages (sem filtro).

NAO toca na imagem entregavel.
"""
import subprocess
import sys
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parent
SOURCE_RC = ROOT / "minix/releasetools/girotron-15b-rc.local"
SOURCE_NETINIT = ROOT / "minix/releasetools/girotron-netinit.sh"
BASE = TOOLS / "downloads/girotron-15b-llama2-final-menu7-model.img"
OUT = TOOLS / "downloads/tmp-s53b-diag.img"
TMP = TOOLS / "tmp-s53"
TMP.mkdir(exist_ok=True)

BLOCK = r"""
    # ENSAIO S53b (2026-12-25): 2.a volta do diagnostico do `denied request 53`.
    # O S53 provou que o kernel chega ao syslog; agora bisecta-se QUAL dos dois
    # `service down` do derrubar_driver faz a contagem subir (inet ou o driver).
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
        printf '\n===== S53B %s =====\n' "$(date)"
        printf -- '--- A) procfs montado? ---\n'
        ls /proc 2>&1 | head -n 3
        printf -- '--- B) devmand antes ---\n'
        /bin/cat /var/run/girotron-devmand.status 2>&1
        printf 'devmand.pid: '
        /bin/cat /var/run/devmand.pid 2>&1
        printf 'denied em messages antes: %s\n' "$(grep -c 'denied request 53' /var/log/messages 2>/dev/null)"
        s53t0=$(date)
        /bin/cat /etc/s53b-netcfg > /var/run/girotron-netcfg 2>/dev/null
        GIROTRON_NET_REQUEST=1 /bin/sh /etc/s53b-netinit
        s53rc=$?
        printf 'S53B netinit exit=%s (inicio %s fim %s)\n' "$s53rc" "$s53t0" "$(date)"
        printf -- '--- C) devmand depois ---\n'
        /bin/cat /var/run/girotron-devmand.status 2>&1
        printf 'devmand.pid: '
        /bin/cat /var/run/devmand.pid 2>&1
        printf -- '--- D) log do netinit (ultimos 7000 bytes) ---\n'
        tail -c 7000 /var/run/girotron-net.log 2>&1
        printf -- '--- E) messages (ultimas 220 linhas, sem filtro) ---\n'
        tail -n 220 /var/log/messages 2>&1
        printf '===== S53B FIM =====\n'
    ) &
"""

DHCP_CFG = "MODO=dhcp\n"


def run(step):
    print(">", " ".join(str(s) for s in step[1:3]))
    result = subprocess.run(step, capture_output=True, text=True)
    if result.returncode != 0:
        print(result.stdout, result.stderr, file=sys.stderr)
    return result.returncode


def instrument(text):
    """netinit de ensaio: lista cega + contagem de denied nos dois `down`."""
    old = "if [ -r /proc/pci ]; then\n    # Nunca mais de uma leitura"
    new = ("if false; then  # S53b: sem inventario PCI (caminho do HP)\n"
           "    # Nunca mais de uma leitura")
    if old not in text:
        raise SystemExit("nao encontrei o `if [ -r /proc/pci ]` no netinit")
    text = text.replace(old, new, 1)

    old_inet = "    bounded 2 /bin/service down inet >/dev/null 2>&1 || :\n"
    new_inet = (old_inet +
                "    echo \"S53B: denied depois de down inet: \""
                "\"$(grep -c 'denied request 53' /var/log/messages 2>/dev/null)\"\n")
    if old_inet not in text:
        raise SystemExit("nao encontrei o `service down inet` em derrubar_driver")
    text = text.replace(old_inet, new_inet, 1)

    old_drv = ('    bounded 2 /bin/service down "${1}_0" >/dev/null 2>&1\n'
               "    down_exit=$?\n")
    new_drv = (old_drv +
               "    echo \"S53B: denied depois de down ${1}_0: \""
               "\"$(grep -c 'denied request 53' /var/log/messages 2>/dev/null)\"\n")
    if old_drv not in text:
        raise SystemExit("nao encontrei o `service down ${1}_0` em derrubar_driver")
    return text.replace(old_drv, new_drv, 1)


def main():
    cfg = TMP / "s53b-netcfg"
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
    patched = rc_text[:index] + BLOCK + rc_text[index:]
    rc = TMP / "rc-s53b.local"
    rc.write_bytes(patched.encode("utf-8"))
    print("rc.local de ensaio:", rc, len(patched), "bytes")

    netinit_src = SOURCE_NETINIT.read_text()
    netinit_b = TMP / "s53b-netinit.sh"
    netinit_b.write_bytes(instrument(netinit_src).encode("utf-8"))
    print("netinit instrumentado:", netinit_b, netinit_b.stat().st_size, "bytes")

    py = sys.executable
    root1 = TMP / "root1.mfs"
    root2 = TMP / "root2.mfs"
    root3 = TMP / "root3.mfs"
    root4 = TMP / "root4.mfs"
    root5 = TMP / "root5.mfs"
    steps = [
        [py, str(TOOLS / "Patch-GiroTron-MemoryModule.py"), "--extract",
         str(BASE), str(root1)],
        [py, str(TOOLS / "Patch-GiroTron-RamRootFile.py"), "--replace",
         str(root1), "usr/etc/rc.local", str(rc), str(root2)],
        [py, str(TOOLS / "Patch-GiroTron-RamRootFile.py"), "--replace",
         str(root2), "etc/girotron-netinit", str(SOURCE_NETINIT), str(root3)],
        [py, str(TOOLS / "Patch-GiroTron-RamRootFile.py"), "--add",
         str(root3), "etc/s53b-netinit", str(netinit_b), str(root4), "755"],
        [py, str(TOOLS / "Patch-GiroTron-RamRootFile.py"), "--add",
         str(root4), "etc/s53b-netcfg", str(cfg), str(root5), "644"],
        [py, str(TOOLS / "Patch-GiroTron-MemoryModule.py"), "--replace",
         str(BASE), str(root5), str(OUT)],
    ]
    for step in steps:
        code = run(step)
        if code != 0:
            return code
    print("imagem de ensaio:", OUT)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
