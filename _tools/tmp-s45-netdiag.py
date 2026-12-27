#!/usr/bin/env python3
"""S45 (2026-12-22): imagem de ENSAIO que corre o netinit verdadeiro tal como o
comando `rede`/`inet` do console/Shell (GIROTRON_NET_REQUEST=1) e mostra o log
no serial. NAO toca na imagem entregavel (le-a e escreve noutra).

O bloco entra no rc.local logo depois de `launch_desktop &`, espera pelo fim do
lock do PCI e pelo /var/run/girotron.desktop.ready (o mesmo ponto de partida do
comando do console) e corre /etc/girotron-netinit.
"""
import subprocess
import sys
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parent
SOURCE_RC = ROOT / "minix/releasetools/girotron-15b-rc.local"
BASE = TOOLS / "downloads/girotron-15b-llama2-final-menu7-model.img"
OUT = TOOLS / "downloads/tmp-s45-netdiag.img"
TMP = TOOLS / "tmp-s45"
TMP.mkdir(exist_ok=True)

BLOCK = r"""
    # ENSAIO S45 (2026-12-22): o comando `rede`/`inet` do console/Shell corre
    # /etc/girotron-netinit com GIROTRON_NET_REQUEST=1. Aqui faz-se o mesmo a
    # partir do rc.local (sem teclado) e mostra-se o log no serial.
    (
        s45pci=0
        while [ -d /var/run/girotron-pci.lock ] && [ "$s45pci" -lt 150 ]; do
            sleep 1
            s45pci=$((s45pci + 1))
        done
        s45w=0
        while [ ! -f /var/run/girotron.desktop.ready ] && [ "$s45w" -lt 120 ]; do
            sleep 2
            s45w=$((s45w + 1))
        done
        sleep 5
        # S46: o desktop.ready sai no 1.o frame, ANTES de o rc.local acabar
        # (input/PCI/at_wini/ahci/usbd).  Correr o netinit nessa janela
        # saturado o RS -- no ensaio de 2026-12-23 15:00 o rc.local e o
        # netinit prenderam-se os dois.  Espera-se 60 s (no PC real o
        # operador corre `rede` depois de a interface estar calma).
        sleep 60
        exec >>/dev/tty00 2>&1
        printf '\n===== S45 NETDIAG %s =====\n' "$(date)"
        printf 'MODO=dhcp\n' > /var/run/girotron-netcfg
        s45t0=$(date)
        GIROTRON_NET_REQUEST=1 /bin/sh /etc/girotron-netinit
        s45rc=$?
        printf 'S45 netinit exit=%s (inicio %s fim %s)\n' "$s45rc" "$s45t0" "$(date)"
        printf -- '--- status ---\n'; /bin/cat /var/run/girotron-net.status 2>&1
        printf -- '--- inet.conf ---\n'; /bin/cat /etc/inet.conf 2>&1
        printf -- '--- driver escolhido ---\n'; /bin/cat /var/run/girotron-net.driver 2>&1
        printf -- '--- log do netinit ---\n'; /bin/cat /var/run/girotron-net.log 2>&1
        printf -- '--- ifconfig ---\n'
        (/usr/bin/ifconfig -I /dev/ip0 > /tmp/s45-ifconfig.txt 2>&1) &
        s45p=$!
        sleep 3
        /bin/kill -KILL "$s45p" 2>/dev/null
        /bin/cat /tmp/s45-ifconfig.txt 2>&1
        printf '===== S45 FIM =====\n'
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
    rc = TMP / "rc-s45.local"
    # S46: no Windows o Path.write_text() traduz '\n' -> '\r\n' e o /bin/sh do
    # MINIX nao tolera o '\r' (o rc.local inteiro falhava: ecra' preto, serial
    # vazio no harness). Escrever os bytes exatamente como foram lidos.
    rc.write_bytes(patched.encode("utf-8"))
    print("rc.local de ensaio:", rc, len(patched), "bytes")

    py = sys.executable
    root1 = TMP / "root1.mfs"
    root2 = TMP / "root2.mfs"
    root3 = TMP / "root3.mfs"
    netinit = ROOT / "minix/releasetools/girotron-netinit.sh"
    steps = [
        [py, str(TOOLS / "Patch-GiroTron-MemoryModule.py"), "--extract",
         str(BASE), str(root1)],
        [py, str(TOOLS / "Patch-GiroTron-RamRootFile.py"), "--replace",
         str(root1), "usr/etc/rc.local", str(rc), str(root2)],
        # S46: o netinit do repo entra na imagem de ENSAIO (a entregavel tem
        # o da volta anterior) -- e' o que se quer validar no QEMU.
        [py, str(TOOLS / "Patch-GiroTron-RamRootFile.py"), "--replace",
         str(root2), "etc/girotron-netinit", str(netinit), str(root3)],
        [py, str(TOOLS / "Patch-GiroTron-MemoryModule.py"), "--replace",
         str(BASE), str(root3), str(OUT)],
    ]
    for step in steps:
        code = run(step)
        if code != 0:
            return code
    print("imagem de ensaio:", OUT)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
