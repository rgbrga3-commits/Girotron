
/*===========================================================================*
 *				DL_CONF						     *
 *===========================================================================*/
static void bcm_init(message *mp)
{
	static int first_time = 1;
	bcm_t *rep = &bcm_state;
	message reply_mess;
	int err;

	if (first_time) {
		first_time = 0;
		bcm_pci_conf();
		sys_setalarm(system_hz, 0);
	}
	bcm_num("DL_CONF recebido (first_time=%d)", first_time);

	if (rep->mode == BCM_DISABLED) {
		bcm_conf_hw(rep);
		if (rep->mode == BCM_DISABLED) {
			bcm_num("DL_CONF -> ENXIO (seen=%d)", rep->seen);
			printf("%s: sem placa (seen=%d) -> DL_CONF ENXIO\n",
				rep->name, rep->seen);
			reply_mess.m_type = DL_CONF_REPLY;
			reply_mess.m_netdrv_net_dl_conf.stat = ENXIO;
			mess_reply(mp, &reply_mess);
			return;
		}
		err = bcm_init_hw(rep);
		if (err != OK) {
			bcm_num("DL_CONF -> ENXIO (hw init=%d)", err);
			printf("%s: sem placa (hw init=%d) -> DL_CONF ENXIO\n",
				rep->name, err);
			/* nao repetir o init num DL_CONF seguinte: fica ENXIO */
			rep->seen = FALSE;
			rep->mode = BCM_DISABLED;
			reply_mess.m_type = DL_CONF_REPLY;
			reply_mess.m_netdrv_net_dl_conf.stat = ENXIO;
			mess_reply(mp, &reply_mess);
			return;
		}
		printf("%s: init_hw ok mac %02x:%02x:%02x:%02x:%02x:%02x\n",
			rep->name, (unsigned) rep->hw_addr[0],
			(unsigned) rep->hw_addr[1], (unsigned) rep->hw_addr[2],
			(unsigned) rep->hw_addr[3], (unsigned) rep->hw_addr[4],
			(unsigned) rep->hw_addr[5]);
	}

	rep->flags |= BCF_ENABLED;
	rep->flags &= ~(BCF_PROMISC | BCF_MULTI | BCF_BROAD);

	if (mp->m_net_netdrv_dl_conf.mode & DL_PROMISC_REQ)
		rep->flags |= BCF_PROMISC;
	if (mp->m_net_netdrv_dl_conf.mode & DL_MULTI_REQ)
		rep->flags |= BCF_MULTI;
	if (mp->m_net_netdrv_dl_conf.mode & DL_BROAD_REQ)
		rep->flags |= BCF_BROAD;

	bcm_rec_mode(rep);

	bcm_num("DL_CONF -> OK (mode=%d)", rep->mode);
	reply_mess.m_type = DL_CONF_REPLY;
	reply_mess.m_netdrv_net_dl_conf.stat = OK;
	memcpy(reply_mess.m_netdrv_net_dl_conf.hw_addr, rep->hw_addr,
		sizeof(reply_mess.m_netdrv_net_dl_conf.hw_addr));
	mess_reply(mp, &reply_mess);
}

/*===========================================================================*
 *			entrega de um pacote recebido			     *
 *===========================================================================*/
static void bcm_readv_s(const message *mp, int from_int)
{
	bcm_t *rep = &bcm_state;
	int i, j, n, s, count, size = 0, cps, iov_offset = 0;
	unsigned packlen;
	iovec_s_t *iovp;
	u32 desc_idx, bi;
	char *buf;

	rep->client = mp->m_source;
	count = mp->m_net_netdrv_dl_readv_s.count;

	if (rep->pend_head == rep->pend_tail)
		goto suspend;		/* nada recebido */

	desc_idx = rep->pend_desc[rep->pend_head];
	packlen = rep->pend_len[rep->pend_head];
	bi = desc_idx % TG3_DEF_RX_RING_PENDING;
	buf = rep->rx_buf[bi];

	for (i = 0; i < count; i += IOVEC_NR,
		iov_offset += IOVEC_NR * sizeof(rep->iov_s[0])) {
		n = IOVEC_NR;
		if (i + n > count)
			n = count - i;
		cps = sys_safecopyfrom(mp->m_source,
			mp->m_net_netdrv_dl_readv_s.grant, iov_offset,
			(vir_bytes) rep->iov_s, n * sizeof(rep->iov_s[0]));
		if (cps != OK)
			panic("bcm_readv_s: sys_safecopyfrom failed: %d", cps);

		for (j = 0, iovp = rep->iov_s; j < n; j++, iovp++) {
			s = (int) iovp->iov_size;
			if (size + s > (int) packlen) {
				s = (int) packlen - size;
				if (s < 0)
					s = 0;
			}
			if (s > 0) {
				cps = sys_safecopyto(mp->m_source,
					iovp->iov_grant, 0,
					(vir_bytes) (buf + size), s);
				if (cps != OK)
					panic("bcm_readv_s: sys_safecopyto failed: %d",
						cps);
				size += s;
			}
			if (size == (int) packlen)
				break;
		}
		if (size == (int) packlen)
			break;
	}

	rep->pend_head = (rep->pend_head + 1) % TG3_DEF_RX_RING_PENDING;
	rep->rx_ok++;
	rep->stat.ets_packetR++;
	bcm_rx_done(rep, desc_idx);	/* repor o descritor no anel do chip */

	rep->read_s = packlen;
	rep->flags = (rep->flags & ~BCF_READING) | BCF_PACK_RECV;
	if (!from_int)
		bcm_reply(rep);
	return;

suspend:
	if (from_int)
		return;
	rep->rx_mess = *mp;
	rep->flags |= BCF_READING;
	bcm_reply(rep);
}
