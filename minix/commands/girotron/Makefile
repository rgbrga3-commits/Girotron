PROG=	girotron
SRCS=	girotron.c girotron_ipc_client.c girotron_desktop.c girotron_fat.c girotron_ntfs.c \
	girotron_http.c girotron_inflate.c girotron_tar.c girotron_pkg.c girotron_assoc.c
CPPFLAGS+=	-DGIROTRON_MINIX_IPC
# Gestor de Processos: usa a tabela do PM via getsysinfo(PM_PROC_NR,
# SI_PROC_TAB). O header mproc.h vive no servidor PM; inclui-se da arvore
# (mesma versao do PM que corre, logo sizeof(struct mproc) bate certo) e
# liga-se a libsys, onde esta o getsysinfo.
CPPFLAGS+=	-I${.CURDIR}/../../servers/pm
LDADD+=		-lsys

.include <bsd.prog.mk>
