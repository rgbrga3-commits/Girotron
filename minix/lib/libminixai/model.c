/*
 * model.c -- logica do modelo Mamba/SSM (passo, treino, serializacao).
 *
 * Os kernels numericos vivem em kernels.inc, instanciados duas vezes
 * (kernels_scalar.c e kernels_avx.c) e escolhidos por dispatch.c. Este
 * ficheiro so chama os nomes publicos (minixai_gemv, minixai_axpy, ...).
 */
#include <string.h>
#include <math.h>
#include <stdlib.h>

#include "mamba.h"

/* --------------------------------------------------------------------- *
 * Modelo Mamba: alocacao
 * --------------------------------------------------------------------- */

static void *
zalloc(size_t count, size_t size)
{
	size_t bytes = count * size;
	void *p = malloc(bytes == 0 ? 1 : bytes);

	if (p != NULL)
		memset(p, 0, bytes);
	return p;
}

#define ALLOC_FIELD(field, count)					\
	do {								\
		m->field = (float *)zalloc((size_t)(count), sizeof(float)); \
		if (m->field == NULL)					\
			goto fail;					\
	} while (0)

minixai_mamba_t *
minixai_mamba_create(int d_model, int d_state, int d_conv, int dt_rank)
{
	minixai_mamba_t *m;

	if (d_model <= 0 || d_state <= 0 || d_conv <= 0 || dt_rank <= 0)
		return NULL;
	if (d_conv > 16 || dt_rank > d_model)
		return NULL;

	m = (minixai_mamba_t *)zalloc(1, sizeof(*m));
	if (m == NULL)
		return NULL;

	m->d_model = d_model;
	m->d_state = d_state;
	m->d_conv = d_conv;
	m->dt_rank = dt_rank;
	m->simd = minixai_simd_level();

	/* Pesos. */
	ALLOC_FIELD(in_w, 2 * d_model * d_model);
	ALLOC_FIELD(conv_w, d_model * d_conv);
	ALLOC_FIELD(conv_b, d_model);
	ALLOC_FIELD(dt_w, d_model * d_model);
	ALLOC_FIELD(dt_b, d_model);
	ALLOC_FIELD(a_log, d_model * d_state);
	ALLOC_FIELD(d_param, d_model);
	ALLOC_FIELD(b_w, d_state * d_model);
	ALLOC_FIELD(c_w, d_state * d_model);
	ALLOC_FIELD(out_w, d_model * d_model);

	/* Estado e trabalho. */
	ALLOC_FIELD(x_hist, d_model * d_conv);
	ALLOC_FIELD(h, d_model * d_state);
	ALLOC_FIELD(h_prev, d_model * d_state);
	ALLOC_FIELD(z, d_model);
	ALLOC_FIELD(xc, d_model);
	ALLOC_FIELD(xs, 2 * d_model);
	ALLOC_FIELD(delta, d_model);
	ALLOC_FIELD(dt_pre, d_model);
	ALLOC_FIELD(bb, d_state);
	ALLOC_FIELD(cc, d_state);
	ALLOC_FIELD(y, d_model);
	ALLOC_FIELD(out, d_model);

	m->quant = MINIXAI_QUANT_FP32;

	return m;

fail:
	minixai_mamba_free(m);
	return NULL;
}

#undef ALLOC_FIELD

void
minixai_mamba_free(minixai_mamba_t *m)
{
	if (m == NULL)
		return;

	free(m->in_w);   free(m->conv_w);  free(m->conv_b); free(m->dt_w);
	free(m->dt_b);   free(m->a_log);   free(m->d_param); free(m->b_w);
	free(m->c_w);    free(m->out_w);
	free(m->x_hist); free(m->h);       free(m->h_prev);  free(m->z);
	free(m->xc);
	free(m->xs);     free(m->delta);   free(m->dt_pre); free(m->bb);
	free(m->cc);
	free(m->y);      free(m->out);
	free(m->g_in_w); free(m->g_conv_w); free(m->g_conv_b);
	free(m->g_dt_w); free(m->g_dt_b);   free(m->g_a_log);
	free(m->g_d_param); free(m->g_b_w); free(m->g_c_w);
	free(m->g_out_w);
	free(m->dout);   free(m->dgate);   free(m->d_z);    free(m->d_y);
	free(m->d_xc);   free(m->d_preconv); free(m->d_dt);
	free(m->d_rvec); free(m->d_bb);
	free(m->in_w_t);  free(m->in_w_ts);
	free(m->out_w_t); free(m->out_w_ts);
	free(m->in_w_i8); free(m->out_w_i8);
	free(m);
}

