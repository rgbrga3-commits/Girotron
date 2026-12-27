/* GiroTron: INT 0x18 - vetor de recuperacao da BIOS Boot Specification.
 *
 * Faz o BIOS tentar o PROXIMO dispositivo de arranque. Se o BIOS NAO tomar
 * conta (o INT 0x18 regressa ao monitor), forca-se um RESET por hardware para
 * nunca cair de volta na interface do GiroTron:
 *   1. pulso de reset no controlador de teclado 8042 (porta 0x64, comando 0xFE);
 *   2. como ultimo recurso, salto para o vetor de reset do BIOS (FFFF:0000).
 * A partir daqui o codigo nunca regressa, pelo que NAO se chama real_to_prot
 * nem se repoe a pilha.
 */
#include <machine/asm.h>

	.text
ENTRY(nextboot)
	pusha
	call	_C_LABEL(prot_to_real)
	.code16
	int	$0x18
	/* --- reset forcado: o BIOS nao tomou conta do INT 0x18 --- */
	movw	$0x0064, %dx		/* 8042: porta de comando */
	movb	$0xFE, %al		/* 0xFE = pulso de CPU reset */
	outb	%al, %dx
	/* Sem efeito (8042 ausente/ocupado): vetor de reset do BIOS. */
	.byte	0xEA			/* ljmp FFFF:0000 */
	.word	0x0000			/*   offset */
	.word	0xFFFF			/*   segmento */
1:	hlt
	jmp	1b
	/* (inalcancavel) */
