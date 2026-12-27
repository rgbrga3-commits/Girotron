"""Corrige os erros de compilacao do girotron_desktop.c deixados a meio da
mudanca da sonda para binario (2026-12-18):

  * console_probe ficou com a definicao de 2 argumentos (sonda so' leitura no
    processo da interface) mas o prototipo e os dois chamadores ainda passavam
    o terceiro (`with_write`) da versao antiga;
  * o ciclo principal ainda chamava sonda_child_poll(), que deixou de existir
    quando a sonda saiu do desktop para /usr/bin/sonda.
"""
from pathlib import Path

PATH = Path(r"C:\Users\Windows\Downloads\projetos\girotron-minix\minix"
            r"\commands\girotron\girotron_desktop.c")

text = PATH.read_text(encoding="utf-8", errors="replace")
crlf = "\r\n" in text
text = text.replace("\r\n", "\n")

pairs = [
    (
        "static int console_probe(struct app_window *window, int slot, int with_write);\n",
        "static int console_probe(struct app_window *window, int slot);\n",
    ),
    (
        "        console_probe(window, slot, 0);\n",
        "        console_probe(window, slot);\n",
    ),
    (
        '''        /* Os dois relogios do ciclo: o da barra de tarefas (texto muda a cada
         * segundo) e a recolha do filho da sonda -- este nunca bloqueia (a
         * sonda faz os probes no filho justamente para isto). */
        loop_trace("taskbar_clock_tick begin");
        if (taskbar_clock_tick())
            dirty = 1;
        loop_trace("taskbar_clock_tick end");
        if (sonda_child_poll())
            dirty = 1;
''',
        '''        /* O relogio da barra de tarefas (o texto muda a cada segundo). A sonda
         * deixou de ter filho no ciclo do desktop: o comando `sonda` do console
         * lanca o binario /usr/bin/sonda e o console_poll/console_reap tratam
         * dele como de qualquer comando externo. */
        loop_trace("taskbar_clock_tick begin");
        if (taskbar_clock_tick())
            dirty = 1;
        loop_trace("taskbar_clock_tick end");
''',
    ),
]
for old, new in pairs:
    count = text.count(old)
    assert count >= 1, "nao encontrado: %r" % old[:60]
    text = text.replace(old, new)

if crlf:
    text = text.replace("\n", "\r\n")
PATH.write_text(text, encoding="utf-8", newline="")
print("desktop: console_probe (2 args) e sonda_child_poll corrigidos")