/*
 * Minimal UHCI host controller for the MINIX usbd HCD interface.
 *
 * UHCI controllers are PCI class 0x0c/0x03/0x00 and expose their registers
 * through an I/O port BAR (BAR4). The driver brings the controller up (reset,
 * frame list, root port scan), registers the HCD operations and implements
 * control and bulk/interrupt transfers synchronously: a queue head with a run
 * of TDs is installed in frame 0 of the frame list and the completion poll
 * watches the TD status bits, so usbd never blocks waiting for a completion
 * that will not arrive. Completion is polled with msleep; the driver does not
 * use an interrupt line, which keeps it independent of PIC/MSI routing.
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
 *    UHCI register and bit definitions                                      *
 *===========================================================================*/
#define UHCI_PCI_CLASS			0x0cu
#define UHCI_PCI_SUBCLASS		0x03u
#define UHCI_PCI_PROGIF			0x00u
#define UHCI_PCI_BAR			4	/* I/O space BAR */

#define UHCI_USBCMD			0x00
#define UHCI_USBSTS			0x02
#define UHCI_USBINTR			0x04
#define UHCI_FRNUM			0x06
#define UHCI_FLBASEADD			0x08
#define UHCI_SOFMOD			0x0a
#define UHCI_PORTSC(port)		(0x10u + 2u * ((port) - 1u))

#define UHCI_CMD_RS			(1u << 0)
#define UHCI_CMD_HCRESET		(1u << 1)
#define UHCI_CMD_CONFIGURE		(1u << 6)

#define UHCI_STS_USBCL			(1u << 0)
#define UHCI_STS_UERR			(1u << 1)
#define UHCI_STS_RESET			(1u << 2)
#define UHCI_STS_RD			(1u << 3)
#define UHCI_STS_HSE			(1u << 4)
#define UHCI_STS_HCPE			(1u << 5)
#define UHCI_STS_CLEAR			(UHCI_STS_USBCL | UHCI_STS_UERR | \
					UHCI_STS_RESET | UHCI_STS_RD | \
					UHCI_STS_HSE | UHCI_STS_HCPE)

#define UHCI_PORT_CCS			(1u << 0)
#define UHCI_PORT_CSC			(1u << 1)
#define UHCI_PORT_PE			(1u << 2)
#define UHCI_PORT_PEC			(1u << 3)
#define UHCI_PORT_RD			(1u << 6)
#define UHCI_PORT_LS			(1u << 8)
#define UHCI_PORT_PR			(1u << 9)
#define UHCI_PORT_SUSP			(1u << 12)
#define UHCI_PORT_CLEAR			(UHCI_PORT_CSC | UHCI_PORT_PEC)

#define UHCI_FRAME_COUNT		1024u
#define UHCI_FRAME_BYTES		(UHCI_FRAME_COUNT * 4u)
/* Frame list entries mark a queue head with bit 1. */
#define UHCI_FRAME_QH_FLAG		(1u << 1)
#define UHCI_ROOT_PORTS			2u
#define UHCI_RESET_TIMEOUT_MS		100u
#define UHCI_PORT_RESET_MS		60u

/*===========================================================================*
 *    Controller state                                                       *
 *===========================================================================*/
struct uhci_qh;
struct uhci_td;

struct uhci_controller {
	struct ddekit_pci_dev *pci;
	int pci_enabled;
	unsigned int iobase;
	hcd_addr frame_list_physical;
	uint32_t *frame_list;
	hcd_lock *device_lock;
	hcd_device_state *active_device;
	hcd_driver_state driver;
	uint8_t *dma;
	hcd_addr dma_physical;
	struct uhci_qh *qh;
	struct uhci_td *tds;
	uint8_t *data;
	hcd_addr qh_physical;
	hcd_addr tds_physical;
	hcd_addr data_physical;
	unsigned int active_address;
	int last_actual;
	int last_status;
	/*
	 * Staging state of the transfer in flight and of the control data stage,
	 * which the HCD core drives packet by packet.
	 */
	unsigned int control_wlength;
	unsigned int control_received;
	unsigned int control_toggle;
	hcd_datatog *tx_toggle;
	hcd_datatog *rx_toggle;
	unsigned int port_connected[UHCI_ROOT_PORTS];
	ddekit_thread_t *worker;
	int stopping;
};

static struct uhci_controller uhci;

/*
 * Provided by the DDEKit USB server: it becomes non-NULL once the core has
 * registered its connect callback, which is when an HCD may report a device on
 * a root port. The xHCI driver guards its port scan with the same symbol.
 */
extern ddekit_usb_connect_cb connect_cb;

/*===========================================================================*
 *    Register access (I/O ports)                                            *
 *===========================================================================*/
static uint16_t
uhci_inw(unsigned int reg)
{
	uint32_t value = 0;

	if (sys_inw((unsigned long)(uhci.iobase + reg), &value) != 0)
		return 0xffffu;
	return (uint16_t)value;
}

