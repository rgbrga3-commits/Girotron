#ifndef _MINIX_MINIXAI_H
#define _MINIX_MINIXAI_H 1

/*
 * minixai.h -- ABI comum do subsistema de IA distribuida do GiroTron MINIX.
 *
 * Junta, num unico cabecalho, as tres pecas que tem de concordar:
 *
 *   1. O protocolo binario de fio (TCP puro, "wire") entre o no Master e os
 *      nos Slave. Um cabecalho de tamanho fixo, empacotado, seguido dos bytes
 *      brutos do tensor. Sem texto, sem malloc por pacote.
 *
 *   2. A arena de tensores (janela de memoria fisica fixa, "pinned"), que o
 *      daemon de rede escreve por deslocamento directo (dst_offset), e que o
 *      kernel reserva via a chamada SYS_AI (PAE / zero page-fault).
 *
 *   3. Os identificadores dos tensores do modelo Mamba / SSM linear, para o
 *      Master e os Slaves falarem dos mesmos buffers.
 *
 * Regra de latencia (PROCEDIMENTO-GERAL.md, adaptada): nenhuma chamada ao
 * kernel acontece dentro dos lacos de calculo; a arena e mapeada uma vez.
 */

#include <stdint.h>
#include <stddef.h>

/* ----------------------------------------------------------------------- *
 * 1. Protocolo binario de fio
 * ----------------------------------------------------------------------- */

/* "MXAI" em little-endian: identifica um cabecalho minixai valido. */
#define MINIXAI_WIRE_MAGIC	0x4D584149u

/* Versao do protocolo. Um par de nos so conversa com a mesma versao. */
#define MINIXAI_WIRE_VERSION	2u

/* Tipos de mensagem. O campo type do cabecalho. */
typedef enum {
	MSG_HELLO		= 0,	/* apresentacao: versao, papel, ncpus */
	MSG_HELLO_ACK		= 1,	/* resposta do Master ao HELLO */
	MSG_WEIGHTS_CHUNK	= 2,	/* descendente: Master -> Slave */
	MSG_STATE_SYNC		= 3,	/* estados SSM entre estagios */
	MSG_GRAD_CHUNK		= 4,	/* ascendente: Slave -> Master */
	MSG_BARRIER		= 5,	/* aviso de inicio de ronda */
	MSG_DONE		= 6,	/* fim de ronda; traz a perda */
	MSG_QUIT		= 7	/* pedido de terminacao limpa */
} minixai_msg_type_t;

/* Bandeiras do cabecalho. Reservado; usado para compressao futura. */
#define MINIXAI_FLAG_NONE	0x0000u
#define MINIXAI_FLAG_LAST	0x0001u	/* ultimo bloco de um tensor */

/*
 * Formato do tensor. Vai no cabecalho (quant_mode) e escolhe o kernel no
 * receptor -- a decisao e por bloco, nao global.
 *
 *   FP32      multiplicacao vectorizada (AVX/FMA quando disponivel)
 *   INT8      peso quantizado com escala global, acumulacao em FP32
 *   TERNARY   peso em {-1,0,+1} (BitNet b1.58): o laco interno NAO tem
 *             nenhuma multiplicacao -- so somas, subtraccoes e uma
 *             desquantizacao por linha no fim
 */
#define MINIXAI_QUANT_FP32	0u
#define MINIXAI_QUANT_INT8	1u
#define MINIXAI_QUANT_TERNARY	2u

/* Identificador de tensor. Fixo para o modelo Mamba de referencia. */
typedef enum {
	TENSOR_NONE		= 0,
	TENSOR_EMBED		= 1,	/* tabela de embeddings */
	TENSOR_IN_PROJ		= 2,	/* projeccao de entrada */
	TENSOR_CONV_W		= 3,	/* pesos da convolucao causal 1D */
	TENSOR_CONV_B		= 4,	/* bias da convolucao causal 1D */
	TENSOR_DT_PROJ		= 5,	/* projeccao x -> delta */
	TENSOR_A_LOG		= 6,	/* log(-A) por canal de estado */
	TENSOR_D_PARAM		= 7,	/* parametro D por canal */
	TENSOR_B_PROJ		= 8,	/* projecao x -> B */
	TENSOR_C_PROJ		= 9,	/* projecao x -> C */
	TENSOR_OUT_PROJ		= 10,	/* projeccao de saida */
	TENSOR_HIDDEN		= 11,	/* estado oculto SSM (h_t) */
	TENSOR_GRAD_SCRATCH	= 12,	/* acumulador de gradientes */
	TENSOR_LOGITS		= 13,	/* saida da cabeca */
	TENSOR_AUDIO_IN		= 14,	/* janela de entrada do codec */
	TENSOR_AUDIO_LATENT	= 15,	/* latentes do codec */
	TENSOR_MAX
} minixai_tensor_id_t;

