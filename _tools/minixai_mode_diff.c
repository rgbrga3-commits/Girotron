/* mode_diff.c -- o modo ternario muda mesmo o resultado do forward? */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "mamba.h"

int
main(void)
{
	minixai_mamba_t *m;
	float u[16], a[16], b[16];
	int i, dm = 16;
	double d = 0.0;

	m = minixai_mamba_create(dm, 8, 4, 4);
	if (m == NULL)
		return 2;
	for (i = 0; i < 2 * dm * dm; i++)
		m->in_w[i] = 0.2f * ((i * 37) % 11 - 5) / 5.0f;
	for (i = 0; i < dm * dm; i++)
		m->out_w[i] = 0.2f * ((i * 53) % 13 - 6) / 6.0f;
	/* Sem estes o estado SSM fica a zero e o modo nao se distingue. */
	for (i = 0; i < dm; i++) {
		m->conv_w[i * 4] = 0.3f;
		m->conv_b[i] = 0.05f;
		m->d_param[i] = 0.2f;
		m->dt_b[i] = 0.1f;
		m->a_log[i] = -0.4f;
	}
	for (i = 0; i < dm * 8; i++)
		m->a_log[i] = -0.4f;
	for (i = 0; i < 8 * dm; i++) {
		m->b_w[i] = 0.5f;
		m->c_w[i] = 0.7f;
	}
	for (i = 0; i < dm; i++)
		u[i] = 0.1f * (float)(i - 8);

	minixai_mamba_reset_state(m);
	minixai_mamba_step(m, u, a);

	if (minixai_mamba_set_quant_mode(m, MINIXAI_QUANT_TERNARY) != 0) {
		printf("set_quant_mode FALHOU\n");
		return 1;
	}
	minixai_mamba_reset_state(m);
	minixai_mamba_step(m, u, b);

	for (i = 0; i < dm; i++)
		d += fabs((double)a[i] - (double)b[i]);
	printf("quant=%s  diferenca_total=%.6e  (a0=%.6f b0=%.6f)\n",
	    minixai_quant_name(minixai_mamba_quant_mode(m)), d,
	    (double)a[0], (double)b[0]);
	minixai_mamba_free(m);
	return d > 1e-7 ? 0 : 1;
}