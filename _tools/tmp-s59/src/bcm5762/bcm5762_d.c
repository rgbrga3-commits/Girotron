
/*===========================================================================*
 *			aneis: tg3_init_rings (do tg3.c do iPXE)	     *
 *===========================================================================*/
int tg3_init_rings(struct tg3 *tp)
{
	struct tg3_rx_buffer_desc *rxd;
	u32 i;

	tp->last_tag = 0;
	tp->last_irq_tag = 0;
	memset(tp->hw_status, 0, TG3_HW_STATUS_SIZE);

	tp->tx_prod = 0;
	tp->tx_cons = 0;
	if (tp->tx_ring != NULL)
		memset(tp->tx_ring, 0, TG3_TX_RING_SIZE *
			sizeof(struct tg3_tx_buffer_desc));

	tp->rx_rcb_ptr = 0;
	if (tp->rx_rcb != NULL)
		memset(tp->rx_rcb, 0, TG3_RX_RET_MAX_SIZE_5705 *
			sizeof(struct tg3_rx_buffer_desc));

	tp->prodring.rx_std_cons_idx = 0;
	tp->prodring.rx_std_prod_idx = 0;
	if (tp->prodring.rx_std != NULL) {
		memset(tp->prodring.rx_std, 0, TG3_RX_STD_MAX_SIZE_5700 *
			sizeof(struct tg3_rx_buffer_desc));
		for (i = 0; i < TG3_RX_STD_MAX_SIZE_5700; i++) {
			rxd = &tp->prodring.rx_std[i];
			rxd->idx_len = (TG3_RX_STD_DMA_SZ - 64 - 2) <<
				RXD_LEN_SHIFT;
			rxd->type_flags = (RXD_FLAG_END << RXD_FLAGS_SHIFT);
			rxd->opaque = (RXD_OPAQUE_RING_STD |
				(i << RXD_OPAQUE_INDEX_SHIFT));
		}
	}
	return 0;
}

/*===========================================================================*
 *			anel produtor de recepcao			     *
 *===========================================================================*/
static void bcm_post_rx(bcm_t *rep)
{
	struct tg3 *tp = &rep->tp;
	struct tg3_rx_buffer_desc *rxd;
	u32 idx = rep->rx_prod_idx;
	int n, bi;

	for (n = 0; n < TG3_DEF_RX_RING_PENDING; n++) {
		rxd = &tp->prodring.rx_std[idx];
		bi = (int) (idx % TG3_DEF_RX_RING_PENDING);
		rxd->addr_hi = 0;
		rxd->addr_lo = rep->rx_buf_phys[bi];
		idx = (idx + 1) % TG3_RX_STD_MAX_SIZE_5700;
	}
	rep->rx_prod_idx = idx;
	tp->prodring.rx_std_prod_idx = idx;
	tp->write32_rx_mbox(tp, TG3_RX_STD_PROD_IDX_REG, idx);
}

/*===========================================================================*
 *			acordar o chip (sequencia do tg3)		     *
 *===========================================================================*/
