/*
 * Minimal OHCI host controller for the MINIX usbd HCD interface.
 *
 * OHCI controllers are PCI class 0x0c/0x03/0x10 and expose memory mapped
 * registers through BAR0. OpenHCI has no queue-head/transfer-descriptor pair
 * like UHCI/EHCI: it walks endpoint and transfer descriptors through four
 * linked lists (control, bulk, interrupt, isochronous) whose head pointers live
 * in the HcControl/HcBulk registers, and every completed transfer is reported
 * through the HCCA done queue.
 *
 * This stage brings the controller up (PCI/BAR0, HCR reset, frame interval,
 * HCCA and root port scan) and registers the HCD operations, so usbd has a
 * working OHCI entry point and never blocks; building the descriptor lists is
 * deliberately left as the next stage and setup_stage reports it in the trace.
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

#define OHCI_CTRL_CLE			(1u << 4)
#define OHCI_CTRL_BLE			(1u << 5)
#define OHCI_CTRL_HCFS_SHIFT		6
#define OHCI_CTRL_HCFS_MASK		(3u << OHCI_CTRL_HCFS_SHIFT)
#define OHCI_CTRL_HCFS_RESET		(0u << OHCI_CTRL_HCFS_SHIFT)
#define OHCI_CTRL_HCFS_OPERATIONAL	(2u << OHCI_CTRL_HCFS_SHIFT)

#define OHCI_RH_A_NDP_MASK		0x7fu
#define OHCI_RH_A_NPS			(1u << 9)

#define OHCI_RH_STATUS_LPS		(1u << 0)
#define OHCI_RH_STATUS_DRWE		(1u << 15)

#define OHCI_PORT_CCS			(1u << 0)
#define OHCI_PORT_CSC			(1u << 1)
#define OHCI_PORT_PES			(1u << 2)
#define OHCI_PORT_PESC			(1u << 3)
#define OHCI_PORT_PRS			(1u << 8)
#define OHCI_PORT_PRSC			(1u << 9)
#define OHCI_PORT_LSDA			(1u << 10)
#define OHCI_PORT_CLEAR			(OHCI_PORT_CSC | OHCI_PORT_PESC | \
					OHCI_PORT_PRSC)

#define OHCI_RESET_TIMEOUT_MS		100u
#define OHCI_PORT_RESET_MS		50u
#define OHCI_MAX_PORTS			15u
#define OHCI_HCCA_BYTES			256u
#define OHCI_FM_INTERVAL		0x2edfu	/* 11999: 12 ms frame */
#define OHCI_FM_INTERVAL_FIT		0x2a2fu
#define OHCI_PERIODIC_START		0x2a2fu
#define OHCI_LS_THRESHOLD		0x0628u	/* 628: 64 byte packets */

/*===========================================================================*
 *    Controller state                                                       *
 *===========================================================================*/
struct ohci_controller {
	struct ddekit_pci_dev *pci;
	int pci_enabled;
	hcd_addr bar;
	unsigned long bar_size;
	void *regs;
	unsigned int root_ports;
	hcd_lock *device_lock;
	hcd_device_state *active_device;
	hcd_addr hcca_physical;
	void *hcca;
	hcd_driver_state driver;
};

static struct ohci_controller ohci;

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
 *    Controller bring-up                                                    *
 *===========================================================================*/
