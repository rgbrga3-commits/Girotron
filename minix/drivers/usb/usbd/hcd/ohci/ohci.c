/*
 * OHCI host controller for the MINIX usbd HCD interface.
 *
 * OHCI controllers are PCI class 0x0c/0x03/0x10 and expose memory mapped
 * registers through BAR0. Transfers are described by endpoint descriptors
 * (ED) and transfer descriptors (TD) linked into four lists (control, bulk,
 * interrupt, isochronous); every completed TD is reported through the done
 * queue of the HCCA.
 *
 * Porque isto deixou de ser um esqueleto (2026-11-28)
 * ---------------------------------------------------
 * Num PC tipico o teclado e o rato USB sao dispositivos de velocidade baixa ou
 * completa e ficam no OHCI (controlador companheiro do EHCI). Enquanto este
 * ficheiro nao soubesse fazer transferencias, o rato so podia chegar ao
 * desktop pela emulacao PS/2 do BIOS -- e quando o BIOS nao a faz, fica sem
 * rato nenhum. Aqui ficam as transferencias de controlo, de massa e de
 * interrupcao (estas na tabela periodica HCCA, ativada por PLE: e o polling
 * que um HID precisa). A conclusao e lida por polling
 * do HccaDoneHead, sem interrupcoes.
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
 *    OHCI register definitions                                              *
 *===========================================================================*/
#define OHCI_PCI_CLASS			0x0cu
#define OHCI_PCI_SUBCLASS		0x03u
#define OHCI_PCI_PROGIF			0x10u
#define OHCI_PCI_BAR			0

#define OHCI_HC_REVISION		0x00
#define OHCI_HC_CONTROL			0x04
#define OHCI_HC_COMMAND_STATUS		0x08
#define OHCI_HC_INTERRUPT_STATUS	0x0c
#define OHCI_HC_INTERRUPT_DISABLE	0x14
#define OHCI_HC_HCCA			0x18
#define OHCI_HC_CONTROL_HEAD_ED		0x20
#define OHCI_HC_CONTROL_CURRENT_ED	0x24
#define OHCI_HC_BULK_HEAD_ED		0x28
#define OHCI_HC_FM_INTERVAL		0x34
#define OHCI_HC_FM_REMAINING		0x38
#define OHCI_HC_FM_NUMBER		0x3c
#define OHCI_HC_PERIODIC_START		0x40
#define OHCI_HC_LS_THRESHOLD		0x44
#define OHCI_HC_RH_DESCRIPTOR_A		0x48
#define OHCI_HC_RH_DESCRIPTOR_B		0x4c
#define OHCI_HC_RH_STATUS		0x50
#define OHCI_HC_RH_PORT_STATUS(port)	(0x54u + 4u * ((port) - 1u))

#define OHCI_CMD_HCR			(1u << 0)
#define OHCI_CMD_CLF			(1u << 1)
#define OHCI_CMD_BLF			(1u << 2)

#define OHCI_INTR_WDH			(1u << 1)

#define OHCI_CTRL_CLE			(1u << 4)
#define OHCI_CTRL_BLE			(1u << 5)
#define OHCI_CTRL_PLE			(1u << 2)
#define OHCI_CTRL_HCFS_SHIFT		6
#define OHCI_CTRL_HCFS_MASK		(3u << OHCI_CTRL_HCFS_SHIFT)
#define OHCI_CTRL_HCFS_RESET		(0u << OHCI_CTRL_HCFS_SHIFT)
#define OHCI_CTRL_HCFS_OPERATIONAL	(2u << OHCI_CTRL_HCFS_SHIFT)

#define OHCI_RH_A_NDP_MASK		0x7fu
#define OHCI_RH_A_NPS			(1u << 9)
#define OHCI_RH_STATUS_LPS		(1u << 0)
#define OHCI_RH_STATUS_DRWE		(1u << 15)

#define OHCI_PORT_CCS			(1u << 0)
#define OHCI_PORT_PES			(1u << 1)
#define OHCI_PORT_PSS			(1u << 2)
#define OHCI_PORT_POCI			(1u << 3)
#define OHCI_PORT_PRS			(1u << 4)
#define OHCI_PORT_PPS			(1u << 8)
#define OHCI_PORT_LSDA			(1u << 9)
#define OHCI_PORT_CSC			(1u << 16)
#define OHCI_PORT_PESC			(1u << 17)
#define OHCI_PORT_PSSC			(1u << 18)
#define OHCI_PORT_OCIC			(1u << 19)
#define OHCI_PORT_PRSC			(1u << 20)
#define OHCI_PORT_CLEAR			(OHCI_PORT_CSC | OHCI_PORT_PESC | \
					OHCI_PORT_PSSC | OHCI_PORT_OCIC | \
					OHCI_PORT_PRSC)

#define OHCI_RESET_TIMEOUT_MS		100u
#define OHCI_PORT_RESET_MS		50u
#define OHCI_MAX_PORTS			15u
#define OHCI_HCCA_BYTES			256u
#define OHCI_HCCA_DONE_HEAD		0x84u
#define OHCI_FM_INTERVAL		0x2edfu	/* 11999: 12 ms frame */
#define OHCI_FM_INTERVAL_FIT		0x2a2fu
#define OHCI_PERIODIC_START		0x2a2fu
#define OHCI_LS_THRESHOLD		0x0628u	/* 628: 64 byte packets */

/*===========================================================================*
 *    ED / TD / HCCA layout                                                  *
 *===========================================================================*/
#define OHCI_ED_FA_SHIFT		0
#define OHCI_ED_EN_SHIFT		7
#define OHCI_ED_D_SHIFT			11
#define OHCI_ED_S			(1u << 13)
#define OHCI_ED_K			(1u << 14)
#define OHCI_ED_F			(1u << 15)
#define OHCI_ED_MPS_SHIFT		16
#define OHCI_ED_DPTR_MASK		0xfffffff0u
#define OHCI_ED_H			1u
#define OHCI_ED_C			2u

#define OHCI_TD_R			(1u << 18)
#define OHCI_TD_DP_SHIFT		19
#define OHCI_TD_DI_SHIFT		21
#define OHCI_TD_T0			(1u << 24)
#define OHCI_TD_T1			(1u << 25)
#define OHCI_TD_EC_SHIFT		26
#define OHCI_TD_CC_SHIFT		28
#define OHCI_TD_CC_MASK			0xf0000000u
#define OHCI_TD_DPTR_MASK		0xfffffff0u

#define OHCI_TD_DP_SETUP		0u
#define OHCI_TD_DP_OUT			1u
#define OHCI_TD_DP_IN			2u
#define OHCI_TD_DATA0			(2u << 24)
#define OHCI_TD_DATA1			(3u << 24)
#define OHCI_TD_EC(n)			((uint32_t)(n) << OHCI_TD_EC_SHIFT)
#define OHCI_TD_DI(n)			((uint32_t)(n) << OHCI_TD_DI_SHIFT)
#define OHCI_TD_DP(n)			((uint32_t)(n) << OHCI_TD_DP_SHIFT)
#define OHCI_TD_CC(n)			((uint32_t)(n) << OHCI_TD_CC_SHIFT)

#define OHCI_CC_NOERROR			0x0u
#define OHCI_CC_STALL			0x4u
#define OHCI_CC_DEVICENOTRESPONDING	0x5u
#define OHCI_CC_DATAUNDERRUN		0x9u
#define OHCI_CC_NOT_ACCESSED		0xfu

/*===========================================================================*
 *    Controller state                                                       *
 *===========================================================================*/
