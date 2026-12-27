#!/usr/bin/env python3
"""S45: replica o select() do _tools/tests/test_girotron_net_pci.py com
caminhos POSIX dentro de _tools/tmp-s45/pciprobe (o sh do Git Bash nao aceita
os caminhos C:\\... que o teste oficial injeta -- dai as 3 falhas de ambiente).
"""
import pathlib
import subprocess

T = pathlib.Path(__file__).resolve().parent
SRC = (T.parent / "minix/releasetools/girotron-netinit.sh").read_text(
    encoding="utf-8", errors="replace")
START = "drv=\nwhile read -r pci_id pci_driver; do"
END = "done </etc/girotron-net-pci"
PROG = START + SRC.split(START, 1)[1].split(END, 1)[0] + \
    'done <./net-pci\necho "$drv"\n'
PROG = PROG.replace("/var/run/girotron-net-pci.log", "pci.log")
D = T / "tmp-s45" / "pciprobe"
D.mkdir(parents=True, exist_ok=True)
(D / "net-pci").write_text("8086:100e e1000\n10ec:8168 rtl8169\n"
                           "1af4:1000 virtio_net\n", newline="\n")
(D / "p.sh").write_text(PROG, newline="\n")
SH = r"C:\Program Files\Git\usr\bin\sh.exe"
CASES = [
    ("0.2.0 2/0/0 10EC:8168 Realtek\n", "rtl8169"),
    ("0.3.0 2/0/0 8086:100E Intel\n", "e1000"),
    ("0.3.0 c/3/30 8086:2934 USB\n0.4.0 2/0/0 1234:5678 unknown\n", ""),
    ("0.3.0 2/0/0 1AF4:1000 Virtio\n", "virtio_net"),
]
for inv, want in CASES:
    (D / "pci.log").write_text(inv, newline="\n")
    out = subprocess.run([SH, "p.sh"], cwd=str(D), capture_output=True,
                         text=True)
    got = out.stdout.strip()
    print("OK   " if got == want else "FALHA", repr(got), "esperado",
          repr(want), out.stderr.strip()[:60])
