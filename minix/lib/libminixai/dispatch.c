/*
 * dispatch.c -- escolha entre a instancia ANSI C e a instancia AVX/FMA.
 *
 * A decisao e tomada uma unica vez por processo (nunca dentro de um laco de
 * calculo) e obedece a tres condicoes, todas obrigatorias:
 *
 *   1. CPUID.1:ECX.AVX (bit 28)      -- o processador tem AVX;
 *   2. CPUID.1:ECX.OSXSAVE (bit 27)  -- o sistema ligou CR4.OSXSAVE;
 *   3. XGETBV(0) bits 1 e 2          -- XMM e YMM estao salvos no contexto.
 *
 * A condicao 2 falharia sempre no MINIX 3.3 original (o fpu_init() so ligava
 * OSFXSR/OSXMMEXCPT). O kernel deste ramo passa a ligar XSAVE/XCR0, mas o
 * gate fica de pe: se o kernel voltar atras, o resultado e o caminho ANSI,
 * nunca um #UD.
 *
 * MINIXAI_FORCE_SCALAR=1 forca o caminho ANSI para os testes A/B.
 */

#include <stdlib.h>

#include "mamba.h"

#include "kernels_impl.h"

static int g_level = -1;

static int
detect(void)
{
	unsigned int eax, ebx, ecx, edx;
	unsigned int lo, hi;
	const char *forced;

	forced = getenv("MINIXAI_FORCE_SCALAR");
	if (forced != NULL && forced[0] != '\0' && forced[0] != '0')
		return MINIXAI_SIMD_SCALAR;

	__asm__ __volatile__("cpuid"
		: "=a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx)
		: "a"(1u), "c"(0u));

	if (!(ecx & (1u << 28)))	/* AVX */
		return MINIXAI_SIMD_SCALAR;
	if (!(ecx & (1u << 27)))	/* OSXSAVE */
		return MINIXAI_SIMD_SCALAR;
	if (!(ecx & (1u << 12)))	/* FMA */
		return MINIXAI_SIMD_SCALAR;

	__asm__ __volatile__("xgetbv" : "=a"(lo), "=d"(hi) : "c"(0u));
	(void)hi;
	if ((lo & 0x6u) != 0x6u)
		return MINIXAI_SIMD_SCALAR;

	return MINIXAI_SIMD_AVX;
}

int
minixai_simd_level(void)
{
	if (g_level < 0)
		g_level = detect();
	return g_level;
}

const char *
minixai_simd_name(int level)
{
	return level == MINIXAI_SIMD_AVX ? "avx+fma" : "scalar";
}

#define USE_AVX()	(minixai_simd_level() == MINIXAI_SIMD_AVX)

void
minixai_axpy(float *restrict d, const float *restrict s, float a, size_t n)
{
	if (USE_AVX())
		minixai_axpy_avx(d, s, a, n);
	else
		minixai_axpy_scalar(d, s, a, n);
}

void
minixai_scale(float *restrict d, const float *restrict s, float a, size_t n)
{
	if (USE_AVX())
		minixai_scale_avx(d, s, a, n);
	else
		minixai_scale_scalar(d, s, a, n);
}

void
minixai_add(float *restrict d, const float *restrict s, size_t n)
{
	if (USE_AVX())
		minixai_add_avx(d, s, n);
	else
		minixai_add_scalar(d, s, n);
}

float
minixai_dot(const float *a, const float *b, size_t n)
{
	return USE_AVX() ? minixai_dot_avx(a, b, n) : minixai_dot_scalar(a, b, n);
}

void
minixai_gemv(float *restrict y, const float *restrict w,
	const float *restrict x, int m, int n)
{
	if (USE_AVX())
		minixai_gemv_avx(y, w, x, m, n);
	else
		minixai_gemv_scalar(y, w, x, m, n);
}

void
minixai_gemv_acc(float *restrict y, const float *restrict w,
	const float *restrict x, int m, int n)
{
	if (USE_AVX())
		minixai_gemv_acc_avx(y, w, x, m, n);
	else
		minixai_gemv_acc_scalar(y, w, x, m, n);
}

void
minixai_gemv_int8(float *restrict y, const int8_t *restrict wq,
	const float *restrict x, float scale, int m, int n)
{
	if (USE_AVX())
		minixai_gemv_int8_avx(y, wq, x, scale, m, n);
	else
		minixai_gemv_int8_scalar(y, wq, x, scale, m, n);
}

void
minixai_gemv_ternary(float *restrict y, const int8_t *restrict w,
	const float *restrict scale, const float *restrict x, int m, int n)
{
	if (USE_AVX())
		minixai_gemv_ternary_avx(y, w, scale, x, m, n);
	else
		minixai_gemv_ternary_scalar(y, w, scale, x, m, n);
}

int
minixai_quantize_ternary(int8_t *restrict dst, float *restrict scale,
	const float *restrict src, int rows, int cols)
{
	return USE_AVX() ?
	    minixai_quantize_ternary_avx(dst, scale, src, rows, cols) :
	    minixai_quantize_ternary_scalar(dst, scale, src, rows, cols);
}

const char *
minixai_quant_name(int mode)
{
	switch (mode) {
	case MINIXAI_QUANT_INT8:
		return "int8";
	case MINIXAI_QUANT_TERNARY:
		return "ternary(add/sub)";
	default:
		return "fp32";
	}
}

float
minixai_quantize_int8(int8_t *restrict d, const float *restrict s, size_t n)
{
	return USE_AVX() ? minixai_quantize_int8_avx(d, s, n) :
	    minixai_quantize_int8_scalar(d, s, n);
}

float
minixai_softplus(float x)
{
	return USE_AVX() ? minixai_softplus_avx(x) : minixai_softplus_scalar(x);
}

float
minixai_silu(float x)
{
	return USE_AVX() ? minixai_silu_avx(x) : minixai_silu_scalar(x);
}

void
minixai_softplus_vec(float *v, size_t n)
{
	if (USE_AVX())
		minixai_softplus_vec_avx(v, n);
	else
		minixai_softplus_vec_scalar(v, n);
}

void
minixai_silu_vec(float *v, size_t n)
{
	if (USE_AVX())
		minixai_silu_vec_avx(v, n);
	else
		minixai_silu_vec_scalar(v, n);
}

void
minixai_softmax(float *v, size_t n)
{
	if (USE_AVX())
		minixai_softmax_avx(v, n);
	else
		minixai_softmax_scalar(v, n);
}

