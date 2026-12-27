#!/usr/bin/env python3
"""Conta as linhas de rasto do usbd que ficaram na RAM (registo girotron-hdc.log).

Uso: python3 tmp-scan-usb.py [dump.bin]
"""
import re
import sys

PATTERN = re.compile(
    rb"USBD-TRACE: [^\x00\n]{0,70}"
    rb"|USBD: \(log truncado\)"
    rb"|USBD: (?:OHCI|EHCI|xHCI|UHCI)[^\x00\n]{0,80}"
)


def main(argv):
    path = argv[0] if len(argv) > 0 else "/tmp/ram-novo.bin"
    with open(path, "rb") as handle:
        data = handle.read()
    counts = {}
    for match in PATTERN.finditer(data):
        text = match.group(0).decode("latin-1").strip()
        counts[text] = counts.get(text, 0) + 1
    print("despejo: %s (%d MiB) -- %d linhas distintas"
          % (path, len(data) >> 20, len(counts)))
    for text in sorted(counts, key=lambda t: -counts[t])[:40]:
        print("  %4dx %s" % (counts[text], text))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))