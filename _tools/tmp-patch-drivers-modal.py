#!/usr/bin/env python3
"""Modal de drivers no desktop (CTRL+ALT+U): ver e gerir os drivers.

Insere o bloco de _tools/tmp-drivers-modal-block.c antes do modal de reinicio,
liga o desenho e o teclado (a modal engole a entrada enquanto aberta).

Uso: python3 _tools/tmp-patch-drivers-modal.py <girotron_desktop.c>
"""
import sys

PATH = sys.argv[1]
EDITS = []

with open("_tools/tmp-drivers-modal-block.c", "r", encoding="utf-8") as block_file:
    BLOCK = block_file.read().rstrip("\n") + "\n"

PROTO = ("/* Prototipos: o modal usa funcoes definidas mais abaixo no ficheiro. */\n"
    "static void desktop_boot_log(const char *format, ...);\n"
    "static int open_input_devices(void);\n"
    "static void close_input_devices(void);\n\n")

EDITS.append((
    "bloco do modal de drivers",
    "static void draw_restart_modal(void)\n{\n",
    PROTO + BLOCK + "\nstatic void draw_restart_modal(void)\n{\n",
))

EDITS.append((
    "desenhar o modal de drivers",
    "    draw_cursor();\n    draw_msg_bubble();\n    draw_restart_modal();\n",
    "    draw_cursor();\n    draw_msg_bubble();\n    draw_restart_modal();\n"
    "    draw_drivers_modal();\n",
))

EDITS.append((
    "a modal de drivers engole a entrada",
    "    /* Modal de reinicio: e modal -- engole as teclas enquanto estiver aberto. */\n",
    "    /*\n"
    "     * Modal de drivers (CTRL+ALT+U): enquanto aberta engole a entrada, tal\n"
    "     * como o modal de reinicio. Fica antes dele para a modal mais recente\n"
    "     * ser a que responde.\n"
    "     */\n"
    "    if (drivers_modal_key(event))\n"
    "        return;\n"
    "    /* Modal de reinicio: e modal -- engole as teclas enquanto estiver aberto. */\n",
))

EDITS.append((
    "atalho CTRL+ALT+U",
    "        desktop_boot_log(\"CTRL+ALT+DEL: modal de reinicio aberto (10 s)\");\n"
    "        return;\n"
    "    }\n",
    "        desktop_boot_log(\"CTRL+ALT+DEL: modal de reinicio aberto (10 s)\");\n"
    "        return;\n"
    "    }\n"
    "    /*\n"
    "     * CTRL+ALT+U: modal de drivers. Existe porque a gestao dos drivers\n"
    "     * (qual HCD ficou ativo, se o teclado veio do USB ou da emulacao PS/2\n"
    "     * do BIOS) nao pode depender de reiniciar o sistema para se perceber.\n"
    "     */\n"
    "    if (event->code == INPUT_KEY_U && ctrl_down && alt_down) {\n"
    "        drivers_modal_open();\n"
    "        return;\n"
    "    }\n",
))

source = open(PATH, "r", encoding="utf-8", errors="surrogateescape").read()
for label, old, new in EDITS:
    if new in source:
        print("ja aplicado: %s" % label)
        continue
    if source.count(old) != 1:
        raise SystemExit("FALHA %s: %d ocorrencias" % (label, source.count(old)))
    source = source.replace(old, new, 1)
    print("aplicado: %s" % label)

open(PATH, "w", encoding="utf-8", errors="surrogateescape").write(source)
print("ok: %s" % PATH)