static int bcm_init_hw(bcm_t *rep)
{
	struct tg3 *tp = &rep->tp;
	int err, s;
	u32 val;

	tp->pdev = &rep->pci;
	tp->dev = rep;
	tp->dma = &rep->dma;
	rep->hw_ok = 0;

	/* O tg3 le/escreve o PM_CTRL em tp->pm_cap + PCI_PM_CTRL.  Com pm_cap
	 * a 0 isso caia' no PCI_COMMAND (offset 4) e limpava IO|MEM -- a placa
	 * ficava sem BAR.  O iPXE nao o preenchia porque nunca usava o MMIO
	 * depois; aqui preenche-se antes de tudo (GT-S59). */
	tp->pm_cap = bcm_find_cap(tp->pdev, 0x01);	/* PCI_CAP_ID_PM */
	bcm_num("hw: pm_cap=0x%x pcie=0x%x cmd=0x%04x", tp->pm_cap,
		bcm_find_cap(tp->pdev, 0x10),
		(unsigned) pci_attr_r16(rep->pci.devind, 0x04));

	/* tg3_init_one (iPXE): MISC_HOST_CTRL e GRC_MODE antes de tudo */
	tp->misc_host_ctrl = MISC_HOST_CTRL_MASK_PCI_INT |
		MISC_HOST_CTRL_WORD_SWAP |
		MISC_HOST_CTRL_INDIR_ACCESS |
		MISC_HOST_CTRL_PCISTATE_RW;
	tp->grc_mode = (GRC_MODE_WSWAP_DATA | GRC_MODE_BSWAP_DATA |
		GRC_MODE_WSWAP_NONFRM_DATA);
	tp->phy_id = TG3_PHY_ID_INVALID;

	err = tg3_get_invariants(tp);
	bcm_num("hw: invariants=%d rev=0x%08lx phy=0x%08lx f0=%lx f1=%lx",
		err, (unsigned long) tp->pci_chip_rev_id,
		(unsigned long) tp->phy_id,
		(unsigned long) tp->tg3_flags[0],
		(unsigned long) tp->tg3_flags[1]);
	if (err)
		return err;

	if (tp->phy_id == TG3_PHY_ID_INVALID) {
		/* leitura do PHY falhou: seguir como PHY de cobre do 5762
		 * (o caminho generico de cobre do tg3 faz o autoneg) */
		bcm_num("hw: PHY ID invalido -> assumo BCM5762");
		tp->phy_id = TG3_PHY_ID_BCM5762;
	}

	tg3_init_bufmgr_config(tp);

	err = tg3_get_device_address(tp);
	if (err || !is_valid_ether_addr(&rep->hw_addr[0])) {
		rep->hw_addr[0] = 0x02;
		rep->hw_addr[1] = 0x47;
		rep->hw_addr[2] = 0x54;
		rep->hw_addr[3] = 0x00;
		rep->hw_addr[4] = 0x57;
		rep->hw_addr[5] = 0x62;
		bcm_num("hw: MAC invalido (err=%d) -> MAC local 02:47:54:00:57:62",
			err);
	}
	bcm_num("hw: MAC %02x:%02x:%02x:%02x:%02x:%02x",
		(unsigned) rep->hw_addr[0], (unsigned) rep->hw_addr[1],
		(unsigned) rep->hw_addr[2], (unsigned) rep->hw_addr[3],
		(unsigned) rep->hw_addr[4], (unsigned) rep->hw_addr[5]);

	/* se o boot/UEFI deixou o DMA ligado, parar o chip primeiro */
	if ((tr32(HOSTCC_MODE) & HOSTCC_MODE_ENABLE) ||
	    (tr32(WDMAC_MODE) & WDMAC_MODE_ENABLE)) {
		tw32(MEMARB_MODE, MEMARB_MODE_ENABLE);
		tg3_halt(tp);
	}

	/* tg3_test_dma: no 57765_PLUS nao ha teste, so' o dma_rwctrl */
	if (tg3_flag(tp, 57765_PLUS))
		tp->dma_rwctrl = DMA_RWCTRL_DIS_CACHE_ALIGNMENT;
	else {
		tp->dma_rwctrl = ((0x7 << DMA_RWCTRL_PCI_WRITE_CMD_SHIFT) |
			(0x6 << DMA_RWCTRL_PCI_READ_CMD_SHIFT) | 0x00180000);
	}
	tw32(TG3PCI_DMA_RW_CTRL, tp->dma_rwctrl);

	__tg3_set_mac_addr(tp, 0);

	tp->int_mbox = MAILBOX_INTERRUPT_0 + TG3_64BIT_REG_LOW;
	tp->consmbox = MAILBOX_RCVRET_CON_IDX_0 + TG3_64BIT_REG_LOW;
	tp->prodmbox = MAILBOX_SNDHOST_PROD_IDX_0 + TG3_64BIT_REG_LOW;
	tp->coal_now = HOSTCC_MODE_NOW;
	tp->tx_prod = 0;
	tp->tx_cons = 0;

	rep->irq_hook_id = rep->irq;
	if ((s = sys_irqsetpolicy(rep->irq, 0, &rep->irq_hook_id)) != OK) {
		bcm_num("hw: sys_irqsetpolicy(irq=%d) falhou: %d", rep->irq, s);
		return ENXIO;
	}

	err = tg3_init_hw(tp, 1);
	bcm_num("hw: init_hw=%d mac_mode=0x%08lx rx_mode=0x%08lx", err,
		(unsigned long) tp->mac_mode, (unsigned long) tp->rx_mode);
	if (err)
		return err;

	bcm_post_rx(rep);
	tg3_enable_ints(tp);
	val = tr32(HOSTCC_MODE);
	(void) val;
	bcm_num("hw: hostcc=0x%08lx status=0x%08lx link=%d",
		(unsigned long) tr32(HOSTCC_MODE),
		(unsigned long) tp->hw_status->status, tp->link_up);

	rep->hw_ok = 1;
	if ((s = sys_irqenable(&rep->irq_hook_id)) != OK)
		bcm_num("hw: sys_irqenable falhou: %d", s);
	return OK;
}

/*===========================================================================*
 *			modo de recepcao				     *
 *===========================================================================*/
static void bcm_rec_mode(bcm_t *rep)
{
	struct tg3 *tp = &rep->tp;

	if (!rep->hw_ok)
		return;
	/* o tg3 aceita todo o multicast e o broadcast (MAC_RX_MODE) */
	tw32(MAC_HASH_REG_0, 0xffffffff);
	tw32(MAC_HASH_REG_1, 0xffffffff);
	tw32(MAC_HASH_REG_2, 0xffffffff);
	tw32(MAC_HASH_REG_3, 0xffffffff);
	if (rep->flags & BCF_PROMISC)
		tp->rx_mode |= RX_MODE_PROMISC;
	else
		tp->rx_mode &= ~RX_MODE_PROMISC;
	tw32_f(MAC_RX_MODE, tp->rx_mode);
	udelay(10);
	(void) tp;
}
