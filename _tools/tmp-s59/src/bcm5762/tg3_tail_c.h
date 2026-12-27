
/* acessos indirectos (mailboxes e registos) */
static inline void tw32_mailbox_flush(struct tg3 *tp, u32 off, u32 val)
{
	tp->write32_mbox(tp, off, val);
}

u32 tg3_read_indirect_reg32(struct tg3 *tp, u32 off);
void tg3_write_indirect_reg32(struct tg3 *tp, u32 off, u32 val);
u32 tg3_read_indirect_mbox(struct tg3 *tp, u32 off);
void tg3_write_indirect_mbox(struct tg3 *tp, u32 off, u32 val);

#define tw32(reg, val)			tg3_write_indirect_reg32(tp, reg, val)
#define tw32_mailbox(reg, val)		tg3_write_indirect_mbox(tp, (reg), (val))
#define tw32_mailbox_f(reg, val)	tw32_mailbox_flush(tp, (reg), (val))
#define tw32_f(reg, val)		_tw32_flush(tp, (reg), (val), 0)
#define tw32_wait_f(reg, val, us)	_tw32_flush(tp, (reg), (val), (us))

#define tw32_tx_mbox(reg, val)		tp->write32_tx_mbox(tp, reg, val)
#define tw32_rx_mbox(reg, val)		tp->write32_rx_mbox(tp, reg, val)

#define tr32(reg)			tg3_read_indirect_reg32(tp, reg)
#define tr32_mailbox(reg)		tp->read32_mbox(tp, reg)

/* flags */
static inline int _tg3_flag(enum TG3_FLAGS flag, unsigned long *bits)
{
	unsigned int index = (flag / (8 * sizeof(*bits)));
	unsigned int bit = (flag % (8 * sizeof(*bits)));

	return (!!(bits[index] & (1UL << bit)));
}

static inline void _tg3_flag_set(enum TG3_FLAGS flag, unsigned long *bits)
{
	unsigned int index = (flag / (8 * sizeof(*bits)));
	unsigned int bit = (flag % (8 * sizeof(*bits)));

	bits[index] |= (1UL << bit);
}

static inline void _tg3_flag_clear(enum TG3_FLAGS flag, unsigned long *bits)
{
	unsigned int index = (flag / (8 * sizeof(*bits)));
	unsigned int bit = (flag % (8 * sizeof(*bits)));

	bits[index] &= ~(1UL << bit);
}

#define tg3_flag(tp, flag)		_tg3_flag(TG3_FLAG_##flag, (tp)->tg3_flags)
#define tg3_flag_set(tp, flag)		_tg3_flag_set(TG3_FLAG_##flag, (tp)->tg3_flags)
#define tg3_flag_clear(tp, flag)	_tg3_flag_clear(TG3_FLAG_##flag, (tp)->tg3_flags)

/* prototipos */
void _tw32_flush(struct tg3 *tp, u32 off, u32 val, u32 usec_wait);
void tg3_write_mem(struct tg3 *tp, u32 off, u32 val);
int tg3_get_invariants(struct tg3 *tp);
void tg3_init_bufmgr_config(struct tg3 *tp);
int tg3_get_device_address(struct tg3 *tp);
int tg3_halt(struct tg3 *tp);
void tg3_set_txd(struct tg3 *tp, int entry, physaddr_t mapping, int len,
	u32 flags);
void tg3_set_power_state_0(struct tg3 *tp);
int tg3_init_hw(struct tg3 *tp, int reset_phy);
void tg3_poll_link(struct tg3 *tp);
void tg3_wait_for_event_ack(struct tg3 *tp);
void __tg3_set_mac_addr(struct tg3 *tp, int skip_mac_1);
void tg3_disable_ints(struct tg3 *tp);
void tg3_enable_ints(struct tg3 *tp);
/* GT-S59: no iPXE estava no tg3.c; aqui fica no bcm5762.c */
int tg3_init_rings(struct tg3 *tp);

u32 tg3_read_otp_phycfg(struct tg3 *tp);
void tg3_mdio_init(struct tg3 *tp);
int tg3_phy_probe(struct tg3 *tp);
int tg3_phy_reset(struct tg3 *tp);
int tg3_setup_phy(struct tg3 *tp, int force_reset);
int tg3_readphy(struct tg3 *tp, int reg, u32 *val);
int tg3_writephy(struct tg3 *tp, int reg, u32 val);

static inline void tg3_generate_fw_event(struct tg3 *tp)
{
	u32 val;

	val = tr32(GRC_RX_CPU_EVENT);
	val |= GRC_RX_CPU_DRIVER_EVENT;
	tw32_f(GRC_RX_CPU_EVENT, val);
}

/* mii_resolve_flowctrl_fdx() ficou no mii_shim.h (precisa do ADVERTISE_*) */

#define ETH_FCS_LEN 4

#endif /* !(_T3_H) */
