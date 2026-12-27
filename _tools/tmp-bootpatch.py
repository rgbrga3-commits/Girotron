from pathlib import Path

STD = Path('/root/minix-src/sys/arch/i386/stand')
LIB = STD / 'lib'
BOOT = STD / 'boot'

# 1) biosnextboot.S : INT 0x18 (recuperacao da BIOS Boot Specification)
asm = (
    "/* GiroTron: INT 0x18 - vetor de recuperacao da BIOS Boot Specification.\n"
    " * Faz o BIOS tentar o PROXIMO dispositivo de arranque. */\n"
    "#include <machine/asm.h>\n"
    "\n"
    "\t.text\n"
    "ENTRY(nextboot)\n"
    "\tpusha\n"
    "\tcall\t_C_LABEL(prot_to_real)\n"
    "\t.code16\n"
    "\tint\t$0x18\n"
    "\tcalll\t_C_LABEL(real_to_prot)\n"
    "\t.code32\n"
    "\tmovl\t%ebx, 28(%esp)\n"
    "\tpopa\n"
    "\tret\n"
)
(LIB / 'biosnextboot.S').write_text(asm, encoding='ascii')

# 2) lib/Makefile : acrescentar o objeto a SRCS
mk = (LIB / 'Makefile').read_text()
if 'biosnextboot.S' not in mk:
    mk = mk.replace('girotron_keysim.S', 'girotron_keysim.S biosnextboot.S', 1)
    (LIB / 'Makefile').write_text(mk)

# 3) boot/boot2.c : comando "nextboot"
b = (BOOT / 'boot2.c').read_text()
if 'command_nextboot' not in b:
    b = b.replace(
        'void\tcommand_multiboot(char *);',
        'void\tcommand_multiboot(char *);\n'
        'void\tcommand_nextboot(char *);\n'
        'void\tnextboot(void);', 1)
    b = b.replace(
        '\t{ "multiboot",\tcommand_multiboot },',
        '\t{ "multiboot",\tcommand_multiboot },\n'
        '\t{ "nextboot",\tcommand_nextboot },', 1)
    func = (
        "/**\n"
        " * GiroTron: \"Pular boot\" - INT 0x18 (vetor de recuperacao da BIOS\n"
        " * Boot Specification). Faz o BIOS tentar o proximo dispositivo.\n"
        " */\n"
        "void\n"
        "command_nextboot(char *arg)\n"
        "{\n"
        "\tprintf(\"Pular boot: INT 0x18 (proximo dispositivo de arranque)...\\n\");\n"
        "\tnextboot();\n"
        "\tprintf(\"INT 0x18 regressou (sem proximo dispositivo de boot).\\n\");\n"
        "}\n"
        "\n"
    )
    b = b.replace('int\nparsebootfile(', func + 'int\nparsebootfile(', 1)
    (BOOT / 'boot2.c').write_text(b)

print('BOOT PATCH OK')
