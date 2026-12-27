
/*===========================================================================*
 *			interrupcoes						     *
 *===========================================================================*/
static void bcm_check_ints(bcm_t *rep)
{
	if ((rep->flags & BCF_READING) && rep->pend_head != rep->pend_tail) {
		assert(rep->rx_mess.m_type == DL_READV_S);
		bcm_readv_s(&rep->rx_mess, TRUE);
	}
	if (rep->send_int) {
		assert(rep->tx_mess.m_type == DL_WRITEV_S);
		bcm_writev_s(&rep->tx_mess, TRUE);
	}
	if (rep->flags & (BCF_PACK_SENT | BCF_PACK_RECV))
		bcm_reply(rep);
}

static void bcm_handler(bcm_t *rep)
{
	struct tg3 *tp = &rep->tp;
	u32 status;
	int loop;

	int_event_check = FALSE;
	if (rep->mode != BCM_ENABLED || !rep->hw_ok)
		return;

	rep->irqs++;
	/* ACK: escrever no int_mbox limpa o INTA; 1 desarma mais irqs */
	tp->write32_mbox(tp, tp->int_mbox, 0x00000001);

	for (loop = 0; loop < 8; loop++) {
		status = tp->hw_status->status;
		tp->last_tag = tp->hw_status->status_tag;
		tp->hw_status->status &= ~SD_STATUS_UPDATED;
		mb();
		tg3_poll_link(tp);
		bcm_tx_complete(rep);
		bcm_rx_complete(rep);
		mb();
		if ((u16) tp->rx_rcb_ptr != *(tp->rx_rcb_prod_idx))
			continue;
		if (tp->hw_status->idx[0].tx_consumer != tp->tx_cons)
			continue;
		if (tp->hw_status->status & SD_STATUS_UPDATED)
			continue;
		break;
	}

	/* rearmar as interrupcoes (tag actual) */
	tp->write32_mbox(tp, tp->int_mbox, tp->last_tag << 24);

	if (rep->pend_head != rep->pend_tail && (rep->flags & BCF_READING)) {
		rep->got_int = TRUE;
		int_event_check = TRUE;
	}
	if ((rep->flags & BCF_SEND_AVAIL) && !rep->send_int &&
	    !rep->tx_busy[tp->tx_prod % BCM_TX_BUFS]) {
		rep->send_int = TRUE;
		rep->got_int = TRUE;
		int_event_check = TRUE;
	}
}

static void do_hard_int(void)
{
	int s;

	bcm_handler(&bcm_state);
	if ((s = sys_irqenable(&bcm_state.irq_hook_id)) != OK)
		bcm_num("irqenable falhou: %d", s);
}

static void check_int_events(void)
{
	bcm_t *rep = &bcm_state;

	if (rep->mode != BCM_ENABLED)
		return;
	if (!rep->got_int)
		return;
	rep->got_int = 0;
	bcm_check_ints(rep);
}

/*===========================================================================*
 *				estatisticas				     *
 *===========================================================================*/
static void bcm_getstat_s(message *mp)
{
	int r;
	eth_stat_t stats;
	bcm_t *rep = &bcm_state;

	stats = rep->stat;
	r = sys_safecopyto(mp->m_source, mp->m_net_netdrv_dl_getstat_s.grant,
		0, (vir_bytes) &stats, sizeof(stats));
	if (r != OK)
		panic("bcm_getstat_s: sys_safecopyto failed: %d", r);

	mp->m_type = DL_STAT_REPLY;
	r = ipc_send(mp->m_source, mp);
	if (r != OK)
		panic("bcm_getstat_s: ipc_send failed: %d", r);
}

static void bcm_reply(bcm_t *rep)
{
	message reply;
	int flags, r;

	flags = DL_NOFLAGS;
	if (rep->flags & BCF_PACK_SENT)
		flags |= DL_PACK_SEND;
	if (rep->flags & BCF_PACK_RECV)
		flags |= DL_PACK_RECV;

	reply.m_type = DL_TASK_REPLY;
	reply.m_netdrv_net_dl_task.flags = flags;
	reply.m_netdrv_net_dl_task.count = rep->read_s;

	r = ipc_send(rep->client, &reply);
	if (r < 0) {
		bcm_num("ipc_send(%d, type %d) falhou: %d", rep->client,
			reply.m_type, r);
	}

	rep->read_s = 0;
	rep->flags &= ~(BCF_PACK_SENT | BCF_PACK_RECV);
}

static void mess_reply(message *req, message *reply_mess)
{
	if (ipc_send(req->m_source, reply_mess) != OK)
		panic("unable to mess_reply");
}

/*===========================================================================*
 *				relogio (1 s)				     *
 *===========================================================================*/
static void bcm_watchdog_f(void)
{
	bcm_t *rep = &bcm_state;

	sys_setalarm(system_hz, 0);
	if (rep->mode != BCM_ENABLED || !rep->hw_ok)
		return;

	if (!rep->link_up) {
		/* sondar o PHY enquanto o link nao aparece */
		tg3_setup_phy(&rep->tp, 0);
	}
	if (rep->link_up != rep->link_was) {
		rep->link_was = rep->link_up;
		bcm_num("link %s (irqs=%u tx=%u rx=%u rxerr=%u)",
			rep->link_up ? "UP" : "DOWN", rep->irqs, rep->tx_ok,
			rep->rx_ok, rep->rx_err);
		printf("%s: link %s\n", rep->name,
			rep->link_up ? "up" : "down");
	}

	/* se ha' pacotes a espera e o inet esta' pendurado, acorda-lo */
	if (rep->pend_head != rep->pend_tail && (rep->flags & BCF_READING)) {
		rep->got_int = TRUE;
		bcm_check_ints(rep);
	}

	if (!(rep->flags & BCF_SEND_AVAIL)) {
		rep->tx_alive = TRUE;
		return;
	}
	if (rep->tx_alive) {
		rep->tx_alive = FALSE;
		return;
	}
	bcm_num("watchdog: envio pendurado (tx_prod=%u tx_cons=%u)",
		rep->tp.tx_prod, rep->tp.tx_cons);
	rep->tx_alive = TRUE;
}