static void
uhci_outw(unsigned int reg, uint16_t value)
{
	sys_outw((unsigned long)(uhci.iobase + reg), (uint32_t)value);
}

static uint32_t
uhci_inl(unsigned int reg)
{
	uint32_t value = 0;

	if (sys_inl((unsigned long)(uhci.iobase + reg), &value) != 0)
		return 0xffffffffu;
	return value;
}

static void
uhci_outl(unsigned int reg, uint32_t value)
{
	sys_outl((unsigned long)(uhci.iobase + reg), value);
}
/*===========================================================================*
 *    Transfer descriptors and queue heads (Marco 2)                        *
 *===========================================================================*/
#define UHCI_PID_IN			0x69u
#define UHCI_PID_OUT			0xe1u
#define UHCI_PID_SETUP			0x2du

#define UHCI_TD_LINK_TERMINATE		(1u << 0)
#define UHCI_TD_LINK_QUEUE		(1u << 1)
#define UHCI_TD_LINK_DEPTH		(1u << 2)

#define UHCI_TD_STS_ACTLEN_MASK		0x7ffu
#define UHCI_TD_STS_BITSTUFF		(1u << 17)
#define UHCI_TD_STS_CRCTIMEO		(1u << 18)
#define UHCI_TD_STS_NAK			(1u << 19)
#define UHCI_TD_STS_BABBLE		(1u << 20)
#define UHCI_TD_STS_DBUFERR		(1u << 21)
#define UHCI_TD_STS_STALLED		(1u << 22)
#define UHCI_TD_STS_ACTIVE		(1u << 23)
#define UHCI_TD_STS_IOC			(1u << 24)
#define UHCI_TD_STS_LS			(1u << 26)
#define UHCI_TD_STS_CERR		(2u << 27)
#define UHCI_TD_STS_ERRORS		(UHCI_TD_STS_BITSTUFF | \
					UHCI_TD_STS_CRCTIMEO | \
					UHCI_TD_STS_BABBLE | \
					UHCI_TD_STS_DBUFERR | \
					UHCI_TD_STS_STALLED)

#define UHCI_MAX_TDS			64u
#define UHCI_DMA_BYTES			69632u
#define UHCI_DMA_TD_OFFSET		64u
#define UHCI_DMA_DATA_OFFSET		2048u
#define UHCI_DMA_DATA_BYTES		65536u
#define UHCI_BULK_CHUNK			1024u
#define UHCI_CONTROL_TIMEOUT_MS		500u
#define UHCI_DATA_TIMEOUT_MS		2000u

struct uhci_td {
	uint32_t link;
	uint32_t status;
	uint32_t token;
	uint32_t buffer;
};

struct uhci_qh {
	uint32_t head;
	uint32_t element;
};

static void
uhci_td_prepare(struct uhci_td *td, unsigned int pid, unsigned int address,
	unsigned int endpoint, unsigned int toggle, unsigned int length,
	uint32_t buffer, int low_speed, int last)
{
	uint32_t status;

	status = UHCI_TD_STS_ACTIVE | UHCI_TD_STS_CERR;
	if (low_speed)
		status |= UHCI_TD_STS_LS;
	if (last)
		status |= UHCI_TD_STS_IOC;
	td->link = UHCI_TD_LINK_TERMINATE;
	td->status = status;
	/*
	 * The token holds the maximum length as "bytes - 1"; a zero length
	 * transfer keeps the field at zero, which is what the status stage needs.
	 */
	td->token = (pid & 0xffu) |
		((address & 0x7fu) << 8) |
		((endpoint & 0x0fu) << 15) |
		((toggle & 0x01u) << 19) |
		(((length == 0) ? 0u : (length - 1u)) & 0x7ffu) << 21;
	td->buffer = buffer;
}

/*
 * Trace one 32-bit hardware value on the serial line. usbd_trace() takes text
 * only, so the value is formatted here; this is a temporary diagnostic that is
 * removed once the bulk path is confirmed.
 */
static void
uhci_trace_word(const char *label, uint32_t value)
{
	static const char digits[] = "0123456789abcdef";
	char text[80];
	unsigned int i;
	unsigned int j;

	for (i = 0; i < 48 && label[i] != '\0'; i++)
		text[i] = label[i];
	text[i++] = '=';
	text[i++] = '0';
	text[i++] = 'x';
	for (j = 0; j < 8; j++)
		text[i + j] = digits[(value >> ((7u - j) * 4u)) & 0xfu];
	text[i + 8] = '\0';
	usbd_trace(text);
}

