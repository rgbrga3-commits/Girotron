#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""tmp-check-sondas.py -- audita o binario e a fonte quanto a sondas/ordem.

Prova, sem depender de aspas do shell:
  * as sondas temporarias sairam do binario (SONDA-DESKTOP, sonda-eolite, ...);
  * a pagina inicial tem os textos que devem existir;
  * no fonte ficou a ordem nova (ENTRADA PRIMEIRO no arranque e no ciclo).

Uso: python3 tmp-check-sondas.py
"""
import subprocess
import sys

BIN = "/root/obj.i386/destdir.i386/usr/bin/girotron"
SRC = ("/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/"
       "minix/commands/girotron/girotron_desktop.c")

FALHOU = []


def conta_binario(padrao):
    saida = subprocess.run(["strings", BIN], stdout=subprocess.PIPE,
                           check=False).stdout.decode("latin-1")
    return sum(1 for linha in saida.splitlines() if padrao in linha)


def conta_fonte(padrao):
    with open(SRC, "r", encoding="utf-8", errors="replace") as f:
        return sum(1 for linha in f if padrao in linha)


def verifica(titulo, valor, esperado):
    ok = valor == esperado
    if not ok:
        FALHOU.append(titulo)
    print("  [%s] %-34s = %-3s (esperado %s)" %
          ("ok" if ok else "!!", titulo, valor, esperado))


def main():
    print("== binario: sondas temporarias (esperado 0) ==")
    for p in ("SONDA-DESKTOP", "sonda-eolite", "SONDA DE ARRANQUE",
              "DIAGNOSTICO AO VIVO", "num processo filho"):
        verifica(p, conta_binario(p), 0)

    print("== binario: textos que devem existir (esperado >= 1) ==")
    for p in ("BEM-VINDO AO GIROTRON", "DISK - persistencia HDC",
              "SI_PROC_TAB"):
        valor = conta_binario(p)
        if valor < 1:
            FALHOU.append(p)
        print("  [%s] %-34s = %d" % ("ok" if valor >= 1 else "!!", p, valor))

    print("== fonte: entrada primeiro (esperado >= 1) ==")
    for p in ("ENTRADA PRIMEIRO", "input_event_read = drain_input_pipe();",
              "(void)open_input_devices();", "(void)start_input_reader();"):
        valor = conta_fonte(p)
        if valor < 1:
            FALHOU.append(p)
        print("  [%s] %-46s = %d" % ("ok" if valor >= 1 else "!!", p, valor))

    print("== fonte: sonda_desktop removida (esperado 0) ==")
    verifica("sonda_desktop", conta_fonte("sonda_desktop"), 0)

    print("\nRESULTADO: %s" % ("FALHOU: " + ", ".join(FALHOU)
                               if FALHOU else "tudo ok"))
    return 1 if FALHOU else 0


if __name__ == "__main__":
    sys.exit(main())
