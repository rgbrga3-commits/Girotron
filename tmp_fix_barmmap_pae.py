#!/usr/bin/env python3
"""Corrige o mapeamento MMIO do BAR0 sob PAE (endereco sign-extended).

Prova (serial): "VM: unauthorized mapping of 0xfffffffffebd8000" -- o BAR0
0xfebd8000 (bit 31 a 1) chegava ao VM sign-extended a 64 bits, pelo que o
map_perm_check (que autorizou 0xfebd8000) o recusava e o OHCI/xHCI nao
mapeavam a MMIO.

Correcoes:
 1. libsys/vm_map_phys.c: zero-extensao explicita do endereco (uintptr_t ->
    unsigned long -> phys_bytes).
 2. servers/vm/mmap.c: normalizacao defensiva de um endereco de 32 bits
    sign-extended (top 32 bits = 0xffffffff), seguro num guest i386.

Idempotente. Uso: python3 tmp_fix_barmmap_pae.py
"""
import sys

LIBSYS = "/root/minix-src/minix/lib/libsys/vm_map_phys.c"
MMAP = "/root/minix-src/minix/servers/vm/mmap.c"

LIBSYS_OLD = (
    "void *\n"
    "vm_map_phys(endpoint_t who, void *phaddr, size_t len)\n"
    "{\n"
    "\treturn vm_map_phys64(who, (phys_bytes) phaddr, len);\n"
    "}\n"
)
LIBSYS_NEW = (
    "void *\n"
    "vm_map_phys(endpoint_t who, void *phaddr, size_t len)\n"
    "{\n"
    "\t/*\n"
    "\t * GiroTron: zero-extensao explicita do endereco fisico. Um BAR de\n"
    "\t * MMIO com o bit 31 a 1 (ex.: 0xfebd8000) era sign-extended a 64\n"
    "\t * bits (0xfffffffffebd8000) e o VM recusava-o como nao autorizado\n"
    "\t * (o sys_privctl autorizou 0xfebd8000). Sem isto o OHCI/xHCI nao\n"
    "\t * mapeiam a MMIO e nao ha transferencia USB.\n"
    "\t */\n"
    "\treturn vm_map_phys64(who,\n"
    "\t    (phys_bytes)(unsigned long)(uintptr_t) phaddr, len);\n"
    "}\n"
)

MMAP_OLD = "\tstartaddr = m->m_lsys_vm_map_phys.phaddr;\n"
MMAP_NEW = (
    "\tstartaddr = m->m_lsys_vm_map_phys.phaddr;\n"
    "\t/*\n"
    "\t * GiroTron: normaliza um endereco fisico de 32 bits que tenha sido\n"
    "\t * sign-extended (top 32 bits a 1). Num guest i386/PAE com pouca\n"
    "\t * memoria nao existem enderecos fisicos acima de 4 GiB, por isso\n"
    "\t * descartar os bits altos a 1 e seguro e evita o falso\n"
    "\t * \"unauthorized mapping\" de um BAR MMIO (0xfebd8000).\n"
    "\t */\n"
    "\tif ((startaddr >> 32) == 0xffffffffu)\n"
    "\t\tstartaddr &= 0xffffffffull;\n"
)


def patch(path, old, new, marker):
    with open(path, "r", encoding="utf-8") as handle:
        text = handle.read()
    if marker in text:
        return "ja aplicado"
    if text.count(old) != 1:
        return "ERRO: contexto nao encontrado"
    text = text.replace(old, new, 1)
    with open(path, "w", encoding="utf-8") as handle:
        handle.write(text)
    return "corrigido"


def main():
    print("vm_map_phys.c:", patch(LIBSYS, LIBSYS_OLD, LIBSYS_NEW,
                                  "(uintptr_t) phaddr"))
    print("mmap.c:", patch(MMAP, MMAP_OLD, MMAP_NEW, "unsigned long)(uintptr_t) phaddr"))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())