/*
 * Run exactly one USB transaction (a single TD) synchronously and report how
 * many bytes moved. The HCD core re-enters the driver for every packet of a
 * control or bulk transfer and ends the data stage on a short packet, so each
 * stage must move one packet only: doing the whole transfer inside setup_stage
 * left the core reading the same buffer forever, which is why the enumeration
 * stopped right after the first control endpoint event.
 *
 * The queue head is installed in every frame list entry. With the QH only in
 * entry 0 the controller waits for the frame counter to come back to zero,
 * which can take a full second and made the 500 ms control timeout expire.
 */
static int
uhci_token_transfer(struct uhci_controller *controller, unsigned int pid,
	unsigned int endpoint, unsigned int toggle, unsigned int dma_offset,
	unsigned int length, int low_speed)
{
	struct uhci_td *td = &controller->tds[0];
	uint32_t status;
	unsigned int wait;
	unsigned int index;
	int actual;

	uhci_td_prepare(td, pid, controller->active_address, endpoint, toggle,
		length, (uint32_t)(controller->data_physical + dma_offset),
		low_speed, 1);
	td->link = UHCI_TD_LINK_TERMINATE;
	controller->qh->head = UHCI_TD_LINK_TERMINATE;
	controller->qh->element = (uint32_t)controller->tds_physical;
	for (index = 0; index < UHCI_FRAME_COUNT; index++)
		controller->frame_list[index] =
			(uint32_t)(controller->qh_physical |
				UHCI_FRAME_QH_FLAG);

	for (wait = 0; wait < UHCI_CONTROL_TIMEOUT_MS; wait++) {
		if ((td->status & UHCI_TD_STS_ACTIVE) == 0)
			break;
		ddekit_thread_msleep(1);
	}
	for (index = 0; index < UHCI_FRAME_COUNT; index++)
		controller->frame_list[index] = UHCI_TD_LINK_TERMINATE;

	status = td->status;
	if (status & UHCI_TD_STS_ACTIVE) {
		usbd_trace("UHCI: transaction timed out");
		controller->last_status = EXIT_FAILURE;
		controller->last_actual = 0;
		return EXIT_FAILURE;
	}
	if (status & UHCI_TD_STS_ERRORS) {
		uhci_trace_word("UHCI: td status", status);
		uhci_trace_word("UHCI: td token", td->token);
		uhci_trace_word("UHCI: td buffer", td->buffer);
		usbd_trace("UHCI: transaction failed");
		controller->last_status = EXIT_FAILURE;
		controller->last_actual = 0;
		return EXIT_FAILURE;
	}
	/*
	 * A NAK is not an error: the endpoint was not ready and nothing moved.
	 * ACTLEN stays zero in that case, so the "bytes - 1" reading must not be
	 * applied, or a NAK would be reported as one byte of data.
	 */
	if (status & UHCI_TD_STS_NAK) {
		ddekit_thread_msleep(1);
		controller->last_actual = 0;
		controller->last_status = EXIT_SUCCESS;
		return EXIT_SUCCESS;
	}
	/* The controller reports the actual length as "bytes - 1" too. */
	actual = (int)(status & UHCI_TD_STS_ACTLEN_MASK) + 1;
	if (actual > (int)length)
		actual = (int)length;
	controller->last_actual = actual;
	controller->last_status = EXIT_SUCCESS;
	return EXIT_SUCCESS;
}

/*
 * Size of the packet to move next: the endpoint maximum packet size, never
 * more than the bytes still expected and never more than the DMA window.
 *
 * The endpoint maximum packet size must come from the endpoint descriptor
 * (request->max_packet_size). device->max_packet_size is the control endpoint
 * size, and using it for a bulk endpoint sent the 31-byte mass-storage CBW as
 * 8-byte packets: the device refused the incomplete CBW with a STALL.
 */
static unsigned int
uhci_packet_size(hcd_device_state *device, hcd_reg2 endpoint_max_packet,
	int data_left, unsigned int limit)
{
	unsigned int packet = (unsigned int)endpoint_max_packet;

	if (packet == 0)
		packet = (device == NULL) ? 0u : device->max_packet_size;
	if (packet == 0)
		packet = HCD_LS_MAXPACKETSIZE;
	if (data_left >= 0 && packet > (unsigned int)data_left)
		packet = (unsigned int)data_left;
	if (packet > limit)
		packet = limit;
	return packet;
}
static int
uhci_frame_list_init(struct uhci_controller *controller)
{
	unsigned int index;
	hcd_addr physical;

	controller->frame_list = hcd_os_dma_alloc(UHCI_FRAME_BYTES, &physical);
	if (controller->frame_list == NULL) {
		USB_MSG("UHCI: frame list allocation failed");
		return EXIT_FAILURE;
	}
	/* Every entry terminates the schedule: T bit set, no queue head. */
	for (index = 0; index < UHCI_FRAME_COUNT; index++)
		controller->frame_list[index] = 1u;
	controller->frame_list_physical = physical;
	USB_MSG("UHCI: frame list at physical 0x%lx",
		(unsigned long)physical);
	return EXIT_SUCCESS;
}

