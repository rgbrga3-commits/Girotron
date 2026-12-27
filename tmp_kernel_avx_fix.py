#!/usr/bin/env python3
"""Correcao cirurgica: nao executar OSXSAVE/xsetbv em enable_xsave_avx().

Prova (sonda PAE K:): com Opteron_G5 (AVX ligado) o kernel parava em
fpu_init(), entre "timer ok" e "fpu ok"; com -avx arrancava e a interface
aparecia. A instrucao `xsetbv` (XCR0 = x87|SSE|YMM) e a que trava sob QEMU TCG.
O desktop nao usa AVX: fica FXSR/SSE (ligado acima) e o AVX desativado.

Idempotente. Uso: python3 tmp_kernel_avx_fix.py
"""
import sys

TARGET = "/root/minix-src/minix/kernel/arch/i386/arch_system.c"
MARK = "GiroTron: NAO executar OSXSAVE/xsetbv"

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
    "\t * " + MARK + ".\n"
    "\t * Sob QEMU TCG (Opteron_G5) o caminho XSAVE/AVX trava o kernel em\n"
    "\t * fpu_init() -- a sonda PAE K: parou entre \"timer ok\" e \"fpu ok\"\n"
    "\t * e com -avx a interface apareceu. O desktop nao usa AVX; fica\n"
    "\t * FXSR/SSE (ja ligado acima) e a interface aparece depois do VBE.\n"
    "\t */\n"
    "\t(void)cr4;\n"
    "\treturn 0;\n"
)


def main():
    with open(TARGET, "r", encoding="utf-8") as handle:
        text = handle.read()
    if MARK in text:
        print("fix AVX ja presente; nada a fazer")
        return 0
    count = text.count(OLD)
    if count != 1:
        sys.stderr.write("ERRO: bloco xsetbv aparece {} vezes\n".format(count))
        return 2
    text = text.replace(OLD, NEW, 1)
    with open(TARGET, "w", encoding="utf-8") as handle:
        handle.write(text)
    print("arch_system.c: xsetbv/OSXSAVE desativado (AVX off, SSE on)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())