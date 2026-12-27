#!/usr/bin/env python3
"""Le um despejo de RAM do guest e resume o rasto do desktop (diagnostico).

Mostra: o maior numero de iteracao do rasto GT_LOOP, o ultimo heartbeat do
ciclo (escrito em girotron-boot.log a cada 10*DESKTOP_HEARTBEAT_TICKS) e as
ultimas etapas. Serve para saber se o ciclo morreu, parou, ou se apenas o
registo de erro deixou de ser escrito.

Uso:  python3 tmp-ram-grep.py /tmp/ramL.bin
"""

import re
import sys

PATTERN = re.compile(
    rb"(GT_LOOP iter=\d+ [^\x00\n]{0,40}"
    rb"|desktop heartbeat[^\x00\n]{0,140}"
    rb"|GiroTron Desktop:[^\x00\n]{0,140}"
    rb"|sonda-eolite:[^\x00\n]{0,100})")


def main(path):
    with open(path, "rb") as handle:
        data = handle.read()
    seen = {}
    for match in PATTERN.finditer(data):
        text = match.group(1).decode("latin-1").strip()
        seen[text] = seen.get(text, 0) + 1
    traces = [text for text in seen if text.startswith("GT_LOOP")]
    numbers = [int(re.search(r"iter=(\d+)", text).group(1)) for text in traces]
    print("linhas GT_LOOP distintas: %d" % len(traces))
    print("maior iteracao: %s" % (max(numbers) if numbers else "nenhuma"))
    heartbeats = [text for text in seen if text.startswith("desktop heartbeat")]
    print("heartbeats distintos: %d" % len(heartbeats))
    for text in heartbeats[-4:]:
        print("  %s" % text)
    print("ultimas etapas:")
    ordered = sorted(traces, key=lambda x: int(re.search(r"iter=(\d+)", x).group(1)))
    for text in ordered[-22:]:
        print("  %s" % text)


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "/tmp/ramL.bin")
