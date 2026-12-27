#!/usr/bin/env python3
"""S53 (2026-12-25): imagem de ENSAIO para descobrir QUEM faz o
`SYSTEM: denied request 53` (SYS_EXIT) sem tocar no kernel.

O kernel so' imprime o endpoint (`from 163890`).  O procfs imprime o endpoint E
o NOME de cada processo no psinfo (fs/procfs/pid.c:99:
`"%d %c %d %s %c ..."` = versao, tipo, ENDPOINT, NOME, estado, ...).  Logo:

  1. monta-se o procfs (service -c up /service/procfs + mount -t procfs none
     /proc; se falhar, `service up` sem -c e nova tentativa);
  2. laco em fundo: a cada 1 s `awk '{print $3, $4}' /proc/*/psinfo` para
     /var/run/s53-ep.txt (um `--` por amostra);
  3. corre-se o netinit pela LISTA CEGA (`/etc/s53-netinit` = o netinit do repo
     com `if [ -r /proc/pci ]` trocado por `if false`, para NAO ler o
     inventario e reproduzir o caminho do HP: rtl8169 falha -> derrubar_driver
     -> denied 53);
  4. no fim imprime a tabela unica (endpoint, nome) e o `denied` das mensagens.

NAO toca na imagem entregavel (le a S51 e escreve noutra).
"""
import subprocess
import sys
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parent
SOURCE_RC = ROOT / "minix/releasetools/girotron-15b-rc.local"
SOURCE_NETINIT = ROOT / "minix/releasetools/girotron-netinit.sh"
BASE = TOOLS / "downloads/girotron-15b-llama2-final-menu7-model.img"
OUT = TOOLS / "downloads/tmp-s53-procfsdiag.img"
TMP = TOOLS / "tmp-s53"
TMP.mkdir(exist_ok=True)

BLOCK = r"""
    # ENSAIO S53 (2026-12-25): quem e' o `SYSTEM: denied request 53`?
    # O kernel so' diz o endpoint; o procfs da' endpoint E nome no psinfo
    # (fs/procfs/pid.c:99: versao, tipo, endpoint, nome, ...).  Monta-se o
    # procfs, amostra-se /proc/*/psinfo a cada segundo enquanto o netinit corre
    # pela lista cega (o mesmo caminho do HP) e no fim imprime-se a tabela
    # (endpoint, nome) para casar com o endpoint do `denied`.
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
        printf '\n===== S53 PROCFS %s =====\n' "$(date)"
        printf -- '--- A) montar procfs ---\n'
        /bin/service -c up /service/procfs 2>&1
        echo "service -c up procfs exit=$?"
        /bin/mount -t procfs none /proc 2>&1
        echo "mount exit=$?"
        s53n=$(ls /proc 2>/dev/null | wc -l)
        echo "entradas em /proc: $s53n"
        if [ "$s53n" -lt 3 ]; then
            echo "2.a tentativa: service up /service/procfs (sem -c) + mount"
            /bin/service up /service/procfs 2>&1
            echo "service up procfs exit=$?"
            sleep 1
            /bin/mount -t procfs none /proc 2>&1
            echo "mount exit=$?"
            s53n=$(ls /proc 2>/dev/null | wc -l)
            echo "entradas em /proc: $s53n"
        fi
        printf -- '--- B) psinfo: amostra ---\n'
        cat /proc/*/psinfo 2>/dev/null | head -n 4
        printf -- '--- C) laco de amostragem + netinit (lista cega) ---\n'
        rm -f /var/run/s53-ep.txt /var/run/s53-stop
        rm -f /var/run/girotron-net-pci.log /var/run/girotron-net.driver
        (
            while [ ! -f /var/run/s53-stop ]; do
                echo "--" >> /var/run/s53-ep.txt
                awk '{print $3, $4}' /proc/*/psinfo 2>/dev/null >> /var/run/s53-ep.txt
                sleep 1
            done
        ) &
        s53loop=$!
        s53t0=$(date)
        /bin/cat /etc/s53-netcfg > /var/run/girotron-netcfg 2>/dev/null
        GIROTRON_NET_REQUEST=1 /bin/sh /etc/s53-netinit
        s53rc=$?
        touch /var/run/s53-stop
        wait "$s53loop" 2>/dev/null
        printf 'S53 netinit exit=%s (inicio %s fim %s)\n' "$s53rc" "$s53t0" "$(date)"
        printf -- '--- D) denied nas mensagens (se o kernel chega ao syslogd) ---\n'
        grep 'denied request' /var/log/messages 2>&1 | tail -n 4
        printf -- '--- E) tabela (endpoint, nome) vista no laco ---\n'
        grep -v '^--$' /var/run/s53-ep.txt 2>/dev/null | sort -u
        printf -- '--- F) amostras: %s marcadores ---\n' "$(grep -c '^--$' /var/run/s53-ep.txt 2>/dev/null)"
        printf -- '--- G) log do netinit (ultimos 1800 bytes) ---\n'
        tail -c 1800 /var/run/girotron-net.log 2>&1
        printf '===== S53 FIM =====\n'
    ) &
"""

DHCP_CFG = "MODO=dhcp\n"


def run(step):
    print(">", " ".join(str(s) for s in step[1:3]))
    result = subprocess.run(step, capture_output=True, text=True)
    if result.returncode != 0:
        print(result.stdout, result.stderr, file=sys.stderr)
    return result.returncode


def blind_netinit(text):
    """O netinit do repo com a leitura do inventario PCI desligada."""
    old = "if [ -r /proc/pci ]; then\n    # Nunca mais de uma leitura"
    new = ("if false; then  # S53: sem inventario PCI (caminho do HP)\n"
           "    # Nunca mais de uma leitura")
    if old not in text:
        raise SystemExit("nao encontrei o `if [ -r /proc/pci ]` no netinit")
    return text.replace(old, new, 1)


def main():
    cfg = TMP / "s53-netcfg"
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
    rc = TMP / "rc-s53.local"
    rc.write_bytes(patched.encode("utf-8"))
    print("rc.local de ensaio:", rc, len(patched), "bytes")

    netinit_src = SOURCE_NETINIT.read_text()
    netinit_blind = TMP / "s53-netinit.sh"
    netinit_blind.write_bytes(blind_netinit(netinit_src).encode("utf-8"))
    print("netinit cego:", netinit_blind, netinit_blind.stat().st_size, "bytes")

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
         str(root3), "etc/s53-netinit", str(netinit_blind), str(root4), "755"],
        [py, str(TOOLS / "Patch-GiroTron-RamRootFile.py"), "--add",
         str(root4), "etc/s53-netcfg", str(cfg), str(root5), "644"],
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
