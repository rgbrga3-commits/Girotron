#ifndef HDAUDIO_H
#define HDAUDIO_H
/* best viewed with tabsize=4 */

/*
 * hdaudio -- controlador Intel High Definition Audio (HDA/Azalia).
 *
 * Porte feito a partir da especificacao Intel HDA 1.0 e da logica do
 * controlador (CORB/RIRB + stream descriptors) que o azalia(4) do OpenBSD e o
 * hdaudio(4)/hdafg(4) do NetBSD usam. A diferenca de fundo: aqui o driver
 * corre como processo em espaco de utilizador (libaudiodriver), com o BAR0
 * mapeado por vm_map_phys() e o buffer de DMA obtido por alloc_contig().
 *
 * Nao e um porte literal de nenhum dos dois: e o subconjunto necessario para
 * reproducao (playback) PCM 16-bit estereo a 48 kHz/44.1 kHz, que e o caso do
 * codec Realtek ALC do HP EliteDesk 705 G1 e do codec emulado pelo QEMU.
 */

#include <sys/types.h>
#include <sys/ioc_sound.h>
#include <minix/sound.h>

#define DRIVER_NAME				"hdaudio"

#define HDA_MAX_CODECS			8
#define HDA_MAX_WIDGETS			64

/* Nos (NIDs) fixos do protocolo. */
#define HDA_NID_ROOT			0
#define HDA_PAR_SUBNODE_COUNT	0x04
#define HDA_PAR_VENDOR_ID		0x00
#define HDA_PAR_SUBSYSTEM_ID	0x20
#define HDA_PAR_REVISION_ID		0x02
#define HDA_PAR_NODE_COUNT		0x04
#define HDA_PAR_AUDIO_WIDGET_CAP 0x09
#define HDA_PAR_PCM				0x0A
#define HDA_PAR_STREAM			0x0B
#define HDA_PAR_PIN_CAP			0x0C
#define HDA_PAR_CONNLIST_LEN	0x0E
#define HDA_PAR_AMP_IN_CAP		0x0D
#define HDA_PAR_AMP_OUT_CAP		0x12
#define HDA_PAR_AFG_CAP			0x08

/* Tipos de widget (AC_WCAP_TYPE >> 20). */
#define HDA_WIDGET_OUTPUT		0x0
#define HDA_WIDGET_INPUT		0x1
#define HDA_WIDGET_MIXER		0x2
#define HDA_WIDGET_SELECTOR		0x3
#define HDA_WIDGET_PIN			0x4
#define HDA_WIDGET_POWER		0x5
#define HDA_WIDGET_KNOB			0x6
#define HDA_WIDGET_BEEP			0x7

/* Audio Widget Capabilities. */
#define HDA_WCAP_STEREO			(1U << 0)
#define HDA_WCAP_IN_AMP			(1U << 1)
#define HDA_WCAP_OUT_AMP		(1U << 2)
#define HDA_WCAP_CONN_LIST		(1U << 8)
#define HDA_WCAP_TYPE_MASK		(0xFU << 20)
#define HDA_WCAP_TYPE_SHIFT		20
#define HDA_WCAP_DELAY_MASK		(0xFU << 16)
#define HDA_WCAP_DELAY_SHIFT	16

/* Pin Capabilities. */
#define HDA_PINCAP_IMP_SENSE	(1U << 0)
#define HDA_PINCAP_TRIGGER_REQ	(1U << 1)
#define HDA_PINCAP_HEADPHONE	(1U << 3)
#define HDA_PINCAP_OUTPUT		(1U << 4)
#define HDA_PINCAP_INPUT		(1U << 5)
#define HDA_PINCAP_PRESENCE		(1U << 6)

/* Pin Widget Control. */
#define HDA_PINCTL_VREF		(0x7U << 0)
#define HDA_PINCTL_IN_EN	(1U << 5)
#define HDA_PINCTL_OUT_EN	(1U << 6)
#define HDA_PINCTL_HP_EN	(1U << 7)

/* Config Default: dispositivo por omissao (bits 20-23). */
#define HDA_DEFCFG_DEVICE_MASK	(0xFU << 20)
#define HDA_DEFCFG_DEVICE_SHIFT	20
#define HDA_DEFCFG_LINE_OUT		0x0
#define HDA_DEFCFG_SPEAKER		0x1
#define HDA_DEFCFG_HP_OUT		0x2
#define HDA_DEFCFG_CD			0x3
#define HDA_DEFCFG_SPDIF_OUT	0x4
#define HDA_DEFCFG_DIG_OTHER_OUT 0x5
#define HDA_DEFCFG_AUX			0x6
#define HDA_DEFCFG_LINE_IN		0x8