struct ohci_ed {
	volatile uint32_t control;
	volatile uint32_t tail;
	volatile uint32_t head;
	volatile uint32_t next;
} __attribute__((aligned(16)));

struct ohci_td {
	volatile uint32_t control;
	volatile uint32_t buffer;
	volatile uint32_t next;
	volatile uint32_t buffer_end;
} __attribute__((aligned(16)));

struct ohci_hcca {
	volatile uint32_t interrupt_table[32];
	volatile uint16_t frame_number;
	volatile uint16_t pad1;
	volatile uint32_t done_head;
	volatile uint32_t reserved[6];
} __attribute__((aligned(256)));

#define OHCI_ED_COUNT			10u
#define OHCI_TD_SETUP			0u
#define OHCI_TD_DATA			1u
#define OHCI_TD_STATUS			2u
#define OHCI_TD_BULK			3u
#define OHCI_TD_COUNT			4u
#define OHCI_SETUP_BYTES		8u
#define OHCI_DESCRIPTOR_BYTES		4096u
#define OHCI_DATA_BYTES			65536u
#define OHCI_TIMEOUT_MS			3000u
/* Bound the synchronous wait while the periodic schedule retries NAKs. */
#define OHCI_PERIODIC_TABLE_SIZE	32u

enum {
	OHCI_DATA_NONE = 0,
	OHCI_DATA_CONTROL_IN,
	OHCI_DATA_BULK_IN
};

enum {
	OHCI_CODE_ERROR = 0,
	OHCI_CODE_OK = 1
};

/* Software state of each endpoint descriptor (hardware has no spare room). */
struct ohci_endpoint {
	int used;
	hcd_device_state *owner;
	unsigned int endpoint;
	unsigned int direction_in;
	unsigned int control;
	unsigned int address;
	unsigned int max_packet;
	hcd_speed speed;
};

struct ohci_descriptors {
	struct ohci_ed ed[OHCI_ED_COUNT];
	struct ohci_td td[OHCI_TD_COUNT];
	unsigned char setup[OHCI_SETUP_BYTES];
};

struct ohci_controller {
	struct ddekit_pci_dev *pci;
	int pci_enabled;
	hcd_addr bar;
	unsigned long bar_size;
	void *regs;
	unsigned long regs_length;
	unsigned int root_ports;
	unsigned int connected_ports;
	int running;
	volatile int stopping;
	ddekit_thread_t *port_worker;
	hcd_lock *device_lock;
	/*
	 * Serializa as transferencias do controlador (ohci_run). O teclado e o
	 * rato USB tem cada um o seu thread e ambos usam a MESMA tabela periodica
	 * do HCCA (ohci_periodic_list_link ZERA os 32 slots e aponta-os ao ED
	 * desta transferencia). Sem esta trava, um device thread a ligar o seu ED
	 * apagava o do outro a meio da transferencia: "OHCI: interrupt transfer
	 * failed ... halted=1 cc=8" e "USB_HID: interrupt URB failed (-32)" --
	 * a instabilidade que piora com teclado e rato juntos (2026-12-20).
	 */
	hcd_lock *transfer_lock;
	hcd_driver_state driver;

	struct ohci_hcca *hcca;
	hcd_addr hcca_physical;
	struct ohci_descriptors *descriptors;
	hcd_addr descriptors_physical;
	void *data_memory;
	hcd_addr data_physical;
	hcd_addr setup_physical;

	struct ohci_endpoint endpoint[OHCI_ED_COUNT];
	unsigned int next_ed;

	int port_connected[OHCI_MAX_PORTS];

	unsigned int active_endpoint;
	unsigned int last_mode;
	unsigned int last_code;
	unsigned int last_actual;
	unsigned int control_actual;
	unsigned int control_offset;
	hcd_device_state *active_device;
};

static struct ohci_controller ohci;

extern ddekit_usb_connect_cb connect_cb;

static void
ohci_trace(const char *text, unsigned int first, unsigned int second)
{
	char line[96];

	if (snprintf(line, sizeof(line), "%s %u/%u", text, first, second) > 0)
		usbd_trace(line);
}

/*===========================================================================*
 *    Register access (memory mapped)                                        *
 *===========================================================================*/
static uint32_t
ohci_read(unsigned int offset)
{
	return (uint32_t)HCD_RD4(ohci.regs, offset);
}

static void
ohci_write(unsigned int offset, uint32_t value)
{
	HCD_WR4(ohci.regs, offset, value);
}

static int
ohci_port_count(uint32_t descriptor_a)
{
	unsigned int ports = descriptor_a & OHCI_RH_A_NDP_MASK;

	if (ports == 0 || ports > OHCI_MAX_PORTS)
		return 0;
	return (int)ports;
}

/*===========================================================================*
 *    Descriptor helpers                                                     *
 *===========================================================================*/
static struct ohci_ed *
ohci_ed_at(struct ohci_controller *controller, unsigned int index)
{
	return &controller->descriptors->ed[index];
}

static hcd_addr
ohci_ed_physical(struct ohci_controller *controller, unsigned int index)
{
	return controller->descriptors_physical +
		(hcd_addr)index * sizeof(struct ohci_ed);
}

static struct ohci_td *
ohci_td_at(struct ohci_controller *controller, unsigned int index)
{
	return &controller->descriptors->td[index];
}

static hcd_addr
ohci_td_physical(struct ohci_controller *controller, unsigned int index)
{
	return controller->descriptors_physical +
		(hcd_addr)OHCI_ED_COUNT * sizeof(struct ohci_ed) +
		(hcd_addr)index * sizeof(struct ohci_td);
}

static void
ohci_td_setup(struct ohci_td *td, unsigned int dir, unsigned int toggle,
	hcd_addr buffer, unsigned int length, unsigned int di, hcd_addr next)
{
	td->control = OHCI_TD_EC(0u) | OHCI_TD_DP(dir) | OHCI_TD_DI(di) |
		toggle | OHCI_TD_CC(OHCI_CC_NOT_ACCESSED);
	if (length == 0) {
		td->buffer = 0;
		td->buffer_end = 0;
	} else {
		td->buffer = (uint32_t)buffer;
		td->buffer_end = (uint32_t)(buffer + length - 1u);
	}
	td->next = (uint32_t)next;
}

/*
 * BufferRounding: um pacote curto termina a transferencia em vez de a marcar
 * como erro. Sem este bit, ler um descritor mais pequeno do que o pedido (o
 * relatorio HID e o exemplo tipico) dava DataUnderrun e o tamanho lido ficava
 * errado.
 */
static void
ohci_td_allow_short(struct ohci_td *td)
{
	td->control |= OHCI_TD_R;
}

/*===========================================================================*
 *    Endpoint descriptor pool                                               *
 *===========================================================================*/
static void
ohci_ed_program(struct ohci_controller *controller, unsigned int slot,
	unsigned int endpoint, unsigned int direction_in, unsigned int control,
	unsigned int address, hcd_speed speed, unsigned int max_packet)
{
	struct ohci_ed *ed;
	struct ohci_endpoint *state;
	uint32_t value;

	ed = ohci_ed_at(controller, slot);
	state = &controller->endpoint[slot];
	value = (address & 0x7fu) |
		((endpoint & 0xfu) << OHCI_ED_EN_SHIFT);
	if (!control)
		value |= ((direction_in ? OHCI_TD_DP_IN : OHCI_TD_DP_OUT) <<
			OHCI_ED_D_SHIFT);
	if (speed == HCD_SPEED_LOW)
		value |= OHCI_ED_S;
	value |= ((max_packet & 0x7ffu) << OHCI_ED_MPS_SHIFT);
	ed->control = value;
	ed->head = 0;
	ed->tail = 0;
	ed->next = 0;
	__sync_synchronize();

	state->used = 1;
	state->owner = controller->active_device;
	state->endpoint = endpoint;
	state->direction_in = direction_in;
	state->control = control;
	state->address = address;
	state->max_packet = max_packet;
	state->speed = speed;
}

