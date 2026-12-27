/*
 * Minimal xHCI host controller for the MINIX usbd HCD interface.
 * Register and transfer behavior follows xHCI 1.1 and USB Chapter 9.
 */

#include <sys/types.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <minix/sysutil.h>

#include <ddekit/pci.h>
#include <ddekit/semaphore.h>
#include <ddekit/thread.h>
#include <ddekit/usb.h>

#include <usbd/hcd_common.h>
#include <usbd/hcd_interface.h>
#include <usbd/hcd_platforms.h>
#include <usbd/usbd_common.h>

void xhci_pci_deinit(void);

#define XHCI_MAX_SLOTS			255u
#define XHCI_MAX_PORTS			255u
#define XHCI_RING_TRBS			256u
#define XHCI_RING_USABLE		(XHCI_RING_TRBS - 1u)
#define XHCI_CONTEXTS			32u
#define XHCI_DMA_PAGE_SIZE		4096u
#define XHCI_DMA_BUFFER_SIZE		65536u
#define XHCI_DMA_BUFFER_ALLOC		131072u
#define XHCI_TIMEOUT_MS			2000u
/*
 * Tecto de um URB de interrupcao (rato/teclado). 30 ms, nunca menos do que o
 * bInterval do endpoint -- ver xhci_interrupt_timeout(). Com o tecto de 2 s
 * (o dos URBs de controlo/bulk) um rato parado segurava o controlador -- e o
 * disco -- durante dois segundos por cada relatorio que nao chegava.
 */
#define XHCI_INT_TIMEOUT_MS		30u

#define XHCI_CAP_CAPLENGTH		0x00
#define XHCI_CAP_HCSPARAMS1		0x04
#define XHCI_CAP_HCSPARAMS2		0x08
#define XHCI_CAP_HCCPARAMS		0x10
#define XHCI_CAP_DBOFF			0x14
#define XHCI_CAP_RTSOFF			0x18

#define XHCI_OP_USBCMD			0x00
#define XHCI_OP_USBSTS			0x04
#define XHCI_OP_PAGESIZE		0x08
#define XHCI_OP_CRCR			0x18
#define XHCI_OP_DCBAAP			0x30
#define XHCI_OP_CONFIG			0x38
#define XHCI_OP_PORTSC(n)		(0x3f0u + 0x10u * (n))

#define XHCI_CMD_RUN			(1u << 0)
#define XHCI_CMD_RESET			(1u << 1)
#define XHCI_CMD_INTERRUPTS		(1u << 2)
#define XHCI_STS_HALTED			(1u << 0)
#define XHCI_STS_EVENT_INTERRUPT	(1u << 3)
#define XHCI_STS_PORT_CHANGE		(1u << 4)
#define XHCI_STS_CONTROLLER_NOT_READY	(1u << 11)
#define XHCI_STS_HOST_CONTROLLER_ERROR	(1u << 12)

#define XHCI_PORT_CCS			(1u << 0)
#define XHCI_PORT_PED			(1u << 1)
#define XHCI_PORT_PR			(1u << 4)
#define XHCI_PORT_PLS_MASK		(0xfu << 5)
#define XHCI_PORT_PP			(1u << 9)
#define XHCI_PORT_SPEED_MASK		(0xfu << 10)
#define XHCI_PORT_PIC_MASK		(3u << 14)
#define XHCI_PORT_CSC			(1u << 17)
#define XHCI_PORT_PEC			(1u << 18)
#define XHCI_PORT_WRC			(1u << 19)
#define XHCI_PORT_OCC			(1u << 20)
#define XHCI_PORT_PRC			(1u << 21)
#define XHCI_PORT_PLC			(1u << 22)
#define XHCI_PORT_CEC			(1u << 23)
#define XHCI_PORT_CHANGE_MASK		(XHCI_PORT_CSC | XHCI_PORT_PEC | \
					XHCI_PORT_WRC | XHCI_PORT_OCC | \
					XHCI_PORT_PRC | XHCI_PORT_PLC | \
					XHCI_PORT_CEC)

#define XHCI_RT_IR0			0x20
#define XHCI_RT_IMAN			0x00
#define XHCI_RT_IMOD			0x04
#define XHCI_RT_ERSTSZ			0x08
#define XHCI_RT_ERSTBA			0x10
#define XHCI_RT_ERDP			0x18
#define XHCI_IMAN_IP			(1u << 0)
#define XHCI_ERDP_EHB			(1u << 3)

#define XHCI_TRB_CYCLE			(1u << 0)
#define XHCI_TRB_TOGGLE_CYCLE		(1u << 1)
#define XHCI_TRB_ISP			(1u << 2)
#define XHCI_TRB_CHAIN			(1u << 4)
#define XHCI_TRB_IOC			(1u << 5)
#define XHCI_TRB_IDT			(1u << 6)
#define XHCI_TRB_DIRECTION_IN		(1u << 16)
#define XHCI_TRB_TYPE(n)		((uint32_t)(n) << 10)

#define XHCI_TRB_NORMAL			1u
#define XHCI_TRB_SETUP_STAGE		2u
#define XHCI_TRB_DATA_STAGE		3u
#define XHCI_TRB_STATUS_STAGE		4u
#define XHCI_TRB_LINK			6u
#define XHCI_TRB_ENABLE_SLOT		9u
#define XHCI_TRB_DISABLE_SLOT		10u
#define XHCI_TRB_ADDRESS_DEVICE		11u
#define XHCI_TRB_CONFIGURE_ENDPOINT	12u

#define XHCI_EVENT_TRANSFER		32u
#define XHCI_EVENT_COMMAND		33u
#define XHCI_EVENT_PORT_STATUS		34u
#define XHCI_CC_SUCCESS			1u
#define XHCI_CC_SHORT_PACKET		13u

#define XHCI_DCI(slot, ep, in)		(((ep) * 2u) + ((in) ? 1u : 0u))
#define XHCI_CONTEXT_ENTRIES_SHIFT	27u
#define XHCI_SLOT_SPEED_SHIFT		20u
#define XHCI_SLOT_ROOT_PORT_SHIFT	16u
#define XHCI_EP_CERR			(3u << 1)
#define XHCI_EP_TYPE_SHIFT		3u
#define XHCI_EP_INTERVAL_SHIFT		16u
#define XHCI_EP_MPS_SHIFT		16u

#define XHCI_PCI_CLASS			0x0cu
#define XHCI_PCI_SUBCLASS		0x03u
#define XHCI_PCI_PROGIF			0x30u
#define XHCI_PCI_BAR0			0x10

struct xhci_trb {
	uint64_t parameter;
	uint32_t status;
	uint32_t control;
};

struct xhci_erst_entry {
	uint64_t address;
	uint32_t size;
	uint32_t reserved;
};

struct xhci_ring {
	struct xhci_trb *trbs;
	hcd_addr physical;
	unsigned int enqueue;
	unsigned int cycle;
};

struct xhci_slot {
	void *input_context;
	hcd_addr input_physical;
	void *output_context;
	hcd_addr output_physical;
	struct xhci_ring *endpoint[32];
	unsigned int port;
	unsigned int speed_id;
	unsigned int address;
};

struct xhci_controller {
	struct ddekit_pci_dev *pci;
	hcd_driver_state driver;
	void *registers;
	hcd_addr bar;
	unsigned long bar_size;
	unsigned long registers_length;
	int pci_enabled;
	int running;
	volatile int stopping;
	ddekit_thread_t *worker;
	ddekit_thread_t *port_worker;
	ddekit_sem_t *command_lock;
	ddekit_sem_t *event_lock;
	ddekit_sem_t *device_lock;

	unsigned int cap_length;
	unsigned int operational;
	unsigned int runtime;
	unsigned int doorbells;
	unsigned int context_size;
	unsigned int max_slots;
	unsigned int max_ports;
	unsigned int candidate;
	unsigned int scratchpad_count;

	void *dcbaa_memory;
	hcd_addr dcbaa_physical;
	unsigned int dcbaa_bytes;
	void *scratchpad_array;
	hcd_addr scratchpad_array_physical;
	void **scratchpad_pages;
	hcd_addr *scratchpad_page_physical;
	void *event_memory;
	hcd_addr event_physical;
	void *erst_memory;
	hcd_addr erst_physical;
	void *data_memory;
	hcd_addr data_physical;
	void *data_allocation;
	hcd_addr data_allocation_physical;
	struct xhci_ring command_ring;
	unsigned int event_dequeue;
	unsigned int event_cycle;
	struct xhci_slot *slots;

	int port_connected[XHCI_MAX_PORTS];
	int port_supported[XHCI_MAX_PORTS];
	int port_legacy_reported[XHCI_MAX_PORTS];
	int port_power_requested[XHCI_MAX_PORTS];
	int port_scan_active_reported;
	unsigned int active_port;
	unsigned int active_slot;
	hcd_device_state *active_device;

	/*
	 * Conclusao de transferencia a despachar fora do event_lock. O despacho
	 * (hcd_device_continue) pode submeter a transferencia seguinte, esperar
	 * por um comando ou bloquear na enumeracao; com o lock tomado isso
	 * parava o anel de eventos, que e justamente quem entrega as
	 * conclusoes.
	 */
	int pending_signal;
	hcd_device_state *pending_device;
	unsigned int pending_endpoint;
	unsigned int pending_code;
	unsigned int pending_actual;
	int pending_control;

	volatile int command_done;
	volatile unsigned int command_code;
	volatile unsigned int command_slot;

	volatile int transfer_active;
	volatile int transfer_done;
	volatile unsigned int transfer_ticks;
	volatile unsigned int transfer_code;
	volatile unsigned int transfer_actual;
	unsigned int transfer_requested;
	hcd_device_state *transfer_device;
	unsigned int transfer_slot;
	unsigned int transfer_dci;
	unsigned int transfer_endpoint;
	int transfer_control;
	int transfer_in;
	unsigned int control_actual;
	unsigned int control_offset;
	unsigned int last_mode;
	unsigned int last_code;
	unsigned int last_actual;
};

enum {
	XHCI_DATA_NONE = 0,
	XHCI_DATA_CONTROL_IN,
	XHCI_DATA_BULK_IN
};

static struct xhci_controller xhci;

/*
 * Numero de portas com dispositivo no ultimo varrimento feito por
 * xhci_pci_init(). O usbd_i386.c usa-o para decidir se vale a pena tentar o
 * EHCI (que e quem tem os pendrives das portas USB 2.0).
 */
static unsigned int xhci_connected_ports;

extern ddekit_usb_connect_cb connect_cb;

static void xhci_process_events(struct xhci_controller *);
static void xhci_dispatch_pending(struct xhci_controller *);

static uint32_t
xhci_read(struct xhci_controller *controller, unsigned int offset)
{
	return (uint32_t)HCD_RD4(controller->registers, offset);
}

static void
xhci_write(struct xhci_controller *controller, unsigned int offset,
	uint32_t value)
{
	HCD_WR4(controller->registers, offset, value);
}

static void
xhci_write64(struct xhci_controller *controller, unsigned int offset,
	uint64_t value)
{
	xhci_write(controller, offset, (uint32_t)value);
	xhci_write(controller, offset + 4, (uint32_t)(value >> 32));
}

/*
 * Erro de transferencia no ficheiro de diagnostico.
 *
 * usbd_trace() e USB_MSG escrevem ambos em /var/run/girotron-hdc.log (nunca no
 * terminal: PROCEDIMENTO-GERAL.md §1 R1/R2). Sem isto, a razao pela qual a
 * enumeracao para -- sem evento de conclusao, ou com um codigo de erro -- nao
 * ficava registada em lado nenhum, e num PC sem porta serie a unica forma de a
 * ver era correr a sonda a mao. Os dois numeros sao o contexto do erro
 * (slot/dci, codigo/bytes).
 */
static void
xhci_trace_error(const char *text, unsigned int first, unsigned int second)
{
	char line[128];
	int length;

	length = snprintf(line, sizeof(line), "%s %u, %u", text, first, second);
	if (length > 0)
		usbd_trace(line);
}

static void *
xhci_dma_alloc(unsigned long length, hcd_addr *physical)
{
	void *memory;

	memory = hcd_os_dma_alloc(length, physical);
	if (memory == NULL)
		return NULL;
	if ((uint64_t)*physical + length > 0x100000000ULL) {
		hcd_os_dma_free(memory, length);
		USB_MSG("xHCI: DMA region exceeds the i386 32-bit address space");
		return NULL;
	}
	memset(memory, 0, length);
	return memory;
}

static struct xhci_ring *
xhci_ring_alloc(void)
{
	struct xhci_ring *ring;

	ring = calloc(1, sizeof(*ring));
	if (ring == NULL)
		return NULL;
	ring->trbs = xhci_dma_alloc(XHCI_RING_TRBS * sizeof(*ring->trbs),
		&ring->physical);
	if (ring->trbs == NULL) {
		free(ring);
		return NULL;
	}
	ring->cycle = 1;
	ring->trbs[XHCI_RING_USABLE].parameter = ring->physical;
	ring->trbs[XHCI_RING_USABLE].control =
		XHCI_TRB_TYPE(XHCI_TRB_LINK) | XHCI_TRB_TOGGLE_CYCLE |
		XHCI_TRB_CYCLE;
	return ring;
}

static void
xhci_ring_free(struct xhci_ring *ring)
{
	if (ring == NULL)
		return;
	if (ring->trbs != NULL)
		hcd_os_dma_free(ring->trbs,
			XHCI_RING_TRBS * sizeof(*ring->trbs));
	free(ring);
}

static void
xhci_ring_enqueue(struct xhci_ring *ring, uint64_t parameter,
	uint32_t status, uint32_t control)
{
	struct xhci_trb *trb;

	trb = &ring->trbs[ring->enqueue];
	trb->parameter = parameter;
	trb->status = status;
	trb->control = (control & ~XHCI_TRB_CYCLE) | ring->cycle;
	__sync_synchronize();

	ring->enqueue++;
	if (ring->enqueue == XHCI_RING_USABLE) {
		ring->trbs[XHCI_RING_USABLE].control =
			XHCI_TRB_TYPE(XHCI_TRB_LINK) |
			XHCI_TRB_TOGGLE_CYCLE | ring->cycle;
		ring->enqueue = 0;
		ring->cycle ^= 1u;
	}
}

