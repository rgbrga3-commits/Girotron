/* Best viewed with tabsize 4 */

/*
 * hdaudio.c -- driver Intel High Definition Audio (HDA / Azalia) para o MINIX 3.
 *
 * Estrutura:
 *   1) helpers de MMIO sobre o BAR0 mapeado;
 *   2) anel de comandos CORB / anel de respostas RIRB (protocolo HDA);
 *   3) enumeracao de codecs e escolha do converter (DAC) + pin de saida;
 *   4) stream descriptor de output (BDL + buffer do framework de audio);
 *   5) a interface drv_* exigida por <minix/audio_fw.h>.
 *
 * O framework (libaudiodriver) trata de read/write/ioctl, dos buffers
 * circulares e da politica de IRQ; aqui so se programa o controlador.
 */

#include <minix/audio_fw.h>
#include <minix/com.h>
#include <minix/drivers.h>
#include <minix/ipc.h>
#include <minix/syslib.h>
#include <minix/sysutil.h>
#include <minix/vm.h>

#include <machine/pci.h>

#include <sys/mman.h>
#include <stdarg.h>
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>

#include "hdaudio.h"

/* Identificadores conhecidos de controladores HDA. */
typedef struct {
	u16_t vendor;
	u16_t device;
	const char *name;
} hda_id_t;

static const hda_id_t hda_ids[] = {
	/* Intel ICH6..Skylake e afins. */
	{ 0x8086, 0x2668, "Intel ICH6 HDA" },
	{ 0x8086, 0x27D8, "Intel ICH7 HDA" },
	{ 0x8086, 0x269A, "Intel ESB2 HDA" },
	{ 0x8086, 0x284B, "Intel ICH8 HDA" },
	{ 0x8086, 0x293E, "Intel ICH9 HDA" },
	{ 0x8086, 0x3A3E, "Intel ICH10 HDA" },
	{ 0x8086, 0x3B56, "Intel 5 Series HDA" },
	{ 0x8086, 0x811B, "Intel US15W HDA" },
	{ 0x8086, 0x080A, "Intel Moorestown HDA" },
	{ 0x8086, 0x0F04, "Intel Bay Trail HDA" },
	{ 0x8086, 0x160C, "Intel Broadwell HDA" },
	{ 0x8086, 0x9C20, "Intel Lynx Point HDA" },
	{ 0x8086, 0xA170, "Intel Sunrise Point HDA" },
	{ 0x8086, 0x8C20, "Intel Wellsburg HDA" },
	/* AMD (FCH Azalia do EliteDesk 705 G1 e anteriores). */
	{ 0x1022, 0x780D, "AMD FCH Azalia" },
	{ 0x1022, 0x781D, "AMD FCH Azalia" },
	{ 0x1022, 0x15E3, "AMD Carrizo Azalia" },
	{ 0x1002, 0x4383, "ATI SBx00 Azalia" },
	{ 0x1002, 0x439D, "ATI SB7x0 Azalia" },
	{ 0x1002, 0x1308, "ATI Kaveri Azalia" },
	/* NVIDIA MCP. */
	{ 0x10DE, 0x026C, "NVIDIA MCP51 HDA" },
	{ 0x10DE, 0x0371, "NVIDIA MCP55 HDA" },
	{ 0x10DE, 0x055C, "NVIDIA MCP67 HDA" },
	{ 0x10DE, 0x0774, "NVIDIA MCP73 HDA" },
	{ 0x10DE, 0x0BEA, "NVIDIA MCP79 HDA" },
	{ 0x10DE, 0x0D9C, "NVIDIA MCP89 HDA" },
	{ 0x10DE, 0x0E0B, "NVIDIA MCP79 HDA" },
	/* VIA / SiS. */
	{ 0x1106, 0x3288, "VIA VT1708 HDA" },
	{ 0x1039, 0x7502, "SiS 966 HDA" },
	{ 0, 0, NULL }
};

/* Variaveis globais exigidas pelo framework. */
static hda_state_t hda;

hda_conf_t aud_conf[3];
sub_dev_t sub_dev[3];
special_file_t special_file[2];
drv_t drv;

/*
 * Estado do driver para o GiroTron: /var/run/girotron-hdaudio.status.
 *
 * O rc.local da imagem ja' publica "service up" e "HDAudio ativo" no registo
 * de arranque, mas isso so' prova que o servico arrancou -- nao diz se o
 * controlador tem codec, se ha converter de saida nem porque falhou. Este
 * ficheiro e' lido pelo Gerenciador de Status do desktop (linha "SOM DRV:")
 * e pela sonda, e e' a informacao que faltava para diagnosticar o HP
 * EliteDesk 705 G1 (codec Realtek ALC) sem o console.
 */
#define HDA_STATUS_PATH "/var/run/girotron-hdaudio.status"

