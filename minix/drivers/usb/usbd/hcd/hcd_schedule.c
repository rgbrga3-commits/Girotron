/*
 * Implementation of HCD URB scheduler
 */

#include <errno.h>
#include <string.h>				/* memset */

#include <usbd/hcd_common.h>
#include <usbd/hcd_ddekit.h>
#include <usbd/hcd_interface.h>
#include <usbd/hcd_schedule.h>
#include <usbd/usbd_common.h>
#include <usbd/usbd_schedule.h>

/* Implementado em hcd_ddekit.c: avisa o cliente de uma expiracao sem libertar o
 * hcd_urb (o HCD pode ainda ter referencia a ele). */
extern void hcd_notify_timeout(hcd_urb *);

/* Limite de espera por uma transferencia (ver hcd_timeout_urb). */
/* Keep above the HCD's 3 s transfer timeout so the watchdog cannot race it. */
#define HCD_URB_TIMEOUT_MS 5000

/* Abandona um URB preso, concluindo-o com ETIMEDOUT (definido mais abaixo). */
int hcd_timeout_urb(hcd_urb *);


/*===========================================================================*
 *    Required for scheduling                                                *
 *===========================================================================*/
/* TODO: Like in DDEKit but power of 2 */
#define HCD_MAX_URBS 16

/* TODO: Structure to hold URBs in DDEKit is limited so this is no better
 * (but because of that, there is no need for another malloc) */
static hcd_urb * stored_urb[HCD_MAX_URBS];

/* Number of URBs stored during operation */
static int num_stored_urbs;

/* Scheduler thread */
static hcd_thread * urb_thread;

/* This allows waiting for URB */
static hcd_lock * urb_lock;

/* This allows waiting for completion */
static hcd_lock * handled_lock;

/* Makes URB schedule enabled */
static int hcd_schedule_urb(hcd_urb *);

/* Makes URB schedule disabled */
static void hcd_unschedule_urb(hcd_urb *);

/* Scheduler task */
static void hcd_urb_scheduler_task(void *);

/* Completion callback */
static void hcd_urb_handled(hcd_urb *);

/* Stores URB to be handled */
static int hcd_store_urb(hcd_urb *);

/* Removes stored URB */
static void hcd_remove_urb(hcd_urb *);

/* Gets URB to be handled next (based on priority) */
static hcd_urb * hcd_get_urb(void);


/*===========================================================================*
 *    usbd_init_scheduler                                                    *
 *===========================================================================*/
int
usbd_init_scheduler(void)
{
	DEBUG_DUMP;

	/* Reset everything */
	num_stored_urbs = 0;
	memset(stored_urb, 0, sizeof(stored_urb));

	urb_lock = ddekit_sem_init(0);
	if (NULL == urb_lock)
		goto ERR1;

	handled_lock = ddekit_sem_init(0);
	if (NULL == handled_lock)
		goto ERR2;

	urb_thread = ddekit_thread_create(hcd_urb_scheduler_task, NULL,
					"scheduler");
	if (NULL == urb_thread)
		goto ERR3;

	return EXIT_SUCCESS;

	ERR3:
	ddekit_sem_deinit(handled_lock);
	ERR2:
	ddekit_sem_deinit(urb_lock);
	ERR1:
	return EXIT_FAILURE;
}


/*===========================================================================*
 *    usbd_deinit_scheduler                                                  *
 *===========================================================================*/
void
usbd_deinit_scheduler(void)
{
	DEBUG_DUMP;

	ddekit_sem_deinit(handled_lock);

	ddekit_sem_deinit(urb_lock);

	ddekit_thread_terminate(urb_thread);
}


/*===========================================================================*
 *    hcd_schedule_external_urb                                              *
 *===========================================================================*/
int
hcd_schedule_external_urb(hcd_urb * urb)
{
	DEBUG_DUMP;

	return hcd_schedule_urb(urb);
}


/*===========================================================================*
 *    hcd_schedule_internal_urb                                              *
 *===========================================================================*/
int
hcd_schedule_internal_urb(hcd_urb * urb)
{
	DEBUG_DUMP;

	return hcd_schedule_urb(urb);
}


/*===========================================================================*
 *    hcd_schedule_urb                                                       *
 *===========================================================================*/
static int
hcd_schedule_urb(hcd_urb * urb)
{
	DEBUG_DUMP;

	/* Tell URB what to call on completion */
	urb->handled = hcd_urb_handled;

	/* Store and check if scheduler should be unlocked */
	if (EXIT_SUCCESS == hcd_store_urb(urb)) {
		ddekit_sem_up(urb_lock);
		return EXIT_SUCCESS;
	}

	return EXIT_FAILURE;
}


