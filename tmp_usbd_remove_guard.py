#!/usr/bin/env python3
"""Remove o guard 'forced legacy opt-in' do usbd_i386.c (volta a permitir que
um controlador FORCADO seja tomado).

Motivo: o guard impedia que `girotron_usb_controller=ohci` tomasse o OHCI
(o log mostrava "ohci kept by the BIOS ...") e por isso nao havia transferencia
USB. O ecra preto que motivou o guard era, na verdade, o travamento do AVX
(`xsetbv`), ja corrigido no kernel. Sem o guard, o OHCI forçado transfere.

Aplica no ficheiro do workspace e no /root/minix-src (identicos).

Uso: python3 tmp_usbd_remove_guard.py
"""
import sys

PATH = ("/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/"
        "minix/drivers/usb/usbd/base/i386/usbd_i386.c")
WSL = "/root/minix-src/minix/drivers/usb/usbd/base/i386/usbd_i386.c"

BLOCK = (
    "\t\t\t/*\n"
    "\t\t\t * GiroTron: tomar um controlador legado (EHCI/UHCI/OHCI)\n"
    "\t\t\t * tira ao BIOS a emulacao PS/2 de que o desktop depende\n"
    "\t\t\t * (kbdmux/mousemux). Foi a regressao documentada em\n"
    "\t\t\t * _tools/resalvas-intel-amd.md, secao 8 (\"NAO FAZER:\n"
    "\t\t\t * tomar o EHCI/OHCI ao BIOS\"). Um legado so e tomado com\n"
    "\t\t\t * o opt-in explicito girotron_usb_legacy=1; sem ele,\n"
    "\t\t\t * mesmo FORCADO, fica com o BIOS e a emulacao PS/2 do\n"
    "\t\t\t * teclado/rato sobrevive (sem isto o menu 4/OHCI forcado\n"
    "\t\t\t * deixava o ecra preto por falta de mousemux).\n"
    "\t\t\t */\n"
    "\t\t\tif (usbd_controllers[i].policy != USBD_POLICY_ALWAYS &&\n"
    "\t\t\t\t\t!usbd_legacy_controllers_allowed()) {\n"
    "\t\t\t\tusbd_trace(\"USBD: forced legacy controller left to the BIOS\");\n"
    "\t\t\t\tUSB_MSG(\"USBD: %s kept by the BIOS so the PS/2 \"\n"
    "\t\t\t\t\t\"emulation of the keyboard/mouse survives; \"\n"
    "\t\t\t\t\t\"set girotron_usb_legacy=1 to take it anyway\",\n"
    "\t\t\t\t\tusbd_controllers[i].name);\n"
    "\t\t\t\tcontinue;\n"
    "\t\t\t}\n"
)


def strip(path):
    with open(path, "r", encoding="utf-8") as handle:
        text = handle.read()
    if BLOCK not in text:
        return "sem guard"
    text = text.replace(BLOCK, "", 1)
    with open(path, "w", encoding="utf-8") as handle:
        handle.write(text)
    return "guard removido"


def main():
    for path in (PATH, WSL):
        try:
            print("{}: {}".format(path, strip(path)))
        except OSError as problem:
            print("{}: ERRO {}".format(path, problem))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())