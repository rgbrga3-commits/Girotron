/*
 * EHCI host controller for the MINIX usbd HCD interface.
 *
 * EHCI controllers are PCI class 0x0c/0x03/0x20 and expose memory mapped
 * registers through BAR0. The operational registers start at CAPLENGTH, which
 * is why every access below goes through ehci_op_*().
 *
 * Porque isto deixou de ser um esqueleto (2026-11-28)
 * ---------------------------------------------------
 * A sonda do HP EliteDesk 705 G1 mostrou os dois xHCI sem um unico dispositivo
 * (ccs=0 em todas as portas) ao mesmo tempo que o pendrive, o teclado e o rato
 * estavam nos controladores USB 2.0 (EHCI 1022:7808, OHCI 1022:7807/7809).
 * Nessa maquina o caminho xHCI nunca ve o disco: um pendrive high-speed numa
 * porta USB 2.0 e propriedade do EHCI. Este ficheiro faz agora as
 * transferencias de controlo e bulk com qTD/qHD na lista assincrona e espera
 * pela conclusao por polling (sem interrupcoes), que e o que o usb_storage
 * precisa. Os endpoints de interrupcao continuam de fora: exigem a lista
 * periodica e o input do desktop vem da emulacao PS/2 do BIOS.
 */

#include <sys/types.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <minix/const.h>
#include <minix/syslib.h>
#include <minix/sysutil.h>

#include <ddekit/pci.h>
#include <ddekit/semaphore.h>
#include <ddekit/thread.h>
#include <ddekit/usb.h>

#include <usbd/hcd_common.h>
#include <usbd/hcd_interface.h>
#include <usbd/hcd_platforms.h>
#include <usbd/usbd_common.h>

/*===========================================================================*
 *    EHCI register definitions                                              *
 *===========================================================================*/
#define EHCI_PCI_CLASS			0x0cu
#define EHCI_PCI_SUBCLASS		0x03u
#define EHCI_PCI_PROGIF			0x20u
#define EHCI_PCI_BAR			0

/* Capability registers (offset from BAR0). */
#define EHCI_CAP_CAPLENGTH		0x00
#define EHCI_CAP_HCSPARAMS		0x04
#define EHCI_CAP_HCCPARAMS		0x08

/* Operational registers (offset from BAR0 + CAPLENGTH). */
#define EHCI_OP_USBCMD			0x00
#define EHCI_OP_USBSTS			0x04
#define EHCI_OP_USBINTR			0x08
#define EHCI_OP_FRINDEX			0x0c
#define EHCI_OP_CTRLDSSEGMENT		0x10
#define EHCI_OP_PERIODICLISTBASE	0x14
#define EHCI_OP_ASYNCLISTADDR		0x18
#define EHCI_OP_CONFIGFLAG		0x40
#define EHCI_OP_PORTSC(port)		(0x44u + 4u * ((port) - 1u))

#define EHCI_CMD_RS			(1u << 0)
#define EHCI_CMD_HCRESET		(1u << 1)
#define EHCI_CMD_PSE			(1u << 4)
#define EHCI_CMD_ASE			(1u << 5)

#define EHCI_STS_UI			(1u << 0)
#define EHCI_STS_UE			(1u << 1)
#define EHCI_STS_PCD			(1u << 2)
#define EHCI_STS_FLR			(1u << 3)
#define EHCI_STS_HSE			(1u << 4)
#define EHCI_STS_IAA			(1u << 5)
#define EHCI_STS_HCH			(1u << 12)
#define EHCI_STS_CLEAR			(EHCI_STS_UI | EHCI_STS_UE | \
					EHCI_STS_PCD | EHCI_STS_FLR | \
					EHCI_STS_HSE | EHCI_STS_IAA)

#define EHCI_CFG_CF			(1u << 0)

#define EHCI_PORT_CCS			(1u << 0)
#define EHCI_PORT_CSC			(1u << 1)
#define EHCI_PORT_PE			(1u << 2)
#define EHCI_PORT_PEC			(1u << 3)
#define EHCI_PORT_OCA			(1u << 4)
#define EHCI_PORT_OCC			(1u << 5)
#define EHCI_PORT_FPR			(1u << 6)
#define EHCI_PORT_SUSP			(1u << 7)
#define EHCI_PORT_PR			(1u << 8)
#define EHCI_PORT_LINE			(3u << 10)
#define EHCI_PORT_PP			(1u << 12)
#define EHCI_PORT_PO			(1u << 13)
#define EHCI_PORT_PIC			(3u << 14)
#define EHCI_PORT_PTC			(0xfu << 16)
#define EHCI_PORT_WK			(0x7fu << 20)
#define EHCI_PORT_PSPD_MASK		(3u << 26)
#define EHCI_PORT_PSPD_HIGH		(2u << 26)
/* Bits RWC: escrever 1 limpa; os restantes bits RO sao ignorados na escrita. */
#define EHCI_PORT_CLEAR			(EHCI_PORT_CSC | EHCI_PORT_PEC | \
					EHCI_PORT_OCC)
/* Bits RW que se preservam quando se escreve PORTSC. */
#define EHCI_PORT_KEEP			(EHCI_PORT_PP | EHCI_PORT_PIC | \
					EHCI_PORT_PTC | EHCI_PORT_WK | \
					EHCI_PORT_SUSP | EHCI_PORT_FPR | \
					EHCI_PORT_PE | EHCI_PORT_PO | EHCI_PORT_PR)

#define EHCI_HCS_N_PORTS(x)		((x) & 0x0fu)
#define EHCI_HCS_PPC(x)			(((x) >> 4) & 0x01u)
#define EHCI_HCC_EECP(x)		(((x) >> 8) & 0xffu)
#define EHCI_HCC_AC64(x)		((x) & 0x01u)

/* Legacy support extended capability. */
#define EHCI_EECP_ID_LEGACY		1u
#define EHCI_LEGSUP_BIOS_OWNED		(1u << 16)
#define EHCI_LEGSUP_OS_OWNED		(1u << 24)
#define EHCI_LEGCTLSTS_DISABLE_SMI	((0x1fu << 16) | (0x0fu << 28))

/* qTD token. */
#define EHCI_QTD_DTOGGLE		(1u << 31)
#define EHCI_QTD_TBYTES_MASK		0x7fff0000u
#define EHCI_QTD_TBYTES_SHIFT		16
#define EHCI_QTD_IOC			(1u << 15)
#define EHCI_QTD_CPAGE_MASK		0x00007000u
#define EHCI_QTD_CERR_MASK		0x00000c00u
#define EHCI_QTD_PID_MASK		0x00000300u
#define EHCI_QTD_PID_SHIFT		8
#define EHCI_QTD_ACTIVE			(1u << 7)
#define EHCI_QTD_HALTED			(1u << 6)
#define EHCI_QTD_DBERR			(1u << 5)
#define EHCI_QTD_BABBLE			(1u << 4)
#define EHCI_QTD_XACTERR		(1u << 3)
#define EHCI_QTD_MISSED			(1u << 2)
#define EHCI_QTD_SPLIT			(1u << 1)
#define EHCI_QTD_PING			(1u << 0)
#define EHCI_QTD_ERROR			(EHCI_QTD_HALTED | EHCI_QTD_DBERR | \
					EHCI_QTD_BABBLE | EHCI_QTD_XACTERR)

#define EHCI_PID_OUT			0u
#define EHCI_PID_IN			1u
#define EHCI_PID_SETUP			2u

/* Queue head endpoint characteristics. */
#define EHCI_QH_RL_MASK			0xf0000000u
#define EHCI_QH_C			(1u << 27)
#define EHCI_QH_MPLEN_MASK		0x07ff0000u
#define EHCI_QH_H			(1u << 15)
#define EHCI_QH_DTC			(1u << 14)
#define EHCI_QH_EPS_MASK		0x00003000u
#define EHCI_QH_EP_MASK			0x00000f00u
#define EHCI_QH_DEVADDR_MASK		0x0000007fu

