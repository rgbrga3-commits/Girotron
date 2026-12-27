/*
 * kernels.inc -- corpo dos kernels numericos, incluido duas vezes.
 *
 * Nao tem guardas de inclusao de proposito: e incluido por
 * kernels_scalar.c (nomes publicos) e por kernels_avx.c (nomes com o
 * sufixo _avx, compilados com -mavx -mfma para o GCC vectorizar em ymm).
 *
 * O mesmo texto produz as duas implementacoes, logo a semantica e
 * identica por construcao; so muda o codigo maquina gerado.
 */

#include <stddef.h>
#include <stdint.h>
#include <math.h>

#include "mamba.h"

#define KFN(name) MINIXAI_FN(name)

void
KFN(minixai_axpy)(float *restrict dst, const float *restrict src, float alpha,
	size_t n)
{
	size_t i;

	for (i = 0; i < n; i++)
		dst[i] += alpha * src[i];
}

void
KFN(minixai_scale)(float *restrict dst, const float *restrict src, float alpha,
	size_t n)
{
	size_t i;

	for (i = 0; i < n; i++)
		dst[i] = alpha * src[i];
}

void
KFN(minixai_add)(float *restrict dst, const float *restrict src, size_t n)
{
	size_t i;

	for (i = 0; i < n; i++)
		dst[i] += src[i];
}

float
KFN(minixai_dot)(const float *a, const float *b, size_t n)
{
	/* Quatro acumuladores quebram a cadeia de dependencia do FMA. */
	float s0 = 0.0f, s1 = 0.0f, s2 = 0.0f, s3 = 0.0f;
	size_t i = 0;

	for (; i + 4 <= n; i += 4) {
		s0 += a[i] * b[i];
		s1 += a[i + 1] * b[i + 1];
		s2 += a[i + 2] * b[i + 2];
		s3 += a[i + 3] * b[i + 3];
	}
	for (; i < n; i++)
		s0 += a[i] * b[i];

	return (s0 + s1) + (s2 + s3);
}

/* 8192 floats = 32 KB: o bloco de x que cabe no L1 tipico de um Xeon. */
#define MINIXAI_GEMV_TILE	8192

void
KFN(minixai_gemv)(float *restrict y, const float *restrict w,
	const float *restrict x, int m, int n)
{
	int i, j0;

	if (m <= 0 || n <= 0)
		return;

	for (i = 0; i < m; i++)
		y[i] = 0.0f;

	for (j0 = 0; j0 < n; j0 += MINIXAI_GEMV_TILE) {
		int jend = j0 + MINIXAI_GEMV_TILE;
		int jlen;

		if (jend > n)
			jend = n;
		jlen = jend - j0;

		for (i = 0; i < m; i++) {
			const float *row =
			    w + (size_t)i * (size_t)n + (size_t)j0;
			const float *xb = x + j0;
			float acc = 0.0f;
			int j;

			for (j = 0; j < jlen; j++)
				acc += row[j] * xb[j];
			y[i] += acc;
		}
	}
}

void
KFN(minixai_gemv_acc)(float *restrict y, const float *restrict w,
	const float *restrict x, int m, int n)
{
	int i, j0;

	if (m <= 0 || n <= 0)
		return;

	for (j0 = 0; j0 < n; j0 += MINIXAI_GEMV_TILE) {
		int jend = j0 + MINIXAI_GEMV_TILE;
		int jlen;

		if (jend > n)
			jend = n;
		jlen = jend - j0;

		for (i = 0; i < m; i++) {
			const float *row =
			    w + (size_t)i * (size_t)n + (size_t)j0;
			const float *xb = x + j0;
			float acc = 0.0f;
			int j;

			for (j = 0; j < jlen; j++)
				acc += row[j] * xb[j];
			y[i] += acc;
		}
	}
}

void
KFN(minixai_gemv_int8)(float *restrict y, const int8_t *restrict w_q,
	const float *restrict x, float scale, int m, int n)
{
	int i, j0;

	if (m <= 0 || n <= 0)
		return;

	for (i = 0; i < m; i++)
		y[i] = 0.0f;

	for (j0 = 0; j0 < n; j0 += MINIXAI_GEMV_TILE) {
		int jend = j0 + MINIXAI_GEMV_TILE;
		int jlen;

		if (jend > n)
			jend = n;
		jlen = jend - j0;

		for (i = 0; i < m; i++) {
			const int8_t *row =
			    w_q + (size_t)i * (size_t)n + (size_t)j0;
			const float *xb = x + j0;
			float acc = 0.0f;
			int j;

			for (j = 0; j < jlen; j++)
				acc += (float)row[j] * xb[j];
			y[i] += acc * scale;
		}
	}
}

