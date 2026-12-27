#!/usr/bin/env python3
"""Driver HID universal (usb_hid): teclado e rato USB de qualquer HID.

O usb_hid so aceitava interfaces que se anunciam como "boot" (subclasse 1,
protocolo 1/2) e cujo SET_PROTOCOL funcionasse. Isso deixava de fora os HID
genericos -- a maioria dos teclados e ratos de marca -- e explicava porque o
teclado/rato USB nao apareciam.

Depois deste patch:
  * aceita subclasse 0 (nenhuma) e protocolo 0 (nenhum);
  * quando o protocolo nao diz o tipo, o tipo (teclado ou rato) vem do HID
    report descriptor (Usage Page Generic Desktop + Usage 0x06/0x02), que e
    a unica descricao que todos os HID trazem;
  * SET_PROTOCOL deixa de ser obrigatorio (fica no protocolo de relatorio);
  * um relatorio maior do que o de boot e truncado em vez de matar o driver.

Uso: python3 _tools/tmp-patch-usbhid-universal.py <usb_hid.c>
"""
import sys

PATH = sys.argv[1]
EDITS = []

# --------------------------------------------------- constantes do descritor
EDITS.append((
    "constantes do report descriptor",
    "#define USB_HID_SET_PROTOCOL 0x0bu\n"
    "#define USB_HID_DESCRIPTOR_CONFIGURATION 0x02u\n"
    "#define USB_HID_PROTOCOL_BOOT 0x00u\n",
    "#define USB_HID_SET_PROTOCOL 0x0bu\n"
    "#define USB_HID_DESCRIPTOR_CONFIGURATION 0x02u\n"
    "#define USB_HID_DESCRIPTOR_REPORT 0x22u\n"
    "#define USB_HID_PROTOCOL_BOOT 0x00u\n"
    "#define USB_HID_REPORT_DESCRIPTOR_SIZE 256u\n",
))

# ------------------------------------------------- tipo pelo report descriptor
REPORT_KIND = """/*
 * Tipo de um HID que nao se anuncia como boot (teclado/rato universal).
 *
 * Le o HID report descriptor e procura o par Usage Page (Generic Desktop) com
 * Usage 0x06 (teclado) ou 0x02 (rato). E a unica descricao que todos os
 * dispositivos HID trazem, incluindo os que usam subclasse 0 e protocolo 0 --
 * por isso e ela que decide quando o protocolo nao diz nada.
 */
static enum usb_hid_kind
usb_hid_report_kind(struct ddekit_usb_dev *dev, unsigned int interface)
{
\tunsigned char descriptor[USB_HID_REPORT_DESCRIPTOR_SIZE];
\tint length;
\tunsigned int offset;
\tint generic_desktop = 0;

\tmemset(descriptor, 0, sizeof(descriptor));
\tlength = usb_hid_control_transfer(dev, 0x81u, USB_HID_GET_DESCRIPTOR,
\t\t(uint16_t)(USB_HID_DESCRIPTOR_REPORT << 8), (uint16_t)interface,
\t\tdescriptor, sizeof(descriptor));
\tif (length <= 0) {
\t\tusb_hid_log("HID report descriptor is not available");
\t\treturn USB_HID_KIND_UNKNOWN;
\t}
\tfor (offset = 0; offset < (unsigned int)length; ) {
\t\tunsigned int item = descriptor[offset];
\t\tunsigned int size = item & 0x03u;
\t\tunsigned int type = (item >> 2) & 0x03u;
\t\tunsigned int tag = (item >> 4) & 0x0fu;
\t\tunsigned long value = 0;
\t\tunsigned int byte;

\t\tif (size == 3u)
\t\t\tsize = 4u;
\t\tfor (byte = 0; byte < size; byte++) {
\t\t\tif (offset + 1u + byte >= (unsigned int)length)
\t\t\t\tbreak;
\t\t\tvalue |= (unsigned long)descriptor[offset + 1u + byte] <<
\t\t\t\t(8u * byte);
\t\t}
\t\tif (type == 0x01u && tag == 0x00u) {
\t\t\t/* Usage Page (global). */
\t\t\tgeneric_desktop = value == 0x01ul;
\t\t} else if (type == 0x02u && tag == 0x00u && generic_desktop) {
\t\t\t/* Usage (local) dentro do Generic Desktop. */
\t\t\tif (value == 0x06ul)
\t\t\t\treturn USB_HID_KIND_KEYBOARD;
\t\t\tif (value == 0x02ul)
\t\t\t\treturn USB_HID_KIND_MOUSE;
\t\t}
\t\toffset += 1u + size;
\t}
\tusb_hid_log("HID report descriptor does not name a keyboard or mouse");
\treturn USB_HID_KIND_UNKNOWN;
}

static int
usb_hid_find_endpoint(struct ddekit_usb_dev *dev, unsigned int interfaces,
\tstruct usb_hid_endpoint *endpoint)
"""