static int
uhci_controller_reset(struct uhci_controller *controller)
{
	unsigned int wait;
	uint16_t status;

	uhci_outw(UHCI_USBCMD, UHCI_CMD_HCRESET);
	for (wait = 0; wait < UHCI_RESET_TIMEOUT_MS; wait++) {
		if ((uhci_inw(UHCI_USBCMD) & UHCI_CMD_HCRESET) == 0)
			break;
		ddekit_thread_msleep(1);
	}
	if (wait == UHCI_RESET_TIMEOUT_MS) {
		USB_MSG("UHCI: host controller reset timed out");
		return EXIT_FAILURE;
	}
	uhci_outw(UHCI_USBCMD, 0);
	uhci_outw(UHCI_USBINTR, 0);
	status = uhci_inw(UHCI_USBSTS);
	uhci_outw(UHCI_USBSTS, status & UHCI_STS_CLEAR);
	uhci_outw(UHCI_FRNUM, 0);
	uhci_outw(UHCI_SOFMOD, 64);
	uhci_outl(UHCI_FLBASEADD, (uint32_t)controller->frame_list_physical);
	if ((uhci_inl(UHCI_FLBASEADD) & ~0xfffu) !=
			(uint32_t)controller->frame_list_physical) {
		USB_MSG("UHCI: frame list base address did not stick");
		return EXIT_FAILURE;
	}
	/* Run the controller with the configured 64 byte packet size. */
	uhci_outw(UHCI_USBCMD, UHCI_CMD_RS | UHCI_CMD_CONFIGURE);
	status = uhci_inw(UHCI_USBSTS);
	if (status & UHCI_STS_HSE) {
		USB_MSG("UHCI: host system error while starting");
		return EXIT_FAILURE;
	}
	USB_MSG("UHCI: controller running (USBCMD=0x%04x USBSTS=0x%04x)",
		uhci_inw(UHCI_USBCMD), status);
	return EXIT_SUCCESS;
}

static void
uhci_scan_ports(struct uhci_controller *controller)
{
	unsigned int port;
	unsigned int connected = 0;
	unsigned int index;
	uint16_t status;

	for (port = 1; port <= UHCI_ROOT_PORTS; port++) {
		index = port - 1u;
		status = uhci_inw(UHCI_PORTSC(port));
		USB_MSG("UHCI: port %u status 0x%04x%s%s%s%s", port, status,
			(status & UHCI_PORT_CCS) ? " connected" : " empty",
			(status & UHCI_PORT_LS) ? " low-speed" : " full-speed",
			(status & UHCI_PORT_PE) ? " enabled" : "",
			(status & UHCI_PORT_SUSP) ? " suspended" : "");
		if (status & UHCI_PORT_CCS) {
			connected++;
			/*
			 * Tell the core about the device. Without this the port is
			 * only visible in the log and no descriptor is ever
			 * requested, which is what left usbd idle while rc waited
			 * for a USB disk node. The event is reported once per
			 * connection, like the xHCI port scan does.
			 */
			if (!controller->port_connected[index]) {
				controller->port_connected[index] = 1;
				usbd_trace("UHCI: root port connected");
				hcd_update_port(&controller->driver, (hcd_reg1)index,
					HCD_EVENT_CONNECTED);
				hcd_handle_event(
					controller->driver.port_device[index],
					HCD_EVENT_CONNECTED, HCD_UNUSED_VAL);
			}
		} else if (controller->port_connected[index]) {
			controller->port_connected[index] = 0;
			usbd_trace("UHCI: root port disconnected");
			hcd_handle_event(
				controller->driver.port_device[index],
				HCD_EVENT_DISCONNECTED, HCD_UNUSED_VAL);
			hcd_update_port(&controller->driver, (hcd_reg1)index,
				HCD_EVENT_DISCONNECTED);
		}
		if (status & UHCI_PORT_CLEAR)
			uhci_outw(UHCI_PORTSC(port), status & UHCI_PORT_CLEAR);
	}
	USB_MSG("UHCI: controller ready, %u root port(s), %u connected",
		UHCI_ROOT_PORTS, connected);
}

/*
 * UHCI has no interrupt support here, so the root ports are polled. The scan
 * runs in its own thread because the HCD core starts a synchronous enumeration
 * from the connected event, and that enumeration runs our polling transfers.
 */
static void
uhci_worker(void *argument)
{
	struct uhci_controller *controller = argument;

	while (!controller->stopping) {
		if (connect_cb != NULL)
			uhci_scan_ports(controller);
		ddekit_thread_msleep(200);
	}
	ddekit_thread_exit();
}
/*===========================================================================*
 *    HCD driver operations                                                  *
 *===========================================================================*/