static int
xhci_wait_bits(struct xhci_controller *controller, unsigned int offset,
	uint32_t mask, uint32_t value, unsigned int timeout_ms)
{
	unsigned int i;

	for (i = 0; i < timeout_ms; i++) {
		if ((xhci_read(controller, offset) & mask) == value)
			return EXIT_SUCCESS;
		ddekit_thread_msleep(1);
	}
	return EXIT_FAILURE;
}

/*
 * Extended capability IDs and the USB Legacy Support ownership bits.
 *
 * Firmware keeps the controller while the BIOS owned semaphore is set and
 * keeps SMIs enabled through USBLEGCTLSTS. Touching only the semaphore can
 * still leave firmware SMIs stealing port events, so the handshake below
 * also disables the SMI enables and acknowledges pending SMI status bits.
 */
#define XHCI_EXT_CAP_LEGACY		1u
#define XHCI_LEGSUP_BIOS_OWNED		(1u << 16)
#define XHCI_LEGSUP_OS_OWNED		(1u << 24)
#define XHCI_LEGSUP_CTLSTS		0x04u
#define XHCI_LEGCTLSTS_DISABLE_SMI	0xe0000000u

static void
xhci_legacy_handoff(struct xhci_controller *controller, unsigned int offset)
{
	uint32_t ownership;
	unsigned int wait;

	ownership = xhci_read(controller, offset);
	USB_MSG("xHCI: legacy support at 0x%04x ownership 0x%08x", offset,
		ownership);
	if ((ownership & XHCI_LEGSUP_BIOS_OWNED) == 0) {
		USB_MSG("xHCI: firmware already released the controller");
	} else {
		xhci_write(controller, offset,
			ownership | XHCI_LEGSUP_OS_OWNED);
		for (wait = 0; wait < 1000; wait++) {
			ownership = xhci_read(controller, offset);
			if ((ownership & XHCI_LEGSUP_BIOS_OWNED) == 0)
				break;
			ddekit_thread_msleep(1);
		}
		if ((ownership & XHCI_LEGSUP_BIOS_OWNED) != 0)
			USB_MSG("xHCI: BIOS ownership did not clear after 1s");
		else
			USB_MSG("xHCI: legacy handoff completed in %u ms", wait);
	}
	/* Disable firmware SMIs and acknowledge pending SMI status bits. */
	xhci_write(controller, offset + XHCI_LEGSUP_CTLSTS,
		XHCI_LEGCTLSTS_DISABLE_SMI);
}

static void
xhci_handoff(struct xhci_controller *controller)
{
	unsigned int offset;
	unsigned int i;
	uint32_t capability;

	offset = ((xhci_read(controller, XHCI_CAP_HCCPARAMS) >> 16) & 0xffffu)
		* 4u;
	for (i = 0; offset != 0 && i < 256; i++) {
		if (offset + 8u > controller->bar_size) {
			USB_MSG("xHCI: extended capability 0x%04x outside BAR",
				offset);
			break;
		}
		capability = xhci_read(controller, offset);
		if ((capability & 0xffu) == XHCI_EXT_CAP_LEGACY)
			xhci_legacy_handoff(controller, offset);
		if (((capability >> 8) & 0xffu) == 0)
			break;
		offset += ((capability >> 8) & 0xffu) * 4u;
	}
}

/*
 * Intel chipsets can leave the USB2 ports routed to the companion EHCI
 * controller. The xHCI then reports root ports but no device ever connects,
 * which makes the whole USB stack look dead. XUSB2PR and USB3PRM select the
 * xHCI for each port.
 */
#define XHCI_INTEL_VENDOR_ID		0x8086u
#define XHCI_INTEL_XUSB2PR		0xd0
#define XHCI_INTEL_USB3PRM		0xd4
#define XHCI_INTEL_ROUTE_ALL_PORTS	0xffffu

static void
xhci_intel_port_routing(int bus, int device, int function)
{
	uint32_t vendor = 0;
	uint32_t usb2_routing = 0;
	uint32_t usb3_routing = 0xffffffffu;

	if (ddekit_pci_readl(bus, device, function, 0x00, &vendor) != 0 ||
			(vendor & 0xffffu) != XHCI_INTEL_VENDOR_ID) {
		USB_MSG("xHCI: Intel port routing not applicable (vendor 0x%04x)",
			(unsigned int)(vendor & 0xffffu));
		return;
	}
	if (ddekit_pci_readl(bus, device, function, XHCI_INTEL_XUSB2PR,
			&usb2_routing) != 0 || usb2_routing == 0xffffffffu) {
		USB_MSG("xHCI: Intel USB2 port routing register unavailable");
		return;
	}
	if (ddekit_pci_readl(bus, device, function, XHCI_INTEL_USB3PRM,
			&usb3_routing) != 0)
		usb3_routing = 0xffffffffu;
	USB_MSG("xHCI: Intel port routing USB2=0x%04x USB3=0x%04x",
		(unsigned int)(usb2_routing & 0xffffu),
		(unsigned int)(usb3_routing & 0xffffu));
	if ((usb2_routing & 0xffffu) == XHCI_INTEL_ROUTE_ALL_PORTS &&
			(usb3_routing & 0xffffu) == XHCI_INTEL_ROUTE_ALL_PORTS) {
		USB_MSG("xHCI: every Intel port is already routed to xHCI");
		return;
	}
	if (ddekit_pci_writel(bus, device, function, XHCI_INTEL_XUSB2PR,
			XHCI_INTEL_ROUTE_ALL_PORTS) != 0)
		USB_MSG("xHCI: routing USB2 ports to xHCI failed");
	if (usb3_routing != 0xffffffffu &&
			ddekit_pci_writel(bus, device, function, XHCI_INTEL_USB3PRM,
			XHCI_INTEL_ROUTE_ALL_PORTS) != 0)
		USB_MSG("xHCI: routing USB3 ports to xHCI failed");
	if (ddekit_pci_readl(bus, device, function, XHCI_INTEL_XUSB2PR,
			&usb2_routing) == 0)
		USB_MSG("xHCI: Intel USB2 routing now 0x%04x",
			(unsigned int)(usb2_routing & 0xffffu));
}

static int
xhci_command(struct xhci_controller *controller, uint64_t parameter,
	uint32_t status, uint32_t control, unsigned int *slot)
{
	unsigned int completion;
	clock_t start_tick;
	clock_t current_tick;
	uint64_t timeout_ticks;
	uint32_t controller_status;
	int success;
	int tick_error;

	USB_MSG("xHCI: waiting for command lock (type %u)",
		(control >> 10) & 0x3fu);
	ddekit_sem_down(controller->command_lock);
	USB_MSG("xHCI: command lock acquired (type %u)",
		(control >> 10) & 0x3fu);
	if (getticks(&start_tick) != 0) {
		ddekit_sem_up(controller->command_lock);
		USB_MSG("xHCI: unable to read system ticks for command timeout");
		return EXIT_FAILURE;
	}
	timeout_ticks = ((uint64_t)XHCI_TIMEOUT_MS * sys_hz() + 999u) /
		1000u;
	if (timeout_ticks == 0)
		timeout_ticks = 1;
	controller->command_done = 0;
	controller->command_code = 0;
	controller->command_slot = 0;
	xhci_ring_enqueue(&controller->command_ring, parameter, status,
		control);
	__sync_synchronize();
	xhci_write(controller, controller->doorbells, 0);
	USB_MSG("xHCI: command doorbell rung (type %u)",
		(control >> 10) & 0x3fu);

	tick_error = 0;
	for (;;) {
		xhci_process_events(controller);
		if (controller->command_done)
			break;
		if (getticks(&current_tick) != 0) {
			tick_error = 1;
			break;
		}
		if ((uint64_t)current_tick - (uint64_t)start_tick >=
				timeout_ticks)
			break;
	}
	success = controller->command_done;
	completion = controller->command_code;
	if (slot != NULL)
		*slot = controller->command_slot;
	ddekit_sem_up(controller->command_lock);

	if (tick_error) {
		USB_MSG("xHCI: unable to read system ticks while waiting for "
			"command completion");
		return EXIT_FAILURE;
	}
	if (!success) {
		USB_MSG("xHCI: command timed out (type %u)",
			(control >> 10) & 0x3fu);
		xhci_trace_error("xHCI: command timed out, type/code "
			"(9=enable,11=address,12=configure)", (control >> 10) & 0x3fu,
			completion);
		controller_status = xhci_read(controller, controller->operational +
			XHCI_OP_USBSTS);
		if (controller_status & XHCI_STS_HOST_CONTROLLER_ERROR)
			USB_MSG("xHCI: host controller error (HCE) is set");
		if (controller_status & XHCI_STS_CONTROLLER_NOT_READY)
			USB_MSG("xHCI: controller-not-ready (CNR) is set");
		USB_MSG("xHCI: CRCR=%08x:%08x USBSTS=%08x ERDP=%08x:%08x",
			xhci_read(controller, controller->operational +
			XHCI_OP_CRCR + 4),
			xhci_read(controller, controller->operational +
			XHCI_OP_CRCR),
			controller_status,
			xhci_read(controller, controller->runtime +
			XHCI_RT_IR0 + XHCI_RT_ERDP + 4),
			xhci_read(controller, controller->runtime +
			XHCI_RT_IR0 + XHCI_RT_ERDP));
		USB_MSG("xHCI: command TRB=%08x event[0]=%08x/%08x cycle=%u",
			controller->command_ring.trbs[0].control,
			((struct xhci_trb *)controller->event_memory)
			[controller->event_dequeue].control,
			((struct xhci_trb *)controller->event_memory)
			[controller->event_dequeue].status,
			controller->event_cycle);
		return EXIT_FAILURE;
	}
	if (completion != XHCI_CC_SUCCESS) {
		USB_MSG("xHCI: command type %u failed, completion code %u",
			(control >> 10) & 0x3fu, completion);
		xhci_trace_error("xHCI: command failed, type/code "
			"(9=enable,11=address,12=configure)", (control >> 10) & 0x3fu,
			completion);
		return EXIT_FAILURE;
	}
	return EXIT_SUCCESS;
}

static void
xhci_ack_port(struct xhci_controller *controller, unsigned int port,
	uint32_t status)
{
	uint32_t preserve;
	uint32_t clear;

	/*
	 * Nao repor PLS: no xHCI os bits de estado do link sao RWS e so
	 * aceitam valores concretos (0 = U0, 3 = U3, ...). Repor um PLS=7
	 * (Polling) de uma porta a treinar, como se fazia aqui, podia deixar o
	 * controlador num estado que nunca sai do sitio -- foi o quadro da
	 * porta 4 do HP na imagem kk.
	 */
	preserve = status & (XHCI_PORT_PP | XHCI_PORT_PIC_MASK);
	clear = status & XHCI_PORT_CHANGE_MASK;
	xhci_write(controller, controller->operational +
		XHCI_OP_PORTSC(port), preserve | clear);
}

static int
xhci_reset_port(struct xhci_controller *controller, unsigned int port)
{
	unsigned int offset;
	unsigned int i;
	uint32_t status;
	uint32_t write_value;

	offset = controller->operational + XHCI_OP_PORTSC(port);
	status = xhci_read(controller, offset);
	if ((status & XHCI_PORT_CCS) == 0)
		return EXIT_FAILURE;

	if (status & XHCI_PORT_CHANGE_MASK)
		xhci_ack_port(controller, port, status);
	write_value = status & (XHCI_PORT_PP | XHCI_PORT_PIC_MASK);
	if ((status & XHCI_PORT_PR) == 0)
		write_value |= XHCI_PORT_PR;
	xhci_write(controller, offset, write_value);

	for (i = 0; i < 1000; i++) {
		status = xhci_read(controller, offset);
		if ((status & XHCI_PORT_PR) == 0 &&
				(status & XHCI_PORT_PED) != 0) {
			xhci_ack_port(controller, port, status);
			return EXIT_SUCCESS;
		}
		ddekit_thread_msleep(1);
	}
	USB_MSG("xHCI: root port %u reset timed out", port);
	return EXIT_FAILURE;
}

static void
xhci_free_slot(struct xhci_controller *controller, unsigned int slot_id)
{
	struct xhci_slot *slot;
	unsigned int ep;

	if (slot_id == 0 || slot_id > controller->max_slots)
		return;
	slot = &controller->slots[slot_id];
	for (ep = 0; ep < 32; ep++) {
		xhci_ring_free(slot->endpoint[ep]);
		slot->endpoint[ep] = NULL;
	}
	if (slot->input_context != NULL)
		hcd_os_dma_free(slot->input_context,
			(controller->context_size * (XHCI_CONTEXTS + 1u)));
	if (slot->output_context != NULL)
		hcd_os_dma_free(slot->output_context,
			(controller->context_size * XHCI_CONTEXTS));
	if (controller->dcbaa_memory != NULL)
		((uint64_t *)controller->dcbaa_memory)[slot_id] = 0;
	memset(slot, 0, sizeof(*slot));
}

static int
xhci_address_device(struct xhci_controller *controller, int block_set)
{
	struct xhci_slot *slot;
	uint32_t *input_control;
	void *input_slot;
	void *input_ep0;
	void *output_slot;
	void *output_ep0;
	unsigned int ctx;
	uint32_t control;

	if (controller->active_slot == 0)
		return EXIT_FAILURE;
	slot = &controller->slots[controller->active_slot];
	ctx = controller->context_size;
	memset(slot->input_context, 0, ctx * (XHCI_CONTEXTS + 1u));
	input_control = slot->input_context;
	input_slot = (char *)slot->input_context + ctx;
	input_ep0 = (char *)slot->input_context + 2u * ctx;
	output_slot = slot->output_context;
	output_ep0 = (char *)slot->output_context + ctx;
	input_control[1] = (1u << 0) | (1u << 1);
	memcpy(input_slot, output_slot, ctx);
	memcpy(input_ep0, output_ep0, ctx);

	control = XHCI_TRB_TYPE(XHCI_TRB_ADDRESS_DEVICE) |
		(controller->active_slot << 24);
	if (block_set)
		control |= 1u << 9;
	return xhci_command(controller, slot->input_physical, 0, control,
		NULL);
}