/* Link pointer: bits 4:1 = tipo (1 = queue head), bit 0 = terminar. */
#define EHCI_LINK_QH			(1u << 1)
#define EHCI_LINK_TERMINATE		1u

/*===========================================================================*
 *    Controller state                                                       *
 *===========================================================================*/
#define EHCI_MAX_PORTS			15u

/*
 * Estruturas de hardware: 32 bytes (qTD) e 48 bytes (qHD) num controlador de
 * 32 bits, 52/68 num de 64 bits (os 5 ponteiros passam a ter a parte alta numa
 * segunda fila de 5 palavras, como no Apendice B da especificacao). O mesmo
 * arranjo serve os dois: os cinco primeiros sitios sao os ponteiros baixos e
 * os cinco seguintes a parte alta (zero: o MINIX i386 nao endereca acima de
 * 4 GiB). O passo de cada estrutura e 64 bytes (qTD) e 128 bytes (qHD), o que
 * satisfaz tambem os alinhamentos de 64 bytes exigidos pelo modo de 64 bits.
 */
struct ehci_qtd {
	volatile uint32_t next;
	volatile uint32_t alt_next;
	volatile uint32_t token;
	volatile uint32_t buffer[10];
	uint32_t padding[3];
} __attribute__((aligned(64)));

struct ehci_qh {
	volatile uint32_t next;
	volatile uint32_t epchar;
	volatile uint32_t epcap;
	volatile uint32_t current_qtd;
	volatile uint32_t next_qtd;
	volatile uint32_t alt_next_qtd;
	volatile uint32_t token;
	volatile uint32_t buffer[10];
	uint32_t padding[15];
} __attribute__((aligned(128)));

/*
 * Quatro qTD bastam: as transferencias sao serializadas pelo device_lock do
 * HCD (um dispositivo de cada vez) e cada transferencia usa no maximo tres
 * (setup, dados, estado).
 */
#define EHCI_QTD_SETUP			0u
#define EHCI_QTD_DATA			1u
#define EHCI_QTD_STATUS			2u
#define EHCI_QTD_BULK			3u
#define EHCI_QTD_INT			4u
#define EHCI_QTD_COUNT			5u
#define EHCI_QH_COUNT			8u
#define EHCI_SETUP_BYTES		64u
#define EHCI_DESCRIPTOR_BYTES		4096u
#define EHCI_DATA_BYTES			65536u
#define EHCI_TIMEOUT_MS			3000u
/*
 * Um endpoint de interrupcao passa a maior parte do tempo a NAKar (o rato so
 * responde quando se mexe). 30 ms (era 250) e o tecto: o URB volta depressa ao
 * usb_hid, que o rearma, e deixa de segurar o controlador (partilhado com o
 * disco) durante um quarto de segundo. O chao do bInterval e aplicado em
 * ehci_submit_bulk().
 */
#define EHCI_INT_TIMEOUT_MS		30u
#define EHCI_RESET_TIMEOUT_MS		100u
#define EHCI_PORT_RESET_MS		60u
#define EHCI_PORT_SETTLE_MS		100u

enum {
	EHCI_DATA_NONE = 0,
	EHCI_DATA_CONTROL_IN,
	EHCI_DATA_BULK_IN
};

enum {
	EHCI_CODE_ERROR = 0,
	EHCI_CODE_OK = 1
};

/* Software state of each queue head (the hardware struct has no spare room). */
struct ehci_endpoint {
	int used;
	hcd_device_state *owner;
	unsigned int endpoint;
	unsigned int address;
	unsigned int max_packet;
	hcd_speed speed;
	int control;
};

struct ehci_descriptors {
	struct ehci_qh qh[EHCI_QH_COUNT];
	struct ehci_qtd qtd[EHCI_QTD_COUNT];
	unsigned char setup[EHCI_SETUP_BYTES];
};

struct ehci_controller {
	struct ddekit_pci_dev *pci;
	int pci_enabled;
	hcd_addr bar;
	unsigned long bar_size;
	void *registers;
	unsigned long registers_length;
	unsigned int operational;

	int running;
	volatile int stopping;
	ddekit_thread_t *port_worker;
	hcd_lock *device_lock;
	hcd_driver_state driver;

	unsigned int root_ports;
	unsigned int connected_ports;
	int port_power_control;

	struct ehci_descriptors *descriptors;
	hcd_addr descriptors_physical;
	void *data_memory;
	hcd_addr data_physical;
	hcd_addr setup_physical;

	struct ehci_endpoint endpoint[EHCI_QH_COUNT];
	unsigned int next_qh;

	int port_connected[EHCI_MAX_PORTS];
	int port_companion_reported[EHCI_MAX_PORTS];

	unsigned int active_endpoint;
	unsigned int last_mode;
	unsigned int last_code;
	unsigned int last_actual;
	unsigned int control_actual;
	unsigned int control_offset;
	hcd_device_state *active_device;
};

static struct ehci_controller ehci;

extern ddekit_usb_connect_cb connect_cb;

/*
 * Rasto que chega a /var/run/girotron-hdc.log e ao serial (usbd_trace). As
 * mensagens USB_MSG so ficam no registo do painel; no QEMU e no PC real sem
 * porta serie e este o unico canal que se consegue ler de fora.
 */
static void
ehci_trace(const char *text, unsigned int first, unsigned int second)
{
	char line[96];

	if (snprintf(line, sizeof(line), "%s %u/%u", text, first, second) > 0)
		usbd_trace(line);
}

/*===========================================================================*
 *    Register access (memory mapped)                                        *
 *===========================================================================*/
static uint32_t
ehci_cap_read(struct ehci_controller *controller, unsigned int offset)
{
	return (uint32_t)HCD_RD4(controller->registers, offset);
}

static uint32_t
ehci_op_read(struct ehci_controller *controller, unsigned int offset)
{
	return (uint32_t)HCD_RD4(controller->registers,
		controller->operational + offset);
}

static void
ehci_op_write(struct ehci_controller *controller, unsigned int offset,
	uint32_t value)
{
	HCD_WR4(controller->registers, controller->operational + offset, value);
}

/* Escreve PORTSC preservando os bits RW e acrescentando os pedidos em 'set'. */
static void
ehci_port_write(struct ehci_controller *controller, unsigned int port,
	uint32_t status, uint32_t set)
{
	ehci_op_write(controller, EHCI_OP_PORTSC(port),
		(status & EHCI_PORT_KEEP) | set);
}

static void
ehci_port_ack(struct ehci_controller *controller, unsigned int port,
	uint32_t status)
{
	if (status & EHCI_PORT_CLEAR)
		ehci_port_write(controller, port, status,
			status & EHCI_PORT_CLEAR);
}

/*===========================================================================*
 *    Descriptor helpers                                                     *
 *===========================================================================*/
static struct ehci_qh *
ehci_qh_at(struct ehci_controller *controller, unsigned int index)
{
	return &controller->descriptors->qh[index];
}

static hcd_addr
ehci_qh_physical(struct ehci_controller *controller, unsigned int index)
{
	return controller->descriptors_physical +
		(hcd_addr)index * sizeof(struct ehci_qh);
}

static struct ehci_qtd *
ehci_qtd_at(struct ehci_controller *controller, unsigned int index)
{
	return &controller->descriptors->qtd[index];
}

static hcd_addr
ehci_qtd_physical(struct ehci_controller *controller, unsigned int index)
{
	return controller->descriptors_physical +
		(hcd_addr)EHCI_QH_COUNT * sizeof(struct ehci_qh) +
		(hcd_addr)index * sizeof(struct ehci_qtd);
}

