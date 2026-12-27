/*
 * Entry point for USBD service, that handles USB HCDs
 */

#include <ddekit/ddekit.h>		/* ddekit_init */
#include <ddekit/thread.h>		/* DDEKit threading */

#include <fcntl.h>
#include <stdarg.h>
#include <string.h>
#include <unistd.h>

#include <libdde/usb_server.h>		/* DDEKit USB server */

#include <minix/devman.h>		/* Initializing 'devman' */
#include <minix/sef.h>			/* SEF handling */

#include <usbd/usbd_common.h>
#include <usbd/usbd_interface.h>
#include <usbd/usbd_schedule.h>


/*===========================================================================*
 *    Local declarations                                                     *
 *===========================================================================*/
static int usbd_sef_handler(int, sef_init_info_t *);
static void usbd_signal_handler(int);
static int usbd_start(void);
static void usbd_init(void);
static void usbd_server_thread(void *);

/* TODO: No headers for these... */
extern void ddekit_minix_wait_exit(void);	/* dde.c */
extern void ddekit_shutdown(void);		/* dde.c */

/*
 * Diagnostico persistente do usbd.
 *
 * Cada mensagem do HCD e cada marca de arranque vai tambem para
 * /var/run/girotron-hdc.log, que o painel do desktop GiroTron mostra no ecra.
 * Num PC sem porta serie e a unica forma de ver por que razao o controlador
 * USB nao arranca, a porta recusa o dispositivo ou a enumeracao para.
 */
#define USBD_DIAG_PATH		"/var/run/girotron-hdc.log"
#define USBD_DIAG_MAX			32768ul
#define USBD_DIAG_TEXT_MAX	192

/*
 * Escrita no ficheiro do painel. O descritor fica em cache (e um ficheiro
 * normal, nao custa nada) para nao fazer open/close a cada mensagem do HCD.
 *
 * Uma so' write() por linha (prefixo + texto + '\n'), montada num buffer
 * local: eram tres write() por mensagem e cada write() neste servico e' um
 * pedido ao VFS. Com o rasto do HCD a passar aqui em cada transferencia (ver
 * ohci_setup_device em hcd/ohci/ohci.c), dois write() a menos por linha
 * notam-se no ciclo do desktop.
 */
static void
usbd_diag_write(int *fd, const char *prefix, const char *text)
{
	char line[USBD_DIAG_TEXT_MAX + 32];
	size_t used = 0;
	size_t length;

	if (*fd < 0)
		return;
	if (prefix != NULL) {
		length = strlen(prefix);
		if (length > sizeof(line) - 3)
			length = sizeof(line) - 3;
		memcpy(line, prefix, length);
		used = length;
	}
	length = strlen(text);
	if (length > sizeof(line) - used - 2)
		length = sizeof(line) - used - 2;
	memcpy(line + used, text, length);
	used += length;
	line[used++] = '\n';
	(void)write(*fd, line, used);
}


void
usbd_diag_append(const char *prefix, const char *text)
{
	static int diag_fd = -2;
	static unsigned long diag_bytes;

	if (text == NULL)
		return;
	if (diag_fd == -2)
		diag_fd = -1;
	if (diag_fd < 0)
		diag_fd = open(USBD_DIAG_PATH, O_WRONLY | O_APPEND | O_CREAT,
			0644);
	if (diag_fd >= 0) {
		if (diag_bytes >= USBD_DIAG_MAX) {
			(void)close(diag_fd);
			diag_fd = open(USBD_DIAG_PATH,
				O_WRONLY | O_CREAT | O_TRUNC, 0644);
			diag_bytes = 0;
			if (diag_fd >= 0)
				usbd_diag_write(&diag_fd, "USBD: ",
					"(log truncado)");
		}
		usbd_diag_write(&diag_fd, prefix, text);
		diag_bytes += (unsigned long)strlen(prefix) +
			(unsigned long)strlen(text) + 1ul;
	}
}

void
usbd_diag_msg(const char *fmt, ...)
{
	char text[USBD_DIAG_TEXT_MAX];
	va_list args;
	int length;

	if (fmt == NULL)
		return;
	va_start(args, fmt);
	length = vsnprintf(text, sizeof(text), fmt, args);
	va_end(args);
	if (length < 0)
		return;
	usbd_diag_append("USBD: ", text);
}

void
usbd_trace(const char *stage)
{
	static const char prefix[] = "USBD-TRACE: ";

	/*
	 * O stdout do servico nao chega ao serial na entrada de produto (e, em
	 * ficheiro, fica em buffer). O rasto vai por isso direto para
	 * /var/run/girotron-hdc.log, que o painel do desktop mostra no ecra e
	 * que a sonda le -- e o unico destino, nao ha eco em /dev/tty00.
	 *
	 * Licao que ficou registada (rondas ee/ff, 2026-11-27): com o rasto a
	 * escrever primeiro no terminal, o usbd ficava preso DENTRO do proprio
	 * diagnostico (com o VBE ativo ninguem le o /dev/tty00 e o buffer
	 * enche). A escrita em ficheiro nunca bloqueia por falta de leitor.
	 */
	usbd_diag_append(prefix, stage);
	/*
	 * Sem printf: o stdout do servico pode acabar no /dev/console (com VBE
	 * ativo, sem leitor) e um flush bloqueante prendia o usbd exatamente
	 * onde a sonda do HP o viu parar.
	 */
}


/*
 * Thread de diagnostico, FORA da dispatcher: publica os contadores da
 * dispatcher (em memoria) em /var/run/girotron-dispatcher, que a sonda le.
 * Corre mesmo que a dispatcher esteja presa -- e exatamente isso que prova.
 */
extern void ddekit_dispatcher_stats(unsigned long *, unsigned long *,
	unsigned long *);