/*===========================================================================*
 *    hcd_unschedule_urb                                                     *
 *===========================================================================*/
static void
hcd_unschedule_urb(hcd_urb * urb)
{
	DEBUG_DUMP;

	hcd_remove_urb(urb);
}


/*===========================================================================*
 *    hcd_urb_scheduler_task                                                 *
 *===========================================================================*/
static void
hcd_urb_scheduler_task(void * UNUSED(arg))
{
	hcd_device_state * current_device;
	hcd_urb * current_urb;

	DEBUG_DUMP;

	for (;;) {
		/* Wait for scheduler to unlock on any URB submit */
		ddekit_sem_down(urb_lock);

		/* Get URB */
		current_urb = hcd_get_urb();

		/* Get URB's target device */
		current_device = current_urb->target_device;

		/* Check for mismatch */
		USB_ASSERT(NULL != current_urb, "URB missing after URB unlock");

		/* Check if URB's device is still allocated */
		if (EXIT_SUCCESS == hcd_check_device(current_device)) {
			/* Tell device that this is its URB */
			current_device->urb = current_urb;

			/* Start handling URB event */
			hcd_handle_event(current_device, HCD_EVENT_URB,
					HCD_UNUSED_VAL);

			/*
			 * Espera LIMITADA pela conclusao do URB (correcao
			 * 2026-11-27). Com o down() simples, uma conclusao
			 * perdida prendia o agendador para sempre -- e o URB
			 * seguinte (o 2.o dispositivo, que ficava em
			 * "HCD: requesting device descriptor") nunca era
			 * despachado. O ddekit_sem_down_timed() cede o
			 * processador entre tentativas (yield + getticks), por
			 * isso nao trava a dispatcher nem o msleep -- que era o
			 * que tornava o down_timed anterior inutilizavel.
			 */
			if (0 != ddekit_sem_down_timed(handled_lock,
					HCD_URB_TIMEOUT_MS)) {
				usbd_trace("HCD: URB watchdog expirou; URB "
					"libertado com ETIMEDOUT");
				if (current_device->urb == current_urb)
					current_device->urb = NULL;
				(void)hcd_timeout_urb(current_urb);
			}

			/* TODO: Not enough DDEKit thread priorities
			 * for a better solution */
			/* Yield, to allow unlocking thread, to continue
			 * before next URB is used */
			ddekit_yield();

			/* Makes thread debugging easier */
			USB_DBG("URB handled, scheduler unlocked");
		} else {
			USB_MSG("Device 0x%08X for URB 0x%08X, is unavailable",
				(int)current_device,
				(int)current_urb);
		}
	}
}


/*===========================================================================*
 *    hcd_urb_handled                                                        *
 *===========================================================================*/
static void
hcd_urb_handled(hcd_urb * urb)
{
	DEBUG_DUMP;

	/* This URB will be scheduled no more */
	hcd_unschedule_urb(urb);

	/* Handling completed */
	ddekit_sem_up(handled_lock);
}


/*===========================================================================*
 *    hcd_store_urb                                                          *
 *===========================================================================*/
static int
hcd_store_urb(hcd_urb * urb)
{
	int i;

	DEBUG_DUMP;

	for (i = 0; i < HCD_MAX_URBS; i++) {
		if (NULL == stored_urb[i]) {
			stored_urb[i] = urb;
			num_stored_urbs++;
			return EXIT_SUCCESS;
		}
	}

	USB_MSG("No more free URBs");

	return EXIT_FAILURE;
}

/*===========================================================================*
 *    hcd_remove_urb                                                         *
 *===========================================================================*/
static void
hcd_remove_urb(hcd_urb * urb)
{
	int i;

	DEBUG_DUMP;

	for (i = 0; i < HCD_MAX_URBS; i++) {
		if (urb == stored_urb[i]) {
			stored_urb[i] = NULL;
			num_stored_urbs--;
			return;
		}
	}

	USB_ASSERT(0, "URB to be removed, was never stored");
}


/*===========================================================================*
 *    Cancelamento de URB (fila por pipe)                                    *
 *===========================================================================*/
/*
 * O escalonador guarda os URB numa fila fixa e atende um de cada vez. Quando
 * um dispositivo desaparece (pendrive removido a meio de uma transferencia),
 * os URB que esperam na fila nunca seriam atendidos e o cliente ficava
 * bloqueado para sempre. Estas rotinas retiram-nos da fila e concluem-nos com
 * ENODEV, o mesmo estado que o hcd_disconnect_tree ja usava para o URB que
 * estava em curso.
 */

