"""Resume o log do vigia de CPU do host (/tmp/cpu-boot.log).

Cada amostra tem uma linha `== t=Ns load=... qemu=...% ==` seguida de ate' 8
linhas `pcpu pid ppid comm`. Imprime uma linha por amostra com o load, o qemu e
os 3 maiores consumidores.
"""
import sys

path = sys.argv[1] if len(sys.argv) > 1 else "/tmp/cpu-boot.log"
header = None
rows = []


def flush():
    if header is None:
        return
    top = rows[:3]
    print("%-46s %s" % (header, " ".join(
        "%s=%.1f%%" % (row[3], row[0]) for row in top)))


with open(path, errors="replace") as handle:
    for line in handle:
        if line.startswith("=="):
            flush()
            header = line.strip().lstrip("=").strip("= ").strip()
            rows = []
            continue
        parts = line.split()
        if len(parts) >= 4:
            try:
                rows.append((float(parts[0]), parts[1], parts[2], parts[3]))
            except ValueError:
                continue
flush()