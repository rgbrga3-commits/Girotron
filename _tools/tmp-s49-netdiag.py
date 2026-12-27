#!/usr/bin/env python3
"""S49 (2026-12-24): imagem de ENSAIO para atribuir o "SYSTEM: denied request
53" que sobra depois do netinit (S48b) e ver o dhcpd em -d2.

Nao toca na imagem entregavel: le-a e escreve tmp-s49-netdiag.img.

O bloco `etc/s49-diag` corre depois do desktop (+60 s) e faz, POR ORDEM, com o
/var/log/messages impresso depois de cada passo:

  0. o netinit normal (para ter o estado do S48b);
  1. `service down inet`            -> denied 53?
  2. `service up /service/rtl8169 -label s49rtl_0` + `service down s49rtl_0`
  3. `service down e1000_0` (o e1000 do proprio netinit) -> e1000_stop -> exit()
  4. `dhcpd -d2` durante 12 s (o -d2 imprime os DHCP que chegam)
"""
import subprocess
import sys
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parent
SOURCE_RC = ROOT / "minix/releasetools/girotron-15b-rc.local"
BASE = TOOLS / "downloads/girotron-15b-llama2-final-menu7-model.img"
OUT = TOOLS / "downloads/tmp-s49-netdiag.img"
TMP = TOOLS / "tmp-s49"
TMP.mkdir(exist_ok=True)

DIAG = r"""#!/bin/sh
# S49 (2026-12-24): quem e' o "SYSTEM: denied request 53"?  Passo a passo.
p=0
while [ -d /var/run/girotron-pci.lock ] && [ "$p" -lt 150 ]; do
    sleep 1
    p=$((p + 1))
done
w=0
while [ ! -f /var/run/girotron.desktop.ready ] && [ "$w" -lt 120 ]; do
    sleep 2
    w=$((w + 1))
done
sleep 60
exec >>/dev/tty00 2>&1
printf '\n===== S49 DIAG %s =====\n' "$(date)"
printf -- '--- 0. netinit ---\n'
/bin/cat /etc/s48-netcfg > /var/run/girotron-netcfg 2>/dev/null
GIROTRON_NET_REQUEST=1 /bin/sh /etc/girotron-netinit
printf 'netinit rc=%s\n' "$?"
printf -- '--- msg depois do netinit (filtro) ---\n'
/usr/bin/tail -n 40 /var/log/messages |
    sed -n -e '/denied request/p' -e '/couldn.t exit/p' -e '/panic/p' \
        -e '/rtl8169/p' -e '/e1000/p'
printf -- '--- 1. service down inet ---\n'
/bin/service down inet
printf 'down inet rc=%s\n' "$?"
sleep 4
printf -- '--- messages apos down inet ---\n'
/usr/bin/tail -n 8 /var/log/messages
printf -- '--- 2. service up rtl8169 (s49rtl_0) ---\n'
/bin/service up /service/rtl8169 -label s49rtl_0 -args instance=0 -period 5HZ
printf 'up s49rtl rc=%s\n' "$?"
sleep 3
printf -- '--- 3. service down s49rtl_0 ---\n'
/bin/service down s49rtl_0
printf 'down s49rtl rc=%s\n' "$?"
sleep 4
printf -- '--- messages apos down s49rtl ---\n'
/usr/bin/tail -n 8 /var/log/messages
printf -- '--- 4. service down e1000_0 (o do netinit) ---\n'
/bin/service down e1000_0
printf 'down e1000 rc=%s\n' "$?"
sleep 4
printf -- '--- messages apos down e1000 ---\n'
/usr/bin/tail -n 8 /var/log/messages
printf -- '--- 5. dhcpd -d2 durante 12 s ---\n'
/usr/bin/dhcpd -d2 &
s49dp=$!
sleep 12
kill -KILL "$s49dp" 2>/dev/null
printf '===== S49 DIAG FIM =====\n'
"""

BLOCK = r"""
    # ENSAIO S49 (2026-12-24): quem e' o denied request 53 e o dhcpd -d2.
    /bin/sh /etc/s49-diag &
"""

NOTE = ("S49 (2026-12-24): bloco de ensaio -- o /etc/s49-diag corre depois do "
        "desktop (+60 s), faz o netinit e depois, passo a passo, "
        "service down inet / up+down rtl8169 / down e1000_0 / dhcpd -d2, "
        "imprimindo o /var/log/messages em cada passo.")


def run(step):
    print(">", " ".join(str(s) for s in step[1:3]))
    r = subprocess.run(step, capture_output=True, text=True)
    if r.returncode != 0:
        print(r.stdout, r.stderr, file=sys.stderr)
    return r.returncode


def main():
    diag = TMP / "s49-diag"
    diag.write_bytes(DIAG.encode("utf-8"))
    cfg = TMP / "s48-netcfg"
    if not cfg.exists():
        cfg.write_bytes(b"MODO=dhcp\n")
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
        print("ancora nao encontrada no rc.local", file=sys.stderr)
        return 1
    index += len(anchor)
    new_rc = TMP / "rc-s49.local"
    new_rc.write_bytes((text[:index] + BLOCK + text[index:]).encode("utf-8"))
    print("rc.local de ensaio:", new_rc, len(new_rc.read_bytes()), "bytes")
    steps = [
        [sys.executable, str(TOOLS / "Patch-GiroTron-MemoryModule.py"),
         "--extract", str(BASE), str(TMP / "d1.mfs")],
        [sys.executable, str(TOOLS / "Patch-GiroTron-RamRootFile.py"),
         "--replace", str(TMP / "d1.mfs"), "usr/etc/rc.local", str(new_rc),
         str(TMP / "d2.mfs")],
        [sys.executable, str(TOOLS / "Patch-GiroTron-RamRootFile.py"),
         "--add", str(TMP / "d2.mfs"), "etc/s49-diag", str(diag),
         str(TMP / "d3.mfs"), "755"],
        [sys.executable, str(TOOLS / "Patch-GiroTron-RamRootFile.py"),
         "--add", str(TMP / "d3.mfs"), "etc/s48-netcfg", str(cfg),
         str(TMP / "d4.mfs"), "644"],
        [sys.executable, str(TOOLS / "Patch-GiroTron-MemoryModule.py"),
         "--replace", str(BASE), str(TMP / "d4.mfs"), str(OUT)],
    ]
    for s in steps:
        if run(s) != 0:
            return 1
    print("imagem de ensaio:", OUT, OUT.stat().st_size, "bytes")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
