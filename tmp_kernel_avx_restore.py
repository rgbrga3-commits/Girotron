#!/usr/bin/env python3
"""Restaura o AVX original: enable_xsave_avx() volta a ativar o XSAVE/AVX.

Remove o gate de hipervisor e o 'AVX desativado', deixando o caminho
OSXSAVE + xsetbv original (AVX ativo em toda a parte), numa UNICA linhagem.
Idempotente.
"""
import sys

TARGET = "/root/minix-src/minix/kernel/arch/i386/arch_system.c"

GATE = (
    "\t/*\n"
    "\t * CPUID.1:ECX[31] == hipervisor. Sob QEMU/TCG o caminho XSAVE/AVX\n"
    "\t * trava o kernel em fpu_init(); nesse caso o AVX fica desligado e\n"
    "\t * a interface arranca. No ferro (bit a 0) o AVX fica ATIVO.\n"
    "\t */\n"
    "\tif (c & (1u << 31))\n"
    "\t\treturn 0;\n"
    "\n"
)

OFF_BLOCK = (
    "\t/*\n"
    "\t * GiroTron: manter o AVX ATIVO no hardware real e evitar o xsetbv\n"
    "\t * apenas sob hipervisor. Provado pela sonda PAE K: que o caminho\n"
    "\t * XSAVE/AVX trava o kernel em fpu_init() sob QEMU TCG (parou entre\n"
    "\t * \"timer ok\" e \"fpu ok\"; com -avx a interface apareceu). A CPUID\n"
    "\t * expoe AVX mas o TCG nao executa o xsetbv. CPUID.1:ECX[31] indica\n"
    "\t * hipervisor: nesse caso nao se executa o xsetbv; no ferro (bit a 0)\n"
    "\t * o AVX fica funcional. SSE/FXSR continuam sempre ligados acima.\n"
    "\t */\n"
    "\t/*\n"
    "\t * GiroTron: imagem com o AVX DESATIVADO a pedido. Nao se executa o\n"
    "\t * caminho OSXSAVE/xsetbv em CPU nenhuma; fica FXSR/SSE (ja ligado\n"
    "\t * acima) e o AVX nunca e ativado -- nem no ferro nem em emulacao.\n"
    "\t */\n"
    "\t(void)cr4;\n"
    "\treturn 0;\n"
)

ORIGINAL = (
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


def main():
    with open(TARGET, "r", encoding="utf-8") as handle:
        text = handle.read()

    changed = False
    if GATE in text:
        text = text.replace(GATE, "", 1)
        changed = True
    if OFF_BLOCK in text:
        text = text.replace(OFF_BLOCK, ORIGINAL, 1)
        changed = True

    if not changed:
        print("ja restaurado (sem gate/AVX-off); nada a fazer")
        return 0

    with open(TARGET, "w", encoding="utf-8") as handle:
        handle.write(text)
    print("arch_system.c: AVX restaurado (xsetbv original, sem gate)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())