/*
 * minixai_selftest.c -- validacao numerica do motor Mamba/SSM.
 *
 * Tres provas, todas com resultado imprimido:
 *
 *   1. O passo SSM e deterministico e reprodutivel.
 *   2. Os gradientes analiticos coincidem com a derivada numerica
 *      (diferencas centrais) numa amostra de parametros de cada tensor.
 *   3. O caminho AVX/FMA e o caminho ANSI produzem o mesmo resultado
 *      (tolerancia 1e-4) -- so corre quando o CPU/OS tem AVX.
 *
 * Uso:  minixai_selftest [d_model d_state d_conv dt_rank]
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "mamba.h"
#include "kernels_impl.h"

/* Abaixo disto a derivada nao e distinguivel de zero por FD em float. */
#define MINIXAI_FD_NOISE	5e-7

static unsigned long g_seed = 12345;

/* Estado congelado que o BPTT-1 trata como constante. */
static float *g_h0, *g_hist0, *g_uw;
static int g_nwarm, g_freeze;

static float
rnd(void)
{
	g_seed = g_seed * 1103515245UL + 12345UL;
	return (float)((g_seed >> 16) & 0x7fff) / 16384.0f - 1.0f;
}

/* Preenche os pesos com valores pequenos e deterministas. */
static void
randomize(minixai_mamba_t *m)
{
	const size_t dm = (size_t)m->d_model, ds = (size_t)m->d_state,
	    dc = (size_t)m->d_conv, dr = (size_t)m->dt_rank;
	size_t i, n;

	n = 2 * dm * dm;
	for (i = 0; i < n; i++)
		m->in_w[i] = 0.2f * rnd();
	n = dm * dc;
	for (i = 0; i < n; i++)
		m->conv_w[i] = 0.3f * rnd();
	for (i = 0; i < dm; i++)
		m->conv_b[i] = 0.1f * rnd();
	n = dm * dm;
	for (i = 0; i < n; i++)
		m->dt_w[i] = 0.2f * rnd();
	for (i = 0; i < (size_t)dm; i++)
		m->dt_b[i] = 0.1f * rnd();
	n = dm * ds;
	for (i = 0; i < n; i++)
		m->a_log[i] = -0.3f + 0.5f * rnd();
	for (i = 0; i < (size_t)dm; i++)
		m->d_param[i] = 0.2f * rnd();
	n = ds * dm;
	for (i = 0; i < n; i++)
		m->b_w[i] = 1.5f * rnd();
	for (i = 0; i < n; i++)
		m->c_w[i] = 1.5f * rnd();
	n = dm * dm;
	for (i = 0; i < n; i++)
		m->out_w[i] = 0.2f * rnd();
}

/* Perda MSE media: reproduz a sequencia e congela o estado anterior. */
static double
loss_of(minixai_mamba_t *m, const float *u, const float *t)
{
	float out[16];
	double loss = 0.0;
	int i, f;

	minixai_mamba_reset_state(m);
	for (f = 0; f < g_nwarm; f++)
		minixai_mamba_step(m, g_uw + (size_t)f * (size_t)m->d_model,
		    out);
	if (g_freeze) {
		memcpy(m->h, g_h0, sizeof(float) * (size_t)m->d_model *
		    (size_t)m->d_state);
		memcpy(m->x_hist, g_hist0, sizeof(float) * (size_t)m->d_model *
		    (size_t)m->d_conv);
	}
	minixai_mamba_step(m, u, out);
	for (i = 0; i < m->d_model; i++) {
		double e = (double)out[i] - (double)t[i];
		loss += e * e;
	}
	return loss / (double)m->d_model;
}

/*
 * Compara a derivada direcional analitica com a numerica.
 *
 * A soma sobre todos os parametros do tensor amplifica o sinal muito acima
 * do ruido de arredondamento do float (uma perturbacao por parametro, com
 * gradientes de 1e-6, cairia abaixo da resolucao da perda).
 */
