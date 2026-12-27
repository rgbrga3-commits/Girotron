
/*
 * bcm5762_softc.h -- GT-S59
 *
 * O estado do driver (struct bcm_softc) tem de ser visivel ao tg3_hw.c e
 * ao tg3_phy.c: o tg3 chega ao estado pelo `tp->dev' para ler/escrever o
 * MAC (hw_addr) e o estado do link (link_up, via netdev_link_ok).
 * Incluir SEMPRE depois do "tg3.h".
 */
#ifndef _BCM5762_SOFTC_H
#define _BCM5762_SOFTC_H

/* numero de buffers de transmissao (o anel tem 512 descritores mas so'
 * estes podem estar em voo -- memoria contigua e' cara no MINIX) */
#define BCM_TX_BUFS	32

typedef struct bcm_softc {
	struct bcm_pci		pci;
	int			irq;
	int			irq_hook_id;
	int			seen;		/* TRUE se a placa apareceu */
	int			hw_ok;		/* TRUE se o chip acordou */
	int			mode;
	int			flags;
	endpoint_t		client;
	int			link_up;	/* usado por netdev_link_ok() */
	int			got_int;
	int			send_int;
	int			report_link;
	int			need_reset;
	int			tx_alive;
	u32_t			read_s;
	u8			hw_addr[6];
	char			name[16];
	struct tg3		tp;
	struct bcm_dma		dma;
	char			*rx_buf[TG3_DEF_RX_RING_PENDING];
	phys_bytes		rx_buf_phys[TG3_DEF_RX_RING_PENDING];
	u32			rx_prod_idx;	/* proximo desc a repor */
	char			*tx_buf[BCM_TX_BUFS];
	phys_bytes		tx_buf_phys[BCM_TX_BUFS];
	int			tx_busy[BCM_TX_BUFS];
	message			rx_mess;
	message			tx_mess;
	iovec_t			iov[IOVEC_NR];
	iovec_s_t		iov_s[IOVEC_NR];
	eth_stat_t		stat;
	u32			irqs;
	u32			tx_ok, rx_ok, rx_err, tx_err;
	int			link_was;
	/* fila dos pacotes recebidos a espera do inet */
	u32			pend_desc[TG3_DEF_RX_RING_PENDING];
	u32			pend_len[TG3_DEF_RX_RING_PENDING];
	int			pend_head, pend_tail;
} bcm_t;

#endif /* _BCM5762_SOFTC_H */