void
minixai_mamba_reset_state(minixai_mamba_t *m)
{
	if (m == NULL)
		return;
	memset(m->x_hist, 0, sizeof(float) * (size_t)m->d_model *
	    (size_t)m->d_conv);
	memset(m->h, 0, sizeof(float) * (size_t)m->d_model *
	    (size_t)m->d_state);
}

/* --------------------------------------------------------------------- *
 * Modos de quantizacao do forward
 * --------------------------------------------------------------------- */

static void *
zalloc8(size_t count)
{
	void *p = malloc(count == 0 ? 1 : count);

	if (p != NULL)
		memset(p, 0, count);
	return p;
}

int
minixai_mamba_requantize(minixai_mamba_t *m)
{
	const int dm = m->d_model;

	if (m == NULL)
		return -1;
	if (m->quant == MINIXAI_QUANT_FP32)
		return 0;

	if (m->quant == MINIXAI_QUANT_TERNARY) {
		if (m->in_w_t == NULL) {
			m->in_w_t = (int8_t *)zalloc8((size_t)(2 * dm * dm));
			m->in_w_ts = (float *)zalloc((size_t)(2 * dm),
			    sizeof(float));
			m->out_w_t = (int8_t *)zalloc8((size_t)(dm * dm));
			m->out_w_ts = (float *)zalloc((size_t)dm,
			    sizeof(float));
			if (m->in_w_t == NULL || m->in_w_ts == NULL ||
			    m->out_w_t == NULL || m->out_w_ts == NULL)
				return -1;
		}
		if (minixai_quantize_ternary(m->in_w_t, m->in_w_ts,
		    m->in_w, 2 * dm, dm) != 0)
			return -1;
		if (minixai_quantize_ternary(m->out_w_t, m->out_w_ts,
		    m->out_w, dm, dm) != 0)
			return -1;
		return 0;
	}

	/* INT8 */
	if (m->in_w_i8 == NULL) {
		m->in_w_i8 = (int8_t *)zalloc8((size_t)(2 * dm * dm));
		m->out_w_i8 = (int8_t *)zalloc8((size_t)(dm * dm));
		if (m->in_w_i8 == NULL || m->out_w_i8 == NULL)
			return -1;
	}
	m->in_w_i8_scale = minixai_quantize_int8(m->in_w_i8, m->in_w,
	    (size_t)(2 * dm * dm));
	m->out_w_i8_scale = minixai_quantize_int8(m->out_w_i8, m->out_w,
	    (size_t)(dm * dm));
	return 0;
}

int
minixai_mamba_set_quant_mode(minixai_mamba_t *m, int mode)
{
	int previous;

	if (m == NULL)
		return -1;
	if (mode != MINIXAI_QUANT_FP32 && mode != MINIXAI_QUANT_INT8 &&
	    mode != MINIXAI_QUANT_TERNARY)
		return -1;

	previous = m->quant;
	m->quant = mode;
	if (minixai_mamba_requantize(m) != 0) {
		m->quant = previous;
		return -1;
	}
	return 0;
}

int
minixai_mamba_quant_mode(const minixai_mamba_t *m)
{
	return m == NULL ? MINIXAI_QUANT_FP32 : m->quant;
}

/* --------------------------------------------------------------------- *
 * Passo SSM linear: O(d_model * d_state), zero atencao
 * --------------------------------------------------------------------- */

