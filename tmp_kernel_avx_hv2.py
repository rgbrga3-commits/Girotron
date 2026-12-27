#!/usr/bin/env python3
"""Corrige o gate de hipervisor do AVX: o bit 31 e do CPUID.1:ECX.

A versao anterior testava `c & (1u<<31)` depois de `cpuid_subleaf(0x0d,...)`,
ou seja sobre o ECX da leaf 0x0D (tamanho XSAVE), nao sobre a leaf 1. Aqui o
teste passa a ser feito imediatamente apos `cpuid_subleaf(1,0,...)` (mesmo `c`),
e o teste errado mais abaixo e removido.

Idempotente. Uso: python3 tmp_kernel_avx_hv2.py
"""
import sys

TARGET = "/root/minix-src/minix/kernel/arch/i386/arch_system.c"

LEAF1 = (
    "\tcpuid_subleaf(1, 0, &a, &b, &c, &d);\n"
    "\tif ((c & (1u << 26)) == 0 || (c & (1u << 28)) == 0)\n"
    "\t\treturn 0;\n"
)
LEAF1_NEW = (
    "\tcpuid_subleaf(1, 0, &a, &b, &c, &d);\n"
    "\tif ((c & (1u << 26)) == 0 || (c & (1u << 28)) == 0)\n"
    "\t\treturn 0;\n"
    "\t/*\n"
    "\t * CPUID.1:ECX[31] == hipervisor. Sob QEMU/TCG o caminho XSAVE/AVX\n"
    "\t * trava o kernel em fpu_init(); nesse caso o AVX fica desligado e\n"
    "\t * a interface arranca. No ferro (bit a 0) o AVX fica ATIVO.\n"
    "\t */\n"
    "\tif (c & (1u << 31))\n"
    "\t\treturn 0;\n"
)

WRONG_CHECK = (
    "\tif (c & (1u << 31))\n"
    "\t\treturn 0;\n"
    "\n"
    "\tcr4 = read_cr4();\n"
)


def main():
    with open(TARGET, "r", encoding="utf-8") as handle:
        text = handle.read()

    if "CPUID.1:ECX[31] == hipervisor" in text:
        print("gate corrigido ja presente; nada a fazer")
        return 0

    if text.count(LEAF1) != 1:
        sys.stderr.write("ERRO: leaf1 nao encontrado\n")
        return 2
    text = text.replace(LEAF1, LEAF1_NEW, 1)

    if text.count(WRONG_CHECK) != 1:
        sys.stderr.write("ERRO: teste errado (c & (1<<31)) nao encontrado\n")
        return 2
    text = text.replace(
        WRONG_CHECK,
        "\tcr4 = read_cr4();\n", 1)

    with open(TARGET, "w", encoding="utf-8") as handle:
        handle.write(text)
    print("arch_system.c: gate de hipervisor movido para o CPUID leaf 1")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())