static int
xhci_enable_device(struct xhci_controller *controller)
{
	struct xhci_slot *slot;
	uint32_t *input_control;
	uint32_t *slot_context;
	uint32_t *ep0_context;
	uint32_t *output_context;
	uint32_t status;
	unsigned int slot_id;
	unsigned int speed_id;
	unsigned int ctx;
	unsigned int port;
	unsigned int mps;

	port = controller->active_port;
	if (port == 0 || port > controller->max_ports)
		return EXIT_FAILURE;
	for (slot_id = 1; slot_id <= controller->max_slots; slot_id++) {
		slot = &controller->slots[slot_id];
		if (slot->port == port && slot->input_context != NULL) {
			controller->active_slot = slot_id;
			return EXIT_SUCCESS;
		}
	}
	/*
	 * NAO repetir aqui o reset da porta: o xhci_reset_port() ja foi feito
	 * em xhci_reset_device() e no varrimento das portas (eram TRES resets
	 * por dispositivo). Repetir o reset depois de o HCD ter aberto o slot
	 * deixava o primeiro TRB do EP0 por executar -- e o sintoma exacto das
	 * sondas de 12:39 e 13:25 no HP: "control submit ... address 0 length
	 * 18" seguido de "transfer timeout slot 1 dci 1" (nenhum evento).
	 */
	status = xhci_read(controller, controller->operational +
		XHCI_OP_PORTSC(port));
	speed_id = (status & XHCI_PORT_SPEED_MASK) >> 10;
	if (speed_id < 1u || speed_id > 3u) {
		USB_MSG("xHCI: unsupported root port speed ID %u on port %u "
			"(PORTSC=0x%08x)", speed_id, port, status);
		return EXIT_FAILURE;
	}
	USB_MSG("xHCI: root port %u speed ID %u (MPS %u)", port, speed_id,
		speed_id == 3u ? 64u : 8u);
	USB_MSG("xHCI: requesting Enable Slot");
	if (xhci_command(controller, 0, 0,
			XHCI_TRB_TYPE(XHCI_TRB_ENABLE_SLOT), &slot_id) !=
			EXIT_SUCCESS)
		return EXIT_FAILURE;
	if (slot_id == 0 || slot_id > controller->max_slots) {
		USB_MSG("xHCI: controller returned invalid slot ID %u", slot_id);
		return EXIT_FAILURE;
	}

	slot = &controller->slots[slot_id];
	memset(slot, 0, sizeof(*slot));
	slot->port = port;
	slot->speed_id = speed_id;
	ctx = controller->context_size;
	slot->input_context = xhci_dma_alloc(ctx * (XHCI_CONTEXTS + 1u),
		&slot->input_physical);
	slot->output_context = xhci_dma_alloc(ctx * XHCI_CONTEXTS,
		&slot->output_physical);
	slot->endpoint[1] = xhci_ring_alloc();
	if (slot->input_context == NULL || slot->output_context == NULL ||
			slot->endpoint[1] == NULL) {
		controller->active_slot = slot_id;
		xhci_free_slot(controller, slot_id);
		(void)xhci_command(controller, 0, 0,
			XHCI_TRB_TYPE(XHCI_TRB_DISABLE_SLOT) |
			(slot_id << 24), NULL);
		controller->active_slot = 0;
		return EXIT_FAILURE;
	}

	controller->active_slot = slot_id;
	((uint64_t *)controller->dcbaa_memory)[slot_id] =
		slot->output_physical;
	__sync_synchronize();

	input_control = slot->input_context;
	slot_context = (uint32_t *)((char *)slot->input_context + ctx);
	ep0_context = (uint32_t *)((char *)slot->input_context + 2u * ctx);
	input_control[1] = (1u << 0) | (1u << 1);

	mps = speed_id == 3 ? 64u : 8u;
	slot_context[0] = (speed_id << XHCI_SLOT_SPEED_SHIFT) |
		(1u << XHCI_CONTEXT_ENTRIES_SHIFT);
	slot_context[1] = port << XHCI_SLOT_ROOT_PORT_SHIFT;
	/*
	 * Endpoint State = 1 (Running) no dword 0 do EP0 context.
	 *
	 * Sem isto o campo fica 0 (Disabled) -- foi o que o dump "ep0 ctx ...
	 * 00000000 00400026 ..." mostrou no HP -- e um EP0 desactivado no Input
	 * Context do Address Device nao e posto em funcionamento: o controlador
	 * aceita o comando, mas *ignora todos os TRBs do EP0*. O resultado e o
	 * "transfer timeout slot 1 dci 1" sem um unico evento de transferencia,
	 * por mais que o ISP, o TD Size, o MPS ou o doorbell estejam certos.
	 * (xHCI 1.1, 6.2.3: "Endpoint State ... Running" e o unico valor que
	 * arma o endpoint.)
	 */
	ep0_context[0] = 1u;	/* Endpoint State = Running (xHCI 1.1, 6.2.3) */
	ep0_context[1] = XHCI_EP_CERR | (4u << XHCI_EP_TYPE_SHIFT) |
		(mps << XHCI_EP_MPS_SHIFT);
	ep0_context[2] = (uint32_t)slot->endpoint[1]->physical | 1u;
	ep0_context[3] = 0;
	ep0_context[4] = 8u;
	/*
	 * Dump de diagnostico (imagem de diagnostico): sem isto nao havia como
	 * ver no HP se o slot/EP0 ficaram bem programados quando o primeiro
	 * TRB de EP0 nao e executado ("transfer timeout slot 1 dci 1").
	 */
	USB_MSG("xHCI: ep0 ctx slot %u speed %u mps %u: %08x %08x %08x "
		"%08x %08x", slot_id, speed_id, mps, ep0_context[0],
		ep0_context[1], ep0_context[2], ep0_context[3],
		ep0_context[4]);
	USB_MSG("xHCI: slot ctx: %08x %08x", slot_context[0],
		slot_context[1]);

	/*
	 * BSR (Block Set Address Request, bit 9 do control) = 0: e o
	 * Address Device "a serio" -- o controlador faz o SET_ADDRESS e
	 * arma o EP0 no endereco atribuido. Com BSR=1 o dispositivo fica no
	 * estado Default (endereco 0) e nos FCH da AMD (0x1022:0x7814) o EP0
	 * NAO fica armado: os TRBs de controlo entram no ring e nunca geram
	 * evento -- "transfer timeout slot 1 dci 1" na sonda de 28-11-2026
	 * 16:34, ja com o Endpoint State = Running no contexto e o EP0
	 * dequeue pointer correcto (01297001). O Linux tambem usa BSR=0.
	 */
	slot->address = slot_id;
	if (xhci_command(controller, slot->input_physical, 0,
			XHCI_TRB_TYPE(XHCI_TRB_ADDRESS_DEVICE) |
			(slot_id << 24), NULL) != EXIT_SUCCESS) {
		(void)xhci_command(controller, 0, 0,
			XHCI_TRB_TYPE(XHCI_TRB_DISABLE_SLOT) |
			(slot_id << 24), NULL);
		xhci_free_slot(controller, slot_id);
		controller->active_slot = 0;
		return EXIT_FAILURE;
	}
	USB_MSG("xHCI: enabled slot %u for root port %u (speed ID %u)",
		slot_id, port, speed_id);
	/*
	 * Diagnostico (imagem de diagnostico): o dump "ep0 ctx" acima e o
	 * buffer de INPUT -- o que o software escreveu. Este e o OUTPUT, o
	 * que o controlador guardou. Se o EP0 do output ficar a zero (ou o
	 * dequeue pointer nao for o do ring) o endpoint nao foi armado e os
	 * TRBs de controlo nunca geram evento.
	 */
	output_context = (uint32_t *)slot->output_context;
	USB_MSG("xHCI: out slot ctx: %08x %08x %08x %08x",
		output_context[0], output_context[1], output_context[2],
		output_context[3]);
	USB_MSG("xHCI: out ep0 ctx: %08x %08x %08x %08x %08x",
		output_context[ctx / 4u], output_context[ctx / 4u + 1u],
		output_context[ctx / 4u + 2u], output_context[ctx / 4u + 3u],
		output_context[ctx / 4u + 4u]);
	return EXIT_SUCCESS;
}

static int
xhci_configure_endpoint(struct xhci_controller *controller,
	hcd_datarequest *request)
{
	struct xhci_slot *slot;
	struct xhci_ring *ring;
	uint32_t *input_control;
	uint32_t *input_slot;
	uint32_t *input_endpoint;
	uint32_t *output_slot;
	unsigned int dci;
	unsigned int ctx;
	unsigned int entries;
	unsigned int type;
	unsigned int interval;
	unsigned int packet_size;
	unsigned int slot_id;

	slot_id = controller->active_slot;
	if (slot_id == 0 || slot_id > controller->max_slots)
		return EXIT_FAILURE;
	dci = XHCI_DCI(slot_id, request->endpoint,
		request->direction == HCD_DIRECTION_IN);
	if (dci < 2 || dci > 31)
		return EXIT_FAILURE;
	slot = &controller->slots[slot_id];
	if (slot->endpoint[dci] != NULL)
		return EXIT_SUCCESS;

	ring = xhci_ring_alloc();
	if (ring == NULL)
		return EXIT_FAILURE;
	slot->endpoint[dci] = ring;
	ctx = controller->context_size;
	memset(slot->input_context, 0, ctx * (XHCI_CONTEXTS + 1u));
	input_control = slot->input_context;
	input_slot = (uint32_t *)((char *)slot->input_context + ctx);
	input_endpoint = (uint32_t *)((char *)slot->input_context +
		(dci + 1u) * ctx);
	output_slot = slot->output_context;
	memcpy(input_slot, output_slot, ctx);

	entries = (output_slot[0] >> XHCI_CONTEXT_ENTRIES_SHIFT) & 0x1fu;
	if (entries < dci)
		entries = dci;
	input_slot[0] &= ~(0x1fu << XHCI_CONTEXT_ENTRIES_SHIFT);
	input_slot[0] |= entries << XHCI_CONTEXT_ENTRIES_SHIFT;
	input_control[1] = (1u << 0) | (1u << dci);

	if (request->type == HCD_TRANSFER_BULK)
		type = request->direction == HCD_DIRECTION_IN ? 6u : 2u;
	else if (request->type == HCD_TRANSFER_INTERRUPT)
		type = request->direction == HCD_DIRECTION_IN ? 7u : 3u;
	else {
		xhci_ring_free(slot->endpoint[dci]);
		slot->endpoint[dci] = NULL;
		return EXIT_FAILURE;
	}
	interval = 0;
	if (request->type == HCD_TRANSFER_INTERRUPT) {
		unsigned int microframes;

		if (request->interval == 0) {
			USB_MSG("xHCI: interrupt endpoint has zero interval");
			xhci_ring_free(slot->endpoint[dci]);
			slot->endpoint[dci] = NULL;
			return EXIT_FAILURE;
		}
		if (request->speed == HCD_SPEED_HIGH) {
			if (request->interval > 16) {
				USB_MSG("xHCI: invalid high-speed interval %u",
					request->interval);
				xhci_ring_free(slot->endpoint[dci]);
				slot->endpoint[dci] = NULL;
				return EXIT_FAILURE;
			}
			interval = request->interval - 1u;
		} else if (request->speed == HCD_SPEED_FULL ||
				request->speed == HCD_SPEED_LOW) {
			microframes = request->interval * 8u;
			while (microframes > 1u) {
				microframes >>= 1;
				interval++;
			}
			if (interval > 15u) {
				USB_MSG("xHCI: invalid full/low-speed interval %u",
					request->interval);
				xhci_ring_free(slot->endpoint[dci]);
				slot->endpoint[dci] = NULL;
				return EXIT_FAILURE;
			}
		} else {
			USB_MSG("xHCI: unsupported interrupt endpoint speed %u",
				request->speed);
			xhci_ring_free(slot->endpoint[dci]);
			slot->endpoint[dci] = NULL;
			return EXIT_FAILURE;
		}
	}
	packet_size = request->max_packet_size & 0x7ffu;
	/* Endpoint State = Running (ver o comentario do EP0 em xhci_enable_device). */
	input_endpoint[0] = interval << XHCI_EP_INTERVAL_SHIFT;
	input_endpoint[1] = XHCI_EP_CERR | (type << XHCI_EP_TYPE_SHIFT) |
		(packet_size << XHCI_EP_MPS_SHIFT);
	input_endpoint[2] = (uint32_t)ring->physical | 1u;
	input_endpoint[3] = 0;
	input_endpoint[4] = packet_size;
	/*
	 * Endpoint State = 1 (Running). A linha do `interval` pertence ao hunk do
	 * patch minix-3.3.0-xhci-interrupt-interval, por isso o estado e posto
	 * aqui: um endpoint de dados com EP State = 0 (Disabled) nunca executa os
	 * TRBs (o Configure Endpoint e aceite, mas os transfers ficam calados).
	 * Mesma causa do `ep0 ctx ... 00000000` corrigido em xhci_enable_device.
	 */
	input_endpoint[0] |= 1u;

	if (xhci_command(controller, slot->input_physical, 0,
			XHCI_TRB_TYPE(XHCI_TRB_CONFIGURE_ENDPOINT) |
			(slot_id << 24), NULL) != EXIT_SUCCESS) {
		xhci_ring_free(slot->endpoint[dci]);
		slot->endpoint[dci] = NULL;
		return EXIT_FAILURE;
	}
	return EXIT_SUCCESS;
}