static void hda_status(const char *fmt, ...)
{
	char buf[192];
	va_list args;
	int fd, len;

	va_start(args, fmt);
	len = vsnprintf(buf, sizeof(buf) - 2, fmt, args);
	va_end(args);
	if (len < 0)
		return;
	if (len > (int)sizeof(buf) - 2)
		len = (int)sizeof(buf) - 2;
	buf[len++] = '\n';
	buf[len] = '\0';

	fd = open(HDA_STATUS_PATH, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	if (fd < 0)
		return;
	(void)write(fd, buf, (size_t)len);
	close(fd);
}

/* ------------------------------- MMIO ------------------------------------ */

static u8_t hda_inb(u32_t off)
{
	return *(volatile u8_t *)(hda.base + off);
}

static u16_t hda_inw(u32_t off)
{
	return *(volatile u16_t *)(hda.base + off);
}

static u32_t hda_inl(u32_t off)
{
	return *(volatile u32_t *)(hda.base + off);
}

static void hda_outb(u32_t off, u8_t value)
{
	*(volatile u8_t *)(hda.base + off) = value;
}

static void hda_outw(u32_t off, u16_t value)
{
	*(volatile u16_t *)(hda.base + off) = value;
}

static void hda_outl(u32_t off, u32_t value)
{
	*(volatile u32_t *)(hda.base + off) = value;
}

static u32_t hda_sd_off(int index)
{
	return HDA_SD_BASE + (u32_t)index * HDA_SD_STRIDE;
}

/*
 * Espera curta sem chamadas de sistema.
 *
 * O micro_delay() do libsys chama tsc_calibrate()/sys_getcpuinfo() com um
 * `struct cpu_info` cuja ABI nao corresponde a do kernel desta imagem; o
 * kernel escreve fora do buffer do processo e o resultado e um SIGSEGV em
 * 0x178bfbfd (e o mesmo fault que o ahci e o at_wini apanham). Como este
 * driver so precisa de esperas muito curtas (1-20 ms), usa-se um busy loop
 * volatil, sem IPC nem kernel calls.
 */
static void hda_pause(void)
{
	volatile u32_t spin;

	for (spin = 0; spin < 3000; spin++)
		;
}

/* Espera ate (reg & mask) == value, com limite de iteracoes. */
static int hda_wait_bits(u32_t off, u32_t mask, u32_t value, int timeout)
{
	int i;

	for (i = 0; i < timeout; i++) {
		if ((hda_inl(off) & mask) == value)
			return OK;
		hda_pause();
	}
	return EIO;
}

/* Limite para registos de 16 bits (GCAP, STATESTS...). */
static int hda_waitw_bits(u32_t off, u16_t mask, u16_t value, int timeout)
{
	int i;

	for (i = 0; i < timeout; i++) {
		if ((hda_inw(off) & mask) == value)
			return OK;
		hda_pause();
	}
	return EIO;
}
/* --------------------------- CORB / RIRB ---------------------------------- */

/* Envia um comando para o anel CORB. */
static int hda_send_cmd(u32_t cmd)
{
	/* Contador proprio: o CORBWP lido de volta nao reflecte as escritas
	 * (o controlador ignora uma escrita igual ao read pointer interno) e
	 * a posicao tem de ser escrita no registo para o comando ser visto. */
	hda.corb_wp = (hda.corb_wp + 1) % hda.corb_len;
	hda.corb[hda.corb_wp] = cmd;
	hda_outw(HDA_CORBWP, (u16_t)hda.corb_wp);

	return OK;
}

/* Le a proxima resposta do RIRB (bloqueia com limite de tempo). */
static int hda_get_response(u32_t *resp)
{
	int i;

	for (i = 0; i < HDA_TIMEOUT_LONG; i++) {
		int wp = hda_inw(HDA_RIRBWP) & 0xFF;

		if (wp != hda.rirb_rp) {
			/* Salta directamente para a entrada escrita: e mais
			 * robusto do que incrementar, porque o controlador pode
			 * ter respondido a mais do que um comando. */
			hda.rirb_rp = wp;
			*resp = hda.rirb[wp * 2];
			hda_outw(HDA_RIRBSTS, 0x05);
			return OK;
		}
		hda_pause();
	}
	return EIO;
}

/*
 * Comando imediato (ICOI/ICII/ICIS). A especificacao preve esta via para
 * controladores/codecs em que o anel CORB ainda nao responde; e tambem a
 * forma mais simples de falar com o codec, sem depender dos aneis.
 */
static int hda_immediate(int codec, int nid, u16_t verb, u16_t payload,
	u32_t *resp)
{
	u32_t cmd;
	int i;

	cmd = ((u32_t)codec << 28) | ((u32_t)nid << 20) |
		((u32_t)verb << 8) | ((u32_t)payload & 0xFFFF);

	/* Espera que o bit ICB (busy) fique livre. */
	for (i = 0; i < HDA_TIMEOUT_SHORT; i++) {
		if (!(hda_inw(HDA_ICIS) & 0x01))
			break;
		hda_pause();
	}
	hda_outl(HDA_ICOI, cmd);
	hda_outl(HDA_ICII, 0);

	for (i = 0; i < HDA_TIMEOUT_LONG; i++) {
		u16_t sts = hda_inw(HDA_ICIS);

		if (sts & 0x02) {			/* resposta valida (IRV) */
			if (resp != NULL)
				*resp = hda_inl(HDA_ICII);
			hda_outw(HDA_ICIS, 0x02);
			return OK;
		}
		hda_pause();
	}
	return EIO;
}

/*
 * Constroi e envia um comando HDA.
 * O comando de 32 bits e (codec << 28) | (nid << 20) | (verb << 8) | payload.
 * Os verbos de 16 bits (0x002, 0x200) usam verb <= 0x00F e o payload ocupa os
 * 16 bits baixos, o que cabe na mesma expressao.
 *
 * A via normal e o anel CORB (com a resposta no RIRB); se o controlador nao
 * responder por ai, usa-se o comando imediato.
 */
static int hda_command(int codec, int nid, u16_t verb, u16_t payload,
	u32_t *resp)
{
	u32_t value = 0;

	hda_send_cmd(((u32_t)codec << 28) | ((u32_t)nid << 20) |
		((u32_t)verb << 8) | ((u32_t)payload & 0xFFFF));
	if (hda_get_response(&value) == OK) {
		if (resp != NULL)
			*resp = value;
		return OK;
	}
	/* Fallback: ha controladores que so respondem pelo comando imediato. */
	if (hda_immediate(codec, nid, verb, payload, resp) == OK)
		return OK;
	return EIO;
}

static int hda_get_param(int codec, int nid, u8_t param, u32_t *value)
{
	return hda_command(codec, nid, HDA_VERB_GET_PARAM, param, value);
}

/* Inicializa os aneis CORB/RIRB e arranca-os. */
static int hda_rings_init(void)
{
	u32_t corb_size = HDA_CORB_ENTRIES * (u32_t)sizeof(u32_t);
	u32_t rirb_size = HDA_RIRB_ENTRIES * 2 * (u32_t)sizeof(u32_t);

	hda.corb = alloc_contig(corb_size, AC_ALIGN4K, &hda.corb_phys);
	if (hda.corb == NULL)
		return ENOMEM;
	memset(hda.corb, 0, corb_size);

	hda.rirb = (volatile u32_t *)alloc_contig(rirb_size, AC_ALIGN4K,
		&hda.rirb_phys);
	if (hda.rirb == NULL)
		return ENOMEM;
	memset((void *)hda.rirb, 0, rirb_size);

	hda.corb_wp = 0;
	hda.rirb_rp = 0;
	printf("%s: aneis: CORB phys=%08x RIRB phys=%08x\n", DRIVER_NAME,
		(unsigned)hda.corb_phys, (unsigned)hda.rirb_phys);

	/* Reset da leitura do CORB. */
	hda_outb(HDA_CORBCTL, 0);
	hda_outw(HDA_CORBRP, HDA_RP_RESET);
	if (hda_waitw_bits(HDA_CORBRP, HDA_RP_RESET, HDA_RP_RESET,
		HDA_TIMEOUT_SHORT) != OK)
		return EIO;
	hda_outw(HDA_CORBRP, 0);
	if (hda_waitw_bits(HDA_CORBRP, HDA_RP_RESET, 0, HDA_TIMEOUT_SHORT) != OK)
		return EIO;
	printf("%s: CORBRP resets OK (CORBSIZE=%02x CORBWP=%04x)\n",
		DRIVER_NAME, (unsigned)hda_inb(HDA_CORBSIZE),
		(unsigned)hda_inw(HDA_CORBWP));

	/* Tamanho dos aneis: o registo devolve um CODIGO (0 = 2, 1 = 16,
	 * 2 = 256 entradas) e o controlador so aceita os que suporta. Em vez de
	 * reescrever o registo (arriscado: ha controladores que invalidam o
	 * anel se o valor nao for o esperado), usa-se o valor que ele ja
	 * reporta e indexa-se o anel com esse tamanho.
	 */
	hda.corb_len = (hda_inb(HDA_CORBSIZE) & 0x03) == 0 ? 2 :
		((hda_inb(HDA_CORBSIZE) & 0x03) == 1 ? 16 : 256);
	hda.rirb_len = (hda_inb(HDA_RIRBSIZE) & 0x03) == 0 ? 2 :
		((hda_inb(HDA_RIRBSIZE) & 0x03) == 1 ? 16 : 256);
	printf("%s: tamanhos relatados CORBSIZE=%02x RIRBSIZE=%02x -> %d/%d\n",
		DRIVER_NAME, (unsigned)hda_inb(HDA_CORBSIZE),
		(unsigned)hda_inb(HDA_RIRBSIZE), hda.corb_len, hda.rirb_len);

	/* Escrever o tamanho escolhido (codigo 2 = 256 entradas). Sem esta
	 * escrita o controlador pode ficar com tamanho 0 e nao processa o anel. */
	hda_outb(HDA_CORBSIZE, (u8_t)(hda.corb_len == 2 ? 0 :
		(hda.corb_len == 16 ? 1 : 2)));
	hda_outb(HDA_RIRBSIZE, (u8_t)(hda.rirb_len == 2 ? 0 :
		(hda.rirb_len == 16 ? 1 : 2)));

	hda_outl(HDA_CORBLBASE, hda.corb_phys);
	hda_outl(HDA_CORBUBASE, 0);
	/* Sem escrever CORBWP=0: o reset do CORBRP ja poe os ponteiros a zero e
	 * uma escrita de 0 pode ser interpretada pelo controlador como um
	 * comando (o read pointer avanca e a escrita seguinte, igual, e
	 * ignorada por "anel sem espaco"). O contador do driver (corb_wp)
	 * comeca em 0, logo o primeiro comando vai para a entrada 1. */
	hda_outb(HDA_CORBCTL, HDA_CORBCTL_RUN | 0x02); /* RUN | MEIE */

	/* Reset da escrita do RIRB. */
	hda_outb(HDA_RIRBCTL, 0);
	hda_outw(HDA_RIRBWP, HDA_RP_RESET);
	if (hda_waitw_bits(HDA_RIRBWP, HDA_RP_RESET, HDA_RP_RESET,
		HDA_TIMEOUT_SHORT) != OK) {
		/* Ha controladores que nao mostram o bit; seguir em frente. */
	}
	hda_outw(HDA_RIRBWP, 0);

	hda_outw(HDA_RINTCNT, 1); /* como o Linux: uma interrupcao por resposta */
	hda_outl(HDA_RIRBLBASE, hda.rirb_phys);
	hda_outl(HDA_RIRBUBASE, 0);
	hda_outb(HDA_RIRBSTS, HDA_RIRBCTL_INT | HDA_RIRBCTL_OIC);
	hda_outb(HDA_RIRBCTL, HDA_RIRBCTL_RUN | HDA_RIRBCTL_INT);

	/* Alinhar o leitor do driver com o write pointer atual: respostas que
	 * tenham ficado de comandos anteriores nao se confundem com as novas. */
	hda.rirb_rp = (int)(hda_inw(HDA_RIRBWP) & 0xFF);

	printf("%s: aneis prontos (CORB=%d RIRB=%d entradas) "
		"CORBCTL=%02x RIRBCTL=%02x CORBLBASE=%08x RIRBLBASE=%08x\n",
		DRIVER_NAME, hda.corb_len, hda.rirb_len,
		(unsigned)hda_inb(HDA_CORBCTL), (unsigned)hda_inb(HDA_RIRBCTL),
		(unsigned)hda_inl(HDA_CORBLBASE),
		(unsigned)hda_inl(HDA_RIRBLBASE));

	return OK;
}

/* --------------------- Codecs, widgets e caminho de audio --------------- */

/* Reinicia a funcao de audio do codec (obriga o AFG a auto-enumerar-se). */
static void hda_codec_reset(int addr, int afg)
{
	hda_command(addr, afg, HDA_VERB_FUNCTION_RESET, 0, NULL);
	/* O codec precisa de ~1 ms apos o reset; 20 ms e sobra. */
	hda_pause();
}

/* Devolve o tipo de widget (ou -1) e a capacidade em *cap. */
static int hda_widget_type(int addr, int nid, u32_t *cap)
{
	u32_t value;

	if (hda_get_param(addr, nid, HDA_PAR_AUDIO_WIDGET_CAP, &value) != OK)
		return -1;
	if (cap != NULL)
		*cap = value;
	return (int)((value & HDA_WCAP_TYPE_MASK) >> HDA_WCAP_TYPE_SHIFT);
}

/* Ganho maximo do amp (entrada ou saida) de um widget.
 * O campo de 7 bits do parametro e o ganho a 0 dB (offset), que e o valor que
 * interessa para "desmutar sem atenuar". */
static int hda_amp_max(int addr, int nid, int output)
{
	u32_t value;

	if (hda_get_param(addr, nid,
		output ? HDA_PAR_AMP_OUT_CAP : HDA_PAR_AMP_IN_CAP,
		&value) != OK)
		return 0;
	return (int)(value & HDA_AMP_GAIN_MASK);
}

/*
 * Escreve um amplificador do codec. `output` escolhe o amp de saida;
 * `index` e o indice do amp de entrada (0 no amp de saida).
 *
 * O payload TEM de levar os bits 13:12 (canais esquerdo/direito). Sem eles o
 * codec ignora a escrita e o amp fica no estado de fabrica (em mute): era a
 * causa de nao sair som no computador real, embora o DMA corresse.
 */
static void hda_amp_set(int addr, int nid, int output, int index, int gain,
	int mute)
{
	u16_t payload;

	if (gain < 0)
		gain = 0;
	if (gain > (int)HDA_AMP_GAIN_MASK)
		gain = (int)HDA_AMP_GAIN_MASK;
	payload = (u16_t)((u32_t)gain & HDA_AMP_GAIN_MASK);
	if (mute)
		payload |= HDA_AMP_MUTE;
	payload |= HDA_AMP_SET_CHANNELS;
	if (output)
		payload |= HDA_AMP_SET_OUTPUT;
	else if (index > 0)
		payload |= (u16_t)(((u32_t)index & 0x0F) << HDA_AMP_SET_INDEX_SHIFT);
	hda_command(addr, nid, HDA_VERB_SET_AMP_GAIN_MUTE, payload, NULL);
}

/* Desmuta o amp de saida de um widget (a 0 dB). */
static void hda_amp_unmute(int addr, int nid, int output)
{
	hda_amp_set(addr, nid, output, 0, hda_amp_max(addr, nid, output), 0);
}

/* Desmuta o amp de entrada `index` de um widget (mixers/selectores). */
static void hda_amp_unmute_input(int addr, int nid, int index)
{
	if (index < 0)
		index = 0;
	if (index > HDA_AMP_MAX_INDEX)
		index = HDA_AMP_MAX_INDEX;
	hda_amp_set(addr, nid, 0, index, hda_amp_max(addr, nid, 0), 0);
}

/* Desmuta todos os amps que o widget tiver (entrada 0..3 e saida). */
static void hda_amp_unmute_widget(int addr, int nid)
{
	u32_t cap = 0;
	int index;

	if (hda_widget_type(addr, nid, &cap) < 0)
		return;
	if (cap & HDA_WCAP_OUT_AMP)
		hda_amp_unmute(addr, nid, 1);
	if (cap & HDA_WCAP_IN_AMP) {
		for (index = 0; index < 4; index++)
			hda_amp_unmute_input(addr, nid, index);
	}
}

/* Aplica um nivel de volume 0..100 ao amp de saida do widget. */
static void hda_amp_volume(int addr, int nid, int output, u32_t level)
{
	int max = hda_amp_max(addr, nid, output);
	int gain = (int)((u32_t)max * level / 100);

	hda_amp_set(addr, nid, output, 0, gain, 0);
}

/* Numero de ligacoes de entrada do widget. */
static int hda_conn_count(int addr, int nid)
{
	u32_t value;

	if (hda_get_param(addr, nid, HDA_PAR_CONNLIST_LEN, &value) != OK)
		return 0;
	return (int)(value & 0x7F);
}

/* Entrada N da lista de ligacoes. */
static int hda_conn_entry(int addr, int nid, int index)
{
	u32_t value = 0;

	if (hda_command(addr, nid, HDA_VERB_GET_CONN_LIST, (u16_t)index,
		&value) != OK)
		return -1;
	if (value == 0 || value == 0xFFFFFFFF)
		return -1;
	return (int)(value & 0x7F);
}

/*
 * Procura o caminho do DAC ate ao pin e selecciona as entradas certas nos
 * mixers/selectores pelo caminho (o ALC do EliteDesk tem DAC -> mixer -> pin;
 * o codec do QEMU liga o DAC directamente ao pin).
 */
static int hda_route(int addr, int nid, int target, int depth)
{
	int count, i, entry, type;

	if (depth > 4)
		return ENODEV;
	count = hda_conn_count(addr, nid);
	for (i = 0; i < count; i++) {
		if (hda_conn_entry(addr, nid, i) == target) {
			hda_command(addr, nid, HDA_VERB_SET_CONN_SELECT,
				(u16_t)i, NULL);
			/* Desmutar a entrada escolhida e, se houver, a saida. */
			hda_amp_unmute_input(addr, nid, i);
			hda_amp_unmute(addr, nid, 1);
			return OK;
		}
	}
	for (i = 0; i < count; i++) {
		entry = hda_conn_entry(addr, nid, i);
		if (entry < 0)
			continue;
		type = hda_widget_type(addr, entry, NULL);
		if (type != HDA_WIDGET_MIXER && type != HDA_WIDGET_SELECTOR)
			continue;
		if (hda_route(addr, entry, target, depth + 1) != OK)
			continue;
		hda_command(addr, nid, HDA_VERB_SET_CONN_SELECT, (u16_t)i,
			NULL);
		/* desmutar o mixer/selector pelo caminho (entrada e saida) */
		hda_amp_unmute_input(addr, nid, i);
		hda_amp_unmute(addr, nid, 1);
		hda_amp_unmute_widget(addr, entry);
		return OK;
	}
	return ENODEV;
}

/* Pontuacao de um pin complex como saida (quanto maior, melhor). */
static int hda_pin_score(int addr, int nid)
{
	u32_t pincap = 0, cfg = 0;
	int device;

	if (hda_get_param(addr, nid, HDA_PAR_PIN_CAP, &pincap) != OK)
		return -1;
	if (!(pincap & HDA_PINCAP_OUTPUT))
		return -1;
	if (hda_command(addr, nid, HDA_VERB_GET_CONFIG_DEFAULT, 0, &cfg) != OK)
		return 0;
	device = (int)((cfg & HDA_DEFCFG_DEVICE_MASK) >>
		HDA_DEFCFG_DEVICE_SHIFT);
	switch (device) {
	case HDA_DEFCFG_SPEAKER:
		return 4;
	case HDA_DEFCFG_HP_OUT:
		return 3;
	case HDA_DEFCFG_LINE_OUT:
		return 2;
	case HDA_DEFCFG_AUX:
		return 1;
	default:
		return 0;
	}
}
/* ------------------------- Enumeracao de codecs -------------------------- */

static const char *hda_name = "HDA controller";

/* Enumera um codec: AFG, converter de saida e pin de saida. */
static int hda_probe_codec(int addr)
{
	hda_codec_t *codec;
	u32_t vendor = 0, rev = 0, nodes = 0, cap = 0, streams = 0;
	int start, count, i, nid, type, score;

	if (hda.ncodecs >= HDA_MAX_CODECS)
		return ENOSPC;
	if (hda_get_param(addr, HDA_NID_ROOT, HDA_PAR_VENDOR_ID, &vendor) != OK) {
		printf("%s: codec %d sem resposta (CORBWP=%04x CORBRP=%04x "
			"RIRBWP=%04x CORBSTS=%02x RIRBSTS=%02x "
			"rirb[0..3]=%08x,%08x,%08x,%08x)\n",
			DRIVER_NAME, addr,
			(unsigned)hda_inw(HDA_CORBWP),
			(unsigned)hda_inw(HDA_CORBRP),
			(unsigned)hda_inw(HDA_RIRBWP),
			(unsigned)hda_inb(HDA_CORBSTS),
			(unsigned)hda_inb(HDA_RIRBSTS),
			(unsigned)hda.rirb[0], (unsigned)hda.rirb[1],
			(unsigned)hda.rirb[2], (unsigned)hda.rirb[3]);
		return ENOENT;
	}
	if (vendor == 0 || vendor == 0xFFFFFFFF)
		return ENOENT;

	codec = &hda.codec[hda.ncodecs];
	memset(codec, 0, sizeof(*codec));
	codec->address = (u8_t)addr;
	codec->vendor_id = (u16_t)(vendor >> 16);
	codec->device_id = (u16_t)(vendor & 0xFFFF);
	if (hda_get_param(addr, HDA_NID_ROOT, HDA_PAR_REVISION_ID, &rev) == OK) {
		codec->major = (u8_t)((rev >> 20) & 0x0F);
		codec->minor = (u8_t)((rev >> 16) & 0x0F);
	}

	/* O Audio Function Group e o primeiro sub-no do root. */
	if (hda_get_param(addr, HDA_NID_ROOT, HDA_PAR_SUBNODE_COUNT, &nodes) != OK)
		return ENOENT;
	start = (int)((nodes >> 16) & 0xFF);
	count = (int)(nodes & 0xFF);
	if (count == 0)
		return ENOENT;
	codec->afg_nid = (u8_t)start;

	/* Reset + D0 no AFG: garante que o codec esta num estado conhecido. */
	hda_codec_reset(addr, codec->afg_nid);
	hda_command(addr, codec->afg_nid, HDA_VERB_SET_POWER_STATE, 0, NULL);

	if (hda_get_param(addr, codec->afg_nid, HDA_PAR_SUBNODE_COUNT, &nodes)
		!= OK)
		return ENOENT;
	start = (int)((nodes >> 16) & 0xFF);
	count = (int)(nodes & 0xFF);

	/* Taxas de amostragem que o Audio Function Group anuncia (0x0A). */
	if (hda_get_param(addr, codec->afg_nid, HDA_PAR_PCM, &streams) == OK)
		codec->pcm_rates = streams;

	score = -1;
	for (i = 0; i < count; i++) {
		nid = start + i;
		type = hda_widget_type(addr, nid, &cap);
		if (type < 0)
			continue;
		if (type == HDA_WIDGET_OUTPUT && !codec->dac_ok) {
			/* So serve se suportar PCM (bit 0 de Stream Formats). */
			if (hda_get_param(addr, nid, HDA_PAR_STREAM, &streams) == OK &&
				!(streams & 0x01))
				continue;
			codec->dac_nid = (u8_t)nid;
			codec->dac_amp_cap = (u8_t)hda_amp_max(addr, nid, 1);
			codec->dac_ok = 1;
		} else if (type == HDA_WIDGET_PIN) {
			int pin_score = hda_pin_score(addr, nid);

			/* Guarda TODOS os pins de saida: o altifalante de um
			 * portatil/desktop pode estar num pin diferente do
			 * "melhor" pela config default. */
			if (pin_score >= 0 && codec->npins < HDA_MAX_PINS)
				codec->pins[codec->npins++] = (u8_t)nid;
			if (pin_score > score) {
				score = pin_score;
				codec->pin_nid = (u8_t)nid;
				codec->pin_amp_cap =
					(u8_t)hda_amp_max(addr, nid, 1);
				codec->pin_ok = 1;
			}
		}
	}
	if (score < 0)
		codec->pin_ok = 0;

	printf("%s: codec %d (%04x/%04x rev %d.%d): AFG %d, DAC %d, pins de "
		"saida %d (principal %d), amp DAC %d pin %d\n",
		DRIVER_NAME, addr, codec->vendor_id, codec->device_id,
		codec->major, codec->minor, codec->afg_nid, codec->dac_nid,
		codec->npins, codec->pin_nid, codec->dac_amp_cap,
		codec->pin_amp_cap);

	hda.ncodecs++;
	return OK;
}

/*
 * Passa por todos os widgets do Audio Function Group e desmuta todos os amps
 * que existirem. Nos codecs reais (Realtek/IDT/Conexant) os amps de entrada
 * dos mixers e os amps dos pins vem EM MUTE de fabrica: sem esta passagem nao
 * se ouve nada, mesmo com o DMA a correr.
 */
static void hda_unmute_everything(int addr, int afg)
{
	u32_t nodes = 0, cap = 0, pincap = 0;
	int start, count, i, nid, type;

	if (hda_get_param(addr, afg, HDA_PAR_SUBNODE_COUNT, &nodes) != OK)
		return;
	start = (int)((nodes >> 16) & 0xFF);
	count = (int)(nodes & 0xFF);
	if (count > 64)
		count = 64;
	for (i = 0; i < count; i++) {
		nid = start + i;
		type = hda_widget_type(addr, nid, &cap);
		if (type < 0)
			continue;
		/* D0 em tudo o que participa no caminho de som. */
		if (type == HDA_WIDGET_OUTPUT || type == HDA_WIDGET_MIXER ||
			type == HDA_WIDGET_SELECTOR || type == HDA_WIDGET_PIN)
			hda_command(addr, nid, HDA_VERB_SET_POWER_STATE, 0, NULL);
		hda_amp_unmute_widget(addr, nid);
		if (type == HDA_WIDGET_PIN) {
			pincap = 0;
			(void)hda_get_param(addr, nid, HDA_PAR_PIN_CAP, &pincap);
			/* EAPD so faz sentido em pins de saida (amplificador
			 * externo do altifalante). */
			if (pincap & HDA_PINCAP_OUTPUT)
				hda_command(addr, nid, HDA_VERB_SET_EAPD_BTL,
					HDA_EAPD_ENABLE, NULL);
		}
	}
}

/*
 * Liga o codec de saida: DAC em D0 e sem mute, todos os amps desmutados e
 * TODOS os pins de saida ligados e ligados ao DAC (o pin onde esta o
 * altifalante nem sempre e o "melhor" pin, e num PC com colunas na ficha
 * traseira e ausencia de auto-mute e preciso accionar os dois).
 */
static int hda_setup_output(hda_codec_t *codec)
{
	int addr = codec->address;
	u32_t pincap = 0;
	u16_t pinctl;
	int index, driven = 0;

	if (!codec->dac_ok)
		return ENODEV;

	hda_command(addr, codec->dac_nid, HDA_VERB_SET_POWER_STATE, 0, NULL);
	hda_amp_unmute(addr, codec->dac_nid, 1);
	hda_amp_unmute_input(addr, codec->dac_nid, 0);

	/* Amps de todo o codec a 0 dB (mixers/selectors/pins incluidos). */
	hda_unmute_everything(addr, codec->afg_nid);

	for (index = 0; index < codec->npins; index++) {
		int pin = codec->pins[index];

		pincap = 0;
		(void)hda_get_param(addr, pin, HDA_PAR_PIN_CAP, &pincap);
		pinctl = HDA_PINCTL_OUT_EN;
		if (pincap & HDA_PINCAP_HEADPHONE)
			pinctl |= HDA_PINCTL_HP_EN;
		hda_command(addr, pin, HDA_VERB_SET_POWER_STATE, 0, NULL);
		hda_command(addr, pin, HDA_VERB_SET_PIN_WIDGET_CTL, pinctl,
			NULL);
		hda_command(addr, pin, HDA_VERB_SET_EAPD_BTL, HDA_EAPD_ENABLE,
			NULL);
		hda_amp_unmute(addr, pin, 1);
		hda_amp_unmute_input(addr, pin, 0);
		if (hda_route(addr, pin, codec->dac_nid, 0) != OK) {
			printf("%s: codec %d: pin %d sem caminho para o DAC %d\n",
				DRIVER_NAME, addr, pin, codec->dac_nid);
			continue;
		}
		driven++;
		printf("%s: codec %d: pin %d ligado ao DAC %d (saida %d)\n",
			DRIVER_NAME, addr, pin, codec->dac_nid, driven);
	}
	if (driven == 0 && codec->pin_ok) {
		/* Ultimo recurso: o pin "principal" sem rota explicita (o codec
		 * pode usar o caminho por omissao). */
		hda_command(addr, codec->pin_nid, HDA_VERB_SET_PIN_WIDGET_CTL,
			HDA_PINCTL_OUT_EN, NULL);
		hda_amp_unmute(addr, codec->pin_nid, 1);
		printf("%s: codec %d: pin %d em modo directo (sem rota)\n",
			DRIVER_NAME, addr, codec->pin_nid);
	}
	return driven > 0 ? OK : ENODEV;
}

/*
 * Reafirma o caminho de som (energia, pin, EAPD e amps) sem refazer a busca de
 * rotas. Chamado sempre que um stream arranca: ha codecs que voltam ao estado
 * de fabrica (amps em mute) quando o stream para e arranca outra vez.
 */
static void hda_reassert_output(hda_codec_t *codec)
{
	int addr = codec->address;
	int index;

	if (!codec->dac_ok)
		return;
	hda_command(addr, codec->dac_nid, HDA_VERB_SET_POWER_STATE, 0, NULL);
	hda_amp_unmute(addr, codec->dac_nid, 1);
	for (index = 0; index < codec->npins; index++) {
		int pin = codec->pins[index];
		u32_t pincap = 0;
		u16_t pinctl = HDA_PINCTL_OUT_EN;

		(void)hda_get_param(addr, pin, HDA_PAR_PIN_CAP, &pincap);
		if (pincap & HDA_PINCAP_HEADPHONE)
			pinctl |= HDA_PINCTL_HP_EN;
		hda_command(addr, pin, HDA_VERB_SET_POWER_STATE, 0, NULL);
		hda_command(addr, pin, HDA_VERB_SET_PIN_WIDGET_CTL, pinctl,
			NULL);
		hda_command(addr, pin, HDA_VERB_SET_EAPD_BTL, HDA_EAPD_ENABLE,
			NULL);
		hda_amp_unmute(addr, pin, 1);
		hda_amp_unmute_input(addr, pin, 0);
	}
}

/* --------------------------- Deteccao PCI -------------------------------- */

/*
 * Mapa do BAR0 -- o pedido e' montado aqui, sem vm_map_phys() da libsys.
 *
 * A libsys do destdir desta linha de montagem foi compilada com os headers da
 * ABI PAE (phys_bytes = uint64_t): a mensagem que vm_map_phys() envia poe o
 * comprimento em phys 12 e deixa o byte 8 a zero, enquanto o kernel/VM
 * non-PAE leem `len` em phys 8. O VM recebe len=0, responde EINVAL e
 * vm_map_phys() devolve MAP_FAILED -- mesmo com o range autorizado. Medido no
 * QEMU (q35 + ich9-intel-hda): vm_map_phys = 0xffffffff e o MESMO pedido por
 * _taskcall, com os headers desta compilacao, = OK com vaddr 0xefbfb000.
 * sys_privquery_mem() da mesma libsys tem o mesmo defeito (passa phys_bytes
 * de 8 bytes), pelo que tambem nao e' usado: quem autoriza o range e' o
 * servico `pci`, ao reservar o dispositivo (pci_reserve).
 */
static void *hda_map_bar(phys_bytes phys, size_t size, int *call_result)
{
	message m;
	int r;

	memset(&m, 0, sizeof(m));
	m.m_lsys_vm_map_phys.ep = SELF;
	m.m_lsys_vm_map_phys.phaddr = phys;
	m.m_lsys_vm_map_phys.len = size;
	r = _taskcall(VM_PROC_NR, VM_MAP_PHYS, &m);
	if (call_result != NULL)
		*call_result = r;
	if (r != OK)
		return MAP_FAILED;
	return (void *)m.m_lsys_vm_map_phys.reply;
}

static int hda_is_known(u16_t v_id, u16_t d_id, const char **name)
{
	int i;

	for (i = 0; hda_ids[i].name != NULL; i++) {
		if (hda_ids[i].vendor == v_id && hda_ids[i].device == d_id) {
			if (name != NULL)
				*name = hda_ids[i].name;
			return 1;
		}
	}
	return 0;
}

static int hda_detect(int *devind_out)
{
	int devind;
	u32_t device;
	u16_t v_id = 0, d_id = 0;
	int found = 0;
	const char *name = NULL;

	pci_init();
	device = pci_first_dev(&devind, &v_id, &d_id);
	while (device > 0) {
		if (hda_is_known(v_id, d_id, &name)) {
			found = 1;
			break;
		}
		/* Alternativa: classe de multimedia audio / HDA (0x0403). */
		if (pci_attr_r8(devind, PCI_BCR) == 0x04 &&
			pci_attr_r8(devind, PCI_SCR) == 0x03) {
			name = "Generic HDA controller";
			found = 1;
			break;
		}
		device = pci_next_dev(&devind, &v_id, &d_id);
	}
	if (!found)
		return ENOENT;

	/* Igual ao ahci: o servico pci autoriza BARs e IRQ ao reservar. */
	printf("%s: pci_reserve(devind=%d)\n", DRIVER_NAME, devind);
	pci_reserve(devind);
	printf("%s: pci_reserve concluido\n", DRIVER_NAME);

	hda.devind = devind;
	hda.v_id = v_id;
	hda.d_id = d_id;
	hda.irq = (char)pci_attr_r8(devind, PCI_ILR);
	if (name != NULL)
		hda_name = name;
	*devind_out = devind;
	return OK;
}
/* --------------------------- Formato e stream ---------------------------- */

/* Formato de stream/converter (SDFMT): canais, bits e divisor de ritmo. */
static u16_t hda_stream_format(u32_t rate, u32_t bits, u32_t channels)
{
	u16_t fmt;
	int bits_code, div;

	switch (bits) {
	case 8:		bits_code = HDA_FMT_8;	break;
	case 20:	bits_code = HDA_FMT_20;	break;
	case 24:	bits_code = HDA_FMT_24;	break;
	case 32:	bits_code = HDA_FMT_32;	break;
	default:	bits_code = HDA_FMT_16;	break;
	}
	switch (rate) {
	case 44100:	div = 1;	break;	/* 44.1 kHz */
	case 24000:	div = 2;	break;	/* 48/2 */
	case 22050:	div = 3;	break;	/* 44.1/2 */
	case 12000:	div = 4;	break;	/* 48/4 */
	case 11025:	div = 5;	break;	/* 44.1/4 */
	default:	div = 0;	break;	/* 48 kHz */
	}
	if (channels < 1)
		channels = 1;
	if (channels > 8)
		channels = 8;

	fmt = (u16_t)((channels - 1) & 0x0F);
	fmt |= (u16_t)((bits_code & 0x07) << 8);
	fmt |= (u16_t)((div & 0x07) << 12);
	return fmt;
}

/* Reset de um stream descriptor: SRST 1 -> 0, como manda a especificacao. */
static void hda_sd_reset(u32_t off)
{
	hda_outl(off + HDA_SD_CTL, hda_inl(off + HDA_SD_CTL) & ~HDA_SDCTL_RUN);
	hda_outl(off + HDA_SD_CTL, hda_inl(off + HDA_SD_CTL) | HDA_SDCTL_SRST);
	hda_wait_bits(off + HDA_SD_CTL, HDA_SDCTL_SRST, HDA_SDCTL_SRST,
		HDA_TIMEOUT_SHORT);
	hda_outl(off + HDA_SD_CTL, hda_inl(off + HDA_SD_CTL) & ~HDA_SDCTL_SRST);
	hda_wait_bits(off + HDA_SD_CTL, HDA_SDCTL_SRST, 0, HDA_TIMEOUT_SHORT);
	hda_outb(off + HDA_SD_STS, HDA_SDSTS_CLEAR);
}

/* -------------------------- Interface drv_* ------------------------------ */

int drv_init(void)
{
	int i;

	/* O log do arranque tem de aparecer logo: cada printf e seguido de
	 * fflush (o stdout do servico pode estar bufferizado). */
	printf("%s: drv_init\n", DRIVER_NAME);

	drv.DriverName = DRIVER_NAME;
	drv.NrOfSubDevices = 3;
	drv.NrOfSpecialFiles = 2;

	for (i = 0; i < drv.NrOfSubDevices; i++) {
		sub_dev[i].readable = 0;
		sub_dev[i].writable = 0;
		sub_dev[i].DmaSize = 0;
		sub_dev[i].NrOfDmaFragments = 1;
		sub_dev[i].MinFragmentSize = 0;
		sub_dev[i].NrOfExtraBuffers = 0;
	}

	/* Reproducao: 64 KiB em 2 fragmentos, 4 buffers extra. */
	sub_dev[HDAC_PLAY].readable = 0;
	sub_dev[HDAC_PLAY].writable = 1;
	sub_dev[HDAC_PLAY].DmaSize = 64 * 1024;
	sub_dev[HDAC_PLAY].NrOfDmaFragments = 2;
	sub_dev[HDAC_PLAY].MinFragmentSize = 1024;
	sub_dev[HDAC_PLAY].NrOfExtraBuffers = 4;

	/* Captura e misturador: declarados, sem DMA nesta versao. */
	sub_dev[HDAC_CAPTURE].readable = 0;
	sub_dev[HDAC_CAPTURE].writable = 0;
	sub_dev[HDAC_MIXER].readable = 0;
	sub_dev[HDAC_MIXER].writable = 0;

	/* /dev/audio (minor 0): escrita + ioctl no canal de reproducao. */
	special_file[0].minor_dev_nr = 0;
	special_file[0].write_chan = HDAC_PLAY;
	special_file[0].read_chan = NO_CHANNEL;
	special_file[0].io_ctl = HDAC_PLAY;

	/* /dev/mixer (minor 1): so ioctl. */
	special_file[1].minor_dev_nr = 1;
	special_file[1].write_chan = NO_CHANNEL;
	special_file[1].read_chan = NO_CHANNEL;
	special_file[1].io_ctl = HDAC_MIXER;

	for (i = 0; i < drv.NrOfSubDevices; i++) {
		aud_conf[i].stereo = HDAC_DEFAULT_STEREO;
		aud_conf[i].sample_rate = HDAC_DEFAULT_RATE;
		aud_conf[i].nr_of_bits = HDAC_DEFAULT_BITS;
		aud_conf[i].sign = 1;
		aud_conf[i].busy = 0;
		aud_conf[i].volume = 100;
		aud_conf[i].fragment_size = sub_dev[i].DmaSize /
			(sub_dev[i].NrOfDmaFragments > 0 ?
			 sub_dev[i].NrOfDmaFragments : 1);
	}
	return OK;
}

int drv_init_hw(void)
{
	int r, i, addr;
	u32_t base = 0, size = 0;
	int ioflag = 0;
	u16_t cr;
	u16_t stats = 0;
	int out_setup = EINVAL;

	printf("%s: drv_init_hw (procura PCI)\n", DRIVER_NAME);
	hda_status("a procurar controlador HDA no PCI");
	if (hda_detect(&r) != OK) {
		printf("%s: nenhum controlador HDA no barramento PCI\n",
			DRIVER_NAME);
		hda_status("ERRO: nenhum controlador HDA no PCI "
			"(nem id conhecido, nem classe 04/03)");
		return EIO;
	}
	if (pci_get_bar(r, PCI_BAR, &base, &size, &ioflag) != OK || ioflag) {
		printf("%s: BAR0 invalido\n", DRIVER_NAME);
		hda_status("ERRO: controlador %04x:%04x sem BAR0 de memoria",
			hda.v_id, hda.d_id);
		return EIO;
	}
	if (size == 0)
		size = 0x4000;
	hda.phys = base;
	hda.size = size;
	printf("%s: ABI phys_bytes=%d bytes, minix_mem_range=%d bytes\n",
		DRIVER_NAME, (int)sizeof(phys_bytes),
		(int)sizeof(struct minix_mem_range));
	printf("%s: BAR0 achado, a autorizar e mapear\n", DRIVER_NAME);
	/*
	 * Mapear o BAR0 (hda_map_bar, ver o comentario da funcao: a mensagem e'
	 * montada aqui porque a libsys do destdir tem a ABI PAE e o
	 * vm_map_phys() dela manda len=0 ao VM).
	 *
	 * Quem autoriza o range e' o servico `pci`, ao reservar o dispositivo
	 * (pci_reserve, feito em hda_detect). Se o VM recusar mesmo assim,
	 * autoriza-se o range no proprio endpoint (SYS_PRIV_ADD_MEM) e repete-se
	 * o pedido -- e' o que os outros drivers fazem quando o ACL do `pci` nao
	 * cobre o dispositivo.
	 *
	 * Os valores vao para /var/run/girotron-hdaudio.status: sem console, e'
	 * esta linha que diz em que passo o mapeamento parou.
	 */
	{
		struct minix_mem_range mr;
		int map_r = -1, add_rc = -1, add_tried = 0;
		unsigned long first = 0;

		mr.mr_base = (phys_bytes)base;
		mr.mr_limit = (phys_bytes)base + (phys_bytes)size - 1;
		hda.base = hda_map_bar((phys_bytes)base, (size_t)size, &map_r);
		first = (unsigned long)hda.base;
		if (hda.base == MAP_FAILED || hda.base == NULL) {
			add_tried = 1;
			add_rc = sys_privctl(SELF, SYS_PRIV_ADD_MEM, &mr);
			hda.base = hda_map_bar((phys_bytes)base, (size_t)size,
				&map_r);
		}
		printf("%s: BAR0 %08x/%u (io=%d): 1.a=%08x final=%08x "
			"(vm_r=%d, add_mem=%d/%d)\n", DRIVER_NAME,
			(unsigned)base, (unsigned)size, ioflag, (unsigned)first,
			(unsigned)(unsigned long)hda.base, map_r, add_tried,
			add_rc);
		if (hda.base == MAP_FAILED || hda.base == NULL) {
			hda_status("ERRO: BAR0 %08x (%u bytes) nao mapeado: "
				"1.a=%08x vm_r=%d add_mem=%d/%d",
				(unsigned)base, (unsigned)size, (unsigned)first,
				map_r, add_tried, add_rc);
		}
	}
	if (hda.base == MAP_FAILED || hda.base == NULL) {
		printf("%s: mapa do BAR0 falhou (ret=%08x, erro %d)\n",
			DRIVER_NAME, (unsigned)(unsigned long)hda.base, errno);
		return EIO;
	}

	printf("%s: map=%08x pronto; sonda MMIO\n", DRIVER_NAME,
		(unsigned)(unsigned long)hda.base);

	/* Bus mastering + espaco de memoria no comando PCI. */
	cr = pci_attr_r16(r, PCI_CR);
	pci_attr_w16(r, PCI_CR, (u16_t)(cr | PCI_CR_MAST_EN | PCI_CR_MEM_EN));
	printf("%s: PCI CR=%04x (bus master ligado)\n", DRIVER_NAME,
		(unsigned)cr);

	printf("%s: GCAP=%04x\n", DRIVER_NAME, (unsigned)hda_inw(HDA_GCAP));

	/* Reset do controlador. */
	hda_outl(HDA_GCTL, 0);
	printf("%s: GCTL=0 escrito; a atrasar\n", DRIVER_NAME);
	hda_pause();
	printf("%s: atraso feito; a escrever CRST\n", DRIVER_NAME);
	hda_outl(HDA_GCTL, HDA_GCTL_CRST);
	printf("%s: CRST escrito; GCTL=%08x\n", DRIVER_NAME,
		(unsigned)hda_inl(HDA_GCTL));
	if (hda_wait_bits(HDA_GCTL, HDA_GCTL_CRST, HDA_GCTL_CRST,
		HDA_TIMEOUT_LONG) != OK) {
		printf("%s: timeout no reset do controlador\n", DRIVER_NAME);
		hda_status("ERRO: reset do controlador falhou "
			"(GCTL=%08x, CRST nunca fixou)",
			(unsigned)hda_inl(HDA_GCTL));
		return EIO;
	}
	hda_pause();

	hda.gcap = hda_inw(HDA_GCAP);
	hda.nsdo = (int)((hda.gcap & HDA_GCAP_NSDO_MASK) >>
		HDA_GCAP_NSDO_SHIFT);
	hda.nsdi = (int)((hda.gcap & HDA_GCAP_NSDI_MASK) >>
		HDA_GCAP_NSDI_SHIFT);
	printf("%s: %s (%04x/%04x) rev %02x, BAR %08x (%u bytes), "
		"GCAP %04x (SDO=%d SDI=%d)\n", DRIVER_NAME, hda_name,
		hda.v_id, hda.d_id, (unsigned)pci_attr_r8(r, PCI_REV),
		(unsigned)base, (unsigned)size, (unsigned)hda.gcap,
		hda.nsdo, hda.nsdi);

	if (hda.nsdo == 0) {
		printf("%s: o controlador nao tem streams de saida\n",
			DRIVER_NAME);
		hda_status("ERRO: controlador %04x:%04x sem streams de saida "
			"(GCAP=%04x)", hda.v_id, hda.d_id,
			(unsigned)hda.gcap);
		return EIO;
	}

	/* Sem interrupcoes durante a inicializacao, mas ler primeiro os codecs
	 * presentes (STATESTS e write-1-to-clear: limpar antes de ler apagava
	 * a deteccao feita pelo reset e nenhum codec era sondado). */
	{
		u16_t present;

		/* Controlador ligado: GIE + CIE (o framework trata depois das IRQ
		 * dos streams; o CIE e o que o controlador usa para o CORB/RIRB). */
		hda_outl(HDA_INTCTL, HDA_INT_GIE | HDA_INT_CIE);
		printf("%s: INTCTL=%08x INTSTS=%08x\n", DRIVER_NAME,
			(unsigned)hda_inl(HDA_INTCTL),
			(unsigned)hda_inl(HDA_INTSTS));
		present = hda_inw(HDA_STATESTS);
		stats = present;
		printf("%s: STATESTS=%04x (codecs presentes)\n", DRIVER_NAME,
			(unsigned)present);
		hda_outw(HDA_STATESTS, 0xFFFF);

		if (hda_rings_init() != OK) {
			printf("%s: CORB/RIRB nao arrancaram\n", DRIVER_NAME);
			return EIO;
		}

		for (addr = 0; addr < HDA_MAX_CODECS; addr++) {
			if (present & (1U << addr))
				hda_probe_codec(addr);
		}
		if (hda.ncodecs == 0) {
			/* Alguns controladores nao reportam STATESTS antes do 1o
			 * comando: sondar todos os enderecos possiveis. */
			for (addr = 0; addr < 8; addr++)
				hda_probe_codec(addr);
		}
	}
	if (hda.ncodecs == 0) {
		printf("%s: nenhum codec respondeu no barramento HDA\n",
			DRIVER_NAME);
		hda_status("ERRO: controlador %04x:%04x sem codec HDA a "
			"responder (STATESTS=%04x, GCAP=%04x)",
			hda.v_id, hda.d_id, (unsigned)stats,
			(unsigned)hda.gcap);
		return EIO;
	}

	hda.play_codec = -1;
	for (i = 0; i < hda.ncodecs; i++) {
		if (hda.codec[i].dac_ok && hda.codec[i].pin_ok) {
			hda.play_codec = i;
			break;
		}
	}
	if (hda.play_codec < 0) {
		for (i = 0; i < hda.ncodecs; i++) {
			if (hda.codec[i].dac_ok) {
				hda.play_codec = i;
				break;
			}
		}
	}
	if (hda.play_codec < 0) {
		printf("%s: nenhum converter de saida utilizavel\n",
			DRIVER_NAME);
		hda_status("ERRO: %d codec(s) mas nenhum converter de saida "
			"utilizavel (codec 0: %04x:%04x dac_ok=%d pin_ok=%d)",
			hda.ncodecs, hda.codec[0].vendor_id,
			hda.codec[0].device_id, hda.codec[0].dac_ok,
			hda.codec[0].pin_ok);
		return EIO;
	}

	hda.bdl = alloc_contig(HDA_BDL_ENTRIES * 16, AC_ALIGN4K, &hda.bdl_phys);
	if (hda.bdl == NULL) {
		printf("%s: sem memoria para a BDL\n", DRIVER_NAME);
		hda_status("ERRO: sem memoria contigua para a BDL "
			"(%d entradas)", HDA_BDL_ENTRIES);
		return ENOMEM;
	}
	memset(hda.bdl, 0, HDA_BDL_ENTRIES * 16);
	hda.sd_index = 0;
	hda.sd_tag = 1;
	hda.running = 0;
	hda.lvi = 0;
	hda.irq_count = 0;

	/*
	 * A inicializacao do caminho de saida (amp do DAC, mudo, EAPD do pin,
	 * routing) pode falhar de forma silenciosa: o codec responde e tem
	 * converters, mas o pin nunca fica ligado ao DAC. Nesse caso o driver
	 * "arranca" e nao se ouve nada -- exatamente o sintoma relatado no HP
	 * (codec Realtek). Guardar o resultado no ficheiro de estado e' o que
	 * permite distinguir os dois casos sem console.
	 */
	{
		int out_rc = hda_setup_output(&hda.codec[hda.play_codec]);
		out_setup = out_rc;
	}

	for (i = 0; i < drv.NrOfSubDevices; i++) {
		aud_conf[i].busy = 0;
		aud_conf[i].fragment_size = sub_dev[i].DmaSize /
			(sub_dev[i].NrOfDmaFragments > 0 ?
			 sub_dev[i].NrOfDmaFragments : 1);
	}

	printf("%s: codec %d (%04x/%04x rev %d.%d) DAC nid %d, pin nid %d, "
		"stream %d tag %d -- /dev/audio pronto\n", DRIVER_NAME,
		hda.codec[hda.play_codec].address,
		hda.codec[hda.play_codec].vendor_id,
		hda.codec[hda.play_codec].device_id,
		hda.codec[hda.play_codec].major,
		hda.codec[hda.play_codec].minor,
		hda.codec[hda.play_codec].dac_nid,
		hda.codec[hda.play_codec].pin_nid,
		hda.sd_index, hda.sd_tag);
	if (out_setup == OK) {
		hda_status("ativo: %04x:%04x codec %04x:%04x dac nid %d "
			"pin nid %d stream %d tag %d (GCAP=%04x SDO=%d)",
			hda.v_id, hda.d_id,
			hda.codec[hda.play_codec].vendor_id,
			hda.codec[hda.play_codec].device_id,
			hda.codec[hda.play_codec].dac_nid,
			hda.codec[hda.play_codec].pin_nid,
			hda.sd_index, hda.sd_tag, (unsigned)hda.gcap,
			hda.nsdo);
	} else {
		hda_status("PARCIAL: %04x:%04x codec %04x:%04x com dac nid "
			"%d e pin nid %d, mas o caminho de saida falhou (%d) "
			"-- o /dev/audio existe e nao sai som",
			hda.v_id, hda.d_id,
			hda.codec[hda.play_codec].vendor_id,
			hda.codec[hda.play_codec].device_id,
			hda.codec[hda.play_codec].dac_nid,
			hda.codec[hda.play_codec].pin_nid, out_setup);
	}
	return OK;
}

int drv_reset(void)
{
	return OK;
}

/*
 * O framework de audio aloca o buffer continuo (alloc_contig) e chama-nos com
 * o endereco fisico. Aqui montamos a Buffer Descriptor List do stream.
 */
int drv_set_dma(u32_t dma, u32_t length, int chan)
{
	u32_t off, frag, i, remaining;

	if (chan != HDAC_PLAY)
		return EINVAL;
	frag = aud_conf[HDAC_PLAY].fragment_size;
	if (frag == 0 || length == 0)
		return EINVAL;

	remaining = length / frag;
	if (remaining == 0)
		remaining = 1;
	if (remaining > HDA_BDL_ENTRIES)
		remaining = HDA_BDL_ENTRIES;

	off = hda_sd_off(hda.sd_index);
	for (i = 0; i < remaining; i++) {
		u32_t addr = dma + i * frag;
		u32_t len = (i == remaining - 1) ?
			(length - (remaining - 1) * frag) : frag;

		hda.bdl[i * 4 + 0] = addr;
		hda.bdl[i * 4 + 1] = 0;
		hda.bdl[i * 4 + 2] = len;
		hda.bdl[i * 4 + 3] = (i == remaining - 1) ? 1 : 0;
	}
	hda.lvi = remaining;
	hda.buf_phys = dma;
	hda.buf_size = length;

	hda_outl(off + HDA_SD_CBL, length);
	hda_outw(off + HDA_SD_LVI, (u16_t)(remaining - 1));
	hda_outl(off + HDA_SD_BDLPL, hda.bdl_phys);
	hda_outl(off + HDA_SD_BDLPU, 0);

	return OK;
}

int drv_start(int dev, int UNUSED(DmaMode))
{
	hda_codec_t *codec;
	u32_t off;
	u16_t fmt;
	int addr;

	if (dev != HDAC_PLAY)
		return EINVAL;
	if (hda.play_codec < 0)
		return EIO;

	codec = &hda.codec[hda.play_codec];
	addr = codec->address;
	fmt = hda_stream_format(aud_conf[HDAC_PLAY].sample_rate,
		aud_conf[HDAC_PLAY].nr_of_bits,
		aud_conf[HDAC_PLAY].stereo ? 2 : 1);
	off = hda_sd_off(hda.sd_index);

	/*
	 * Converter amarrado ao stream tag e ao formato. O verbo de formato do
	 * converter e o 0x200 (16 bits); o 0x2 nao existe na forma de 16 bits e o
	 * 0x200 tambem nao e um verbo valido -- ficava so o 0x200 aplicado ao
	 * converter, que o codec ignorava e que, com o tag errado, deixava o DAC
	 * "a ouvrir" um stream que nao existe.
	 */
	hda_command(addr, codec->dac_nid, HDA_VERB_SET_STREAM_FORMAT, fmt, NULL);
	hda_command(addr, codec->dac_nid, HDA_VERB_SET_CHAN_STREAM_ID,
		(u16_t)(hda.sd_tag << 4), NULL);

	/* Reafirmar o caminho de som: alguns codecs voltam aos amps em mute
	 * quando o stream arranca ou depois de um reset de energia. */
	hda_reassert_output(codec);

	hda_outw(off + HDA_SD_FMT, fmt);

	/* Interrupcao deste stream + interrupcao global do controlador. */
	hda_outl(HDA_INTCTL, hda_inl(HDA_INTCTL) | HDA_INT_GIE |
		HDA_INT_SIS(hda.sd_index));

	hda_outl(off + HDA_SD_CTL,
		((u32_t)hda.sd_tag << HDA_SDCTL_TAG_SHIFT) |
		HDA_SDCTL_IOCE | HDA_SDCTL_RUN);

	/*
	 * Diagnostico: o LPIB (posicao de leitura da DMA) tem de avancar. Se
	 * ficar parado, o controlador nao esta a consumir o buffer -- e o que
	 * acontece quando o stream tag do controlador nao casa com o do codec.
	 */
	{
		u32_t first = hda_inl(off + HDA_SD_LPIB);
		u32_t second;

		hda_pause();
		hda_pause();
		hda_pause();
		second = hda_inl(off + HDA_SD_LPIB);
		printf("%s: stream %d tag %d fmt %04x: LPIB %u -> %u (STS=%02x "
			"CTL=%08x)\n", DRIVER_NAME, hda.sd_index, hda.sd_tag,
			(unsigned)fmt, (unsigned)first, (unsigned)second,
			(unsigned)hda_inb(off + HDA_SD_STS),
			(unsigned)hda_inl(off + HDA_SD_CTL));
	}

	aud_conf[HDAC_PLAY].busy = 1;
	hda.running = 1;
	return OK;
}

int drv_stop(int dev)
{
	u32_t off;

	if (dev != HDAC_PLAY)
		return EINVAL;
	off = hda_sd_off(hda.sd_index);
	hda_outl(off + HDA_SD_CTL, hda_inl(off + HDA_SD_CTL) & ~HDA_SDCTL_RUN);
	hda_outb(off + HDA_SD_STS, HDA_SDSTS_CLEAR);
	aud_conf[HDAC_PLAY].busy = 0;
	hda.running = 0;
	return OK;
}

int drv_pause(int chan)
{
	u32_t off;

	if (chan != HDAC_PLAY)
		return EINVAL;
	off = hda_sd_off(hda.sd_index);
	hda_outl(off + HDA_SD_CTL, hda_inl(off + HDA_SD_CTL) & ~HDA_SDCTL_RUN);
	return OK;
}

int drv_resume(int chan)
{
	u32_t off;

	if (chan != HDAC_PLAY)
		return EINVAL;
	off = hda_sd_off(hda.sd_index);
	hda_outl(off + HDA_SD_CTL, hda_inl(off + HDA_SD_CTL) | HDA_SDCTL_RUN);
	return OK;
}

int drv_reenable_int(int UNUSED(chan))
{
	/* A IRQ e reabilitada pelo framework (sys_irqenable). */
	return OK;
}

/* Ha alguma interrupcao pendente no controlador? */
int drv_int_sum(void)
{
	return (hda_inl(HDA_INTSTS) & (HDA_INT_SIS(hda.sd_index) |
		HDA_INT_CIE)) != 0;
}

/* Interrupcao do stream de reproducao (buffer completado)? */
int drv_int(int dev)
{
	u32_t off, sts;

	if (dev != HDAC_PLAY)
		return 0;
	off = hda_sd_off(hda.sd_index);
	sts = hda_inb(off + HDA_SD_STS);
	if (!(sts & (HDA_SDSTS_BCIS | HDA_SDSTS_FIFOE | HDA_SDSTS_DESE)))
		return 0;
	/* Limpar as flags escrevendo 1 nos bits correspondentes. */
	hda_outb(off + HDA_SD_STS, sts & HDA_SDSTS_CLEAR);
	hda.irq_count++;
	return 1;
}

int drv_get_frag_size(u32_t *frag_size, int dev)
{
	if (dev < 0 || dev >= drv.NrOfSubDevices)
		return EINVAL;
	*frag_size = aud_conf[dev].fragment_size;
	return OK;
}

int drv_get_irq(char *irq)
{
	*irq = hda.irq;
	return (hda.irq == 0 || hda.irq == (char)0xFF) ? EIO : OK;
}
/* Reaplica o formato ao converter e ao stream (com o stream parado). */
/* Taxas que o parametro AC_PAR_PCM (0x0A) anuncia, por bit. */
static const u32_t hda_rate_table[11] = {
	8000, 11025, 16000, 22050, 32000, 44100, 48000,
	88200, 96000, 176400, 192000
};

/*
 * Devolve a taxa pedida se o converter de saida a suportar; caso contrario a
 * primeira alternativa suportada (48 kHz, 44,1 kHz, ...). Evita pedir ao codec
 * um formato que ele nao faz -- o que deixaria o stream a correr sem som.
 */
static u32_t hda_pick_rate(u32_t rate)
{
	hda_codec_t *codec;
	int index;

	if (hda.play_codec < 0)
		return rate;
	codec = &hda.codec[hda.play_codec];
	if (codec->pcm_rates == 0 || codec->pcm_rates == 0xFFFFFFFF)
		return rate;
	for (index = 0; index < 11; index++) {
		if (hda_rate_table[index] == rate)
			return (codec->pcm_rates & (1U << index)) ? rate : 0;
	}
	/* Nao suportada: escolher uma alternativa que o codec anuncie. */
	if (codec->pcm_rates & (1U << 6))
		return 48000;
	if (codec->pcm_rates & (1U << 5))
		return 44100;
	if (codec->pcm_rates & (1U << 4))
		return 32000;
	return rate;
}

static void hda_apply_format(void)
{
	hda_codec_t *codec;
	u16_t fmt;

	if (hda.play_codec < 0)
		return;
	codec = &hda.codec[hda.play_codec];
	fmt = hda_stream_format(aud_conf[HDAC_PLAY].sample_rate,
		aud_conf[HDAC_PLAY].nr_of_bits,
		aud_conf[HDAC_PLAY].stereo ? 2 : 1);
	hda_command(codec->address, codec->dac_nid, HDA_VERB_SET_STREAM_FORMAT,
		fmt, NULL);
	hda_command(codec->address, codec->dac_nid, HDA_VERB_SET_CHAN_STREAM_ID,
		(u16_t)(hda.sd_tag << 4), NULL);
	hda_outw(hda_sd_off(hda.sd_index) + HDA_SD_FMT, fmt);
}

int drv_io_ctl(unsigned long request, void *val, int *len, int dev)
{
	u32_t *value = (u32_t *)val;
	hda_codec_t *codec;
	int level;

	if (dev != HDAC_PLAY && dev != HDAC_MIXER)
		return EINVAL;
	codec = (hda.play_codec >= 0) ? &hda.codec[hda.play_codec] : NULL;

	switch (request) {
	case DSPIORATE:
		if (*value < HDAC_MIN_RATE || *value > HDAC_MAX_RATE)
			return EINVAL;
		/* Se o converter do codec nao suportar a taxa pedida, usa-se uma
		 * que ele suporte (num PC real o DAC pode nao fazer 44,1 kHz em
		 * todas as configuracoes). */
		*value = hda_pick_rate(*value);
		aud_conf[HDAC_PLAY].sample_rate = *value;
		if (!aud_conf[HDAC_PLAY].busy)
			hda_apply_format();
		return OK;

	case DSPIOSTEREO:
		aud_conf[HDAC_PLAY].stereo = (*value != 0) ? 1 : 0;
		if (!aud_conf[HDAC_PLAY].busy)
			hda_apply_format();
		return OK;

	case DSPIOBITS:
		switch (*value) {
		case 8: case 16: case 20: case 24: case 32:
			break;
		default:
			return EINVAL;
		}
		aud_conf[HDAC_PLAY].nr_of_bits = *value;
		if (!aud_conf[HDAC_PLAY].busy)
			hda_apply_format();
		return OK;

	case DSPIOSIZE:
		if (*value < 512 || *value % 4 != 0)
			return EINVAL;
		if (sub_dev[HDAC_PLAY].DmaSize % *value != 0)
			return EINVAL;
		aud_conf[HDAC_PLAY].fragment_size = *value;
		return OK;

	case DSPIOSIGN:
		aud_conf[HDAC_PLAY].sign = (*value != 0) ? 1 : 0;
		return OK;

	case DSPIOMAX:
		*value = sub_dev[HDAC_PLAY].DmaSize /
			sub_dev[HDAC_PLAY].NrOfDmaFragments;
		*len = (int)sizeof(u32_t);
		return OK;

	case DSPIORESET:
		return drv_stop(HDAC_PLAY);

	case DSPIOFREEBUF:
	case DSPIOSAMPLESINBUF:
		*value = 0;
		*len = (int)sizeof(u32_t);
		return OK;

	case DSPIOPAUSE:
		return drv_pause(HDAC_PLAY);

	case DSPIORESUME:
		return drv_resume(HDAC_PLAY);

	case MIXIOSETVOLUME: {
		struct volume_level *volume = (struct volume_level *)val;

		level = volume->left;
		if (level < 0)
			level = 0;
		if (level > 31)
			level = 31;
		aud_conf[HDAC_PLAY].volume = (u32_t)level;
		if (codec != NULL) {
			hda_amp_volume(codec->address, codec->dac_nid, 1,
				(u32_t)level * 100 / 31);
			if (codec->pin_ok)
				hda_amp_volume(codec->address, codec->pin_nid,
					1, (u32_t)level * 100 / 31);
		}
		*len = (int)sizeof(*volume);
		return OK;
	}

	case MIXIOGETVOLUME: {
		struct volume_level *volume = (struct volume_level *)val;

		volume->device = Dac;
		volume->left = (int)aud_conf[HDAC_PLAY].volume;
		volume->right = (int)aud_conf[HDAC_PLAY].volume;
		*len = (int)sizeof(*volume);
		return OK;
	}

	default:
		return EINVAL;
	}
}