/*
 * i386 USBD setup: normal "auto" owns only xHCI. EHCI/UHCI/OHCI remain with
 * the BIOS because it may use them for PS/2 emulation; taking them is opt-in.
 *
 * The controller mask allows multiple explicitly selected families to remain
 * active for hotplug; normal auto mode never takes a BIOS-owned USB 2.0 HCD.
 *
 * The kernel parameter girotron_usb_controller=auto|xhci|ehci|uhci|ohci picks
 * the controller. "auto" (also the default when the option is absent) follows
 * the policy below; a named controller is brought up alone and the boot
 * fails when it is not present, which is what the per-controller boot entries
 * of the 15b image use to test each HCD in isolation.
 */
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include <minix/sysutil.h>

#include <ddekit/pci.h>

#include <usbd/hcd_platforms.h>
#include <usbd/usbd_common.h>
#include <usbd/usbd_interface.h>

int xhci_pci_init(void);
void xhci_pci_deinit(void);
int xhci_pci_has_devices(void);
int ehci_pci_init(void);
void ehci_pci_deinit(void);
int ehci_pci_has_devices(void);
int uhci_pci_init(void);
void uhci_pci_deinit(void);
int ohci_pci_init(void);
void ohci_pci_deinit(void);
int ohci_pci_has_devices(void);

/*
 * Controllers do "auto".
 *
 * A politica mudou em 2026-11-28, depois de a sonda do HP EliteDesk 705 G1
 * mostrar os dois xHCI sem um unico dispositivo (ccs=0) e o pendrive a viver
 * no EHCI. Agora escolhe-se o controlador que *ve* um dispositivo:
 *
 *   xhci  - sempre primeiro: nao toca na emulacao PS/2 do BIOS;
 *   ehci  - opt-in: inicializa e pode terminar a emulacao PS/2 do BIOS;
 *   uhci/ohci - opt-in: sao usados para a emulacao PS/2 em muitas maquinas.
 */
#define USBD_POLICY_ALWAYS		0	/* xHCI */
#define USBD_POLICY_LEGACY_ONLY		1	/* EHCI / UHCI / OHCI */

static const struct usbd_controller {
	const char *name;
	int (*pci_init)(void);
	void (*pci_deinit)(void);
	int (*has_devices)(void);
	int policy;
} usbd_controllers[] = {
	{ "xhci", xhci_pci_init, xhci_pci_deinit, xhci_pci_has_devices,
		USBD_POLICY_ALWAYS },
	{ "ehci", ehci_pci_init, ehci_pci_deinit, ehci_pci_has_devices,
		USBD_POLICY_LEGACY_ONLY },
	{ "uhci", uhci_pci_init, uhci_pci_deinit, NULL,
		USBD_POLICY_LEGACY_ONLY },
	{ "ohci", ohci_pci_init, ohci_pci_deinit, ohci_pci_has_devices,
		USBD_POLICY_LEGACY_ONLY },
};

/*
 * Tomar qualquer controlador USB legado pode terminar a emulacao PS/2 do BIOS.
 * Por isso o auto nunca os inicializa; EHCI/UHCI/OHCI exigem opt-in.
 */
static int
usbd_legacy_controllers_allowed(void)
{
	char value[8];

	if (env_get_param("girotron_usb_legacy", value, (int)sizeof(value)) != 0)
		return 0;
	return strcmp(value, "1") == 0 || strcmp(value, "yes") == 0 ||
		strcmp(value, "on") == 0 || strcmp(value, "true") == 0;
}

#define USBD_CONTROLLERS (sizeof(usbd_controllers) / sizeof(usbd_controllers[0]))

/*
 * Controladores ativos, um bit por indice em usbd_controllers. Ate 2026-11-28
 * era um so indice: no HP EliteDesk 705 G1 isso deixava o arranque com EHCI
 * (pendrive high-speed) sem teclado nem rato, porque os dois sao full/low-speed
 * e o EHCI entrega-os ao companheiro OHCI. Com a mascara, o EHCI e o OHCI
 * convivem no mesmo arranque.
 */