int
minixai_mamba_step(minixai_mamba_t *m, const float *u, float *out)
{
	int d, s, k;
	const int dm = m->d_model;
	const int ds = m->d_state;
	const int dc = m->d_conv;

	if (m == NULL || u == NULL || out == NULL)
		return -1;

	/* 1. Projecao de entrada: xz = W_in * u  (2*dm saidas: z e x).
	 *
	 * O modo e escolhido por modelo/tensor, nunca dentro do laco. Em
	 * TERNARY o kernel so soma e subtrai (ver minixai_gemv_ternary).
	 */
	if (m->quant == MINIXAI_QUANT_TERNARY && m->in_w_t != NULL)
		minixai_gemv_ternary(m->xs, m->in_w_t, m->in_w_ts, u,
		    2 * dm, dm);
	else if (m->quant == MINIXAI_QUANT_INT8 && m->in_w_i8 != NULL)
		minixai_gemv_int8(m->xs, m->in_w_i8, u, m->in_w_i8_scale,
		    2 * dm, dm);
	else
		minixai_gemv(m->xs, m->in_w, u, 2 * dm, dm);
	memcpy(m->z, m->xs, sizeof(float) * (size_t)dm);
	memcpy(m->xc, m->xs + dm, sizeof(float) * (size_t)dm);

	/*
	 * 2. Convolucao causal 1D (depthwise, kernel dc): o historico por canal
	 *    roda e o novo x entra no fim da janela. Causal por construcao.
	 */
	for (d = 0; d < dm; d++) {
		float *hist = m->x_hist + (size_t)d * (size_t)dc;
		float acc = m->conv_b[d];

		for (k = 0; k + 1 < dc; k++)
			hist[k] = hist[k + 1];
		hist[dc - 1] = m->xc[d];

		for (k = 0; k < dc; k++)
			acc += m->conv_w[(size_t)d * (size_t)dc + (size_t)k] *
			    hist[k];
		m->xc[d] = acc;
	}

	/*
	 * 3. Projeccoes selectivas (o nucleo do Mamba): delta, B e C dependem
	 *    da entrada xc. Projeccao full-rank por canal -- sem vector de rank
	 *    partilhado, para que cada gradiente seja local e exacto.
	 */
	for (d = 0; d < dm; d++) {
		float pre = m->dt_b[d];

		for (k = 0; k < dm; k++)
			pre += m->dt_w[(size_t)d * (size_t)dm + (size_t)k] *
			    m->xc[k];
		m->dt_pre[d] = pre;
		m->delta[d] = minixai_softplus(pre);
		if (m->delta[d] < 0.001f)
			m->delta[d] = 0.001f;
	}

	for (s = 0; s < ds; s++) {
		float bacc = 0.0f, cacc = 0.0f;

		for (k = 0; k < dm; k++) {
			bacc += m->b_w[(size_t)s * (size_t)dm + (size_t)k] *
			    m->xc[k];
			cacc += m->c_w[(size_t)s * (size_t)dm + (size_t)k] *
			    m->xc[k];
		}
		m->bb[s] = bacc;
		m->cc[s] = cacc;
	}

	/* 5. Recorrencia: h_t = A_bar*h_{t-1} + B_bar*x_t ; y = C.h + D*x. */
	memcpy(m->h_prev, m->h, sizeof(float) * (size_t)dm * (size_t)ds);
	for (d = 0; d < dm; d++) {
		float dt = m->delta[d];
		float yacc = 0.0f;

		for (s = 0; s < ds; s++) {
			size_t idx = (size_t)d * (size_t)ds + (size_t)s;
			float a = -expf(m->a_log[idx]);
			float abar = expf(a * dt);
			float bbar = dt * m->bb[s];

			m->h[idx] = abar * m->h[idx] + bbar * m->xc[d];
			yacc += m->cc[s] * m->h[idx];
		}
		yacc += m->d_param[d] * m->xc[d];
		m->y[d] = yacc;
	}

	/* 6. Gate: g = y * silu(z); out = W_out * g. */
	for (d = 0; d < dm; d++)
		m->y[d] = m->y[d] * minixai_silu(m->z[d]);

	if (m->quant == MINIXAI_QUANT_TERNARY && m->out_w_t != NULL)
		minixai_gemv_ternary(out, m->out_w_t, m->out_w_ts, m->y,
		    dm, dm);
	else if (m->quant == MINIXAI_QUANT_INT8 && m->out_w_i8 != NULL)
		minixai_gemv_int8(out, m->out_w_i8, m->y,
		    m->out_w_i8_scale, dm, dm);
	else
		minixai_gemv(out, m->out_w, m->y, dm, dm);

	if (out != m->out)
		memcpy(m->out, out, sizeof(float) * (size_t)dm);
	return 0;
}

/* --------------------------------------------------------------------- *
 * Gradientes: alocacao e retropropagacao (BPTT truncado a 1 passo)
 * --------------------------------------------------------------------- */

