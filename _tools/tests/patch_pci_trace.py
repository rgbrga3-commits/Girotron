import io

p = "/root/minix-src/minix/drivers/bus/pci/pci.c"
src = io.open(p, "r", encoding="utf-8", errors="surrogateescape").read()

old = """static void pci_init_trace(const char *stage, int result)
{
\tFILE *fp;
\tint write_result;

\tfp = fopen("/var/run/girotron-pci-init.log", "a");
\tif (fp == NULL) {
"""

new = """static void pci_init_trace(const char *stage, int result)
{
\tstatic int first = 1;
\tFILE *fp;
\tint write_result;

\t/*
\t * O rc deixa "service callback not reached" no ficheiro para o caso de o
\t * servidor nao chegar a correr. A primeira marca real substitui esse
\t * marcador (modo "w"); as seguintes acrescentam. Sem isto a sonda mostrava
\t * sempre a frase, mesmo com o PCI a funcionar (callback_entered=0 e
\t * init_complete=0, que em MINIX significam OK).
\t */
\tfp = fopen("/var/run/girotron-pci-init.log", first ? "w" : "a");
\tif (fp == NULL) {
"""

if old not in src:
    raise SystemExit("anchor 1 not found")
src = src.replace(old, new, 1)

old2 = """\tif (write_result < 0)
\t\tprintf("PCI: cannot write init trace\\n");
}
"""
new2 = """\tfirst = 0;
\tif (write_result < 0)
\t\tprintf("PCI: cannot write init trace\\n");
}
"""
if old2 not in src:
    raise SystemExit("anchor 2 not found")
src = src.replace(old2, new2, 1)

io.open(p, "w", encoding="utf-8", errors="surrogateescape").write(src)
print("pci.c patched: placeholder do rc passa a ser substituido")