/* Amp Gain/Mute (verb 0x3, payload de 16 bits).
 *
 * Layout do payload (HDA spec 7.3.4.10; igual ao que o Linux/QEMU usam):
 *   bit 15      -> amp de saida (1) ou de entrada (0)
 *   bits 13:12  -> canais a actualizar (13 = esquerdo, 12 = direito)
 *   bits 11:8   -> indice do amp de entrada (0..15; 0 no amp de saida)
 *   bit 7       -> mute
 *   bits 6:0    -> ganho
 *
 * SEM os bits 13:12 o codec IGNORA a escrita. Era esta a causa de o audio
 * "parecer" funcionar no QEMU (o codec emulado nao tem amps) e nao sair som
 * nenhum no computador real: os amps ficavam no estado de fabrica (em mute). */
#define HDA_AMP_MUTE			(1U << 7)
#define HDA_AMP_GAIN_MASK		0x7FU
#define HDA_AMP_SET_OUTPUT		(1U << 15)
#define HDA_AMP_SET_INPUT		(0U << 15)
#define HDA_AMP_SET_LEFT		(1U << 13)
#define HDA_AMP_SET_RIGHT		(1U << 12)
#define HDA_AMP_SET_CHANNELS	(HDA_AMP_SET_LEFT | HDA_AMP_SET_RIGHT)
#define HDA_AMP_SET_INDEX_SHIFT	8
#define HDA_AMP_MAX_INDEX		15
/* Registos do controlador (offsets a partir do BAR0). */
#define HDA_GCAP				0x00
#define HDA_VMIN				0x02
#define HDA_VMAJ				0x03
#define HDA_OUTPAY				0x04
#define HDA_INPAY				0x06
#define HDA_GCTL				0x08
#define HDA_WAKEEN				0x0C
#define HDA_STATESTS			0x0E
#define HDA_GSTS				0x10
#define HDA_OUTSTRMPAY			0x18
#define HDA_INSTRMPAY			0x1A
#define HDA_INTCTL				0x20
#define HDA_INTSTS				0x24
#define HDA_WALCLK				0x30
#define HDA_SSYNC				0x38
#define HDA_CORBLBASE			0x40
#define HDA_CORBUBASE			0x44
#define HDA_CORBWP				0x48
#define HDA_CORBRP				0x4A
#define HDA_CORBCTL				0x4C
#define HDA_CORBSTS				0x4D
#define HDA_CORBSIZE			0x4E
#define HDA_RIRBLBASE			0x50
#define HDA_RIRBUBASE			0x54
#define HDA_RIRBWP				0x58
#define HDA_RINTCNT				0x5A
#define HDA_RIRBCTL				0x5C
#define HDA_RIRBSTS				0x5D
#define HDA_RIRBSIZE			0x5E
#define HDA_ICOI				0x60
#define HDA_ICII				0x64
#define HDA_ICIS				0x68
#define HDA_DPLBASE				0x70
#define HDA_DPUBASE				0x74
#define HDA_SD_BASE				0x80
#define HDA_SD_STRIDE			0x20

/* GCTL */
#define HDA_GCTL_CRST			(1U << 0)
#define HDA_GCTL_FCNTRL			(1U << 1)

/* GCAP */
#define HDA_GCAP_64OK			(1U << 0)
#define HDA_GCAP_NSDI_MASK		(0xFU << 8)
#define HDA_GCAP_NSDI_SHIFT		8
#define HDA_GCAP_NSDO_MASK		(0xFU << 12)
#define HDA_GCAP_NSDO_SHIFT		12

/* INTCTL / INTSTS */
#define HDA_INT_GIE				(1U << 31)
#define HDA_INT_CIE				(1U << 30)
#define HDA_INT_SIS(n)			(1U << (n))

/* CORBCTL */
#define HDA_CORBCTL_RUN			(1U << 0)
#define HDA_CORBCTL_MEM_RESET	(1U << 1)
/* CORBRP / RIRBWP */
#define HDA_RP_RESET			(1U << 15)
/* RIRBCTL */
#define HDA_RIRBCTL_RUN			(1U << 0)
#define HDA_RIRBCTL_INT			(1U << 1)
#define HDA_RIRBCTL_OIC			(1U << 2)

/* Stream descriptor (SDn) registos, relativos a HDA_SD_BASE + n*0x20. */
#define HDA_SD_CTL				0x00
#define HDA_SD_STS				0x03
#define HDA_SD_LPIB				0x04
#define HDA_SD_CBL				0x08
#define HDA_SD_LVI				0x0C
#define HDA_SD_FIFOW			0x0E
#define HDA_SD_FIFOS			0x10
#define HDA_SD_FMT				0x12
#define HDA_SD_BDLPL			0x18
#define HDA_SD_BDLPU			0x1C

/* SDCTL */
#define HDA_SDCTL_SRST			(1U << 0)
#define HDA_SDCTL_RUN			(1U << 1)
#define HDA_SDCTL_IOCE			(1U << 2)
#define HDA_SDCTL_FEIE			(1U << 3)
#define HDA_SDCTL_DEIE			(1U << 4)
#define HDA_SDCTL_TAG_SHIFT		20
#define HDA_SDCTL_TAG_MASK		(0xFU << 20)

