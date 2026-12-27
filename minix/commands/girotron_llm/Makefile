# Utilitario binario do GiroTron para o llama2 (llama2.c).
# Independente do desktop: e' o "desmembramento" no estilo KolibriOS.
PROG=	girotron_llm
SRCS=	girotron_llm_main.c girotron_llm_client.c girotron_fat.c
CPPFLAGS+=	-I. -DGIROTRON_LLM_FAT
LDADD+=	-lm
MAN=

.include <bsd.prog.mk>
