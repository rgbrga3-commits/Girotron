#!/usr/bin/env python3
import pathlib
p = pathlib.Path('/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/drivers/storage/ahci/ahci.c')
s = p.read_text(encoding='utf-8', errors='replace')
old = "\tmicro_delay(COMRESET_DELAY * 1000);\t/* COMRESET_DELAY is in ms */"
n = s.count(old)
print('ancora micro_delay:', n)
if n != 1:
    raise SystemExit('esperado exatamente 1 ocorrencia')
new = ("\t{ /* GiroTron 2026-12-13: micro_delay(1000) nao regressava (1.a chamada\n"
       "\t   * calibra o TSC via sys_getcpuinfo e faz busy-wait; a thread principal\n"
       "\t   * ficava presa entre \"apos init\" e \"apos delay\" no arranque, com a\n"
       "\t   * IRQ ainda desligada). Espera curta por contagem de leituras MMIO:\n"
       "\t   * 1 ms de COMRESET nao precisa de precisao. */\n"
       "\tvolatile u32_t *sp = (volatile u32_t *) ps->reg;\n"
       "\tunsigned long spins;\n"
       "\tfor (spins = 0; spins < 20000UL; spins++)\n"
       "\t\t(void) sp[0];\n"
       "\t}")
s = s.replace(old, new, 1)
p.write_text(s, encoding='utf-8')
print('gravado')
