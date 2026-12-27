#!/usr/bin/env python3
"""Remove o logotipo do kernel e adiciona sondas de arranque em main.c.

Regra do projeto (registada em .clinerules): **nunca montar imagens com o
logotipo/banner do kernel** (a linha "MINIX 3.3.0 ... Copyright ..." e a linha
"MINIX is open source software ..."). Em vez disso o kernel mostra apenas um
marcador curto.

Sondas: `printf` em main.c sai pelo serial quando o arranque leva
`cttyline=1` (ver kernel/arch/i386/pre_init.c:53). Os marcadores ficam entre
`announce()` e `switch_to_user()` para fixar a instrucao exata onde o kernel
trava depois do VBE.

Idempotente: se os marcadores ja existirem, nao faz nada.
"""
import sys

TARGET = "/root/minix-src/minix/kernel/main.c"
MARK = "PAE K:"

BANNER_START = '  printf("\\nMINIX %s. "'
BANNER_END = 'printf("MINIX is open source software, see http://www.minix3.org\\n");'
BANNER_REPLACEMENT = '  printf("PAE K: announce (sem logo)\\n");'

PROBES = [
    ('  if (boot_cpu_init_timer(system_hz)) {',
     '  printf("PAE K: timer init begin\\n");\n'
     '  if (boot_cpu_init_timer(system_hz)) {'),
    ('  fpu_init();',
     '  printf("PAE K: timer ok\\n");\n'
     '  fpu_init();\n'
     '  printf("PAE K: fpu ok\\n");'),
    ('  cycles_accounting_init();',
     '  printf("PAE K: cycles begin\\n");\n'
     '  cycles_accounting_init();\n'
     '  printf("PAE K: cycles ok\\n");'),
    ('  switch_to_user();',
     '  printf("PAE K: switch_to_user\\n");\n'
     '  switch_to_user();'),
    ('  for (i=0; i < NR_BOOT_PROCS - NR_TASKS; i++) {',
     '  printf("PAE K: ready queue reset begin\\n");\n'
     '  for (i=0; i < NR_BOOT_PROCS - NR_TASKS; i++) {'),
]


def main():
    with open(TARGET, "r", encoding="utf-8") as handle:
        text = handle.read()

    if MARK in text:
        print("sondas ja presentes; nada a fazer")
        return 0

    if BANNER_START not in text or BANNER_END not in text:
        sys.stderr.write("ERRO: banner nao encontrado\n")
        return 2
    start = text.index(BANNER_START)
    end = text.index(BANNER_END) + len(BANNER_END)
    text = text[:start] + BANNER_REPLACEMENT + text[end:]

    for old, new in PROBES:
        count = text.count(old)
        if count != 1:
            sys.stderr.write("ERRO: '{}' aparece {} vezes\n".format(
                old.strip(), count))
            return 2
        text = text.replace(old, new, 1)

    with open(TARGET, "w", encoding="utf-8") as handle:
        handle.write(text)
    print("main.c: logo removido e sondas inseridas")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())