EDITS.append((
    "tipo pelo HID report descriptor",
    "static int\nusb_hid_find_endpoint(struct ddekit_usb_dev *dev, unsigned int interfaces,\n\tstruct usb_hid_endpoint *endpoint)\n",
    REPORT_KIND,
))

# ------------------------------------------- aceitar subclasse/protocolo 0
EDITS.append((
    "aceita HID generico (subclasse 0, protocolo 0)",
    "\t\t\tif (descriptor[3] == 0 &&\n"
    "\t\t\t    descriptor[5] == USB_HID_CLASS &&\n"
    "\t\t\t    descriptor[6] == USB_HID_BOOT_SUBCLASS &&\n"
    "\t\t\t    (current_protocol == USB_HID_KEYBOARD_PROTOCOL ||\n"
    "\t\t\t     current_protocol == USB_HID_MOUSE_PROTOCOL)) {\n"
    "\t\t\t\tenum usb_hid_kind candidate;\n"
    "\n"
    "\t\t\t\tcandidate = current_protocol ==\n"
    "\t\t\t\t\tUSB_HID_KEYBOARD_PROTOCOL ?\n"
    "\t\t\t\t\tUSB_HID_KIND_KEYBOARD :\n"
    "\t\t\t\t\tUSB_HID_KIND_MOUSE;\n",
    "\t\t\tif (descriptor[3] == 0 &&\n"
    "\t\t\t    descriptor[5] == USB_HID_CLASS &&\n"
    "\t\t\t    (descriptor[6] == USB_HID_BOOT_SUBCLASS ||\n"
    "\t\t\t     descriptor[6] == 0) &&\n"
    "\t\t\t    (current_protocol == USB_HID_KEYBOARD_PROTOCOL ||\n"
    "\t\t\t     current_protocol == USB_HID_MOUSE_PROTOCOL ||\n"
    "\t\t\t     current_protocol == 0)) {\n"
    "\t\t\t\tenum usb_hid_kind candidate;\n"
    "\n"
    "\t\t\t\t/*\n"
    "\t\t\t\t * O protocolo do descritor diz o tipo quando o\n"
    "\t\t\t\t * dispositivo e de boot. Quando nao diz nada\n"
    "\t\t\t\t * (protocolo 0, subclasse 0), o tipo vem do HID\n"
    "\t\t\t\t * report descriptor: e o unico sitio onde um HID\n"
    "\t\t\t\t * generico diz o que e. Assim o mesmo driver serve\n"
    "\t\t\t\t * teclados e ratos de qualquer fabricante.\n"
    "\t\t\t\t */\n"
    "\t\t\t\tif (current_protocol == USB_HID_KEYBOARD_PROTOCOL)\n"
    "\t\t\t\t\tcandidate = USB_HID_KIND_KEYBOARD;\n"
    "\t\t\t\telse if (current_protocol == USB_HID_MOUSE_PROTOCOL)\n"
    "\t\t\t\t\tcandidate = USB_HID_KIND_MOUSE;\n"
    "\t\t\t\telse\n"
    "\t\t\t\t\tcandidate = usb_hid_report_kind(dev,\n"
    "\t\t\t\t\t\tcurrent_interface);\n"
    "\t\t\t\tif (candidate == USB_HID_KIND_UNKNOWN)\n"
    "\t\t\t\t\tusb_hid_log(\"HID interface without boot \"\n"
    "\t\t\t\t\t\t\"protocol and without report kind\");\n",
))

