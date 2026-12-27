/* GiroTron keyboard simulation at the BIOS/VBE boundary. */
#include <machine/asm.h>

        .text
        .globl  _C_LABEL(girotron_key_sim)
_C_LABEL(girotron_key_sim):
        pushl   %ebp
        movl    %esp, %ebp
        pushl   %ebx
        pushl   %ecx
        pushl   %edx
        pushl   %esi
        pushl   %edi

        movl    8(%ebp), %edx
        cmpl    $1, %edx
        je      keysim_inject
        cmpl    $2, %edx
        je      keysim_drain
        cmpl    $3, %edx
        je      keysim_neutral
        xorl    %eax, %eax
        jmp     keysim_return

keysim_inject:
        call    _C_LABEL(prot_to_real)
        .code16
        movb    $0x05, %ah
        movw    $0x1c0d, %cx
        int     $0x16
        setnc   %al
        movzbl  %al, %eax
        calll   _C_LABEL(real_to_prot)
        .code32
        jmp     keysim_return

keysim_drain:
        xorl    %ecx, %ecx
keysim_drain_loop:
        cmpl    $8, %ecx
        jge     keysim_zero
        call    _C_LABEL(prot_to_real)
        .code16
        movb    $0x01, %ah
        int     $0x16
        jnz     keysim_drain_have
        calll   _C_LABEL(real_to_prot)
        .code32
        incl    %ecx
        jmp     keysim_drain_loop
keysim_drain_have:
        movb    $0x00, %ah
        int     $0x16
        movl    $1, %eax
        calll   _C_LABEL(real_to_prot)
        .code32
        jmp     keysim_return

keysim_neutral:
        call    _C_LABEL(prot_to_real)
        .code16
        movb    $0x01, %ah
        int     $0x16
        jz      keysim_neutral_none
        movb    $0x00, %ah
        int     $0x16
        movl    $1, %eax
        jmp     keysim_neutral_back
keysim_neutral_none:
        xorl    %eax, %eax
keysim_neutral_back:
        calll   _C_LABEL(real_to_prot)
        .code32
        jmp     keysim_return

keysim_zero:
        xorl    %eax, %eax
keysim_return:
        popl    %edi
        popl    %esi
        popl    %edx
        popl    %ecx
        popl    %ebx
        popl    %ebp
        ret
