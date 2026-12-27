#!/usr/bin/env python3
"""Analisa um despejo de RAM do guest (1 GiB) e responde a duas perguntas:

  1) o rasto por transferencia do OHCI ainda se repete? (deve aparecer uma vez
     por par endereco/endpoint, nao a cada poll do teclado/rato)
  2) qual e' a cadencia do ciclo do desktop e o que diz o registo de arranque?

Uso: python3 tmp-scan-ram.py [dump.bin]
"""
import re
import sys

PATTERN = re.compile(
    rb"[0-9]{4}-[0-9]{2}-[0-9]{2}T[0-9]{2}:[0-9]{2}:[0-9]{2} [^\x00\n]{0,150}"
    rb"|USBD-TRACE: OHCI: setup device/endpoint [0-9]+/[0-9]+"
    rb"|USBD: \(log truncado\)"
    rb"|USBD-TRACE: OHCI: periodic transfer bytes/interval [0-9]+/[0-9]+"
)


def main(argv):
    path = argv[0] if len(argv) > 0 else "/tmp/ram.bin"
    with open(path, "rb") as handle:
        data = handle.read()
    print("despejo: %s (%d MiB)" % (path, len(data) >> 20))
    traces = {}
    wraps = 0
    periodic = {}
    logs = []
    for match in PATTERN.finditer(data):
        text = match.group(0).decode("latin-1").strip()
        if text.startswith("USBD-TRACE: OHCI: setup device/endpoint"):
            traces[text] = traces.get(text, 0) + 1
        elif text.startswith("USBD: (log truncado)"):
            wraps += 1
        elif "periodic transfer" in text:
            periodic[text] = periodic.get(text, 0) + 1
        else:
            logs.append(text)
    print("== 'setup device/endpoint' (formatado em execucao) ==")
    for text in sorted(traces):
        print("  %3dx %s" % (traces[text], text))
    if not traces:
        print("  (nenhum)")
    print("== truncagens do registo: %d ==" % wraps)
    print("== rasto periodico (o driver limita a 8) ==")
    for text in sorted(periodic):
        print("  %3dx %s" % (periodic[text], text))
    loops = [t for t in logs if "desktop loop:" in t]
    beats = [t for t in logs if "desktop heartbeat:" in t]
    print("== ciclo do desktop: %d marcas 'loop', %d 'heartbeat' =="
          % (len(loops), len(beats)))
    for text in loops[-6:]:
        print("  %s" % text)
    print("== ultimas 25 linhas do registo de arranque ==")
    for text in logs[-25:]:
        print("  %s" % text)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))