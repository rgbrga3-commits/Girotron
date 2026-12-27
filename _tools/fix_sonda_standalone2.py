"""Completa o sonda.c independente: preambulo (includes, defines,
compact_service_status, product_status) e chamada em main().

O ficheiro foi montado por partes (tmp-sonda-p1..p5) e ficou sem o preambulo:
sem #include nem #define nao compila. Este script acrescenta so' o que falta,
sem tocar no corpo ja' escrito.
"""
from pathlib import Path

PATH = Path(r"C:\Users\Windows\Downloads\projetos\girotron-minix\minix"
            r"\commands\girotron_sonda\sonda.c")

text = PATH.read_text(encoding="utf-8", errors="replace")
text = text.replace("\r\n", "\n")

# --- 1. Cabecalho: a sonda deixou de ser codigo embutido no desktop ---
old_header = (
    " * Comando `sonda` do console (embutido, nao passa pelo /bin/sh).\n"
)
new_header = (
    " * Binario independente /usr/bin/sonda (fonte em minix/commands/girotron_sonda).\n"
    " *\n"
    " * O console do Eolita lanca-o com fork() + execl(\"/usr/bin/sonda\"): o\n"
    " * comando `sonda` deixou de ser codigo embutido no desktop (2026-12-18).\n"
)
assert old_header in text, "cabecalho esperado nao encontrado"
text = text.replace(old_header, new_header, 1)

# --- 2. Preambulo: includes + defines + compact_service_status ---
marker = " * ======================================================================== */\n"
assert marker in text, "fim do cabecalho nao encontrado"
preamble = marker + """
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>

/* Tecto do relatorio inteiro (o mesmo da versao embutida no desktop) e a
 * reserva que fica de folga para as linhas de fecho. */
#define SONDA_REPORT_MAX 32768
#define SONDA_BUDGET_RESERVE 512

/* O clipboard que o F11 do Eolita grava como sonda.md. O relatorio e' escrito
 * primeiro no temporario e SO' depois renomeado: o F11 nunca le metade. */
#define SONDA_CLIPBOARD_PATH "/var/run/girotron-clipboard.txt"
#define SONDA_CLIPBOARD_TMP "/var/run/girotron-clipboard.tmp"
#define SONDA_CLIPBOARD_NAME "sonda.md"

/* Quanto do relatorio o console mostra (cortado numa linha inteira). */
#define SONDA_CONSOLE_EXCERPT 900
#define SONDA_CHUNK_MAX 1024
#define SONDA_CLOCK_FORMAT "%d-%m-%Y %H:%M:%S"

/*
 * A coluna compacta dos estados: a mesma traducao que a barra do desktop usa
 * (ativo/aguardando/timeout/off/erro N), para o relatorio se ler como a barra.
 */
static void compact_service_status(const char *status, char *compact,
    size_t capacity)
{
    int error;

    if (capacity == 0)
        return;
    if (status[0] == '\\0' || strncmp(status, "aguardando", 10) == 0) {
        snprintf(compact, capacity, "aguardando");
    } else if (strcmp(status, "ativo") == 0) {
        snprintf(compact, capacity, "ativo");
    } else if (strncmp(status, "iniciando", 9) == 0) {
        snprintf(compact, capacity, "iniciando");
    } else if (strncmp(status, "desativado", 10) == 0) {
        snprintf(compact, capacity, "off");
    } else if (strncmp(status, "tempo esgotado", 14) == 0) {
        snprintf(compact, capacity, "timeout");
    } else if (sscanf(status, "indisponivel (erro %d)", &error) == 1) {
        snprintf(compact, capacity, "erro %d", error);
    } else if (strncmp(status, "indisponivel", 12) == 0) {
        snprintf(compact, capacity, "indisponivel");
    } else {
        snprintf(compact, capacity, "%s", status);
    }
}
"""
assert text.count(marker) == 1, "marcador do cabecalho ambiguo"
text = text.replace(marker, preamble, 1)

# --- 3. product_status: a linha da barra citada no cabecalho ---
log_table_end = "    { NULL, NULL, 0 }\n};\n"
assert log_table_end in text, "fim da tabela sonda_logs nao encontrado"
product_block = log_table_end + """
/* A linha da barra de estado (PCI/AT_WINI) que a sonda cita no cabecalho: e'
 * lida dos mesmos .status que a sonda copia. Nao fala com servico nenhum. */
static char product_status[160] =
    "PCI: aguardando | AT_WINI: aguardando";

static void sonda_refresh_product_status(void)
{
    char pci[64];
    char at_wini[64];
    char pci_short[32];
    char at_wini_short[32];

    sonda_read_small("/var/run/girotron-pci.status", pci, sizeof(pci));
    sonda_read_small("/var/run/girotron-at-wini.status", at_wini,
        sizeof(at_wini));
    compact_service_status(pci, pci_short, sizeof(pci_short));
    compact_service_status(at_wini, at_wini_short, sizeof(at_wini_short));
    snprintf(product_status, sizeof(product_status),
        "PCI:%s | AT_WINI:%s", pci_short, at_wini_short);
}
"""
assert text.count(log_table_end) == 1, "fim da tabela sonda_logs ambiguo"
text = text.replace(log_table_end, product_block, 1)

# --- 4. main(): a barra e' lida antes de escrever o relatorio ---
main_marker = "    sonda_room = SONDA_REPORT_MAX - SONDA_BUDGET_RESERVE;\n"
assert main_marker in text, "linha do tecto em main() nao encontrada"
text = text.replace(
    main_marker,
    main_marker + "    sonda_refresh_product_status();\n",
    1,
)

PATH.write_text(text.replace("\n", "\r\n"), encoding="utf-8", newline="")
print("sonda.c completo: preambulo + compact_service_status + product_status")