int
minixai_mamba_grad_alloc(minixai_mamba_t *m)
{
	const int dm = m->d_model, ds = m->d_state, dc = m->d_conv;

	if (m == NULL)
		return -1;
	if (m->g_out_w != NULL)
		return 0;

	m->g_in_w = (float *)zalloc((size_t)(2 * dm * dm), sizeof(float));
	m->g_conv_w = (float *)zalloc((size_t)(dm * dc), sizeof(float));
	m->g_conv_b = (float *)zalloc((size_t)dm, sizeof(float));
	m->g_dt_w = (float *)zalloc((size_t)(dm * dm), sizeof(float));
	m->g_dt_b = (float *)zalloc((size_t)dm, sizeof(float));
	m->g_a_log = (float *)zalloc((size_t)(dm * ds), sizeof(float));
	m->g_d_param = (float *)zalloc((size_t)dm, sizeof(float));
	m->g_b_w = (float *)zalloc((size_t)(ds * dm), sizeof(float));
	m->g_c_w = (float *)zalloc((size_t)(ds * dm), sizeof(float));
	m->g_out_w = (float *)zalloc((size_t)(dm * dm), sizeof(float));

	m->dout = (float *)zalloc((size_t)dm, sizeof(float));
	m->dgate = (float *)zalloc((size_t)dm, sizeof(float));
	m->d_z = (float *)zalloc((size_t)dm, sizeof(float));
	m->d_y = (float *)zalloc((size_t)dm, sizeof(float));
	m->d_xc = (float *)zalloc((size_t)dm, sizeof(float));
	m->d_preconv = (float *)zalloc((size_t)dm, sizeof(float));
	m->d_dt = (float *)zalloc((size_t)dm, sizeof(float));
	m->d_rvec = (float *)zalloc((size_t)dm, sizeof(float));
	m->d_bb = (float *)zalloc((size_t)ds, sizeof(float));

	if (m->g_in_w == NULL || m->g_conv_w == NULL || m->g_conv_b == NULL ||
	    m->g_dt_w == NULL || m->g_dt_b == NULL || m->g_a_log == NULL ||
	    m->g_d_param == NULL || m->g_b_w == NULL || m->g_c_w == NULL ||
	    m->g_out_w == NULL || m->dout == NULL || m->dgate == NULL ||
	    m->d_z == NULL || m->d_y == NULL || m->d_xc == NULL ||
	    m->d_preconv == NULL ||
	    m->d_dt == NULL || m->d_rvec == NULL || m->d_bb == NULL)
		return -1;

	return 0;
}

void
minixai_mamba_grad_zero(minixai_mamba_t *m)
{
	const size_t dm = (size_t)m->d_model, ds = (size_t)m->d_state,
	    dc = (size_t)m->d_conv;

	if (m == NULL || m->g_out_w == NULL)
		return;

	memset(m->g_in_w, 0, sizeof(float) * 2 * dm * dm);
	memset(m->g_conv_w, 0, sizeof(float) * dm * dc);
	memset(m->g_conv_b, 0, sizeof(float) * dm);
	memset(m->g_dt_w, 0, sizeof(float) * dm * dm);
	memset(m->g_dt_b, 0, sizeof(float) * dm);
	memset(m->g_a_log, 0, sizeof(float) * dm * ds);
	memset(m->g_d_param, 0, sizeof(float) * dm);
	memset(m->g_b_w, 0, sizeof(float) * ds * dm);
	memset(m->g_c_w, 0, sizeof(float) * ds * dm);
	memset(m->g_out_w, 0, sizeof(float) * dm * dm);
}

/* Derivada de silu(x) = x*sigmoid(x). */
static float
dsilu(float x)
{
	float s = 1.0f / (1.0f + expf(-x));

	return s + x * s * (1.0f - s);
}

/*
 * No modo TERNARY o backward continua a usar os pesos FP32 (STE): os
 * gradientes que aqui se acumulam sao os do modelo denso, e e isso que
 * mantem o treino estavel. Nada neste ficheiro muda com o modo escolhido.
 */
