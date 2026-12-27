#include <fcntl.h>
#include <limits.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <ddekit/lock.h>
#include <ddekit/minix/msg_queue.h>
#include <ddekit/printf.h>
#include <ddekit/semaphore.h>
#include <ddekit/thread.h>
#include <ddekit/usb.h>

#include <stdlib.h>

#include <minix/drivers.h>
#include <minix/com.h>
#include <minix/ds.h>
#include <minix/drvlib.h>
#include <minix/input.h>
#include <minix/inputdriver.h>
#include <minix/sef.h>
#include <minix/usb.h>
#include <minix/usb_ch9.h>

#define USB_HID_CLASS 0x03u
#define USB_HID_BOOT_SUBCLASS 0x01u
#define USB_HID_KEYBOARD_PROTOCOL 0x01u
#define USB_HID_MOUSE_PROTOCOL 0x02u
#define USB_HID_GET_DESCRIPTOR 0x06u
#define USB_HID_SET_PROTOCOL 0x0bu
#define USB_HID_DESCRIPTOR_CONFIGURATION 0x02u
#define USB_HID_DESCRIPTOR_REPORT 0x22u
#define USB_HID_PROTOCOL_BOOT 0x00u
#define USB_HID_REPORT_DESCRIPTOR_SIZE 256u

#define USB_HID_DESCRIPTOR_BUFFER_SIZE 1024u
#define USB_HID_REPORT_BUFFER_SIZE 64u
#define USB_HID_KEYBOARD_REPORT_SIZE 8u
#define USB_HID_MOUSE_REPORT_SIZE 3u
#define USB_HID_INPUT_READY_TIMEOUT_MS 5000u
#define USB_HID_DEVICE_WAIT_TIMEOUT_MS 30000u
#define USB_HID_TRANSFER_TIMEOUT_MS 7000u
#define USB_HID_RETRY_DELAY_MS 10u

enum usb_hid_kind {
	USB_HID_KIND_UNKNOWN,
	USB_HID_KIND_KEYBOARD,
	USB_HID_KIND_MOUSE
};

struct usb_hid_endpoint {
	unsigned int interface_number;
	unsigned int endpoint;
	unsigned int interval;
	unsigned int max_packet_size;
	unsigned int report_size;
};

struct usb_hid_state {
	enum usb_hid_kind kind;
	int kind_fixed;		/* kind came from the service label */
	int announced;		/* input driver was announced to 'input' */
	int input_ready;	/* input server configured this instance */
	ddekit_sem_t *completion_sem;
	ddekit_sem_t *device_sem;
	ddekit_sem_t *input_ready_sem;
	ddekit_lock_t lock;
	struct ddekit_usb_dev *pending_dev;
	struct ddekit_usb_dev *active_dev;
	unsigned int pending_interfaces;
	int disconnected;
	int transfer_poisoned;
	int completion_error_reported;
	int input_report_logged;
	struct ddekit_usb_urb urb;
	struct usb_ctrlrequest setup;
	uint8_t control_buffer[USB_HID_DESCRIPTOR_BUFFER_SIZE];
	uint8_t report[USB_HID_REPORT_BUFFER_SIZE];
	uint8_t key_down[256];
	uint8_t buttons;
};

static struct usb_hid_state state;
static struct ddekit_minix_msg_q *input_message_queue;
static ddekit_thread_t *input_thread;
static ddekit_thread_t *usb_thread;
static ddekit_thread_t *hid_thread;
static struct inputdriver input_callbacks;

extern void ddekit_minix_wait_exit(void);
extern void ddekit_shutdown(void);

static int usb_hid_sef_init(int type, sef_init_info_t *info);
static void usb_hid_signal_handler(int signal);
static void usb_hid_input_task(void *arg);
static void usb_hid_usb_task(void *arg);
static void usb_hid_worker(void *arg);
static void usb_hid_completion(void *priv);
static void usb_hid_connect(struct ddekit_usb_dev *dev,
	unsigned int interfaces);
static void usb_hid_disconnect(struct ddekit_usb_dev *dev);

static struct ddekit_usb_driver usb_driver = {
	.completion = usb_hid_completion,
	.connect = usb_hid_connect,
	.disconnect = usb_hid_disconnect
};

#define USB_HID_LOG_PATH "/var/run/girotron-usb-hid.log"

static void
usb_hid_write_all(int fd, const char *data, size_t length)
{
	size_t done = 0;
	ssize_t chunk;

	while (done < length) {
		chunk = write(fd, data + done, length - done);
		if (chunk <= 0)
			return;
		done += (size_t)chunk;
	}
}

