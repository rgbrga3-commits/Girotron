/*
 * Whatever is commonly used throughout USBD code
 */

#ifndef _USBD_COMMON_H_
#define _USBD_COMMON_H_

/* For commonly used: NULL, EXIT_*, and stuff like that */
#include <stdlib.h>

/* Current printf implementation for dumping important messages */
#include <stdio.h>

/* In case of verbose debug output, enable this: */
#if 0
#define DEBUG
#endif

/* This allows us to analyze thread context in
 * consecutive function calls (DEBUG_DUMP) */
#include <ddekit/thread.h>

void usbd_trace(const char *stage);

/*
 * Diagnostico do HCD visivel sem porta serie.
 *
 * O stdout do servico usbd nao chega ao serial na entrada de produto e o
 * terminal de arranque pode nao ter leitor (VBE ativo) ou recusar a escrita
 * (errno 5 neste hardware). O painel de diagnostico do desktop GiroTron le
 * /var/run/girotron-hdc.log e mostra-o no ecra, por isso as mensagens do HCD
 * sao acrescentadas a esse ficheiro -- e o unico destino, sem eco no terminal
 * (PROCEDIMENTO-GERAL.md §1 R1/R2). As falhas que so aparecem em hardware real
 * (controlador que nao arranca, porta recusada, dispositivo sem descritor)
 * ficam assim legiveis na propria maquina.
 */
void usbd_diag_append(const char *prefix, const char *text);
void usbd_diag_msg(const char *fmt, ...);

/* Represents current thread's name string */
#define HCD_THREAD_NAME ddekit_thread_get_name(ddekit_thread_myself())


/*===========================================================================*
 *    Standard output message                                                *
 *===========================================================================*/
#define USB_MSG(fmt, ...)						\
	do {								\
		printf("USBD: ");					\
		printf(fmt, ##__VA_ARGS__);				\
		printf("\n");						\
		usbd_diag_msg(fmt, ##__VA_ARGS__);			\
	} while(0)


/*===========================================================================*
 *    Debug helpers                                                          *
 *===========================================================================*/
#ifdef DEBUG
#define DEBUG_DUMP							\
	do {								\
		printf("USBD: [%s -> %s]\n", HCD_THREAD_NAME, __func__);\
	} while(0)

#define USB_DBG(fmt, ...)						\
	do {								\
		printf("USBD: [%s -> %s] ", HCD_THREAD_NAME, __func__);	\
		printf(fmt, ##__VA_ARGS__);				\
		printf("\n");						\
	} while(0)

#else
#define DEBUG_DUMP		((void)0)
#define USB_DBG(fmt, ...)	((void)0)
#endif


/*===========================================================================*
 *    Assert for USB code                                                    *
 *===========================================================================*/
#define USB_ASSERT(cond, otherwise)					\
	do {								\
		if (!(cond)) {						\
			USB_MSG("ASSERTION ERROR (%s -> %s:%d) - "	\
				otherwise, HCD_THREAD_NAME,		\
				__func__, __LINE__);			\
			exit(EXIT_FAILURE);				\
		}							\
	} while(0)


#endif /* !_USBD_COMMON_H_ */
