
/*===========================================================================*
 *				estado do driver				     *
 *===========================================================================*/
/* struct bcm_softc (bcm_t) esta' em bcm5762_softc.h: o tg3_hw.c e o
 * tg3_phy.c tambem precisam dele (hw_addr e link_up, via tp->dev). */

static bcm_t bcm_state;
static int bcm_instance;
static message m;
static int int_event_check;
static u32_t system_hz;

static void bcm_init(message *mp);
static void bcm_pci_conf(void);
static int bcm_probe(bcm_t *rep, int skip);
static void bcm_conf_hw(bcm_t *rep);
static void bcm_init_buf(bcm_t *rep);
static int bcm_init_hw(bcm_t *rep);
static void bcm_rec_mode(bcm_t *rep);
static void bcm_post_rx(bcm_t *rep);
static void bcm_rx_done(bcm_t *rep, u32 desc_idx);
static void bcm_readv_s(const message *mp, int from_int);
static void bcm_writev_s(const message *mp, int from_int);
static void bcm_check_ints(bcm_t *rep);
static void bcm_getstat_s(message *mp);
static void bcm_reply(bcm_t *rep);
static void mess_reply(message *req, message *reply_mess);
static void check_int_events(void);
static void do_hard_int(void);
static void bcm_handler(bcm_t *rep);
static void bcm_watchdog_f(void);
static void bcm_tx_complete(bcm_t *rep);
static void bcm_rx_complete(bcm_t *rep);

/* SEF */
static void sef_local_startup(void);
static int sef_cb_init_fresh(int type, sef_init_info_t *info);
static void sef_cb_signal_handler(int signo);

/*===========================================================================*
 *				  main					     *
 *===========================================================================*/
int main(int argc, char *argv[])
{
	int r, ipc_status;

	env_setargs(argc, argv);
	sef_local_startup();

	while (TRUE) {
		if ((r = netdriver_receive(ANY, &m, &ipc_status)) != OK)
			panic("netdriver_receive failed: %d", r);

		if (is_ipc_notify(ipc_status)) {
			switch (_ENDPOINT_P(m.m_source)) {
			case CLOCK:
				bcm_watchdog_f();
				break;
			case HARDWARE:
				do_hard_int();
				if (int_event_check)
					check_int_events();
				break;
			default:
				panic("illegal notify from: %d", m.m_type);
			}
			continue;
		}

		switch (m.m_type) {
		case DL_WRITEV_S:	bcm_writev_s(&m, FALSE);	break;
		case DL_READV_S:	bcm_readv_s(&m, FALSE);		break;
		case DL_CONF:		bcm_init(&m);			break;
		case DL_GETSTAT_S:	bcm_getstat_s(&m);		break;
		default:
			panic("illegal message: %d", m.m_type);
		}
	}
}

static void sef_local_startup(void)
{
	sef_setcb_init_fresh(sef_cb_init_fresh);
	sef_setcb_init_lu(sef_cb_init_fresh);
	sef_setcb_init_restart(sef_cb_init_fresh);
	sef_setcb_lu_prepare(sef_cb_lu_prepare_always_ready);
	sef_setcb_lu_state_isvalid(sef_cb_lu_state_isvalid_workfree);
	sef_setcb_signal_handler(sef_cb_signal_handler);
	sef_startup();
}

static int sef_cb_init_fresh(int type, sef_init_info_t *info)
{
	long v;
	bcm_t *rep = &bcm_state;

	(void) type;
	(void) info;
	system_hz = sys_hz();

	v = 0;
	(void) env_parse("instance", "d", 0, &v, 0, 255);
	bcm_instance = (int) v;

	(void) unlink(BCM_TRACE_PATH);
	(void) unlink(BCM_TRACE_ALT);
	bcm_num("init: comecei (instance=%d)", bcm_instance);

	bcm_init_buf(rep);
	bcm_num("init: buffers prontos; a anunciar");

	netdriver_announce();
	bcm_num("init: anunciado (drv.net.<label>)");
	return OK;
}

static void sef_cb_signal_handler(int signo)
{
	bcm_t *rep = &bcm_state;

	if (signo != SIGTERM)
		return;
	/* Nao chamar exit(): este e' um servico SEF sem EXIT no system.conf
	 * (ver a nota do rtl8169, S48).  Basta parar o chip. */
	if (rep->mode == BCM_ENABLED && rep->hw_ok)
		tg3_disable_ints(&rep->tp);
}
