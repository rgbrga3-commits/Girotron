## Nao tentar construir o kernel na arvore `/root/minix-nonpae-fix-ps2` sem
## endireitar os headers primeiro (REGRA, 2026-12-25, S53)
- `nbmake-i386` em `minix/kernel` **falha** (pre-existente):
  `arch/i386/arch_system.c: 'FPU_XSAVE_SIZE' undeclared` (o sysroot
  `/root/minix-src/obj/destdir.i386/usr/include/machine/fpu.h` e' mais velho
  que a arvore) e, ultrapassado com `CPPFLAGS=-I/tmp/kinc`, falha em
  `system/do_sigsend.c: 'struct sigcontext' has no member named
  'sc_fpu_xsave_ext'` -- simbolo que **nao existe em header nenhum** da
  arvore.  A arvore non-PAE e' um mosaico (fontes com XSAVE, headers sem).
- O kernel do WSL (`/root/obj.i386-nonpae/minix/kernel/kernel`, 266 102 B;
  `strip` = 215 408 B) **nao** e' o do ISO (215 320 B, `01b6a9a6...`; `.bss`
  0x685d8 vs 0x7c5d8): nao substituir o `KERNEL` do ISO sem validar.
- Para diagnosticar o `denied request 53` sem kernel: `/proc/<pid>/psinfo`
  (procfs) da' endpoint e nome (`fs/procfs/pid.c:99`).
- Ver `_tools/S44-DIAGNOSTICO-REDE.md` sec. 18.