float
minixai_mamba_backward(minixai_mamba_t *m, const float *u,
	const float *target, float *dy_out)
{
	const int dm = m->d_model, ds = m->d_state, dc = m->d_conv,
	    dr = m->dt_rank;
	float loss = 0.0f;
	int c, s, k, j;

	if (m == NULL || u == NULL || target == NULL || m->g_out_w == NULL)
		return 0.0f;

	for (j = 0; j < dm; j++) {
		float e = m->out[j] - target[j];
		loss += e * e;
		m->dout[j] = 2.0f * e / (float)dm;
	}
	loss /= (float)dm;
	if (dy_out != NULL)
		memcpy(dy_out, m->dout, sizeof(float) * (size_t)dm);

	memset(m->d_rvec, 0, sizeof(float) * (size_t)dr);
	memset(m->d_xc, 0, sizeof(float) * (size_t)dm);
	memset(m->d_dt, 0, sizeof(float) * (size_t)dm);
	memset(m->d_bb, 0, sizeof(float) * (size_t)ds);

	/* out = W_out * gated
	 *
	 * dL/dW_out[j][c] = dout[j]*gated[c]
	 * dL/dgated[c]    = sum_j W_out[j][c]*dout[j]   <-- coluna c, nao linha
	 */
	for (j = 0; j < dm; j++)
		m->dgate[j] = 0.0f;
	for (j = 0; j < dm; j++) {
		for (c = 0; c < dm; c++)
			m->g_out_w[(size_t)j * (size_t)dm + (size_t)c] +=
			    m->dout[j] * m->y[c];
		for (c = 0; c < dm; c++)
			m->dgate[c] +=
			    m->out_w[(size_t)j * (size_t)dm + (size_t)c] *
			    m->dout[j];
	}

	/* gated = y_raw * silu(z) */
	for (c = 0; c < dm; c++) {
		float y_raw = m->d_param[c] * m->xc[c];
		float sg = minixai_silu(m->z[c]);

		for (s = 0; s < ds; s++)
			y_raw += m->cc[s] *
			    m->h[(size_t)c * (size_t)ds + (size_t)s];

		m->d_y[c] = m->dgate[c] * sg;
		m->d_z[c] = m->dgate[c] * y_raw * dsilu(m->z[c]);
	}

	/* y = sum_s C[s]*h + D*xc ; h_t = A_bar*h_{t-1} + dt*B[s]*xc */
	/* y = sum_s C[s]*h + D*xc ; h_t = A_bar*h_{t-1} + dt*B[s]*xc */
	{
		float dcc[64];
		int s2;

		if (ds > 64)
			return 0.0f;
		memset(dcc, 0, sizeof(float) * (size_t)ds);

		for (c = 0; c < dm; c++) {
			m->g_d_param[c] += m->d_y[c] * m->xc[c];
			m->d_xc[c] += m->d_y[c] * m->d_param[c];

			for (s = 0; s < ds; s++) {
				size_t idx = (size_t)c * (size_t)ds + (size_t)s;
				float dt = m->delta[c];
				float a = -expf(m->a_log[idx]);
				float abar = expf(a * dt);
				float bbar = dt * m->bb[s];
				float dh = m->d_y[c] * m->cc[s];
				float dabar = dh * m->h_prev[idx];
				float dbbar = dh * m->xc[c];

				dcc[s] += m->d_y[c] * m->h[idx];
				m->d_xc[c] += dh * bbar;
				m->g_a_log[idx] += dabar * abar * dt *
				    (-expf(m->a_log[idx]));
				m->d_dt[c] += dabar * abar * a + dbbar * m->bb[s];
				m->d_bb[s] += dbbar * dt;
			}
		}

		/* dt_c = softplus(pre_c), com clamp: fora da zona linear a
		 * derivada e o sigmoide; na zona clampada e zero. */
		for (c = 0; c < dm; c++) {
			float sig = 1.0f / (1.0f + expf(-m->dt_pre[c]));

			if (m->delta[c] <= 0.001f)
				sig = 0.0f;
			m->d_dt[c] *= sig;
		}

		/* dt_w / dt_b */
		for (c = 0; c < dm; c++) {
			m->g_dt_b[c] += m->d_dt[c];
			for (k = 0; k < dm; k++) {
				m->g_dt_w[(size_t)c * (size_t)dm + (size_t)k] +=
				    m->d_dt[c] * m->xc[k];
				m->d_xc[k] += m->d_dt[c] *
				    m->dt_w[(size_t)c * (size_t)dm + (size_t)k];
			}
		}

		/* B e C */
		for (s2 = 0; s2 < ds; s2++)
			for (k = 0; k < dm; k++) {
				m->g_b_w[(size_t)s2 * (size_t)dm + (size_t)k] +=
				    m->d_bb[s2] * m->xc[k];
				m->d_xc[k] += m->d_bb[s2] *
				    m->b_w[(size_t)s2 * (size_t)dm + (size_t)k];
				m->g_c_w[(size_t)s2 * (size_t)dm + (size_t)k] +=
				    dcc[s2] * m->xc[k];
				m->d_xc[k] += dcc[s2] *
				    m->c_w[(size_t)s2 * (size_t)dm + (size_t)k];
			}
	}

	/* xc_post[d] = conv_b[d] + sum_k conv_w[d][k]*hist[d][k] */
	for (c = 0; c < dm; c++) {
		const float *hist = m->x_hist + (size_t)c * (size_t)dc;

		m->g_conv_b[c] += m->d_xc[c];
		for (k = 0; k < dc; k++)
			m->g_conv_w[(size_t)c * (size_t)dc + (size_t)k] +=
			    m->d_xc[c] * hist[k];
		m->d_preconv[c] = m->d_xc[c] *
		    m->conv_w[(size_t)c * (size_t)dc + (size_t)(dc - 1)];
	}

	/* xz = W_in*u ; xz[0..dm) = z ; xz[dm..2dm) = x_preconv */
	for (j = 0; j < 2 * dm; j++) {
		float dxz = (j < dm) ? m->d_z[j] : m->d_preconv[j - dm];

		if (dxz == 0.0f)
			continue;
		for (c = 0; c < dm; c++)
			m->g_in_w[(size_t)j * (size_t)dm + (size_t)c] +=
			    dxz * u[c];
	}

	return loss;
}

