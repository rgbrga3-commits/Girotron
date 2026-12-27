18. **S53 (2026-12-25) -- diagnostico do `denied request 53`: linha no kernel
    preparada, BLOQUEADA (o kernel nao constroi nesta arvore)**
    - `_tools/tmp-s53-kernel-patch.py` (GT-S53) poe `caller->p_name` e
      `caller->p_nr` no `printf` de `kernel/system.c` (so' diagnostico; a
      copia de seguranca e' `kernel/system.c.orig-s53` na arvore
      `/root/minix-nonpae-fix-ps2`).  Nada disto esta' em imagem nenhuma: a
      entregavel continua a S51 (`24497565...`).
    - **Nao compila**: `arch/i386/arch_system.c: 'FPU_XSAVE_SIZE' undeclared`
      (sysroot velho: `destdir.i386/usr/include/machine/fpu.h` sem XSAVE;
      contorna-se com `-I`), e depois `system/do_sigsend.c: 'struct
      sigcontext' has no member named 'sc_fpu_xsave_ext'` -- simbolo que nao
      existe em header nenhum da arvore.  O kernel do WSL (`obj.i386-nonpae`,
      266 102 B, `strip` 215 408 B) tambem difere do do ISO (215 320 B,
      `01b6a9a6...`; `.bss` 0x685d8 vs 0x7c5d8).
    - **Alternativa sem kernel**: ler `/proc/<pid>/psinfo` (procfs imprime
      endpoint e nome, `fs/procfs/pid.c:99`) num laco durante o `rede` e
      casar com o endpoint do `denied`.  Diario:
      `_tools/S44-DIAGNOSTICO-REDE.md` sec. 18.
