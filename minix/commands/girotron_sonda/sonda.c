/* ============================= Sonda GiroTron =============================
 *
 * Binario independente /usr/bin/sonda (fonte em minix/commands/girotron_sonda).
 *
 * O console do Eolita lanca-o com fork() + execl("/usr/bin/sonda"): o
 * comando `sonda` deixou de ser codigo embutido no desktop (2026-12-18).
 *
 * REFORMULADA em 2026-12-17 a pedido do operador: a sonda e' SO' LEITURA DOS
 * REGISTOS DE /var/run. Nao abre dispositivos de /dev, nao monta volumes, nao
 * manda DIOCFLUSH, nao lanca processos nem filhos, nao espera (nem sleep nem
 * alarm) e nao fala com servico nenhum: copia os ficheiros que o arranque, os
 * servicos, os controladores e o proprio desktop ja' gravaram em /var/run
 * (mfs, RAM) -- incluindo o registo do Gerenciador de Status
 * (/var/run/girotron-status.log) -- e escreve o relatorio no clipboard
 * (/var/run/girotron-clipboard.txt), que o F11 do Eolita grava em sonda.md.
 *
 * Porque assim: as versoes anteriores abriam os nos de bloco em O_RDWR,
 * mandavam DIOCFLUSH, montavam gntfs/gfat, liam o $Bitmap/FAT inteiro em
 * pedidos de 4 KB e escreviam um espaco em /dev/tty00 -- o HD ficava a ler e a
 * gravar e, como o VFS serve um pedido de cada vez, o ciclo da interface
 * esperava pelo disco (INVENTARIO §8.12 e §8.13). Ler ficheiros de /var/run
 * (RAM) e' barato e nunca fica preso num disco.
 *
 * O que a sonda le esta' em tres tabelas fixas (nada e' descoberto com opendir:
 * `opendir` nao entra no ciclo do desktop -- .clinerules):
 *   sonda_statuses[]  os .status (estado de cada servico);
 *   sonda_markers[]   os marcadores/pid do arranque (so' stat, sem kill());
 *   sonda_logs[]      os registos (copiados pelo fim, com tecto por ficheiro e
 *                     tecto global do relatorio).
 * Todo o ficheiro e' classificado primeiro com stat() e SO' os ficheiros
 * regulares sao abertos (o FIFO /var/run/girotron-usb.request nunca e' aberto:
 * open() nele bloqueava a interface -- diagnostico de 2026-11-23).
 * ======================================================================== */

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
    if (status[0] == '\0' || strncmp(status, "aguardando", 10) == 0) {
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

/* O que sobra do tecto do relatorio (SONDA_REPORT_MAX) para o que falta
 * escrever: a copia de um registo nunca passa disto. */
static size_t sonda_room;

/* Escreve no relatorio */
static void sonda_emit(FILE *report, const char *bytes, size_t length)
{
    if (report == NULL || length == 0 || sonda_room == 0)
        return;
    if (length > sonda_room)
        length = sonda_room;
    fwrite(bytes, 1, length, report);
    sonda_room -= length;

}

static void sonda_line(FILE *report, const char *format, ...)
{
    char chunk[SONDA_CHUNK_MAX];
    va_list arguments;
    int written;

    va_start(arguments, format);
    written = vsnprintf(chunk, sizeof(chunk), format, arguments);
    va_end(arguments);
    if (written <= 0)
        return;
    if ((size_t)written >= sizeof(chunk))
        written = (int)sizeof(chunk) - 1;
    sonda_emit(report, chunk, (size_t)written);
}

/* "23-11-2026 22:14:03" (hora local) a partir de um time_t. */
static void sonda_stamp(time_t when, char *value, size_t capacity)
{
    struct tm *local;

    if (capacity == 0)
        return;
    value[0] = '\0';
    if (when == (time_t)-1)
        return;
    local = localtime(&when);
    if (local == NULL)
        return;
    if (strftime(value, capacity, SONDA_CLOCK_FORMAT, local) == 0)
        value[0] = '\0';
}

/* "ha 12s" / "ha 3m05s" / "ha 1h07m": a idade e o que faltava para saber se um
 * estado transitivo ainda esta a caminho ou ja morreu. */
static void sonda_age(time_t when, char *value, size_t capacity)
{
    time_t now = time(NULL);
    long seconds;

    if (capacity == 0)
        return;
    value[0] = '\0';
    if (when == (time_t)-1 || now == (time_t)-1)
        return;
    seconds = (long)(now - when);
    if (seconds < 0)
        seconds = 0;
    if (seconds < 60)
        snprintf(value, capacity, "ha %lds", seconds);
    else if (seconds < 3600)
        snprintf(value, capacity, "ha %ldm%02lds", seconds / 60,
            seconds % 60);
    else
        snprintf(value, capacity, "ha %ldh%02ldm", seconds / 3600,
            (seconds % 3600) / 60);
}

/*
 * Le uma linha de um ficheiro PEQUENO de /var/run. stat() primeiro: so' os
 * ficheiros regulares sao abertos, e com O_NONBLOCK -- o FIFO
 * /var/run/girotron-usb.request (e qualquer outro no' especial) fica de fora.
 */
static void sonda_read_small(const char *path, char *value, size_t capacity)
{
    struct stat info;
    ssize_t bytes;
    size_t i;
    int fd;

    if (capacity == 0)
        return;
    value[0] = '\0';
    if (stat(path, &info) != 0 || !S_ISREG(info.st_mode) || info.st_size <= 0)
        return;
    fd = open(path, O_RDONLY | O_NONBLOCK);
    if (fd < 0)
        return;
    bytes = read(fd, value, capacity - 1);
    close(fd);
    if (bytes <= 0) {
        value[0] = '\0';
        return;
    }
    value[bytes] = '\0';
    for (i = 0; i < (size_t)bytes; i++) {
        unsigned char ch = (unsigned char)value[i];

        if (ch == '\n' || ch == '\r') {
            value[i] = '\0';
            break;
        }
        if (ch < 32 || ch > 126)
            value[i] = '.';
    }
}

/*
 * Os .status: os do rc, o do servidor HDC, o do driver de audio e os do
 * desktop (som, rede). O conteudo e' uma linha; a coluna compacta e' a traducao
 * de compact_service_status() (ativo/aguardando/timeout/off/erro N).
 */
typedef struct {
    const char *name;
    const char *path;
} sonda_status_t;

static const sonda_status_t sonda_statuses[] = {
    { "pci",      "/var/run/girotron-pci.status" },
    { "at_wini",  "/var/run/girotron-at-wini.status" },
    { "hdc-boot", "/var/run/girotron-hdc-boot.status" },
    { "hdc",      "/var/run/girotron-hdc.status" },
    { "usb",      "/var/run/girotron-usb.status" },
    { "devmand",  "/var/run/girotron-devmand.status" },
    { "input",    "/var/run/girotron-input.status" },
    { "pckbd",    "/var/run/girotron-pckbd.status" },
    { "hdaudio",  "/var/run/girotron-hdaudio.status" },
    { "som",      "/var/run/girotron-som.status" },
    { "net",      "/var/run/girotron-net.status" },
    { "ia",       "/var/run/girotron-ai-kernel-test.status" }
};

/*
 * Marcadores e pid do arranque: so' stat() (e o valor, nos ficheiros regulares
 * pequenos). Nada de kill(pid, 0): a sonda nao toca em processos.
 */
static const char *const sonda_markers[] = {
    "/var/run/devmand.pid",
    "/var/run/girotron-usbd.started",
    "/var/run/girotron-usbd.ready",
    "/var/run/girotron.desktop.ready",
    "/var/run/girotron-usb.request",
    "/var/run/girotron-pci.lock",
    "/var/run/girotron-hdc-formatted",
    "/var/run/girotron-som.volume"
};

/*
 * Os registos que a sonda copia, pela ordem de importancia para o diagnostico
 * do arranque. `max_bytes` e' o tecto de cada um (copia-se o FIM: num registo
 * de arranque e' a ultima linha que diz onde ficou) e o tecto global
 * (sonda_room) manda em ultimo lugar.
 */
typedef struct {
    const char *note;
    const char *path;
    int max_bytes;
} sonda_log_t;

static const sonda_log_t sonda_logs[] = {
    { "REGISTO DE ARRANQUE (girotron-boot.log)",
      "/var/run/girotron-boot.log", 8192 },
    { "GERENCIADOR DE STATUS (girotron-status.log)",
      "/var/run/girotron-status.log", 6144 },
    { "GERENCIADOR DE STATUS, leitura anterior (girotron-status.log.1)",
      "/var/run/girotron-status.log.1", 4096 },
    { "CONTROLADORES USB / USBD (girotron-hdc.log)",
      "/var/run/girotron-hdc.log", 6144 },
    { "ERROS DO RC (girotron-rc-errors.log)",
      "/var/run/girotron-rc-errors.log", 3072 },
    { "SERVIDOR PCI (girotron-pci-init.log)",
      "/var/run/girotron-pci-init.log", 2048 },
    { "DEVMAND / USB (devmand-debug.log)",
      "/var/run/devmand-debug.log", 3072 },
    { "ENTRADA USB HID (girotron-usb-hid.log)",
      "/var/run/girotron-usb-hid.log", 2048 },
    { "REDE (girotron-net.log)", "/var/run/girotron-net.log", 1536 },
    { "ENTRADA (girotron-input.log)", "/var/run/girotron-input.log", 1536 },
    { "DESKTOP (girotron-desktop.log)", "/var/run/girotron-desktop.log", 1536 },
    { "VIGIA DO CICLO (girotron-cpu.status)",
      "/var/run/girotron-cpu.status", 1536 },
    { "ARRANQUE GRAFICO (girotron-vga-ui.log)",
      "/var/run/girotron-vga-ui.log", 1024 },
    { "VERIFICACAO FAT (girotron-fat-verify.log)",
      "/var/run/girotron-fat-verify.log", 1024 },
    { "URB STATS DO USBD (girotron-urbstats)",
      "/var/run/girotron-urbstats", 256 },
    { "SONDA DO TERMINAL (girotron-bootlog-probe.log)",
      "/var/run/girotron-bootlog-probe.log", 768 },
    { "ESCRITA NO TERMINAL (girotron-bootlog-write.log)",
      "/var/run/girotron-bootlog-write.log", 768 },
    { "IA - ARRANQUE (girotron-ai-kernel-test.log)",
      "/var/run/girotron-ai-kernel-test.log", 768 },
    { "IA - SERVICO (girotron-ai-kernel-test-service.log)",
      "/var/run/girotron-ai-kernel-test-service.log", 768 },
    { "IA - AUTOTESTE (girotron-ai-selftest.log)",
      "/var/run/girotron-ai-selftest.log", 768 },
    { "AVX (girotron-avx-test.log)", "/var/run/girotron-avx-test.log", 768 },
    { "ESCRITA USB (girotron-usb-write-error.log)",
      "/var/run/girotron-usb-write-error.log", 768 },
    { NULL, NULL, 0 }
};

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

static void sonda_report_header(FILE *report, time_t now)
{
    const char *stamp = now != (time_t)-1 ? ctime(&now) : NULL;

    sonda_line(report, "SONDA GIROTRON  %s",
        stamp != NULL ? stamp : "(hora indisponivel)\n");
    sonda_line(report, "== leitura dos registos de /var/run (so' leitura) ==\n");
    sonda_line(report, "  a sonda nao abre dispositivos, nao lanca processos, nao espera\n");
    sonda_line(report, "  nada e nao altera o sistema: copia os registos que o arranque, os\n");
    sonda_line(report, "  servicos e o Gerenciador de Status ja' gravaram em /var/run (RAM).\n");
    sonda_line(report, "  relatorio completo em " SONDA_CLIPBOARD_PATH "\n");
    sonda_line(report, "  o F11 no Eolita escreve-o em " SONDA_CLIPBOARD_NAME "\n");
    sonda_line(report, "  barra de estado : %s\n", product_status);
}

/* Estado de cada servico: o .status, a traducao e a idade. */
static void sonda_statuses_dump(FILE *report)
{
    size_t i;

    sonda_line(report, "\n== ESTADOS DOS SERVICOS (.status em /var/run) ==\n");
    for (i = 0; i < sizeof(sonda_statuses) / sizeof(sonda_statuses[0]); i++) {
        const sonda_status_t *item = &sonda_statuses[i];
        const char *name = item->path + 9;   /* depois de "/var/run/" */
        struct stat info;
        char raw[128];
        char compact[64];
        char age[32];

        if (stat(item->path, &info) != 0) {
            sonda_line(report, "  %-9s ausente     %s\n", item->name, name);
            continue;
        }
        sonda_age(info.st_mtime, age, sizeof(age));
        sonda_read_small(item->path, raw, sizeof(raw));
        compact_service_status(raw, compact, sizeof(compact));
        if (raw[0] != '\0' && strcmp(raw, compact) != 0)
            sonda_line(report, "  %-9s %-11s %-28s %-7s [%s]\n", item->name,
                compact, name, age, raw);
        else
            sonda_line(report, "  %-9s %-11s %-28s %s\n", item->name, compact,
                name, age);
    }
}

/* Marcadores/pid do arranque: stat() e, quando e' texto pequeno, o valor. */
static void sonda_markers_dump(FILE *report)
{
    size_t i;

    sonda_line(report, "\n== MARCADORES E PID DO ARRANQUE (so' stat) ==\n");
    for (i = 0; i < sizeof(sonda_markers) / sizeof(sonda_markers[0]); i++) {
        const char *path = sonda_markers[i];
        struct stat info;
        char age[32];
        char value[64];

        if (stat(path, &info) != 0) {
            sonda_line(report, "  %-36s ausente (errno %d)\n", path,
                errno != 0 ? errno : ENOENT);
            continue;
        }
        sonda_age(info.st_mtime, age, sizeof(age));
        if (S_ISFIFO(info.st_mode)) {
            sonda_line(report, "  %-36s FIFO -- nao e' aberto (open bloquearia)"
                "  %s\n", path, age);
        } else if (S_ISDIR(info.st_mode)) {
            sonda_line(report, "  %-36s diretorio  %s\n", path, age);
        } else if (info.st_size == 0) {
            sonda_line(report, "  %-36s marcador presente (0 bytes)  %s\n", path,
                age);
        } else {
            value[0] = '\0';
            sonda_read_small(path, value, sizeof(value));
            sonda_line(report, "  %-36s %llu bytes '%s'  %s\n", path,
                (unsigned long long)info.st_size, value, age);
        }
    }
}

/*
 * Copia o FIM de um registo. Tectos: `log->max_bytes` por ficheiro e o que
 * sobra do relatorio (sonda_room); quando o relatorio enche, os registos
 * seguintes dizem-se por ler em vez de serem truncados a meio.
 */
static void sonda_log_dump(FILE *report, const sonda_log_t *log)
{
    struct stat info;
    char buffer[SONDA_CHUNK_MAX];
    char age[32];
    char stamp[32];
    off_t start = 0;
    off_t cap;
    ssize_t bytes;
    int last = '\n';
    int fd;

    if (stat(log->path, &info) != 0) {
        sonda_line(report, "\n== %s ==\n  %s ausente (errno %d)\n", log->note,
            log->path, errno != 0 ? errno : ENOENT);
        return;
    }
    sonda_age(info.st_mtime, age, sizeof(age));
    sonda_stamp(info.st_mtime, stamp, sizeof(stamp));
    if (!S_ISREG(info.st_mode)) {
        sonda_line(report, "\n== %s ==\n  %s nao e' ficheiro regular (modo %o): "
            "nao e' lido\n", log->note, log->path, (unsigned)info.st_mode);
        return;
    }
    if (info.st_size == 0) {
        sonda_line(report, "\n== %s ==\n  %s existe mas esta VAZIO (%s; %s)\n",
            log->note, log->path, age, stamp);
        return;
    }
    if (sonda_room < 320) {
        sonda_line(report, "\n== %s ==\n  (relatorio cheio: %s ficou por ler)\n",
            log->note, log->path);
        return;
    }
    cap = (off_t)log->max_bytes;
    if (cap > (off_t)sonda_room - 192)
        cap = (off_t)sonda_room - 192;
    if (cap < 64)
        cap = 64;
    if (info.st_size > cap) {
        start = info.st_size - cap;
        sonda_line(report, "\n== %s ==\n  %s (%llu bytes; ultimos %lld; %s; %s)\n",
            log->note, log->path, (unsigned long long)info.st_size,
            (long long)cap, age, stamp);
    } else {
        sonda_line(report, "\n== %s ==\n  %s (%llu bytes; %s; %s)\n", log->note,
            log->path, (unsigned long long)info.st_size, age, stamp);
    }
    fd = open(log->path, O_RDONLY | O_NONBLOCK);
    if (fd < 0) {
        sonda_line(report, "  open falhou (errno %d: %s)\n",
            errno != 0 ? errno : EIO,
            strerror(errno != 0 ? errno : EIO));
        return;
    }
    if (start > 0 && lseek(fd, start, SEEK_SET) < 0) {
        int error = errno != 0 ? errno : EIO;

        close(fd);
        sonda_line(report, "  seek falhou (errno %d: %s)\n", error,
            strerror(error));
        return;
    }
    for (;;) {
        ssize_t index;

        bytes = read(fd, buffer, sizeof(buffer));
        if (bytes < 0 && errno == EINTR)
            continue;
        if (bytes <= 0)
            break;
        for (index = 0; index < bytes; index++) {
            unsigned char ch = (unsigned char)buffer[index];

            if (ch != '\n' && ch != '\t') {
                if (ch == '\r')
                    ch = ' ';
                else if (ch < 32 || ch > 126)
                    ch = '.';
                buffer[index] = (char)ch;
            }
            last = ch;
        }
        sonda_emit(report, buffer, (size_t)bytes);
        if (sonda_room < 64)
            break;
    }
    close(fd);
    if (last != '\n')
        sonda_line(report, "\n");
}

/* O relatorio inteiro: cabecalho, estados, marcadores e os registos. */
static void sonda_write_report(FILE *report, time_t now)
{
    size_t i;

    sonda_report_header(report, now);
    sonda_statuses_dump(report);
    sonda_markers_dump(report);
    sonda_line(report, "\n== REGISTOS DE /var/run (copiados pelo fim) ==\n");
    for (i = 0; sonda_logs[i].path != NULL; i++)
        sonda_log_dump(report, &sonda_logs[i]);
    sonda_line(report, "\n== FIM DA SONDA (so' registos de /var/run; %lu bytes) ==\n",
        (unsigned long)((SONDA_REPORT_MAX - SONDA_BUDGET_RESERVE) - sonda_room));
}

/*
 * Mostra no console o inicio do relatorio (SONDA_CONSOLE_EXCERPT bytes, cortado
 * numa linha inteira) e a caixa com o tamanho. O relatorio completo fica no
 * clipboard, que o F11 do Eolita grava em sonda.md.
 */
static void sonda_publish(unsigned long total)
{
    char excerpt[SONDA_CONSOLE_EXCERPT + 1];
    FILE *report;
    size_t bytes;

    report = fopen(SONDA_CLIPBOARD_PATH, "r");
    bytes = report != NULL ? fread(excerpt, 1, SONDA_CONSOLE_EXCERPT, report) : 0;
    if (report != NULL)
        fclose(report);
    excerpt[bytes] = '\0';
    if (bytes == SONDA_CONSOLE_EXCERPT) {
        char *cut = strrchr(excerpt, '\n');
        if (cut != NULL)
            *cut = '\0';
    }
    printf("\n[sonda] leitura dos registos de /var/run:\n");
    if (excerpt[0] != '\0') {
        printf("%s", excerpt);
        if (excerpt[strlen(excerpt) - 1] != '\n')
            printf("\n");
    }
    printf("[sonda] relatorio completo (%lu bytes) em " SONDA_CLIPBOARD_PATH
        "; F11 no Eolita grava " SONDA_CLIPBOARD_NAME ".\n", total);
}


int main(void)
{
    FILE *report;
    time_t now = time(NULL);
    unsigned long total;

    printf("\n$ sonda (so leitura dos registos de /var/run)\n");
    report = fopen(SONDA_CLIPBOARD_TMP, "w");
    if (report == NULL) {
        fprintf(stderr, "sonda: nao foi possivel escrever %s (errno %d: %s).\n",
            SONDA_CLIPBOARD_TMP, errno, strerror(errno));
        return 1;
    }
    sonda_room = SONDA_REPORT_MAX - SONDA_BUDGET_RESERVE;
    sonda_refresh_product_status();
    sonda_write_report(report, now);
    if (fclose(report) != 0) {
        fprintf(stderr, "sonda: falha ao fechar %s (errno %d: %s).\n",
            SONDA_CLIPBOARD_TMP, errno, strerror(errno));
        return 1;
    }
    if (rename(SONDA_CLIPBOARD_TMP, SONDA_CLIPBOARD_PATH) != 0) {
        fprintf(stderr, "sonda: falha ao renomear clipboard (errno %d: %s).\n",
            errno, strerror(errno));
        return 1;
    }
    total = (unsigned long)((SONDA_REPORT_MAX - SONDA_BUDGET_RESERVE) - sonda_room);
    sonda_publish(total);
    return 0;
}