/* --------------------------------------------------------------------- *
 * Optimizador e verificacao
 * --------------------------------------------------------------------- */

static void
sgd_update(float *p, const float *g, size_t n, float lr)
{
	size_t i;

	if (p == NULL || g == NULL)
		return;
	for (i = 0; i < n; i++)
		p[i] -= lr * g[i];
}

void
minixai_mamba_sgd(minixai_mamba_t *m, float lr)
{
	const size_t dm = (size_t)m->d_model, ds = (size_t)m->d_state,
	    dc = (size_t)m->d_conv;

	if (m == NULL || m->g_out_w == NULL)
		return;

	sgd_update(m->in_w, m->g_in_w, 2 * dm * dm, lr);
	sgd_update(m->conv_w, m->g_conv_w, dm * dc, lr);
	sgd_update(m->conv_b, m->g_conv_b, dm, lr);
	sgd_update(m->dt_w, m->g_dt_w, dm * dm, lr);
	sgd_update(m->dt_b, m->g_dt_b, dm, lr);
	sgd_update(m->a_log, m->g_a_log, dm * ds, lr);
	sgd_update(m->d_param, m->g_d_param, dm, lr);
	sgd_update(m->b_w, m->g_b_w, ds * dm, lr);
	sgd_update(m->c_w, m->g_c_w, ds * dm, lr);
	sgd_update(m->out_w, m->g_out_w, dm * dm, lr);
}

static uint64_t
fnv1a(uint64_t h, const float *v, size_t n)
{
	size_t i;

	for (i = 0; i < n; i++) {
		const unsigned char *b = (const unsigned char *)&v[i];
		size_t k;

		for (k = 0; k < sizeof(float); k++) {
			h ^= (uint64_t)b[k];
			h *= 1099511628211ULL;
		}
	}
	return h;
}

uint64_t
minixai_mamba_checksum(const minixai_mamba_t *m)
{
	const size_t dm = (size_t)m->d_model, ds = (size_t)m->d_state,
	    dc = (size_t)m->d_conv;
	uint64_t h = 1469598103934665603ULL;

	if (m == NULL)
		return 0;

	h = fnv1a(h, m->in_w, 2 * dm * dm);
	h = fnv1a(h, m->conv_w, dm * dc);
	h = fnv1a(h, m->conv_b, dm);
	h = fnv1a(h, m->dt_w, dm * dm);
	h = fnv1a(h, m->dt_b, dm);
	h = fnv1a(h, m->a_log, dm * ds);
	h = fnv1a(h, m->d_param, dm);
	h = fnv1a(h, m->b_w, ds * dm);
	h = fnv1a(h, m->c_w, ds * dm);
	h = fnv1a(h, m->out_w, dm * dm);
	return h;
}

