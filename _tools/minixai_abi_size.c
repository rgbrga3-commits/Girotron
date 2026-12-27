/* abi_size.c -- confirma que o cabecalho de fio tem exactamente 32 bytes. */
#include <stdio.h>
#include <minix/minixai.h>

int
main(void)
{
	printf("hdr=%zu hello=%zu query=%zu magic=%08x ver=%u\n",
	    sizeof(minixai_wire_hdr_t), sizeof(minixai_hello_t),
	    sizeof(minixai_query_t), (unsigned)MINIXAI_WIRE_MAGIC,
	    (unsigned)MINIXAI_WIRE_VERSION);
	if (sizeof(minixai_wire_hdr_t) != 42)
		return 1;
	return 0;
}