static void
xhci_signal_endpoint(struct xhci_controller *controller,
	unsigned int endpoint)
{
	usbd_trace("xHCI: signaling endpoint");
	hcd_device_state *device;

	device = controller->driver.active_device;
	if (device != NULL) {
		hcd_device_continue(device, HCD_EVENT_ENDPOINT,
			(hcd_reg1)endpoint);
		usbd_trace("xHCI: endpoint event dispatched");
	} else {
		usbd_trace("xHCI: no active device for endpoint signal");
	}
}

static void
xhci_signal_device_endpoint(struct xhci_controller *controller,
	hcd_device_state *device, unsigned int endpoint)
{
	if (device != NULL)
		hcd_device_continue(device, HCD_EVENT_ENDPOINT,
			(hcd_reg1)endpoint);
	else
		USB_MSG("xHCI: endpoint completion has no device");
	(void)controller;
}

/*
 * Despacha a conclusao de uma transferencia FORA do event_lock.
 *
 * hcd_device_continue() corre o estado do dispositivo: pode submeter a
 * transferencia seguinte, esperar pelo fim de um comando (xhci_command() le o
 * anel de eventos) ou bloquear na enumeracao do proximo passo. Se isto
 * corresse com o event_lock tomado, a thread que le o anel ficava a espera de
 * um evento que so ela podia entregar -- era o "HCD: requesting device
 * descriptor" seguido de silencio. Por isso a conclusao e guardada no
 * controlador e despachada aqui, depois de libertar o lock.
 */
static void
xhci_dispatch_pending(struct xhci_controller *controller)
{
	hcd_device_state *device;
	unsigned int endpoint;
	unsigned int code;
	unsigned int actual;
	int control;

	ddekit_sem_down(controller->event_lock);
	if (!controller->pending_signal) {
		ddekit_sem_up(controller->event_lock);
		return;
	}
	device = controller->pending_device;
	endpoint = controller->pending_endpoint;
	code = controller->pending_code;
	actual = controller->pending_actual;
	control = controller->pending_control;
	controller->pending_signal = 0;
	controller->pending_device = NULL;
	ddekit_sem_up(controller->event_lock);

	/* Diagnostico fora do lock: escreve em ficheiro e no serial. */
	xhci_trace_error(control ?
		"xHCI: control completion code/actual (1=OK, 13=short)" :
		"xHCI: bulk completion code/actual (1=OK, 13=short)",
		code, actual);
	xhci_signal_device_endpoint(controller, device, endpoint);
}

/*
 * Espera sincrona pela transferencia (diagnostico/correcao 2026-11-26).
 *
 * O worker de eventos do xHCI fica preso em ddekit_thread_msleep() assim que a
 * enumeracao comeca (ver continuar-projeto.md, rondas l-m-n): ninguem le o anel
 * de eventos, o evento de conclusao nao chega e o timeout contado pelo worker
 * tambem nao. Em vez de depender dessa thread, a thread que submeteu a
 * transferencia processa o anel -- exactamente o que xhci_command() ja faz com
 * sucesso para os comandos. No fim, a conclusao e despachada fora do
 * event_lock; se nao houver nenhuma espera activa, hcd_device_continue() deixa
 * o evento de endpoint pendente e o hcd_device_wait() seguinte nao bloqueia.
 */
/*
 * Tecto de espera de um URB de interrupcao.
 *
 * Base 30 ms, mas nunca menos do que o bInterval do endpoint: um dispositivo
 * que so responde a cada N ms nao pode ser dado como perdido antes disso. O
 * bInterval vem em ms nos dispositivos full/low-speed e em 2^(n-1)
 * microframes (125 us) nos high-speed. Tecto maximo igual ao de hoje (250 ms)
 * para nunca ficar pior do que estava.
 */
static unsigned int
xhci_interrupt_timeout(hcd_datarequest *request)
{
	unsigned int interval;
	unsigned int ms;

	interval = request->interval;
	if (interval == 0)
		interval = 1;
	if (request->speed == HCD_SPEED_HIGH) {
		if (interval > 16u)
			interval = 16u;
		ms = (1u << (interval - 1u)) / 8u;
		if (ms == 0)
			ms = 1;
	} else {
		ms = interval;
	}
	if (ms < XHCI_INT_TIMEOUT_MS)
		ms = XHCI_INT_TIMEOUT_MS;
	if (ms > 250u)
		ms = 250u;
	return ms;
}

/* Registo do bInterval (limitado, uma linha por endpoint ate 8). */
static void
xhci_log_interval(hcd_datarequest *request, unsigned int timeout_ms)
{
	static unsigned int logged;
	char line[96];

	if (logged >= 8u)
		return;
	logged++;
	if (snprintf(line, sizeof(line),
		"xHCI: int endpoint/interval %u/%u %u ms",
		(unsigned int)request->endpoint, (unsigned int)request->interval,
		timeout_ms) > 0)
		usbd_trace(line);
}

static void
xhci_wait_transfer(struct xhci_controller *controller, unsigned int timeout_ms)
{
	clock_t start_tick;
	clock_t current_tick;
	uint64_t timeout_ticks;
	int timed_out;
	unsigned int spins;

	timed_out = 0;
	spins = 0;
	if (getticks(&start_tick) != 0) {
		controller->transfer_active = 0;
		controller->last_code = 0;
		timed_out = 1;
	} else {
		timeout_ticks = ((uint64_t)timeout_ms * sys_hz() + 999u) /
			1000u;
		if (timeout_ticks == 0)
			timeout_ticks = 1;
		while (controller->transfer_active) {
			xhci_process_events(controller);
			if (!controller->transfer_active)
				break;
			/*
			 * Ceder o processador e, a partir de umas voltas, DORMIR
			 * (correcao 2026-11-29). Esta thread corre a prioridade 2,
			 * ACIMA da dispatcher (prio 0), que e quem recebe as
			 * mensagens do MINIX, enfileira os URBs dos drivers e
			 * acorda as threads adormecidas.
			 *
			 * Antes cedia-se sempre sem dormir: num URB de interrupcao
			 * sem dados (teclado/rato parado) o laco gasta os 30 ms do
			 * timeout a girar, e com dois dispositivos o usbd fica a
			 * 100% numa thread de prioridade alta. A dispatcher deixa
			 * de correr e o teclado/rato trava alguns segundos depois
			 * do arranque -- em qualquer controlador (o mesmo padrao
			 * existe no EHCI e no OHCI, corrigidos no mesmo dia).
			 *
			 * As primeiras voltas continuam sem dormir para nao atrasar
			 * a enumeracao e as transferencias curtas; depois dorme-se
			 * 1 ms por volta, o que liberta a CPU nos timeouts.
			 */
			if (++spins <= 32u)
				ddekit_thread_schedule();
			else
				ddekit_thread_msleep(1);
			if (getticks(&current_tick) != 0) {
				controller->transfer_active = 0;
				controller->last_code = 0;
				timed_out = 1;
				break;
			}
			if ((uint64_t)current_tick - (uint64_t)start_tick >=
					timeout_ticks) {
				controller->transfer_active = 0;
				controller->transfer_done = 1;
				controller->last_code = 0;
				controller->last_actual = 0;
				timed_out = 1;
				break;
			}
		}
	}

	if (timed_out) {
		USB_MSG("xHCI: transfer timeout slot %u dci %u",
			controller->transfer_slot, controller->transfer_dci);
		/*
		 * Estado no instante do timeout: PORTSC mostra se a porta caiu
		 * do U0, e o EP0 dequeue do OUTPUT mostra se o controlador
		 * consumiu o TRB (se avancou, executou e a resposta do
		 * dispositivo e que faltou; se nao avancou, nao o leu).
		 */
		{
			struct xhci_slot *timeout_slot = NULL;
			uint32_t *timeout_output = NULL;

			if (controller->transfer_slot != 0 &&
					controller->transfer_slot <=
					controller->max_slots)
				timeout_slot = &controller->slots[
					controller->transfer_slot];
			if (timeout_slot != NULL)
				timeout_output =
					(uint32_t *)timeout_slot->output_context;
			USB_MSG("xHCI: timeout state PORTSC=%08x USBSTS=%08x "
				"ep0 dequeue=%08x",
				controller->active_port != 0 ?
				xhci_read(controller, controller->operational +
					XHCI_OP_PORTSC(controller->active_port)) : 0u,
				xhci_read(controller, controller->operational +
					XHCI_OP_USBSTS),
				timeout_output != NULL ?
				timeout_output[controller->context_size / 4u + 2u] :
				0u);
		}
		xhci_trace_error("xHCI: transfer timeout, no completion "
			"event, slot/dci", controller->transfer_slot,
			controller->transfer_dci);
		/*
		 * Acorda (ou deixa pendente) o evento de endpoint para o
		 * hcd_device_wait() seguinte nao ficar preso.
		 */
		xhci_signal_device_endpoint(controller,
			controller->driver.active_device,
			controller->transfer_endpoint);
		return;
	}

	/*
	 * Sucesso: xhci_process_events() ja despachou a conclusao (e deixou o
	 * evento de endpoint pendente). Esta chamada e inofensiva e cobre o caso
	 * de a conclusao ter chegado por outro caminho.
	 */
	xhci_dispatch_pending(controller);
}

static int
xhci_submit_control(struct xhci_controller *controller,
	hcd_ctrlrequest *setup)
{
	struct xhci_slot *slot;
	struct xhci_ring *ring;
	uint64_t setup_bytes;
	uint32_t setup_control;
	uint32_t status_control;
	unsigned int length;
	int direction_in;

	if (controller->active_slot == 0) {
		USB_MSG("xHCI: control submission rejected: no active slot");
		usbd_trace("xHCI: control submission rejected: no active slot");
		return EXIT_FAILURE;
	}
	slot = &controller->slots[controller->active_slot];
	ring = slot->endpoint[1];
	if (ring == NULL) {
		USB_MSG("xHCI: control submission rejected: no EP0 ring for slot %u",
			controller->active_slot);
		usbd_trace("xHCI: control submission rejected: no EP0 ring");
		return EXIT_FAILURE;
	}
	length = setup->wLength;
	direction_in = (setup->bRequestType & 0x80u) != 0;
	if (length > XHCI_DMA_BUFFER_SIZE)
		return EXIT_FAILURE;
	if (length != 0 && !direction_in) {
		USB_MSG("xHCI: control OUT data is unsupported by the generic HCD");
		return EXIT_FAILURE;
	}

	setup_bytes = 0;
	memcpy(&setup_bytes, setup, sizeof(*setup));
	setup_control = XHCI_TRB_TYPE(XHCI_TRB_SETUP_STAGE) |
		XHCI_TRB_CHAIN | XHCI_TRB_IDT;
	if (length != 0)
		setup_control |= ((direction_in ? 3u : 2u) << 16);
	xhci_ring_enqueue(ring, setup_bytes, 8u, setup_control);
	/* Dump de diagnostico do TRB de setup (ver o comentario do ep0 ctx). */
	USB_MSG("xHCI: setup trb ctl 0x%08x bytes %u enqueue %u cycle %u "
		"ring 0x%08x", setup_control, length, ring->enqueue,
		ring->cycle, (unsigned int)ring->physical);

	if (length != 0) {
		/*
		 * TD Size = pacotes que faltam depois deste (ceil(len/mps)-1,
		 * tecto 31). Um descritor de 18 bytes num dispositivo de
		 * velocidade baixa/completa vai em tres pacotes de 8: com
		 * TD Size=0 o controlador planeia um pacote e desalinha o resto.
		 *
		 * ISP: o ultimo pacote e curto (2 bytes de 18) e sem
		 * Interrupt-on-Short-Packet o TD nao termina -- foi o
		 * "transfer timeout slot 1 dci 1" da sonda das 12:39 (pendrive
		 * a speed ID 3). Esteve retirado na mm13-16 porque na mm11/12
		 * dava babble; a causa do babble era o MPS=8 lido antes do
		 * reset da porta (corrigido em xhci_enable_device), nao o ISP.
		 */
		unsigned int mps;
		unsigned int packets;
		uint32_t td_size;

		mps = controller->active_device != NULL ?
			controller->active_device->max_packet_size : 0u;
		if (mps == 0u)
			mps = 8u;
		packets = (length + mps - 1u) / mps;
		if (packets == 0u)
			packets = 1u;
		td_size = packets > 1u ? (packets - 1u) : 0u;
		if (td_size > 31u)
			td_size = 31u;
		xhci_ring_enqueue(ring, controller->data_physical, length,
			XHCI_TRB_TYPE(XHCI_TRB_DATA_STAGE) |
			XHCI_TRB_CHAIN | (td_size << 17) |
			(direction_in ?
				(XHCI_TRB_DIRECTION_IN | XHCI_TRB_ISP) : 0));
	}

	status_control = XHCI_TRB_TYPE(XHCI_TRB_STATUS_STAGE) |
		XHCI_TRB_IOC |
		(direction_in ? 0 : XHCI_TRB_DIRECTION_IN);
	/* O control IN usa o mesmo buffer DMA global. */
	controller->transfer_active = 1;
	controller->transfer_done = 0;
	controller->transfer_ticks = 0;
	controller->transfer_code = 0;
	controller->transfer_actual = 0;
	USB_MSG("xHCI: control submit slot %u port %u address %u length %u",
		controller->active_slot, controller->active_port,
		slot->address, length);
	xhci_trace_error("xHCI: control submit slot/port",
		controller->active_slot, controller->active_port);
	xhci_trace_error("xHCI: control submit address/length",
		(unsigned int)slot->address, length);
	controller->transfer_requested = length;
	controller->transfer_device = controller->driver.active_device;
	controller->transfer_slot = controller->active_slot;
	controller->transfer_dci = 1;
	controller->transfer_endpoint = 0;
	controller->transfer_control = 1;
	controller->transfer_in = direction_in;
	controller->last_mode = direction_in ? XHCI_DATA_CONTROL_IN :
		XHCI_DATA_NONE;
	controller->control_actual = 0;
	controller->control_offset = 0;
	xhci_ring_enqueue(ring, 0, 0, status_control);
	__sync_synchronize();
	xhci_write(controller, controller->doorbells +
		(controller->active_slot * 4u), 1u);
	/*
	 * Processa o anel nesta thread ate a transferencia terminar (o worker
	 * de eventos esta preso -- ver xhci_wait_transfer()).
	 */
	xhci_wait_transfer(controller, XHCI_TIMEOUT_MS);
	return EXIT_SUCCESS;
}

