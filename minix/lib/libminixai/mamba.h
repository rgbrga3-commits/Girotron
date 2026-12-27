#ifndef _MINIXAI_MAMBA_H
#define _MINIXAI_MAMBA_H 1

/*
 * mamba.h -- motor matematico do GiroTron MINIX (Mamba / SSM linear).
 *
 * Complexidade linear em N: nao existe nenhuma matriz de atencao O(N^2).
 * O estado oculto h_t tem dimensao [d_model][d_state] e a recorrencia e
 *
 *     A_bar = exp(-exp(A_log) * delta)
 *     B_bar = delta * B
 *     h_t   = A_bar * h_{t-1} + B_bar * x_t
 *     y_t   = C . h_t + D * x_t
 *
 * Cada kernel tem duas implementacoes identicas em semantica:
 *
 *   - ANSI C (mamba.c)      -- sempre disponivel, e o fallback exigido;
 *   - AVX/FMA (mamba_avx.c) -- o mesmo C compilado com -mavx -mfma, para o
 *                              GCC vectorizar em ymm (o toolchain do MINIX
 *                              3.3, GCC 4.5.4, nao traz <immintrin.h>, logo
 *                              nao se usam intrinsics).
 *
 * A escolha e feita uma vez, por minixai_simd_level(), e pode ser forcada
 * com MINIXAI_FORCE_SCALAR=1 para testar o caminho ANSI.
 */

#include <stddef.h>
#include <stdint.h>

/* Nivel de SIMD disponivel no processo. */
#define MINIXAI_SIMD_SCALAR	0	/* ANSI C */
#define MINIXAI_SIMD_AVX	1	/* AVX + FMA (ymm) */

/*
 * Modos de quantizacao. Os valores sao os mesmos de minix/minixai.h
 * (MINIXAI_QUANT_*); o motor nao inclui cabecalhos do MINIX para poder
 * ser compilado e testado fora dele, por isso a constante vive aqui e o
 * ai_netd verifica em tempo de compilacao que os dois coincidem.
 */
#ifndef MINIXAI_QUANT_FP32
#define MINIXAI_QUANT_FP32	0
#define MINIXAI_QUANT_INT8	1
#define MINIXAI_QUANT_TERNARY	2
#endif

/* Devolve MINIXAI_SIMD_* conforme CPUID/XGETBV e o ambiente. */
int minixai_simd_level(void);
const char *minixai_simd_name(int level);

/* --------------------------------------------------------------------- *
 * 1. Operacoes vectoriais (base de tudo o resto)
 * --------------------------------------------------------------------- */

/* dst[i] += alpha * src[i] */
void minixai_axpy(float *restrict dst, const float *restrict src,
	float alpha, size_t n);

/* dst[i] = alpha * src[i] */
void minixai_scale(float *restrict dst, const float *restrict src,
	float alpha, size_t n);

/* dst[i] += src[i] */
void minixai_add(float *restrict dst, const float *restrict src, size_t n);

/* Produto interno (perda, clamp de delta). */
float minixai_dot(const float *a, const float *b, size_t n);

/* --------------------------------------------------------------------- *
 * 2. Produto matriz-vetor com cache tiling
 * --------------------------------------------------------------------- */

/*
 * y[0..m) = W[0..m*n) * x[0..n)   (W row-major)
 * O bloco de x e dimensionado para caber em L1 (32 KB): assim x fica quente
 * e as linhas de W fluem de forma sequencial (prefetch-friendly).
 */
void minixai_gemv(float *restrict y, const float *restrict w,
	const float *restrict x, int m, int n);

/* y[0..m) += W[0..m*n) * x[0..n) */
void minixai_gemv_acc(float *restrict y, const float *restrict w,
	const float *restrict x, int m, int n);

/*
 * Inferencia quantizada: w_q em int8 com escala global, acumulacao em FP32.
 * y[0..m) = (w_q . x) * scale
 */
void minixai_gemv_int8(float *restrict y, const int8_t *restrict w_q,
	const float *restrict x, float scale, int m, int n);

/* Converte um bloco float -> int8 (simetrico) e devolve a escala. */
float minixai_quantize_int8(int8_t *restrict dst, const float *restrict src,
	size_t n);

/* --------------------------------------------------------------------- *
 * 2b. Pesos ternarios {-1,0,+1}: so somas e subtraccoes
 * --------------------------------------------------------------------- */