static void
uhci_signal_endpoint(struct uhci_controller *controller, unsigned int endpoint)
{
	hcd_device_state *device = controller->driver.active_device;

	if (device == NULL)
		device = controller->active_device;
	if (device == NULL)
		return;
	hcd_device_continue(device, HCD_EVENT_ENDPOINT, (hcd_reg1)endpoint);
}

static void
uhci_setup_device(void *private_data, hcd_reg1 endpoint, hcd_reg1 address,
	hcd_datatog *tx_toggle, hcd_datatog *rx_toggle)
{
	struct uhci_controller *controller = private_data;

	(void)endpoint;
	controller->active_device = controller->driver.active_device;
	controller->active_address = address;
	/*
	 * The core hands over the per-endpoint toggles for non-control transfers
	 * and passes NULL for control transfers, whose data stage starts on DATA1.
	 */
	controller->tx_toggle = tx_toggle;
	controller->rx_toggle = rx_toggle;
}

static int
uhci_reset_device(void *private_data, hcd_speed *speed)
{
	struct uhci_controller *controller = private_data;
	unsigned int port;
	unsigned int wait;
	uint16_t status;

	controller->active_device = controller->driver.active_device;
	for (port = 1; port <= UHCI_ROOT_PORTS; port++) {
		status = uhci_inw(UHCI_PORTSC(port));
		if ((status & UHCI_PORT_CCS) == 0)
			continue;
		uhci_outw(UHCI_PORTSC(port), (uint16_t)(status | UHCI_PORT_PR));
		ddekit_thread_msleep(UHCI_PORT_RESET_MS);
		/* Writing PR back as zero ends the reset; the controller may also
		 * enable the port here, which is what a disabled port never does. */
		uhci_outw(UHCI_PORTSC(port), (uint16_t)UHCI_PORT_CLEAR);
		for (wait = 0; wait < UHCI_RESET_TIMEOUT_MS; wait++) {
			status = uhci_inw(UHCI_PORTSC(port));
			if (status & (UHCI_PORT_PE | UHCI_PORT_CSC))
				break;
			ddekit_thread_msleep(1);
		}
		if ((status & UHCI_PORT_PE) == 0) {
			uhci_outw(UHCI_PORTSC(port),
				(uint16_t)((status & ~UHCI_PORT_CLEAR) |
					UHCI_PORT_PE));
			ddekit_thread_msleep(5);
			status = uhci_inw(UHCI_PORTSC(port));
			usbd_trace("UHCI: port enable forced");
		}
		*speed = (status & UHCI_PORT_LS) ?
			HCD_SPEED_LOW : HCD_SPEED_FULL;
		usbd_trace("UHCI: root port reset complete");
		if (status & UHCI_PORT_CLEAR)
			uhci_outw(UHCI_PORTSC(port),
				(uint16_t)(status & UHCI_PORT_CLEAR));
		return EXIT_SUCCESS;
	}
	usbd_trace("UHCI: reset_device without a connected root port");
	return EXIT_FAILURE;
}

static void
uhci_setup_stage(void *private_data, hcd_ctrlrequest *setup)
{
	struct uhci_controller *controller = private_data;
	hcd_device_state *device = controller->active_device;
	uint8_t *setup_bytes = controller->data + UHCI_DMA_DATA_OFFSET;
	int status;

	if (device == NULL)
		device = controller->driver.active_device;
	/* The data stage that may follow is driven one packet at a time. */
	controller->control_wlength = setup->wLength;
	controller->control_received = 0;
	controller->control_toggle = 1;		/* data stage starts on DATA1 */
	controller->last_actual = 0;
	controller->last_status = EXIT_FAILURE;
	if (device == NULL) {
		uhci_signal_endpoint(controller, 0);
		return;
	}
	setup_bytes[0] = setup->bRequestType;
	setup_bytes[1] = setup->bRequest;
	setup_bytes[2] = (uint8_t)(setup->wValue & 0xff);
	setup_bytes[3] = (uint8_t)((setup->wValue >> 8) & 0xff);
	setup_bytes[4] = (uint8_t)(setup->wIndex & 0xff);
	setup_bytes[5] = (uint8_t)((setup->wIndex >> 8) & 0xff);
	setup_bytes[6] = (uint8_t)(setup->wLength & 0xff);
	setup_bytes[7] = (uint8_t)((setup->wLength >> 8) & 0xff);
	status = uhci_token_transfer(controller, UHCI_PID_SETUP, 0, 0,
		UHCI_DMA_DATA_OFFSET, 8, device->speed == HCD_SPEED_LOW);
	controller->last_status = status;
	controller->last_actual = 0;
	usbd_trace((status == EXIT_SUCCESS) ? "UHCI: setup stage ok" :
		"UHCI: setup stage failed");
	uhci_signal_endpoint(controller, 0);
}