/*
 * Devolve o ED do pipe. Reutilizar o mesmo ED preserva o data toggle que o
 * controlador guarda no bit ToggleCarry do HeadP; reprogramar (endereco ou
 * max packet diferente) repoe o carry, que e o estado de um endpoint novo.
 */
static struct ohci_ed *
ohci_ed_get(struct ohci_controller *controller, unsigned int endpoint,
	unsigned int direction_in, unsigned int control, unsigned int address,
	hcd_speed speed, unsigned int max_packet, unsigned int *slot_out)
{
	struct ohci_endpoint *state;
	struct ohci_ed *ed;
	unsigned int index;
	unsigned int slot;

	slot = OHCI_ED_COUNT;
	for (index = 0; index < OHCI_ED_COUNT; index++) {
		state = &controller->endpoint[index];
		if (state->used && state->owner == controller->active_device &&
			state->endpoint == endpoint &&
			state->direction_in == direction_in &&
			state->control == control) {
			slot = index;
			break;
		}
		if (!state->used && slot == OHCI_ED_COUNT)
			slot = index;
	}
	if (slot == OHCI_ED_COUNT) {
		slot = controller->next_ed % OHCI_ED_COUNT;
		controller->next_ed++;
		USB_MSG("OHCI: no free endpoint descriptor; reusing %u", slot);
	}
	state = &controller->endpoint[slot];
	if (!state->used || state->owner != controller->active_device ||
		state->address != address || state->endpoint != endpoint ||
		state->direction_in != direction_in ||
		state->max_packet != max_packet || state->speed != speed ||
		state->control != control)
		ohci_ed_program(controller, slot, endpoint, direction_in,
			control, address, speed, max_packet);
	ed = ohci_ed_at(controller, slot);
	if (slot_out != NULL)
		*slot_out = slot;
	return ed;
}

/*===========================================================================*
 *    Transfers                                                              *
 *===========================================================================*/
static void
ohci_list_unlink(int control)
{
	ohci_write(control ? OHCI_HC_CONTROL_HEAD_ED : OHCI_HC_BULK_HEAD_ED,
		0u);
}

static void
ohci_periodic_period(unsigned int interval, unsigned int *period_out)
{
	unsigned int period;

	period = 1;
	if (interval == 0)
		interval = 1;
	while (period < interval && period < OHCI_PERIODIC_TABLE_SIZE)
		period <<= 1;
	*period_out = period;
}

static unsigned int
ohci_periodic_timeout_ms(unsigned int interval)
{
	unsigned int period;

	ohci_periodic_period(interval, &period);
	/* Allow the ED to reach its next scheduled HCCA frame before yielding. */
	return period + 2u;
}

static void
ohci_periodic_list_link(struct ohci_controller *controller,
	unsigned int slot, unsigned int interval)
{
	unsigned int frame;
	unsigned int period;
	uint32_t control;

	ohci_periodic_period(interval, &period);

	for (frame = 0; frame < OHCI_PERIODIC_TABLE_SIZE; frame++)
		controller->hcca->interrupt_table[frame] = 0;
	ohci_ed_at(controller, slot)->next = 0;
	for (frame = 0; frame < OHCI_PERIODIC_TABLE_SIZE; frame += period)
		controller->hcca->interrupt_table[frame] =
			(uint32_t)ohci_ed_physical(controller, slot);
	__sync_synchronize();
	control = ohci_read(OHCI_HC_CONTROL);
	if ((control & OHCI_CTRL_PLE) == 0)
		ohci_write(OHCI_HC_CONTROL, control | OHCI_CTRL_PLE);
}

static void
ohci_periodic_list_unlink(struct ohci_controller *controller)
{
	unsigned int frame;
	unsigned int start_frame;
	clock_t start_tick;
	clock_t now_tick;
	uint64_t timeout_ticks;

	start_frame = controller->hcca->frame_number;
	for (frame = 0; frame < OHCI_PERIODIC_TABLE_SIZE; frame++)
		controller->hcca->interrupt_table[frame] = 0;
	__sync_synchronize();

	if (getticks(&start_tick) != 0) {
		USB_MSG("OHCI: cannot read ticks while unlinking periodic list");
		return;
	}
	timeout_ticks = ((uint64_t)100u * sys_hz() + 999u) / 1000u;
	if (timeout_ticks == 0)
		timeout_ticks = 1;
	while (controller->hcca->frame_number == start_frame) {
		ddekit_thread_schedule();
		if (getticks(&now_tick) != 0) {
			USB_MSG("OHCI: cannot read ticks while waiting for frame");
			return;
		}
		if ((uint64_t)now_tick - (uint64_t)start_tick >= timeout_ticks) {
			USB_MSG("OHCI: periodic schedule did not reach next frame");
			return;
		}
	}
}

/*
 * Poe o ED na lista, arranca-a e espera pelo HccaDoneHead.
 *
 * O controlador publica no done queue os TDs que retirou da lista; o ultimo TD
 * de cada transferencia leva DI=0 para o done queue sair no mesmo frame. A
 * espera cede o processador e mede o tempo com getticks. Usa schedule() em
 * todas as voltas: neste DDEKit, msleep() pode nao devolver o controlo ao HCD.
 */
