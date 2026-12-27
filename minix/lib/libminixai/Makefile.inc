# Makefile.inc -- pecas comuns a quem liga o motor minixai.
#
# O ai_netd e o minixai compilam estas fontes directamente (nao ha
# biblioteca instalada): evita uma ordem de instalacao fragil no build da
# imagem RAM-root.
#
# kernels_avx.c e compilado com -mavx -mfma para o GCC 4.5.4 vectorizar em
# ymm; dispatch.c so o chama depois de CPUID/XGETBV provarem que o kernel
# guarda o estado YMM.

MINIXAI_LIBDIR=	${NETBSDSRCDIR}/minix/lib/libminixai

.PATH: ${MINIXAI_LIBDIR}

SRCS+=		kernels_scalar.c kernels_avx.c dispatch.c model.c
CPPFLAGS+=	-I${MINIXAI_LIBDIR} -I${NETBSDSRCDIR}/minix/include

.if ${MACHINE_ARCH} == "i386"
COPTS.kernels_avx.c+=	-O3 -mavx -mfma -ftree-vectorize
.endif