float
KFN(minixai_quantize_int8)(int8_t *restrict dst, const float *restrict src,
	size_t n)
{
	float amax = 0.0f;
	float scale;
	size_t i;

	for (i = 0; i < n; i++) {
		float a = src[i] < 0.0f ? -src[i] : src[i];
		if (a > amax)
			amax = a;
	}

	scale = amax == 0.0f ? 1.0f : amax / 127.0f;

	for (i = 0; i < n; i++) {
		float v = src[i] / scale;
		int q = (int)(v < 0.0f ? v - 0.5f : v + 0.5f);

		if (q > 127)
			q = 127;
		if (q < -127)
			q = -127;
		dst[i] = (int8_t)q;
	}

	return scale;
}

/*
 * GEMV ternario: y[i] = (pos - neg) * scale[i], com pos/neg a acumularem
 * apenas somas de x[j]. Nenhuma multiplicacao dentro do laco interno.
 */
void
KFN(minixai_gemv_ternary)(float *restrict y, const int8_t *restrict w,
	const float *restrict scale, const float *restrict x, int m, int n)
{
	int i, j;

	if (m <= 0 || n <= 0)
		return;

	for (i = 0; i < m; i++) {
		const int8_t *row = w + (size_t)i * (size_t)n;
		float pos = 0.0f;
		float neg = 0.0f;

		for (j = 0; j < n; j++) {
			int8_t wv = row[j];
			float xv = x[j];

			/* {-1,0,+1}: so selecciona o sinal, nunca multiplica. */
			pos += (wv > 0) ? xv : 0.0f;
			neg += (wv < 0) ? xv : 0.0f;
		}
		y[i] = (pos - neg) * scale[i];
	}
}

int
KFN(minixai_quantize_ternary)(int8_t *restrict dst, float *restrict scale,
	const float *restrict src, int rows, int cols)
{
	int i, j;

	if (dst == NULL || scale == NULL || src == NULL || rows <= 0 ||
	    cols <= 0)
		return -1;

	for (i = 0; i < rows; i++) {
		const float *row = src + (size_t)i * (size_t)cols;
		int8_t *out = dst + (size_t)i * (size_t)cols;
		float sum = 0.0f;
		float gamma;

		for (j = 0; j < cols; j++)
			sum += row[j] < 0.0f ? -row[j] : row[j];
		gamma = sum / (float)cols;
		if (gamma <= 0.0f)
			gamma = 1.0f;
		scale[i] = gamma;

		for (j = 0; j < cols; j++) {
			float v = row[j] / gamma;
			int q = (int)(v < 0.0f ? v - 0.5f : v + 0.5f);

			if (q > 1)
				q = 1;
			if (q < -1)
				q = -1;
			out[j] = (int8_t)q;
		}
	}
	return 0;
}

float
KFN(minixai_softplus)(float x)
{
	/* log(1 + e^x), estavel para |x| grande. */
	if (x > 20.0f)
		return x;
	if (x < -20.0f)
		return expf(x);
	return log1pf(expf(x));
}

float
KFN(minixai_silu)(float x)
{
	return x / (1.0f + expf(-x));
}

void
KFN(minixai_softplus_vec)(float *v, size_t n)
{
	size_t i;

	for (i = 0; i < n; i++)
		v[i] = KFN(minixai_softplus)(v[i]);
}

void
KFN(minixai_silu_vec)(float *v, size_t n)
{
	size_t i;

	for (i = 0; i < n; i++)
		v[i] = KFN(minixai_silu)(v[i]);
}

void
KFN(minixai_softmax)(float *v, size_t n)
{
	float mx;
	float sum = 0.0f;
	size_t i;

	if (n == 0)
		return;
	mx = v[0];
	for (i = 1; i < n; i++)
		if (v[i] > mx)
			mx = v[i];
	for (i = 0; i < n; i++) {
		v[i] = expf(v[i] - mx);
		sum += v[i];
	}
	if (sum != 0.0f)
		for (i = 0; i < n; i++)
			v[i] /= sum;
}

#undef KFN
#undef MINIXAI_GEMV_TILE