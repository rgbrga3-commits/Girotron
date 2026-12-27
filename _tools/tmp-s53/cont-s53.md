---

## S53 (2026-12-25) -- a linha no kernel para apanhar o `denied request 53`:
## escrita e BLOQUEADA (o kernel nao se constroi nesta arvore)

- Preparado `_tools/tmp-s53-kernel-patch.py` (GT-S53, `kernel/system.c`):
  `printf("SYSTEM: denied request %d from %d (%s, p_nr %d).\n", ...,
  caller->p_name, caller->p_nr)`.  So' para imagem de ensaio.
- **Bloqueio (pre-existente)**: `nbmake-i386` em `minix/kernel` falha em
  `arch/i386/arch_system.c` (`'FPU_XSAVE_SIZE' undeclared`, sysroot
  `destdir.i386/usr/include/machine/fpu.h` mais velho que a arvore; com
  `CPPFLAGS=-I/tmp/kinc` passa) e depois em `system/do_sigsend.c`
  (`'struct sigcontext' has no member named 'sc_fpu_xsave_ext'` -- simbolo
  inexistente em qualquer header da arvore non-PAE).  Endireitar = sincronizar
  headers/arvore, nao e' uma linha.
- O kernel do WSL (`/root/obj.i386-nonpae/minix/kernel/kernel`, 266 102 B,
  `strip` = 215 408 B) difere do do ISO (215 320 B, `01b6a9a6...`), logo
  mesmo compilado teria de ser validado.
- **Proximo (se se quiser continuar)**: ensaio sem kernel -- subir o procfs
  (`service up /service/procfs` + `mount -t procfs none /proc`), laco em fundo
  a copiar `/proc/*/psinfo` a cada segundo durante o `rede`, e casar o
  endpoint do `denied` (`163890` no ultimo ensaio) com o nome
  (`fs/procfs/pid.c:99`: versao, tipo, **endpoint**, **nome**, ...).
- Entregavel inalterada: S51 `24497565a9c4776d2a397e652ce952bb0507dbbf1eb711f1a1077fc869a2a4e8`.
