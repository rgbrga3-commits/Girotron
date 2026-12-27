/*
 * HCD URB scheduler interface
 */

#ifndef _HCD_SCHEDULE_H_
#define _HCD_SCHEDULE_H_

#include <usbd/hcd_common.h>

/* Makes external (device driver) URB schedule enabled */
int hcd_schedule_external_urb(hcd_urb *);

/* Makes internal (HCD) URB schedule enabled */
int hcd_schedule_internal_urb(hcd_urb *);

/*
 * Cancelamento (fila por pipe)
 *
 * Um dispositivo pode desaparecer com URB ainda na fila (pendrive removido a
 * meio de uma transferencia). Sem cancelar esses URB o cliente - o
 * usb_storage - ficava bloqueado a espera de uma conclusao que nunca chegaria,
 * e com ele todo o sistema de ficheiros que dependia do disco USB.
 */
/* Retira um URB da fila e conclui-o com ENODEV. 0 = cancelado. */
int hcd_cancel_urb(hcd_urb *);
/* Igual, mas procura pelo URB do DDEKit (o pedido original do cliente). */
int hcd_cancel_original_urb(void *);
/* Cancela todos os URB em fila de um dispositivo e dos seus filhos. */
void hcd_cancel_device_urbs(hcd_device_state *);

#endif /* !_HCD_SCHEDULE_H_ */
