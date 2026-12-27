# Makefile for the HDAudio (Intel High Definition Audio / Azalia) driver
PROG=	hdaudio
SRCS=	hdaudio.c

# Os headers do sysroot do destdir podem estar numa ABI diferente da do kernel
# em uso (PAE com phys_bytes de 8 bytes vs non-PAE com 4). Como o kernel copia
# estruturas com phys_bytes (struct minix_mem_range, em SYS_PRIV_ADD_MEM) do
# processo, a discrepancia invalida o range de memoria. Compilar sempre com os
# headers da arvore que produziu o kernel: HDAUDIO_ABI_INC aponta para ela.
.if defined(HDAUDIO_ABI_INC)
CPPFLAGS+=	-I${HDAUDIO_ABI_INC}
.endif

.include <minix.service.mk>