static int
ohci_run(struct ohci_controller *controller, unsigned int slot,
	struct ohci_td *last, unsigned int first_index,
	unsigned int last_index, hcd_addr buffer_base, unsigned int requested,
	unsigned int *actual, unsigned int timeout_ms, int quiet, int control,
	int periodic, unsigned int interval)
{
	struct ohci_ed *ed;
	clock_t start_tick;
	clock_t now_tick;
	uint64_t timeout_ticks;
	int timed_out;
	int halted;
	int wait_expired;
	int idle_interrupt;
	uint16_t start_frame;
	uint16_t frames_elapsed;
	uint32_t carry;
	uint32_t head;
	uint32_t cc;
	unsigned int periodic_period;
	int result;

	(void)last_index;
	/*
	 * UMA transferencia de cada vez neste controlador (2026-12-20). A tabela
	 * periodica do HCCA e' unica e ohci_periodic_list_link() zera-a toda para
	 * apontar ao ED desta transferencia: com o teclado e o rato USB em threads
	 * diferentes, um apagava o ED do outro a meio e ambos falhavam
	 * ("interrupt transfer failed ... cc=8" / "URB failed (-32)"). A trava
	 * cobre tambem o done_head e o estado da HCD, que sao do controlador.
	 */
	if (controller->transfer_lock != NULL)
		ddekit_sem_down(controller->transfer_lock);
	halted = 0;
	wait_expired = 0;
	idle_interrupt = 0;
	ed = ohci_ed_at(controller, slot);
	carry = ed->head & OHCI_ED_C;
	ed->head = (uint32_t)ohci_td_physical(controller, first_index) | carry;
	/*
	 * TailP e o SENTINELA do fim da cadeia, nao o ultimo TD: o controlador
	 * processa enquanto HeadP != TailP e o ultimo TD tem NextTD=0. Com
	 * TailP = ultimo TD (como estava) o TD de estado -- o unico com DI=0 --
	 * nunca era processado e a transferencia ficava sem conclusao
	 * ("OHCI: timeout bytes 18/0" no ensaio diagmm9/10-ohci).
	 */
	ed->tail = (uint32_t)(last->next & OHCI_ED_DPTR_MASK);
	__sync_synchronize();

	controller->hcca->done_head = 0;
	ohci_write(OHCI_HC_INTERRUPT_STATUS, OHCI_INTR_WDH);
	__sync_synchronize();
	start_frame = controller->hcca->frame_number;
	if (periodic) {
		ohci_periodic_period(interval, &periodic_period);
		ohci_periodic_list_link(controller, slot, interval);
	} else {
		periodic_period = 0;
		ohci_write(control ? OHCI_HC_CONTROL_HEAD_ED :
			OHCI_HC_BULK_HEAD_ED,
			(uint32_t)ohci_ed_physical(controller, slot));
		ohci_write(OHCI_HC_COMMAND_STATUS,
			control ? OHCI_CMD_CLF : OHCI_CMD_BLF);
	}

	timed_out = 0;
	if (getticks(&start_tick) != 0) {
		timed_out = 1;
	} else {
		timeout_ticks = ((uint64_t)timeout_ms * sys_hz() + 999u) /
			1000u;
		if (timeout_ticks == 0)
			timeout_ticks = 1;
		for (;;) {
			/* A completion queue may contain earlier TDs in this chain. */
			head = ed->head;
			__sync_synchronize();
			if ((head & OHCI_ED_H) != 0) {
				halted = 1;
				break;
			}
			if ((head & OHCI_ED_DPTR_MASK) ==
					(ed->tail & OHCI_ED_DPTR_MASK))
				break;
			ddekit_thread_schedule();
			if (getticks(&now_tick) != 0) {
				timed_out = 1;
				break;
			}
			if ((uint64_t)now_tick - (uint64_t)start_tick >=
					timeout_ticks) {
				/*
				 * The HC may finish while this thread sleeps.
				 * Recheck completion before reporting a timeout.
				 */
				__sync_synchronize();
				head = ed->head;
				__sync_synchronize();
				if ((head & OHCI_ED_H) != 0)
					halted = 1;
				else if ((head & OHCI_ED_DPTR_MASK) !=
						(ed->tail & OHCI_ED_DPTR_MASK)) {
					timed_out = 1;
					wait_expired = 1;
				}
				break;
			}
		}
	}

	frames_elapsed = (uint16_t)(controller->hcca->frame_number -
		start_frame);
	if (periodic)
		ohci_periodic_list_unlink(controller);
	else
		ohci_list_unlink(control);
	__sync_synchronize();
	head = ed->head;
	halted = (head & OHCI_ED_H) != 0;
	timed_out = !halted &&
		((head & OHCI_ED_DPTR_MASK) !=
		 (ed->tail & OHCI_ED_DPTR_MASK));
	cc = (last->control & OHCI_TD_CC_MASK) >> OHCI_TD_CC_SHIFT;
	if (periodic && timed_out && wait_expired &&
	    frames_elapsed >= periodic_period &&
	    cc == OHCI_CC_NOT_ACCESSED) {
		/*
		 * An interrupt endpoint may NAK indefinitely while its HID has
		 * no report. That is an empty poll, not a failed USB transfer.
		 */
		idle_interrupt = 1;
		timed_out = 0;
	}
	controller->hcca->done_head = 0;
	ohci_write(OHCI_HC_INTERRUPT_STATUS, OHCI_INTR_WDH);
	__sync_synchronize();

	if (idle_interrupt) {
		ed->head &= OHCI_ED_C;
		ed->tail = 0;
		__sync_synchronize();
		if (actual != NULL)
			*actual = 0;
		result = EXIT_SUCCESS;
		goto out;
	}

	if (timed_out || halted) {
		if (periodic) {
			static unsigned int interrupt_failures;

			if (interrupt_failures < 4u) {
				interrupt_failures++;
				USB_MSG("OHCI: interrupt transfer failed "
					"timeout=%d halted=%d cc=%u frames=%u",
					timed_out, halted, cc, frames_elapsed);
			}
		}
		if (!quiet || halted) {
			USB_MSG("OHCI timeout ED head/tail=0x%08x/0x%08x",
				ed->head, ed->tail);
			USB_MSG("OHCI timeout HC control/status=0x%08x/0x%08x",
				ohci_read(OHCI_HC_CONTROL),
				ohci_read(OHCI_HC_INTERRUPT_STATUS));
			USB_MSG("OHCI timeout control head/current=0x%08x/"
				"0x%08x", ohci_read(OHCI_HC_CONTROL_HEAD_ED),
				ohci_read(OHCI_HC_CONTROL_CURRENT_ED));
			USB_MSG("OHCI timeout command/done/last=0x%08x/0x%08x/"
				"0x%08x", ohci_read(OHCI_HC_COMMAND_STATUS),
				controller->hcca->done_head, last->control);
		}
		/* O TD nao foi retirado: esvazia o ED para nao ser apanhado
		 * pela transferencia seguinte. */
		ed->head &= OHCI_ED_C;
		ed->tail = 0;
		__sync_synchronize();

		if (!quiet) {
			if (timed_out) {
				ohci_trace("OHCI: timeout bytes", requested, 0);
				USB_MSG("OHCI: transfer timed out after %u ms "
					"(%u bytes)", timeout_ms, requested);
			} else {
				ohci_trace("OHCI: halted bytes", requested, 0);
				USB_MSG("OHCI: transfer halted (last TD 0x%08x)",
					last->control);
			}
		}
		result = EXIT_FAILURE;
		goto out;
	}

	if (actual != NULL) {
		if (last->buffer == 0)
			*actual = requested;
		else if (last->buffer >= (uint32_t)buffer_base)
			*actual = (unsigned int)(last->buffer -
				(uint32_t)buffer_base);
		else
			*actual = 0;
		if (*actual > requested)
			*actual = requested;
	}
	if (periodic) {
		static unsigned int interrupt_completions;

		if (interrupt_completions < 8u) {
			interrupt_completions++;
			ohci_trace("OHCI: periodic transfer bytes/interval",
				actual != NULL ? *actual : 0, interval);
		}
	}
	cc = (last->control & OHCI_TD_CC_MASK) >> OHCI_TD_CC_SHIFT;
	if (cc != OHCI_CC_NOERROR && cc != OHCI_CC_DATAUNDERRUN) {
		if (!quiet) {
			ohci_trace("OHCI: failed cc/bytes", cc, requested);
			USB_MSG("OHCI: transfer failed (cc %u)", cc);
		}
		result = EXIT_FAILURE;
		goto out;
	}
	result = EXIT_SUCCESS;

out:
	if (controller->transfer_lock != NULL)
		ddekit_sem_up(controller->transfer_lock);
	return result;
}