/*
 * Os cinco ponteiros de pagina do qTD. O primeiro leva o endereco completo
 * (os bits 11:0 sao o offset dentro da pagina); os seguintes sao as paginas
 * alinhadas a seguir. Mascarar o offset do primeiro -- como se fazia aqui --
 * fazia o controlador ler o setup e os dados no inicio da pagina errada.
 */
static void
ehci_qtd_buffers(struct ehci_qtd *qtd, hcd_addr address)
{
	unsigned int page;
	hcd_addr base;
	uint64_t wide;

	base = address & ~(hcd_addr)0xfffu;
	wide = (uint64_t)address;
	qtd->buffer[0] = (uint32_t)wide;
	qtd->buffer[5] = (uint32_t)(wide >> 32);
	for (page = 1; page < 5u; page++) {
		wide = (uint64_t)(base + (hcd_addr)page * 4096u);
		qtd->buffer[page] = (uint32_t)wide;
		qtd->buffer[page + 5] = (uint32_t)(wide >> 32);
	}
}

static uint32_t
ehci_qtd_token(unsigned int pid, unsigned int bytes, int toggle, int ioc)
{
	uint32_t token;

	/* C_ERR = 3: tres tentativas antes de parar a transferencia. */
	token = ((uint32_t)(bytes & 0x7fffu) << EHCI_QTD_TBYTES_SHIFT) |
		(3u << 10) |
		((uint32_t)(pid & 3u) << EHCI_QTD_PID_SHIFT) |
		EHCI_QTD_ACTIVE;
	if (toggle)
		token |= EHCI_QTD_DTOGGLE;
	if (ioc)
		token |= EHCI_QTD_IOC;
	return token;
}

static void
ehci_qtd_setup(struct ehci_qtd *qtd, unsigned int pid, unsigned int bytes,
	int toggle, hcd_addr buffer, int ioc)
{
	qtd->next = EHCI_LINK_TERMINATE;
	qtd->alt_next = EHCI_LINK_TERMINATE;
	qtd->token = ehci_qtd_token(pid, bytes, toggle, ioc);
	ehci_qtd_buffers(qtd, buffer);
}

/*===========================================================================*
 *    Queue head pool                                                        *
 *===========================================================================*/
static void
ehci_qh_program(struct ehci_controller *controller, unsigned int slot,
	unsigned int endpoint, unsigned int address, hcd_speed speed,
	unsigned int max_packet, int control)
{
	struct ehci_qh *qh;
	struct ehci_endpoint *state;
	uint32_t epchar;
	unsigned int eps;

	qh = ehci_qh_at(controller, slot);
	state = &controller->endpoint[slot];
	eps = (speed == HCD_SPEED_HIGH) ? 2u :
		((speed == HCD_SPEED_LOW) ? 1u : 0u);
	epchar = (uint32_t)(address & 0x7fu) |
		((uint32_t)(endpoint & 0xfu) << 8) |
		((uint32_t)eps << 12) |
		(((uint32_t)max_packet & 0x7ffu) << 16);
	if (slot == 0u)
		epchar |= EHCI_QH_H;	/* cabeca da lista assincrona */
	if (control)
		epchar |= EHCI_QH_C;	/* endpoint de controlo (EP0) */
	else
		epchar |= EHCI_QH_DTC;	/* o controlador gere o data toggle */
	qh->epchar = epchar;
	qh->epcap = 0;
	qh->current_qtd = 0;
	qh->next_qtd = EHCI_LINK_TERMINATE;
	qh->alt_next_qtd = EHCI_LINK_TERMINATE;
	qh->token = 0;			/* toggle volta a DATA0 */
	memset((void *)qh->buffer, 0, sizeof(qh->buffer));
	__sync_synchronize();

	state->used = 1;
	state->owner = controller->active_device;
	state->endpoint = endpoint;
	state->address = address;
	state->max_packet = max_packet;
	state->speed = speed;
	state->control = control;
}

/*
 * Devolve o qh do pipe (dispositivo, endpoint). Reutilizar o mesmo qh mantem o
 * data toggle que o controlador la guarda; reprograma-lo (endereco, velocidade
 * ou max packet diferentes) repoe o toggle em DATA0, que e o estado de um
 * endpoint acabado de enumerar.
 */
static struct ehci_qh *
ehci_qh_get(struct ehci_controller *controller, unsigned int endpoint,
	unsigned int address, hcd_speed speed, unsigned int max_packet,
	int control)
{
	struct ehci_endpoint *state;
	struct ehci_qh *qh;
	unsigned int index;
	unsigned int slot;

	slot = EHCI_QH_COUNT;
	for (index = 0; index < EHCI_QH_COUNT; index++) {
		state = &controller->endpoint[index];
		if (state->used && state->owner == controller->active_device &&
			state->endpoint == endpoint &&
			state->control == control) {
			slot = index;
			break;
		}
		if (!state->used && slot == EHCI_QH_COUNT)
			slot = index;
	}
	if (slot == EHCI_QH_COUNT) {
		slot = controller->next_qh % EHCI_QH_COUNT;
		controller->next_qh++;
		USB_MSG("EHCI: no free queue head; reusing %u", slot);
	}
	state = &controller->endpoint[slot];
	if (!state->used || state->owner != controller->active_device ||
		state->address != address || state->endpoint != endpoint ||
		state->max_packet != max_packet || state->speed != speed ||
		state->control != control)
		ehci_qh_program(controller, slot, endpoint, address, speed,
			max_packet, control);
	qh = ehci_qh_at(controller, slot);
	return qh;
}

/* Lista assincrona: todos os qh encadeados em anel, so o primeiro com H=1. */
static int
ehci_async_init(struct ehci_controller *controller)
{
	struct ehci_qh *qh;
	unsigned int index;

	for (index = 0; index < EHCI_QH_COUNT; index++) {
		unsigned int next = (index + 1u) % EHCI_QH_COUNT;

		qh = ehci_qh_at(controller, index);
		memset(qh, 0, sizeof(*qh));
		qh->next = (uint32_t)(ehci_qh_physical(controller, next) |
			EHCI_LINK_QH);
		qh->epchar = (index == 0u) ? EHCI_QH_H : 0;
		qh->next_qtd = EHCI_LINK_TERMINATE;
		qh->alt_next_qtd = EHCI_LINK_TERMINATE;
	}
	__sync_synchronize();
	ehci_op_write(controller, EHCI_OP_ASYNCLISTADDR,
		(uint32_t)ehci_qh_physical(controller, 0));
	return EXIT_SUCCESS;
}

/*===========================================================================*
 *    Controller bring-up                                                    *
 *===========================================================================*/
static int
ehci_controller_reset(struct ehci_controller *controller)
{
	unsigned int wait;
	uint32_t status;

	/* Parar e repor o controlador. */
	ehci_op_write(controller, EHCI_OP_USBCMD, 0);
	for (wait = 0; wait < EHCI_RESET_TIMEOUT_MS; wait++) {
		if (ehci_op_read(controller, EHCI_OP_USBSTS) & EHCI_STS_HCH)
			break;
		ddekit_thread_msleep(1);
	}
	ehci_op_write(controller, EHCI_OP_USBCMD, EHCI_CMD_HCRESET);
	for (wait = 0; wait < EHCI_RESET_TIMEOUT_MS; wait++) {
		if ((ehci_op_read(controller, EHCI_OP_USBCMD) &
				EHCI_CMD_HCRESET) == 0)
			break;
		ddekit_thread_msleep(1);
	}
	if (wait == EHCI_RESET_TIMEOUT_MS) {
		USB_MSG("EHCI: host controller reset timed out");
		return EXIT_FAILURE;
	}
	ehci_op_write(controller, EHCI_OP_USBINTR, 0);
	status = ehci_op_read(controller, EHCI_OP_USBSTS);
	ehci_op_write(controller, EHCI_OP_USBSTS, status & EHCI_STS_CLEAR);
	ehci_op_write(controller, EHCI_OP_FRINDEX, 0);
	ehci_op_write(controller, EHCI_OP_CTRLDSSEGMENT, 0);
	ehci_op_write(controller, EHCI_OP_PERIODICLISTBASE, 0);
	ehci_op_write(controller, EHCI_OP_ASYNCLISTADDR, 0);
	/* Tomar posse das portas: sem CONFIGFLAG o EHCI nao as roteia para si. */
	ehci_op_write(controller, EHCI_OP_CONFIGFLAG, EHCI_CFG_CF);
	usbd_trace("EHCI: host controller reset");
	return EXIT_SUCCESS;
}

