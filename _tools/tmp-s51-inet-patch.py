#!/usr/bin/env python3
"""S51 (2026-12-25): o `inet` deixa de chamar sef_exit() no SIGTERM.

O que sobrava do S50 (laboratorio, `_tools/tmp-s50/qwin-s50/ser.txt`):

  derrubar rtl8169: service down rtl8169_0 exit=124
  mensagens depois de derrubar rtl8169:
  Dec 25 03:31:25 minix kernel: rtl8169#0: sem placa (re_seen=0) -> DL_CONF ENXIO
  Dec 25 03:31:37 minix kernel: SYSTEM: denied request 53 from 163887.

`request 53` = SYS_EXIT (`include/minix/com.h: SYS_EXIT = KERNEL_CALL + 53`).
O `derrubar_driver()` do netinit faz `service down inet` ANTES de derrubar o
driver -> o `inet` recebe SIGTERM.  O `inet` e' um servico SEF
(`net/inet/inet.c: sef_local_startup`) e NAO instala handler de sinal, logo
fica com o handler por omissao do SEF (`lib/libsys/sef_signal.c:
sef_cb_signal_handler_term` / `..._posix_default`), que em SIGTERM chama
`sef_exit(1)` -> `sys_exit()` -> o kernel NEGA (o `system.conf` do inet nao
tem EXIT) -> "Warning: system service N couldn't exit" + `for(;;) {}` a
queimar CPU na prioridade do inet ate' o RS mandar SIGKILL
(`servers/rs/request.c: r_stop_tm > 2*RS_DELTA_T -> crash_service`).

Mesma correcao dos drivers de rede (GT-S48/GT-S50): o handler so' registra e
volta; o SEF retoma o receive e o RS mata com SIGKILL ~2 s depois (sem
"denied request 53" e sem laco).

Idempotente (marca GT-S51).  Corre no WSL; depois rebuild com
`/root/obj.i386-nonpae/nbmake-i386` em /root/minix-nonpae-fix-ps2/minix/net/inet.
"""
import shutil
import sys
from pathlib import Path

MARK = "GT-S51"
INET_C = Path("/root/minix-nonpae-fix-ps2/minix/net/inet/inet.c")

PATCHES = [
    (
        "includes: <signal.h> (SIGTERM no handler)",
        "#include <fcntl.h>\n"
        "#include <unistd.h>\n",
        "#include <fcntl.h>\n"
        "#include <unistd.h>\n"
        "#include <signal.h>\t\t/* %s: SIGTERM no inet_cb_signal_handler */\n"
        % MARK,
    ),
    (
        "prototipo do handler",
        "/* SEF functions and variables. */\n"
        "static void sef_local_startup(void);\n"
        "static int sef_cb_init_fresh(int type, sef_init_info_t *info);\n",
        "/* SEF functions and variables. */\n"
        "static void sef_local_startup(void);\n"
        "static int sef_cb_init_fresh(int type, sef_init_info_t *info);\n"
        "static void inet_cb_signal_handler(int signo);\n",
    ),
    (
        "sef_local_startup: registar o handler",
        "  /* Register init callbacks. */\n"
        "  sef_setcb_init_fresh(sef_cb_init_fresh);\n"
        "  sef_setcb_init_restart(sef_cb_init_fresh);\n"
        "\n"
        "  /* No live update support for now. */\n",
        "  /* Register init callbacks. */\n"
        "  sef_setcb_init_fresh(sef_cb_init_fresh);\n"
        "  sef_setcb_init_restart(sef_cb_init_fresh);\n"
        "\n"
        "  /*\n"
        "   * %s: SIGTERM sem sef_exit().  O exit() de um servico SEF cai em\n"
        "   * sef_exit() -> sys_exit(), que o kernel NEGA (o system.conf do\n"
        "   * inet nao tem EXIT) -> \"SYSTEM: denied request 53\" +\n"
        "   * `for(;;) {}` na prioridade do inet ate' ao SIGKILL do RS.\n"
        "   * O handler por omissao do SEF era este caminho; aqui poe-se um\n"
        "   * handler que so' registra e volta (igual aos drivers, GT-S48).\n"
        "   */\n"
        "  sef_setcb_signal_handler(inet_cb_signal_handler);\n"
        "\n"
        "  /* No live update support for now. */\n" % MARK,
    ),
    (
        "funcao inet_cb_signal_handler",
        "/*===========================================================================*\n"
        " *\t\t            sef_cb_init_fresh                                *\n"
        " *===========================================================================*/\n"
        "static int sef_cb_init_fresh(int type, sef_init_info_t *info)\n",
        "/*===========================================================================*\n"
        " *\t\t           inet_cb_signal_handler                           *\n"
        " *===========================================================================*/\n"
        "static void inet_cb_signal_handler(int signo)\n"
        "{\n"
        "\t/*\n"
        "\t * %s: sem exit()/sef_exit() aqui.  O `service down inet` do\n"
        "\t * netinit manda SIGTERM; com o handler por omissao do SEF isto\n"
        "\t * acabava em sef_exit(1) -> sys_exit() NEGADO pelo kernel\n"
        "\t * (\"SYSTEM: denied request 53 from <inet>\") e num `for(;;) {}`.\n"
        "\t * Aqui so' se registra: o SEF retoma o sef_receive_status() e o\n"
        "\t * RS manda SIGKILL ~2 s depois (servers/rs/request.c:\n"
        "\t * r_stop_tm > 2*RS_DELTA_T -> crash_service).\n"
        "\t */\n"
        "\tif (signo == SIGTERM)\n"
        "\t{\n"
        "\t\tprintf(\"inet: SIGTERM (%s: sem sef_exit; o RS mata)\\n\");\n"
        "\t}\n"
        "}\n"
        "\n"
        "/*===========================================================================*\n"
        " *\t\t            sef_cb_init_fresh                                *\n"
        " *===========================================================================*/\n"
        "static int sef_cb_init_fresh(int type, sef_init_info_t *info)\n"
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
    bak = INET_C.with_suffix(INET_C.suffix + ".orig-s51")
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