static int
ohci_submit_control(struct ohci_controller *controller, hcd_ctrlrequest *setup)
{
	hcd_device_state *device;
	struct ohci_td *first, *data, *last;
	unsigned int slot;
	unsigned int length;
	unsigned int actual;
	int direction_in;

	device = controller->driver.active_device;
	if (device == NULL) {
		USB_MSG("OHCI: control request without an active device");
		return EXIT_FAILURE;
	}
	length = setup->wLength;
	if (length > OHCI_DATA_BYTES)
		return EXIT_FAILURE;
	direction_in = (setup->bRequestType & 0x80u) != 0;
	if (length != 0 && !direction_in) {
		USB_MSG("OHCI: control OUT data is not supported by the "
			"generic HCD");
		return EXIT_FAILURE;
	}

	memcpy(controller->descriptors->setup, setup, 8);
	first = ohci_td_at(controller, OHCI_TD_SETUP);
	data = ohci_td_at(controller, OHCI_TD_DATA);
	last = ohci_td_at(controller, OHCI_TD_STATUS);
	(void)ohci_ed_get(controller, 0, 0, 1, device->current_address,
		device->speed, device->max_packet_size, &slot);
	if (length != 0) {
		ohci_td_setup(first, OHCI_TD_DP_SETUP, OHCI_TD_DATA0,
			controller->setup_physical, 8, 7,
			ohci_td_physical(controller, OHCI_TD_DATA));
		ohci_td_setup(data, OHCI_TD_DP_IN, OHCI_TD_DATA1,
			controller->data_physical, length, 7,
			ohci_td_physical(controller, OHCI_TD_STATUS));
		ohci_td_allow_short(data);
		/* Estado: direccao oposta a dos dados. */
		ohci_td_setup(last, OHCI_TD_DP_OUT, OHCI_TD_DATA1, 0, 0, 0, 0);
	} else {
		ohci_td_setup(first, OHCI_TD_DP_SETUP, OHCI_TD_DATA0,
			controller->setup_physical, 8, 7,
			ohci_td_physical(controller, OHCI_TD_STATUS));
		/* Sem dados: o estado e um IN. */
		ohci_td_setup(last, OHCI_TD_DP_IN, OHCI_TD_DATA1, 0, 0, 0, 0);
	}
	__sync_synchronize();

	controller->control_actual = 0;
	controller->control_offset = 0;
	controller->last_mode = (length != 0) ?
		OHCI_DATA_CONTROL_IN : OHCI_DATA_NONE;
	ohci_trace("OHCI: control request/length", setup->bRequest, length);
	USB_MSG("OHCI: control request %u type 0x%02x length %u",
		setup->bRequest, setup->bRequestType, length);
	if (ohci_run(controller, slot, last, OHCI_TD_SETUP, OHCI_TD_STATUS,
			controller->data_physical, length, &actual,
			OHCI_TIMEOUT_MS, 0, 1, 0, 0) != EXIT_SUCCESS) {
		controller->last_code = OHCI_CODE_ERROR;
		return EXIT_FAILURE;
	}
	if (length != 0) {
		/*
		 * O tamanho lido sai do TD de DADOS (o de estado tem buffer 0):
		 * o controlador poe CBP a 0 quando transferiu tudo e avanca-o
		 * quando o pacote foi curto.
		 */
		uint32_t cbp = data->buffer;

		if (cbp == 0)
			actual = length;
		else if (cbp >= (uint32_t)controller->data_physical &&
				(cbp - (uint32_t)controller->data_physical) <= length)
			actual = (unsigned int)(cbp -
				(uint32_t)controller->data_physical);
		else
			actual = 0;
		controller->control_actual = actual;
		controller->control_offset = 0;
	}
	controller->last_actual = actual;
	controller->last_code = OHCI_CODE_OK;
	return EXIT_SUCCESS;
}

static int
ohci_submit_bulk(struct ohci_controller *controller, hcd_datarequest *request)
{
	hcd_device_state *device;
	struct ohci_td *td;
	unsigned int slot;
	unsigned int length;
	unsigned int actual;
	unsigned int timeout_ms;
	int direction_in;
	int quiet;
	int is_interrupt;

	device = controller->driver.active_device;
	if (device == NULL)
		return EXIT_FAILURE;
	is_interrupt = (request->type == HCD_TRANSFER_INTERRUPT);
	if (request->type != HCD_TRANSFER_BULK && !is_interrupt) {
		USB_MSG("OHCI: transfer type %u is not supported",
			(unsigned int)request->type);
		return EXIT_FAILURE;
	}
	if (request->data_left <= 0)
		return EXIT_FAILURE;
	direction_in = request->direction == HCD_DIRECTION_IN;
	length = (unsigned int)request->data_left;
	if (length > OHCI_DATA_BYTES)
		length = OHCI_DATA_BYTES;
	if (!direction_in) {
		if (length > request->max_packet_size)
			length = request->max_packet_size;
		memcpy(controller->data_memory, request->data, length);
	}

	/*
	 * Endpoints de interrupcao usam a tabela periodica HCCA/PLE; endpoints
	 * bulk continuam na lista bulk. O timeout de interrupcao acomoda o
	 * intervalo do HID sem misturar o buffer com uma transferencia bulk.
	 */
	timeout_ms = is_interrupt ?
		ohci_periodic_timeout_ms(request->interval) : OHCI_TIMEOUT_MS;
	quiet = is_interrupt;
	td = ohci_td_at(controller, OHCI_TD_BULK);
	(void)ohci_ed_get(controller, request->endpoint, direction_in, 0,
		device->current_address, device->speed,
		request->max_packet_size, &slot);
	ohci_td_setup(td, direction_in ? OHCI_TD_DP_IN : OHCI_TD_DP_OUT,
		0, controller->data_physical, length, 0, 0);
	if (direction_in)
		ohci_td_allow_short(td);
	__sync_synchronize();
	if (!is_interrupt) {
		ohci_trace("OHCI: bulk endpoint/length", request->endpoint,
			length);
		usbd_trace(direction_in ? "OHCI: submit bulk IN" :
			"OHCI: submit bulk OUT");
	}
	if (ohci_run(controller, slot, td, OHCI_TD_BULK, OHCI_TD_BULK,
			controller->data_physical, length, &actual, timeout_ms,
			quiet, 0, is_interrupt, request->interval) != EXIT_SUCCESS) {
		controller->last_code = OHCI_CODE_ERROR;
		return EXIT_FAILURE;
	}
	controller->last_actual = direction_in ? actual : length;
	controller->last_mode = direction_in ? OHCI_DATA_BULK_IN :
		OHCI_DATA_NONE;
	controller->last_code = OHCI_CODE_OK;
	if (direction_in && !is_interrupt)
		USB_MSG("OHCI: bulk IN completed %u bytes on endpoint %u",
			actual, (unsigned int)request->endpoint);
	return EXIT_SUCCESS;
}

/*===========================================================================*
 *    Controller bring-up                                                    *
 *===========================================================================*/
