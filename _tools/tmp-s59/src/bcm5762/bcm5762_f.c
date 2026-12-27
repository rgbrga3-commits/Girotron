
/*===========================================================================*
 *			envio						     *
 *===========================================================================*/
static void bcm_writev_s(const message *mp, int from_int)
{
	bcm_t *rep = &bcm_state;
	struct tg3 *tp = &rep->tp;
	int i, j, n, s, count, size = 0, cps, iov_offset = 0;
	u32 entry;
	int bi;
	char *buf;
	iovec_s_t *iovp;

	rep->client = mp->m_source;
	count = mp->m_net_netdrv_dl_writev_s.count;

	if (from_int) {
		rep->flags &= ~BCF_SEND_AVAIL;
		rep->send_int = FALSE;
		rep->tx_alive = TRUE;
	}

	entry = tp->tx_prod;
	bi = (int) (entry % BCM_TX_BUFS);

	if (rep->tx_busy[bi] ||
	    ((tp->tx_prod - tp->tx_cons) & (TG3_TX_RING_SIZE - 1)) >=
		BCM_TX_BUFS) {
		rep->flags |= BCF_SEND_AVAIL;
		goto suspend;
	}

	buf = rep->tx_buf[bi];
	for (i = 0; i < count; i += IOVEC_NR,
		iov_offset += IOVEC_NR * sizeof(rep->iov_s[0])) {
		n = IOVEC_NR;
		if (i + n > count)
			n = count - i;
		cps = sys_safecopyfrom(mp->m_source,
			mp->m_net_netdrv_dl_writev_s.grant, iov_offset,
			(vir_bytes) rep->iov_s, n * sizeof(rep->iov_s[0]));
		if (cps != OK)
			panic("bcm_writev_s: sys_safecopyfrom failed: %d", cps);

		for (j = 0, iovp = rep->iov_s; j < n; j++, iovp++) {
			s = (int) iovp->iov_size;
			if (size + s > BCM_BUFSZ - 4)
				panic("bcm_writev_s: pacote grande demais (%d)",
					size + s);
			cps = sys_safecopyfrom(mp->m_source, iovp->iov_grant, 0,
				(vir_bytes) (buf + size), s);
			if (cps != OK)
				panic("bcm_writev_s: sys_safecopyfrom failed: %d",
					cps);
			size += s;
		}
	}
	if (size < 60) {
		memset(buf + size, 0, (size_t) (60 - size));
		size = 60;
	}

	rep->tx_busy[bi] = 1;
	tg3_set_txd(tp, (int) entry, rep->tx_buf_phys[bi], size, TXD_FLAG_END);
	mb();
	entry = (entry + 1) & (TG3_TX_RING_SIZE - 1);
	tp->tx_prod = entry;
	tp->write32_tx_mbox(tp, tp->prodmbox, entry);
	rep->flags |= BCF_PACK_SENT;

	if (from_int)
		return;
	bcm_reply(rep);
	return;

suspend:
	if (from_int)
		return;
	rep->tx_mess = *mp;
	bcm_reply(rep);
}

/*===========================================================================*
 *			fim de transmissao / recepcao			     *
 *===========================================================================*/
static void bcm_tx_complete(bcm_t *rep)
{
	struct tg3 *tp = &rep->tp;
	u32 hw_idx = tp->hw_status->idx[0].tx_consumer;
	u32 sw_idx = tp->tx_cons;

	while (sw_idx != hw_idx) {
		int bi = (int) (sw_idx % BCM_TX_BUFS);

		rep->tx_busy[bi] = 0;
		rep->tx_ok++;
		rep->stat.ets_packetT++;
		sw_idx = (sw_idx + 1) & (TG3_TX_RING_SIZE - 1);
	}
	tp->tx_cons = sw_idx;
}

/* repor um descritor do anel produtor (buffer livre) */
static void bcm_rx_done(bcm_t *rep, u32 desc_idx)
{
	struct tg3 *tp = &rep->tp;
	struct tg3_rx_buffer_desc *rxd = &tp->prodring.rx_std[desc_idx];
	u32 prod;
	int bi = (int) (desc_idx % TG3_DEF_RX_RING_PENDING);

	rxd->addr_hi = 0;
	rxd->addr_lo = rep->rx_buf_phys[bi];
	prod = (desc_idx + 1) % TG3_RX_STD_MAX_SIZE_5700;
	rep->rx_prod_idx = prod;
	tp->prodring.rx_std_prod_idx = prod;
	mb();
	tp->write32_rx_mbox(tp, TG3_RX_STD_PROD_IDX_REG, prod);
}

static void bcm_rx_complete(bcm_t *rep)
{
	struct tg3 *tp = &rep->tp;
	u16 hw_idx = *(tp->rx_rcb_prod_idx);
	u32 sw_idx = tp->rx_rcb_ptr;
	int n = 0;

	while ((u16) sw_idx != hw_idx && n++ < 64) {
		struct tg3_rx_buffer_desc *rcb = &tp->rx_rcb[sw_idx];
		u32 desc_idx = rcb->opaque & RXD_OPAQUE_INDEX_MASK;
		u32 len = (rcb->idx_len & RXD_LEN_MASK) >> RXD_LEN_SHIFT;

		if (((rcb->err_vlan & RXD_ERR_MASK) != 0 &&
		     rcb->err_vlan != RXD_ERR_ODD_NIBBLE_RCVD_MII) ||
		    len <= ETH_FCS_LEN) {
			rep->rx_err++;
			rep->stat.ets_recvErr++;
			bcm_rx_done(rep, desc_idx);
		} else {
			u32 tail = (rep->pend_tail + 1) %
				TG3_DEF_RX_RING_PENDING;

			if (tail == rep->pend_head) {
				/* fila cheia: larga o pacote */
				rep->rx_err++;
				rep->stat.ets_recvErr++;
				bcm_rx_done(rep, desc_idx);
			} else {
				rep->pend_desc[rep->pend_tail] = desc_idx;
				rep->pend_len[rep->pend_tail] = len - ETH_FCS_LEN;
				rep->pend_tail = tail;
			}
		}
		sw_idx = (sw_idx + 1) & (TG3_RX_RET_MAX_SIZE_5705 - 1);
	}
	if (sw_idx != tp->rx_rcb_ptr) {
		tp->rx_rcb_ptr = sw_idx;
		mb();
		tp->write32_rx_mbox(tp, tp->consmbox, sw_idx);
	}
}