static int
xhci_submit_bulk(struct xhci_controller *controller,
	hcd_datarequest *request)
{
	struct xhci_slot *slot;
	struct xhci_ring *ring;
	unsigned int dci;
	unsigned int length;
	int direction_in;

	if (xhci_configure_endpoint(controller, request) != EXIT_SUCCESS)
		return EXIT_FAILURE;
	direction_in = request->direction == HCD_DIRECTION_IN;
	dci = XHCI_DCI(controller->active_slot, request->endpoint,
		direction_in);
	slot = &controller->slots[controller->active_slot];
	ring = slot->endpoint[dci];
	if (ring == NULL)
		return EXIT_FAILURE;

	if (direction_in) {
		length = request->data_left > (int)XHCI_DMA_BUFFER_SIZE ?
			XHCI_DMA_BUFFER_SIZE : (unsigned int)request->data_left;
	} else {
		length = request->data_left > (int)request->max_packet_size ?
			request->max_packet_size : (unsigned int)request->data_left;
		if (length > XHCI_DMA_BUFFER_SIZE)
			return EXIT_FAILURE;
		memcpy(controller->data_memory, request->data, length);
	}
	usbd_trace(direction_in ?
		"xHCI: submit bulk IN" : "xHCI: submit bulk OUT");
	controller->transfer_active = 1;
	controller->transfer_done = 0;
	controller->transfer_ticks = 0;
	controller->transfer_code = 0;
	controller->transfer_actual = 0;
	controller->transfer_requested = length;
	controller->transfer_device = controller->driver.active_device;
	controller->transfer_slot = controller->active_slot;
	controller->transfer_dci = dci;
	controller->transfer_endpoint = request->endpoint;
	controller->transfer_control = 0;
	controller->transfer_in = direction_in;
	controller->last_mode = direction_in ? XHCI_DATA_BULK_IN :
		XHCI_DATA_NONE;
	{
		/*
		 * TD Size (pacotes que faltam depois deste) para o controlador
		 * saber que o TD pode levar varios pacotes. Numa leitura de
		 * massa de 512 bytes com MPS 64 sao 8 pacotes.
		 */
		unsigned int mps;
		unsigned int packets;
		uint32_t td_size;

		mps = request->max_packet_size;
		if (mps == 0u)
			mps = 8u;
		packets = (length + mps - 1u) / mps;
		if (packets == 0u)
			packets = 1u;
		td_size = packets > 1u ? (packets - 1u) : 0u;
		if (td_size > 31u)
			td_size = 31u;
		xhci_ring_enqueue(ring, controller->data_physical, length,
			XHCI_TRB_TYPE(XHCI_TRB_NORMAL) | XHCI_TRB_IOC |
			(td_size << 17) |
			(direction_in ? XHCI_TRB_ISP : 0));
	}
	__sync_synchronize();
	xhci_write(controller, controller->doorbells +
		(controller->active_slot * 4u), dci);
	/*
	 * Processa o anel nesta thread ate o pacote bulk terminar (o worker de
	 * eventos esta preso -- ver xhci_wait_transfer()).
	 */
	if (request->type == HCD_TRANSFER_INTERRUPT) {
		unsigned int int_timeout = xhci_interrupt_timeout(request);

		xhci_log_interval(request, int_timeout);
		xhci_wait_transfer(controller, int_timeout);
	} else {
		xhci_wait_transfer(controller, XHCI_TIMEOUT_MS);
	}
	return EXIT_SUCCESS;
}

static unsigned int
xhci_port_for_device(struct xhci_controller *controller,
	hcd_device_state *device)
{
	unsigned int index;

	if (device == NULL)
		return 0;
	for (index = 0; index < controller->max_ports; index++) {
		if (controller->driver.port_device[index] == device)
			return index + 1u;
	}
	return 0;
}

static unsigned int
xhci_slot_for_port(struct xhci_controller *controller, unsigned int port)
{
	unsigned int slot_id;

	for (slot_id = 1; slot_id <= controller->max_slots; slot_id++) {
		if (controller->slots[slot_id].port == port &&
				controller->slots[slot_id].input_context != NULL)
			return slot_id;
	}
	return 0;
}

static unsigned int
xhci_slot_for_address(struct xhci_controller *controller,
	unsigned int address)
{
	unsigned int slot_id;

	if (address == 0)
		return 0;
	for (slot_id = 1; slot_id <= controller->max_slots; slot_id++) {
		if (controller->slots[slot_id].address == address &&
				controller->slots[slot_id].input_context != NULL)
			return slot_id;
	}
	return 0;
}

static void
xhci_setup_device(void *private_data, hcd_reg1 endpoint, hcd_reg1 address,
	hcd_datatog *tx_toggle, hcd_datatog *rx_toggle)
{
	struct xhci_controller *controller = private_data;
	unsigned int port;
	unsigned int slot_id;

	(void)tx_toggle;
	(void)rx_toggle;
	controller->active_device = controller->driver.active_device;
	port = xhci_port_for_device(controller, controller->active_device);
	slot_id = address == 0 ? xhci_slot_for_port(controller, port) :
		xhci_slot_for_address(controller, address);
	if (slot_id == 0 ||
			(port != 0 && controller->slots[slot_id].port != port) ||
			endpoint > HCD_LAST_EP || address > HCD_LAST_ADDR) {
		USB_MSG("xHCI: device mapping failed address %u endpoint %u port %u slot %u",
			address, endpoint, port, slot_id);
		controller->last_code = 0;
		controller->active_slot = 0;
		return;
	}
	controller->active_slot = slot_id;
	controller->active_port = controller->slots[slot_id].port;
}

static int
xhci_reset_device(void *private_data, hcd_speed *speed)
{
	struct xhci_controller *controller = private_data;
	unsigned int status;
	unsigned int speed_id;
	hcd_device_state *device;

	device = controller->driver.active_device;
	controller->active_device = device;
	controller->active_port = xhci_port_for_device(controller, device);
	if (controller->active_port == 0)
		return EXIT_FAILURE;
	controller->active_slot = 0;
	USB_MSG("xHCI: resetting connected device");
	status = xhci_read(controller, controller->operational +
		XHCI_OP_PORTSC(controller->active_port));
	speed_id = (status & XHCI_PORT_SPEED_MASK) >> 10;
	/*
	 * Se a porta ainda estiver em treino (speed 0 / pls != U0), repor a
	 * porta antes de ler a velocidade -- ver o comentario no varrimento
	 * das portas (sonda do HP, 2026-11-27: pls=7 Polling com speed=0).
	 */
	if ((status & XHCI_PORT_CCS) != 0 && (speed_id < 1 || speed_id > 3)) {
		if (xhci_reset_port(controller, controller->active_port) ==
				EXIT_SUCCESS) {
			status = xhci_read(controller,
				controller->operational +
				XHCI_OP_PORTSC(controller->active_port));
			speed_id = (status & XHCI_PORT_SPEED_MASK) >> 10;
		}
	}
	switch (speed_id) {
	case 1:
		*speed = HCD_SPEED_FULL;
		break;
	case 2:
		*speed = HCD_SPEED_LOW;
		break;
	case 3:
		*speed = HCD_SPEED_HIGH;
		break;
	default:
		USB_MSG("xHCI: unsupported speed ID %u", speed_id);
		return EXIT_FAILURE;
	}
	if (xhci_enable_device(controller) != EXIT_SUCCESS)
		return EXIT_FAILURE;
	return EXIT_SUCCESS;
}

static void
xhci_setup_stage(void *private_data, hcd_ctrlrequest *setup)
{
	struct xhci_controller *controller = private_data;
	unsigned int request;
	unsigned int value;

	request = setup->bRequest;
	value = setup->wValue;
	usbd_trace("xHCI: control setup callback");
	USB_MSG("xHCI: control request %u type 0x%02x length %u",
		request, setup->bRequestType, setup->wLength);
	if (request == 5 && setup->wLength == 0 &&
			setup->bRequestType == 0) {
		if (value != 0 && value <= HCD_LAST_ADDR &&
				xhci_address_device(controller, 0) ==
				EXIT_SUCCESS) {
			controller->slots[controller->active_slot].address = value;
			usbd_trace("xHCI: address-device command completed");
			USB_MSG("xHCI: address-device command completed");
			controller->last_code = XHCI_CC_SUCCESS;
			controller->last_actual = 0;
			xhci_signal_endpoint(controller, 0);
		} else {
			controller->last_code = 0;
			xhci_signal_endpoint(controller, 0);
		}
		return;
	}

	if (xhci_submit_control(controller, setup) != EXIT_SUCCESS) {
		controller->last_code = 0;
		xhci_signal_endpoint(controller, 0);
		return;
	}
	if (request == 9)
		controller->last_actual = value;
}

static void
xhci_rx_stage(void *private_data, hcd_datarequest *request)
{
	struct xhci_controller *controller = private_data;

	if (xhci_submit_bulk(controller, request) != EXIT_SUCCESS) {
		controller->last_code = 0;
		controller->last_actual = 0;
		xhci_signal_endpoint(controller, request->endpoint);
	}
}

static void
xhci_tx_stage(void *private_data, hcd_datarequest *request)
{
	struct xhci_controller *controller = private_data;

	if (xhci_submit_bulk(controller, request) != EXIT_SUCCESS) {
		controller->last_code = 0;
		controller->last_actual = 0;
		xhci_signal_endpoint(controller, request->endpoint);
	}
}

static void
xhci_in_data_stage(void *private_data)
{
	xhci_signal_endpoint(private_data, 0);
}

static void
xhci_out_data_stage(void *private_data)
{
	xhci_signal_endpoint(private_data, 0);
}

static void
xhci_in_status_stage(void *private_data)
{
	xhci_signal_endpoint(private_data, 0);
}

static void
xhci_out_status_stage(void *private_data)
{
	xhci_signal_endpoint(private_data, 0);
}

static int
xhci_read_data(void *private_data, hcd_reg1 *buffer, hcd_reg1 endpoint)
{
	struct xhci_controller *controller = private_data;
	unsigned int length;

	if (buffer == NULL)
		return 0;
	if (endpoint == HCD_DEFAULT_EP &&
			controller->last_mode == XHCI_DATA_CONTROL_IN) {
		if (controller->control_offset >= controller->control_actual)
			return 0;
		length = controller->control_actual -
			controller->control_offset;
		if (length > controller->active_device->max_packet_size)
			length = controller->active_device->max_packet_size;
		memcpy(buffer, (char *)controller->data_memory +
			controller->control_offset, length);
		controller->control_offset += length;
		return (int)length;
	}
	if (controller->last_mode == XHCI_DATA_BULK_IN) {
		length = controller->last_actual;
		if (length > XHCI_DMA_BUFFER_SIZE)
			length = XHCI_DMA_BUFFER_SIZE;
		memcpy(buffer, controller->data_memory, length);
		controller->last_mode = XHCI_DATA_NONE;
		USB_MSG("xHCI: bulk IN completed %u bytes on endpoint %u",
			length, endpoint);
		return (int)length;
	}
	return 0;
}

static int
xhci_check_error(void *private_data, hcd_transfer transfer,
	hcd_reg1 endpoint, hcd_direction direction)
{
	struct xhci_controller *controller = private_data;

	(void)transfer;
	(void)endpoint;
	(void)direction;
	return controller->last_code == XHCI_CC_SUCCESS ||
		controller->last_code == XHCI_CC_SHORT_PACKET ?
		EXIT_SUCCESS : EXIT_FAILURE;
}

static void
xhci_process_transfer_event(struct xhci_controller *controller,
	struct xhci_trb *event)
{
	unsigned int slot;
	unsigned int dci;
	unsigned int code;
	unsigned int residual;
	unsigned int actual;
	hcd_device_state *device;

	slot = event->control >> 24;
	dci = (event->control >> 16) & 0x1fu;
	code = event->status >> 24;
	residual = event->status & 0xffffffu;
	if (!controller->transfer_active ||
			slot != controller->transfer_slot ||
			dci != controller->transfer_dci)
	{
		USB_MSG("xHCI: ignored transfer event slot %u dci %u code %u active %u expected slot %u dci %u",
			slot, dci, code, controller->transfer_active,
			controller->transfer_slot, controller->transfer_dci);
		return;
	}
	device = controller->transfer_device;

	actual = residual > controller->transfer_requested ? 0 :
		controller->transfer_requested - residual;
	if (!controller->transfer_control) {
		if (code == XHCI_CC_SUCCESS) {
			if (actual == controller->transfer_requested)
				usbd_trace("xHCI: bulk transfer completed at requested length");
			else
				usbd_trace("xHCI: bulk transfer completed short");
		}
		else if (code == XHCI_CC_SHORT_PACKET)
			usbd_trace("xHCI: bulk transfer completed short");
		else
			usbd_trace("xHCI: bulk transfer completion failed");
	}
	if (code == XHCI_CC_SUCCESS && controller->transfer_control)
		actual = controller->transfer_requested;
	if (controller->transfer_control)
		USB_MSG("xHCI: control transfer completion %u, %u bytes",
			code, actual);
	controller->transfer_code = code;
	controller->transfer_actual = actual;
	controller->pending_code = code;
	controller->pending_actual = actual;
	controller->pending_control = controller->transfer_control;
	controller->transfer_done = 1;
	controller->transfer_active = 0;
	controller->last_code = code;
	controller->last_actual = actual;
	if (controller->transfer_control) {
		controller->control_actual = actual;
		controller->control_offset = 0;
		controller->last_mode = controller->transfer_in ?
			XHCI_DATA_CONTROL_IN : XHCI_DATA_NONE;
		if (controller->last_actual == 0 &&
				controller->transfer_requested != 0)
			controller->last_code = 0;
		if (controller->last_code == XHCI_CC_SUCCESS &&
				device != NULL &&
				device->urb != NULL &&
				device->urb->in_setup != NULL &&
				device->urb->in_setup->bRequest
					== 9) {
			USB_MSG("xHCI: device configured, VID=%04x PID=%04x",
				UGETW(device->device_desc.idVendor),
				UGETW(device->device_desc.idProduct));
			xhci_trace_error("xHCI: device configured, VID/PID",
				UGETW(device->device_desc.idVendor),
				UGETW(device->device_desc.idProduct));
		}
	} else {
		controller->last_mode = controller->transfer_in ?
			XHCI_DATA_BULK_IN : XHCI_DATA_NONE;
	}
	controller->transfer_device = NULL;
	/*
	 * O despacho fica pendente: ver o comentario em xhci_dispatch_pending().
	 */
	controller->pending_device = device;
	controller->pending_endpoint = controller->transfer_endpoint;
	controller->pending_signal = 1;
}