static int
ohci_controller_reset(struct ohci_controller *controller)
{
	unsigned int wait;
	uint32_t control;

	/* HCR reinicia o controlador; o bit limpa-se quando o reset acaba. */
	ohci_write(OHCI_HC_COMMAND_STATUS, OHCI_CMD_HCR);
	for (wait = 0; wait < OHCI_RESET_TIMEOUT_MS; wait++) {
		if ((ohci_read(OHCI_HC_COMMAND_STATUS) & OHCI_CMD_HCR) == 0)
			break;
		ddekit_thread_msleep(1);
	}
	if (wait == OHCI_RESET_TIMEOUT_MS) {
		USB_MSG("OHCI: host controller reset timed out");
		return EXIT_FAILURE;
	}
	ohci_write(OHCI_HC_INTERRUPT_DISABLE, 0xffffffffu);
	/* Passar por USBRESET antes de configurar (exigido pela especificacao). */
	control = ohci_read(OHCI_HC_CONTROL) & ~OHCI_CTRL_HCFS_MASK;
	ohci_write(OHCI_HC_CONTROL, control);
	for (wait = 0; wait < OHCI_RESET_TIMEOUT_MS; wait++) {
		if ((ohci_read(OHCI_HC_CONTROL) & OHCI_CTRL_HCFS_MASK) ==
				OHCI_CTRL_HCFS_RESET)
			break;
		ddekit_thread_msleep(1);
	}
	if (wait == OHCI_RESET_TIMEOUT_MS) {
		USB_MSG("OHCI: controller did not reach the reset state");
		return EXIT_FAILURE;
	}
	/* Temporizacao de frames e HCCA antes de o controlador correr. */
	ohci_write(OHCI_HC_FM_INTERVAL,
		(OHCI_FM_INTERVAL << 16) | OHCI_FM_INTERVAL_FIT);
	ohci_write(OHCI_HC_PERIODIC_START, OHCI_PERIODIC_START);
	ohci_write(OHCI_HC_LS_THRESHOLD, OHCI_LS_THRESHOLD);
	ohci_write(OHCI_HC_HCCA, (uint32_t)controller->hcca_physical);
	if ((ohci_read(OHCI_HC_HCCA) & ~0xffu) !=
			(uint32_t)controller->hcca_physical) {
		USB_MSG("OHCI: HCCA address did not stick");
		return EXIT_FAILURE;
	}
	/* Listas vazias e ligadas: o ED a processar e posto por transferencia. */
	ohci_write(OHCI_HC_CONTROL_HEAD_ED, 0);
	ohci_write(OHCI_HC_BULK_HEAD_ED, 0);
	for (wait = 0; wait < OHCI_PERIODIC_TABLE_SIZE; wait++)
		controller->hcca->interrupt_table[wait] = 0;
	control = (control & ~OHCI_CTRL_HCFS_MASK) |
		OHCI_CTRL_HCFS_OPERATIONAL | OHCI_CTRL_CLE | OHCI_CTRL_BLE |
		OHCI_CTRL_PLE;
	ohci_write(OHCI_HC_CONTROL, control);
	for (wait = 0; wait < OHCI_RESET_TIMEOUT_MS; wait++) {
		if ((ohci_read(OHCI_HC_CONTROL) & OHCI_CTRL_HCFS_MASK) ==
				OHCI_CTRL_HCFS_OPERATIONAL)
			break;
		ddekit_thread_msleep(1);
	}
	if (wait == OHCI_RESET_TIMEOUT_MS) {
		USB_MSG("OHCI: controller did not reach the operational state");
		return EXIT_FAILURE;
	}
	USB_MSG("OHCI: controller running (revision 0x%02x HcControl=0x%08x)",
		ohci_read(OHCI_HC_REVISION) & 0xffu,
		ohci_read(OHCI_HC_CONTROL));
	return EXIT_SUCCESS;
}

/*===========================================================================*
 *    Root ports                                                            *
 *===========================================================================*/
static void
ohci_port_power(struct ohci_controller *controller)
{
	unsigned int port;
	uint32_t status;

	for (port = 1; port <= controller->root_ports; port++) {
		status = ohci_read(OHCI_HC_RH_PORT_STATUS(port));
		if (status & OHCI_PORT_CLEAR)
			ohci_write(OHCI_HC_RH_PORT_STATUS(port),
				status & OHCI_PORT_CLEAR);
		if ((status & OHCI_PORT_PPS) == 0)
			ohci_write(OHCI_HC_RH_PORT_STATUS(port),
				OHCI_PORT_PPS);
	}
}

