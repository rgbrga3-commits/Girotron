"""Mostra as linhas do /tmp/rc.local que usam sleep (cauda de cada loop)."""
with open("/tmp/rc.local", errors="replace") as handle:
    lines = handle.readlines()

for number, line in enumerate(lines, 1):
    if "sleep" in line:
        start = max(0, number - 4)
        print("--- linha %d ---" % number)
        for index in range(start, number):
            print("%5d: %s" % (index + 1, lines[index].rstrip()[:150]))