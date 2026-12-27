
/*===========================================================================*
 *				probe PCI					     *
 *===========================================================================*/
#define BCM_VENDOR	0x14e4
#define BCM_DEV_5762	0x1687
#define BCM_BUFSZ	2048

static int bcm_aceita(u16_t vid, u16_t did)
{
	if (vid != BCM_VENDOR)
		return 0;
	return did == BCM_DEV_5762;
}

static void bcm_pci_conf(void)
{
	bcm_t *rep = &bcm_state;

	strlcpy(rep->name, "bcm5762#0", sizeof(rep->name));
	rep->name[8] += bcm_instance;
	rep->seen = FALSE;

	pci_init();
	if (bcm_probe(rep, bcm_instance))
		rep->seen = TRUE;
}

static int bcm_probe(bcm_t *rep, int skip)
{
	int r, devind;
	u16_t vid, did;
	u32_t base = 0, size = 0, membase;
	int ioflag = 0;
	u8_t ilr;
	u8_t *m;
	char *sname;
	size_t mapsize;

	r = pci_first_dev(&devind, &vid, &did);
	if (r == 0) {
		bcm_num("probe: pci_first_dev sem dispositivo");
		return 0;
	}
	while (r) {
		bcm_num("probe: visivel devind=%d %04x:%04x", devind,
			(unsigned) vid, (unsigned) did);
		if (bcm_aceita(vid, did)) {
			if (skip <= 0)
				break;
			skip--;
		}
		r = pci_next_dev(&devind, &vid, &did);
	}
	if (!r) {
		bcm_num("probe: sem Broadcom BCM5762 (ver visiveis)");
		return 0;
	}
	bcm_num("probe: devind=%d %04x:%04x", devind, (unsigned) vid,
		(unsigned) did);

	pci_reserve(devind);
	rep->pci.devind = devind;
	rep->pci.vendor = vid;
	rep->pci.device = did;

	/* func (o tg3 usa PCI_FUNC) */
	sname = pci_slot_name(devind);
	rep->pci.func = 0;
	if (sname != NULL) {
		char *dot = strchr(sname, '.');
		if (dot != NULL)
			rep->pci.func = (u8) atoi(dot + 1);
	}

	/* subsystem ids */
	rep->pci.subsystem_vendor = (u16) (pci_attr_r32(devind, 0x2c) & 0xffff);
	rep->pci.subsystem_device = (u16) (pci_attr_r32(devind, 0x2c) >> 16);

	/* BAR0: registos em MMIO */
	r = pci_get_bar(devind, PCI_BAR, &base, &size, &ioflag);
	bcm_num("probe: bar0=0x%08lx size=0x%lx io=%d ret=%d", (unsigned long) base,
		(unsigned long) size, ioflag, r);
	membase = base & ~0xfU;
	if (membase == 0 || (base & 1)) {
		bcm_num("probe: BAR0 nao e' MMIO (base=0x%08lx)", (unsigned long) base);
		return 0;
	}
	mapsize = ((size_t) size + 0xfff) & ~(size_t) 0xfff;
	if (mapsize < 0x2000)
		mapsize = 0x8000;
	m = vm_map_phys(SELF, (void *) (membase & ~0xfffU), mapsize);
	if (m == NULL || m == (u8_t *) MAP_FAILED) {
		bcm_num("probe: vm_map_phys(0x%08lx,%u) falhou",
			(unsigned long) membase, (unsigned) mapsize);
		return 0;
	}
	rep->tp.regs = m + (membase & 0xfffU);
	bcm_num("probe: registos em MMIO 0x%08lx (map %u)",
		(unsigned long) membase, (unsigned) mapsize);

	ilr = (u8_t) pci_attr_r8(devind, PCI_ILR);
	rep->irq = (int) ilr;
	bcm_num("probe: irq=%d func=%d sub %04x:%04x", rep->irq,
		(int) rep->pci.func, (unsigned) rep->pci.subsystem_vendor,
		(unsigned) rep->pci.subsystem_device);
	return TRUE;
}

/*===========================================================================*
 *			buffers de DMA (bloco contiguo)			     *
 *===========================================================================*/
