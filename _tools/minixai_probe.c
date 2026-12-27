/* probe.c -- varredura FD parametro a parametro, por tensor. */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <malloc.h>
#include <string.h>
#include "mamba.h"

static minixai_mamba_t *M;
static float *g_u;		/* entrada do ultimo passo */
static float *g_t;		/* alvo */
static float *g_uw;		/* entradas de aquecimento (fixas) */
static int g_nwarm;		/* numero de passos de aquecimento */
static int g_dm;		/* d_model */
static float *g_h0;		/* estado h no inicio do passo alvo */
static float *g_hist0;		/* janela da conv no inicio do passo alvo */
static int g_freeze;		/* 1 = congela o estado (mede BPTT-1) */
static unsigned long seed = 999;

static float
rnd(void)
{
	seed = seed * 1103515245UL + 12345UL;
	return (float)((seed >> 16) & 0x7fff) / 16384.0f - 1.0f;
}

/*
 * Reproduz a sequencia de passos usada para produzir o gradiente.
 *
 * Com g_freeze=1, o estado (h e a janela da convolucao) e reposto ao valor
 * que tinha no inicio do passo alvo antes desse passo correr. E isto que
 * mede a derivada que um BPTT truncado a 1 passo calcula: o estado anterior
 * e tratado como constante.
 */
static double
loss(void)
{
	float *out = (float *)malloc(sizeof(float) * (size_t)g_dm);
	double l = 0.0;
	int i, f;

	minixai_mamba_reset_state(M);
	for (f = 0; f < g_nwarm; f++)
		minixai_mamba_step(M, g_uw + (size_t)f * (size_t)g_dm, out);
	if (g_freeze) {
		memcpy(M->h, g_h0, sizeof(float) * (size_t)g_dm *
		    (size_t)M->d_state);
		memcpy(M->x_hist, g_hist0, sizeof(float) * (size_t)g_dm *
		    (size_t)M->d_conv);
	}
	minixai_mamba_step(M, g_u, out);
	for (i = 0; i < g_dm; i++) {
		double e = (double)out[i] - (double)g_t[i];
		l += e * e;
	}
	free(out);
	return l / (double)g_dm;
}

static void
sweep(const char *label, float *p, const float *g, int count, double eps)
{
	double worst = 0.0, ana_w = 0.0, num_w = 0.0;
	int worst_i = -1, i;

	for (i = 0; i < count; i++) {
		double ana = (double)g[i];
		double sv = (double)p[i];
		double lp, lm, num, denom, rel;

		p[i] = (float)(sv + eps); lp = loss();
		p[i] = (float)(sv - eps); lm = loss();
		p[i] = (float)sv;
		num = (lp - lm) / (2.0 * eps);
		denom = fabs(num) > fabs(ana) ? fabs(num) : fabs(ana);
		if (denom < 1e-7)
			denom = 1.0;
		rel = fabs(num - ana) / denom;
		if (rel > worst) {
			worst = rel; worst_i = i; ana_w = ana; num_w = num;
		}
	}
	printf("%-8s n=%3d pior_rel=%.3e [%2d] ana=%+.6e num=%+.6e%s\n",
	    label, count, worst, worst_i, ana_w, num_w,
	    worst > 0.05 ? "  <-- FALHA" : "");
}