/* --------------------------------------------------------------------- *
 * Serializacao canonica de pesos
 * --------------------------------------------------------------------- */

/*
 * A ordem canonica e a ordem dos campos na estrutura e e igual em todos os
 * nos. E este desdobramento que o Master usa para fatiar o modelo em blocos
 * (MSG_WEIGHTS_CHUNK) e que os Slaves aplicam.
 */
size_t
minixai_mamba_weight_count(const minixai_mamba_t *m)
{
	const size_t dm = (size_t)m->d_model, ds = (size_t)m->d_state,
	    dc = (size_t)m->d_conv;

	if (m == NULL)
		return 0;
	return 2 * dm * dm + dm * dc + dm + dm * dm + dm + dm * ds + dm +
	    ds * dm + ds * dm + dm * dm;
}

size_t
minixai_mamba_export_weights(const minixai_mamba_t *m, float *dst,
	size_t dst_floats)
{
	const size_t dm = (size_t)m->d_model, ds = (size_t)m->d_state,
	    dc = (size_t)m->d_conv;
	size_t need = minixai_mamba_weight_count(m);
	size_t off = 0;

	if (m == NULL || dst == NULL || dst_floats < need)
		return 0;

#define COPY_OUT(field, count)						\
	do {								\
		memcpy(dst + off, m->field,				\
		    sizeof(float) * (size_t)(count));			\
		off += (size_t)(count);					\
	} while (0)

	COPY_OUT(in_w, 2 * dm * dm);
	COPY_OUT(conv_w, dm * dc);
	COPY_OUT(conv_b, dm);
	COPY_OUT(dt_w, dm * dm);
	COPY_OUT(dt_b, dm);
	COPY_OUT(a_log, dm * ds);
	COPY_OUT(d_param, dm);
	COPY_OUT(b_w, ds * dm);
	COPY_OUT(c_w, ds * dm);
	COPY_OUT(out_w, dm * dm);
#undef COPY_OUT

	return off;
}

size_t
minixai_mamba_import_weights(minixai_mamba_t *m, const float *src,
	size_t src_floats)
{
	const size_t dm = (size_t)m->d_model, ds = (size_t)m->d_state,
	    dc = (size_t)m->d_conv;
	size_t need = minixai_mamba_weight_count(m);
	size_t off = 0;

	if (m == NULL || src == NULL || src_floats < need)
		return 0;

#define COPY_IN(field, count)						\
	do {								\
		memcpy(m->field, src + off,				\
		    sizeof(float) * (size_t)(count));			\
		off += (size_t)(count);					\
	} while (0)

	COPY_IN(in_w, 2 * dm * dm);
	COPY_IN(conv_w, dm * dc);
	COPY_IN(conv_b, dm);
	COPY_IN(dt_w, dm * dm);
	COPY_IN(dt_b, dm);
	COPY_IN(a_log, dm * ds);
	COPY_IN(d_param, dm);
	COPY_IN(b_w, ds * dm);
	COPY_IN(c_w, ds * dm);
	COPY_IN(out_w, dm * dm);
#undef COPY_IN

	return off;
}

/* --------------------------------------------------------------------- *
 * All-reduce local (o daemon faz o ring across nodes)
 * --------------------------------------------------------------------- */

size_t
minixai_mamba_export_grads(const minixai_mamba_t *m, float *dst,
	size_t dst_floats)
{
	const size_t dm = (size_t)m->d_model, ds = (size_t)m->d_state,
	    dc = (size_t)m->d_conv;
	size_t need = minixai_mamba_weight_count(m);
	size_t off = 0;

	if (m == NULL || dst == NULL || dst_floats < need || m->g_out_w == NULL)
		return 0;

#define COPY_G_OUT(field, count)					\
	do {								\
		memcpy(dst + off, m->field,				\
		    sizeof(float) * (size_t)(count));			\
		off += (size_t)(count);					\
	} while (0)

	COPY_G_OUT(g_in_w, 2 * dm * dm);
	COPY_G_OUT(g_conv_w, dm * dc);
	COPY_G_OUT(g_conv_b, dm);
	COPY_G_OUT(g_dt_w, dm * dm);
	COPY_G_OUT(g_dt_b, dm);
	COPY_G_OUT(g_a_log, dm * ds);
	COPY_G_OUT(g_d_param, dm);
	COPY_G_OUT(g_b_w, ds * dm);
	COPY_G_OUT(g_c_w, ds * dm);
	COPY_G_OUT(g_out_w, dm * dm);
#undef COPY_G_OUT

	return off;
}