static unsigned int
ohci_port_for_device(struct ohci_controller *controller,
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

static void
ohci_scan_port(struct ohci_controller *controller, unsigned int port)
{
	hcd_device_state *device;
	unsigned int index;
	uint32_t status;

	if (port == 0 || port > controller->root_ports ||
			port > OHCI_MAX_PORTS)
		return;
	index = port - 1u;
	status = ohci_read(OHCI_HC_RH_PORT_STATUS(port));
	if (status & OHCI_PORT_CLEAR)
		ohci_write(OHCI_HC_RH_PORT_STATUS(port),
			status & OHCI_PORT_CLEAR);

	if (status & OHCI_PORT_CCS) {
		if (controller->port_connected[index])
			return;
		controller->port_connected[index] = 1;
		hcd_update_port(&controller->driver, (hcd_reg1)index,
			HCD_EVENT_CONNECTED);
		device = controller->driver.port_device[index];
		USB_MSG("OHCI: root port %u connected (status 0x%08x%s)",
			port, status,
			(status & OHCI_PORT_LSDA) ? ", low speed" : "");
		usbd_trace("OHCI: root port connected");
		hcd_handle_event(device, HCD_EVENT_CONNECTED, HCD_UNUSED_VAL);
		return;
	}

	if (!controller->port_connected[index])
		return;
	controller->port_connected[index] = 0;
	device = controller->driver.port_device[index];
	if (device != NULL) {
		if (controller->active_device == device)
			controller->active_device = NULL;
		usbd_trace("OHCI: port status change with device detached");
		hcd_handle_event(device, HCD_EVENT_DISCONNECTED, HCD_UNUSED_VAL);
		hcd_update_port(&controller->driver, (hcd_reg1)index,
			HCD_EVENT_DISCONNECTED);
	}
	USB_MSG("OHCI: root port %u disconnected", port);
}

static unsigned int
ohci_scan_ports(struct ohci_controller *controller)
{
	unsigned int port;
	unsigned int connected;
	uint32_t status;

	connected = 0;
	for (port = 1; port <= controller->root_ports; port++) {
		status = ohci_read(OHCI_HC_RH_PORT_STATUS(port));
		USB_MSG("OHCI: port %u status 0x%08x%s%s%s", port, status,
			(status & OHCI_PORT_CCS) ? " connected" : " empty",
			(status & OHCI_PORT_PES) ? " enabled" : "",
			(status & OHCI_PORT_LSDA) ? " low-speed" : " full-speed");
		if (status & OHCI_PORT_CLEAR)
			ohci_write(OHCI_HC_RH_PORT_STATUS(port),
				status & OHCI_PORT_CLEAR);
		if (status & OHCI_PORT_CCS)
			connected++;
	}
	controller->connected_ports = connected;
	ohci_trace("OHCI: ports/devices", controller->root_ports, connected);
	USB_MSG("OHCI: controller ready, %u root port(s), %u connected",
		controller->root_ports, connected);
	usbd_trace("OHCI: controller ready for transfers");
	return connected;
}

static void
ohci_port_worker(void *argument)
{
	struct ohci_controller *controller = argument;
	unsigned int port;

	while (!controller->stopping) {
		if (connect_cb != NULL) {
			for (port = 1; port <= controller->root_ports; port++)
				ohci_scan_port(controller, port);
		}
		ddekit_thread_msleep(50);
	}
	ddekit_thread_exit();
}

/*===========================================================================*
 *    HCD driver operations                                                  *
 *===========================================================================*/
static void
ohci_signal_endpoint(struct ohci_controller *controller, unsigned int endpoint)
{
	hcd_device_state *device;

	device = controller->driver.active_device;
	if (device == NULL)
		device = controller->active_device;
	if (device == NULL)
		return;
	hcd_device_continue(device, HCD_EVENT_ENDPOINT, (hcd_reg1)endpoint);
}

/*
 * Pares (endereco, endpoint) que o rasto "setup device/endpoint" anota uma
 * unica vez. O HCD generico chama ohci_setup_device() a CADA transferencia
 * (hcd.c: hcd_setup_packet e hcd_data_transfer), incluindo os polls de
 * interrupcao do teclado e do rato (intervalo de 10 ms). Cada linha desse
 * rasto custa tres write() em /var/run/girotron-hdc.log: com dois
 * dispositivos HID o ficheiro enchia os 32 KB e era truncado de poucos em
 * poucos segundos, e o usbd (e o VFS) passavam o tempo a escrever o registo
 * -- era o trabalho continuo que tornava a interface lenta desde o arranque
 * (sonda de 2026-12-17: "USBD-TRACE: OHCI: setup device/endpoint 1/1"
 * repetido sem fim e o registo com 0 s de idade).
 */
#define OHCI_TRACED_PAIRS 8

static void
ohci_setup_device(void *private_data, hcd_reg1 endpoint, hcd_reg1 address,
	hcd_datatog *tx_toggle, hcd_datatog *rx_toggle)
{
	struct ohci_controller *controller = private_data;
	static uint32_t traced_pairs[OHCI_TRACED_PAIRS];
	uint32_t key;
	unsigned int free_slot = OHCI_TRACED_PAIRS;
	unsigned int i;

	(void)tx_toggle;
	(void)rx_toggle;
	controller->active_device = controller->driver.active_device;
	controller->active_endpoint = endpoint;
	/*
	 * So' se anota a PRIMEIRA vez que cada par (endereco, endpoint) e'
	 * preparado; as mudancas de estado continuam visiveis pelos outros
	 * rastos (reset, portas, falha de transferencia). O "+1" evita que o
	 * par (0, 0) -- o pipe de controlo por omissao da enumeracao -- se
	 * confunda com uma entrada livre da tabela.
	 */
	key = (((uint32_t)address << 8) | (uint32_t)endpoint) + 1u;
	for (i = 0; i < OHCI_TRACED_PAIRS; i++) {
		if (traced_pairs[i] == key)
			return;
		if (traced_pairs[i] == 0u && free_slot == OHCI_TRACED_PAIRS)
			free_slot = i;
	}
	if (free_slot < OHCI_TRACED_PAIRS)
		traced_pairs[free_slot] = key;
	ohci_trace("OHCI: setup device/endpoint", address, endpoint);
}

static int
ohci_reset_device(void *private_data, hcd_speed *speed)
{
	struct ohci_controller *controller = private_data;
	hcd_device_state *device;
	unsigned int port;
	unsigned int wait;
	uint32_t status;

	device = controller->driver.active_device;
	controller->active_device = device;
	controller->active_endpoint = 0;
	port = ohci_port_for_device(controller, device);
	ohci_trace("OHCI: reset port", port, 0);
	if (port == 0) {
		USB_MSG("OHCI: reset_device without a connected root port");
		return EXIT_FAILURE;
	}
	status = ohci_read(OHCI_HC_RH_PORT_STATUS(port));
	ohci_trace("OHCI: reset status", status, 0);
	if ((status & OHCI_PORT_CCS) == 0) {
		USB_MSG("OHCI: root port %u lost its device", port);
		return EXIT_FAILURE;
	}
	*speed = (status & OHCI_PORT_LSDA) ? HCD_SPEED_LOW : HCD_SPEED_FULL;
	USB_MSG("OHCI: resetting device on root port %u", port);
	ohci_write(OHCI_HC_RH_PORT_STATUS(port), OHCI_PORT_PRS);
	for (wait = 0; wait < OHCI_RESET_TIMEOUT_MS; wait++) {
		status = ohci_read(OHCI_HC_RH_PORT_STATUS(port));
		if ((status & OHCI_PORT_PRS) == 0)
			break;
		ddekit_thread_msleep(1);
	}
	ddekit_thread_msleep(10);
	status = ohci_read(OHCI_HC_RH_PORT_STATUS(port));
	if (status & OHCI_PORT_CLEAR)
		ohci_write(OHCI_HC_RH_PORT_STATUS(port),
			status & OHCI_PORT_CLEAR);
	ohci_trace("OHCI: reset wait status", status, wait);
	USB_MSG("OHCI: root port %u reset, status 0x%08x", port, status);
	if ((status & OHCI_PORT_PES) == 0) {
		USB_MSG("OHCI: root port %u did not enable after reset", port);
		return EXIT_FAILURE;
	}
	return EXIT_SUCCESS;
}

static void
ohci_setup_stage(void *private_data, hcd_ctrlrequest *setup)
{
	struct ohci_controller *controller = private_data;

	if (ohci_submit_control(controller, setup) != EXIT_SUCCESS) {
		controller->last_code = OHCI_CODE_ERROR;
		controller->last_mode = OHCI_DATA_NONE;
	}
	ohci_signal_endpoint(controller, 0);
}

static void
ohci_rx_stage(void *private_data, hcd_datarequest *request)
{
	struct ohci_controller *controller = private_data;

	if (ohci_submit_bulk(controller, request) != EXIT_SUCCESS) {
		controller->last_code = OHCI_CODE_ERROR;
		controller->last_actual = 0;
		controller->last_mode = OHCI_DATA_NONE;
	}
	ohci_signal_endpoint(controller, request->endpoint);
}

static void
ohci_tx_stage(void *private_data, hcd_datarequest *request)
{
	struct ohci_controller *controller = private_data;

	if (ohci_submit_bulk(controller, request) != EXIT_SUCCESS) {
		controller->last_code = OHCI_CODE_ERROR;
		controller->last_actual = 0;
		controller->last_mode = OHCI_DATA_NONE;
	}
	ohci_signal_endpoint(controller, request->endpoint);
}

static void
ohci_in_data_stage(void *private_data)
{
	ohci_signal_endpoint(private_data, 0);
}

static void
ohci_out_data_stage(void *private_data)
{
	ohci_signal_endpoint(private_data, 0);
}

static void
ohci_in_status_stage(void *private_data)
{
	ohci_signal_endpoint(private_data, 0);
}

static void
ohci_out_status_stage(void *private_data)
{
	ohci_signal_endpoint(private_data, 0);
}

static int
ohci_read_data(void *private_data, hcd_reg1 *buffer, hcd_reg1 endpoint)
{
	struct ohci_controller *controller = private_data;
	unsigned int length;

	if (buffer == NULL)
		return 0;
	if (endpoint == HCD_DEFAULT_EP &&
			controller->last_mode == OHCI_DATA_CONTROL_IN) {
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
	if (controller->last_mode == OHCI_DATA_BULK_IN) {
		length = controller->last_actual;
		if (length > OHCI_DATA_BYTES)
			length = OHCI_DATA_BYTES;
		memcpy(buffer, controller->data_memory, length);
		controller->last_mode = OHCI_DATA_NONE;
		return (int)length;
	}
	return 0;
}

static int
ohci_check_error(void *private_data, hcd_transfer transfer, hcd_reg1 endpoint,
	hcd_direction direction)
{
	struct ohci_controller *controller = private_data;

	(void)transfer;
	(void)endpoint;
	(void)direction;
	return controller->last_code == OHCI_CODE_OK ?
		EXIT_SUCCESS : EXIT_FAILURE;
}

/*===========================================================================*
 *    PCI probing and driver registration                                    *
 *===========================================================================*/
static struct ddekit_pci_dev *
ohci_find_pci_device(int *bus, int *device, int *function)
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
		if (((class_code >> 16) & 0xffu) == OHCI_PCI_CLASS &&
			((class_code >> 8) & 0xffu) == OHCI_PCI_SUBCLASS &&
			(class_code & 0xffu) == OHCI_PCI_PROGIF) {
			*bus = any_bus;
			*device = any_device;
			*function = any_function;
			return pci;
		}
		/* Os filtros voltam a ANY antes de cada procura (ver o EHCI). */
		any_bus = DDEKIT_PCI_ANY_ID;
		any_device = DDEKIT_PCI_ANY_ID;
		any_function = DDEKIT_PCI_ANY_ID;
		pci = ddekit_pci_find_device(&any_bus, &any_device,
			&any_function, pci);
	}
	return NULL;
}

