PROG=	girotron_hdc
SRCS=	main.c store.c girotron_hdc_raw.c girotron_hdc_region.c raw_device.c
CPPFLAGS+=	-I../../include
DPADD+=	${LIBSYS} ${LIBC}
LDADD+=	-lsys -lc

.include <minix.service.mk>