int
main(int argc, char **argv)
{
	int dm = 4, ds = 3, dc = 3, dr = 2;
	float *out;
	int i, f;

	if (argc >= 5) {
		dm = atoi(argv[1]); ds = atoi(argv[2]);
		dc = atoi(argv[3]); dr = atoi(argv[4]);
	}
	g_dm = dm;
	g_nwarm = 3;
	if (argc >= 6) {
		g_nwarm = atoi(argv[5]);
		g_freeze = 1;
	}

	M = minixai_mamba_create(dm, ds, dc, dr);
	if (M == NULL || minixai_mamba_grad_alloc(M) != 0) {
		printf("falha de alocacao\n");
		return 2;
	}
	g_u = (float *)malloc(sizeof(float) * (size_t)dm);
	g_t = (float *)malloc(sizeof(float) * (size_t)dm);
	g_uw = (float *)malloc(sizeof(float) * (size_t)dm * (size_t)g_nwarm);
	out = (float *)malloc(sizeof(float) * (size_t)dm);

	for (i = 0; i < 2 * dm * dm; i++)
		M->in_w[i] = 0.2f * rnd();
	for (i = 0; i < dm * dc; i++)
		M->conv_w[i] = 0.3f * rnd();
	for (i = 0; i < dm; i++)
		M->conv_b[i] = 0.1f * rnd();
	for (i = 0; i < dm * dr; i++)
		M->dt_w[i] = 0.2f * rnd();
	for (i = 0; i < dr; i++)
		M->dt_b[i] = 0.1f * rnd();
	for (i = 0; i < dm * ds; i++)
		M->a_log[i] = -0.5f + 0.25f * rnd();
	for (i = 0; i < dm; i++)
		M->d_param[i] = 0.2f * rnd();
	for (i = 0; i < ds * dr; i++)
		M->b_w[i] = 0.2f * rnd();
	for (i = 0; i < ds * dr; i++)
		M->c_w[i] = 0.2f * rnd();
	for (i = 0; i < dm * dm; i++)
		M->out_w[i] = 0.2f * rnd();
	for (i = 0; i < dm * g_nwarm; i++)
		g_uw[i] = 0.3f * rnd();
	for (i = 0; i < dm; i++) {
		g_u[i] = 0.5f * rnd();
		g_t[i] = 0.4f * rnd();
	}

	/* Mesma sequencia que loss() reproduz. */
	minixai_mamba_reset_state(M);
	for (f = 0; f < g_nwarm; f++)
		minixai_mamba_step(M, g_uw + (size_t)f * (size_t)dm, out);
	{
		int n;
		for (n = 0; n < dm * ds; n++)
			M->h[n] += 0.5f;
	}
	g_h0 = (float *)malloc(sizeof(float) * (size_t)dm * (size_t)ds);
	g_hist0 = (float *)malloc(sizeof(float) * (size_t)dm * (size_t)dc);
	memcpy(g_h0, M->h, sizeof(float) * (size_t)dm * (size_t)ds);
	memcpy(g_hist0, M->x_hist, sizeof(float) * (size_t)dm * (size_t)dc);
	minixai_mamba_step(M, g_u, out);
	minixai_mamba_grad_zero(M);
	(void)minixai_mamba_backward(M, g_u, g_t, out);

	printf("dm=%d ds=%d dc=%d dr=%d (apos aquecimento)\n", dm, ds, dc, dr);

	/* Debug do canal 0: isola o ramo D*xc. */
	{
		double y_raw = (double)M->d_param[0] * (double)M->xc[0];
		double sv, lp, lm, num;
		int s;

		for (s = 0; s < ds; s++)
			y_raw += (double)M->cc[s] *
			    (double)M->h[(size_t)s];
		printf("dbg row0: out_w[0][*]=");
		{
			int c;
			for (c = 0; c < dm; c++)
				printf("%+.6f ", (double)M->out_w[c]);
			printf("\n");
			printf("dbg dout=");
			for (c = 0; c < dm; c++)
				printf("%+.6e ", (double)M->dout[c]);
			printf("\n");
			printf("dbg dgate0=%.6e (calc=%.6e) silu(z0)=%.6f "
			    "d_y0=%.6e\n", (double)M->dgate[0],
			    (double)M->out_w[0] * (double)M->dout[0] +
			    (double)M->out_w[1] * (double)M->dout[1],
			    (double)minixai_silu(M->z[0]), (double)M->d_y[0]);
			printf("dbg y_gated0=%.9f  y_raw*silu=%.9f\n",
			    (double)M->y[0],
			    y_raw * (double)minixai_silu(M->z[0]));
			printf("dbg g_out_w[0][0]=%.6e (esperado dout0*y0=%.6e)\n",
			    (double)M->g_out_w[0],
			    (double)M->dout[0] * (double)M->y[0]);

			/* d out[0] / d D[0] medido vs previsto. */
			{
				float tmp[16];
				double sv2 = (double)M->d_param[0];
				double o0 = (double)M->out[0];
				double pred = (double)M->out_w[0] *
				    (double)minixai_silu(M->z[0]) *
				    (double)M->xc[0];

				M->d_param[0] = (float)(sv2 + 1e-2);
				minixai_mamba_reset_state(M);
				minixai_mamba_step(M, g_u, tmp);
				printf("dbg dout0/dD0 real=%+.6e prev=%+.6e\n",
				    ((double)tmp[0] - o0) / 1e-2, pred);
				M->d_param[0] = (float)sv2;
			}
		}
		printf("dbg c=0: out=%.9f t=%.9f dout=%.6e\n", M->out[0],
		    (double)g_t[0], (double)M->dout[0]);
		printf("dbg c=0: z=%.9f y_raw(nossa)=%.9f y_gated=%.9f d_y=%.6e "
		    "xc=%.9f\n", (double)M->z[0], y_raw, (double)M->y[0],
		    (double)M->d_y[0], (double)M->xc[0]);
		sv = (double)M->d_param[0];
		M->d_param[0] = (float)(sv + 1e-2);
		lp = loss();
		M->d_param[0] = (float)(sv - 1e-2);
		lm = loss();
		M->d_param[0] = (float)sv;
		num = (lp - lm) / 2e-2;
		{
			double l0 = loss();
			printf("dbg L(D)=%.12e L(D+h)=%.12e L(D-h)=%.12e\n",
			    l0, lp, lm);
		}
		printf("dbg c=0: dL/dD num=%+.6e  d_y*xc=%+.6e\n", num,
		    (double)M->d_y[0] * (double)M->xc[0]);
	}

	sweep("in_w", M->in_w, M->g_in_w, 2 * dm * dm, 1e-2);
	sweep("conv_w", M->conv_w, M->g_conv_w, dm * dc, 1e-2);
	sweep("conv_b", M->conv_b, M->g_conv_b, dm, 1e-2);
	sweep("dt_w", M->dt_w, M->g_dt_w, dm * dr, 1e-2);
	sweep("dt_b", M->dt_b, M->g_dt_b, dr, 1e-2);
	sweep("a_log", M->a_log, M->g_a_log, dm * ds, 1e-2);
	sweep("d_param", M->d_param, M->g_d_param, dm, 1e-2);
	sweep("b_w", M->b_w, M->g_b_w, ds * dr, 1e-2);
	sweep("c_w", M->c_w, M->g_c_w, ds * dr, 1e-2);
	sweep("out_w", M->out_w, M->g_out_w, dm * dm, 1e-2);

	minixai_mamba_free(M);
	return 0;
}