void ohci_pci_deinit(void);

int
ohci_pci_init(void)
{
	struct ddekit_pci_dev *pci;
	ddekit_pci_res_t *resource;
	unsigned int class_code;
	int ports;
	int bus;
	int device;
	int function;

	memset(&ohci, 0, sizeof(ohci));
	ddekit_pci_init();
	bus = device = function = DDEKIT_PCI_ANY_ID;
	pci = ohci_find_pci_device(&bus, &device, &function);
	if (pci == NULL) {
		USB_MSG("OHCI: no PCI class 0x0c0310 controller found");
		return EXIT_FAILURE;
	}
	ohci.pci = pci;
	class_code = ddekit_pci_get_dev_class(pci);
	{
		char *slot_name = ddekit_pci_get_slot_name(pci);

		USB_MSG("OHCI: found PCI %s class %06x id %04x:%04x",
			slot_name != NULL ? slot_name : "(no slot name)",
			class_code, ddekit_pci_get_vendor(pci),
			ddekit_pci_get_device_id(pci));
	}
	if (ddekit_pci_enable_device(pci) != EXIT_SUCCESS) {
		USB_MSG("OHCI: enabling the PCI device failed");
		return EXIT_FAILURE;
	}
	ohci.pci_enabled = 1;
	ddekit_pci_set_master(pci);
	resource = ddekit_pci_get_resource(pci, OHCI_PCI_BAR);
	if (resource == NULL ||
			(resource->flags & DDEKIT_PCI_RESOURCE_MEM) == 0 ||
			resource->start == 0 || resource->end < resource->start) {
		USB_MSG("OHCI: BAR0 is not a valid memory resource");
		goto fail;
	}
	ohci.bar = (hcd_addr)resource->start;
	ohci.bar_size = resource->end - resource->start + 1u;
	ohci.regs_length = ohci.bar_size;
	ohci.regs = hcd_os_regs_init(ohci.bar, ohci.regs_length);
	if (ohci.regs == NULL) {
		USB_MSG("OHCI: mapping BAR0 at 0x%lx failed",
			(unsigned long)ohci.bar);
		goto fail;
	}
	ports = ohci_port_count(ohci_read(OHCI_HC_RH_DESCRIPTOR_A));
	if (ports == 0) {
		USB_MSG("OHCI: invalid root port count");
		goto fail;
	}
	ohci.root_ports = (unsigned int)ports;
	USB_MSG("OHCI: %u root port(s), revision 0x%02x", ohci.root_ports,
		ohci_read(OHCI_HC_REVISION) & 0xffu);

ohci.hcca = hcd_os_dma_alloc(OHCI_HCCA_BYTES, &ohci.hcca_physical);
	if (ohci.hcca == NULL) {
		USB_MSG("OHCI: HCCA allocation failed");
		goto fail;
	}
	memset(ohci.hcca, 0, OHCI_HCCA_BYTES);
	ohci.descriptors = hcd_os_dma_alloc(OHCI_DESCRIPTOR_BYTES,
		&ohci.descriptors_physical);
	if (ohci.descriptors == NULL) {
		USB_MSG("OHCI: descriptor allocation failed");
		goto fail;
	}
	memset(ohci.descriptors, 0, OHCI_DESCRIPTOR_BYTES);
	ohci.data_memory = hcd_os_dma_alloc(OHCI_DATA_BYTES,
		&ohci.data_physical);
	if (ohci.data_memory == NULL) {
		USB_MSG("OHCI: data buffer allocation failed");
		goto fail;
	}
	memset(ohci.data_memory, 0, OHCI_DATA_BYTES);
	ohci.setup_physical = ohci.descriptors_physical +
		(hcd_addr)OHCI_ED_COUNT * sizeof(struct ohci_ed) +
		(hcd_addr)OHCI_TD_COUNT * sizeof(struct ohci_td);
	ohci.device_lock = ddekit_sem_init(1);
	if (ohci.device_lock == NULL) {
		USB_MSG("OHCI: failed to create the device lock");
		goto fail;
	}
	ohci.transfer_lock = ddekit_sem_init(1);
	if (ohci.transfer_lock == NULL) {
		USB_MSG("OHCI: failed to create the transfer lock");
		goto fail;
	}

	ohci.driver.private_data = &ohci;
	ohci.driver.device_lock = ohci.device_lock;
	ohci.driver.setup_device = ohci_setup_device;
	ohci.driver.reset_device = ohci_reset_device;
	ohci.driver.setup_stage = ohci_setup_stage;
	ohci.driver.rx_stage = ohci_rx_stage;
	ohci.driver.tx_stage = ohci_tx_stage;
	ohci.driver.in_data_stage = ohci_in_data_stage;
	ohci.driver.out_data_stage = ohci_out_data_stage;
	ohci.driver.in_status_stage = ohci_in_status_stage;
	ohci.driver.out_status_stage = ohci_out_status_stage;
	ohci.driver.read_data = ohci_read_data;
	ohci.driver.check_error = ohci_check_error;

	usbd_trace("OHCI: controller found");
	if (ohci_controller_reset(&ohci) != EXIT_SUCCESS)
		goto fail;
	ohci.running = 1;
	ohci_port_power(&ohci);
	ddekit_thread_msleep(100);
	ohci_scan_ports(&ohci);
	ohci.port_worker = ddekit_thread_create(ohci_port_worker, &ohci,
		"ohci-port");
	if (ohci.port_worker == NULL) {
		USB_MSG("OHCI: failed to create the port worker");
		goto fail;
	}
	USB_MSG("OHCI: PCI BAR0=0x%lx size=%lu; polling transfers active",
		(unsigned long)ohci.bar, ohci.bar_size);
	return EXIT_SUCCESS;

fail:
	ohci_pci_deinit();
	return EXIT_FAILURE;
}

/* Portas com dispositivo no ultimo varrimento (escolha do HCD). */
int
ohci_pci_has_devices(void)
{
	return (int)ohci.connected_ports;
}

void
ohci_pci_deinit(void)
{
	ohci.stopping = 1;
	if (ohci.port_worker != NULL) {
		ddekit_thread_terminate(ohci.port_worker);
		ohci.port_worker = NULL;
	}
	if (ohci.regs != NULL) {
		ohci_write(OHCI_HC_CONTROL, 0);
		hcd_os_regs_deinit(ohci.bar, ohci.regs_length);
		ohci.regs = NULL;
	}
	if (ohci.descriptors != NULL) {
		hcd_os_dma_free(ohci.descriptors, OHCI_DESCRIPTOR_BYTES);
		ohci.descriptors = NULL;
	}
	if (ohci.data_memory != NULL) {
		hcd_os_dma_free(ohci.data_memory, OHCI_DATA_BYTES);
		ohci.data_memory = NULL;
	}
	if (ohci.hcca != NULL) {
		hcd_os_dma_free(ohci.hcca, OHCI_HCCA_BYTES);
		ohci.hcca = NULL;
	}
	if (ohci.device_lock != NULL) {
		ddekit_sem_deinit(ohci.device_lock);
		ohci.device_lock = NULL;
	}
	if (ohci.transfer_lock != NULL) {
		ddekit_sem_deinit(ohci.transfer_lock);
		ohci.transfer_lock = NULL;
	}
	if (ohci.pci_enabled && ohci.pci != NULL)
		ddekit_pci_disable_device(ohci.pci);
	memset(&ohci, 0, sizeof(ohci));
}