static void
xhci_scan_port(struct xhci_controller *controller, unsigned int port)
{
	hcd_device_state *device;
	unsigned int index;
	unsigned int speed_id;
	unsigned int slot_id;
	uint32_t status;

	if (port == 0 || port > controller->max_ports)
		return;
	index = port - 1u;
	status = xhci_read(controller, controller->operational +
		XHCI_OP_PORTSC(port));
	if (status & XHCI_PORT_CHANGE_MASK)
		xhci_ack_port(controller, port, status);

	/*
	 * Firmware de algumas maquinas deixa as portas sem energia (PP=0 com
	 * PSC=1) e uma porta sem energia nunca reporta CCS, o que faz o HCD
	 * parecer morto sem qualquer mensagem. Ligar a porta uma vez e voltar no
	 * evento seguinte; em controladores que ja energizam as portas (e no
	 * QEMU) o bit PP ja esta posto e este ramo nao corre.
	 */
	if ((status & XHCI_PORT_PP) == 0) {
		if (!controller->port_power_requested[index]) {
			controller->port_power_requested[index] = 1;
			USB_MSG("xHCI: root port %u reports no power; enabling", port);
		}
		xhci_write(controller, controller->operational +
			XHCI_OP_PORTSC(port),
			(status & ~XHCI_PORT_CHANGE_MASK) | XHCI_PORT_PP);
		return;
	}

	if (status & XHCI_PORT_CCS) {
		if (controller->port_connected[index])
			return;
		usbd_trace("xHCI root port connected");
		controller->port_connected[index] = 1;
		speed_id = (status & XHCI_PORT_SPEED_MASK) >> 10;
		/*
		 * Correcao 2026-11-27 (sonda do HP): a porta aparece ligada mas
		 * ainda em treino -- PORTSC=0x000002e1, ccs=1, pls=7 (Polling),
		 * speed=0. Ler a velocidade nesse instante dava "unsupported
		 * speed ID 0" e o dispositivo NUNCA era enumerado (o teclado, o
		 * rato e o pendrive ficavam invisiveis com a porta a ve-los).
		 * Aqui faz-se o que a especificacao manda: reset de porta, que
		 * re-treina o link, e so depois se le a velocidade.
		 */
		if (speed_id < 1 || speed_id > 3) {
			USB_MSG("xHCI: root port %u em estado transitorio "
				"(pls=%u speed=%u); a resetar a porta", port,
				(unsigned int)((status & XHCI_PORT_PLS_MASK) >> 5),
				speed_id);
			if (xhci_reset_port(controller, port) != EXIT_SUCCESS) {
				usbd_trace("xHCI root port speed unsupported");
				USB_MSG("xHCI: root port %u nao treinou "
					"(reset de porta falhou)", port);
				return;
			}
			status = xhci_read(controller,
				controller->operational + XHCI_OP_PORTSC(port));
			speed_id = (status & XHCI_PORT_SPEED_MASK) >> 10;
			USB_MSG("xHCI: root port %u treinou (speed ID %u)",
				port, speed_id);
		}
		if (speed_id < 1 || speed_id > 3) {
			usbd_trace("xHCI root port speed unsupported");
			USB_MSG("xHCI: root port %u connected at unsupported "
				"speed ID %u", port, speed_id);
			return;
		}
		/*
		 * Um dispositivo de velocidade baixa ou completa numa porta
		 * USB 2.0 do xHCI e exactamente o que o BIOS esta a emular como
		 * teclado e rato PS/2. Fazer-lhe o reset de porta mata essa
		 * emulacao -- foi o que deixou o desktop do HP sem teclado nem
		 * rato nas sondas de 2026-11-28 (o relogio andava e o rato nao).
		 * Aqui nao se toca: o BIOS fica com a porta. Um pendrive e
		 * high/super-speed (speed ID 3/4) e continua a ser tomado.
		 */
		if (speed_id == 1u || speed_id == 2u) {
			if (!controller->port_legacy_reported[index]) {
				controller->port_legacy_reported[index] = 1;
				USB_MSG("xHCI: root port %u tem um dispositivo de "
					"velocidade baixa/completa (speed ID %u); "
					"fica com o BIOS (emulacao PS/2)", port,
					speed_id);
				usbd_trace("xHCI: low/full-speed port left to the BIOS");
			}
			return;
		}
		usbd_trace("xHCI root port speed supported");
		controller->port_supported[index] = 1;
		hcd_update_port(&controller->driver, (hcd_reg1)index,
			HCD_EVENT_CONNECTED);
		device = controller->driver.port_device[index];
		USB_MSG("xHCI: root port %u connected (speed ID %u)",
			port, speed_id);
		hcd_handle_event(device, HCD_EVENT_CONNECTED, HCD_UNUSED_VAL);
		return;
	}

	if (!controller->port_connected[index])
		return;
	controller->port_connected[index] = 0;
	slot_id = xhci_slot_for_port(controller, port);
	device = controller->driver.port_device[index];
	if (device != NULL) {
		if (controller->transfer_active &&
				slot_id != 0 &&
				controller->transfer_slot == slot_id) {
			controller->transfer_active = 0;
			controller->last_code = 0;
			xhci_signal_device_endpoint(controller,
				controller->transfer_device,
				controller->transfer_endpoint);
			controller->transfer_device = NULL;
		}
		if (controller->active_device == device)
			controller->active_device = NULL;
		usbd_trace("xHCI: port status change with device detached");
		hcd_handle_event(device, HCD_EVENT_DISCONNECTED,
			HCD_UNUSED_VAL);
		hcd_update_port(&controller->driver, (hcd_reg1)index,
			HCD_EVENT_DISCONNECTED);
	}
	if (slot_id != 0) {
		(void)xhci_command(controller, 0, 0,
			XHCI_TRB_TYPE(XHCI_TRB_DISABLE_SLOT) |
			(slot_id << 24), NULL);
		xhci_free_slot(controller, slot_id);
		if (controller->active_slot == slot_id)
			controller->active_slot = 0;
	}
	controller->port_supported[index] = 0;
	if (controller->active_port == port)
		controller->active_port = 0;
	USB_MSG("xHCI: root port %u disconnected", port);
}

static void
xhci_process_events(struct xhci_controller *controller)
{
	struct xhci_trb *event;
	unsigned int type;
	unsigned int processed;
	uint32_t status;
	uint64_t dequeue;

	processed = 0;
	ddekit_sem_down(controller->event_lock);
	while (processed < XHCI_RING_TRBS) {
		event = &((struct xhci_trb *)controller->event_memory)
			[controller->event_dequeue];
		__sync_synchronize();
		if ((event->control & XHCI_TRB_CYCLE) !=
				controller->event_cycle)
			break;
		type = (event->control >> 10) & 0x3fu;
		switch (type) {
		case XHCI_EVENT_COMMAND:
			controller->command_code = event->status >> 24;
			controller->command_slot = event->control >> 24;
			USB_MSG("xHCI: command event completion %u, slot %u",
				controller->command_code,
				controller->command_slot);
			controller->command_done = 1;
			break;
		case XHCI_EVENT_TRANSFER:
			xhci_process_transfer_event(controller, event);
			break;
		case XHCI_EVENT_PORT_STATUS:
			break;
		default:
			USB_DBG("xHCI: ignored event type %u", type);
			break;
		}

		controller->event_dequeue++;
		if (controller->event_dequeue == XHCI_RING_TRBS) {
			controller->event_dequeue = 0;
			controller->event_cycle ^= 1u;
		}
		processed++;
	}
	if (processed == 0) {
		ddekit_sem_up(controller->event_lock);
		return;
	}

	dequeue = controller->event_physical +
		controller->event_dequeue * sizeof(struct xhci_trb);
	xhci_write64(controller, controller->runtime + XHCI_RT_IR0 +
		XHCI_RT_ERDP, dequeue | XHCI_ERDP_EHB);
	status = xhci_read(controller, controller->operational +
		XHCI_OP_USBSTS);
	xhci_write(controller, controller->operational + XHCI_OP_USBSTS,
		status & (XHCI_STS_EVENT_INTERRUPT | XHCI_STS_PORT_CHANGE));
	xhci_write(controller, controller->runtime + XHCI_RT_IR0 +
		XHCI_RT_IMAN, XHCI_IMAN_IP);
	ddekit_sem_up(controller->event_lock);
	xhci_dispatch_pending(controller);
}

/*
 * Thread do anel de eventos: le as conclusoes, actualiza o ERDP e faz o
 * timeout das transferencias. Nao sonda portas (ver xhci_port_worker()).
 */
static void
xhci_worker(void *argument)
{
	struct xhci_controller *controller = argument;
	unsigned int loops = 0;

	usbd_trace("xHCI: event worker started");
	while (!controller->stopping) {
		int timed_out = 0;

		/*
		 * Batimento do worker (diagnostico 2026-11-26).
		 *
		 * O ensaio com o usbd.c a abrir o terminal por mensagem provou que
		 * o "transfer timeout" nao se perde: ele nunca e produzido. Se o
		 * worker estiver vivo, este rasto aparece de segundo a segundo e
		 * mostra o estado da transferencia (active/ticks). Se desaparecer,
		 * o worker ficou preso -- e o ultimo batimento diz em que iteracao
		 * (ou seja, dentro de xhci_process_events(), porque o batimento e
		 * impresso antes dele).
		 */
		loops++;
		if (loops <= 3u ||
				((loops % 200u) == 0u && loops <= 2000u)) {
			char line[96];
			if (snprintf(line, sizeof(line),
				"xHCI: worker alive loops %u active %u ticks %u",
				loops, (unsigned int)controller->transfer_active,
				controller->transfer_ticks) > 0)
				usbd_trace(line);
		}

		xhci_process_events(controller);
		ddekit_sem_down(controller->event_lock);
		if (controller->transfer_active) {
			controller->transfer_ticks++;
			if (controller->transfer_ticks > 500u) {
				controller->transfer_active = 0;
				controller->transfer_done = 1;
				controller->transfer_code = 0;
				controller->last_code = 0;
				controller->last_actual = 0;
				controller->pending_device =
					controller->transfer_device;
				controller->pending_endpoint =
					controller->transfer_endpoint;
				controller->pending_signal = 1;
				controller->pending_code = 0;
				controller->pending_actual = 0;
				controller->pending_control =
					controller->transfer_control;
				controller->transfer_device = NULL;
				timed_out = 1;
			}
		}
		ddekit_sem_up(controller->event_lock);
		/* Fora do lock: o diagnostico escreve em ficheiro e no serial. */
		if (timed_out) {
			USB_MSG("xHCI: transfer timeout slot %u dci %u",
				controller->transfer_slot,
				controller->transfer_dci);
			xhci_trace_error("xHCI: transfer timeout, no completion "
				"event, slot/dci", controller->transfer_slot,
				controller->transfer_dci);
		}
		xhci_dispatch_pending(controller);
		if (loops <= 3u)
			usbd_trace("xHCI: worker sleep");
		ddekit_thread_msleep(5);
		if (loops <= 3u)
			usbd_trace("xHCI: worker woke");
	}
	ddekit_thread_exit();
}

/*
 * Sondagem das portas numa thread propria.
 *
 * A enumeracao (hcd_handle_event() -> hcd_enumerate()) e bloqueante: espera
 * pelos eventos de conclusao das transferencias de controlo do dispositivo.
 * Quando a sondagem corria na thread do anel de eventos, a enumeracao ficava a
 * espera de um evento que so essa thread podia entregar -- no serial via-se
 * "HCD: requesting device descriptor" e depois silencio, que era o sintoma
 * relatado na sonda do PC real. Com duas threads a enumeracao pode esperar: a
 * outra continua a ler o anel e a despachar as conclusoes.
 */
static void
xhci_port_worker(void *argument)
{
	struct xhci_controller *controller = argument;
	unsigned int port;

	while (!controller->stopping) {
		if (connect_cb != NULL) {
			if (!controller->port_scan_active_reported) {
				usbd_trace("xHCI root-port scan active");
				controller->port_scan_active_reported = 1;
			}
			for (port = 1; port <= controller->max_ports; port++)
				xhci_scan_port(controller, port);
		}
		ddekit_thread_msleep(20);
	}
	ddekit_thread_exit();
}