EDITS.append((
    "validar o tipo vindo do report descriptor",
    "\t\t\t\tcurrent_valid =\n"
    "\t\t\t\t\t(state.kind == USB_HID_KIND_UNKNOWN ||\n"
    "\t\t\t\t\t state.kind == candidate) &&\n",
    "\t\t\t\tcurrent_valid =\n"
    "\t\t\t\t\tcandidate != USB_HID_KIND_UNKNOWN &&\n"
    "\t\t\t\t\t(state.kind == USB_HID_KIND_UNKNOWN ||\n"
    "\t\t\t\t\t state.kind == candidate) &&\n",
))

# ------------------------------------------------- SET_PROTOCOL opcional
EDITS.append((
    "SET_PROTOCOL deixa de ser obrigatorio",
    "\tif (usb_hid_set_protocol(dev, &endpoint) != 0)\n"
    "\t\treturn -1;\n",
    "\t/*\n"
    "\t * SET_PROTOCOL e opcional: um HID generico pode nao o aceitar e isso\n"
    "\t * nao pode deixar o teclado/rato sem driver. Fica-se no protocolo de\n"
    "\t * relatorio, que e o que esses dispositivos enviam por omissao (o\n"
    "\t * formato de boot esta nas primeiras posicoes do relatorio).\n"
    "\t */\n"
    "\tif (usb_hid_set_protocol(dev, &endpoint) != 0)\n"
    "\t\tusb_hid_log(\"SET_PROTOCOL refused; using the report protocol\");\n",
))

# ------------------------------------------------- relatorio maior: truncar
EDITS.append((
    "relatorio maior do que o de boot",
    "\t\tif (state.urb.actual_length > endpoint->report_size) {\n"
    "\t\t\tusb_hid_log(\"interrupt URB returned an oversized report\");\n"
    "\t\t\treturn -1;\n"
    "\t\t}\n",
    "\t\t/*\n"
    "\t\t * No protocolo de relatorio o relatorio pode ser maior do que o de\n"
    "\t\t * boot: usa-se a parte que corresponde ao formato de boot (que esta\n"
    "\t\t * sempre nas primeiras posicoes) em vez de matar o driver.\n"
    "\t\t */\n"
    "\t\tif (state.urb.actual_length > endpoint->report_size)\n"
    "\t\t\tusb_hid_log(\"interrupt URB returned an oversized report; \"\n"
    "\t\t\t\t\"using the boot part\");\n",
))

source = open(PATH, "r", encoding="utf-8", errors="surrogateescape").read()
# O ficheiro tem CRLF (foi editado no Windows): normaliza para LF em todo o
# ficheiro, porque o gcc e o resto da arvore MINIX usam LF.
crlf = source.count("\r\n")
source = source.replace("\r\n", "\n")
for label, old, new in EDITS:
    if new in source:
        print("ja aplicado: %s" % label)
        continue
    if source.count(old) != 1:
        raise SystemExit("FALHA %s: %d ocorrencias" % (label, source.count(old)))
    source = source.replace(old, new, 1)
    print("aplicado: %s" % label)

open(PATH, "w", encoding="utf-8", errors="surrogateescape").write(source)
print("ok: %s (CRLF convertidos: %d)" % (PATH, crlf))