/*
 * y[i] = (sum_{j: w=+1} x[j]  -  sum_{j: w=-1} x[j]) * scale[i]
 *
 * O laco interno NAO tem multiplicacoes: pos/neg sao acumuladores que so
 * recebem somas (e a subtraccao final e a desquantizacao por linha). Com
 * scale potencias de dois pode trocar-se o `*` final por um ajuste de
 * expoente (`ldexpf`), ficando zero multiplicacoes em todo o kernel.
 */
void minixai_gemv_ternary(float *restrict y, const int8_t *restrict w,
	const float *restrict scale, const float *restrict x, int m, int n);

/*
 * Quantizacao ternaria por linha (absmean, como no BitNet b1.58):
 *   gamma_i = mean(|W_row_i|)
 *   w_t     = clamp(round(W_row_i / gamma_i), -1, +1)
 * Devolve 0 em sucesso. `scale` recebe gamma por linha.
 */
int minixai_quantize_ternary(int8_t *restrict dst, float *restrict scale,
	const float *restrict src, int rows, int cols);

/* Nome legivel do modo. */
const char *minixai_quant_name(int mode);

/* --------------------------------------------------------------------- *
 * 3. Funcoes de activacao do SSM
 * --------------------------------------------------------------------- */

float minixai_softplus(float x);
float minixai_silu(float x);
void minixai_softplus_vec(float *v, size_t n);
void minixai_silu_vec(float *v, size_t n);
void minixai_softmax(float *v, size_t n);

/* --------------------------------------------------------------------- *
 * 4. Modelo Mamba (um bloco) -- inferencia e treino
 * --------------------------------------------------------------------- */

typedef struct {
	int	d_model;	/* canais do modelo */
	int	d_state;	/* canais de estado N */
	int	d_conv;		/* largura da convolucao causal (4) */
	int	dt_rank;	/* rank da projecao de delta */

	/* Pesos (todos em FP32, row-major). */
	float	*in_w;		/* [2*d_model][d_model] */
	float	*conv_w;	/* [d_model][d_conv] */
	float	*conv_b;	/* [d_model] */
	float	*dt_w;		/* [d_model][d_model] (projeccao full-rank) */
	float	*dt_b;		/* [d_model] */
	float	*a_log;		/* [d_model][d_state] */
	float	*d_param;	/* [d_model] */
	float	*b_w;		/* [d_state][d_model] */
	float	*c_w;		/* [d_state][d_model] */
	float	*out_w;		/* [d_model][d_model] */

	/*
	 * Representacao quantizada dos pesos densos (ver MINIXAI_QUANT_*).
	 * O treino mantem SEMPRE os FP32 acima como fonte de verdade (STE):
	 * o forward quantizado usa estes buffers e o backward usa os FP32.
	 */
	int	quant;		/* MINIXAI_QUANT_FP32/INT8/TERNARY */
	int8_t	*in_w_t;	/* [2*d_model][d_model] em {-1,0,+1} */
	float	*in_w_ts;	/* [2*d_model] gamma por linha */
	int8_t	*out_w_t;	/* [d_model][d_model] em {-1,0,+1} */
	float	*out_w_ts;	/* [d_model] gamma por linha */
	int8_t	*in_w_i8;	/* [2*d_model][d_model] */
	float	in_w_i8_scale;
	int8_t	*out_w_i8;	/* [d_model][d_model] */
	float	out_w_i8_scale;

	/* Estado e buffers de trabalho (nao fazem parte dos pesos). */
	float	*x_hist;	/* [d_model][d_conv] */
	float	*h;		/* [d_model][d_state] */
	float	*h_prev;	/* [d_model][d_state] -- estado antes do passo */
	float	*z;		/* [d_model] */
	float	*xc;		/* [d_model] */
	float	*xs;		/* [d_model] */
	float	*delta;		/* [d_model] dt clampado por canal */
	float	*dt_pre;	/* [d_model] pre-activacao de dt */
	float	*bb;		/* [d_state] */
	float	*cc;		/* [d_state] */
	float	*y;		/* [d_model] */
	float	*out;		/* [d_model] */

	/* Gradientes (alocados por minixai_mamba_grad_alloc). */
	float	*g_in_w;
	float	*g_conv_w;
	float	*g_conv_b;
	float	*g_dt_w;
	float	*g_dt_b;
	float	*g_a_log;
	float	*g_d_param;
	float	*g_b_w;
	float	*g_c_w;
	float	*g_out_w;

	/* Scratch do backward (alocados por minixai_mamba_grad_alloc). */
	float	*dout;		/* [d_model] */
	float	*dgate;		/* [d_model] */
	float	*d_z;		/* [d_model] */
	float	*d_y;		/* [d_model] */
	float	*d_xc;		/* [d_model] */
	float	*d_preconv;	/* [d_model] */
	float	*d_dt;		/* [d_model] */
	float	*d_rvec;	/* [d_model] (sem uso: projeccao full-rank) */
	float	*d_bb;		/* [d_state] */

	int	simd;		/* MINIXAI_SIMD_* usado por este modelo */
} minixai_mamba_t;