static void
uhci_in_data_stage(void *private_data)
{
	struct uhci_controller *controller = private_data;
	hcd_device_state *device = controller->active_device;
	unsigned int packet;
	int remaining;
	int status;

	if (device == NULL)
		device = controller->driver.active_device;
	controller->last_actual = 0;
	controller->last_status = EXIT_FAILURE;
	if (device == NULL) {
		uhci_signal_endpoint(controller, 0);
		return;
	}
	remaining = (int)controller->control_wlength -
		(int)controller->control_received;
	if (remaining < 0)
		remaining = 0;
	packet = uhci_packet_size(device, 0, remaining, UHCI_DMA_DATA_BYTES);
	status = uhci_token_transfer(controller, UHCI_PID_IN, 0,
		controller->control_toggle, UHCI_DMA_DATA_OFFSET, packet,
		device->speed == HCD_SPEED_LOW);
	if (status == EXIT_SUCCESS) {
		controller->control_toggle ^= 1u;
		controller->control_received +=
			(unsigned int)controller->last_actual;
	}
	controller->last_status = status;
	usbd_trace((status == EXIT_SUCCESS) ? "UHCI: data in ok" :
		"UHCI: data in failed");
	uhci_signal_endpoint(controller, 0);
}

static void
uhci_out_data_stage(void *private_data)
{
	/* The HCD core has no OUT data stage yet: only answer the handshake. */
	uhci_signal_endpoint(private_data, 0);
}

static void
uhci_in_status_stage(void *private_data)
{
	struct uhci_controller *controller = private_data;
	hcd_device_state *device = controller->active_device;

	if (device == NULL)
		device = controller->driver.active_device;
	controller->last_actual = 0;
	if (device != NULL)
		controller->last_status = uhci_token_transfer(controller,
			UHCI_PID_IN, 0, 1, UHCI_DMA_DATA_OFFSET, 0,
			device->speed == HCD_SPEED_LOW);
	else
		controller->last_status = EXIT_FAILURE;
	usbd_trace((controller->last_status == EXIT_SUCCESS) ?
		"UHCI: in status stage ok" : "UHCI: in status stage failed");
	uhci_signal_endpoint(controller, 0);
}

static void
uhci_out_status_stage(void *private_data)
{
	struct uhci_controller *controller = private_data;
	hcd_device_state *device = controller->active_device;

	if (device == NULL)
		device = controller->driver.active_device;
	controller->last_actual = 0;
	if (device != NULL)
		controller->last_status = uhci_token_transfer(controller,
			UHCI_PID_OUT, 0, 1, UHCI_DMA_DATA_OFFSET, 0,
			device->speed == HCD_SPEED_LOW);
	else
		controller->last_status = EXIT_FAILURE;
	usbd_trace((controller->last_status == EXIT_SUCCESS) ?
		"UHCI: out status stage ok" : "UHCI: out status stage failed");
	uhci_signal_endpoint(controller, 0);
}

static void
uhci_rx_stage(void *private_data, hcd_datarequest *request)
{
	struct uhci_controller *controller = private_data;
	hcd_device_state *device = controller->active_device;
	unsigned int toggle = 0;
	unsigned int packet;
	int status;

	if (device == NULL)
		device = controller->driver.active_device;
	controller->last_actual = 0;
	controller->last_status = EXIT_FAILURE;
	if (device == NULL || request == NULL)
		return;
	packet = uhci_packet_size(device, request->max_packet_size,
		request->data_left, UHCI_DMA_DATA_BYTES);
	if (controller->rx_toggle != NULL)
		toggle = (unsigned int)*controller->rx_toggle;
	status = uhci_token_transfer(controller, UHCI_PID_IN,
		request->endpoint, toggle, UHCI_DMA_DATA_OFFSET, packet,
		device->speed == HCD_SPEED_LOW);
	if (status == EXIT_SUCCESS && controller->rx_toggle != NULL)
		*controller->rx_toggle = (hcd_datatog)(toggle ^ 1u);
	if (status != EXIT_SUCCESS) {
		uhci_trace_word("UHCI: bulk in ep", request->endpoint);
		uhci_trace_word("UHCI: bulk in left", (uint32_t)request->data_left);
		uhci_trace_word("UHCI: bulk in maxpkt",
			(uint32_t)request->max_packet_size);
		uhci_trace_word("UHCI: bulk in packet", packet);
	}
	controller->last_status = status;
	uhci_signal_endpoint(controller, request->endpoint);
}