static int
xhci_allocate_controller_memory(struct xhci_controller *controller)
{
	struct xhci_erst_entry *erst;
	uint64_t *dcbaa;
	unsigned int i;
	unsigned int scratch_count;
	uint32_t hcs2;

	controller->command_ring.trbs = xhci_dma_alloc(
		XHCI_RING_TRBS * sizeof(struct xhci_trb),
		&controller->command_ring.physical);
	if (controller->command_ring.trbs == NULL)
		return EXIT_FAILURE;
	controller->command_ring.cycle = 1;
	controller->command_ring.trbs[XHCI_RING_USABLE].parameter =
		controller->command_ring.physical;
	controller->command_ring.trbs[XHCI_RING_USABLE].control =
		XHCI_TRB_TYPE(XHCI_TRB_LINK) | XHCI_TRB_TOGGLE_CYCLE |
		XHCI_TRB_CYCLE;

	controller->event_memory = xhci_dma_alloc(
		XHCI_RING_TRBS * sizeof(struct xhci_trb),
		&controller->event_physical);
	controller->erst_memory = xhci_dma_alloc(
		sizeof(struct xhci_erst_entry), &controller->erst_physical);
	controller->dcbaa_bytes = (controller->max_slots + 1u) *
		sizeof(uint64_t);
	controller->dcbaa_memory = xhci_dma_alloc(controller->dcbaa_bytes,
		&controller->dcbaa_physical);
	controller->slots = calloc(controller->max_slots + 1u,
		sizeof(*controller->slots));
	controller->data_allocation = xhci_dma_alloc(
		XHCI_DMA_BUFFER_ALLOC, &controller->data_allocation_physical);
	if (controller->event_memory == NULL || controller->erst_memory == NULL ||
			controller->dcbaa_memory == NULL ||
			controller->slots == NULL ||
			controller->data_allocation == NULL)
		return EXIT_FAILURE;

	controller->data_memory = controller->data_allocation;
	controller->data_physical = controller->data_allocation_physical;
	if ((controller->data_physical & (XHCI_DMA_BUFFER_SIZE - 1u)) != 0) {
		unsigned int adjustment;
		adjustment = XHCI_DMA_BUFFER_SIZE -
			(controller->data_physical &
			(XHCI_DMA_BUFFER_SIZE - 1u));
		controller->data_memory = (char *)controller->data_allocation +
			adjustment;
		controller->data_physical += adjustment;
	}

	erst = controller->erst_memory;
	erst->address = controller->event_physical;
	erst->size = XHCI_RING_TRBS;
	((uint64_t *)controller->dcbaa_memory)[0] = 0;

	hcs2 = xhci_read(controller, XHCI_CAP_HCSPARAMS2);
	scratch_count = (((hcs2 >> 27) & 0x1fu) << 5) |
		((hcs2 >> 21) & 0x1fu);
	controller->scratchpad_count = scratch_count;
	if (scratch_count != 0) {
		controller->scratchpad_array = xhci_dma_alloc(
			scratch_count * sizeof(uint64_t),
			&controller->scratchpad_array_physical);
		controller->scratchpad_pages = calloc(scratch_count,
			sizeof(*controller->scratchpad_pages));
		controller->scratchpad_page_physical = calloc(scratch_count,
			sizeof(*controller->scratchpad_page_physical));
		if (controller->scratchpad_array == NULL ||
				controller->scratchpad_pages == NULL ||
				controller->scratchpad_page_physical == NULL)
			return EXIT_FAILURE;
		for (i = 0; i < scratch_count; i++) {
			controller->scratchpad_pages[i] = xhci_dma_alloc(
				XHCI_DMA_PAGE_SIZE,
				&controller->scratchpad_page_physical[i]);
			if (controller->scratchpad_pages[i] == NULL)
				return EXIT_FAILURE;
			((uint64_t *)controller->scratchpad_array)[i] =
				controller->scratchpad_page_physical[i];
		}
		((uint64_t *)controller->dcbaa_memory)[0] =
			controller->scratchpad_array_physical;
	}

	controller->event_dequeue = 0;
	controller->event_cycle = 1;
	return EXIT_SUCCESS;
}

static void
xhci_release_memory(struct xhci_controller *controller)
{
	unsigned int i;

	if (controller->slots != NULL) {
		for (i = 1; i <= controller->max_slots; i++)
			xhci_free_slot(controller, i);
		free(controller->slots);
		controller->slots = NULL;
	}
	if (controller->command_ring.trbs != NULL) {
		hcd_os_dma_free(controller->command_ring.trbs,
			XHCI_RING_TRBS * sizeof(struct xhci_trb));
		controller->command_ring.trbs = NULL;
	}
	if (controller->event_memory != NULL) {
		hcd_os_dma_free(controller->event_memory,
			XHCI_RING_TRBS * sizeof(struct xhci_trb));
		controller->event_memory = NULL;
	}
	if (controller->erst_memory != NULL) {
		hcd_os_dma_free(controller->erst_memory,
			sizeof(struct xhci_erst_entry));
		controller->erst_memory = NULL;
	}
	if (controller->dcbaa_memory != NULL) {
		hcd_os_dma_free(controller->dcbaa_memory,
			controller->dcbaa_bytes);
		controller->dcbaa_memory = NULL;
	}
	if (controller->scratchpad_pages != NULL) {
		for (i = 0; i < controller->scratchpad_count; i++) {
			if (controller->scratchpad_pages[i] != NULL)
				hcd_os_dma_free(controller->scratchpad_pages[i],
					XHCI_DMA_PAGE_SIZE);
		}
		free(controller->scratchpad_pages);
		controller->scratchpad_pages = NULL;
	}
	free(controller->scratchpad_page_physical);
	controller->scratchpad_page_physical = NULL;
	if (controller->scratchpad_array != NULL) {
		hcd_os_dma_free(controller->scratchpad_array,
			controller->scratchpad_count * sizeof(uint64_t));
		controller->scratchpad_array = NULL;
	}
	if (controller->data_allocation != NULL) {
		hcd_os_dma_free(controller->data_allocation,
			XHCI_DMA_BUFFER_ALLOC);
		controller->data_allocation = NULL;
		controller->data_memory = NULL;
	}
}

/*
 * Encontra o index-esimo controlador xHCI visivel ao usbd.
 *
 * Um computador real pode ter mais do que um xHCI (a sonda de 2026-11-24
 * mostrou uma maquina AMD so com xHCI em que o controlador escolhido tinha as
 * quatro portas em RxDetect, ccs=0 -- vazio -- enquanto o teclado e o rato
 * funcionavam pela emulacao PS/2 do BIOS). O codigo antigo ficava sempre com o
 * PRIMEIRO xHCI, pelo que um dispositivo ligado ao outro controlador nunca era
 * visto. index=0 mantem o comportamento anterior.
 */
static struct ddekit_pci_dev *
xhci_find_pci_device(int *bus, int *device, int *function, unsigned int index)
{
	struct ddekit_pci_dev *pci;
	unsigned int class_code;

	pci = ddekit_pci_find_device(bus, device, function, NULL);
	while (pci != NULL) {
		class_code = ddekit_pci_get_dev_class(pci);
		if (((class_code >> 16) & 0xffu) == XHCI_PCI_CLASS &&
				((class_code >> 8) & 0xffu) ==
				XHCI_PCI_SUBCLASS &&
				(class_code & 0xffu) == XHCI_PCI_PROGIF) {
			if (index == 0)
				return pci;
			index--;
		}
		/*
		 * De proposito, como na imagem de 2026-11-24d: ver a ATENCAO em
		 * usbd_i386.c -- percorrer a tabela toda faz o usbd inicializar o
		 * EHCI/OHCI que o BIOS usa para a emulacao PS/2 e o teclado/rato
		 * do desktop morrem.
		 */
		/*
		 * Os filtros TEM de voltar a ANY_ID *antes* da chamada: o
		 * ddekit_pci_find_device() preenche bus/device/function com o
		 * endereco do dispositivo que encontrou, e usa-los na
		 * continuacao filtra por esse endereco exacto -- resultado:
		 * o 2.o xHCI nunca era encontrado ("candidate 1: no further
		 * PCI class 0x0c0330 controller found") mesmo existindo
		 * (sonda do HP: USB[1] 0.16.1 class 0c0330 id 1022:7814).
		 */
		*bus = DDEKIT_PCI_ANY_ID;
		*device = DDEKIT_PCI_ANY_ID;
		*function = DDEKIT_PCI_ANY_ID;
		pci = ddekit_pci_find_device(bus, device, function, pci);
	}
	return NULL;
}

/*
 * Identidade real do controlador.
 *
 * O ddekit usa um indice de tabela em vez do endereco PCI (o "00:00.0" que o
 * sonda.txt mostrava nao era o endereco do xHCI), pelo que a identidade sai de
 * pci_slot_name()/vid/did do proprio dispositivo: e o que permite dizer, no
 * painel, qual controlador foi escolhido e qual ficou de fora.
 */
static void
xhci_log_controller(unsigned int index, struct ddekit_pci_dev *pci)
{
	char *slot_name;
	unsigned int class_code;

	slot_name = ddekit_pci_get_slot_name(pci);
	class_code = ddekit_pci_get_dev_class(pci);
	USB_MSG("xHCI: candidate %u is %s class %06x id %04x:%04x",
		index, slot_name != NULL ? slot_name : "(no slot name)",
		class_code, (unsigned int)ddekit_pci_get_vendor(pci),
		(unsigned int)ddekit_pci_get_device_id(pci));
}

static int
xhci_controller_start(struct xhci_controller *controller)
{
	uint32_t command;
	uint32_t params;
	uint32_t hccparams;
	uint32_t status;
	uint32_t offset;
	unsigned int port;

	controller->cap_length = xhci_read(controller, XHCI_CAP_CAPLENGTH) &
		0xffu;
	if (controller->cap_length < 0x20u) {
		USB_MSG("xHCI: invalid capability length %u",
			controller->cap_length);
		return EXIT_FAILURE;
	}
	controller->operational = controller->cap_length;
	controller->doorbells = xhci_read(controller, XHCI_CAP_DBOFF) &
		~3u;
	controller->runtime = xhci_read(controller, XHCI_CAP_RTSOFF) &
		~0x1fu;
	params = xhci_read(controller, XHCI_CAP_HCSPARAMS1);
	controller->max_slots = params & 0xffu;
	controller->max_ports = (params >> 24) & 0xffu;
	if (controller->max_slots == 0 || controller->max_ports == 0) {
		USB_MSG("xHCI: controller reports no slots or root ports");
		return EXIT_FAILURE;
	}
	hccparams = xhci_read(controller, XHCI_CAP_HCCPARAMS);
	controller->context_size =
		(hccparams & (1u << 2)) ? 64u : 32u;
	if (controller->max_slots > XHCI_MAX_SLOTS ||
			controller->max_ports > XHCI_MAX_PORTS) {
		USB_MSG("xHCI: controller capabilities exceed i386 limits");
		return EXIT_FAILURE;
	}
	/*
	 * Capacidades em bruto: e o que identifica o controlador no painel e
	 * permite comparar dois xHCI da mesma maquina (slots, portas, tamanho
	 * dos contextos e o inicio da lista de capacidades estendidas, onde o
	 * firmware publica quantas portas sao USB 2.0 e quantas sao USB 3.0).
	 */
	USB_MSG("xHCI[%u]: caplength=0x%02x doorbells=0x%04x runtime=0x%04x "
		"hcsparams1=0x%08x hccparams1=0x%08x xecp=0x%04x slots=%u "
		"ports=%u contexts=%u", controller->candidate,
		controller->cap_length, controller->doorbells,
		controller->runtime, params, hccparams,
		((hccparams >> 16) & 0xffffu) * 4u, controller->max_slots,
		controller->max_ports, controller->context_size);
	offset = controller->operational + 0x400u +
		controller->max_ports * 0x10u;
	if (offset > controller->bar_size ||
			controller->runtime + XHCI_RT_IR0 +
			XHCI_RT_ERDP + 8u > controller->bar_size ||
			controller->doorbells + (controller->max_slots + 1u) * 4u >
			controller->bar_size) {
		USB_MSG("xHCI: BAR is too small for advertised registers");
		return EXIT_FAILURE;
	}

	xhci_handoff(controller);
	command = xhci_read(controller, controller->operational +
		XHCI_OP_USBCMD);
	xhci_write(controller, controller->operational + XHCI_OP_USBCMD,
		command & ~XHCI_CMD_RUN);
	if (xhci_wait_bits(controller, controller->operational +
			XHCI_OP_USBSTS, XHCI_STS_HALTED, XHCI_STS_HALTED,
			1000) != EXIT_SUCCESS) {
		USB_MSG("xHCI: controller did not halt");
		return EXIT_FAILURE;
	}
	xhci_write(controller, controller->operational + XHCI_OP_USBCMD,
		xhci_read(controller, controller->operational +
			XHCI_OP_USBCMD) | XHCI_CMD_RESET);
	if (xhci_wait_bits(controller, controller->operational +
			XHCI_OP_USBCMD, XHCI_CMD_RESET, 0, 1000) !=
			EXIT_SUCCESS ||
			xhci_wait_bits(controller, controller->operational +
			XHCI_OP_USBSTS, XHCI_STS_CONTROLLER_NOT_READY, 0,
			1000) != EXIT_SUCCESS) {
		USB_MSG("xHCI: controller reset timed out");
		return EXIT_FAILURE;
	}
	if ((xhci_read(controller, controller->operational +
			XHCI_OP_PAGESIZE) & 1u) == 0) {
		USB_MSG("xHCI: controller does not support 4 KiB DMA pages");
		return EXIT_FAILURE;
	}
	if (xhci_allocate_controller_memory(controller) != EXIT_SUCCESS)
		return EXIT_FAILURE;

	xhci_write64(controller, controller->operational + XHCI_OP_CRCR,
		(uint64_t)controller->command_ring.physical | 1u);
	xhci_write64(controller, controller->operational + XHCI_OP_DCBAAP,
		controller->dcbaa_physical);
	xhci_write(controller, controller->operational + XHCI_OP_CONFIG,
		controller->max_slots);
	xhci_write(controller, controller->runtime + XHCI_RT_IR0 +
		XHCI_RT_IMOD, 0);
	/*
	 * ERSTSZ: o "Event Ring Segment Table Size" e o campo alto (bits
	 * 31:16) do dword baixo do registo de 64 bits (xHCI 1.1, tabela
	 * 5-42); ha controladores que leem os bits baixos. Escrito nos dois
	 * com o mesmo valor (1 segmento), cobre as duas leituras.
	 */
	xhci_write(controller, controller->runtime + XHCI_RT_IR0 +
		XHCI_RT_ERSTSZ, (1u << 16) | 1u);
	xhci_write64(controller, controller->runtime + XHCI_RT_IR0 +
		XHCI_RT_ERSTBA, controller->erst_physical);
	xhci_write64(controller, controller->runtime + XHCI_RT_IR0 +
		XHCI_RT_ERDP, controller->event_physical | XHCI_ERDP_EHB);
	status = xhci_read(controller, controller->operational +
		XHCI_OP_USBSTS);
	xhci_write(controller, controller->operational + XHCI_OP_USBSTS,
		status & (XHCI_STS_EVENT_INTERRUPT | XHCI_STS_PORT_CHANGE));
	for (port = 1; port <= controller->max_ports; port++) {
		status = xhci_read(controller, controller->operational +
			XHCI_OP_PORTSC(port));
		if (status & XHCI_PORT_CHANGE_MASK)
			xhci_ack_port(controller, port, status);
	}
	return EXIT_SUCCESS;
}

