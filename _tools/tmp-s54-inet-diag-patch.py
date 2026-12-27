#!/usr/bin/env python3
"""S54D (2026-12-25): `inet` de DIAGNOSTICO -- o stdout/stderr do inet nao
aparece em lado nenhum (nem no /var/log/messages, nem no serial), logo os
`panic: ...` e `assertion failed ...` do inet ficam invisiveis.

Este patch (marca GT-S54D, SO' para imagem de ensaio) poe, no inicio do
`main()`, um `open("/var/run/inet-stdout.log")` + `dup2` para os descritores 1
e 2, e imprime o endpoint do proprio inet (`this_proc`, no fim do
`sef_cb_init_fresh`) -- assim ve-se se o `denied request 53` e' do inet ou nao.

Aplicar depois do GT-S54 (copia .orig-s54d), correr no WSL:
  cd /root/minix-nonpae-fix-ps2/minix/net/inet && /root/obj.i386-nonpae/nbmake-i386
"""
import shutil
import sys
from pathlib import Path

MARK = "GT-S54D"
INET_C = Path("/root/minix-nonpae-fix-ps2/minix/net/inet/inet.c")

PATCHES = [
    (
        "main: stdout/stderr -> /var/run/inet-stdout.log",
        "\tmessage mess;\n"
        "\tint ipc_status;\n"
        "\tint r;\n"
        "\n"
        "\t/* SEF local startup. */\n"
        "\tsef_local_startup();\n",
        "\tmessage mess;\n"
        "\tint ipc_status;\n"
        "\tint r;\n"
        "\n"
        "\t{\n"
        "\t\t/* %s: diagnostico -- o stdout/stderr do inet nao chega a'\n"
        "\t\t * syslog; sem isto os `panic:`/`assertion failed` do inet\n"
        "\t\t * ficam invisiveis. */\n"
        "\t\tint dfd;\n"
        "\t\tdfd = open(\"/var/run/inet-stdout.log\",\n"
        "\t\t    O_WRONLY | O_CREAT | O_APPEND, 0644);\n"
        "\t\tif (dfd >= 0) {\n"
        "\t\t\tdup2(dfd, 1);\n"
        "\t\t\tdup2(dfd, 2);\n"
        "\t\t\t/* stdout para um FICHEIRO fica com buffer cheio: sem\n"
        "\t\t\t * isto nada aparece no log (o S54D-1 mostrou-o). */\n"
        "\t\t\tsetvbuf(stdout, NULL, _IONBF, 0);\n"
        "\t\t\tsetvbuf(stderr, NULL, _IONBF, 0);\n"
        "\t\t\tprintf(\"inet: %s main() start\\n\");\n"
        "\t\t}\n"
        "\t}\n"
        "\n"
        "\t/* SEF local startup. */\n"
        "\tsef_local_startup();\n" % (MARK, MARK),
    ),
    (
        "sef_cb_init_fresh: imprimir o endpoint do inet",
        "\t/* Our new identity as a server. */\n"
        "\tthis_proc= info->endpoint;\n",
        "\t/* Our new identity as a server. */\n"
        "\tthis_proc= info->endpoint;\n"
        "\tprintf(\"inet: %s endpoint=%%d\\n\", this_proc);\t/* %s */\n"
        % (MARK, MARK),
    ),
]


def main():
    if not INET_C.exists():
        print("FALTA", INET_C)
        return 1
    text = INET_C.read_text()
    if MARK in text:
        print("ja' tem %s: %s" % (MARK, INET_C))
        return 0
    bak = INET_C.with_suffix(INET_C.suffix + ".orig-s54d")
    if not bak.exists():
        shutil.copy2(INET_C, bak)
        print("copia de seguranca:", bak)
    for what, old, new in PATCHES:
        n = text.count(old)
        if n != 1:
            print("FALHA %s: esperava 1 ocorrencia, achei %d" % (what, n))
            return 1
        text = text.replace(old, new)
        print("OK", what)
    INET_C.write_text(text)
    print("escrito", INET_C, INET_C.stat().st_size, "bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
