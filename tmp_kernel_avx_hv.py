#!/usr/bin/env python3
"""AVX funcional no hardware real; xsetbv so evitado sob hipervisor (QEMU).

Antes: `xsetbv` travava o kernel em fpu_init() sob QEMU TCG (provado pela sonda
PAE K:). Agora:
  - CPUID.1:ECX[31] (hipervisor) == 0  -> hardware real -> xsetbv e AVX ATIVOS;
  - hipervisor presente (QEMU/TCG)     -> nao executa xsetbv (evita o travamento);
SSE/FXSR continuam sempre ligados.

Idempotente. Uso: python3 tmp_kernel_avx_hv.py
"""
import sys

TARGET = "/root/minix-src/minix/kernel/arch/i386/arch_system.c"
MARK = "CPUID.1:ECX[31]"

OLD = (
    "\t/*\n"
    "\t * GiroTron: NAO executar OSXSAVE/xsetbv.\n"
    "\t * Sob QEMU TCG (Opteron_G5) o caminho XSAVE/AVX trava o kernel em\n"
    "\t * fpu_init() -- a sonda PAE K: parou entre \"timer ok\" e \"fpu ok\"\n"
    "\t * e com -avx a interface apareceu. O desktop nao usa AVX; fica\n"
    "\t * FXSR/SSE (ja ligado acima) e a interface aparece depois do VBE.\n"
    "\t */\n"
    "\t(void)cr4;\n"
    "\treturn 0;\n"
)

NEW = (
    "\t/*\n"
    "\t * GiroTron: manter o AVX ATIVO no hardware real e evitar o xsetbv\n"
    "\t * apenas sob hipervisor. Provado pela sonda PAE K: que o caminho\n"
    "\t * XSAVE/AVX trava o kernel em fpu_init() sob QEMU TCG (parou entre\n"
    "\t * \"timer ok\" e \"fpu ok\"; com -avx a interface apareceu). A CPUID\n"
    "\t * expoe AVX mas o TCG nao executa o xsetbv. CPUID.1:ECX[31] indica\n"
    "\t * hipervisor: nesse caso nao se executa o xsetbv; no ferro (bit a 0)\n"
    "\t * o AVX fica funcional. SSE/FXSR continuam sempre ligados acima.\n"
    "\t */\n"
    "\tif (c & (1u << 31))\n"
    "\t\treturn 0;\n"
    "\n"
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
    if MARK in text:
        print("gate de hipervisor ja presente; nada a fazer")
        return 0
    if text.count(OLD) != 1:
        sys.stderr.write("ERRO: bloco anterior nao encontrado\n")
        return 2
    text = text.replace(OLD, NEW, 1)
    with open(TARGET, "w", encoding="utf-8") as handle:
        handle.write(text)
    print("arch_system.c: AVX ativo no ferro; xsetbv evitado sob hipervisor")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())