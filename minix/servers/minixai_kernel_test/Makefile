PROG=		girotron_ai_kernel_test_probe
SRCS=		main.c kernel_test.c
MAN=
NOMAN=		1

CPPFLAGS+=	-I../../include -I../../lib/libminixai
.PATH:		${NETBSDSRCDIR}/minix/lib/libminixai

DPADD+=		${LIBSYS} ${LIBC}
LDADD+=		-lsys -lc

.include <minix.service.mk>