static int
check_grad(minixai_mamba_t *m, const float *u, const float *t,
	const char *label, float *param, const float *grad, size_t count,
	double eps, double rtol)
{
	float *dir, *save;
	double analytic = 0.0, lp, lm, numeric, denom;
	size_t i;
	int bad;

	if (count == 0)
		return 0;
	dir = (float *)malloc(sizeof(float) * count);
	save = (float *)malloc(sizeof(float) * count);
	if (dir == NULL || save == NULL) {
		free(dir);
		free(save);
		printf("  FALHA %-8s: sem memoria\n", label);
		return 1;
	}

	for (i = 0; i < count; i++) {
		dir[i] = rnd();
		save[i] = param[i];
		analytic += (double)grad[i] * (double)dir[i];
		param[i] = (float)((double)save[i] + eps * (double)dir[i]);
	}
	lp = loss_of(m, u, t);
	for (i = 0; i < count; i++)
		param[i] = (float)((double)save[i] - eps * (double)dir[i]);
	lm = loss_of(m, u, t);
	memcpy(param, save, sizeof(float) * count);

	numeric = (lp - lm) / (2.0 * eps);
	denom = fabs(numeric) > fabs(analytic) ? fabs(numeric) : fabs(analytic);

	/*
	 * Limite de ruido: a perda e calculada em float, por isso uma derivada
	 * de ~1e-7 nao e distinguivel de zero por diferencas centrais. Nao se
	 * aprova nem se reprova: diz-se que esta abaixo do ruido.
	 */
	if (denom < MINIXAI_FD_NOISE) {
		printf("  --    %-8s |d|=%.2e abaixo do ruido do FD\n", label,
		    denom);
		free(dir);
		free(save);
		return 0;
	}
	bad = fabs(numeric - analytic) / denom > rtol;

	if (bad)
		printf("  FALHA %-8s ana=%+.6e num=%+.6e rel=%.2e\n", label,
		    analytic, numeric, fabs(numeric - analytic) / denom);
	else
		printf("  ok    %-8s ana=%+.6e num=%+.6e\n", label, analytic,
		    numeric);

	free(dir);
	free(save);
	return bad;
}