/*===========================================================================*
 *    Root ports                                                            *
 *===========================================================================*/
static void
ehci_port_power(struct ehci_controller *controller)
{
	unsigned int port;
	uint32_t status;

	for (port = 1; port <= controller->root_ports; port++) {
		status = ehci_op_read(controller, EHCI_OP_PORTSC(port));
		ehci_port_ack(controller, port, status);
		if ((status & EHCI_PORT_PP) == 0) {
			ehci_port_write(controller, port, status, EHCI_PORT_PP);
			USB_MSG("EHCI: root port %u powered", port);
		}
	}
}

static unsigned int
ehci_port_for_device(struct ehci_controller *controller,
	hcd_device_state *device)
{
	unsigned int index;

	if (device == NULL)
		return 0;
	for (index = 0; index < controller->root_ports; index++) {
		if (controller->driver.port_device[index] == device)
			return index + 1u;
	}
	return 0;
}

/*
 * Varrimento de uma porta. Um dispositivo high-speed fica com o EHCI (PO=0);
 * um de velocidade baixa ou completa e entregue ao controlador companheiro
 * (PO=1), que e quem serve a emulacao PS/2 do BIOS -- por isso nao se mexe.
 */
static void
ehci_scan_port(struct ehci_controller *controller, unsigned int port)
{
	hcd_device_state *device;
	unsigned int index;
	uint32_t status;

	if (port == 0 || port > controller->root_ports ||
			port > EHCI_MAX_PORTS)
		return;
	index = port - 1u;
	status = ehci_op_read(controller, EHCI_OP_PORTSC(port));
	ehci_port_ack(controller, port, status);

	if ((status & EHCI_PORT_PP) == 0) {
		ehci_port_write(controller, port, status, EHCI_PORT_PP);
		return;
	}

	if (status & EHCI_PORT_CCS) {
		if (status & EHCI_PORT_PO) {
			if (!controller->port_companion_reported[index]) {
				controller->port_companion_reported[index] = 1;
				USB_MSG("EHCI: root port %u is owned by the "
					"companion controller (full/low "
					"speed); left to the BIOS", port);
			}
			return;
		}
		if (controller->port_connected[index])
			return;
		controller->port_connected[index] = 1;
		controller->port_companion_reported[index] = 0;
		hcd_update_port(&controller->driver, (hcd_reg1)index,
			HCD_EVENT_CONNECTED);
		device = controller->driver.port_device[index];
		USB_MSG("EHCI: root port %u connected (status 0x%08x)",
			port, status);
		usbd_trace("EHCI: root port connected");
		hcd_handle_event(device, HCD_EVENT_CONNECTED, HCD_UNUSED_VAL);
		return;
	}

	if (!controller->port_connected[index])
		return;
	controller->port_connected[index] = 0;
	controller->port_companion_reported[index] = 0;
	device = controller->driver.port_device[index];
	if (device != NULL) {
		if (controller->active_device == device)
			controller->active_device = NULL;
		usbd_trace("EHCI: port status change with device detached");
		hcd_handle_event(device, HCD_EVENT_DISCONNECTED, HCD_UNUSED_VAL);
		hcd_update_port(&controller->driver, (hcd_reg1)index,
			HCD_EVENT_DISCONNECTED);
	}
	USB_MSG("EHCI: root port %u disconnected", port);
}

static unsigned int
ehci_scan_ports(struct ehci_controller *controller)
{
	unsigned int port;
	unsigned int connected;
	uint32_t status;

	connected = 0;
	for (port = 1; port <= controller->root_ports; port++) {
		status = ehci_op_read(controller, EHCI_OP_PORTSC(port));
		USB_MSG("EHCI: port %u PORTSC=0x%08x pp=%u ccs=%u ped=%u "
			"po=%u speed=%u", port, status,
			(status & EHCI_PORT_PP) ? 1u : 0u,
			(status & EHCI_PORT_CCS) ? 1u : 0u,
			(status & EHCI_PORT_PE) ? 1u : 0u,
			(status & EHCI_PORT_PO) ? 1u : 0u,
			(unsigned int)((status & EHCI_PORT_PSPD_MASK) >> 26));
		if ((status & EHCI_PORT_CCS) && (status & EHCI_PORT_PO) == 0)
			connected++;
	}
	controller->connected_ports = connected;
	/*
	 * So se conta e regista agora: quem cria as threads dos dispositivos e
	 * ehci_scan_port(), a partir da thread das portas, depois de o usbd ter
	 * registado os callbacks (connect_cb) -- criar dispositivos aqui punha a
	 * enumeracao a correr antes de o servidor de URBs existir.
	 */
	ehci_trace("EHCI: ports/devices", controller->root_ports, connected);
	USB_MSG("EHCI: controller ready, %u root port(s), %u with a "
		"high-speed device", controller->root_ports, connected);
	usbd_trace("EHCI: controller ready for transfers");
	return connected;
}

static void
ehci_port_worker(void *argument)
{
	struct ehci_controller *controller = argument;
	unsigned int port;

	while (!controller->stopping) {
		if (connect_cb != NULL) {
			for (port = 1; port <= controller->root_ports; port++)
				ehci_scan_port(controller, port);
		}
		ddekit_thread_msleep(50);
	}
	ddekit_thread_exit();
}

/*===========================================================================*
 *    Transfers                                                              *
 *===========================================================================*/
/*
 * Espera pela conclusao do ultimo qTD da cadeia.
 *
 * A lista assincrona e processada a cada microframe num controlador
 * high-speed, mas o MINIX nao nos entrega interrupcoes: o estado do qTD e
 * relido em ciclo. Antes de arrancar, o token do qh e limpo de Active/Halted
 * preservando o DTOGGLE que o controlador la guarda (e o que a especificacao
 * manda para DTC=1 -- ver qh_update() do Linux, com a mesma mascara).
 */
