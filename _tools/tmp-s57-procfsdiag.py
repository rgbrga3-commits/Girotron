#!/usr/bin/env python3
"""S57 (2026-12-25): imagem de ENSAIO -- prova do procfs depois do desktop.

Porque: no HP o /proc/pci nao existe (procfs nao montado) e sem ele o netinit
nao tem inventario PCI (nao sabe o vendor:device da placa de rede).  O
`/etc/system.conf` TEM `service procfs` (VIRCOPY + vm INFO, uid 0) e a imagem
tem `/service/procfs` e `/usr/bin/lspci`.  Este ensaio prova, no QEMU, se
`service up /service/procfs` + `mount -t procfs none /proc` funciona depois do
desktop (fora do arranque, que e' onde o rc nao o pode fazer).

NAO toca na imagem entregavel.  Uso: python tmp-s57-procfsdiag.py
"""
import subprocess
import sys
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parent
SOURCE_RC = ROOT / "minix/releasetools/girotron-15b-rc.local"
BASE = TOOLS / "tmp-s56/final-s56.img"
OUT = TOOLS / "downloads/tmp-s57-procfsdiag.img"
TMP = TOOLS / "tmp-s57"

BLOCK = r"""
    # ENSAIO S57: prova do procfs depois do desktop (inventario PCI).
    (
        s57w=0
        while [ ! -f /var/run/girotron.desktop.ready ] && [ "$s57w" -lt 120 ]; do
            sleep 2
            s57w=$((s57w + 1))
        done
        sleep 40
        exec >>/dev/tty00 2>&1
        printf '\n===== S57 PROCFS %s =====\n' "$(date)"
        printf -- '--- /proc antes ---\n'
        /bin/ls -l /proc 2>&1 | /usr/bin/head -n 4
        printf -- '--- 1) service up /service/procfs ---\n'
        /bin/service up /service/procfs 2>&1
        printf 'rc=%s\n' "$?"
        /bin/sleep 1
        printf -- '--- ps (procfs?) ---\n'
        /bin/ps -ax 2>&1 | /usr/bin/grep -i procfs
        printf -- '--- 2) service -c up /service/procfs ---\n'
        /bin/service -c up /service/procfs 2>&1
        printf 'rc=%s\n' "$?"
        /bin/sleep 1
        printf -- '--- ps (procfs?) ---\n'
        /bin/ps -ax 2>&1 | /usr/bin/grep -i procfs
        printf -- '--- /proc ---\n'
        /bin/ls /proc 2>&1 | /usr/bin/head -n 6
        printf -- '--- 3) mount -t procfs none /proc ---\n'
        /bin/mount -t procfs none /proc 2>&1
        printf 'rc=%s\n' "$?"
        printf -- '--- /proc/pci (head 12) ---\n'
        /usr/bin/head -n 12 /proc/pci 2>&1
        printf -- '--- /proc/pci (ethernet) ---\n'
        /usr/bin/grep -i -E 'ethernet|network|realtek|intel' /proc/pci 2>&1
        printf -- '--- lspci ---\n'
        /usr/bin/lspci 2>&1 | /usr/bin/head -n 12
        printf -- '--- umount ---\n'
        /bin/umount /proc 2>&1
        printf 'umount rc=%s\n' "$?"
        printf '===== S57 PROCFS FIM =====\n'
    ) &
"""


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
    rc = TMP / "rc-s57-procfs.local"
    rc.write_bytes(patched.encode("utf-8"))
    print("rc.local de ensaio:", rc, len(patched), "bytes")

    py = sys.executable
    r = [TMP / ("p57root%d.mfs" % i) for i in range(1, 4)]
    steps = [
        [py, str(TOOLS / "Patch-GiroTron-MemoryModule.py"), "--extract",
         str(BASE), str(r[0])],
        [py, str(TOOLS / "Patch-GiroTron-RamRootFile.py"), "--replace",
         str(r[0]), "usr/etc/rc.local", str(rc), str(r[1])],
        [py, str(TOOLS / "Patch-GiroTron-MemoryModule.py"), "--replace",
         str(BASE), str(r[1]), str(OUT)],
    ]
    for step in steps:
        if run(step) != 0:
            return 1
    print("imagem de ensaio:", OUT)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
