#!/usr/bin/env python3
"""Aplica o guard 'forced legacy controller opt-in' em usbd_i386.c.

Motivo (documentado em _tools/resalvas-intel-amd.md, secao 8): tomar um
controlador USB legado (EHCI/UHCI/OHCI) ao BIOS termina a emulacao PS/2 do
teclado/rato. O desktop GiroTron so abre com /dev/kbdmux e /dev/mousemux, que
vem do servidor input -- alimentado pelo pckbd (PS/2) e pelo usb_hid. Se o
controlador legado for tomado e o usb_hid nao entregar, o ecra fica preto.

O modo AUTO ja recusa tomar os legados (USBD_POLICY_LEGACY_ONLY) mas o caminho
FORCADO contornava essa politica. Este guard fecha essa lacuna: um legado
FORCADO so e tomado com girotron_usb_legacy=1.

Uso (a partir do host):  wsl -d GiroTronUbuntu2204 --exec python3 <este script>
"""
import sys

TARGET = ("/root/minix-src/minix/drivers/usb/usbd/base/i386/usbd_i386.c")

GUARD_MARK = "forced legacy controller left to the BIOS"

OLD = (
    "\t\t\t\tusbd_controllers[i].name);\n"
    "\t\t\t}\n"
    "\t\t\t/*\n"
    "\t\t\t * require_devices=0: um controlador FORCADO nao pode\n"
)

NEW = (
    "\t\t\t\tusbd_controllers[i].name);\n"
    "\t\t\t}\n"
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
    "\t\t\t\tusbd_trace(\"USBD: " + GUARD_MARK + "\");\n"
    "\t\t\t\tUSB_MSG(\"USBD: %s kept by the BIOS so the PS/2 \"\n"
    "\t\t\t\t\t\"emulation of the keyboard/mouse survives; \"\n"
    "\t\t\t\t\t\"set girotron_usb_legacy=1 to take it anyway\",\n"
    "\t\t\t\t\tusbd_controllers[i].name);\n"
    "\t\t\t\tcontinue;\n"
    "\t\t\t}\n"
    "\t\t\t/*\n"
    "\t\t\t * require_devices=0: um controlador FORCADO nao pode\n"
)


def main():
    with open(TARGET, "r", encoding="utf-8") as handle:
        text = handle.read()

    if GUARD_MARK in text:
        print("guard ja presente; nada a fazer")
        return 0

    count = text.count(OLD)
    if count != 1:
        sys.stderr.write(
            "ERRO: contexto esperado encontrado {} vezes (esperado 1)\n"
            .format(count))
        return 2

    text = text.replace(OLD, NEW, 1)
    with open(TARGET, "w", encoding="utf-8") as handle:
        handle.write(text)
    print("guard aplicado em {}".format(TARGET))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