/*
 * Uma linha de diagnostico: so ficheiro.
 *
 * O stdout do servico nao esta ligado a serie com o desktop a correr, e o
 * /dev/tty00 pode recusar a escrita -- nas sondas do HP de 2026-11-28 deu
 * errno 5 (EIO) em todas as amostras, e com o buffer cheio chega a bloquear.
 * Com o traco a ir para /var/run/girotron-usb-hid.log, as decisoes do HID
 * (que tipo foi reconhecido, se o servico input o configurou, se os eventos
 * sao entregues) ficam visiveis na sonda: e o unico sitio onde "o rato nunca
 * aparece" se pode diagnosticar.
 */
static void
usb_hid_line(const char *prefix, const char *message)
{
	static const char newline[] = "\n";
	int fd;

	fd = open(USB_HID_LOG_PATH, O_WRONLY | O_APPEND | O_CREAT, 0644);
	if (fd < 0)
		return;
	usb_hid_write_all(fd, prefix, strlen(prefix));
	usb_hid_write_all(fd, message, strlen(message));
	usb_hid_write_all(fd, newline, sizeof(newline) - 1);
	(void)close(fd);
}

static void
usb_hid_log(const char *message)
{
	ddekit_printf("USB_HID: %s\n", message);
	usb_hid_line("USB_HID: ", message);
}

static void
usb_hid_log_error(const char *operation, int error)
{
	char buffer[160];

	snprintf(buffer, sizeof(buffer), "%s failed (status=%d)", operation,
		error);
	ddekit_printf("USB_HID: %s\n", buffer);
	usb_hid_line("USB_HID: ", buffer);
}

static void
usb_hid_log_input_report(void)
{
	if (state.input_report_logged)
		return;
	state.input_report_logged = 1;
	usb_hid_log(state.kind == USB_HID_KIND_KEYBOARD ?
		"keyboard report received" : "mouse report received");
}

/*
 * Write one line to the diagnostic file and to the boot serial console.
 *
 * The service stdout is not connected to the serial line while the desktop
 * is running, so ddekit_printf() output from this driver is normally lost.
 * The usbd side traces through /var/run/girotron-hdc.log; this file keeps
 * the HID decisions (kind, input handshake, delivered events).
 */
static void
usb_hid_trace(const char *message)
{
	usb_hid_line("USB_HID-TRACE: ", message);
}

static const char *
usb_hid_kind_name(enum usb_hid_kind kind)
{
	switch (kind) {
	case USB_HID_KIND_KEYBOARD:
		return "keyboard";
	case USB_HID_KIND_MOUSE:
		return "mouse";
	default:
		return "unknown";
	}
}

static void
usb_hid_tracef(const char *format, ...)
{
	char buffer[160];
	va_list arguments;

	va_start(arguments, format);
	vsnprintf(buffer, sizeof(buffer), format, arguments);
	va_end(arguments);
	usb_hid_trace(buffer);
}

static uint16_t
usb_hid_read_le16(const uint8_t *bytes)
{
	return (uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8);
}

static int
usb_hid_wait_sem(ddekit_sem_t *sem, unsigned int timeout_ms)
{
	unsigned int elapsed;

	for (elapsed = 0; elapsed < timeout_ms; elapsed++) {
		if (ddekit_sem_down_try(sem) == 0)
			return 1;
		ddekit_thread_msleep(1);
	}

	return ddekit_sem_down_try(sem) == 0;
}

static int
usb_hid_control_transfer(struct ddekit_usb_dev *dev, uint8_t request_type,
	uint8_t request, uint16_t value, uint16_t index, uint8_t *buffer,
	unsigned int length)
{
	int result;

	if (state.transfer_poisoned)
		return -1;
	if (length > sizeof(state.control_buffer) || buffer == NULL) {
		usb_hid_log("invalid control-transfer buffer");
		return -1;
	}
	if (ddekit_sem_down_try(state.completion_sem) == 0) {
		usb_hid_log("stale control-transfer completion");
		return -1;
	}

	memset(&state.urb, 0, sizeof(state.urb));
	memset(&state.setup, 0, sizeof(state.setup));
	state.setup.bRequestType = request_type;
	state.setup.bRequest = request;
	state.setup.wValue = value;
	state.setup.wIndex = index;
	state.setup.wLength = length;
	state.urb.dev = dev;
	state.urb.type = DDEKIT_USB_TRANSFER_CTL;
	state.urb.endpoint = 0;
	state.urb.direction = (request_type & 0x80u) ?
		DDEKIT_USB_IN : DDEKIT_USB_OUT;
	state.urb.size = length;
	state.urb.setup_packet = (char *)&state.setup;
	state.urb.data = (char *)buffer;
	state.urb.priv = &state;

	result = ddekit_usb_submit_urb(&state.urb);
	if (result != 0) {
		usb_hid_log_error("control URB submission", result);
		return -1;
	}
	if (!usb_hid_wait_sem(state.completion_sem,
			USB_HID_TRANSFER_TIMEOUT_MS)) {
		state.transfer_poisoned = 1;
		usb_hid_log("control URB completion timed out; instance stopped");
		return -1;
	}
	if (state.urb.status != 0) {
		usb_hid_log_error("control URB", state.urb.status);
		return -1;
	}
	if (state.urb.actual_length > length) {
		usb_hid_log("control URB returned more data than requested");
		return -1;
	}

	return (int)state.urb.actual_length;
}

