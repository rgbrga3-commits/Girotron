# Makefile for the i386 USBD

PROG=		usbd
SRCS=		usbd.c usbd_i386.c hcd.c hcd_common.c hcd_ddekit.c hcd_schedule.c xhci.c uhci.c ehci.c ohci.c
MAN=
BINDIR=		/service
FILES=		$(PROG).conf
FILESNAME=	$(PROG)
FILESDIR=	/etc/system.conf.d

.PATH:		${.CURDIR}/../
.PATH:		${.CURDIR}/../..
.PATH:		${.CURDIR}/../../hcd
.PATH:		${.CURDIR}/../../hcd/xhci
.PATH:		${.CURDIR}/../../hcd/uhci
.PATH:		${.CURDIR}/../../hcd/ehci
.PATH:		${.CURDIR}/../../hcd/ohci

CPPFLAGS+=	-I${.CURDIR}/../../include
CPPFLAGS+=	-DHCD_NO_CLKCONF

DPADD+=		${LIBDDEKIT} ${LIBDDEKIT_USB_SERVER} ${LIBDEVMAN} ${LIBUSB} ${LIBMINC} ${LIBSYS}
LDADD+=		-lddekit -lddekit_usb_server -ldevman -lusb -lminc -lsys

.include <minix.service.mk>
