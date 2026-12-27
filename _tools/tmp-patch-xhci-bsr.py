#!/usr/bin/env python3
"""Correcoes xHCI: Address Device com BSR=0, ERSTSZ compativel, diagnostico.

Uso: python3 _tools/tmp-patch-xhci-bsr.py /root/minix-src/minix/drivers/usb/usbd/hcd/xhci/xhci.c
Idempotente: cada troca tem de aparecer exactamente uma vez (ou ja estar feita).
"""
import sys

PATH = sys.argv[1]

EDITS = []

EDITS.append((
    "declarar output_context",
    "\tuint32_t *ep0_context;\n\tuint32_t status;\n",
    "\tuint32_t *ep0_context;\n\tuint32_t *output_context;\n\tuint32_t status;\n",
))

EDITS.append((
    "Address Device com BSR=0",
    "\tif (xhci_command(controller, slot->input_physical, 0,\n"
    "\t\t\tXHCI_TRB_TYPE(XHCI_TRB_ADDRESS_DEVICE) |\n"
    "\t\t\t(slot_id << 24) | (1u << 9), NULL) != EXIT_SUCCESS) {\n",
    "\t/*\n"
    "\t * BSR (Block Set Address Request, bit 9 do control) = 0: e o\n"
    "\t * Address Device \"a serio\" -- o controlador faz o SET_ADDRESS e\n"
    "\t * arma o EP0 no endereco atribuido. Com BSR=1 o dispositivo fica no\n"
    "\t * estado Default (endereco 0) e nos FCH da AMD (0x1022:0x7814) o EP0\n"
    "\t * NAO fica armado: os TRBs de controlo entram no ring e nunca geram\n"
    "\t * evento -- \"transfer timeout slot 1 dci 1\" na sonda de 28-11-2026\n"
    "\t * 16:34, ja com o Endpoint State = Running no contexto e o EP0\n"
    "\t * dequeue pointer correcto (01297001). O Linux tambem usa BSR=0.\n"
    "\t */\n"
    "\tslot->address = slot_id;\n"
    "\tif (xhci_command(controller, slot->input_physical, 0,\n"
    "\t\t\tXHCI_TRB_TYPE(XHCI_TRB_ADDRESS_DEVICE) |\n"
    "\t\t\t(slot_id << 24), NULL) != EXIT_SUCCESS) {\n",
))

EDITS.append((
    "ERSTSZ bits 31:16 + 15:0",
    "\txhci_write(controller, controller->runtime + XHCI_RT_IR0 +\n"
    "\t\tXHCI_RT_ERSTSZ, 1);\n",
    "\t/*\n"
    "\t * ERSTSZ: o \"Event Ring Segment Table Size\" e o campo alto (bits\n"
    "\t * 31:16) do dword baixo do registo de 64 bits (xHCI 1.1, tabela\n"
    "\t * 5-42); ha controladores que leem os bits baixos. Escrito nos dois\n"
    "\t * com o mesmo valor (1 segmento), cobre as duas leituras.\n"
    "\t */\n"
    "\txhci_write(controller, controller->runtime + XHCI_RT_IR0 +\n"
    "\t\tXHCI_RT_ERSTSZ, (1u << 16) | 1u);\n",
))

EDITS.append((
    "dump do output device context",
    "\tUSB_MSG(\"xHCI: enabled slot %u for root port %u (speed ID %u)\",\n"
    "\t\tslot_id, port, speed_id);\n\treturn EXIT_SUCCESS;\n",
    "\tUSB_MSG(\"xHCI: enabled slot %u for root port %u (speed ID %u)\",\n"
    "\t\tslot_id, port, speed_id);\n"
    "\t/*\n"
    "\t * Diagnostico (imagem de diagnostico): o dump \"ep0 ctx\" acima e o\n"
    "\t * buffer de INPUT -- o que o software escreveu. Este e o OUTPUT, o\n"
    "\t * que o controlador guardou. Se o EP0 do output ficar a zero (ou o\n"
    "\t * dequeue pointer nao for o do ring) o endpoint nao foi armado e os\n"
    "\t * TRBs de controlo nunca geram evento.\n"
    "\t */\n"
    "\toutput_context = (uint32_t *)slot->output_context;\n"
    "\tUSB_MSG(\"xHCI: out slot ctx: %08x %08x %08x %08x\",\n"
    "\t\toutput_context[0], output_context[1], output_context[2],\n"
    "\t\toutput_context[3]);\n"
    "\tUSB_MSG(\"xHCI: out ep0 ctx: %08x %08x %08x %08x %08x\",\n"
    "\t\toutput_context[ctx / 4u], output_context[ctx / 4u + 1u],\n"
    "\t\toutput_context[ctx / 4u + 2u], output_context[ctx / 4u + 3u],\n"
    "\t\toutput_context[ctx / 4u + 4u]);\n"
    "\treturn EXIT_SUCCESS;\n",
))

EDITS.append((
    "estado no timeout de controlo",
    "\t\tUSB_MSG(\"xHCI: transfer timeout slot %u dci %u\",\n"
    "\t\t\tcontroller->transfer_slot, controller->transfer_dci);\n",
    "\t\tUSB_MSG(\"xHCI: transfer timeout slot %u dci %u\",\n"
    "\t\t\tcontroller->transfer_slot, controller->transfer_dci);\n"
    "\t\t/*\n"
    "\t\t * Estado no instante do timeout: PORTSC mostra se a porta caiu\n"
    "\t\t * do U0, e o EP0 dequeue do OUTPUT mostra se o controlador\n"
    "\t\t * consumiu o TRB (se avancou, executou e a resposta do\n"
    "\t\t * dispositivo e que faltou; se nao avancou, nao o leu).\n"
    "\t\t */\n"
    "\t\t{\n"
    "\t\t\tstruct xhci_slot *timeout_slot = NULL;\n"
    "\t\t\tuint32_t *timeout_output = NULL;\n"
    "\n"
    "\t\t\tif (controller->transfer_slot != 0 &&\n"
    "\t\t\t\t\tcontroller->transfer_slot <=\n"
    "\t\t\t\t\tcontroller->max_slots)\n"
    "\t\t\t\ttimeout_slot = &controller->slots[\n"
    "\t\t\t\t\tcontroller->transfer_slot];\n"
    "\t\t\tif (timeout_slot != NULL)\n"
    "\t\t\t\ttimeout_output =\n"
    "\t\t\t\t\t(uint32_t *)timeout_slot->output_context;\n"
    "\t\t\tUSB_MSG(\"xHCI: timeout state PORTSC=%08x USBSTS=%08x \"\n"
    "\t\t\t\t\"ep0 dequeue=%08x\",\n"
    "\t\t\t\tcontroller->active_port != 0 ?\n"
    "\t\t\t\txhci_read(controller, controller->operational +\n"
    "\t\t\t\t\tXHCI_OP_PORTSC(controller->active_port)) : 0u,\n"
    "\t\t\t\txhci_read(controller, controller->operational +\n"
    "\t\t\t\t\tXHCI_OP_USBSTS),\n"
    "\t\t\t\ttimeout_output != NULL ?\n"
    "\t\t\t\ttimeout_output[controller->context_size / 4u + 2u] :\n"
    "\t\t\t\t0u);\n"
    "\t\t}\n",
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