/*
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
	unsigned char descriptor[USB_HID_REPORT_DESCRIPTOR_SIZE];
	int length;
	unsigned int offset;
	int generic_desktop = 0;

	memset(descriptor, 0, sizeof(descriptor));
	length = usb_hid_control_transfer(dev, 0x81u, USB_HID_GET_DESCRIPTOR,
		(uint16_t)(USB_HID_DESCRIPTOR_REPORT << 8), (uint16_t)interface,
		descriptor, sizeof(descriptor));
	if (length <= 0) {
		usb_hid_log("HID report descriptor is not available");
		return USB_HID_KIND_UNKNOWN;
	}
	for (offset = 0; offset < (unsigned int)length; ) {
		unsigned int item = descriptor[offset];
		unsigned int size = item & 0x03u;
		unsigned int type = (item >> 2) & 0x03u;
		unsigned int tag = (item >> 4) & 0x0fu;
		unsigned long value = 0;
		unsigned int byte;

		if (size == 3u)
			size = 4u;
		for (byte = 0; byte < size; byte++) {
			if (offset + 1u + byte >= (unsigned int)length)
				break;
			value |= (unsigned long)descriptor[offset + 1u + byte] <<
				(8u * byte);
		}
		if (type == 0x01u && tag == 0x00u) {
			/* Usage Page (global). */
			generic_desktop = value == 0x01ul;
		} else if (type == 0x02u && tag == 0x00u && generic_desktop) {
			/* Usage (local) dentro do Generic Desktop. */
			if (value == 0x06ul)
				return USB_HID_KIND_KEYBOARD;
			if (value == 0x02ul)
				return USB_HID_KIND_MOUSE;
		}
		offset += 1u + size;
	}
	usb_hid_log("HID report descriptor does not name a keyboard or mouse");
	return USB_HID_KIND_UNKNOWN;
}

static int
usb_hid_find_endpoint(struct ddekit_usb_dev *dev, unsigned int interfaces,
	struct usb_hid_endpoint *endpoint)
{
	unsigned int offset;
	unsigned int total_length;
	unsigned int current_interface;
	unsigned int current_protocol;
	unsigned int current_valid;
	unsigned int matches;
	enum usb_hid_kind found_kind;
	int actual_length;

	memset(state.control_buffer, 0, sizeof(state.control_buffer));
	actual_length = usb_hid_control_transfer(dev, 0x80u,
		USB_HID_GET_DESCRIPTOR,
		(uint16_t)(USB_HID_DESCRIPTOR_CONFIGURATION << 8), 0,
		state.control_buffer, sizeof(state.control_buffer));
	if (actual_length < USB_CONFIG_DESCRIPTOR_SIZE) {
		usb_hid_log("configuration descriptor is truncated");
		return -1;
	}
	if (state.control_buffer[0] != USB_CONFIG_DESCRIPTOR_SIZE ||
	    state.control_buffer[1] != UDESC_CONFIG) {
		usb_hid_log("invalid configuration descriptor header");
		return -1;
	}
	total_length = usb_hid_read_le16(&state.control_buffer[2]);
	if (total_length < USB_CONFIG_DESCRIPTOR_SIZE ||
	    total_length > (unsigned int)actual_length ||
	    total_length > sizeof(state.control_buffer)) {
		usb_hid_log("invalid configuration descriptor length");
		return -1;
	}

