#
# Makefile do daemon de rede minixai (ai_netd).
#
# Instalado em /service/ai_netd e lancado pelo rc em segundo plano. Nao e um
# servico do RS: o daemon nao precisa de IPC privilegiado, so de sockets, e
# assim nunca pode atrasar nem impedir o arranque (regra R3).
#

PROG=		ai_netd
SRCS=		main.c
MAN=
NOMAN=		1

CPPFLAGS+=	-I../../include

.include "../../lib/libminixai/Makefile.inc"

DPADD+=		${LIBSYS} ${LIBC} ${LIBM}
LDADD+=		-lsys -lm -lc

.include <minix.service.mk>