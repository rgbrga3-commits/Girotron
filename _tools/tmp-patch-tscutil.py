#!/usr/bin/env python3
"""S44H (2026-12-22): corrige a escrita fora do buffer do sys_getcpuinfo().

O kernel SMP tem CONFIG_MAX_CPUS=4 e o GET_CPUINFO (do_getinfo.c) copia
sizeof(struct cpu_info) * CONFIG_MAX_CPUS = 4 * 16 = 64 bytes.  Do lado do
utilizador CONFIG_MAX_CPUS nao esta definido (tsc_util.c punha 1) e o
sys_getcpuinfo() nem sequer passava o comprimento (val_len=0), logo o kernel
escrevia 48 bytes fora do buffer `struct cpu_info cpu_info[1]`, na pilha do
chamador.

Consequencias medidas (S44G/S44H):
  - e1000: sef_cb_init_fresh() chama tsc_calibrate() -> o driver morre no
    arranque (o RS responde EDEADEPT=215 ao `service -c up`);
  - rtl8169 (o Ethernet do HP EliteDesk 705 G1): micro_delay() no caminho do
    DL_CONF/IEEE-802.3 -> o rtl8139 nao chama micro_delay (esta' comentado) e
    fica vivo; o rtl8169 fica com a pilha estragada e nao responde ao DL_CONF
    -> o inet espera para sempre -> `SEM-IP driver=rtl8169 modo=dhcp`.

Este patch:
  1. da' ao buffer 4 entradas (o maximo do kernel: CONFIG_MAX_CPUS=4);
  2. passa o comprimento em val_len (o kernel responde E2BIG em vez de
     escrever fora do buffer, mesmo que o kernel mude de dimensao).
"""
from pathlib import Path

TSC = Path("/root/minix-src/minix/lib/libsys/arch/i386/tsc_util.c")
PROCFS = Path("/root/minix-src/minix/fs/procfs/cpuinfo.c")

OLD_DEF = """#ifndef CONFIG_MAX_CPUS
#define CONFIG_MAX_CPUS 1
#endif
"""
NEW_DEF = """/* S44H (2026-12-22): o kernel SMP (CONFIG_SMP) tem CONFIG_MAX_CPUS=4 e o
 * GET_CPUINFO copia sizeof(struct cpu_info) * CONFIG_MAX_CPUS (64 bytes).
 * Do lado do utilizador CONFIG_MAX_CPUS nao vem definido: com 1 entrada
 * (16 bytes) o sys_getcpuinfo() escrevia 48 bytes fora do buffer, na pilha
 * do chamador.  O buffer tem o tamanho maximo do kernel e o comprimento
 * vai explicito em val_len (o kernel recusa com E2BIG em vez de transbordar).
 */
#ifndef CONFIG_MAX_CPUS
#define CONFIG_MAX_CPUS 16
#endif
"""

OLD_CALL = """	/* Obtain CPU frequency from kernel */
	if (sys_getcpuinfo(&cpu_info)) {
		printf("tsc_calibrate: cannot get cpu info\\n");
		return -1;
	}
"""
NEW_CALL = """	/* Obtain CPU frequency from kernel (com o comprimento explicito) */
	if (sys_getinfo(GET_CPUINFO, cpu_info, sizeof(cpu_info), 0, 0) != OK) {
		printf("tsc_calibrate: cannot get cpu info\\n");
		return -1;
	}
"""

OLD_PROC = """	if (sys_getcpuinfo(&cpu_info)) {
		printf("PROCFS: cannot get cpu info\\n");
		return;
	}
"""
NEW_PROC = """	if (sys_getinfo(GET_CPUINFO, cpu_info, sizeof(cpu_info), 0, 0) != OK) {
		printf("PROCFS: cannot get cpu info\\n");
		return;
	}
"""

OLD_PROC_DEF = """#ifndef CONFIG_MAX_CPUS
#define CONFIG_MAX_CPUS\t1
#endif
"""
NEW_PROC_DEF = """/* S44H (2026-12-22): o kernel SMP tem CONFIG_MAX_CPUS=4 e copia 64 bytes
 * (4 x sizeof(struct cpu_info)); com 1 entrada (16 bytes) + val_len=16 o
 * sys_getinfo devolve E2BIG e o /proc/cpuinfo ficava sem dados.
 */
#ifndef CONFIG_MAX_CPUS
#define CONFIG_MAX_CPUS\t16
#endif
"""


def patch(path, pairs):
    text = path.read_text()
    todo = [(old, new) for old, new in pairs if old in text]
    if not todo:
        print("ja' patched:", path)
        return
    for old, new in todo:
        if text.count(old) != 1:
            raise SystemExit("ambiguo em %s: %r" % (path, old[:40]))
        text = text.replace(old, new)
    path.write_text(text)
    print("patched:", path, "(%d hunk(s))" % len(todo))


patch(TSC, [(OLD_DEF, NEW_DEF), (OLD_CALL, NEW_CALL)])
patch(PROCFS, [(OLD_PROC_DEF, NEW_PROC_DEF), (OLD_PROC, NEW_PROC)])
