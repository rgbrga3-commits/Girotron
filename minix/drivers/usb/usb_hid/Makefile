PROG= usb_hid
SRCS= usb_hid.c

FILES= $(PROG).conf
FILESNAME= $(PROG)
FILESDIR= /etc/system.conf.d

DPADD+= ${LIBDDEKIT_USB_CLIENT} ${LIBDDEKIT} ${LIBUSB} ${LIBSYS} ${LIBINPUTDRIVER} ${LIBC}
LDADD+= -lddekit_usb_client -lddekit -lusb -lsys -linputdriver -lc

.include <minix.service.mk>
