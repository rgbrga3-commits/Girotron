#!/usr/bin/env python3
"""S54E (2026-12-25): `rtl8169` de DIAGNOSTICO -- imprimir o ENDPOINT do driver
(sem redireccionar nada: o driver liga `-lminc`, que nao tem dup2/setvbuf; e o
`printf` do driver ja' chega ao /var/log/messages, como se viu no S48).

Com isto, se o `denied request 53 from <ep>` tiver o mesmo `<ep>` que esta linha
do driver, o culpado e' o driver; e se o driver fizer `panic()`, o
`lib/libsys/panic.c` imprime `rtl8169(<ep>): panic: <msg>` no mesmo sitio.

So' para imagem de ensaio (marca GT-S54E, copia .orig-s54e).  Correr no WSL:
  cd /root/minix-nonpae-fix-ps2/minix/drivers/net/rtl8169 && /root/obj.i386-nonpae/nbmake-i386
"""
import shutil
import sys
from pathlib import Path

MARK = "GT-S54E"
SRC = Path("/root/minix-nonpae-fix-ps2/minix/drivers/net/rtl8169/rtl8169.c")

PATCHES = [
    (
        "main: imprimir o endpoint do driver (sys_whoami)",
        "int main(int argc, char *argv[])\n"
        "{\n"
        "\tint r;\n"
        "\tint ipc_status;\n"
        "\n"
        "\t/* SEF local startup. */\n",
        "int main(int argc, char *argv[])\n"
        "{\n"
        "\tint r;\n"
        "\tint ipc_status;\n"
        "\n"
        "\t{\n"
        "\t\t/* %s: diagnostico -- o endpoint do driver no syslog, para\n"
        "\t\t * casar com o `denied request 53 from <ep>` do kernel. */\n"
        "\t\tendpoint_t me54;\n"
        "\t\tchar nm54[24];\n"
        "\t\tint fl54;\n"
        "\t\tme54 = NONE;\n"
        "\t\tif (sys_whoami(&me54, nm54, sizeof(nm54), &fl54) == OK)\n"
        "\t\t\tprintf(\"rtl8169: %s endpoint=%%d nome=%%s\\n\",\n"
        "\t\t\t    (int) me54, nm54);\n"
        "\t}\n"
        "\n"
        "\t/* SEF local startup. */\n" % (MARK, MARK),
    ),
]


def main():
    if not SRC.exists():
        print("FALTA", SRC)
        return 1
    text = SRC.read_text()
    if MARK in text:
        print("ja' tem %s: %s" % (MARK, SRC))
        return 0
    bak = SRC.with_suffix(SRC.suffix + ".orig-s54e")
    if not bak.exists():
        shutil.copy2(SRC, bak)
        print("copia de seguranca:", bak)
    for what, old, new in PATCHES:
        n = text.count(old)
        if n != 1:
            print("FALHA %s: esperava 1 ocorrencia, achei %d" % (what, n))
            return 1
        text = text.replace(old, new)
        print("OK", what)
    SRC.write_text(text)
    print("escrito", SRC, SRC.stat().st_size, "bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