static unsigned int usbd_active_mask = 0;

/*
 * Le girotron_usb_controller.
 *
 * Devolve -1 para "auto" (parametro ausente), -2 para "off"/"none"/"0" e 0
 * quando encheu *mask. Aceita listas com "+" (por exemplo "ehci+ohci"), que e
 * como se pedem dois controladores de uma vez.
 */
static int
usbd_requested_mask(unsigned int *mask)
{
	char name[32];
	char *token;
	char *plus;
	unsigned int i;

	*mask = 0;
	if (env_get_param("girotron_usb_controller", name, (int)sizeof(name)) != 0)
		return -1;
	/*
	 * "off"/"none": nao inicializar controlador nenhum. Serve de botao de
	 * seguranca no PC real: tomar um controlador USB 2.0 (ou o xHCI que
	 * tem o teclado/rato) retira ao BIOS a emulacao PS/2 e pode deixar o
	 * desktop sem entrada. Com "off" o USB fica todo com o BIOS.
	 */
	if (strcmp(name, "off") == 0 || strcmp(name, "none") == 0 ||
			strcmp(name, "0") == 0)
		return -2;
	token = name;
	for (;;) {
		plus = strchr(token, '+');
		if (plus != NULL)
			*plus = '\0';
		for (i = 0; i < USBD_CONTROLLERS; i++)
			if (strcmp(token, usbd_controllers[i].name) == 0)
				break;
		if (i < USBD_CONTROLLERS)
			*mask |= 1u << i;
		if (plus == NULL)
			break;
		token = plus + 1;
	}
	return *mask != 0 ? 0 : -1;
}

/*
 * Inicia um controlador.
 *
 * require_devices=1 (companheiro OHCI): so conta como bom se ele vir pelo
 * menos um dispositivo agora.
 *
 * require_devices=0 (modo forcado): basta o PCI init ter corrido bem. **Um
 * controlador forcado sem dispositivos NUNCA pode fazer falhar o usbd.** A
 * sonda de 2026-11-28 22:40 mostrou o custo desse erro:
 *
 *   USBD: USBD: forced USB host controller xhci not available
 *   USBD-TRACE: USBD: no forced host controller available
 *   USBD: Initializing HCDs, failed
 *   USBD: Restarting, not implemented
 *
 * Com o usbd morto nao ha escalonador de URBs, nem devman, nem enumeracao -- o
 * rato nunca aparece, nem que seja ligado a mao, e o ficheiro de estatisticas
 * de URBs nem chega a existir. O arranque tem de ficar vivo para enumerar o
 * dispositivo quando ele aparecer.
 *
 * `devices_out` (opcional) recebe o numero de dispositivos (-1 = o controlador
 * nao sabe responder). Devolve 1 quando o controlador ficou ativo.
 */
static int
usbd_start_controller(unsigned int index, const char *suffix,
	int require_devices, int *devices_out)
{
	int devices;

	USB_MSG("Initializing PCI %s host controller%s",
		usbd_controllers[index].name, suffix);
	if (devices_out != NULL)
		*devices_out = -1;
	if (usbd_controllers[index].pci_init() != EXIT_SUCCESS)
		return 0;
	devices = (usbd_controllers[index].has_devices != NULL) ?
		usbd_controllers[index].has_devices() : -1;
	if (devices_out != NULL)
		*devices_out = devices;
	if (require_devices && devices == 0) {
		usbd_trace("USBD: controller initialized but sees no device");
		return 0;
	}
	usbd_active_mask |= 1u << index;
	return 1;
}

/*
 * Companheiro do EHCI: o OHCI da mesma dupla.
 *
 * Um teclado ou um rato USB comuns sao full/low-speed. O EHCI nao os enumera:
 * entrega as portas ao companheiro, e sem o OHCI iniciado eles nao existem para
 * ninguem. Era a razao de "pendrive no EHCI, teclado e rato ausentes" nas
 * sondas de 2026-11-28. Inicia-se o OHCI **depois** do EHCI e so se ele vir
 * dispositivos; se nao vir, desfaz-se para nao gastar uma linha de IRQ.
 */