static int
ohci_controller_reset(struct ohci_controller *controller)
{
	unsigned int wait;
	uint32_t control;

	/* HCR resets the controller; the bit clears when the reset completed. */
	ohci_write(OHCI_HC_COMMAND_STATUS, OHCI_CMD_HCR);
	for (wait = 0; wait < OHCI_RESET_TIMEOUT_MS; wait++) {
		if ((ohci_read(OHCI_HC_COMMAND_STATUS) & OHCI_CMD_HCR) == 0)
			break;
		ddekit_thread_msleep(1);
	}
	if (wait == OHCI_RESET_TIMEOUT_MS) {
		printf("OHCI: host controller reset timed out");
		return EXIT_FAILURE;
	}
	ohci_write(OHCI_HC_INTERRUPT_DISABLE, 0xffffffffu);
	/* Move the functional state to reset, as required before configuring. */
	control = ohci_read(OHCI_HC_CONTROL) & ~OHCI_CTRL_HCFS_MASK;
	ohci_write(OHCI_HC_CONTROL, control);
	for (wait = 0; wait < OHCI_RESET_TIMEOUT_MS; wait++) {
		if ((ohci_read(OHCI_HC_CONTROL) & OHCI_CTRL_HCFS_MASK) ==
				OHCI_CTRL_HCFS_RESET)
			break;
		ddekit_thread_msleep(1);
	}
	if (wait == OHCI_RESET_TIMEOUT_MS) {
		printf("OHCI: controller did not reach the reset state");
		return EXIT_FAILURE;
	}
	/* Frame timing and HCCA are programmed before the controller runs. */
	ohci_write(OHCI_HC_FM_INTERVAL,
		(OHCI_FM_INTERVAL << 16) | OHCI_FM_INTERVAL_FIT);
	ohci_write(OHCI_HC_PERIODIC_START, OHCI_PERIODIC_START);
	ohci_write(OHCI_HC_LS_THRESHOLD, OHCI_LS_THRESHOLD);
	ohci_write(OHCI_HC_HCCA, (uint32_t)controller->hcca_physical);
	if ((ohci_read(OHCI_HC_HCCA) & ~0xffu) !=
			(uint32_t)controller->hcca_physical) {
		printf("OHCI: HCCA address did not stick");
		return EXIT_FAILURE;
	}
	/* No endpoint/transfer descriptors are built yet, so the list head
	 * pointers stay null and the lists stay disabled: only the operational
	 * state is entered, which is enough to scan the root ports. */
	ohci_write(OHCI_HC_CONTROL_HEAD_ED, 0);
	ohci_write(OHCI_HC_BULK_HEAD_ED, 0);
	ohci_write(OHCI_HC_CONTROL, (control & ~OHCI_CTRL_HCFS_MASK) |
		OHCI_CTRL_HCFS_OPERATIONAL);
	for (wait = 0; wait < OHCI_RESET_TIMEOUT_MS; wait++) {
		if ((ohci_read(OHCI_HC_CONTROL) & OHCI_CTRL_HCFS_MASK) ==
				OHCI_CTRL_HCFS_OPERATIONAL)
			break;
		ddekit_thread_msleep(1);
	}
	if (wait == OHCI_RESET_TIMEOUT_MS) {
		printf("OHCI: controller did not reach the operational state");
		return EXIT_FAILURE;
	}
	printf("OHCI: controller running (revision 0x%02x HcControl=0x%08x)",
		ohci_read(OHCI_HC_REVISION) & 0xffu,
		ohci_read(OHCI_HC_CONTROL));
	return EXIT_SUCCESS;
}

static void
ohci_scan_ports(struct ohci_controller *controller)
{
	unsigned int port;
	unsigned int connected = 0;
	uint32_t status;

	for (port = 1; port <= controller->root_ports; port++) {
		status = ohci_read(OHCI_HC_RH_PORT_STATUS(port));
		if (status & OHCI_PORT_CCS)
			connected++;
		printf("OHCI: port %u status 0x%08x%s%s%s", port, status,
			(status & OHCI_PORT_CCS) ? " connected" : " empty",
			(status & OHCI_PORT_PES) ? " enabled" : "",
			(status & OHCI_PORT_LSDA) ? " low-speed" : " full-speed");
		if (status & OHCI_PORT_CLEAR)
			ohci_write(OHCI_HC_RH_PORT_STATUS(port),
				status & OHCI_PORT_CLEAR);
	}
	printf("OHCI: controller ready, %u root port(s), %u connected",
		controller->root_ports, connected);
	usbd_trace("OHCI: controller ready for transfers");
}

/*===========================================================================*
 *    HCD driver operations (bring-up stage)                                 *
 *===========================================================================*/
static void
ohci_signal_endpoint(struct ohci_controller *controller, unsigned int endpoint)
{
	hcd_device_state *device = controller->driver.active_device;

	if (device == NULL)
		device = controller->active_device;
	if (device == NULL)
		return;
	hcd_device_continue(device, HCD_EVENT_ENDPOINT, (hcd_reg1)endpoint);
}