	current_interface = UINT_MAX;
	current_protocol = 0;
	current_valid = 0;
	matches = 0;
	found_kind = USB_HID_KIND_UNKNOWN;
	memset(endpoint, 0, sizeof(*endpoint));
	for (offset = 0; offset < total_length; ) {
		unsigned int descriptor_length;
		unsigned int descriptor_type;
		const uint8_t *descriptor;

		descriptor = &state.control_buffer[offset];
		descriptor_length = descriptor[0];
		if (descriptor_length < 2 ||
		    descriptor_length > total_length - offset) {
			usb_hid_log("malformed configuration descriptor chain");
			return -1;
		}
		descriptor_type = descriptor[1];
		if (descriptor_type == UDESC_INTERFACE) {
			if (descriptor_length != USB_INTERFACE_DESCRIPTOR_SIZE) {
				usb_hid_log("invalid interface descriptor length");
				return -1;
			}
			current_interface = descriptor[2];
			current_protocol = descriptor[7];
			/*
			 * The device describes itself. Accept either boot
			 * protocol so that an instance started without a
			 * keyboard/mouse specific label still finds its
			 * interface; when the label already fixed the kind,
			 * only that protocol is accepted.
			 */
			if (descriptor[3] == 0 &&
			    descriptor[5] == USB_HID_CLASS &&
			    (descriptor[6] == USB_HID_BOOT_SUBCLASS ||
			     descriptor[6] == 0) &&
			    (current_protocol == USB_HID_KEYBOARD_PROTOCOL ||
			     current_protocol == USB_HID_MOUSE_PROTOCOL ||
			     current_protocol == 0)) {
				enum usb_hid_kind candidate;

				/*
				 * O protocolo do descritor diz o tipo quando o
				 * dispositivo e de boot. Quando nao diz nada
				 * (protocolo 0, subclasse 0), o tipo vem do HID
				 * report descriptor: e o unico sitio onde um HID
				 * generico diz o que e. Assim o mesmo driver serve
				 * teclados e ratos de qualquer fabricante.
				 */
				if (current_protocol == USB_HID_KEYBOARD_PROTOCOL)
					candidate = USB_HID_KIND_KEYBOARD;
				else if (current_protocol == USB_HID_MOUSE_PROTOCOL)
					candidate = USB_HID_KIND_MOUSE;
				else
					candidate = usb_hid_report_kind(dev,
						current_interface);
				if (candidate == USB_HID_KIND_UNKNOWN)
					usb_hid_log("HID interface without boot "
						"protocol and without report kind");
				current_valid =
					candidate != USB_HID_KIND_UNKNOWN &&
					(state.kind == USB_HID_KIND_UNKNOWN ||
					 state.kind == candidate) &&
					current_interface <
						sizeof(unsigned int) * CHAR_BIT &&
					(interfaces &
						(1u << current_interface)) != 0;
				if (current_valid)
					found_kind = candidate;
			} else {
				current_valid = 0;
			}
		} else if (descriptor_type == UDESC_ENDPOINT && current_valid) {
			unsigned int packet_size;
			unsigned int report_size;

			if (descriptor_length < USB_ENDPOINT_DESCRIPTOR_SIZE) {
				usb_hid_log("invalid endpoint descriptor length");
				return -1;
			}
			if (UE_GET_XFERTYPE(descriptor[3]) != UE_INTERRUPT ||
			    UE_GET_DIR(descriptor[2]) != UE_DIR_IN)
				goto next_descriptor;

			report_size = found_kind == USB_HID_KIND_KEYBOARD ?
				USB_HID_KEYBOARD_REPORT_SIZE :
				USB_HID_MOUSE_REPORT_SIZE;
			packet_size = usb_hid_read_le16(&descriptor[4]) & 0x7ffu;
			if (UE_GET_ADDR(descriptor[2]) == 0 ||
			    packet_size < report_size ||
			    packet_size > USB_HID_REPORT_BUFFER_SIZE ||
			    descriptor[6] == 0) {
				usb_hid_log("invalid boot-protocol interrupt endpoint");
				return -1;
			}
			matches++;
			endpoint->interface_number = current_interface;
			endpoint->endpoint = UE_GET_ADDR(descriptor[2]);
			endpoint->interval = descriptor[6];
			endpoint->max_packet_size = packet_size;
			endpoint->report_size = report_size;
		}
next_descriptor:
		offset += descriptor_length;
	}

	if (matches != 1 || found_kind == USB_HID_KIND_UNKNOWN) {
		ddekit_printf(
			"USB_HID: expected one boot interface endpoint, found %u "
			"(interfaces=0x%x protocol=%u)\n",
			matches, interfaces, current_protocol);
		usb_hid_trace(interfaces != 0 ?
			"no single matching boot interface in configuration" :
			"no interface attached to this instance");
		return -1;
	}

	if (state.kind == USB_HID_KIND_UNKNOWN) {
		state.kind = found_kind;
		ddekit_printf("USB_HID: kind taken from device: %s\n",
			usb_hid_kind_name(state.kind));
	} else if (state.kind != found_kind) {
		usb_hid_log("boot interface protocol does not match the label");
		usb_hid_trace("interface protocol contradicts the service label");
		return -1;
	}

	usb_hid_tracef("endpoint ready kind=%s protocol=%u interface=%u "
		"endpoint=0x%02x interval=%u mps=%u report=%u",
		usb_hid_kind_name(state.kind), current_protocol,
		endpoint->interface_number, endpoint->endpoint,
		endpoint->interval, endpoint->max_packet_size,
		endpoint->report_size);

	return 0;
}