/*
 * Cabecalho de fio. Empacotado byte a byte: a disposicao na memoria e
 * exactamente a disposicao na rede, sem conversao.
 */
typedef struct __attribute__((packed)) {
	uint32_t	magic;		/* MINIXAI_WIRE_MAGIC */
	uint16_t	version;	/* MINIXAI_WIRE_VERSION */
	uint16_t	type;		/* minixai_msg_type_t */
	uint16_t	flags;		/* MINIXAI_FLAG_* */
	uint16_t	tensor_id;	/* minixai_tensor_id_t */
	uint16_t	quant_mode;	/* MINIXAI_QUANT_* do bloco */
	uint32_t	seq;		/* numero de ronda (monotonico) */
	uint64_t	dst_offset;	/* deslocamento na arena (bytes) */
	uint64_t	payload_len;	/* bytes do bloco que segue */
	uint64_t	arg;		/* generico (loss Q32.32, ncpus, ...) */
} minixai_wire_hdr_t;

#define MINIXAI_WIRE_HDR_SIZE	((size_t)sizeof(minixai_wire_hdr_t))

/* Corpo de HELLO / HELLO_ACK: vai logo a seguir ao cabecalho. */
typedef struct __attribute__((packed)) {
	uint32_t	role;		/* MINIXAI_ROLE_* */
	uint32_t	ncpus;		/* nucleos visiveis ao no */
	uint32_t	arena_bytes;	/* tamanho da arena local */
	uint32_t	rank;		/* indice do no (0 = master) */
	char		host[32];	/* rotulo legivel do no */
} minixai_hello_t;

#define MINIXAI_ROLE_MASTER	1u
#define MINIXAI_ROLE_SLAVE	2u

/* Porta TCP por omissao do daemon de rede. */
#define MINIXAI_DEFAULT_PORT	8341

/* Limite de Slaves ligados a um Master. */
#define MINIXAI_MAX_SLAVES	15

/* ----------------------------------------------------------------------- *
 * 2. Arena de tensores (janela fisica fixa)
 * ----------------------------------------------------------------------- */

/*
 * Nao existe estrutura em memoria para a arena: o que existe e o endereco
 * estavel devolvido por mmap(MAP_PREALLOC) e o descritor publicado em
 * /var/run/girotron-ai-arena, que o Master envia aos Slaves no HELLO.
 * dst_offset e sempre relativo a esse endereco base.
 */
#define MINIXAI_ARENA_MIN_BYTES	(4u * 1024u * 1024u)
#define MINIXAI_ARENA_MAX_BYTES	(512u * 1024u * 1024u)

/* Descritor publicado no sistema de ficheiros (texto curto, uma linha). */
#define MINIXAI_ARENA_DESCRIPTOR_PATH	"/var/run/girotron-ai-arena"
#define MINIXAI_NETD_STATUS_PATH	"/var/run/girotron-ai-netd.status"
#define MINIXAI_NETD_LOG_PATH		"/var/run/girotron-ai-netd.log"

/* ----------------------------------------------------------------------- *
 * 3. Chamadas ao kernel -- SYS_AI (subfuncoes)
 * ----------------------------------------------------------------------- */

/*
 * Uma unica chamada ao kernel com subfuncoes, no estilo de SYS_PRIVCTL.
 * Regra: nunca chamada dentro dos lacos de calculo.
 */
#define AI_ALLOC_WINDOW		1	/* reservar janela fisica fixa */
#define AI_SLIDE_WINDOW		2	/* remapear offset fisico visivel */
#define AI_PIN_SELF		3	/* fixar o processo a um nucleo */
#define AI_BIND_ARENA		4	/* registar arena para I/O directo */
#define AI_QUERY		5	/* topologia: ncpus, apic id, NUMA */
#define AI_FREE_WINDOW		6	/* libertar janela e referencia da arena */

#define MINIXAI_WINDOW_ABI	1u

typedef struct minixai_window {
	uint32_t	abi_version;
	uint32_t	handle;
	uint32_t	window_bytes;
	void		*arena;
	uint32_t	arena_bytes;
	uint32_t	offset;
	void		*address;
} minixai_window_t;

/* Resultado de AI_QUERY, escrito no buffer do chamador. */
typedef struct __attribute__((packed)) minixai_query {
	uint32_t	abi_version;	/* MINIXAI_KERNEL_ABI */
	uint32_t	ncpus;		/* nucleos fisicos em uso */
	uint32_t	bsp_cpu;	/* cpu do BSP */
	uint32_t	my_cpu;		/* cpu onde a chamada correu */
	uint32_t	apic_id;	/* apic id local */
	uint32_t	pae;		/* 1 se PAE ligado no kernel */
	uint32_t	avx;		/* 1 se XSAVE/YMM ligados */
	uint64_t	phys_high;	/* zero se a topologia fisica for desconhecida */
} minixai_query_t;

#define MINIXAI_KERNEL_ABI	1u

#endif /* _MINIX_MINIXAI_H */