/* 1 = "device" e "root" ou descendente de "root". */
static int
hcd_device_in_subtree(hcd_device_state * device, hcd_device_state * root)
{
	hcd_device_state * walk;

	for (walk = device; NULL != walk; walk = walk->parent) {
		if (walk == root)
			return 1;
	}

	return 0;
}


/*===========================================================================*
 *    hcd_cancel_urb                                                         *
 *===========================================================================*/
int
hcd_cancel_urb(hcd_urb * urb)
{
	int i;

	DEBUG_DUMP;

	if (NULL == urb)
		return EXIT_FAILURE;

	for (i = 0; i < HCD_MAX_URBS; i++) {
		if (urb != stored_urb[i])
			continue;

		stored_urb[i] = NULL;
		num_stored_urbs--;
		urb->inout_status = ENODEV;
		usbd_trace("URB cancel: queued URB completed with ENODEV");
		/* Conclui perante o cliente (o hcd_urb e libertado ai) */
		hcd_completion_cb(urb);
		return EXIT_SUCCESS;
	}

	/* Ja em curso ou ja concluido: nada a cancelar */
	return EXIT_FAILURE;
}


/*===========================================================================*
 *    hcd_cancel_original_urb                                                *
 *===========================================================================*/
int
hcd_cancel_original_urb(void * original)
{
	int i;

	DEBUG_DUMP;

	if (NULL == original)
		return EXIT_FAILURE;

	for (i = 0; i < HCD_MAX_URBS; i++) {
		if (NULL == stored_urb[i])
			continue;
		if (stored_urb[i]->original_urb != original)
			continue;
		return hcd_cancel_urb(stored_urb[i]);
	}

	return EXIT_FAILURE;
}


/*===========================================================================*
 *    hcd_cancel_device_urbs                                                 *
 *===========================================================================*/
void
hcd_cancel_device_urbs(hcd_device_state * device)
{
	int i, cancelled = 0;

	DEBUG_DUMP;

	if (NULL == device)
		return;

	for (i = 0; i < HCD_MAX_URBS; i++) {
		hcd_urb * urb = stored_urb[i];

		if (NULL == urb)
			continue;
		if (NULL != urb->target_device &&
		    !hcd_device_in_subtree(urb->target_device, device))
			continue;

		stored_urb[i] = NULL;
		num_stored_urbs--;
		urb->inout_status = ENODEV;
		cancelled++;
		hcd_completion_cb(urb);
	}

	if (cancelled > 0)
		usbd_trace("URB cancel: queued URBs of a removed device released");
}


/*===========================================================================*
 *    Watchdog por transferencia                                              *
 *===========================================================================*/
/*
 * Um URB pode ficar preso indefinidamente se o dispositivo desaparecer sem
 * evento de desconexao (aconteceu num teste com o xHCI: o pendrive foi removido
 * por QMP, o usb_storage ficou a espera e o `dd` do arranque expirou aos 15 s).
 * Aqui o escalonador espera pela conclusao com limite; ao segundo limite o URB
 * e retirado da fila, marcado com ETIMEDOUT e o cliente e avisado, para que a
 * leitura falhe em vez de pendurar o sistema de ficheiros.
 */
int
hcd_timeout_urb(hcd_urb * urb)
{
	int i;

	DEBUG_DUMP;

	if (NULL == urb)
		return EXIT_FAILURE;

	for (i = 0; i < HCD_MAX_URBS; i++) {
		if (urb != stored_urb[i])
			continue;
		stored_urb[i] = NULL;
		num_stored_urbs--;
		urb->inout_status = ETIMEDOUT;
		usbd_trace("URB watchdog: transfer timed out (ETIMEDOUT)");
		hcd_notify_timeout(urb);
		return EXIT_SUCCESS;
	}

	return EXIT_FAILURE;
}

/*===========================================================================*
 *    hcd_get_urb                                                            *
 *===========================================================================*/
static hcd_urb *
hcd_get_urb(void)
{
	static int i = 0;
	int checked;

	DEBUG_DUMP;

	/* TODO: Some priority checking may be here */
	for (checked = 0; checked < HCD_MAX_URBS; checked++) {
		/* To avoid starting from 0 every
		 * time (potential starvation) */
		i = (i + 1) % HCD_MAX_URBS;

		/* When found */
		if (NULL != stored_urb[i])
			return stored_urb[i];
	}

	/* Nothing submitted yet */
	return NULL;
}
