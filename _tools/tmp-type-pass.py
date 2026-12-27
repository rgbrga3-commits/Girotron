#!/usr/bin/env python3
"""Escreve texto no ecra de bloqueio do GiroTron (QEMU, QMP input-send-event).

Uso: python3 tmp-type-pass.py <porta-qmp> <texto> [espera-inicial]
     python3 tmp-type-pass.py 5580 girotron 2
"""
import importlib.util
import sys
import time
from pathlib import Path
from types import SimpleNamespace

HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("helper_key",
                                              str(HERE / "helper-key.py"))
hk = importlib.util.module_from_spec(spec)
spec.loader.exec_module(hk)


def key_name(ch):
    if ch.isalpha():
        return ch.lower()
    if ch.isdigit():
        return ch
    if ch == "-":
        return "minus"
    if ch == ".":
        return "dot"
    if ch == "/":
        return "slash"
    raise SystemExit("caractere nao suportado: %r" % ch)


def main():
    port = int(sys.argv[1])
    text = sys.argv[2]
    wait = float(sys.argv[3]) if len(sys.argv) > 3 else 2.0
    sock, command = hk.qmp_connect(SimpleNamespace(port=port, socket=None))
    time.sleep(wait)
    for ch in text:
        answer = hk.tap_key(command, key_name(ch))
        if "error" in answer:
            print("tecla %r recusada: %s" % (ch, answer["error"]))
        time.sleep(0.15)
    hk.tap_key(command, "ret")
    sock.close()
    print("escrito: %s + ENTER" % text)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())