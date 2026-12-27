.code16
.section .text
.global _start

_start:
	cli
	xorw	%ax, %ax
	movw	%ax, %ds
	movw	%ax, %es
	movw	%ax, %ss
	movw	$0x7c00, %sp
	cld

	movw	$0x7c00, %si
	movw	$0x0600, %di
	movw	$256, %cx
	rep movsw
	ljmp	$0x0000, $(relocated - _start + 0x0600)

relocated:
	sti
	movb	%dl, boot_drive
	movw	$disk_address_packet, %si
	movb	boot_drive, %dl
	movb	$0x42, %ah
	pushw	%dx
	int	$0x13
	popw	%dx
	jc	boot_failed

	cli
	xorw	%ax, %ax
	movw	%ax, %ds
	movw	%ax, %es
	cld
	movw	$0x1000, %si
	movw	$0x7c00, %di
	movw	$1024, %cx
	rep movsw
	ljmp	$0x0000, $0x7c00

boot_failed:
	int	$0x18
1:
	hlt
	jmp	1b

	.balign	4
disk_address_packet:
	.byte	0x10, 0
	.word	4
	.word	0x1000
	.word	0
	.quad	1
boot_drive:
	.byte	0

	.org	446
	/* The image builder copies the validated MINIX partition table here. */
	.fill	64, 1, 0
	.org	510
	.word	0xaa55