/* SDSTS */
#define HDA_SDSTS_INTSTS		(1U << 0)
#define HDA_SDSTS_BCIS			(1U << 2)
#define HDA_SDSTS_FIFOE			(1U << 3)
#define HDA_SDSTS_DESE			(1U << 4)
#define HDA_SDSTS_FIFORDY		(1U << 5)
#define HDA_SDSTS_CLEAR			(0x1CU)

/* Verbos (12 bits; os de 16 bits usam verb<<8 com o payload nos 16 bits). */
#define HDA_VERB_GET_PARAM				0xF00
#define HDA_VERB_GET_CONN_LIST			0xF02
#define HDA_VERB_SET_CONN_SELECT			0x701
#define HDA_VERB_GET_CONFIG_DEFAULT		0xF1C
#define HDA_VERB_GET_PIN_WIDGET_CTL		0xF07
#define HDA_VERB_GET_AMP_GAIN_MUTE		0xB00
#define HDA_VERB_SET_STREAM_FORMAT		0x002
#define HDA_VERB_SET_AMP_GAIN_MUTE		0x003
#define HDA_VERB_SET_CONV_FORMAT			0x200
#define HDA_VERB_SET_POWER_STATE			0x705
#define HDA_VERB_SET_CHAN_STREAM_ID		0x706
#define HDA_VERB_SET_PIN_WIDGET_CTL		0x707
#define HDA_VERB_SET_EAPD_BTL			0x70C
#define HDA_VERB_SET_CONFIG_DEFAULT		0x71C
#define HDA_VERB_FUNCTION_RESET			0x7FF

#define HDA_EAPD_ENABLE		(1U << 1)

/* Timeouts (iteracoes com micro_delay(10) => cada 1000 ~ 10 ms). */
#define HDA_TIMEOUT_SHORT 1500
#define HDA_TIMEOUT_LONG 60000

#define HDA_CORB_ENTRIES	256
#define HDA_RIRB_ENTRIES	256
#define HDA_BDL_ENTRIES		8
#define HDA_MAX_PINS		8

/* Sub-dispositivos (tal como o framework de audio os numera). */
#define HDAC_PLAY			0
#define HDAC_CAPTURE		1
#define HDAC_MIXER			2

/* Parametros do som reproduzido. */
#define HDAC_DEFAULT_RATE	48000
#define HDAC_DEFAULT_BITS	16
#define HDAC_DEFAULT_STEREO	1
#define HDAC_MAX_RATE		192000
#define HDAC_MIN_RATE		8000

/* Codigos de bits por amostra no formato de stream. */
#define HDA_FMT_8			0
#define HDA_FMT_16			1
#define HDA_FMT_20			2
typedef struct {
	u32_t stereo;
	u32_t sample_rate;			/* Hz */
	u32_t nr_of_bits;
	u32_t sign;
	u32_t busy;
	u32_t fragment_size;
	u32_t volume;				/* 0..100 */
} hda_conf_t;

typedef struct {
	u8_t address;				/* endereco do codec no barramento */
	u16_t vendor_id;
	u16_t device_id;
	u8_t major;
	u8_t minor;
	u8_t afg_nid;				/* Audio Function Group */
	u8_t dac_nid;				/* converter de saida */
	u8_t pin_nid;				/* pin complex de saida principal */
	u8_t pins[HDA_MAX_PINS];	/* todos os pins de saida utilizaveis */
	u8_t npins;
	u8_t dac_amp_cap;			/* ganho maximo do amp do DAC */
	u8_t pin_amp_cap;
	u32_t pcm_rates;			/* AC_PAR_PCM: taxas suportadas */
	int dac_ok;
	int pin_ok;
} hda_codec_t;

typedef struct {
	u8_t *base;					/* BAR0 mapeado */
	u32_t phys;					/* endereco fisico do BAR0 */
	u32_t size;
	u16_t v_id;
	u16_t d_id;
	int devind;
	char irq;
	int bar_is_io;

	u16_t gcap;
	int nsdo;
	int nsdi;
	int ncodecs;
	hda_codec_t codec[HDA_MAX_CODECS];
	int play_codec;				/* indice do codec de saida */

	/* Anel de comandos/respostas. */
	u32_t *corb;
	phys_bytes corb_phys;
	volatile u32_t *rirb;
	phys_bytes rirb_phys;
	int corb_wp;
	int rirb_rp;
	int corb_len;				/* entradas reais do CORB */
	int rirb_len;				/* entradas reais do RIRB */

	/* Lista de descritores do stream de saida. */
	u32_t *bdl;
	phys_bytes bdl_phys;

	int sd_index;				/* indice do stream de saida */
	int sd_tag;					/* stream tag usado */
	u32_t buf_phys;
	u32_t buf_size;
	int running;
	u32_t lvi;
	u32_t irq_count;
	u32_t lpib_mark;
} hda_state_t;

#endif /* HDAUDIO_H */
#define HDA_FMT_24			3
#define HDA_FMT_32			4