static int
usb_hid_set_protocol(struct ddekit_usb_dev *dev,
	const struct usb_hid_endpoint *endpoint)
{
	int result;

	result = usb_hid_control_transfer(dev, 0x21u, USB_HID_SET_PROTOCOL,
		USB_HID_PROTOCOL_BOOT, endpoint->interface_number,
		state.control_buffer, 0);
	if (result < 0)
		return -1;
	if (result != 0) {
		usb_hid_log("SET_PROTOCOL returned an unexpected data length");
		return -1;
	}

	return 0;
}

static void
usb_hid_release_input(void)
{
	unsigned int code;
	unsigned int button;

	for (code = 0; code < sizeof(state.key_down); code++) {
		if (state.key_down[code]) {
			inputdriver_send_event(0, INPUT_PAGE_KEY,
				(unsigned short)code, INPUT_RELEASE, 0);
			state.key_down[code] = 0;
		}
	}
	for (button = 0; button < 3; button++) {
		if ((state.buttons & (1u << button)) != 0)
			inputdriver_send_event(1, INPUT_PAGE_BUTTON,
				INPUT_BUTTON_1 + button, INPUT_RELEASE, 0);
	}
	state.buttons = 0;
}

static int
usb_hid_keyboard_report(const uint8_t *report, unsigned int length)
{
	static const uint8_t modifier_codes[8] = {
		INPUT_KEY_LEFT_CTRL, INPUT_KEY_LEFT_SHIFT, INPUT_KEY_LEFT_ALT,
		INPUT_KEY_LEFT_GUI, INPUT_KEY_RIGHT_CTRL, INPUT_KEY_RIGHT_SHIFT,
		INPUT_KEY_RIGHT_ALT, INPUT_KEY_RIGHT_GUI
	};
	uint8_t next_keys[256];
	unsigned int i;
	unsigned int code;

	if (length < USB_HID_KEYBOARD_REPORT_SIZE) {
		usb_hid_log("short boot-keyboard report");
		return -1;
	}
	memset(next_keys, 0, sizeof(next_keys));
	for (i = 0; i < 8; i++) {
		if ((report[0] & (1u << i)) != 0)
			next_keys[modifier_codes[i]] = 1;
	}
	for (i = 0; i < 6; i++) {
		unsigned int key = report[2 + i];

		if (key >= 1 && key <= 3)
			return 0;
		if (key != 0 && key >= 4 && key <= 0xe7)
			next_keys[key] = 1;
	}
	for (code = 0; code < sizeof(next_keys); code++) {
		if (next_keys[code] == state.key_down[code])
			continue;
		usb_hid_log_input_report();
		inputdriver_send_event(0, INPUT_PAGE_KEY,
			(unsigned short)code,
			next_keys[code] ? INPUT_PRESS : INPUT_RELEASE, 0);
		state.key_down[code] = next_keys[code];
	}

	return 0;
}

static int
usb_hid_mouse_report(const uint8_t *report, unsigned int length)
{
	unsigned int buttons;
	unsigned int button;
	int delta_x;
	int delta_y;

	if (length < USB_HID_MOUSE_REPORT_SIZE) {
		usb_hid_log("short boot-mouse report");
		return -1;
	}
	buttons = report[0] & 0x07u;
	for (button = 0; button < 3; button++) {
		unsigned int mask = 1u << button;

		if ((buttons & mask) == (state.buttons & mask))
			continue;
		usb_hid_log_input_report();
		inputdriver_send_event(1, INPUT_PAGE_BUTTON,
			INPUT_BUTTON_1 + button,
			(buttons & mask) ? INPUT_PRESS : INPUT_RELEASE, 0);
	}
	state.buttons = (uint8_t)buttons;
	delta_x = (int8_t)report[1];
	delta_y = -(int)(int8_t)report[2];
	if (delta_x != 0) {
		usb_hid_log_input_report();
		inputdriver_send_event(1, INPUT_PAGE_GD, INPUT_GD_X,
			delta_x, INPUT_FLAG_REL);
	}
	if (delta_y != 0) {
		usb_hid_log_input_report();
		inputdriver_send_event(1, INPUT_PAGE_GD, INPUT_GD_Y,
			delta_y, INPUT_FLAG_REL);
	}

	return 0;
}

static int
usb_hid_is_disconnected(struct ddekit_usb_dev *dev)
{
	int disconnected;

	ddekit_lock_lock(&state.lock);
	disconnected = state.disconnected || state.active_dev != dev;
	ddekit_lock_unlock(&state.lock);

	return disconnected;
}

