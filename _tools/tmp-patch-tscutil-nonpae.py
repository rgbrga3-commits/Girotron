#!/usr/bin/env python3
"""S44T (2026-12-22): corrige o GET_CPUINFO na arvore DA IMAGEM.

Descoberta do S44S: a imagem entregavel (guia eolita-noscan -> menu7) foi
construida a partir de /root/minix-nonpae-fix-ps2 (objdir /root/obj.i386-nonpae,
phys_bytes 32 bits).  O /root/minix-src tem outra ABI (phys_bytes 64 bits desde
o type.h de 2026-12-04): os drivers recompilados la' nao falam com o VM da
imagem -- o `vm_map_phys(SELF, 0xfebd8000, 131072)` devolve EINVAL (-22) porque
o VM le' val_len=0 (layout diferente) -> panic("failed to map hardware
registers from PCI") -> ciclo BOOT->DL_CONF->panic.

Aqui aplica-se o mesmo fix do S44H (buffer de 16 entradas + val_len explicito)
ao tsc_util.c DESTA arvore; o libsys e os drivers voltam a ser compilados com
o nbmake da arvore (layout 32 bits, compativel com o VM da imagem).
"""
from pathlib import Path

TSC = Path("/root/minix-nonpae-fix-ps2/minix/lib/libsys/arch/i386/tsc_util.c")

OLD_DEF = """#ifndef CONFIG_MAX_CPUS
#define CONFIG_MAX_CPUS 1
#endif
"""
NEW_DEF = """/* S44T (2026-12-22): o kernel SMP (CONFIG_SMP) tem CONFIG_MAX_CPUS=4 e o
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

OLD_CALL = """\t/* Obtain CPU frequency from kernel */
\tif (sys_getcpuinfo(&cpu_info)) {
\t\tprintf("tsc_calibrate: cannot get cpu info\\n");
\t\treturn -1;
\t}
"""
NEW_CALL = """\t/* Obtain CPU frequency from kernel (com o comprimento explicito) */
\tif (sys_getinfo(GET_CPUINFO, cpu_info, sizeof(cpu_info), 0, 0) != OK) {
\t\tprintf("tsc_calibrate: cannot get cpu info\\n");
\t\treturn -1;
\t}
"""


def main():
    text = TSC.read_text()
    if "S44T" in text:
        print("ja' patched:", TSC)
        return 0
    for old, new in ((OLD_DEF, NEW_DEF), (OLD_CALL, NEW_CALL)):
        if text.count(old) != 1:
            raise SystemExit("nao encontrado (1x) em %s: %r" % (TSC, old[:40]))
        text = text.replace(old, new, 1)
    TSC.write_text(text)
    print("patched:", TSC)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
