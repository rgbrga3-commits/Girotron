#!/usr/bin/env python3
"""S61 (2026-12-27): imagem de ENSAIO (diagnostico no rc.local) sobre a S61.

Igual ao ensaio S60 (tmp-s60-netdiag.py): espera pelo desktop, corre o
netinit ao +90 s e despeja tudo no serial.  O que se prova aqui e' que o
netinit novo (o `exit=0` deixa de dar o driver como activo, o `bounded` so'
aceita um ficheiro regular, o `-config` com um ficheiro so') continua a dar
rede no QEMU (e1000 -> DHCP -> internet) e que o bcm5762 (que o QEMU nao
emula) e' rejeitado com a prova do rasto.  NAO toca na imagem entregavel.
"""
import subprocess
import sys
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parent
SOURCE_RC = ROOT / "minix/releasetools/girotron-15b-rc.local"
BASE = TOOLS / "tmp-s61/final-s61.img"
OUT = TOOLS / "downloads/tmp-s61-netdiag.img"
TMP = TOOLS / "tmp-s61"
TMP.mkdir(exist_ok=True)

BLOCK = r"""
    # ENSAIO S61: espera o /usr/etc/rc e corre o netinit como o `rede` do
    # console, mostrando tudo no serial.
    (
        s61pci=0
        while [ -d /var/run/girotron-pci.lock ] && [ "$s61pci" -lt 150 ]; do
            sleep 1
            s61pci=$((s61pci + 1))
        done
        s61w=0
        while [ ! -f /var/run/girotron.desktop.ready ] && [ "$s61w" -lt 120 ]; do
            sleep 2
            s61w=$((s61w + 1))
        done
        sleep 90
        exec >>/dev/tty00 2>&1
        printf '\n===== S61 NETDIAG %s =====\n' "$(date)"
        s61t0=$(date)
        GIROTRON_NET_REQUEST=1 /bin/sh /etc/girotron-netinit
        s61rc=$?
        printf 'S61 netinit exit=%s (inicio %s fim %s)\n' "$s61rc" "$s61t0" "$(date)"
        printf -- '--- log do netinit ---\n'
        /bin/cat /var/run/girotron-net.log 2>&1
        printf -- '--- rasto do bcm5762 ---\n'
        /bin/cat /var/run/girotron-bcm5762.log 2>&1
        printf -- '--- rasto do bcm5762 (/tmp) ---\n'
        /bin/cat /tmp/girotron-bcm5762.log 2>&1
        printf -- '--- linhas bcm5762 no /var/log/messages ---\n'
        /usr/bin/grep 'bcm5762' /var/log/messages 2>&1 | /usr/bin/tail -n 20
        printf -- '--- rasto do rtl8169 ---\n'
        /bin/cat /var/run/girotron-rtl8169.log 2>&1
        printf -- '--- rasto do PCI (dev/acl/first_dev/bridge) ---\n'
        /usr/bin/grep -e '^dev ' -e '^acl ' -e '^first_dev' -e '^reserve ' \
            -e '^complete_bridge' -e '^bridge_' -e '^init_complete' \
            /var/run/girotron-pci-init.log 2>&1
        printf -- '--- /etc/system.conf.d (config dos drivers) ---\n'
        /bin/ls /etc/system.conf.d 2>&1 | /usr/bin/tail -n 20
        printf -- '--- ping ao gateway 10.0.2.2 (-w 3) ---\n'
        /sbin/ping -c 1 -w 3 10.0.2.2
        printf 'ping gw rc=%s\n' "$?"
        printf -- '--- ping 8.8.8.8 (-w 3) ---\n'
        /sbin/ping -c 1 -w 3 8.8.8.8
        printf 'ping publico rc=%s\n' "$?"
        s61i=0
        while [ "$s61i" -lt 10 ]; do
            if /sbin/ping -c 1 -w 2 8.8.8.8 >/tmp/s61-ping.txt 2>&1; then
                printf 'OK ao fim de %s x 5 s (%s)\n' "$s61i" "$(date)"
                break
            fi
            printf '%s: sem resposta\n' "$(date)"
            s61i=$((s61i + 1))
            sleep 5
        done
        printf -- '--- estado da rede ---\n'
        /bin/cat /var/run/girotron-net.status 2>&1
        printf -- '--- fim do girotron-net.log ---\n'
        /usr/bin/tail -n 6 /var/run/girotron-net.log 2>&1
        printf -- '--- mensagens (drivers) ---\n'
        /usr/bin/tail -n 800 /var/log/messages 2>/dev/null | /usr/bin/grep -i -e bcm5762 -e tg3 -e rtl8169 -e e1000 | /usr/bin/tail -n 30
        printf '===== S61 FIM =====\n'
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
    cfg = TMP / "s61-netcfg"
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
    rc = TMP / "rc-s61.local"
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