static int
usb_hid_poll(struct ddekit_usb_dev *dev,
	const struct usb_hid_endpoint *endpoint)
{
	unsigned int consecutive_submit_errors = 0;

	while (!usb_hid_is_disconnected(dev)) {
		int result;

		if (state.transfer_poisoned)
			return -1;
		if (ddekit_sem_down_try(state.completion_sem) == 0) {
			usb_hid_log("stale interrupt-transfer completion");
			return -1;
		}
		memset(&state.urb, 0, sizeof(state.urb));
		memset(state.report, 0, sizeof(state.report));
		state.urb.dev = dev;
		state.urb.type = DDEKIT_USB_TRANSFER_INT;
		state.urb.endpoint = endpoint->endpoint;
		state.urb.direction = DDEKIT_USB_IN;
		state.urb.interval = endpoint->interval;
		state.urb.size = endpoint->report_size;
		state.urb.data = (char *)state.report;
		state.urb.priv = &state;

		result = ddekit_usb_submit_urb(&state.urb);
		if (result != 0) {
			usb_hid_log_error("interrupt URB submission", result);
			if (++consecutive_submit_errors >= 3)
				return -1;
			ddekit_thread_msleep(USB_HID_RETRY_DELAY_MS);
			continue;
		}
		consecutive_submit_errors = 0;
		if (!usb_hid_wait_sem(state.completion_sem,
				USB_HID_TRANSFER_TIMEOUT_MS)) {
			state.transfer_poisoned = 1;
			usb_hid_log("interrupt URB completion timed out; instance stopped");
			return -1;
		}
		if (usb_hid_is_disconnected(dev))
			break;
		if (state.urb.status != 0) {
			if (!state.completion_error_reported) {
				usb_hid_log_error("interrupt URB", state.urb.status);
				state.completion_error_reported = 1;
			}
			ddekit_thread_msleep(USB_HID_RETRY_DELAY_MS);
			continue;
		}
		if (state.urb.actual_length == 0) {
			ddekit_thread_msleep(USB_HID_RETRY_DELAY_MS);
			continue;
		}
		/*
		 * No protocolo de relatorio o relatorio pode ser maior do que o de
		 * boot: usa-se a parte que corresponde ao formato de boot (que esta
		 * sempre nas primeiras posicoes) em vez de matar o driver.
		 */
		if (state.urb.actual_length > endpoint->report_size)
			usb_hid_log("interrupt URB returned an oversized report; "
				"using the boot part");
		if (state.kind == USB_HID_KIND_KEYBOARD)
			result = usb_hid_keyboard_report(state.report,
				state.urb.actual_length);
		else
			result = usb_hid_mouse_report(state.report,
				state.urb.actual_length);
		if (result != 0)
			return -1;
	}

	return 0;
}

static int
usb_hid_process_device(struct ddekit_usb_dev *dev, unsigned int interfaces)
{
	struct usb_hid_endpoint endpoint;
	char ready_message[128];

	if (usb_hid_find_endpoint(dev, interfaces, &endpoint) != 0)
		return -1;

	if (!state.announced) {
		state.announced = 1;
		usb_hid_log("announcing input device after discovery");
		usb_hid_tracef("announcing input device as %s",
			usb_hid_kind_name(state.kind));
		inputdriver_announce(state.kind == USB_HID_KIND_KEYBOARD ?
			INPUT_DEV_KBD : INPUT_DEV_MOUSE);
	}
	if (!state.input_ready) {
		if (!usb_hid_wait_sem(state.input_ready_sem,
				USB_HID_INPUT_READY_TIMEOUT_MS)) {
			usb_hid_log("input server did not configure this driver");
			usb_hid_trace("input server did not configure this driver");
			return -1;
		}
		state.input_ready = 1;
		usb_hid_log("input server configured");
		usb_hid_trace("input server configured");
	}
	/*
	 * SET_PROTOCOL e opcional: um HID generico pode nao o aceitar e isso
	 * nao pode deixar o teclado/rato sem driver. Fica-se no protocolo de
	 * relatorio, que e o que esses dispositivos enviam por omissao (o
	 * formato de boot esta nas primeiras posicoes do relatorio).
	 */
	if (usb_hid_set_protocol(dev, &endpoint) != 0)
		usb_hid_log("SET_PROTOCOL refused; using the report protocol");

	snprintf(ready_message, sizeof(ready_message),
		"%s ready: interface=%u endpoint=0x%02x interval=%u mps=%u "
		"report=%u",
		state.kind == USB_HID_KIND_KEYBOARD ? "boot keyboard" :
			"boot mouse",
		endpoint.interface_number, endpoint.endpoint, endpoint.interval,
		endpoint.max_packet_size, endpoint.report_size);
	usb_hid_log(ready_message);

	return usb_hid_poll(dev, &endpoint);
}