static void
usbd_start_ehci_companion(void)
{
	unsigned int ohci = USBD_CONTROLLERS;

	/*
	 * O companheiro OHCI e o controlador que o SMM do BIOS usa para a
	 * emulacao PS/2 do teclado e do rato que o desktop le em
	 * kbdmux/mousemux. Toma-lo ACABA com essa emulacao, e como este usbd
	 * ainda nao faz transferencias nos controladores USB 2.0 (`ehci_setup_stage`
	 * diz "queue not built yet") ninguem passa a servir o teclado: o input
	 * morre 4-5 s depois de a interface aparecer e o ecra fica congelado.
	 *
	 * E a regressao descrita em _tools/resalvas-intel-amd.md, seccao 8
	 * ("NAO FAZER: tomar o EHCI/OHCI ao BIOS") e voltou a aparecer em
	 * 2026-12-02 no arranque com o menu EHCI: o auto deixava-o ao BIOS e o
	 * input sobrevivia; o caminho forcado tomava-o e matava o input.
	 *
	 * Por isso o companheiro so e tomado com girotron_usb_legacy=1 (a mesma
	 * valvula que os UHCI/OHCI ja exigem). No arranque normal o BIOS fica
	 * com ele e o input sobrevive; quem precisar de um dispositivo
	 * full/low-speed liga a valvula de proposito.
	 */
	if (!usbd_legacy_controllers_allowed()) {
		USB_MSG("USBD: EHCI companion (OHCI) left to the BIOS: it "
			"carries the PS/2 emulation of the keyboard and mouse "
			"that the desktop reads (input survives). Set "
			"girotron_usb_legacy=1 to take it anyway -- that ends "
			"the emulation and, with no USB 2.0 transfers yet, "
			"leaves the input dead");
		usbd_trace("USBD: EHCI companion OHCI left to the BIOS");
		return;
	}

	for (unsigned int i = 0; i < USBD_CONTROLLERS; i++)
		if (strcmp(usbd_controllers[i].name, "ohci") == 0) {
			ohci = i;
			break;
		}
	if (ohci == USBD_CONTROLLERS || (usbd_active_mask & (1u << ohci)) != 0)
		return;
	USB_MSG("USBD: looking for the EHCI companion (OHCI) for "
		"full/low-speed devices");
	if (usbd_start_controller(ohci, "", 1, NULL)) {
		USB_MSG("USBD: companion OHCI active: full/low-speed devices "
			"(keyboard, mouse) are now enumerated; the BIOS PS/2 "
			"emulation for them ends here");
		usbd_trace("USBD: EHCI companion OHCI active");
	} else {
		usbd_controllers[ohci].pci_deinit();
		usbd_trace("USBD: EHCI companion OHCI sees no device");
	}
}

/*
 * Inventario dos controladores USB que o usbd ve no PCI.
 *
 * Era o diagnostico que faltava no sonda.txt de 2026-11-24: com apenas
 * "no PCI class 0x0c0320 controller found" nao se sabia se a maquina nao tem
 * EHCI/OHCI nenhum (caso das maquinas AMD que so expoem xHCI) ou se existem mas
 * ficaram fora da lista. Aqui fica escrito, com o endereco PCI real e o
 * identificador vid:did, cada controlador visivel -- e quantos sao -- para o
 * painel do desktop mostrar; e a diferenca entre "nao existe" e "nao o
 * encontramos" deixa de ser adivinhacao.
 */
