# Makefile for the Broadcom BCM5762 ethernet driver (GT-S59)
#
# O nucleo tg3 (tg3_hw.c/tg3_phy.c) vem do tg3 do iPXE; o bcm5762.c e' a
# ligacao ao MINIX (libnetdriver) -- ver _tools/tmp-s59-adapt.py.
PROG=	bcm5762
SRCS=	bcm5762.c tg3_hw.c tg3_phy.c

FILES=$(PROG).conf
FILESNAME=$(PROG)
FILESDIR= /etc/system.conf.d

DPADD+=	${LIBNETDRIVER} ${LIBSYS} ${LIBTIMERS}
LDADD+=	-lnetdriver -lsys -ltimers

CPPFLAGS+=	-I${NETBSDSRCDIR}/minix

.include <minix.service.mk>