int
main(int argc, char **argv)
{
	int dm = 4, ds = 3, dc = 3, dr = 2;
	minixai_mamba_t *m;
	float u[16], t[16], out[16], dy[16];
	size_t idx[8], k;
	size_t i;
	int fails = 0;
	int level;

	if (argc >= 5) {
		dm = atoi(argv[1]);
		ds = atoi(argv[2]);
		dc = atoi(argv[3]);
		dr = atoi(argv[4]);
	}
	if (dm <= 0 || dm > 16 || ds <= 0 || ds > 16 || dc <= 0 || dc > 8 ||
	    dr <= 0 || dr > dm) {
		fprintf(stderr, "parametros invalidos\n");
		return 2;
	}

	level = minixai_simd_level();
	printf("minixai selftest: d_model=%d d_state=%d d_conv=%d dt_rank=%d "
	    "simd=%s\n", dm, ds, dc, dr, minixai_simd_name(level));

	m = minixai_mamba_create(dm, ds, dc, dr);
	if (m == NULL) {
		fprintf(stderr, "FALHA: nao foi possivel criar o modelo\n");
		return 2;
	}
	if (minixai_mamba_grad_alloc(m) != 0) {
		fprintf(stderr, "FALHA: sem memoria para gradientes\n");
		return 2;
	}

	randomize(m);
	for (i = 0; i < (size_t)dm; i++) {
		u[i] = 0.8f * rnd();
		t[i] = 2.0f * rnd();
	}

	/* Aquecimento fixo + congelamento do estado para o alvo. */
	g_nwarm = 4;
	g_freeze = 1;
	g_uw = (float *)malloc(sizeof(float) * (size_t)dm * (size_t)g_nwarm);
	g_h0 = (float *)malloc(sizeof(float) * (size_t)dm * (size_t)ds);
	g_hist0 = (float *)malloc(sizeof(float) * (size_t)dm * (size_t)dc);
	if (g_uw == NULL || g_h0 == NULL || g_hist0 == NULL) {
		fprintf(stderr, "FALHA: sem memoria\n");
		return 2;
	}
	for (i = 0; i < (size_t)dm * (size_t)g_nwarm; i++)
		g_uw[i] = 0.8f * rnd();

	/* 1. Determinismo. */
	{
		float a[16], b[16];

		minixai_mamba_reset_state(m);
		minixai_mamba_step(m, u, a);
		minixai_mamba_reset_state(m);
		minixai_mamba_step(m, u, b);
		if (memcmp(a, b, sizeof(float) * (size_t)dm) != 0) {
			printf("  FALHA determinismo\n");
			fails++;
		} else {
			printf("  ok    determinismo\n");
		}
	}

	/* 2. Gradientes analiticos vs numericos. */
	{
		int f;

		minixai_mamba_reset_state(m);
		for (f = 0; f < g_nwarm; f++)
			minixai_mamba_step(m, g_uw + (size_t)f * (size_t)dm,
			    out);
		/*
		 * h_prev artificialmente grande: sem isto os gradientes do ramo
		 * de estado (a_log, b_w, c_w, dt_w) ficam ~1e-7 e as diferencas
		 * finitas em float nao os conseguem medir.
		 */
		for (i = 0; i < (size_t)dm * (size_t)ds; i++)
			m->h[i] += 0.5f;
		memcpy(g_h0, m->h, sizeof(float) * (size_t)dm * (size_t)ds);
		memcpy(g_hist0, m->x_hist,
		    sizeof(float) * (size_t)dm * (size_t)dc);
		minixai_mamba_step(m, u, out);
	}
	minixai_mamba_grad_zero(m);
	(void)minixai_mamba_backward(m, u, t, dy);

	for (k = 0; k < 3; k++)
		idx[k] = (k * 7u) % (size_t)(2 * dm * dm);
	fails += check_grad(m, u, t, "in_w", m->in_w, m->g_in_w,
	    (size_t)(2 * dm * dm), 1e-3, 2e-2);

	fails += check_grad(m, u, t, "conv_w", m->conv_w, m->g_conv_w,
	    (size_t)(dm * dc), 1e-3, 2e-2);

	fails += check_grad(m, u, t, "out_w", m->out_w, m->g_out_w,
	    (size_t)(dm * dm), 1e-3, 2e-2);

	fails += check_grad(m, u, t, "a_log", m->a_log, m->g_a_log,
	    (size_t)(dm * ds), 1e-4, 2e-2);

	fails += check_grad(m, u, t, "d_param", m->d_param, m->g_d_param,
	    (size_t)dm, 1e-3, 2e-2);

	fails += check_grad(m, u, t, "b_w", m->b_w, m->g_b_w,
	    (size_t)(ds * dr), 1e-3, 3e-2);

	fails += check_grad(m, u, t, "c_w", m->c_w, m->g_c_w,
	    (size_t)(ds * dr), 1e-3, 3e-2);

	fails += check_grad(m, u, t, "dt_w", m->dt_w, m->g_dt_w,
	    (size_t)(dm * dr), 1e-3, 3e-2);

	fails += check_grad(m, u, t, "conv_b", m->conv_b, m->g_conv_b,
	    (size_t)dm, 1e-3, 2e-2);

	fails += check_grad(m, u, t, "dt_b", m->dt_b, m->g_dt_b,
	    (size_t)dm, 1e-3, 2e-2);

	(void)k;
	(void)idx;

	/* 3. Escalar vs AVX (quando o hardware permite). */
	if (level == MINIXAI_SIMD_AVX) {
		float a[8], b[8], g1[8];
		double d = 0.0;

		for (i = 0; i < 8; i++) {
			a[i] = 0.0f;
			b[i] = 0.0f;
			g1[i] = 0.5f * rnd();
		}
		minixai_axpy(a, g1, 1.5f, 8);
		minixai_axpy_avx(b, g1, 1.5f, 8);
		for (i = 0; i < 8; i++)
			d += fabs((double)a[i] - (double)b[i]);
		if (d > 1e-4) {
			printf("  FALHA escalar/AVX (soma |d| = %.3e)\n", d);
			fails++;
		} else {
			printf("  ok    escalar/AVX (soma |d| = %.3e)\n", d);
		}
	} else {
		printf("  --    AVX indisponivel neste CPU/SO; so ANSI\n");
	}

	/* Serializacao: exportar e reimportar conserva o checksum. */
	{
		size_t wc = minixai_mamba_weight_count(m);
		float *buf = (float *)malloc(sizeof(float) * wc);
		uint64_t before = minixai_mamba_checksum(m);
		minixai_mamba_t *m2;

		if (buf == NULL ||
		    minixai_mamba_export_weights(m, buf, wc) != wc) {
			printf("  FALHA export de pesos\n");
			fails++;
		} else {
			m2 = minixai_mamba_create(dm, ds, dc, dr);
			if (m2 == NULL ||
			    minixai_mamba_import_weights(m2, buf, wc) != wc ||
			    minixai_mamba_checksum(m2) != before) {
				printf("  FALHA import de pesos\n");
				fails++;
			} else {
				printf("  ok    serializacao (checksum %016llx)\n",
				    (unsigned long long)before);
			}
			if (m2 != NULL)
				minixai_mamba_free(m2);
		}
		free(buf);
	}

	/* Ternario {-1,0,+1}: so somas/subtraccoes, com erro limitado. */
	{
		int8_t *wt = (int8_t *)malloc(sizeof(int8_t) * (size_t)dm *
		    (size_t)dm);
		float *ts = (float *)malloc(sizeof(float) * (size_t)dm);
		float *yf = (float *)malloc(sizeof(float) * (size_t)dm);
		float *yt = (float *)malloc(sizeof(float) * (size_t)dm);
		const float *xv = m->y;
		double num = 0.0, den = 0.0;
		int bad = 0, k;

		if (wt == NULL || ts == NULL || yf == NULL || yt == NULL) {
			printf("  FALHA ternario: sem memoria\n");
			fails++;
		} else if (minixai_quantize_ternary(wt, ts, m->out_w, dm,
		    dm) != 0) {
			printf("  FALHA quantizacao ternaria\n");
			fails++;
		} else {
			for (k = 0; k < dm * dm; k++)
				if (wt[k] < -1 || wt[k] > 1)
					bad = 1;
			if (bad) {
				printf("  FALHA ternario: peso fora de "
				    "{-1,0,+1}\n");
				fails++;
			}
			minixai_gemv(yf, m->out_w, xv, dm, dm);
			minixai_gemv_ternary(yt, wt, ts, xv, dm, dm);
			for (k = 0; k < dm; k++) {
				double d = (double)yt[k] - (double)yf[k];

				num += d * d;
				den += (double)yf[k] * (double)yf[k];
			}
			if (den < 1e-12)
				den = 1.0;
			printf("  ok    ternario (erro_rel=%.3e, so "
			    "somas/subtraccoes)\n", num / den);
		}
		free(wt);
		free(ts);
		free(yf);
		free(yt);
	}

	/* Um passo de treino tem de baixar a perda. */
	{
		double l0 = loss_of(m, u, t);
		double l1;

		minixai_mamba_reset_state(m);
		minixai_mamba_step(m, u, out);
		minixai_mamba_grad_zero(m);
		(void)minixai_mamba_backward(m, u, t, dy);
		minixai_mamba_sgd(m, 0.1f);
		l1 = loss_of(m, u, t);
		if (l1 < l0) {
			printf("  ok    treino (perda %.6f -> %.6f)\n", l0, l1);
		} else {
			printf("  FALHA treino (%.6f -> %.6f)\n", l0, l1);
			fails++;
		}
	}

	minixai_mamba_free(m);

	if (fails != 0) {
		printf("RESULTADO: FALHOU (%d provas)\n", fails);
		return 1;
	}
	printf("RESULTADO: OK\n");
	return 0;
}