static int
ehci_run(struct ehci_controller *controller, struct ehci_qh *qh,
	struct ehci_qtd *last, unsigned int requested, unsigned int *actual,
	unsigned int timeout_ms, int quiet)
{
	clock_t start_tick;
	clock_t now_tick;
	uint64_t timeout_ticks;
	int timed_out;
	uint32_t token;
	unsigned int spins;

	(void)controller;
	qh->alt_next_qtd = EHCI_LINK_TERMINATE;
	qh->token &= (EHCI_QTD_DTOGGLE | EHCI_QTD_PING);
	__sync_synchronize();

	/*
	 * Espera com cedencia de processador e, a partir de umas voltas, com
	 * SONO (correcao 2026-11-29).
	 *
	 * A versao anterior cedia sempre com ddekit_thread_schedule(): num
	 * endpoint de interrupcao sem dados (teclado/rato parado) o URB expira
	 * a cada 30 ms e este laco consumia a CPU toda nesse tempo. Com dois
	 * dispositivos o usbd ficava permanentemente a girar numa thread de
	 * prioridade alta e a dispatcher -- que serve o input server, o
	 * pckbd e o desktop -- deixava de correr: teclado e rato travavam
	 * alguns segundos depois do arranque, em QUALQUER controlador.
	 *
	 * As primeiras voltas continuam sem dormir para a enumeracao e as
	 * transferencias curtas manterem a latencia de hoje; a partir dai
	 * dorme-se 1 ms por volta, o que liberta a CPU nos timeouts.
	 */
	timed_out = 0;
	spins = 0;
	if (getticks(&start_tick) != 0) {
		timed_out = 1;
		token = last->token;
	} else {
		timeout_ticks = ((uint64_t)timeout_ms * sys_hz() + 999u) /
			1000u;
		if (timeout_ticks == 0)
			timeout_ticks = 1;
		for (;;) {
			token = last->token;
			__sync_synchronize();
			if ((token & EHCI_QTD_ACTIVE) == 0)
				break;
			if (token & EHCI_QTD_ERROR)
				break;
			if (++spins <= 32u)
				ddekit_thread_schedule();
			else
				ddekit_thread_msleep(1);
			if (getticks(&now_tick) != 0) {
				timed_out = 1;
				break;
			}
			if ((uint64_t)now_tick - (uint64_t)start_tick >=
					timeout_ticks) {
				timed_out = 1;
				break;
			}
		}
	}
	if (timed_out) {
		/*
		 * Desarma o qTD (Active a 0) e o qh: um endpoint de interrupcao
		 * que NAKa fica com ele activo e, sem isto, o controlador podia
		 * completa-lo dentro da transferencia seguinte.
		 */
		last->token &= ~EHCI_QTD_ACTIVE;
		qh->next_qtd = EHCI_LINK_TERMINATE;
		qh->alt_next_qtd = EHCI_LINK_TERMINATE;
		qh->token &= (EHCI_QTD_DTOGGLE | EHCI_QTD_PING);
		__sync_synchronize();
		if (!quiet) {
			ehci_trace("EHCI: timeout token/bytes", token, requested);
			USB_MSG("EHCI: transfer timed out after %u ms (%u bytes)",
				timeout_ms, requested);
		}
		return EXIT_FAILURE;
	}
	if (token & EHCI_QTD_ERROR) {
		last->token &= ~EHCI_QTD_ACTIVE;
		qh->next_qtd = EHCI_LINK_TERMINATE;
		qh->token &= (EHCI_QTD_DTOGGLE | EHCI_QTD_PING);
		__sync_synchronize();
		if (!quiet) {
			ehci_trace("EHCI: failed token/bytes", token, requested);
			USB_MSG("EHCI: transfer failed (token 0x%08x)", token);
		}
		return EXIT_FAILURE;
	}
	if (actual != NULL) {
		unsigned int remaining;

		remaining = (token & EHCI_QTD_TBYTES_MASK) >>
			EHCI_QTD_TBYTES_SHIFT;
		*actual = (remaining <= requested) ? requested - remaining : 0;
		ehci_trace("EHCI: done actual/token", *actual, token);
	}
	return EXIT_SUCCESS;
}

static int
ehci_submit_control(struct ehci_controller *controller, hcd_ctrlrequest *setup)
{
	hcd_device_state *device;
	struct ehci_qh *qh;
	struct ehci_qtd *first, *data, *last;
	unsigned int length;
	unsigned int actual;
	int direction_in;

	device = controller->driver.active_device;
	if (device == NULL) {
		USB_MSG("EHCI: control request without an active device");
		return EXIT_FAILURE;
	}
	length = setup->wLength;
	if (length > EHCI_DATA_BYTES)
		return EXIT_FAILURE;
	direction_in = (setup->bRequestType & 0x80u) != 0;
	if (length != 0 && !direction_in) {
		USB_MSG("EHCI: control OUT data is not supported by the "
			"generic HCD");
		return EXIT_FAILURE;
	}
	if (device->speed == HCD_SPEED_LOW) {
		USB_MSG("EHCI: low-speed control belongs to the companion "
			"controller");
		return EXIT_FAILURE;
	}

	memcpy(controller->descriptors->setup, setup, 8);
	first = ehci_qtd_at(controller, EHCI_QTD_SETUP);
	data = ehci_qtd_at(controller, EHCI_QTD_DATA);
	last = ehci_qtd_at(controller, EHCI_QTD_STATUS);
	ehci_qtd_setup(first, EHCI_PID_SETUP, 8, 0,
		controller->setup_physical, 0);
	if (length != 0) {
		/* Dados IN: DATA1, sem IOC; o evento sai no estado. */
		ehci_qtd_setup(data, EHCI_PID_IN, length, 1,
			controller->data_physical, 0);
		first->next = (uint32_t)ehci_qtd_physical(controller,
			EHCI_QTD_DATA);
		data->next = (uint32_t)ehci_qtd_physical(controller,
			EHCI_QTD_STATUS);
		/* Estado: OUT com DATA1 (a direccao oposta a dos dados). */
		ehci_qtd_setup(last, EHCI_PID_OUT, 0, 1,
			controller->data_physical, 1);
	} else {
		first->next = (uint32_t)ehci_qtd_physical(controller,
			EHCI_QTD_STATUS);
		/* Sem dados: o estado e um IN. */
		ehci_qtd_setup(last, EHCI_PID_IN, 0, 1,
			controller->data_physical, 1);
	}

	/* EP0 usa DTC=0: o toggle vai em cada qTD (setup DATA0, resto DATA1). */
	qh = ehci_qh_get(controller, 0, device->current_address,
		device->speed, device->max_packet_size, 1);
	controller->control_actual = 0;
	controller->control_offset = 0;
	controller->last_mode = (length != 0) ?
		EHCI_DATA_CONTROL_IN : EHCI_DATA_NONE;
	qh->next_qtd = (uint32_t)ehci_qtd_physical(controller,
		EHCI_QTD_SETUP);
	ehci_trace("EHCI: control request/length", setup->bRequest, length);
	USB_MSG("EHCI: control request %u type 0x%02x length %u",
		setup->bRequest, setup->bRequestType, length);
	if (ehci_run(controller, qh, last, length, &actual,
			EHCI_TIMEOUT_MS, 0) != EXIT_SUCCESS) {
		controller->last_code = EHCI_CODE_ERROR;
		return EXIT_FAILURE;
	}
	if (length != 0) {
		controller->control_actual = actual;
		controller->control_offset = 0;
	}
	controller->last_actual = actual;
	controller->last_code = EHCI_CODE_OK;
	return EXIT_SUCCESS;
}