static void
ohci_setup_device(void *private_data, hcd_reg1 endpoint, hcd_reg1 address,
	hcd_datatog *tx_toggle, hcd_datatog *rx_toggle)
{
	struct ohci_controller *controller = private_data;

	(void)endpoint;
	(void)tx_toggle;
	(void)rx_toggle;
	controller->active_device = controller->driver.active_device;
	printf("OHCI: setup_device address=%u", address);
}

static int
ohci_reset_device(void *private_data, hcd_speed *speed)
{
	struct ohci_controller *controller = private_data;
	unsigned int port;
	unsigned int wait;
	uint32_t status;

	controller->active_device = controller->driver.active_device;
	for (port = 1; port <= controller->root_ports; port++) {
		status = ohci_read(OHCI_HC_RH_PORT_STATUS(port));
		if ((status & OHCI_PORT_CCS) == 0)
			continue;
		/* PRS starts the 10 ms port reset; PRSC reports that it ended. */
		ohci_write(OHCI_HC_RH_PORT_STATUS(port), OHCI_PORT_PRS);
		for (wait = 0; wait < OHCI_RESET_TIMEOUT_MS; wait++) {
			if (ohci_read(OHCI_HC_RH_PORT_STATUS(port)) &
					OHCI_PORT_PRSC)
				break;
			ddekit_thread_msleep(1);
		}
		ddekit_thread_msleep(OHCI_PORT_RESET_MS);
		status = ohci_read(OHCI_HC_RH_PORT_STATUS(port));
		if (status & OHCI_PORT_CLEAR)
			ohci_write(OHCI_HC_RH_PORT_STATUS(port),
				status & OHCI_PORT_CLEAR);
		*speed = (status & OHCI_PORT_LSDA) ?
			HCD_SPEED_LOW : HCD_SPEED_FULL;
		printf("OHCI: port %u reset, status 0x%08x speed=%s", port,
			status, (*speed == HCD_SPEED_LOW) ? "low" : "full");
		usbd_trace("OHCI: root port reset complete");
		return EXIT_SUCCESS;
	}
	printf("OHCI: reset_device without a connected root port");
	return EXIT_FAILURE;
}

static void
ohci_setup_stage(void *private_data, hcd_ctrlrequest *setup)
{
	struct ohci_controller *controller = private_data;

	printf("OHCI: control request %u type 0x%02x length %u "
		"(descriptor lists not built yet)", setup->bRequest,
		setup->bRequestType, setup->wLength);
	usbd_trace("OHCI: control request without descriptor lists");
	ohci_signal_endpoint(controller, 0);
}

static void
ohci_rx_stage(void *private_data, hcd_datarequest *request)
{
	ohci_signal_endpoint(private_data, request->endpoint);
}

static void
ohci_tx_stage(void *private_data, hcd_datarequest *request)
{
	ohci_signal_endpoint(private_data, request->endpoint);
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
	(void)private_data;
	(void)buffer;
	(void)endpoint;
	return HCD_READ_ERR;
}

static int
ohci_check_error(void *private_data, hcd_transfer transfer, hcd_reg1 endpoint,
	hcd_direction direction)
{
	(void)private_data;
	(void)transfer;
	(void)endpoint;
	(void)direction;
	return EXIT_FAILURE;
}
/*===========================================================================*
 *    PCI probing and driver registration                                    *
 *===========================================================================*/
static struct ddekit_pci_dev *
ohci_find_pci_device(int *bus, int *device, int *function)
{
	struct ddekit_pci_dev *pci;
	unsigned int class_code;

	pci = ddekit_pci_find_device(bus, device, function, NULL);
	while (pci != NULL) {
		class_code = ddekit_pci_get_dev_class(pci);
		if (((class_code >> 16) & 0xffu) == OHCI_PCI_CLASS &&
				((class_code >> 8) & 0xffu) ==
				OHCI_PCI_SUBCLASS &&
				(class_code & 0xffu) == OHCI_PCI_PROGIF)
			return pci;
		pci = ddekit_pci_find_device(bus, device, function, pci);
		*bus = DDEKIT_PCI_ANY_ID;
		*device = DDEKIT_PCI_ANY_ID;
		*function = DDEKIT_PCI_ANY_ID;
	}
	return NULL;
}

