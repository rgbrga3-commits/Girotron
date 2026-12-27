/*
 * kernels_scalar.c -- instancia ANSI C dos kernels.
 *
 * E o caminho de referencia: compilado com -O2 e sem -mavx, corre em
 * qualquer x86 que o MINIX 3.3 suporte. E tambem a unica instancia usada
 * quando MINIXAI_FORCE_SCALAR=1 esta no ambiente.
 */

#define MINIXAI_FN(name) name##_scalar

#include "kernels.inc"