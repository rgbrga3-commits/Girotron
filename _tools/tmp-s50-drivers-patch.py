#!/usr/bin/env python3
"""S50 (2026-12-24): SIGTERM sem `exit()` nos drivers de rede que faltavam.

O que a sonda do HP (sonda-1.md, 2026-12-24 18:46) mostrou:

  * `vigia: iter/s=20 loop_max_ms=3066 loop_lentas=6` depois do `rede`
    (em `sonda.md`, antes do `rede`: `loop_max=266`, 0 lentas);
  * `/var/log/messages` com 5 `SYSTEM: denied request 53` no espaco de
    4 minutos (18:41:43, 18:43:59, 18:44:35, 18:44:59, 18:45:05).

`request 53` = `SYS_EXIT`: o `exit()` de um servico SEF cai em
`libsys/sef.c: sef_exit()` -> `sys_exit()` que o kernel NEGA -> imprime
"Warning: system service N couldn't exit" e fica em `for(;;) {}` a queimar
CPU na prioridade do driver ate' o RS mandar SIGKILL (~2 s).

O S48 tirou o `exit()` do handler do `rtl8169`.  Faltavam os outros tres
drivers de rede que o netinit tambem sobe e derruba a cada `rede` no HP:

  drivers/net/e1000/e1000.c        sef_cb_signal_handler -> e1000_stop -> exit(EXIT_SUCCESS)
  drivers/net/rtl8139/rtl8139.c    sef_cb_signal_handler -> exit(0)
  drivers/net/virtio_net/virtio_net.c sef_cb_signal_handler -> exit(1)

Idempotente (marca GT-S50).  Corre no WSL.  Depois: rebuild com
`/root/obj.i386-nonpae/nbmake-i386` nos tres directorios.
"""
import shutil
import sys
from pathlib import Path

MARK = "GT-S50"
BASE = Path("/root/minix-nonpae-fix-ps2/minix/drivers/net")

# (ficheiro, texto antigo, texto novo, descricao)
PATCHES = [
    (
        BASE / "e1000/e1000.c",
        "    e1000_reset_hw(e);\n"
        "\n"
        "    exit(EXIT_SUCCESS);\n"
        "}\n",
        "    e1000_reset_hw(e);\n"
        "\n"
        "    /*\n"
        "     * %s: NAO chamar exit() aqui.  Este driver e' um servico SEF e o\n"
        "     * exit() cai em sef_exit() -> sys_exit(), que o kernel NEGA ->\n"
        "     * \"SYSTEM: denied request 53\" + `for(;;) {}` na prioridade do\n"
        "     * driver (2 s ate' o RS mandar SIGKILL).  O handler so' reinicia a\n"
        "     * placa e volta; o RS mata com SIGKILL (igual ao rtl8169, GT-S48).\n"
        "     */\n"
        "}\n" % MARK,
        "e1000: e1000_stop sem exit()",
    ),
    (
        BASE / "rtl8139/rtl8139.c",
        "\trep = &re_state;\n"
        "\tif (rep->re_mode == REM_ENABLED)\n"
        "\t\trl_outb(rep->re_base_port, RL_CR, 0);\n"
        "\n"
        "\texit(0);\n"
        "}\n",
        "\trep = &re_state;\n"
        "\tif (rep->re_mode == REM_ENABLED)\n"
        "\t\trl_outb(rep->re_base_port, RL_CR, 0);\n"
        "\n"
        "\t/*\n"
        "\t * %s: sem exit() no handler (ver GT-S48 no rtl8169).  O exit() de um\n"
        "\t * servico SEF e' negado pelo kernel (\"SYSTEM: denied request 53\") e o\n"
        "\t * sef_exit fica em `for(;;) {}` na prioridade do driver ate' ao\n"
        "\t * SIGKILL do RS.  O handler so' para a placa e volta.\n"
        "\t */\n"
        "}\n" % MARK,
        "rtl8139: SIGTERM sem exit()",
    ),
    (
        BASE / "virtio_net/virtio_net.c",
        "\tvirtio_free_device(net_dev);\n"
        "\tnet_dev = NULL;\n"
        "\n"
        "\texit(1);\n"
        "}\n",
        "\tvirtio_free_device(net_dev);\n"
        "\tnet_dev = NULL;\n"
        "\n"
        "\t/*\n"
        "\t * %s: sem exit() no handler (ver GT-S48 no rtl8169): o exit() de um\n"
        "\t * servico SEF e' negado (\"SYSTEM: denied request 53\") e o sef_exit\n"
        "\t * fica em `for(;;) {}` na prioridade do driver.\n"
        "\t */\n"
        "}\n" % MARK,
        "virtio_net: SIGTERM sem exit()",
    ),
]


def main():
    ok = 0
    for path, old, new, what in PATCHES:
        if not path.exists():
            print("FALTA", path)
            continue
        text = path.read_text()
        if MARK in text:
            print("ja' tem %s: %s" % (MARK, path))
            ok += 1
            continue
        n = text.count(old)
        if n != 1:
            print("%s: esperava 1 ocorrencia, achei %d" % (what, n))
            continue
        bak = path.with_suffix(path.suffix + ".orig-s50")
        if not bak.exists():
            shutil.copy2(path, bak)
            print("copia de seguranca:", bak)
        path.write_text(text.replace(old, new))
        print("OK", what, "->", path, path.stat().st_size, "bytes")
        ok += 1
    return 0 if ok == len(PATCHES) else 1


if __name__ == "__main__":
    sys.exit(main())