static void
usb_hid_input_task(void *arg)
{
	message msg;
	int ipc_status;
	endpoint_t input_endpoint;
	int trusted_input;

	(void)arg;
	for (;;) {
		ddekit_minix_rcv(input_message_queue, &msg, &ipc_status);
		trusted_input = 0;
		if (msg.m_type == INPUT_CONF)
			trusted_input =
				ds_retrieve_label_endpt("input", &input_endpoint) ==
				OK && input_endpoint == msg.m_source;
		inputdriver_process(&input_callbacks, &msg, ipc_status);
		if (trusted_input && msg.m_type == INPUT_CONF) {
			char id_message[96];

			snprintf(id_message, sizeof(id_message),
				"input IDs keyboard=%d mouse=%d",
				msg.m_input_linputdriver_input_conf.kbd_id,
				msg.m_input_linputdriver_input_conf.mouse_id);
			usb_hid_log(id_message);
			ddekit_sem_up(state.input_ready_sem);
		}
	}
}

static void
usb_hid_usb_task(void *arg)
{
	(void)arg;
	ddekit_usb_init(&usb_driver, NULL, NULL);
	usb_hid_log("DDEKit USB event loop returned unexpectedly");
}

static void
usb_hid_worker(void *arg)
{
	unsigned int elapsed;

	(void)arg;
	usb_hid_tracef("worker started (label kind=%s)",
		usb_hid_kind_name(state.kind));

	for (;;) {
		struct ddekit_usb_dev *dev;
		unsigned int interfaces;
		int result;

		if (!usb_hid_wait_sem(state.device_sem,
				USB_HID_DEVICE_WAIT_TIMEOUT_MS)) {
			usb_hid_log("USB device connection wait timed out");
			return;
		}
		ddekit_lock_lock(&state.lock);
		dev = state.pending_dev;
		interfaces = state.pending_interfaces;
		state.pending_dev = NULL;
		state.pending_interfaces = 0;
		if (dev != NULL) {
			state.active_dev = dev;
			state.disconnected = 0;
		}
		ddekit_lock_unlock(&state.lock);
		if (dev == NULL)
			continue;

		result = usb_hid_process_device(dev, interfaces);
		if (result != 0 && !state.transfer_poisoned)
			usb_hid_log("device setup or report processing failed");
		usb_hid_tracef("device processing finished result=%d", result);
		usb_hid_release_input();

		ddekit_lock_lock(&state.lock);
		state.active_dev = NULL;
		state.disconnected = 0;
		ddekit_lock_unlock(&state.lock);

		if (state.transfer_poisoned) {
			usb_hid_log("stopping after an uncompleted URB");
			return;
		}

		for (elapsed = 0; elapsed < USB_HID_RETRY_DELAY_MS; elapsed++)
			ddekit_thread_msleep(1);
	}
}

static void
usb_hid_completion(void *priv)
{
	struct usb_hid_state *completion_state = priv;

	if (completion_state == NULL || completion_state->completion_sem == NULL) {
		usb_hid_log("completion arrived without driver state");
		return;
	}
	ddekit_sem_up(completion_state->completion_sem);
}

static void
usb_hid_connect(struct ddekit_usb_dev *dev, unsigned int interfaces)
{
	int accepted = 0;

	ddekit_lock_lock(&state.lock);
	if (state.pending_dev == NULL && state.active_dev == NULL) {
		state.pending_dev = dev;
		state.pending_interfaces = interfaces;
		state.disconnected = 0;
		accepted = 1;
	} else if (state.pending_dev == dev || state.active_dev == dev) {
		state.pending_interfaces = interfaces;
		accepted = 1;
	}
	ddekit_lock_unlock(&state.lock);

	if (!accepted) {
		usb_hid_log("additional device ignored by single-interface instance");
		usb_hid_tracef("connect ignored dev=%lu interfaces=0x%x",
			(unsigned long)dev, interfaces);
		return;
	}
	usb_hid_tracef("connect accepted dev=%lu interfaces=0x%x",
		(unsigned long)dev, interfaces);
	ddekit_printf("USB_HID: connected interface mask=0x%x\n", interfaces);
	ddekit_sem_up(state.device_sem);
}

static void
usb_hid_disconnect(struct ddekit_usb_dev *dev)
{
	int known_device;

	ddekit_lock_lock(&state.lock);
	known_device = 0;
	if (state.pending_dev == dev) {
		state.pending_dev = NULL;
		state.pending_interfaces = 0;
		known_device = 1;
	}
	if (state.active_dev == dev) {
		state.disconnected = 1;
		known_device = 1;
	}
	ddekit_lock_unlock(&state.lock);

	if (known_device) {
		usb_hid_log("device disconnected");
		usb_hid_tracef("disconnect dev=%lu", (unsigned long)dev);
		ddekit_sem_up(state.device_sem);
	} else {
		usb_hid_log("disconnect notification for unknown device");
		usb_hid_tracef("disconnect for unknown dev=%lu",
			(unsigned long)dev);
	}
}