/* Cria um modelo com pesos a zero e estado limpo. NULL em caso de erro. */
minixai_mamba_t *minixai_mamba_create(int d_model, int d_state, int d_conv,
	int dt_rank);

/* Liberta o modelo (aceita NULL). */
void minixai_mamba_free(minixai_mamba_t *m);

/* Repoe o estado oculto e o historico da convolucao. */
void minixai_mamba_reset_state(minixai_mamba_t *m);

/*
 * Escolhe o formato dos pesos usados no FORWARD.
 *   MINIXAI_QUANT_FP32    denso (omissao)
 *   MINIXAI_QUANT_INT8    int8 com escala global
 *   MINIXAI_QUANT_TERNARY {-1,0,+1} -- so somas/subtraccoes no laco interno
 * Muda so o forward. O backward e o SGD continuam em FP32 (STE), que e a
 * unica forma estavel de treinar com pesos discretos.
 * Devolve 0 em sucesso, -1 se o modelo nao suportar o modo.
 */
int minixai_mamba_set_quant_mode(minixai_mamba_t *m, int mode);

/* (Re)constroi os buffers quantizados a partir dos FP32. Idempotente. */
int minixai_mamba_requantize(minixai_mamba_t *m);

/* Modo activo. */
int minixai_mamba_quant_mode(const minixai_mamba_t *m);

/*
 * Avanca um passo de tempo: u[0..d_model) -> out[0..d_model).
 * Devolve 0 em sucesso, -1 em erro de argumentos.
 */
int minixai_mamba_step(minixai_mamba_t *m, const float *u, float *out);

/* Aloca os buffers de gradiente (uma vez, antes do treino). */
int minixai_mamba_grad_alloc(minixai_mamba_t *m);
void minixai_mamba_grad_zero(minixai_mamba_t *m);

/*
 * Retropropagacao de um passo (BPTT truncado a 1 passo) para um alvo.
 * Acumula nos buffers g_*. Devolve a perda (MSE media).
 */
float minixai_mamba_backward(minixai_mamba_t *m, const float *u,
	const float *target, float *dy_out);

/* Descida de gradiente: p -= lr * g (nos pesos com gradiente). */
void minixai_mamba_sgd(minixai_mamba_t *m, float lr);

/* Soma de verificacao dos pesos: compara Master e Slaves. */
uint64_t minixai_mamba_checksum(const minixai_mamba_t *m);

/* --------------------------------------------------------------------- *
 * 5. Serializacao de pesos para o protocolo de fio
 * --------------------------------------------------------------------- */

/* Numero total de floats de peso (ordem canonica, igual em todos os nos). */
size_t minixai_mamba_weight_count(const minixai_mamba_t *m);

/* Copia os pesos para um buffer contiguo na ordem canonica. */
size_t minixai_mamba_export_weights(const minixai_mamba_t *m, float *dst,
	size_t dst_floats);

/* Aplica pesos de um buffer contiguo (mesma ordem canonica). */
size_t minixai_mamba_import_weights(minixai_mamba_t *m, const float *src,
	size_t src_floats);

/* Copia os gradientes para um buffer contiguo (mesma ordem canonica). */
size_t minixai_mamba_export_grads(const minixai_mamba_t *m, float *dst,
	size_t dst_floats);

/* Aplica gradientes de um buffer contiguo (sobrescreve os actuais). */
size_t minixai_mamba_import_grads(minixai_mamba_t *m, const float *src,
	size_t src_floats);

/* Acumula gradientes de outro modelo (all-reduce local). */
void minixai_mamba_accumulate_grads(minixai_mamba_t *dst,
	const minixai_mamba_t *src, float weight);

/* Divide os gradientes acumulados pelo numero de nos. */
void minixai_mamba_allreduce_average(minixai_mamba_t *m, int nodes);

#endif /* _MINIXAI_MAMBA_H */