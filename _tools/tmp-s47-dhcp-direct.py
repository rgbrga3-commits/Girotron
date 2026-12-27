#!/usr/bin/env python3
"""S47 (2026-12-24): imagem de ENSAIO do DHCP "DIRETO" (sem o netinit).

Porque existe: no QEMU o netinit valida o e1000 (DL_CONF ok) e o dhcpd manda 3
DISCOVER, o slirp responde OFFER (10.0.2.15, checksums IP/UDP validos -- ver
_tools/tmp-s47-pcap.py) e o dhcpd NAO o recebe.  No S44AG o DHCP fechou no
mesmo QEMU/driver/kernel, mas sem este netinit pelo meio.  Suspeito: o laco do
netinit que lanca `ifconfig -I /dev/ip0` e o mata com SIGKILL a cada 2 s (o
inet fica com pedidos pendurados de clientes mortos) a contaminar o /dev/ip0.

Aqui faz-se o caminho do S44AG: `service up` do e1000 com o label, inet.conf,
`service -c up /service/inet`, `hostaddr` (prova do DL_CONF) e `dhcpd -d1`
sem NADA pelo meio.  Se o DHCP fechar aqui, a culpa e' do polling do netinit.
"""
import subprocess
import sys
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parent
SOURCE_RC = ROOT / "minix/releasetools/girotron-15b-rc.local"
BASE = TOOLS / "downloads/girotron-15b-llama2-final-menu7-model.img"
OUT = TOOLS / "downloads/tmp-s47-dhcp-direct.img"
TMP = TOOLS / "tmp-s47"
TMP.mkdir(exist_ok=True)

BLOCK = r"""
    # ENSAIO S47b (2026-12-24): DHCP direto (caminho do S44AG), sem netinit.
    (
        s47w=0
        while [ ! -f /var/run/girotron.desktop.ready ] && [ "$s47w" -lt 150 ]; do
            sleep 2
            s47w=$((s47w + 1))
        done
        sleep 75
        exec >>/dev/tty00 2>&1
        printf '\n===== S47 DHCP DIRETO %s =====\n' "$(date)"
        printf 'eth0 e1000 0 { default; };\n' > /etc/inet.conf
        /bin/service up /service/e1000 -label e1000_0 -args instance=0 -period 5HZ
        printf 'service e1000 exit=%s\n' "$?"
        /bin/service -c up /service/inet -dev /dev/ip
        printf 'service inet exit=%s\n' "$?"
        /usr/bin/hostaddr -e -E /dev/eth0
        printf 'hostaddr exit=%s\n' "$?"
        /usr/bin/dhcpd -d1 &
        s47d=$!
        sleep 25
        printf -- '--- ifconfig -a ---\n'
        (/usr/bin/ifconfig -a > /tmp/s47-ifcfg.txt 2>&1) &
        s47p=$!
        sleep 3
        /bin/kill -KILL "$s47p" 2>/dev/null
        /bin/cat /tmp/s47-ifcfg.txt 2>&1
        /bin/kill -KILL "$s47d" 2>/dev/null
        printf '===== S47 DHCP DIRETO FIM =====\n'
    ) &
"""


def run(step):
    print(">", " ".join(str(s) for s in step[1:3]))
    result = subprocess.run(step, capture_output=True, text=True)
    if result.returncode != 0:
        print(result.stdout, result.stderr, file=sys.stderr)
    return result.returncode


def main():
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
    rc = TMP / "rc-s47b.local"
    rc.write_bytes(patched.encode("utf-8"))
    print("rc.local de ensaio:", rc, len(patched), "bytes")
    py = sys.executable
    r1 = TMP / "b-root1.mfs"
    r2 = TMP / "b-root2.mfs"
    steps = [
        [py, str(TOOLS / "Patch-GiroTron-MemoryModule.py"), "--extract",
         str(BASE), str(r1)],
        [py, str(TOOLS / "Patch-GiroTron-RamRootFile.py"), "--replace",
         str(r1), "usr/etc/rc.local", str(rc), str(r2)],
        [py, str(TOOLS / "Patch-GiroTron-MemoryModule.py"), "--replace",
         str(BASE), str(r2), str(OUT)],
    ]
    for step in steps:
        code = run(step)
        if code != 0:
            return code
    print("imagem de ensaio:", OUT)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