int
ohci_pci_init(void)
{
	struct ddekit_pci_dev *pci;
	ddekit_pci_res_t *resource;
	unsigned int class_code;
	int ports;
	int bus, device, function;

	memset(&ohci, 0, sizeof(ohci));
	ddekit_pci_init();
	bus = device = function = DDEKIT_PCI_ANY_ID;
	pci = ohci_find_pci_device(&bus, &device, &function);
	if (pci == NULL) {
		printf("OHCI: no PCI class 0x0c0310 controller found");
		return EXIT_FAILURE;
	}
	ohci.pci = pci;
	class_code = ddekit_pci_get_dev_class(pci);
	printf("OHCI: found PCI %02x:%02x.%x class %06x id %04x:%04x",
		bus, device, function, class_code,
		ddekit_pci_get_vendor(pci), ddekit_pci_get_device_id(pci));
	if (ddekit_pci_enable_device(pci) != EXIT_SUCCESS) {
		printf("OHCI: enabling the PCI device failed");
		return EXIT_FAILURE;
	}
	ohci.pci_enabled = 1;
	ddekit_pci_set_master(pci);
	resource = ddekit_pci_get_resource(pci, OHCI_PCI_BAR);
	if (resource == NULL ||
			(resource->flags & DDEKIT_PCI_RESOURCE_MEM) == 0 ||
			resource->start == 0 || resource->end < resource->start) {
		printf("OHCI: BAR0 is not a valid memory resource");
		return EXIT_FAILURE;
	}
	ohci.bar = (hcd_addr)resource->start;
	ohci.bar_size = resource->end - resource->start + 1u;
	ohci.regs = hcd_os_regs_init(ohci.bar, ohci.bar_size);
	if (ohci.regs == NULL) {
		printf("OHCI: mapping BAR0 at 0x%lx failed",
			(unsigned long)ohci.bar);
		return EXIT_FAILURE;
	}
	printf("OHCI: BAR0 0x%lx (%lu bytes)", (unsigned long)ohci.bar,
		ohci.bar_size);
	ports = ohci_port_count(ohci_read(OHCI_HC_RH_DESCRIPTOR_A));
	if (ports == 0) {
		printf("OHCI: invalid root port count");
		return EXIT_FAILURE;
	}
	ohci.root_ports = (unsigned int)ports;
	printf("OHCI: %u root port(s), revision 0x%02x", ohci.root_ports,
		ohci_read(OHCI_HC_REVISION) & 0xffu);
	usbd_trace("OHCI: controller found");
	ohci.hcca = hcd_os_dma_alloc(OHCI_HCCA_BYTES, &ohci.hcca_physical);
	if (ohci.hcca == NULL) {
		printf("OHCI: HCCA allocation failed");
		return EXIT_FAILURE;
	}
	memset(ohci.hcca, 0, OHCI_HCCA_BYTES);
	ohci.device_lock = ddekit_sem_init(1);
	if (ohci.device_lock == NULL) {
		printf("OHCI: failed to create the device lock");
		return EXIT_FAILURE;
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

	if (ohci_controller_reset(&ohci) != EXIT_SUCCESS)
		return EXIT_FAILURE;
	ohci_scan_ports(&ohci);
	return EXIT_SUCCESS;
}

void
ohci_pci_deinit(void)
{
	if (ohci.regs != NULL) {
		ohci_write(OHCI_HC_CONTROL, 0);
		hcd_os_regs_deinit(ohci.bar, ohci.bar_size);
		ohci.regs = NULL;
	}
	if (ohci.hcca != NULL) {
		hcd_os_dma_free(ohci.hcca, OHCI_HCCA_BYTES);
		ohci.hcca = NULL;
	}
	if (ohci.device_lock != NULL) {
		ddekit_sem_deinit(ohci.device_lock);
		ohci.device_lock = NULL;
	}
	if (ohci.pci_enabled && ohci.pci != NULL)
		ddekit_pci_disable_device(ohci.pci);
	memset(&ohci, 0, sizeof(ohci));
}