static int
ehci_submit_bulk(struct ehci_controller *controller, hcd_datarequest *request)
{
	hcd_device_state *device;
	struct ehci_qh *qh;
	struct ehci_qtd *qtd;
	unsigned int length;
	unsigned int actual;
	unsigned int timeout_ms;
	unsigned int qtd_index;
	int direction_in;
	int quiet;
	int is_interrupt;

	device = controller->driver.active_device;
	if (device == NULL)
		return EXIT_FAILURE;
	is_interrupt = (request->type == HCD_TRANSFER_INTERRUPT);
	if (request->type != HCD_TRANSFER_BULK && !is_interrupt) {
		USB_MSG("EHCI: transfer type %u is not supported",
			(unsigned int)request->type);
		return EXIT_FAILURE;
	}
	if (request->data_left <= 0)
		return EXIT_FAILURE;
	direction_in = request->direction == HCD_DIRECTION_IN;
	length = (unsigned int)request->data_left;
	if (length > EHCI_DATA_BYTES)
		length = EHCI_DATA_BYTES;
	if (!direction_in) {
		if (length > request->max_packet_size)
			length = request->max_packet_size;
		memcpy(controller->data_memory, request->data, length);
	}

	/*
	 * Endpoints de interrupcao (rato/teclado USB) usam a mesma lista
	 * assincrona: um qTD com Active=1 e repetido pelo controlador a cada
	 * passagem ate o dispositivo ter um relatorio (NAK ate haver dados),
	 * que e exactamente o polling que um HID precisa. O qTD e o tempo de
	 * espera sao separados dos de bulk para um relatorio atrasado nunca
	 * cair no buffer de uma transferencia de massa.
	 */
	qtd_index = is_interrupt ? EHCI_QTD_INT : EHCI_QTD_BULK;
	timeout_ms = is_interrupt ? EHCI_INT_TIMEOUT_MS : EHCI_TIMEOUT_MS;
	quiet = is_interrupt;
	qtd = ehci_qtd_at(controller, qtd_index);
	ehci_qtd_setup(qtd, direction_in ? EHCI_PID_IN : EHCI_PID_OUT,
		length, 0, controller->data_physical, 1);
	qh = ehci_qh_get(controller, request->endpoint,
		device->current_address, device->speed,
		request->max_packet_size, 0);
	qh->next_qtd = (uint32_t)ehci_qtd_physical(controller, qtd_index);
	if (!is_interrupt) {
		ehci_trace("EHCI: bulk endpoint/length", request->endpoint,
			length);
		usbd_trace(direction_in ? "EHCI: submit bulk IN" :
			"EHCI: submit bulk OUT");
	}
	if (ehci_run(controller, qh, qtd, length, &actual, timeout_ms,
			quiet) != EXIT_SUCCESS) {
		controller->last_code = EHCI_CODE_ERROR;
		return EXIT_FAILURE;
	}
	controller->last_actual = direction_in ? actual : length;
	controller->last_mode = direction_in ? EHCI_DATA_BULK_IN :
		EHCI_DATA_NONE;
	controller->last_code = EHCI_CODE_OK;
	if (direction_in)
		USB_MSG("EHCI: bulk IN completed %u bytes on endpoint %u",
			actual, (unsigned int)request->endpoint);
	return EXIT_SUCCESS;
}

/*===========================================================================*
 *    HCD driver operations                                                  *
 *===========================================================================*/
static void
ehci_signal_endpoint(struct ehci_controller *controller, unsigned int endpoint)
{
	hcd_device_state *device;

	device = controller->driver.active_device;
	if (device == NULL)
		device = controller->active_device;
	if (device == NULL)
		return;
	hcd_device_continue(device, HCD_EVENT_ENDPOINT, (hcd_reg1)endpoint);
}

/* Pares (endereco, endpoint) cujo rasto de preparacao so' se anota uma vez.
 * Ver a nota igual em ohci.c: o HCD generico chama setup_device() a CADA
 * transferencia e, nos endpoints de interrupcao (teclado/rato), isso era um
 * rasto por poll -- o registo /var/run/girotron-hdc.log enchia e era truncado
 * sem parar (sonda de 2026-12-17). */
#define EHCI_TRACED_PAIRS 8

static void
ehci_setup_device(void *private_data, hcd_reg1 endpoint, hcd_reg1 address,
	hcd_datatog *tx_toggle, hcd_datatog *rx_toggle)
{
	struct ehci_controller *controller = private_data;
	static uint32_t traced_pairs[EHCI_TRACED_PAIRS];
	uint32_t key;
	unsigned int free_slot = EHCI_TRACED_PAIRS;
	unsigned int i;

	/*
	 * O HCD generico mantem data toggles por endpoint em ep_tx_tog /
	 * ep_rx_tog, mas com DTC=1 (endpoints de dados) e o controlador que os
	 * gere e com DTC=0 (EP0) a sequencia e fixa por transferencia, pelo
	 * que estes valores nao sao usados aqui.
	 */
	(void)tx_toggle;
	(void)rx_toggle;
	controller->active_device = controller->driver.active_device;
	controller->active_endpoint = endpoint;
	key = (((uint32_t)address << 8) | (uint32_t)endpoint) + 1u;
	for (i = 0; i < EHCI_TRACED_PAIRS; i++) {
		if (traced_pairs[i] == key)
			return;
		if (traced_pairs[i] == 0u && free_slot == EHCI_TRACED_PAIRS)
			free_slot = i;
	}
	if (free_slot < EHCI_TRACED_PAIRS)
		traced_pairs[free_slot] = key;
	ehci_trace("EHCI: setup device/endpoint", address, endpoint);
}

static int
ehci_reset_device(void *private_data, hcd_speed *speed)
{
	struct ehci_controller *controller = private_data;
	hcd_device_state *device;
	unsigned int port;
	unsigned int wait;
	unsigned int pspd;
	uint32_t status;

	device = controller->driver.active_device;
	controller->active_device = device;
	controller->active_endpoint = 0;
	ehci_trace("EHCI: reset entry device", device != NULL ? 1u : 0u, 0);
	port = ehci_port_for_device(controller, device);
	ehci_trace("EHCI: reset port", port, 0);
	if (port == 0) {
		USB_MSG("EHCI: reset_device without a connected root port");
		return EXIT_FAILURE;
	}
	status = ehci_op_read(controller, EHCI_OP_PORTSC(port));
	ehci_trace("EHCI: reset status", status, 0);
	if ((status & EHCI_PORT_CCS) == 0) {
		USB_MSG("EHCI: root port %u lost its device", port);
		return EXIT_FAILURE;
	}
	if (status & EHCI_PORT_PO) {
		USB_MSG("EHCI: root port %u is owned by the companion "
			"controller; a full/low-speed device cannot be reset "
			"here", port);
		return EXIT_FAILURE;
	}

	USB_MSG("EHCI: resetting device on root port %u", port);
	/* PE must be cleared when asserting reset; ordinary acknowledgements must
	 * preserve PE, PO and PR, otherwise a poll disables a live root port. */
	ehci_port_write(controller, port, status & ~EHCI_PORT_PE, EHCI_PORT_PR);
	ddekit_thread_msleep(EHCI_PORT_RESET_MS);
	/*
	 * Software deasserts PR after the minimum reset interval; hardware then
	 * completes reset and enables only a high-speed device.
	 */
	status = ehci_op_read(controller, EHCI_OP_PORTSC(port));
	ehci_port_write(controller, port, status & ~EHCI_PORT_PR, 0);
	for (wait = 0; wait < EHCI_RESET_TIMEOUT_MS; wait++) {
		status = ehci_op_read(controller, EHCI_OP_PORTSC(port));
		if ((status & EHCI_PORT_PR) == 0 && (status & EHCI_PORT_PE) != 0)
			break;
		ddekit_thread_msleep(1);
	}
	ehci_trace("EHCI: reset wait status", status, wait);
	if (wait == EHCI_RESET_TIMEOUT_MS) {
		ehci_trace("EHCI: reset timed out status", status, wait);
		USB_MSG("EHCI: root port %u reset timed out", port);
		return EXIT_FAILURE;
	}
	/* A especificacao pede 2 ms de recuperacao antes de falar ao dispositivo. */
	ddekit_thread_msleep(10);
	status = ehci_op_read(controller, EHCI_OP_PORTSC(port));
	ehci_port_ack(controller, port, status);
	pspd = (status & EHCI_PORT_PSPD_MASK) >> 26;
	ehci_trace("EHCI: reset port/pspd", port, pspd);
	USB_MSG("EHCI: root port %u reset, PORTSC=0x%08x speed=%u", port,
		status, pspd);
	if ((status & EHCI_PORT_PE) == 0) {
		ehci_trace("EHCI: reset not enabled", port, status);
		USB_MSG("EHCI: root port %u did not enable after reset", port);
		return EXIT_FAILURE;
	}
	/*
	 * A velocidade decide-se pelo PED, nao pelo campo PSPD: o EHCI so
	 * habilita a porta para dispositivos high-speed (os de velocidade baixa
	 * ou completa vao para o controlador companheiro, com PO=1). O QEMU
	 * deixa PSPD=0 mesmo com um pendrive high-speed ligado, portanto ler
	 * PSPD dava "full speed" e recusava o disco em todos os ensaios.
	 */
	if (pspd == 1u) {
		*speed = HCD_SPEED_LOW;
		USB_MSG("EHCI: root port %u trained at low speed; not for the "
			"EHCI", port);
		return EXIT_FAILURE;
	}
	*speed = HCD_SPEED_HIGH;
	return EXIT_SUCCESS;
}