static void bcm_init_buf(bcm_t *rep)
{
	struct tg3 *tp = &rep->tp;
	size_t rxring, rcbring, txring, total;
	struct dma_mapping map;
	struct tg3_rx_buffer_desc *rxd;
	phys_bytes phys;
	char *buf;
	int i;

	rxring = TG3_RX_STD_MAX_SIZE_5700 * sizeof(struct tg3_rx_buffer_desc);
	rcbring = TG3_RX_RET_MAX_SIZE_5705 * sizeof(struct tg3_rx_buffer_desc);
	txring = TG3_TX_RING_SIZE * sizeof(struct tg3_tx_buffer_desc);
	total = 4096 + rxring + rcbring + txring +
		(size_t) (TG3_DEF_RX_RING_PENDING + BCM_TX_BUFS) * BCM_BUFSZ +
		0x2000;
	if (total % 4096)
		total += 4096 - (total % 4096);

	buf = alloc_contig(total, AC_ALIGN64K, &phys);
	if (buf == NULL)
		panic("bcm5762: sem memoria contigua (%u bytes)",
			(unsigned) total);
	rep->dma.virt = buf;
	rep->dma.phys = phys;
	rep->dma.size = total;
	rep->dma.off = 0;
	tp->dma = &rep->dma;

	tp->hw_status = bcm_dma_alloc(&rep->dma, &tp->status_map, 4096, 4096);
	tp->rx_rcb_prod_idx = &tp->hw_status->idx[0].rx_producer;
	tp->rx_rcb = bcm_dma_alloc(&rep->dma, &tp->rx_rcb_map, rcbring, 64);
	tp->tx_ring = bcm_dma_alloc(&rep->dma, &tp->tx_desc_map, txring, 64);
	tp->prodring.rx_std = bcm_dma_alloc(&rep->dma, &tp->prodring.rx_std_map,
		rxring, 64);

	for (i = 0; i < TG3_DEF_RX_RING_PENDING; i++) {
		rep->rx_buf[i] = bcm_dma_alloc(&rep->dma, &map, BCM_BUFSZ, 64);
		if (rep->rx_buf[i] == NULL)
			panic("bcm5762: rx_buf %d", i);
		rep->rx_buf_phys[i] = map.phys;
	}
	for (i = 0; i < BCM_TX_BUFS; i++) {
		rep->tx_buf[i] = bcm_dma_alloc(&rep->dma, &map, BCM_BUFSZ, 64);
		if (rep->tx_buf[i] == NULL)
			panic("bcm5762: tx_buf %d", i);
		rep->tx_buf_phys[i] = map.phys;
		rep->tx_busy[i] = 0;
	}

	/* invariantes do anel produtor (o chip nao escreve nestes descritores) */
	for (i = 0; i < TG3_RX_STD_MAX_SIZE_5700; i++) {
		rxd = &tp->prodring.rx_std[i];
		rxd->idx_len = (TG3_RX_STD_DMA_SZ - 64 - 2) << RXD_LEN_SHIFT;
		rxd->type_flags = (RXD_FLAG_END << RXD_FLAGS_SHIFT);
		rxd->opaque = (RXD_OPAQUE_RING_STD |
			(i << RXD_OPAQUE_INDEX_SHIFT));
	}
	rep->rx_prod_idx = 0;
	bcm_num("init_buf: %u bytes contiguos em 0x%08lx", (unsigned) total,
		(unsigned long) phys);
}

/*===========================================================================*
 *				conf_hw						     *
 *===========================================================================*/
static void bcm_conf_hw(bcm_t *rep)
{
	static eth_stat_t empty_stat = {0, 0, 0, 0, 0, 0};

	rep->mode = BCM_DISABLED;
	if (rep->seen)
		rep->mode = BCM_ENABLED;
	if (rep->mode != BCM_ENABLED)
		return;

	rep->flags = BCF_EMPTY;
	rep->link_up = 0;
	rep->got_int = 0;
	rep->send_int = 0;
	rep->report_link = 0;
	rep->need_reset = 0;
	rep->tx_alive = 0;
	rep->read_s = 0;
	rep->stat = empty_stat;
	rep->tx_ok = rep->rx_ok = rep->rx_err = rep->tx_err = 0;
}