static void
uhci_tx_stage(void *private_data, hcd_datarequest *request)
{
	struct uhci_controller *controller = private_data;
	hcd_device_state *device = controller->active_device;
	unsigned int toggle = 0;
	unsigned int packet;
	int status;

	if (device == NULL)
		device = controller->driver.active_device;
	controller->last_actual = 0;
	controller->last_status = EXIT_FAILURE;
	if (device == NULL || request == NULL || request->data == NULL ||
			request->data_left <= 0)
		return;
	packet = uhci_packet_size(device, request->max_packet_size,
		request->data_left, UHCI_DMA_DATA_BYTES);
	memcpy(controller->data + UHCI_DMA_DATA_OFFSET, request->data,
		(size_t)packet);
	if (controller->tx_toggle != NULL)
		toggle = (unsigned int)*controller->tx_toggle;
	status = uhci_token_transfer(controller, UHCI_PID_OUT,
		request->endpoint, toggle, UHCI_DMA_DATA_OFFSET, packet,
		device->speed == HCD_SPEED_LOW);
	if (status == EXIT_SUCCESS && controller->tx_toggle != NULL)
		*controller->tx_toggle = (hcd_datatog)(toggle ^ 1u);
	if (status != EXIT_SUCCESS) {
		uhci_trace_word("UHCI: bulk out ep", request->endpoint);
		uhci_trace_word("UHCI: bulk out left", (uint32_t)request->data_left);
		uhci_trace_word("UHCI: bulk out maxpkt",
			(uint32_t)request->max_packet_size);
		uhci_trace_word("UHCI: bulk out packet", packet);
	}
	controller->last_status = status;
	uhci_signal_endpoint(controller, request->endpoint);
}

static int
uhci_read_data(void *private_data, hcd_reg1 *buffer, hcd_reg1 endpoint)
{
	struct uhci_controller *controller = private_data;
	int length = controller->last_actual;

	(void)endpoint;
	/*
	 * The HCD core calls read_data() with a NULL buffer to clear the
	 * registers after the status stage of an OUT control transfer
	 * (SET_ADDRESS, SET_CONFIGURATION). That call means "nothing to read",
	 * so a NULL buffer is success with zero bytes, never an error.
	 */
	if (buffer == NULL) {
		controller->last_actual = 0;
		return 0;
	}
	if (controller->last_status != EXIT_SUCCESS)
		return HCD_READ_ERR;
	if (length <= 0)
		return 0;
	if (length > (int)UHCI_DMA_DATA_BYTES)
		length = (int)UHCI_DMA_DATA_BYTES;
	memcpy(buffer, controller->data + UHCI_DMA_DATA_OFFSET,
		(size_t)length);
	return length;
}

static int
uhci_check_error(void *private_data, hcd_transfer transfer, hcd_reg1 endpoint,
	hcd_direction direction)
{
	struct uhci_controller *controller = private_data;

	(void)transfer;
	(void)endpoint;
	(void)direction;
	return controller->last_status;
}
/*===========================================================================*
 *    PCI probing and driver registration                                    *
 *===========================================================================*/
static struct ddekit_pci_dev *
uhci_find_pci_device(int *bus, int *device, int *function)
{
	struct ddekit_pci_dev *pci;
	unsigned int class_code;

	pci = ddekit_pci_find_device(bus, device, function, NULL);
	while (pci != NULL) {
		class_code = ddekit_pci_get_dev_class(pci);
		if (((class_code >> 16) & 0xffu) == UHCI_PCI_CLASS &&
				((class_code >> 8) & 0xffu) ==
				UHCI_PCI_SUBCLASS &&
				(class_code & 0xffu) == UHCI_PCI_PROGIF)
			return pci;
		/*
		 * De proposito, como na imagem de 2026-11-24d: ver a ATENCAO em
		 * usbd_i386.c.
		 */
		pci = ddekit_pci_find_device(bus, device, function, pci);
		*bus = DDEKIT_PCI_ANY_ID;
		*device = DDEKIT_PCI_ANY_ID;
		*function = DDEKIT_PCI_ANY_ID;
	}
	return NULL;
}