static void
ehci_setup_stage(void *private_data, hcd_ctrlrequest *setup)
{
	struct ehci_controller *controller = private_data;

	if (ehci_submit_control(controller, setup) != EXIT_SUCCESS) {
		controller->last_code = EHCI_CODE_ERROR;
		controller->last_mode = EHCI_DATA_NONE;
	}
	ehci_signal_endpoint(controller, 0);
}

static void
ehci_rx_stage(void *private_data, hcd_datarequest *request)
{
	struct ehci_controller *controller = private_data;

	if (ehci_submit_bulk(controller, request) != EXIT_SUCCESS) {
		controller->last_code = EHCI_CODE_ERROR;
		controller->last_actual = 0;
		controller->last_mode = EHCI_DATA_NONE;
	}
	ehci_signal_endpoint(controller, request->endpoint);
}

static void
ehci_tx_stage(void *private_data, hcd_datarequest *request)
{
	struct ehci_controller *controller = private_data;

	if (ehci_submit_bulk(controller, request) != EXIT_SUCCESS) {
		controller->last_code = EHCI_CODE_ERROR;
		controller->last_actual = 0;
		controller->last_mode = EHCI_DATA_NONE;
	}
	ehci_signal_endpoint(controller, request->endpoint);
}

static void
ehci_in_data_stage(void *private_data)
{
	ehci_signal_endpoint(private_data, 0);
}

static void
ehci_out_data_stage(void *private_data)
{
	ehci_signal_endpoint(private_data, 0);
}

static void
ehci_in_status_stage(void *private_data)
{
	ehci_signal_endpoint(private_data, 0);
}

static void
ehci_out_status_stage(void *private_data)
{
	ehci_signal_endpoint(private_data, 0);
}

static int
ehci_read_data(void *private_data, hcd_reg1 *buffer, hcd_reg1 endpoint)
{
	struct ehci_controller *controller = private_data;
	unsigned int length;

	if (buffer == NULL)
		return 0;
	if (endpoint == HCD_DEFAULT_EP &&
			controller->last_mode == EHCI_DATA_CONTROL_IN) {
		if (controller->control_offset >= controller->control_actual)
			return 0;
		length = controller->control_actual -
			controller->control_offset;
		if (controller->active_device != NULL &&
			length > controller->active_device->max_packet_size)
			length = controller->active_device->max_packet_size;
		memcpy(buffer, (char *)controller->data_memory +
			controller->control_offset, length);
		controller->control_offset += length;
		return (int)length;
	}
	if (controller->last_mode == EHCI_DATA_BULK_IN) {
		length = controller->last_actual;
		if (length > EHCI_DATA_BYTES)
			length = EHCI_DATA_BYTES;
		memcpy(buffer, controller->data_memory, length);
		controller->last_mode = EHCI_DATA_NONE;
		return (int)length;
	}
	return 0;
}

static int
ehci_check_error(void *private_data, hcd_transfer transfer, hcd_reg1 endpoint,
	hcd_direction direction)
{
	struct ehci_controller *controller = private_data;

	(void)transfer;
	(void)endpoint;
	(void)direction;
	return controller->last_code == EHCI_CODE_OK ?
		EXIT_SUCCESS : EXIT_FAILURE;
}

/*===========================================================================*
 *    PCI probing and driver registration                                    *
 *===========================================================================*/
static struct ddekit_pci_dev *
ehci_find_pci_device(int *bus, int *device, int *function)
{
	struct ddekit_pci_dev *pci;
	unsigned int class_code;
	int any_bus;
	int any_device;
	int any_function;

	any_bus = DDEKIT_PCI_ANY_ID;
	any_device = DDEKIT_PCI_ANY_ID;
	any_function = DDEKIT_PCI_ANY_ID;
	pci = ddekit_pci_find_device(&any_bus, &any_device, &any_function, NULL);
	while (pci != NULL) {
		class_code = ddekit_pci_get_dev_class(pci);
		if (((class_code >> 16) & 0xffu) == EHCI_PCI_CLASS &&
			((class_code >> 8) & 0xffu) == EHCI_PCI_SUBCLASS &&
			(class_code & 0xffu) == EHCI_PCI_PROGIF) {
			*bus = any_bus;
			*device = any_device;
			*function = any_function;
			return pci;
		}
		/*
		 * Os filtros tem de voltar a DDEKIT_PCI_ANY_ID antes de cada
		 * procura: ficam preenchidos com o endereco do candidato que
		 * acabou de ser rejeitado e a procura seguinte ficava presa.
		 */
		any_bus = DDEKIT_PCI_ANY_ID;
		any_device = DDEKIT_PCI_ANY_ID;
		any_function = DDEKIT_PCI_ANY_ID;
		pci = ddekit_pci_find_device(&any_bus, &any_device,
			&any_function, pci);
	}
	return NULL;
}

/*
 * Handoff de legado do EHCI: enquanto o BIOS tiver o semaforo (HC BIOS Owned)
 * e o SMM a tratar das portas, o controlador nao responde como devia. Pede-se
 * a posse ao OS e desligam-se as SMIs, como o xHCI ja faz no seu LEGSUP.
 */
static void
ehci_legacy_handoff(int bus, int device, int function, unsigned int eecp)
{
	uint32_t value;
	unsigned int offset;
	unsigned int next;
	unsigned int wait;

	value = 0;
	offset = eecp;
	for (wait = 0; wait < 8u && offset != 0; wait++) {
		if (ddekit_pci_readl(bus, device, function, offset,
				&value) != 0)
			return;
		if ((value & 0xffu) == EHCI_EECP_ID_LEGACY)
			break;
		next = (value >> 8) & 0xffu;
		if (next == 0 || next == offset)
			return;
		offset = next;
	}
	if (offset == 0 || (value & 0xffu) != EHCI_EECP_ID_LEGACY) {
		USB_MSG("EHCI: no legacy support capability");
		return;
	}
	USB_MSG("EHCI: legacy support at 0x%02x ownership 0x%08x", offset,
		value);
	if ((value & EHCI_LEGSUP_BIOS_OWNED) == 0) {
		USB_MSG("EHCI: firmware already released the controller");
	} else {
		(void)ddekit_pci_writel(bus, device, function, offset,
			value | EHCI_LEGSUP_OS_OWNED);
		for (wait = 0; wait < 100u; wait++) {
			if (ddekit_pci_readl(bus, device, function, offset,
					&value) != 0)
				break;
			if ((value & EHCI_LEGSUP_BIOS_OWNED) == 0)
				break;
			ddekit_thread_msleep(1);
		}
		USB_MSG("EHCI: legacy handoff %s in %u ms",
			(value & EHCI_LEGSUP_BIOS_OWNED) ? "timed out" :
			"completed", wait);
	}
	(void)ddekit_pci_writel(bus, device, function, offset + 4,
		EHCI_LEGCTLSTS_DISABLE_SMI);
}

void ehci_pci_deinit(void);