static int
xhci_controller_run(struct xhci_controller *controller)
{
	uint32_t command;

	xhci_write(controller, controller->runtime + XHCI_RT_IR0 +
		XHCI_RT_IMAN, XHCI_IMAN_IP);
	command = xhci_read(controller, controller->operational +
		XHCI_OP_USBCMD);
	xhci_write(controller, controller->operational + XHCI_OP_USBCMD,
		(command & ~XHCI_CMD_INTERRUPTS) | XHCI_CMD_RUN);
	controller->running = 1;
	if (xhci_wait_bits(controller, controller->operational +
			XHCI_OP_USBSTS, XHCI_STS_HALTED, 0, 1000) !=
			EXIT_SUCCESS) {
		USB_MSG("xHCI: controller failed to start");
		command = xhci_read(controller, controller->operational +
			XHCI_OP_USBCMD);
		xhci_write(controller, controller->operational +
			XHCI_OP_USBCMD, command & ~XHCI_CMD_RUN);
		(void)xhci_wait_bits(controller, controller->operational +
			XHCI_OP_USBSTS, XHCI_STS_HALTED, XHCI_STS_HALTED,
			1000);
		controller->running = 0;
		return EXIT_FAILURE;
	}
	USB_MSG("xHCI: controller started, %u slots, %u root ports, "
		"%u-byte contexts", controller->max_slots,
		controller->max_ports, controller->context_size);
	return EXIT_SUCCESS;
}

/*
 * Um controlador xHCI de cada vez.
 *
 * xhci_pci_init_candidate() prepara o controlador de indice index; a funcao
 * publica (mais abaixo) percorre os candidatos e fica com o primeiro que tenha
 * uma porta com dispositivo. Sem isto, uma maquina com dois xHCI (APU + chipset,
 * ou um FCH que expoe mais do que um) ficava sempre com o primeiro -- vazio --
 * e o teclado/rato/pendrive ligados ao outro nunca eram vistos: foi o quadro do
 * sonda.txt de 2026-11-24 (xHCI com 4 portas todas em RxDetect, ccs=0, e o
 * input a funcionar apenas pela emulacao PS/2 do BIOS).
 */
static int
xhci_pci_init_candidate(unsigned int index)
{
	struct ddekit_pci_dev *pci;
	ddekit_pci_res_t *resource;
	uint32_t bar_value;
	unsigned int bus_number;
	unsigned int device_number;
	unsigned int function_number;
	int bus;
	int device;
	int function;

	memset(&xhci, 0, sizeof(xhci));
	xhci.candidate = index;
	xhci.command_lock = ddekit_sem_init(1);
	if (xhci.command_lock == NULL) {
		USB_MSG("xHCI: failed to initialize command lock");
		return EXIT_FAILURE;
	}
	xhci.event_lock = ddekit_sem_init(1);
	if (xhci.event_lock == NULL) {
		USB_MSG("xHCI: failed to initialize event lock");
		goto fail;
	}
	xhci.device_lock = ddekit_sem_init(1);
	if (xhci.device_lock == NULL) {
		USB_MSG("xHCI: failed to initialize device lock");
		goto fail;
	}
	xhci.driver.private_data = &xhci;
	xhci.driver.device_lock = xhci.device_lock;
	xhci.driver.setup_device = xhci_setup_device;
	xhci.driver.reset_device = xhci_reset_device;
	xhci.driver.setup_stage = xhci_setup_stage;
	xhci.driver.rx_stage = xhci_rx_stage;
	xhci.driver.tx_stage = xhci_tx_stage;
	xhci.driver.in_data_stage = xhci_in_data_stage;
	xhci.driver.out_data_stage = xhci_out_data_stage;
	xhci.driver.in_status_stage = xhci_in_status_stage;
	xhci.driver.out_status_stage = xhci_out_status_stage;
	xhci.driver.read_data = xhci_read_data;
	xhci.driver.check_error = xhci_check_error;

	ddekit_pci_init();
	bus = DDEKIT_PCI_ANY_ID;
	device = DDEKIT_PCI_ANY_ID;
	function = DDEKIT_PCI_ANY_ID;
	pci = xhci_find_pci_device(&bus, &device, &function, index);
	if (pci == NULL) {
		if (index == 0)
			USB_MSG("xHCI: no PCI class 0x0c0330 controller found");
		else
			USB_MSG("xHCI: candidate %u: no further PCI class "
				"0x0c0330 controller found", index);
		goto fail;
	}
	xhci.pci = pci;
	xhci_log_controller(index, pci);
	if (ddekit_pci_enable_device(pci) != EXIT_SUCCESS) {
		USB_MSG("xHCI: enabling PCI device failed");
		goto fail;
	}
	xhci.pci_enabled = 1;
	ddekit_pci_set_master(pci);
	/* Claim the controller from firmware and route Intel ports. */
	xhci_intel_port_routing(bus, device, function);
	resource = ddekit_pci_get_resource(pci, 0);
	if (resource == NULL ||
			(resource->flags & DDEKIT_PCI_RESOURCE_MEM) == 0 ||
			resource->start == 0 || resource->end < resource->start) {
		USB_MSG("xHCI: BAR0 is not a valid memory resource");
		goto fail;
	}
	xhci.bar = (hcd_addr)resource->start;
	xhci.bar_size = resource->end - resource->start + 1u;
	xhci.registers_length = xhci.bar_size;
	if (xhci.bar_size < 0x1000u) {
		USB_MSG("xHCI: BAR0 is too small (%lu bytes)", xhci.bar_size);
		goto fail;
	}
	xhci.registers = hcd_os_regs_init(xhci.bar, xhci.registers_length);
	if (xhci.registers == NULL) {
		USB_MSG("xHCI: mapping BAR0 at 0x%lx failed", xhci.bar);
		goto fail;
	}

	bus_number = bus;
	device_number = device;
	function_number = function;
	if (ddekit_pci_readl(bus_number, device_number, function_number,
			XHCI_PCI_BAR0, &bar_value) != 0) {
		USB_MSG("xHCI: reading PCI BAR0 failed");
		goto fail;
	}
	if ((bar_value & 0x6u) == 0x4u) {
		uint32_t bar_high;
		if (ddekit_pci_readl(bus_number, device_number,
				function_number, XHCI_PCI_BAR0 + 4,
				&bar_high) != 0 || bar_high != 0) {
			USB_MSG("xHCI: 64-bit BAR0 above the i386 DMA/MMIO limit "
				"is unsupported");
			goto fail;
		}
	}

	if (xhci_controller_start(&xhci) != EXIT_SUCCESS)
		goto fail;
	if (xhci_controller_run(&xhci) != EXIT_SUCCESS)
		goto fail;
	xhci.worker = ddekit_thread_create(xhci_worker, &xhci, "xhci");
	if (xhci.worker == NULL) {
		USB_MSG("xHCI: failed to create event worker");
		goto fail;
	}
	xhci.port_worker = ddekit_thread_create(xhci_port_worker, &xhci,
		"xhci-port");
	if (xhci.port_worker == NULL) {
		USB_MSG("xHCI: failed to create port worker");
		goto fail;
	}
	USB_MSG("xHCI: PCI BAR0=0x%lx size=%lu; event polling active",
		xhci.bar, xhci.bar_size);
	return EXIT_SUCCESS;

fail:
	xhci_pci_deinit();
	return EXIT_FAILURE;
}

/*
 * Estado inicial das portas.
 *
 * Depois de um reset do controlador, as portas so ficam com o estado de ligacao
 * definitivo depois de alimentadas: a especificacao admite ate 100 ms. Ler
 * PORTSC no instante seguinte ao arranque podia produzir ccs=0 com um
 * dispositivo ligado, o que tornava o diagnostico mentiroso -- foi por isso que
 * o sonda.txt de 2026-11-24 nao conseguiu dizer se o xHCI via o teclado. Aqui
 * as portas sao relidas ate haver uma ligacao ou o tempo esgotar, e o estado
 * final sai no registo com pp/ccs/ped/pls/speed para se distinguir "porta vazia
 * em RxDetect" de "porta desligada" ou "porta com dispositivo".
 */
#define XHCI_PORT_SURVEY_WAIT_MS	400u
#define XHCI_PORT_SURVEY_STEP_MS	20u

static unsigned int
xhci_pci_port_survey(unsigned int wait_ms)
{
	unsigned int port;
	unsigned int waited;
	unsigned int connected;
	uint32_t portsc;

	connected = 0;
	for (waited = 0; waited <= wait_ms; waited += XHCI_PORT_SURVEY_STEP_MS) {
		connected = 0;
		for (port = 1; port <= xhci.max_ports &&
				port <= XHCI_MAX_PORTS; port++) {
			portsc = xhci_read(&xhci, xhci.operational +
				XHCI_OP_PORTSC(port));
			if (portsc & XHCI_PORT_CCS)
				connected++;
		}
		if (connected > 0 || waited == wait_ms)
			break;
		ddekit_thread_msleep(XHCI_PORT_SURVEY_STEP_MS);
	}
	for (port = 1; port <= xhci.max_ports && port <= XHCI_MAX_PORTS; port++) {
		portsc = xhci_read(&xhci, xhci.operational +
			XHCI_OP_PORTSC(port));
		USB_MSG("xHCI[%u]: port %u PORTSC=0x%08x pp=%u ccs=%u "
			"ped=%u pls=%u speed=%u", xhci.candidate, port, portsc,
			(portsc & XHCI_PORT_PP) ? 1u : 0u,
			(portsc & XHCI_PORT_CCS) ? 1u : 0u,
			(portsc & XHCI_PORT_PED) ? 1u : 0u,
			(unsigned int)((portsc & XHCI_PORT_PLS_MASK) >> 5),
			(unsigned int)((portsc & XHCI_PORT_SPEED_MASK) >> 10));
	}
	return connected;
}

#define XHCI_MAX_CANDIDATES	4u

int
xhci_pci_init(void)
{
	unsigned int index;
	unsigned int connected;
	int fallback;

	fallback = -1;
	xhci_connected_ports = 0;
	for (index = 0; index < XHCI_MAX_CANDIDATES; index++) {
		if (xhci_pci_init_candidate(index) != EXIT_SUCCESS)
			break;
		connected = xhci_pci_port_survey(XHCI_PORT_SURVEY_WAIT_MS);
		xhci_connected_ports = connected;
		if (connected > 0) {
			USB_MSG("xHCI: using controller %u (%u port(s) with a "
				"device)", index, connected);
			return EXIT_SUCCESS;
		}
		USB_MSG("xHCI: controller %u sees no device on any port",
			index);
		if (fallback < 0)
			fallback = (int)index;
		xhci_pci_deinit();
	}
	if (fallback >= 0 && xhci_pci_init_candidate((unsigned int)fallback)
			== EXIT_SUCCESS) {
		connected = xhci_pci_port_survey(XHCI_PORT_SURVEY_WAIT_MS);
		xhci_connected_ports = connected;
		USB_MSG("xHCI: no xHCI controller reports a device; keeping "
			"controller %d (%u port(s) with a device). Se o teclado "
			"ou o rato estiverem noutro controlador USB, ver as "
			"linhas USBD: USB[n]", fallback, connected);
		return EXIT_SUCCESS;
	}
	USB_MSG("xHCI: no usable xHCI controller");
	return EXIT_FAILURE;
}

/* Portas com dispositivo no ultimo varrimento (usado pela escolha do HCD). */
int
xhci_pci_has_devices(void)
{
	return (int)xhci_connected_ports;
}

void
xhci_pci_deinit(void)
{
	unsigned int command;

	xhci.stopping = 1;
	if (xhci.worker != NULL) {
		ddekit_thread_terminate(xhci.worker);
		xhci.worker = NULL;
	}
	if (xhci.running && xhci.registers != NULL) {
		xhci_write(&xhci, xhci.runtime + XHCI_RT_IR0 +
			XHCI_RT_IMAN, XHCI_IMAN_IP);
		command = xhci_read(&xhci, xhci.operational + XHCI_OP_USBCMD);
		xhci_write(&xhci, xhci.operational + XHCI_OP_USBCMD,
			command & ~(XHCI_CMD_RUN | XHCI_CMD_INTERRUPTS));
		(void)xhci_wait_bits(&xhci, xhci.operational + XHCI_OP_USBSTS,
			XHCI_STS_HALTED, XHCI_STS_HALTED, 1000);
		xhci.running = 0;
	}
	xhci_release_memory(&xhci);
	if (xhci.registers != NULL) {
		(void)hcd_os_regs_deinit((hcd_addr)xhci.registers,
			xhci.registers_length);
		xhci.registers = NULL;
	}
	if (xhci.pci_enabled && xhci.pci != NULL) {
		(void)ddekit_pci_disable_device(xhci.pci);
		xhci.pci_enabled = 0;
	}
	if (xhci.command_lock != NULL) {
		ddekit_sem_deinit(xhci.command_lock);
		xhci.command_lock = NULL;
	}
	if (xhci.device_lock != NULL) {
		ddekit_sem_deinit(xhci.device_lock);
		xhci.device_lock = NULL;
	}
	if (xhci.event_lock != NULL) {
		ddekit_sem_deinit(xhci.event_lock);
		xhci.event_lock = NULL;
	}
}