static int
usb_hid_sef_init(int type, sef_init_info_t *info)
{
	(void)info;
	if (type == SEF_INIT_FRESH)
		return EXIT_SUCCESS;
	usb_hid_log("only fresh SEF initialization is supported");
	return EXIT_FAILURE;
}

static void
usb_hid_signal_handler(int signal)
{
	fprintf(stderr, "USB_HID: handling signal %d\n", signal);
	ddekit_shutdown();
}

int
main(int argc, char **argv)
{
	char label[DS_MAX_KEYLEN];
	int result;

	env_setargs(argc, argv);
	memset(&state, 0, sizeof(state));
	sef_setcb_init_fresh(usb_hid_sef_init);
	sef_setcb_init_lu(usb_hid_sef_init);
	sef_setcb_init_restart(usb_hid_sef_init);
	sef_setcb_signal_handler(usb_hid_signal_handler);
	ddekit_init();
	usb_hid_trace("after ddekit_init");

	result = ds_retrieve_label_name(label, sef_self());
	usb_hid_tracef("ds_retrieve_label_name result=%d", result);
	if (result != OK) {
		usb_hid_log_error("service label lookup", result);
		return EXIT_FAILURE;
	}
	if (strncmp(label, "usb_keyboard", 12) == 0)
		state.kind = USB_HID_KIND_KEYBOARD;
	else if (strncmp(label, "usb_mouse", 9) == 0)
		state.kind = USB_HID_KIND_MOUSE;
	else {
		/*
		 * Keep running instead of exiting: a generic devmand entry
		 * (class-only match) can produce a label without a kind. The
		 * device descriptor decides below, so a second HID device is
		 * not lost just because its label is not specific.
		 */
		ddekit_printf("USB_HID: service label %s has no kind; "
			"following the device descriptor\n", label);
		state.kind = USB_HID_KIND_UNKNOWN;
	}
	state.kind_fixed = state.kind != USB_HID_KIND_UNKNOWN;
	ddekit_printf("USB_HID: service label=%s kind=%s\n", label,
		usb_hid_kind_name(state.kind));
	usb_hid_tracef("service label=%s kind=%s fixed=%d", label,
		usb_hid_kind_name(state.kind), state.kind_fixed);

	state.completion_sem = ddekit_sem_init(0);
	state.device_sem = ddekit_sem_init(0);
	state.input_ready_sem = ddekit_sem_init(0);
	if (state.completion_sem == NULL || state.device_sem == NULL ||
	    state.input_ready_sem == NULL) {
		usb_hid_log("semaphore initialization failed");
		return EXIT_FAILURE;
	}
	ddekit_lock_init(&state.lock);
	input_message_queue = ddekit_minix_create_msg_q(INPUT_RQ_BASE,
		INPUT_RQ_BASE + 0xff);
	if (input_message_queue == NULL) {
		usb_hid_log("input message queue initialization failed");
		return EXIT_FAILURE;
	}

	input_thread = ddekit_thread_create(usb_hid_input_task, NULL,
		"usb_hid_input");
	if (input_thread == NULL) {
		usb_hid_log("input thread creation failed");
		return EXIT_FAILURE;
	}
	if (state.kind_fixed) {
		usb_hid_log("announcing input device");
		usb_hid_tracef("announcing input device as %s",
			usb_hid_kind_name(state.kind));
		inputdriver_announce(state.kind == USB_HID_KIND_KEYBOARD ?
			INPUT_DEV_KBD : INPUT_DEV_MOUSE);
		state.announced = 1;
		usb_hid_log("input device announced");
	} else {
		usb_hid_log("input announcement deferred until a device is seen");
	}

	hid_thread = ddekit_thread_create(usb_hid_worker, NULL, "usb_hid_worker");
	if (hid_thread == NULL) {
		usb_hid_log("HID worker thread creation failed");
		return EXIT_FAILURE;
	}
	usb_hid_log("starting USB event thread");
	usb_thread = ddekit_thread_create(usb_hid_usb_task, NULL,
		"usb_hid_usb");
	if (usb_thread == NULL) {
		usb_hid_log("USB event thread creation failed");
		return EXIT_FAILURE;
	}

	ddekit_minix_wait_exit();
	ddekit_thread_terminate(usb_thread);
	ddekit_thread_terminate(hid_thread);
	ddekit_thread_terminate(input_thread);
	ddekit_sem_deinit(state.completion_sem);
	ddekit_sem_deinit(state.device_sem);
	ddekit_sem_deinit(state.input_ready_sem);
	ddekit_lock_deinit(&state.lock);
	return EXIT_SUCCESS;
}
