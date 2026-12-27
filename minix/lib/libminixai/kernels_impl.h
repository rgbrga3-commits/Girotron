#ifndef _MINIXAI_KERNELS_IMPL_H
#define _MINIXAI_KERNELS_IMPL_H 1

/*
 * kernels_impl.h -- prototipos privados das duas instancias de kernels.
 *
 * Nao e instalado: so dispatch.c o usa. A API publica (mamba.h) expoe os
 * nomes sem sufixo; os sufixos sao um detalhe de ligacao.
 */

#include <stddef.h>
#include <stdint.h>

#define MINIXAI_DECL(suffix)						\
	void minixai_axpy##suffix(float *restrict, const float *restrict, \
	    float, size_t);						\
	void minixai_scale##suffix(float *restrict, const float *restrict, \
	    float, size_t);						\
	void minixai_add##suffix(float *restrict, const float *restrict, \
	    size_t);							\
	float minixai_dot##suffix(const float *, const float *, size_t);	\
	void minixai_gemv##suffix(float *restrict, const float *restrict, \
	    const float *restrict, int, int);				\
	void minixai_gemv_acc##suffix(float *restrict,			\
	    const float *restrict, const float *restrict, int, int);	\
	void minixai_gemv_int8##suffix(float *restrict,			\
	    const int8_t *restrict, const float *restrict, float, int, int); \
	void minixai_gemv_ternary##suffix(float *restrict,		\
	    const int8_t *restrict, const float *restrict,		\
	    const float *restrict, int, int);				\
	int minixai_quantize_ternary##suffix(int8_t *restrict,		\
	    float *restrict, const float *restrict, int, int);		\
	float minixai_quantize_int8##suffix(int8_t *restrict,		\
	    const float *restrict, size_t);				\
	float minixai_softplus##suffix(float);				\
	float minixai_silu##suffix(float);				\
	void minixai_softplus_vec##suffix(float *, size_t);		\
	void minixai_silu_vec##suffix(float *, size_t);			\
	void minixai_softmax##suffix(float *, size_t);

MINIXAI_DECL(_scalar)
MINIXAI_DECL(_avx)

#undef MINIXAI_DECL

#endif /* _MINIXAI_KERNELS_IMPL_H */