static void
usbd_pci_usb_inventory(void)
{
	static const char *kinds[] = { "UHCI", "OHCI", "EHCI", "xHCI" };
	struct ddekit_pci_dev *pci;
	unsigned int class_code;
	unsigned int kind;
	char *slot_name;
	int bus, slot, func;
	int nr;
	int count = 0;

	usbd_trace("USBD: inventory: before ddekit_pci_init");
	ddekit_pci_init();
	usbd_trace("USBD: inventory: after ddekit_pci_init");
	for (nr = 0; ddekit_pci_get_device(nr, &bus, &slot, &func) == 0; nr++) {
		pci = ddekit_pci_find_device(&bus, &slot, &func, NULL);
		if (pci == NULL)
			continue;
		class_code = ddekit_pci_get_dev_class(pci);
		if (((class_code >> 16) & 0xffu) != 0x0cu ||
				((class_code >> 8) & 0xffu) != 0x03u)
			continue;
		kind = (class_code & 0xffu) == 0x00u ? 0u :
			(class_code & 0xffu) == 0x10u ? 1u :
			(class_code & 0xffu) == 0x30u ? 3u : 2u;
		slot_name = ddekit_pci_get_slot_name(pci);
		USB_MSG("USBD: USB[%d] %s %s class %06x id %04x:%04x", count,
			slot_name != NULL ? slot_name : "(no slot name)",
			kinds[kind], class_code,
			(unsigned int)ddekit_pci_get_vendor(pci),
			(unsigned int)ddekit_pci_get_device_id(pci));
		count++;
	}
	if (count == 0)
		USB_MSG("USBD: no PCI USB controller is visible (check "
			"/etc/system.conf.d/usbd: pci class 0c/03/00,10,20,30)");
	else
		USB_MSG("USBD: %d PCI USB controller(s) visible", count);
}