int
ehci_pci_init(void)
{
	struct ddekit_pci_dev *pci;
	ddekit_pci_res_t *resource;
	unsigned int class_code;
	unsigned int cap_length;
	unsigned int hccparams;
	uint32_t hcsparams;
	uint32_t command;
	unsigned int wait;
	int bus;
	int device;
	int function;

	memset(&ehci, 0, sizeof(ehci));
	ddekit_pci_init();
	bus = device = function = DDEKIT_PCI_ANY_ID;
	pci = ehci_find_pci_device(&bus, &device, &function);
	if (pci == NULL) {
		USB_MSG("EHCI: no PCI class 0x0c0320 controller found");
		return EXIT_FAILURE;
	}
	ehci.pci = pci;
	class_code = ddekit_pci_get_dev_class(pci);
	{
		char *slot_name = ddekit_pci_get_slot_name(pci);

		USB_MSG("EHCI: found PCI %s class %06x id %04x:%04x",
			slot_name != NULL ? slot_name : "(no slot name)",
			class_code, ddekit_pci_get_vendor(pci),
			ddekit_pci_get_device_id(pci));
	}
	if (ddekit_pci_enable_device(pci) != EXIT_SUCCESS) {
		USB_MSG("EHCI: enabling the PCI device failed");
		return EXIT_FAILURE;
	}
	ehci.pci_enabled = 1;
	ddekit_pci_set_master(pci);
	resource = ddekit_pci_get_resource(pci, EHCI_PCI_BAR);
	if (resource == NULL ||
			(resource->flags & DDEKIT_PCI_RESOURCE_MEM) == 0 ||
			resource->start == 0 || resource->end < resource->start) {
		USB_MSG("EHCI: BAR0 is not a valid memory resource");
		goto fail;
	}
	ehci.bar = (hcd_addr)resource->start;
	ehci.bar_size = resource->end - resource->start + 1u;
	ehci.registers_length = ehci.bar_size;
	ehci.registers = hcd_os_regs_init(ehci.bar, ehci.registers_length);
	if (ehci.registers == NULL) {
		USB_MSG("EHCI: mapping BAR0 at 0x%lx failed",
			(unsigned long)ehci.bar);
		goto fail;
	}
	cap_length = ehci_cap_read(&ehci, EHCI_CAP_CAPLENGTH) & 0xffu;
	if (cap_length < 0x10u || cap_length >= 0x100u) {
		USB_MSG("EHCI: invalid capability length %u", cap_length);
		goto fail;
	}
	ehci.operational = cap_length;
	hcsparams = ehci_cap_read(&ehci, EHCI_CAP_HCSPARAMS);
	hccparams = ehci_cap_read(&ehci, EHCI_CAP_HCCPARAMS);
	ehci.root_ports = EHCI_HCS_N_PORTS(hcsparams);
	ehci.port_power_control = (int)EHCI_HCS_PPC(hcsparams);
	if (ehci.root_ports == 0 || ehci.root_ports > EHCI_MAX_PORTS) {
		USB_MSG("EHCI: invalid root port count %u", ehci.root_ports);
		goto fail;
	}
	USB_MSG("EHCI: caplength=0x%02x hcsparams=0x%08x hccparams=0x%08x "
		"ports=%u ppc=%u", cap_length, hcsparams, hccparams,
		ehci.root_ports, (unsigned int)ehci.port_power_control);
	if (EHCI_HCC_AC64(hccparams))
		USB_MSG("EHCI: 64-bit descriptors advertised; using the "
			"32-bit half (every address fits below 4 GiB)");

	ehci.descriptors = hcd_os_dma_alloc(EHCI_DESCRIPTOR_BYTES,
		&ehci.descriptors_physical);
	if (ehci.descriptors == NULL) {
		USB_MSG("EHCI: descriptor allocation failed");
		goto fail;
	}
	memset(ehci.descriptors, 0, EHCI_DESCRIPTOR_BYTES);
	ehci.data_memory = hcd_os_dma_alloc(EHCI_DATA_BYTES,
		&ehci.data_physical);
	if (ehci.data_memory == NULL) {
		USB_MSG("EHCI: data buffer allocation failed");
		goto fail;
	}
	memset(ehci.data_memory, 0, EHCI_DATA_BYTES);
	ehci.setup_physical = ehci.descriptors_physical +
		(hcd_addr)EHCI_QH_COUNT * sizeof(struct ehci_qh) +
		(hcd_addr)EHCI_QTD_COUNT * sizeof(struct ehci_qtd);
	ehci.device_lock = ddekit_sem_init(1);
	if (ehci.device_lock == NULL) {
		USB_MSG("EHCI: failed to create the device lock");
		goto fail;
	}

	ehci.driver.private_data = &ehci;
	ehci.driver.device_lock = ehci.device_lock;
	ehci.driver.setup_device = ehci_setup_device;
	ehci.driver.reset_device = ehci_reset_device;
	ehci.driver.setup_stage = ehci_setup_stage;
	ehci.driver.rx_stage = ehci_rx_stage;
	ehci.driver.tx_stage = ehci_tx_stage;
	ehci.driver.in_data_stage = ehci_in_data_stage;
	ehci.driver.out_data_stage = ehci_out_data_stage;
	ehci.driver.in_status_stage = ehci_in_status_stage;
	ehci.driver.out_status_stage = ehci_out_status_stage;
	ehci.driver.read_data = ehci_read_data;
	ehci.driver.check_error = ehci_check_error;

	ehci_legacy_handoff(bus, device, function,
		EHCI_HCC_EECP(hccparams));
	if (ehci_controller_reset(&ehci) != EXIT_SUCCESS)
		goto fail;
	ehci_port_power(&ehci);
	ehci_async_init(&ehci);
	command = ehci_op_read(&ehci, EHCI_OP_USBCMD);
	ehci_op_write(&ehci, EHCI_OP_USBCMD,
		command | EHCI_CMD_RS | EHCI_CMD_ASE);
	for (wait = 0; wait < 100u; wait++) {
		if ((ehci_op_read(&ehci, EHCI_OP_USBSTS) &
				EHCI_STS_HCH) == 0)
			break;
		ddekit_thread_msleep(1);
	}
	if (wait == 100u) {
		USB_MSG("EHCI: controller failed to start");
		goto fail;
	}
	ehci.running = 1;
	USB_MSG("EHCI: controller started, %u root ports, async list at "
		"0x%08x", ehci.root_ports,
		(unsigned int)ehci_qh_physical(&ehci, 0));
	ehci_trace("EHCI: async list/ports",
		(unsigned int)ehci_qh_physical(&ehci, 0), ehci.root_ports);
	ddekit_thread_msleep(EHCI_PORT_SETTLE_MS);
	ehci_scan_ports(&ehci);
	ehci.port_worker = ddekit_thread_create(ehci_port_worker, &ehci,
		"ehci-port");
	if (ehci.port_worker == NULL) {
		USB_MSG("EHCI: failed to create the port worker");
		goto fail;
	}
	USB_MSG("EHCI: PCI BAR0=0x%lx size=%lu; polling transfers active",
		(unsigned long)ehci.bar, ehci.bar_size);
	return EXIT_SUCCESS;

fail:
	ehci_pci_deinit();
	return EXIT_FAILURE;
}

/* Numero de portas com um dispositivo high-speed no ultimo varrimento. */
int
ehci_pci_has_devices(void)
{
	return (int)ehci.connected_ports;
}

void
ehci_pci_deinit(void)
{
	ehci.stopping = 1;
	if (ehci.port_worker != NULL) {
		ddekit_thread_terminate(ehci.port_worker);
		ehci.port_worker = NULL;
	}
	if (ehci.registers != NULL) {
		ehci_op_write(&ehci, EHCI_OP_USBCMD, 0);
		hcd_os_regs_deinit(ehci.bar, ehci.registers_length);
		ehci.registers = NULL;
	}
	if (ehci.descriptors != NULL) {
		hcd_os_dma_free(ehci.descriptors, EHCI_DESCRIPTOR_BYTES);
		ehci.descriptors = NULL;
	}
	if (ehci.data_memory != NULL) {
		hcd_os_dma_free(ehci.data_memory, EHCI_DATA_BYTES);
		ehci.data_memory = NULL;
	}
	if (ehci.device_lock != NULL) {
		ddekit_sem_deinit(ehci.device_lock);
		ehci.device_lock = NULL;
	}
	if (ehci.pci_enabled && ehci.pci != NULL)
		ddekit_pci_disable_device(ehci.pci);
	memset(&ehci, 0, sizeof(ehci));
}