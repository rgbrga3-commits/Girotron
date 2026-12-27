/*
 * kernels_avx.c -- instancia AVX/FMA dos kernels.
 *
 * O toolchain do MINIX 3.3 e GCC 4.5.4, que nao reconhece -mavx2 nem traz
 * <immintrin.h>; reconhece, isso sim, -mavx e -mfma. Por isso nao se usam
 * intrinsics: o MESMO texto de kernels.inc (com as mesmas restricoes
 * `restrict`) e compilado com -O3 -mavx -mfma -ftree-vectorize e o GCC
 * vectoriza os lacos em ymm com FMA.
 *
 * Este objecto so pode ser chamado depois de dispatch.c provar, por
 * CPUID/XGETBV, que o kernel ligou XSAVE e guarda o estado YMM; caso
 * contrario o processo levaria #UD.
 */

#define MINIXAI_FN(name) name##_avx

#include "kernels.inc"