static void
usbd_diag_thread(void * UNUSED(arg))
{
	char line[128];

	for (;;) {
		unsigned long rx = 0;
		unsigned long notify = 0;
		unsigned long msgs = 0;
		int length;

		ddekit_dispatcher_stats(&rx, &notify, &msgs);
		length = snprintf(line, sizeof(line),
			"dispatcher rx=%lu notify=%lu msgs=%lu\n",
			rx, notify, msgs);
		if (length > 0) {
			int fd = open("/var/run/girotron-dispatcher",
				O_WRONLY | O_CREAT | O_TRUNC, 0644);
			if (fd >= 0) {
				(void)write(fd, line, (size_t)length);
				(void)close(fd);
			}
		}
		ddekit_thread_msleep(1000);
	}
}


/*===========================================================================*
 *    main                                                                   *
 *===========================================================================*/
int
main(int UNUSED(argc), char * UNUSED(argv[]))
{
	int ret_val;

	USB_MSG("Starting USBD");
	USB_MSG("Built: %s %s", __DATE__, __TIME__);

	/* Basic SEF,DDE,... initialization */
	usbd_init();
	usbd_trace("after usbd_init");

	/* Diagnostico da dispatcher numa thread separada (ver usbd_diag_thread). */
	(void)ddekit_thread_create(usbd_diag_thread, NULL, "usbd_diag");

	/* Assume failure unless usbd_start exits gracefully */
	ret_val = EXIT_FAILURE;

	/* USB host controllers initialization */
	usbd_trace("before HCD initialization");
	if (EXIT_SUCCESS == usbd_init_hcd()) {
		usbd_trace("after HCD initialization");

		/* Try initializing 'devman' */
		usbd_trace("before devman initialization");
		if (EXIT_SUCCESS == devman_init()) {
			usbd_trace("after devman initialization");

			/* Run USB driver (actually DDEKit threads)
			 * until this call returns: */
			usbd_trace("before USB server loop");
			ret_val = usbd_start();
			usbd_trace("USB server loop returned");

		} else {
			usbd_trace("devman initialization failed");
			USB_MSG("Initializing devman, failed");
		}

		/* Clean whatever was initialized */
		usbd_deinit_hcd();

	} else
		USB_MSG("Initializing HCDs, failed");

	return ret_val;
}


/*===========================================================================*
 *    usbd_sef_handler                                                       *
 *===========================================================================*/
static int
usbd_sef_handler(int type, sef_init_info_t * UNUSED(info))
{
	/* No DEBUG_DUMP, threading unavailable yet */

	switch (type) {
		case SEF_INIT_FRESH:
			USB_MSG("Initializing");
			return EXIT_SUCCESS;

		case SEF_INIT_LU:
			USB_MSG("Updating, not implemented");
			return EXIT_FAILURE;

		case SEF_INIT_RESTART:
			USB_MSG("Restarting; reinitializing HCD and devman");
			return EXIT_SUCCESS;

		default:
			USB_MSG("illegal SEF type");
			return EXIT_FAILURE;
	}
}


/*===========================================================================*
 *    usbd_signal_handler                                                    *
 *===========================================================================*/
static void
usbd_signal_handler(int UNUSED(signo))
{
	DEBUG_DUMP;

	USB_MSG("Signal received, exiting USBD...");

	/* Try graceful DDEKit exit */
	ddekit_shutdown();

	/* Unreachable, when ddekit_shutdown works correctly */
	USB_ASSERT(0, "Calling ddekit_shutdown failed!");
}


/*===========================================================================*
 *    usbd_start                                                             *
 *===========================================================================*/
static int
usbd_start(void)
{
	ddekit_thread_t * usbd_th;

	DEBUG_DUMP;

	/* Driver's "main loop" is within DDEKit server thread */
	usbd_th = ddekit_thread_create(usbd_server_thread, NULL, "ddekit_usb");

	/* After spawning, allow server thread to work */
	if (NULL != usbd_th) {

		/* Allow URB scheduling */
		if (usbd_init_scheduler()) {
			USB_MSG("Failed to start URB scheduler");
		} else {
			usbd_trace("USBD_ACTIVE: HCD, devman, USB server and URB scheduler initialized");
			{
				int fd = open("/var/run/girotron-usbd.ready",
				    O_WRONLY | O_CREAT | O_TRUNC, 0644);
				if (fd >= 0) {
					static const char ready[] = "HCD+DEVMAN+URB\n";
					(void)write(fd, ready, sizeof(ready) - 1);
					(void)close(fd);
				}
			}
			/* This will lock current thread until DDEKit exits */
			ddekit_minix_wait_exit();
		}

		/* Disallow URB scheduling */
		usbd_deinit_scheduler();

		/* Cleanup */
		ddekit_thread_terminate(usbd_th);

		return EXIT_SUCCESS;
	} else
		return EXIT_FAILURE;
}


/*===========================================================================*
 *    usbd_init                                                              *
 *===========================================================================*/
static void
usbd_init(void)
{
	/* No DEBUG_DUMP, threading unavailable yet */

	/* Set one handler for all messages */
	sef_setcb_init_fresh(usbd_sef_handler);
	sef_setcb_init_lu(usbd_sef_handler);
	sef_setcb_init_restart(usbd_sef_handler);

	/* Initialize DDEkit (involves sef_startup()) */
	ddekit_init();
	usbd_trace("after ddekit_init");

	/* After threading initialization, add signal handler */
	sef_setcb_signal_handler(usbd_signal_handler);
}


/*===========================================================================*
 *    usbd_server_thread                                                     *
 *===========================================================================*/
static void
usbd_server_thread(void * UNUSED(unused))
{
	DEBUG_DUMP;

	ddekit_usb_server_init();
}