size_t
minixai_mamba_import_grads(minixai_mamba_t *m, const float *src,
	size_t src_floats)
{
	const size_t dm = (size_t)m->d_model, ds = (size_t)m->d_state,
	    dc = (size_t)m->d_conv;
	size_t need = minixai_mamba_weight_count(m);
	size_t off = 0;

	if (m == NULL || src == NULL || src_floats < need ||
	    minixai_mamba_grad_alloc(m) != 0)
		return 0;

#define COPY_G_IN(field, count)						\
	do {								\
		memcpy(m->field, src + off,				\
		    sizeof(float) * (size_t)(count));			\
		off += (size_t)(count);					\
	} while (0)

	COPY_G_IN(g_in_w, 2 * dm * dm);
	COPY_G_IN(g_conv_w, dm * dc);
	COPY_G_IN(g_conv_b, dm);
	COPY_G_IN(g_dt_w, dm * dm);
	COPY_G_IN(g_dt_b, dm);
	COPY_G_IN(g_a_log, dm * ds);
	COPY_G_IN(g_d_param, dm);
	COPY_G_IN(g_b_w, ds * dm);
	COPY_G_IN(g_c_w, ds * dm);
	COPY_G_IN(g_out_w, dm * dm);
#undef COPY_G_IN

	return off;
}

static void
grad_accum(float *dst, const float *src, size_t n, float weight)
{
	size_t i;

	if (dst == NULL || src == NULL)
		return;
	for (i = 0; i < n; i++)
		dst[i] += weight * src[i];
}

void
minixai_mamba_accumulate_grads(minixai_mamba_t *dst,
	const minixai_mamba_t *src, float weight)
{
	const size_t dm = (size_t)dst->d_model, ds = (size_t)dst->d_state,
	    dc = (size_t)dst->d_conv, dr = (size_t)dst->dt_rank;

	if (dst == NULL || src == NULL || dst->g_out_w == NULL)
		return;

	grad_accum(dst->g_in_w, src->g_in_w, 2 * dm * dm, weight);
	grad_accum(dst->g_conv_w, src->g_conv_w, dm * dc, weight);
	grad_accum(dst->g_conv_b, src->g_conv_b, dm, weight);
	grad_accum(dst->g_dt_w, src->g_dt_w, dm * dm, weight);
	grad_accum(dst->g_dt_b, src->g_dt_b, dr, weight);
	grad_accum(dst->g_a_log, src->g_a_log, dm * ds, weight);
	grad_accum(dst->g_d_param, src->g_d_param, dm, weight);
	grad_accum(dst->g_b_w, src->g_b_w, ds * dm, weight);
	grad_accum(dst->g_c_w, src->g_c_w, ds * dm, weight);
	grad_accum(dst->g_out_w, src->g_out_w, dm * dm, weight);
}

void
minixai_mamba_allreduce_average(minixai_mamba_t *m, int nodes)
{
	const size_t dm = (size_t)m->d_model, ds = (size_t)m->d_state,
	    dc = (size_t)m->d_conv;
	float inv;
	size_t i;

	if (m == NULL || nodes <= 0 || m->g_out_w == NULL)
		return;

	inv = 1.0f / (float)nodes;

	/*
	 * Os buffers de gradiente seguem a mesma ordem canonica dos pesos, por
	 * isso a media e feita campo a campo com os mesmos tamanhos.
	 */
#define SCALE(field, count)						\
	do {								\
		for (i = 0; i < (size_t)(count); i++)			\
			m->field[i] *= inv;				\
	} while (0)

	SCALE(g_in_w, 2 * dm * dm);
	SCALE(g_conv_w, dm * dc);
	SCALE(g_conv_b, dm);
	SCALE(g_dt_w, dm * dm);
	SCALE(g_dt_b, dm);
	SCALE(g_a_log, dm * ds);
	SCALE(g_d_param, dm);
	SCALE(g_b_w, ds * dm);
	SCALE(g_c_w, ds * dm);
	SCALE(g_out_w, dm * dm);
#undef SCALE
}





