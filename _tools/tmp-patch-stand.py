#!/usr/bin/env python3
"""Patches GiroTron nas fontes do carregador MINIX (sys/arch/i386/stand).

1. boot2.c: a marca de agua fixa "--- Welcome to MINIX 3. This is the boot
   monitor. ---" sai do arranque.
2. exec.c: cada modulo passa a escrever "Loading <path> [n/total pct%]", ou
   seja, a carga dos modulos para a memoria diz a percentagem no ecra.

Idempotente: se a marca GiroTron ja existir, nao toca.
"""
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
STAND = ROOT / "minix" / "upstream-stand"

MINIX_BANNER = (
    '#else\n'
    '\t\tprintf("\\n"\n'
    '\t\t\t"--- Welcome to MINIX 3. This is the boot monitor. ---\\n"\n'
    '\t\t\t"Memory: %d/%d k\\n",\n'
    '\t\t\tgetbasemem(), getextmem());\n'
    '#endif\n'
)

GIROTRON_BANNER = (
    '#else\n'
    '\t\t/*\n'
    '\t\t * GiroTron: a marca de agua "MINIX 3" saiu do arranque. Fica o\n'
    '\t\t * progresso real da carga: exec.c escreve "Loading <modulo>\n'
    '\t\t * [n/total pct%]" a cada modulo que entra na memoria.\n'
    '\t\t */\n'
    '\t\tprintf("\\n"\n'
    '\t\t\t"--- GiroTron 15b: modulos a entrar na memoria ---\\n"\n'
    '\t\t\t"Memoria base/extra: %d/%d k\\n"\n'
    '\t\t\t"Progresso: [n/total pct%%] por modulo\\n",\n'
    '\t\t\tgetbasemem(), getextmem());\n'
    '#endif\n'
)

COUNTERS = (
    '/*\n'
    ' * GiroTron: progresso escrito no ecra enquanto os modulos entram na\n'
    ' * memoria (o "Loading /modNN" passou a dizer n/total e a percentagem).\n'
    ' */\n'
    'static int girotron_module_total;\n'
    'static int girotron_module_done;\n'
    '\n'
)

MODULE_OPEN_ANCHOR = 'static int\nmodule_open(boot_module_t *bm, int mode, const char *kdev, bool doload)\n'

PRINT_PATH = (
    '\t\tif ((howto & AB_SILENT) == 0 && doload)\n'
    '\t\t\tprintf("Loading %s ", path);\n'
)
PRINT_PATH_NEW = (
    '\t\tif ((howto & AB_SILENT) == 0 && doload)\n'
    '\t\t\tprintf("Loading %s [%d/%d %d%%] ", path,\n'
    '\t\t\t    girotron_module_done + 1, girotron_module_total,\n'
    '\t\t\t    girotron_module_total > 0 ?\n'
    '\t\t\t    (girotron_module_done + 1) * 100 / girotron_module_total : 0);\n'
)

PRINT_RAW = (
    '\t\tif (fd != -1 && (howto & AB_SILENT) == 0 && doload)\n'
    '\t\t\tprintf("Loading %s ", bm->bm_path);\n'
)
PRINT_RAW_NEW = (
    '\t\tif (fd != -1 && (howto & AB_SILENT) == 0 && doload)\n'
    '\t\t\tprintf("Loading %s [%d/%d %d%%] ", bm->bm_path,\n'
    '\t\t\t    girotron_module_done + 1, girotron_module_total,\n'
    '\t\t\t    girotron_module_total > 0 ?\n'
    '\t\t\t    (girotron_module_done + 1) * 100 / girotron_module_total : 0);\n'
)

COUNT_ANCHOR = '\tfor (bm = boot_modules; bm; bm = bm->bm_next) {\n\t\tif (bm->bm_len == -1)\n\t\t\tcontinue;\n\t\tfd = module_open(bm, 0, kdev, true);\n'
COUNT_NEW = (
    '\t/* GiroTron: quantos modulos vao entrar, para a percentagem no ecra. */\n'
    '\tgirotron_module_total = 0;\n'
    '\tgirotron_module_done = 0;\n'
    '\tfor (bm = boot_modules; bm; bm = bm->bm_next)\n'
    '\t\tif (bm->bm_len != -1)\n'
    '\t\t\tgirotron_module_total++;\n'
    '\n'
    '\tfor (bm = boot_modules; bm; bm = bm->bm_next) {\n'
    '\t\tif (bm->bm_len == -1)\n'
    '\t\t\tcontinue;\n'
    '\t\tfd = module_open(bm, 0, kdev, true);\n'
)

DONE_ANCHOR = '\t\t\tbtinfo_modulelist->num++;\n'
DONE_NEW = '\t\t\tbtinfo_modulelist->num++;\n\t\t\tgirotron_module_done++;\n'


def patch(path, old, new, label):
    text = path.read_text(encoding="utf-8", errors="replace")
    if new in text:
        print("ja aplicado: {}".format(label))
        return
    count = text.count(old)
    if count != 1:
        raise SystemExit("{}: esperava 1 ocorrencia, encontrei {}".format(label, count))
    path.write_text(text.replace(old, new, 1), encoding="utf-8", errors="replace")
    print("aplicado: {}".format(label))


def main():
    patch(STAND / "boot" / "boot2.c", MINIX_BANNER, GIROTRON_BANNER,
          "boot2.c marca de agua MINIX 3 fora / progresso no lugar")
    exec_c = STAND / "lib" / "exec.c"
    patch(exec_c, MODULE_OPEN_ANCHOR, COUNTERS + MODULE_OPEN_ANCHOR,
          "exec.c contadores de progresso")
    patch(exec_c, PRINT_PATH, PRINT_PATH_NEW, "exec.c Loading path com %")
    patch(exec_c, PRINT_RAW, PRINT_RAW_NEW, "exec.c Loading raw com %")
    patch(exec_c, COUNT_ANCHOR, COUNT_NEW, "exec.c total de modulos")
    patch(exec_c, DONE_ANCHOR, DONE_NEW, "exec.c modulo concluido")
    print("patches GiroTron prontos em", STAND)


if __name__ == "__main__":
    main()