int
uhci_pci_init(void)
{
	struct ddekit_pci_dev *pci;
	ddekit_pci_res_t *resource;
	unsigned int class_code;
	int bus, device, function;

	memset(&uhci, 0, sizeof(uhci));
	ddekit_pci_init();
	bus = device = function = DDEKIT_PCI_ANY_ID;
	pci = uhci_find_pci_device(&bus, &device, &function);
	if (pci == NULL) {
		USB_MSG("UHCI: no PCI class 0x0c0300 controller found");
		return EXIT_FAILURE;
	}
	uhci.pci = pci;
	class_code = ddekit_pci_get_dev_class(pci);
	{
		char *slot_name = ddekit_pci_get_slot_name(pci);

		/* Endereco PCI real (ver o comentario identico no EHCI). */
		USB_MSG("UHCI: found PCI %s class %06x id %04x:%04x "
			"(ddekit %d/%d/%d)",
			slot_name != NULL ? slot_name : "(no slot name)",
			class_code, ddekit_pci_get_vendor(pci),
			ddekit_pci_get_device_id(pci), bus, device, function);
	}
	if (ddekit_pci_enable_device(pci) != EXIT_SUCCESS) {
		USB_MSG("UHCI: enabling the PCI device failed");
		return EXIT_FAILURE;
	}
	uhci.pci_enabled = 1;
	ddekit_pci_set_master(pci);
	resource = ddekit_pci_get_resource(pci, UHCI_PCI_BAR);
	if (resource == NULL ||
			(resource->flags & DDEKIT_PCI_RESOURCE_IO) == 0 ||
			resource->start == 0) {
		USB_MSG("UHCI: BAR%u is not an I/O port resource",
			UHCI_PCI_BAR);
		return EXIT_FAILURE;
	}
	uhci.iobase = (unsigned int)resource->start;
	USB_MSG("UHCI: I/O base 0x%x", uhci.iobase);
	usbd_trace("UHCI: controller found");
	/*
	 * The registers are reached through sys_inw/sys_outw, which are
	 * kernel-mediated (SYS_DEVIO) and only need the DEVIO privilege. The
	 * I/O bitmap granted by sys_enable_iop() would only matter for direct
	 * in/out instructions, so a refusal here is reported and the driver
	 * continues instead of abandoning the only USB 1.1 controller on the
	 * machine: treating it as fatal ended every boot on "no supported USB
	 * host controller found".
	 */
	if (sys_enable_iop(SELF) != 0)
		usbd_trace("UHCI: I/O bitmap not granted; using SYS_DEVIO");
	uhci.device_lock = ddekit_sem_init(1);
	if (uhci.device_lock == NULL) {
		USB_MSG("UHCI: failed to create the device lock");
		return EXIT_FAILURE;
	}
	uhci.dma = hcd_os_dma_alloc(UHCI_DMA_BYTES, &uhci.dma_physical);
	if (uhci.dma == NULL) {
		USB_MSG("UHCI: DMA block allocation failed");
		return EXIT_FAILURE;
	}
	memset(uhci.dma, 0, UHCI_DMA_BYTES);
	uhci.qh = (struct uhci_qh *)uhci.dma;
	uhci.qh_physical = uhci.dma_physical;
	uhci.tds = (struct uhci_td *)(uhci.dma + UHCI_DMA_TD_OFFSET);
	uhci.tds_physical = uhci.dma_physical + UHCI_DMA_TD_OFFSET;
	uhci.data = uhci.dma;
	uhci.data_physical = uhci.dma_physical;
	USB_MSG("UHCI: DMA block at 0x%lx (qh 0x%lx tds 0x%lx)",
		(unsigned long)uhci.dma_physical,
		(unsigned long)uhci.qh_physical,
		(unsigned long)uhci.tds_physical);
	uhci.driver.private_data = &uhci;
	uhci.driver.device_lock = uhci.device_lock;
	uhci.driver.setup_device = uhci_setup_device;
	uhci.driver.reset_device = uhci_reset_device;
	uhci.driver.setup_stage = uhci_setup_stage;
	uhci.driver.rx_stage = uhci_rx_stage;
	uhci.driver.tx_stage = uhci_tx_stage;
	uhci.driver.in_data_stage = uhci_in_data_stage;
	uhci.driver.out_data_stage = uhci_out_data_stage;
	uhci.driver.in_status_stage = uhci_in_status_stage;
	uhci.driver.out_status_stage = uhci_out_status_stage;
	uhci.driver.read_data = uhci_read_data;
	uhci.driver.check_error = uhci_check_error;

	if (uhci_frame_list_init(&uhci) != EXIT_SUCCESS)
		return EXIT_FAILURE;
	if (uhci_controller_reset(&uhci) != EXIT_SUCCESS)
		return EXIT_FAILURE;
	uhci_scan_ports(&uhci);
	usbd_trace("UHCI: controller ready for transfers");
	uhci.worker = ddekit_thread_create(uhci_worker, &uhci, "uhci");
	if (uhci.worker == NULL) {
		USB_MSG("UHCI: failed to create the root port scan thread");
		return EXIT_FAILURE;
	}
	return EXIT_SUCCESS;
}

void
uhci_pci_deinit(void)
{
	/* Stop the port scan thread before the DMA it polls is released. */
	if (uhci.worker != NULL) {
		uhci.stopping = 1;
		ddekit_thread_msleep(300);
		uhci.worker = NULL;
	}
	if (uhci.iobase != 0)
		uhci_outw(UHCI_USBCMD, 0);
	if (uhci.frame_list != NULL) {
		hcd_os_dma_free(uhci.frame_list, UHCI_FRAME_BYTES);
		uhci.frame_list = NULL;
	}
	if (uhci.device_lock != NULL) {
		ddekit_sem_deinit(uhci.device_lock);
		uhci.device_lock = NULL;
	}
	if (uhci.dma != NULL) {
		hcd_os_dma_free(uhci.dma, UHCI_DMA_BYTES);
		uhci.dma = NULL;
	}
	if (uhci.pci_enabled && uhci.pci != NULL)
		ddekit_pci_disable_device(uhci.pci);
	memset(&uhci, 0, sizeof(uhci));
}