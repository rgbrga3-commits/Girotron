#!/usr/bin/env python3
"""S49 (2026-12-24): dar SYS_EXIT ao `service` (parse.c) -- o nome "EXIT".

O `system_tab[]` de minix/commands/service/parse.c nao tem entrada para
SYS_EXIT (pedido 53 = KERNEL_CALL+53): um `system EXIT;` no .conf dava
"ignoring unknown call 'EXIT'" e o bit ficava a 0.  Resultado: o `exit()` /
`_exit()` / `panic()` de um servico SEF (libsys/sef.c: sef_exit ->
sys_exit) era NEGADO pelo kernel (ECALLDENIED), o sef_exit imprimia
"Warning: system service N couldn't exit" e ficava em `for(;;) { }` a
queimar CPU na prioridade do servico ate' o RS mandar SIGKILL 2 s depois
(rs/request.c: r_stop_tm > 2*RS_DELTA_T -> crash_service).

Aqui acrescenta-se a entrada que falta, a seguir a KILL:

	{ "KILL",		SYS_KILL },
	{ "EXIT",		SYS_EXIT },	/* GT-S49 */

Idempotente (marca GT-S49).  Corre no WSL:

  wsl -d GiroTronUbuntu2204 -- python3 .../_tools/tmp-s49-service-exit-patch.py
"""
import shutil
import sys
from pathlib import Path

SRC = Path("/root/minix-nonpae-fix-ps2/minix/commands/service/parse.c")
MARK = "GT-S49"
OLD = '\t{ "KILL",\t\tSYS_KILL },\n'
NEW = ('\t{ "KILL",\t\tSYS_KILL },\n'
       '\t{ "EXIT",\t\tSYS_EXIT },\t/* %s: pedido 53; sem isto o exit()\n'
       '\t\t\t\t\t * de um servico SEF e\' NEGADO (sef_exit ->\n'
       '\t\t\t\t\t * for(;;) a queimar CPU; ver libsys/sef.c) */\n' % MARK)


def main():
    if not SRC.exists():
        raise SystemExit("nao encontrei %s" % SRC)
    text = SRC.read_text()
    if MARK in text:
        print("parse.c ja' tem o %s; nada a fazer" % MARK)
        return 0
    if text.count(OLD) != 1:
        raise SystemExit("esperava 1 linha KILL em system_tab[], achei %d"
                         % text.count(OLD))
    bak = SRC.with_suffix(".c.orig-s49")
    if not bak.exists():
        shutil.copy2(SRC, bak)
        print("copia de seguranca:", bak)
    SRC.write_text(text.replace(OLD, NEW))
    print("parse.c patched OK (%d bytes)" % SRC.stat().st_size)
    return 0


if __name__ == "__main__":
    sys.exit(main())