int
usbd_init_hcd(void)
{
	char forced_name[64];
	unsigned int mask;
	unsigned int i;
	int forced;
	int legacy_skipped = 0;
	int devices;

	usbd_pci_usb_inventory();
	forced = usbd_requested_mask(&mask);
	if (forced == -2) {
		USB_MSG("USBD: USB host desligado por opcao de boot "
			"(girotron_usb_controller=off): o BIOS fica com o "
			"teclado e o rato; sem disco USB");
		usbd_trace("USBD: host controller disabled by boot option");
		return EXIT_SUCCESS;
	}
	if (forced >= 0) {
		unsigned int started = 0;
		int ehci_started = 0;

		forced_name[0] = '\0';
		(void)env_get_param("girotron_usb_controller", forced_name,
			(int)sizeof(forced_name));
		printf("USBD: host controller forced by boot option: %s\n",
			forced_name);
		usbd_trace("USBD: forced host controller selected");
		for (i = 0; i < USBD_CONTROLLERS; i++) {
			int devices = -1;

			if ((mask & (1u << i)) == 0)
				continue;
			if (usbd_controllers[i].policy != USBD_POLICY_ALWAYS) {
				usbd_trace("USBD: BIOS-owned controller forced: "
					"keyboard and mouse may stop");
				USB_MSG("USBD: WARNING: %s carries the BIOS PS/2 "
					"emulation; the desktop may lose keyboard and "
					"mouse while it is initialized",
					usbd_controllers[i].name);
			}
			/*
			 * require_devices=0: um controlador FORCADO nao pode
			 * deixar o usbd morrer por ainda nao ter dispositivo.
			 * Sem usbd nao ha URBs, nem devman, nem enumeracao --
			 * foi isso que deixou o rato ausente na sonda de 22:40.
			 */
			if (!usbd_start_controller(i, " (forced)", 0, &devices)) {
				USB_MSG("USBD: forced USB host controller %s not "
					"available", usbd_controllers[i].name);
				usbd_trace("USBD: forced host controller unavailable");
				continue;
			}
			started++;
			if (devices == 0)
				USB_MSG("USBD: %s forced and active with no "
					"device yet; it stays up so a device "
					"plugged later is enumerated. If the "
					"keyboard or the mouse are on another "
					"controller, see the USBD: USB[n] lines "
					"(ou use o menu 3 - OHCI)",
					usbd_controllers[i].name);
			else if (devices > 0)
				USB_MSG("USBD: %s active (%d device(s))",
					usbd_controllers[i].name, devices);
			if (strcmp(usbd_controllers[i].name, "ehci") == 0)
				ehci_started = 1;
		}
		if (started == 0) {
			USB_MSG("USBD: forced host controller(s) unavailable; "
				"falling back to safe auto policy");
			usbd_trace("USBD: forced controller unavailable; "
				"retrying safe auto policy");
		} else {
			/*
			 * "USB 2.0" a serio: o EHCI sozinho enumera o pendrive
			 * high-speed e deixa o teclado e o rato (full/low-speed)
			 * ao companheiro OHCI, que ninguem iniciou. Ver o
			 * comentario de usbd_start_ehci_companion().
			 */
			if (ehci_started)
				usbd_start_ehci_companion();
			usbd_trace("USBD: forced host controller(s) ready");
			return EXIT_SUCCESS;
		}
	}

	/* In normal auto mode, leave all controllers that can disturb BIOS
	 * PS/2 emulation alone. girotron_usb_legacy=1 is an explicit opt-in. */
	for (i = 0; i < USBD_CONTROLLERS; i++) {
		if ((usbd_active_mask & (1u << i)) != 0)
			continue;
		if (usbd_controllers[i].policy == USBD_POLICY_LEGACY_ONLY &&
				!usbd_legacy_controllers_allowed()) {
			if (!legacy_skipped) {
				legacy_skipped = 1;
				usbd_trace("USBD: EHCI/UHCI/OHCI left to the BIOS");
				USB_MSG("USBD: EHCI/UHCI/OHCI left to the BIOS: "
					"they "
					"carry the PS/2 emulation of the "
					"keyboard and mouse that the desktop "
					"reads. Set girotron_usb_legacy=1 (or "
					"force one of them) to take them anyway");
			}
			continue;
		}
		USB_MSG("Initializing PCI %s host controller",
			usbd_controllers[i].name);
		if (usbd_controllers[i].pci_init() != EXIT_SUCCESS) {
			continue;
		}
		/* Keep selected families for hotplug. Legacy HCDs are reached only
		 * after the explicit girotron_usb_legacy opt-in above. */
		usbd_active_mask |= 1u << i;
		devices = (usbd_controllers[i].has_devices != NULL) ?
			usbd_controllers[i].has_devices() : -1;
		if (devices != 0) {
			usbd_trace("USBD: active host controller selected");
			if (devices > 0)
				USB_MSG("USBD: active host controller: %s "
					"(%d device(s))",
					usbd_controllers[i].name, devices);
			else
				USB_MSG("USBD: active host controller: %s "
					"(device count unknown)",
					usbd_controllers[i].name);
			/*
			 * O EHCI enumera o pendrive high-speed e entrega o
			 * teclado e o rato (full/low-speed) ao OHCI companheiro.
			 * Sem o companheiro, o arranque por omissao ficaria com
			 * disco e sem entrada USB.
			 */
			if (strcmp(usbd_controllers[i].name, "ehci") == 0)
				usbd_start_ehci_companion();
			continue;
		}
		USB_MSG("USBD: %s initialized but sees no device",
			usbd_controllers[i].name);
		if (strcmp(usbd_controllers[i].name, "ehci") == 0)
			usbd_start_ehci_companion();
	}
	if (usbd_active_mask != 0) {
		USB_MSG("USBD: auto active family mask=0x%x (not an enumeration proof)",
			usbd_active_mask);
		return EXIT_SUCCESS;
	}
	usbd_trace("USBD: no safe USB host controller found");
	USB_MSG("USBD: no supported USB host controller found (input keeps "
		"working through the BIOS PS/2 emulation)");
	return EXIT_FAILURE;
}

void
usbd_deinit_hcd(void)
{
	unsigned int i;

	/*
	 * Mais do que um controlador pode estar ativo (EHCI + OHCI companheiro,
	 * ou uma lista "ehci+ohci"): desativa-se cada bit da mascara.
	 */
	for (i = 0; i < USBD_CONTROLLERS; i++) {
		if ((usbd_active_mask & (1u << i)) == 0)
			continue;
		usbd_active_mask &= ~(1u << i);
		usbd_controllers[i].pci_deinit();
	}
}
