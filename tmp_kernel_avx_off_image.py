#!/usr/bin/env python3
"""Imagem com AVX DESATIVADO: enable_xsave_avx() devolve sempre 0.

Remove o caminho OSXSAVE/xsetbv (o que garante que o kernel nao ativa AVX em
nenhuma CPU, emulada ou real) e mantem FXSR/SSE. Idempotente.
"""
import sys

TARGET = "/root/minix-src/minix/kernel/arch/i386/arch_system.c"
MARK = "imagem com o AVX DESATIVADO"

OLD = (
    "\tcr4 = read_cr4();\n"
    "\twrite_cr4(cr4 | CR4_OSXSAVE);\n"
    "\tcr4 = read_cr4();\n"
    "\tif ((cr4 & CR4_OSXSAVE) == 0)\n"
    "\t\treturn 0;\n"
    "\t__asm__ volatile(\"xsetbv\" : : \"c\"(0u), \"a\"(XSTATE_AVX_MASK),\n"
    "\t\t\"d\"(0u) : \"memory\");\n"
    "\n"
    "\treturn 1;\n"
)

NEW = (
    "\t/*\n"
    "\t * GiroTron: " + MARK + " a pedido. Nao se executa o\n"
    "\t * caminho OSXSAVE/xsetbv em CPU nenhuma; fica FXSR/SSE (ja ligado\n"
    "\t * acima) e o AVX nunca e ativado -- nem no ferro nem em emulacao.\n"
    "\t */\n"
    "\t(void)cr4;\n"
    "\treturn 0;\n"
)


def main():
    with open(TARGET, "r", encoding="utf-8") as handle:
        text = handle.read()
    if MARK in text:
        print("AVX ja desativado; nada a fazer")
        return 0
    count = text.count(OLD)
    if count != 1:
        sys.stderr.write("ERRO: bloco xsetbv aparece {} vezes\n".format(count))
        return 2
    text = text.replace(OLD, NEW, 1)
    with open(TARGET, "w", encoding="utf-8") as handle:
        handle.write(text)
    print("arch_system.c: AVX desativado (sem xsetbv/OSXSAVE)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())