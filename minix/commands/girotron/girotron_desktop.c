#define _POSIX_C_SOURCE 200809L
/* inet_aton/htons: a MINIX expoe-os com esta macro (ver commands/arp/arp.c). */
#define _NETBSD_SOURCE 1

#include <arpa/inet.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <minix/com.h>
#include <minix/const.h>
#include <minix/fb.h>
#include <minix/girotron_hdc.h>
#include <minix/girotron_ipc.h>
#include <minix/input.h>
#include <minix/ipc.h>
#include <minix/sysinfo.h>
#include <minix/syslib.h>
#include <machine/framebuffer.h>
#include <minix/partition.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/times.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/reboot.h>
#include <sys/ioc_disk.h>
#include <sys/ioc_fb.h>
#include <time.h>
#include <unistd.h>
#include "girotron_fat.h"
#include "girotron_inflate.h"
#include "girotron_ntfs.h"
#include "girotron_pkg.h"
/* Tabela do PM (struct mproc): mheader da arvore, via -I no Makefile. Da'
 * NR_PROCS, MP_MAGIC, IN_USE e as flags (ZOMBIE/WAITING/...). */
#include "mproc.h"

/*
 * O MINIX deste ramo nao declara sync() em <unistd.h> (o VFS tem-no, mas o
 * cabecalho nao o expoe): declara-se aqui para o flush do backend MINIX.
 */
extern void sync(void);
/* Tal como sync(), o <unistd.h> deste ramo nao expoe fsync(): declarar aqui
 * e o que garante que o FLUSH do volume FAT chega ao dispositivo. */
extern int fsync(int fd);
/* O MINIX deste ramo tambem nao declara reboot() em <unistd.h>. */
extern int reboot(int how, char *bootstr);

#define MAX_WINDOWS 5
#define MAX_FILES 10
#define TITLE_HEIGHT 30
/* Raio dos cantos arredondados da interface (janelas, botoes, icones do dock,
 * barra de estado e balao MSG). O desenho limita o raio a metade da largura
 * e da altura para nunca degenerar em alturas pequenas. */
#define WINDOW_RADIUS 14
#define BUTTON_RADIUS 7
#define PANEL_RADIUS 8
#define DOCK_RADIUS 10
#define MSG_RADIUS 16
#define INPUT_BATCH 32
#define STORAGE_LOG_CAPACITY (64U * 1024U)
#define STORAGE_LOG_LINE_HEIGHT 12
#define STARTUP_LOG_LINES 15
#define STARTUP_LOG_LINE_LENGTH 160
#define STARTUP_LOG_SCAN_BYTES 16384L

/* Console GiroTron (janela "Terminal"): o desktop lanca cada comando num
 * filho com /bin/sh -c e escreve a saida num ficheiro de /tmp. O desktop
 * NUNCA espera pelo filho (nem wait, nem select com timeout, nem SIGKILL):
 * cada redesenho le apenas os bytes novos, o que mantem a interface viva
 * mesmo quando um comando bloqueia (a sonda IPC antiga matava o HDC). */
#define CONSOLE_CAPACITY 8192U
/* Linha VISUAL do console (depois do wrapping): nunca precisa de mais do que
 * isto, porque as linhas fisicas do terminal sao partidas por palavras. */
#define CONSOLE_ROW_MAX 256
#define CONSOLE_INPUT_MAX 240
#define CONSOLE_LINE_HEIGHT 12
#define CONSOLE_VISIBLE_LINES 14
#define CONSOLE_TITLE_OFFSET 16
#define CONSOLE_ROWS_OFFSET 36
#define CONSOLE_INPUT_OFFSET \
    (CONSOLE_ROWS_OFFSET + CONSOLE_VISIBLE_LINES * CONSOLE_LINE_HEIGHT + 8)
/* Segunda linha: PARAMETROS. Fica sob a linha de comando e e usada como
 * argumentos: `eolita` + `/usr` abre o Eolita na pasta /usr, e qualquer
 * programa externo recebe-os como argv. As setas sobe/desce escolhem a linha
 * que esta a ser escrita. */
#define CONSOLE_ARGS_OFFSET (CONSOLE_INPUT_OFFSET + CONSOLE_LINE_HEIGHT + 1)
#define CONSOLE_BUTTON_OFFSET (CONSOLE_ARGS_OFFSET + 22)
#define CONSOLE_BUTTON_HEIGHT 28
#define CONSOLE_BUTTON_GAP 10
#define CONSOLE_BUTTON_EXEC_WIDTH 96
#define CONSOLE_BUTTON_CLEAR_WIDTH 86
#define CONSOLE_BUTTON_COPY_WIDTH 96
#define CONSOLE_CLIPBOARD_PATH "/var/run/girotron-clipboard.txt"

/*
 * Sonda do GiroTron: comando embutido no console (nao passa pelo /bin/sh) que
 * faz um retrato do arranque -- nos de /dev, estado dos servicos, registos --
 * e descobre onde o disco USB e o HDC ficaram presos. O relatorio completo vai
 * para o clipboard (/var/run/girotron-clipboard.txt, que vive na RAM), pelo que
 * sobrevive a fechar a janela do console; o resumo fica tambem em memoria
 * (sonda_report) e o Eolita pode escreve-lo como ficheiro com F11.
 */
/* 32 KB: o relatorio passou a incluir o registo de arranque do rc
 * (/var/run/girotron-boot.log, varios KB por arranque) alem dos estados, dos
 * tempos e dos rastos. As seccoes de registos vao para o relatorio mas nao para
 * a janela (sonda_store_quiet), pelo que o console mantem o tamanho. */
#define SONDA_REPORT_MAX 32768
/* Copia do relatorio que vai para o disco (com a linha de fim). A gravacao e
 * feita de uma so vez: varios blocos deixavam o tamanho no diretorio a meio
 * se o utilizador removesse a unidade antes do ultimo bloco. */
#define SONDA_WRITE_MAX (SONDA_REPORT_MAX + 512)
#define SONDA_CLIPBOARD_NAME "sonda.md"
#define SONDA_CHUNK_MAX 1024
/* Reserva do tecto do relatorio para cabecalho e linha final. */
#define SONDA_BUDGET_RESERVE 512
/* Exceto (bytes) que o console volta a mostrar do relatorio. */
#define SONDA_CONSOLE_EXCERPT 900
/* A sonda e a fotografia de um arranque a meio: no diagnostico de 2026-11-23
 * mostrou "pci: iniciando" e nao permitia decidir se o PCI acabou ativo ou se
 * expirou os 20 s do rc (a diferenca entre "ha disco USB" e "nao ha nada").
 * Alguns segundos depois volta a ler os estados e o fim do registo: o arranque
 * e um filme, nao uma fotografia. */
#define SONDA_RESAMPLE_SECONDS 12
/*
 * Prazo (segundos) do FILHO da sonda do console: rede de seguranca contra um
 * open()/read() preso num volume que responda devagar (o filho leva `alarm()`
 * e o pai publica o que ja' estiver escrito no relatorio, marcado PARCIAL).
 * 12 s do `sleep` da segunda amostra + 68 s de leituras.
 */
#define SONDA_CHILD_MAX_SECONDS 80
/*
 * Tecto de clusters para a contagem de LIVRES/USADOS que a sonda pede aos
 * volumes: 1M clusters = $Bitmap/FAT de 128 KB (4 GB em clusters de 4 KB).
 * Acima disto a contagem le o $Bitmap (NTFS) ou o FAT inteiro (FAT32 sem
 * contagem no FSInfo) em pedidos de 4 KB -- milhares de leituras. O VFS serve
 * um pedido de cada vez, pelo que isso e' o HD a ler sem parar e o ciclo da
 * interface a espera por cada leitura (sintoma de 2026-12-17). Ver
 * sonda_mount_probe().
 */
#define SONDA_COUNT_LIMIT_CLUSTERS 1048576ULL
/* Tectos dos varrimentos: cada no de bloco aberto custa I/O real no disco USB
 * (dezenas de segundos por operacao), por isso sondam-se todos os nos de /dev
 * com stat() mas so alguns com open(). */
#define SONDA_PROBE_LIMIT 6
#define SONDA_MOUNT_LIMIT 6
#define SONDA_WRITE_LIMIT 4
#define SONDA_LOG_TAIL_BYTES 12288
#define SONDA_TRACE_TAIL_BYTES 4096
/* Relogio da barra de tarefas (topo do ecra): substitui o titulo fixo
 * "GIROTRON" por data e hora locais, atualizadas a cada segundo. */
#define TASKBAR_CLOCK_FORMAT "%d-%m-%Y %H:%M:%S"
#define TASKBAR_CLOCK_MAX 32

/* Botoes do console, na ordem em que sao desenhados (TAB percorre-os). */
#define CONSOLE_BUTTON_EXEC 0
#define CONSOLE_BUTTON_CLEAR 1
#define CONSOLE_BUTTON_COPY 2
#define CONSOLE_BUTTON_PROBE 3
#define CONSOLE_BUTTON_COUNT 4
#define CONSOLE_BUTTON_PROBE_WIDTH 86

enum app_kind {
    APP_HOME,
    APP_MEMORY,
    APP_FILES,
    APP_TERMINAL,
    APP_STORAGE,
    APP_PLAYER,
    APP_LLM,
    APP_STATUS,
    APP_PROCS,
    APP_ASSOC,
    APP_SHELL,
    APP_KIND_COUNT
};

enum memory_focus_target {
    MEMORY_FOCUS_QUERY,
    MEMORY_FOCUS_SEARCH,
    MEMORY_FOCUS_LEARN,
    MEMORY_FOCUS_COUNT
};

/*
 * ------------------------- Dock de letras (A a Z) -----------------------
 *
 * Cada programa do catalogo ocupa um botao com a INICIAL do seu titulo. A
 * faixa de letras aparece "de A a Z conforme existam programas": so entra a
 * letra de que existe pelo menos um programa. Clicar (ou ENTER sobre) a
 * letra abre um submenu vertical PARA CIMA com as linhas dos programas
 * dessa letra, ordenadas pelo uso (o mais usado primeiro) e clicaveis para
 * abrir. As setas "<" e ">" nas laterais deslocam a faixa de letras.
 *
 * A ordem da faixa tambem depende do uso: comeca alfabetica na primeira
 * vez e passa a "mais usado primeiro" a medida que se abrem programas.
 * A contagem vive em /var/run/girotron-dock-usage, pelo que a ordem de
 * arranque se mantem dentro da sessao e, se /var for persistente, entre
 * arranques.
 */
#define DOCK_LETTER_MAX APP_KIND_COUNT
#define DOCK_VISIBLE_LETTERS 5
#define DOCK_LETTER_WIDTH 58
#define DOCK_ARROW_WIDTH 30
#define DOCK_BAR_HEIGHT 56
#define DOCK_USAGE_PATH "/var/run/girotron-dock-usage"
/*
 * Contador do modal de reinicio. A unidade e 50 ms, o mesmo timeout do
 * select() do ciclo principal: e o relogio de recurso quando time() nao
 * devolve nada (maquina sem RTC), caso em que antes o contador nunca
 * chegava a zero e o reinicio automatico nunca acontecia.
 */
#define RESTART_TICK_MS 50
#define RESTART_TOTAL_TICKS (10 * 1000 / RESTART_TICK_MS)
/* One-second UI heartbeat derived from select timeouts, not time(). */
#define DESKTOP_HEARTBEAT_TICKS (1000 / RESTART_TICK_MS)
/* Largura minima da faixa: a UI tem de continuar estavel sem programas. */
#define DOCK_MIN_WIDTH (2 * DOCK_ARROW_WIDTH + 24)
#define DOCK_MENU_WIDTH 264
#define DOCK_MENU_ROW_HEIGHT 26
/* Lado do botao do icone "֍" na barra superior (ao lado da resolucao). */
#define ETERNITY_BUTTON 24
/* inputserver assigns its first keyboard and mouse slots to pckbd. */
#define PCKBD_KEYBOARD_ID 1u
#define USB_HID_KEYBOARD_FIRST_ID 2u
#define USB_HID_KEYBOARD_LAST_ID 4u
#define PCKBD_MOUSE_ID 6u
#define USB_HID_MOUSE_FIRST_ID 7u
#define USB_HID_MOUSE_LAST_ID 9u
#define USB_HID_INPUT_ID_CAPACITY 16

/*
 * Catalogo unico dos programas: titulo, letra e cor deixam de estar em tres
 * vectores paralelos (era onde o dock divergia do titulo da janela). A
 * ordem deste vector e a ordem de desempate do dock e dos submenus.
 */
struct app_descriptor {
    enum app_kind kind;
    const char *title;
    char letter;
    uint32_t color;
};

static const struct app_descriptor app_catalog[APP_KIND_COUNT] = {
    { APP_HOME,     "GiroTron",           'G', 0x2563eb },
    { APP_MEMORY,   "Memoria HDC",        'M', 0x7c3aed },
    { APP_FILES,    "Eolita (Ficheiros)", 'E', 0x16a34a },
    { APP_TERMINAL, "Terminal",           'T', 0x475569 },
    { APP_STORAGE,  "Persistencia HDC",   'P', 0x0f766e },
    { APP_PLAYER,   "Player de audio",    'P', 0xdb2777 },
    { APP_LLM,      "Utilitario IA",      'A', 0x0ea5e9 },
    { APP_STATUS,   "Gerenciador de Status",'S', 0x0e7490 },
    { APP_PROCS,    "Gerenciador de Processos", 'P', 0xb45309 },
    { APP_ASSOC,    "Associacoes de ficheiros", 'A', 0x65a30d },
    { APP_SHELL,    "Shell",                'S', 0x0891b2 }
};

/* --------------------- Player de audio (dock letra 'P') ------------------ */
/*
 * O programa "Player de audio" segue o desenho do resto do desktop: a
 * interface so LE um ficheiro de estado e ESCREVE comandos num fifo -- nunca
 * abre o /dev/audio nem espera por I/O de dispositivo (regra R3). Quem toca e
 * o /usr/bin/player, num processo proprio; se nao estiver a correr, o botao
 * de reproducao lanca-o num filho (fork+execl, sem bloquear o ciclo).
 */
#define PLAYER_STATE_PATH "/var/run/girotron-player.state"
#define PLAYER_CMD_PATH "/var/run/girotron-player.cmd"
#define PLAYER_REQUEST_PATH "/var/run/girotron-player.request"
#define PLAYER_LOG_PATH "/var/run/girotron-player.log"
#define PLAYER_LIBRARY "/desktop/sons"
#define PLAYER_STARTUP_SOUND "/desktop/sons/girotron-startup.wav"
#define PLAYER_POLL_TICKS (DESKTOP_HEARTBEAT_TICKS / 5)   /* ~200 ms */
#define PLAYER_ROWS 8
#define PLAYER_LIST_MAX 24
#define PLAYER_BUTTON_Y 30
#define PLAYER_BUTTON_W 56
#define PLAYER_BUTTON_H 22
#define PLAYER_BUTTON_GAP 6

/* Volume de software partilhado pela caixa de som do topo e pelo Player.
 * O valor inicial e o mesmo que o player usa por omissao (70%): assim a barra
 * nao aparece a 0% num arranque limpo (o /var/run esta em RAM e comeca vazio) e
 * o desktop escreve-o no /var/run/girotron-som.volume, de onde o player o le. */
static int som_volume = 70;           /* 0..100 */
static int som_muted;

static unsigned long player_last_poll;
/* Marca do ultimo lancamento: evita abrir dois players num so gesto (o
 * "carregar faixa" seguido de "play" manda dois comandos de seguida). */
static unsigned long player_launch_stamp;
/* Faixas vistas na pasta de sons (so nomes, para a lista da janela). A lista e
 * lida quando a janela do Player abre (nao no ciclo: um opendir da RAM-root no
 * ciclo principal pode bloquear a interface). */
static char player_list[PLAYER_LIST_MAX][72];
static int player_list_count;

static void player_command(const char *command);
static void player_launch(const char *path);
static void player_launch_once(void);
static void player_ensure_running(void);
static void player_list_rescan(void);
static int player_poll(void);
static void som_volume_load(void);
static void som_activate(void);
static void som_volume_apply(void);

/* Parametros do Eolita (explorador de ficheiros): precisam de estar antes do
 * struct app_window porque a janela guarda este estado. */
#define EOLITE_MAX_ITEMS 120
#define EOLITE_NAME_MAX 64
#define EOLITE_PATH_MAX 144
#define EOLITE_TEXT_MAX 2048
/* Fontes do painel Goto (RAM-disk, ambiente de trabalho, particoes de disco e
 * pendrives). Eram 40 e enchiam-se so com os discos ATA/AHCI: os nomes
 * `cNdMpK` de dez discos dao 40 entradas, e o pendrive ficava sem lugar -- a
 * sonda dizia "2 MINIX, 38 HD, 0 USB" mesmo com `/dev/usb_disk2` publicado pelo
 * devmand (medido em 2026-12-12, ensaio nsB). 64 chega para os discos e para os
 * pendrives. */
#define EOLITE_SOURCES_MAX 64
/* Linhas do painel de unidades/lista: saem da altura da janela
 * (eolite_goto_rows/eolite_list_rows) -- ja' nao ha numero fixo de linhas. */
#define EOLITE_COPY_BUFFER 4096

#define EOLITE_MODE_LIST 0
#define EOLITE_MODE_PREVIEW 1
#define EOLITE_MODE_EDIT 2
#define EOLITE_MODE_NAME 3
#define EOLITE_MODE_CONFIRM 4

/* Foco do teclado dentro do Eolita (ver struct app_window). */
#define EOLITE_FOCUS_LIST 0
#define EOLITE_FOCUS_SOURCES 1

#define EOLITE_BACKEND_MINIX 0
#define EOLITE_BACKEND_FAT 1

typedef struct {
    char name[EOLITE_NAME_MAX];
    char type[10];
    uint32_t size;
    uint32_t cluster;
    uint8_t attr;
} eolite_item_t;

typedef struct {
    char label[32];
    char device[EOLITE_PATH_MAX];
    int backend;
} eolite_source_t;

/* --------------------- Utilitario IA (dock letra 'A') -------------------- */
/* Janela nativa de chat com mini-gestor de ficheiros proprio (escolher o
 * modelo .bin). Todo o I/O/ IPC corre num filho; a interface so le ficheiros. */
#define LLM_INPUT_MAX 200
#define LLM_REPLY_MAX 2048
#define LLM_FILES_MAX 24
#define LLM_NAME_MAX 64
#define LLM_LIST_PATH  "/var/run/girotron-llm-list.txt"
#define LLM_PROMPT_PATH "/var/run/girotron-chat.prompt"
#define LLM_REPLY_PATH  "/var/run/girotron-chat.reply"
#define LLM_TOKENIZER  "/usr/bin/tokenizer.bin"

/* Contentor de UNIDADES (fontes FAT/MINIX) do mini-gestor. */
static const char *const llm_devices[] = {
    "/", "/dev/c0d0p2", "/dev/c0d0p0", "/dev/c0d0p1", "/dev/c0d0p3",
    "/dev/c0d1p0", "/dev/c0d1p1", "/dev/c0d1p2", "/dev/c0d1p3",
    "/dev/usb_disk2"
};
#define LLM_DEVICE_COUNT 10

/* Utilitários desmembrados (Status/Processos/Associações): declarações
 * antecipadas para o núcleo de janelas/teclas as poder chamar. A lógica
 * mora no fim do ficheiro, junto aos outros desenhos de janela. */
#include "girotron_assoc.h"
struct app_window;
static void draw_status(struct app_window *window);
static void draw_procs(struct app_window *window);
static void draw_assoc(struct app_window *window);
static void draw_shell(struct app_window *window);
static void shell_reset(struct app_window *window);
static void shell_prefill_line(struct app_window *window, const char *line);
static void assoc_load_from_fat_async(struct app_window *window);
static int eolite_is_executable(struct app_window *window, const char *name);
static int open_window(enum app_kind app);
static void status_key(struct app_window *window, const struct input_event *event);
static void procs_key(struct app_window *window, const struct input_event *event);
static void assoc_key(struct app_window *window, const struct input_event *event);
static void shell_key(struct app_window *window, const struct input_event *event);
static void util_poll(void);
static void shell_poll(void);
static void shell_line_push_undo(struct app_window *window);
static void shell_line_set(struct app_window *window, const char *line);
static void shell_paste_and_run(struct app_window *window);
static void shell_poll_run(struct app_window *window);
static void shell_hist_push(struct app_window *window, const char *line);
static void shell_commit_line(struct app_window *window);
static void shell_execute_line(struct app_window *window, const char *line);
static int shell_launch_line(struct app_window *window, const char *line);
static int shell_builtin_run(struct app_window *window, const char *line);
static void procs_refresh(struct app_window *window);
static void status_refresh(struct app_window *window);
static void status_add_local_lines(struct app_window *window);
static int desktop_reboot(int how);
static int shell_pty_start(struct app_window *window);
static void shell_pty_stop(struct app_window *window);
static void shell_pty_poll(struct app_window *window);
static void shell_pty_write(struct app_window *window, const char *bytes,
    size_t length);
static int shell_pty_intercept(struct app_window *window, const char *line);

struct app_window {
    int open;
    enum app_kind app;
    int x;
    int y;
    int width;
    int height;
    int restore_x;
    int restore_y;
    int restore_width;
    int restore_height;
    int maximized;
    int minimized;
    int storage_confirmation;
    int storage_tab;
    int storage_log_follow;
    size_t storage_log_scroll;
    int memory_lean_mode;
    enum memory_focus_target memory_focus;
    char query[GIROTRON_HDC_MAX_TEXT + 1];
    char result[GIROTRON_HDC_MAX_TEXT + 1];
    /* Utilitario IA (llama2): chat + mini-gestor de ficheiros proprio. */
    char llm_input[LLM_INPUT_MAX + 1];
    size_t llm_input_length;
    char llm_reply[LLM_REPLY_MAX];
    char llm_status[80];
    char llm_model[LLM_NAME_MAX];
    char llm_source[LLM_NAME_MAX];
    char llm_subpath[240];   /* subpasta atual no mini-gestor ("" = raiz) */
    int llm_focus;          /* 0 = unidades, 1 = ficheiros, 2 = chat */
    int llm_source_index;
    int llm_file_index;
    int llm_file_scroll;
    int llm_file_count;
    char llm_files[LLM_FILES_MAX][LLM_NAME_MAX];
    int llm_file_is_dir[LLM_FILES_MAX];
    pid_t llm_child;
    int llm_child_kind;     /* 0 = nenhum, 1 = listagem, 2 = chat */
    /* Historico da conversa (prompt + resposta), com auto-rolagem para o fim. */
    char llm_log[4096];
    size_t llm_log_len;
    /* Console: linha em edicao, posicao de leitura da saida, scroll e estado. */
    char console_input[CONSOLE_INPUT_MAX + 1];
    size_t console_input_length;
    /* Segunda linha do console: PARAMETROS do comando (argv do programa). */
    char console_args[CONSOLE_INPUT_MAX + 1];
    size_t console_args_length;
    int console_line;      /* 0 = linha do comando, 1 = linha dos parametros */
    size_t console_read_offset;
    size_t console_scroll;
    int console_running;
    pid_t console_pid;
    int console_button_focus;
    /* Eolita: fonte atual, diretorio, lista, seleccao e modo de interacao. */
    int eolite_source;
    int eolite_source_scroll;
    /* Foco do teclado dentro do Eolita: 0 = lista de ficheiros,
     * 1 = contentor das unidades montadas (painel "Goto"). */
    int eolite_focus;
    int eolite_cluster;
    int eolite_count;
    int eolite_selected;
    int eolite_scroll;
    int eolite_mode;
    int eolite_input_length;
    int eolite_text_length;
    /*
     * Previa: primeira linha visivel (rolagem com as setas/PgUp) e o modo
     * imagem (o ficheiro aberto e' um PNG/GIF/BMP descodificado para a cache
     * de imagem, em vez de cair no visor de texto).
     */
    int eolite_text_row;
    int eolite_image_view;
    int eolite_needs_refresh;
    int eolite_action; /* 1 renomear, 2 criar pasta, 3 novo ficheiro */
    int eolite_clipboard_cut;
    int eolite_clipboard_source;
    uint32_t eolite_clipboard_cluster;
    /* Origem do clipboard (permite copiar/cortar entre unidades). */
    int eolite_clipboard_backend;
    int eolite_clipboard_is_dir;
    uint32_t eolite_clipboard_size;
    char eolite_clipboard_device[EOLITE_PATH_MAX];
    char eolite_dir[EOLITE_PATH_MAX];
    char eolite_input[EOLITE_NAME_MAX];
    char eolite_message[72];
    char eolite_clipboard[EOLITE_NAME_MAX];
    char eolite_clipboard_dir[EOLITE_PATH_MAX];
    char eolite_text[EOLITE_TEXT_MAX];
    /* Player de audio: lista de faixas, faixa atual e estado lido do ficheiro
     * que o /usr/bin/player publica (nunca ha I/O de audio no desktop). */
    int player_selected;
    int player_index;
    int player_count;
    int player_position_ms;
    int player_duration_ms;
    int player_volume;
    int player_muted;
    int player_scroll;
    char player_state[32];
    char player_log[112];
    char player_track[96];
    char player_message[72];
    /* Gerenciador de Status / Processos / Associacoes: toda a leitura corre
     * num filho que escreve um ficheiro; a janela so le e desenha. */
    char util_ext[32];
    size_t util_ext_len;
    char util_prog[160];
    size_t util_prog_len;
    int util_focus;          /* 0 = ext, 1 = prog, 2 = lista */
    int util_selected;
    int util_scroll;
    int util_count;
    char util_status[80];
    char util_lines[28][104]; /* linhas de estado/processos (do filho) */
    int util_line_count;
    pid_t util_child;
    int util_child_kind;     /* 0 nenhum, 1 status, 2 procs, 3 assoc-save, 4 assoc-load */
    /* Shell: UMA linha "comando params..." (estilo `dir c:\`), grid
     * ANSI por cima do canal do console (filho + ficheiro, sem PTY/tty). */
    char shell_input[CONSOLE_INPUT_MAX + 1];
    size_t shell_input_length;
    struct { char ch; uint32_t fg; uint32_t bg; } shell_grid[28][96];
    int shell_cols;
    int shell_rows;
    int shell_cx;
    int shell_cy;
    uint32_t shell_fg;
    uint32_t shell_bg;
    int shell_scroll;        /* linhas roladas para tras (0 = fim) */
    int shell_state;         /* 0 texto, 1 ESC, 2 CSI */
    int shell_params[8];
    int shell_nparams;
    int shell_curparam;
    /* Editor de linha integrado no grid (sem caixa de prompt separada):
     * cursor, seleccao, historico, desfazer/refazer e fila de colagem. */
    int shell_cursor;        /* posicao do cursor na linha (0..len) */
    int shell_anchor;        /* inicio da seleccao (-1 = sem seleccao) */
    int shell_hist_idx;      /* -1 = linha nova; >=0 indice no historico */
    char shell_hist[64][CONSOLE_INPUT_MAX + 1];
    int shell_hist_count;
    char shell_undo[CONSOLE_INPUT_MAX + 1];
    char shell_redo[CONSOLE_INPUT_MAX + 1];
    int shell_has_undo;
    int shell_has_redo;
    char shell_search[CONSOLE_INPUT_MAX + 1]; /* Ctrl+R: texto da busca */
    int shell_searching;
    char shell_queue[8][CONSOLE_INPUT_MAX + 1]; /* linhas coladas a executar */
    int shell_queue_count;
    char shell_saved[CONSOLE_INPUT_MAX + 1]; /* linha guardada ao navegar */
    int shell_saved_valid;
    /* Canal PTY interactivo: master do lado do desktop (-1 = desligado),
     * pid do filho da shell. Activado com F2; volta ao canal do console
     * com F2 outra vez ou ESC a fechar. */
    int shell_pty_master;
    pid_t shell_pty_pid;
    int shell_pty_active;
    int shell_pty_restarts; /* reinicios automaticos seguidos (limite 3) */
    /* Scrollback infinito: linhas completas ja' fechadas (editor que se
     * enche de cima para baixo). O grid visivel e' a ultima janela disto. */
    char shell_hist_lines[512][97];
    int shell_hist_line_count;
    /* Buffer alternativo (fullscreen byte-a-byte / sonda em background):
     * ESC[?1049h o activa; ESC[?1049l volta ao scrollback sem perder nada. */
    char shell_alt[28][97];
    int shell_alt_active;
    int shell_alt_cx;
    int shell_alt_cy;
};

/* Teclas de transporte do Player (ver a implementacao mais abaixo). */
static void player_key(struct app_window *window,
    const struct input_event *event);

static const uint8_t font[128][5] = {
    ['A'] = {0x7e, 0x11, 0x11, 0x11, 0x7e},
    ['B'] = {0x7f, 0x49, 0x49, 0x49, 0x36},
    ['C'] = {0x3e, 0x41, 0x41, 0x41, 0x22},
    ['D'] = {0x7f, 0x41, 0x41, 0x22, 0x1c},
    ['E'] = {0x7f, 0x49, 0x49, 0x49, 0x41},
    ['F'] = {0x7f, 0x09, 0x09, 0x09, 0x01},
    ['G'] = {0x3e, 0x41, 0x49, 0x49, 0x7a},
    ['H'] = {0x7f, 0x08, 0x08, 0x08, 0x7f},
    ['I'] = {0x00, 0x41, 0x7f, 0x41, 0x00},
    ['J'] = {0x20, 0x40, 0x41, 0x3f, 0x01},
    ['K'] = {0x7f, 0x08, 0x14, 0x22, 0x41},
    ['L'] = {0x7f, 0x40, 0x40, 0x40, 0x40},
    ['M'] = {0x7f, 0x02, 0x0c, 0x02, 0x7f},
    ['N'] = {0x7f, 0x04, 0x08, 0x10, 0x7f},
    ['O'] = {0x3e, 0x41, 0x41, 0x41, 0x3e},
    ['P'] = {0x7f, 0x09, 0x09, 0x09, 0x06},
    ['Q'] = {0x3e, 0x41, 0x51, 0x21, 0x5e},
    ['R'] = {0x7f, 0x09, 0x19, 0x29, 0x46},
    ['S'] = {0x46, 0x49, 0x49, 0x49, 0x31},
    ['T'] = {0x01, 0x01, 0x7f, 0x01, 0x01},
    ['U'] = {0x3f, 0x40, 0x40, 0x40, 0x3f},
    ['V'] = {0x1f, 0x20, 0x40, 0x20, 0x1f},
    ['W'] = {0x3f, 0x40, 0x30, 0x40, 0x3f},
    ['X'] = {0x63, 0x14, 0x08, 0x14, 0x63},
    ['Y'] = {0x07, 0x08, 0x70, 0x08, 0x07},
    ['Z'] = {0x61, 0x51, 0x49, 0x45, 0x43},
    ['0'] = {0x3e, 0x51, 0x49, 0x45, 0x3e},
    ['1'] = {0x00, 0x42, 0x7f, 0x40, 0x00},
    ['2'] = {0x42, 0x61, 0x51, 0x49, 0x46},
    ['3'] = {0x21, 0x41, 0x45, 0x4b, 0x31},
    ['4'] = {0x18, 0x14, 0x12, 0x7f, 0x10},
    ['5'] = {0x27, 0x45, 0x45, 0x45, 0x39},
    ['6'] = {0x3c, 0x4a, 0x49, 0x49, 0x30},
    ['7'] = {0x01, 0x71, 0x09, 0x05, 0x03},
    ['8'] = {0x36, 0x49, 0x49, 0x49, 0x36},
    ['9'] = {0x06, 0x49, 0x49, 0x29, 0x1e},
    [' '] = {0, 0, 0, 0, 0},
    ['-'] = {0x08, 0x08, 0x08, 0x08, 0x08},
    ['.'] = {0, 0x60, 0x60, 0, 0},
    [':'] = {0, 0x36, 0x36, 0, 0},
    ['/'] = {0x20, 0x10, 0x08, 0x04, 0x02},
    ['?'] = {0x02, 0x01, 0x51, 0x09, 0x06},
    ['!'] = {0, 0, 0x5f, 0, 0},
    ['_'] = {0x40, 0x40, 0x40, 0x40, 0x40},
    ['>'] = {0x41, 0x22, 0x14, 0x08, 0},
    ['<'] = {0, 0x08, 0x14, 0x22, 0x41},
    ['('] = {0, 0x1c, 0x22, 0x41, 0},
    [')'] = {0, 0x41, 0x22, 0x1c, 0},
    /* Minusculas e simbolos: sem eles o console e o explorador de ficheiros
     * mostravam tudo em maiusculas (draw_text forca toupper) e o resto em
     * '?'. Usadas por draw_text_raw(), que preserva a caixa do texto. */
    ['a'] = {0x20, 0x54, 0x54, 0x54, 0x78},
    ['b'] = {0x7f, 0x48, 0x44, 0x44, 0x38},
    ['c'] = {0x38, 0x44, 0x44, 0x44, 0x20},
    ['d'] = {0x38, 0x44, 0x44, 0x48, 0x7f},
    ['e'] = {0x38, 0x54, 0x54, 0x54, 0x18},
    ['f'] = {0x08, 0x7e, 0x09, 0x01, 0x02},
    ['g'] = {0x0c, 0x52, 0x52, 0x52, 0x3e},
    ['h'] = {0x7f, 0x08, 0x04, 0x04, 0x78},
    ['i'] = {0x00, 0x44, 0x7d, 0x40, 0x00},
    ['j'] = {0x20, 0x40, 0x44, 0x3d, 0x00},
    ['k'] = {0x7f, 0x10, 0x28, 0x44, 0x00},
    ['l'] = {0x00, 0x41, 0x7f, 0x40, 0x00},
    ['m'] = {0x7c, 0x04, 0x18, 0x04, 0x78},
    ['n'] = {0x7c, 0x08, 0x04, 0x04, 0x78},
    ['o'] = {0x38, 0x44, 0x44, 0x44, 0x38},
    ['p'] = {0x7c, 0x14, 0x14, 0x14, 0x08},
    ['q'] = {0x08, 0x14, 0x14, 0x18, 0x7c},
    ['r'] = {0x7c, 0x08, 0x04, 0x04, 0x08},
    ['s'] = {0x48, 0x54, 0x54, 0x54, 0x20},
    ['t'] = {0x04, 0x3f, 0x44, 0x40, 0x20},
    ['u'] = {0x3c, 0x40, 0x40, 0x20, 0x7c},
    ['v'] = {0x1c, 0x20, 0x40, 0x20, 0x1c},
    ['w'] = {0x3c, 0x40, 0x30, 0x40, 0x3c},
    ['x'] = {0x44, 0x28, 0x10, 0x28, 0x44},
    ['y'] = {0x0c, 0x50, 0x50, 0x50, 0x3c},
    ['z'] = {0x44, 0x64, 0x54, 0x4c, 0x44},
    [','] = {0, 0x50, 0x30, 0, 0},
    [';'] = {0, 0x56, 0x36, 0, 0},
    ['='] = {0x14, 0x14, 0x14, 0x14, 0x14},
    ['+'] = {0x08, 0x08, 0x3e, 0x08, 0x08},
    ['*'] = {0x14, 0x08, 0x3e, 0x08, 0x14},
    ['@'] = {0x3e, 0x41, 0x5d, 0x55, 0x3e},
    ['#'] = {0x22, 0x7f, 0x22, 0x7f, 0x22},
    ['%'] = {0x62, 0x64, 0x08, 0x13, 0x23},
    ['"'] = {0, 0x07, 0, 0x07, 0},
    ['\''] = {0, 0x07, 0, 0, 0},
    ['['] = {0, 0x7f, 0x41, 0x41, 0},
    [']'] = {0, 0x41, 0x41, 0x7f, 0},
    ['{'] = {0x08, 0x36, 0x41, 0, 0},
    ['}'] = {0, 0x41, 0x36, 0x08, 0},
    ['|'] = {0, 0, 0x7f, 0, 0},
    ['\\'] = {0x02, 0x04, 0x08, 0x10, 0x20}
};

/*
 * ABNT2: acentos, cedilha e as posicoes do teclado portugues.
 *
 * A tabela font[] e ASCII (5x7) e desenhar 25 glifos a mao seria um risco
 * (nao ha como conferi-los sem ecra). Em vez disso cada letra acentuada e
 * composta aqui a partir do glifo base:
 *
 *   - o corpo das minisculas comeca na linha 2, portanto as linhas 0 e 1
 *     ficam livres para o diacritico (agudo, crase, til, circunflexo, trema);
 *   - o 'c' e o 'C' com cedilha sobem uma linha (>>1) para abrir a linha 6 a
 *     cedilha;
 *   - as maiusculas acentuadas (A/E/I/O/U) sao desenhadas sem acento: o corpo
 *     delas ocupa as 7 linhas e o diacritico iria sobrepor-se-lhe. Fica
 *     registado como limitacao da fonte de 5x7.
 *
 * A codificacao e Latin-1 (1 byte por caracter) para que os buffers de texto
 * do desktop (e o strlen) continuem exatamente como estavam.
 */
enum abnt2_mark {
    ABNT2_MARK_NONE,
    ABNT2_MARK_ACUTE,      /* agudo        */
    ABNT2_MARK_GRAVE,      /* crase        */
    ABNT2_MARK_TILDE,      /* til          */
    ABNT2_MARK_CIRC,       /* circunflexo  */
    ABNT2_MARK_TREMA,      /* trema        */
    ABNT2_MARK_CEDILHA     /* cedilha      */
};

struct abnt2_composed {
    unsigned char base;
    unsigned char mark;
};

static const struct abnt2_composed abnt2_composed[256] = {
    [0xC0] = {'A', ABNT2_MARK_NONE},    /* A grave     */
    [0xC1] = {'A', ABNT2_MARK_NONE},    /* A agudo     */
    [0xC2] = {'A', ABNT2_MARK_NONE},    /* A circ.     */
    [0xC3] = {'A', ABNT2_MARK_NONE},    /* A til       */
    [0xC7] = {'C', ABNT2_MARK_CEDILHA}, /* C cedilha   */
    [0xC9] = {'E', ABNT2_MARK_NONE},    /* E agudo     */
    [0xCA] = {'E', ABNT2_MARK_NONE},    /* E circ.     */
    [0xCD] = {'I', ABNT2_MARK_NONE},    /* I agudo     */
    [0xD3] = {'O', ABNT2_MARK_NONE},    /* O agudo     */
    [0xD4] = {'O', ABNT2_MARK_NONE},    /* O circ.     */
    [0xD5] = {'O', ABNT2_MARK_NONE},    /* O til       */
    [0xDA] = {'U', ABNT2_MARK_NONE},    /* U agudo     */
    [0xDC] = {'U', ABNT2_MARK_NONE},    /* U trema     */
    [0xE0] = {'a', ABNT2_MARK_GRAVE},   /* a grave     */
    [0xE1] = {'a', ABNT2_MARK_ACUTE},   /* a agudo     */
    [0xE2] = {'a', ABNT2_MARK_CIRC},    /* a circ.     */
    [0xE3] = {'a', ABNT2_MARK_TILDE},   /* a til       */
    [0xE7] = {'c', ABNT2_MARK_CEDILHA}, /* c cedilha   */
    [0xE9] = {'e', ABNT2_MARK_ACUTE},   /* e agudo     */
    [0xEA] = {'e', ABNT2_MARK_CIRC},    /* e circ.     */
    [0xED] = {'i', ABNT2_MARK_ACUTE},   /* i agudo     */
    [0xF3] = {'o', ABNT2_MARK_ACUTE},   /* o agudo     */
    [0xF4] = {'o', ABNT2_MARK_CIRC},    /* o circ.     */
    [0xF5] = {'o', ABNT2_MARK_TILDE},   /* o til       */
    [0xFA] = {'u', ABNT2_MARK_ACUTE},   /* u agudo     */
    [0xFC] = {'u', ABNT2_MARK_TREMA}    /* u trema     */
};

/*
 * Diacriticos em bits de linha (1U << linha; a linha 0 e o topo). A cedilha
 * usa a linha 6 porque o corpo da letra sobe uma linha nesse caso.
 */
static const uint8_t abnt2_marks[][5] = {
    {0x00, 0x00, 0x00, 0x00, 0x00},   /* NONE     */
    {0x02, 0x03, 0x01, 0x00, 0x00},   /* agudo    */
    {0x00, 0x01, 0x03, 0x02, 0x00},   /* crase    */
    {0x03, 0x03, 0x02, 0x02, 0x00},   /* til      */
    {0x00, 0x02, 0x01, 0x02, 0x00},   /* circ.    */
    {0x00, 0x02, 0x00, 0x02, 0x00},   /* trema    */
    {0x00, 0x40, 0x40, 0x20, 0x00}    /* cedilha  */
};

/*
 * Glifo de um caracter (5 colunas de 7 linhas). Aceita ASCII e os caracteres
 * Latin-1 compostos; o resto sai como '?' (nunca um indice fora da tabela).
 */
static void render_glyph(unsigned char ch, uint8_t out[5])
{
    const struct abnt2_composed *composed;
    int col;

    if (ch >= 128) {
        composed = &abnt2_composed[ch];
        if (composed->base == 0) {
            ch = '?';
        } else {
            for (col = 0; col < 5; col++)
                out[col] = font[composed->base][col];
            if (composed->mark == ABNT2_MARK_CEDILHA) {
                for (col = 0; col < 5; col++)
                    out[col] = (uint8_t)(out[col] >> 1);
            }
            if (composed->mark != ABNT2_MARK_NONE) {
                for (col = 0; col < 5; col++)
                    out[col] |= abnt2_marks[composed->mark][col];
            }
            return;
        }
    }
    if (ch < 32)
        ch = '?';
    for (col = 0; col < 5; col++)
        out[col] = font[ch][col];
}

static uint32_t *pixels;
static uint8_t *framebuffer_output;
static size_t framebuffer_bytes;
static uint32_t screen_width;
static uint32_t screen_height;
static uint32_t stride;
static uint32_t framebuffer_line_length;
static uint32_t framebuffer_bits_per_pixel;
static int framebuffer_fd = -1;
static int keyboard_fd = -1;
static int mouse_fd = -1;
static unsigned long long keyboard_event_count;
static unsigned long long mouse_event_count;
static unsigned long long pckbd_keyboard_event_count;
static unsigned long long usb_hid_keyboard_event_count;
static unsigned long long other_keyboard_event_count;
static unsigned long long pckbd_mouse_event_count;
static unsigned long long usb_hid_mouse_event_count;
static unsigned long long other_mouse_event_count;
static int usb_hid_keyboard_ids[USB_HID_INPUT_ID_CAPACITY];
static int usb_hid_mouse_ids[USB_HID_INPUT_ID_CAPACITY];
static unsigned int usb_hid_keyboard_id_count;
static unsigned int usb_hid_mouse_id_count;
static unsigned int usb_hid_keyboard_report_count;
static unsigned int usb_hid_mouse_report_count;
static off_t usb_hid_log_size = (off_t)-1;
static time_t usb_hid_log_mtime = (time_t)-1;
static int desktop_frames;
static unsigned long desktop_idle_ticks;
/* Contador de iteracoes do ciclo principal, usado pelo rasto GT_LOOP (stderr)
 * e pela linha "desktop loop" do boot-log (le-se no despejo de RAM). */
static long loop_trace_iter;
static unsigned long desktop_empty_readiness_count;
static time_t input_source_report_last;
static int mouse_open_error;
static int keyboard_open_error;
static time_t input_retry_last;
static struct app_window windows[MAX_WINDOWS];
static int z_order[MAX_WINDOWS];
static int z_count;
static int active_window = -1;
static int dock_focus_index = -1;
/* Estado do dock de letras (ver o bloco de defines no topo do ficheiro). */
static char dock_letters[DOCK_LETTER_MAX];   /* letras presentes, por uso */
static int dock_letter_count;
static int dock_letter_page;                 /* 1a letra visivel na faixa */
static int dock_menu_letter = -1;            /* indice da letra com submenu */
static char dock_menu_symbol;                /* letra com submenu aberto */
static int dock_menu_index;                  /* linha realcada no submenu */
static unsigned int dock_use[APP_KIND_COUNT];/* uso por programa */
static int dock_use_dirty;                   /* ha uso por gravar */
/* O ficheiro de uso so e lido depois do primeiro frame estar no ecra: a
 * primeira pintura nao pode depender de stdio (PROCEDIMENTO-GERAL R2/R3). */
static int dock_usage_loaded;
/* ALT esta premido: ALT+TAB permuta as janelas ativas. */
static int alt_down;
/* CTRL premido: CTRL+ALT+DEL abre o modal de reinicio. */
static int ctrl_down;
/* Modal de reinicio: 10 s para reiniciar, ou APAGAR (power off). Nada e
 * escrito no disco enquanto esta aberto; ESC/CANCELAR apaga o pedido. */
static int restart_modal_active;
static time_t restart_started_at;   /* time() na abertura; 0 = sem relogio */
static time_t restart_last_shown;
static int restart_focus;   /* 0 = REINICIAR, 1 = APAGAR */
static int restart_failed;  /* 1 = a ultima tentativa de reiniciar falhou */
/* Relogio de recurso do modal: conta iteracoes de 50 ms do ciclo principal
 * (uma por cada select que expira sem entrada). Sem isto, uma maquina sem
 * RTC ficava com time() a falhar, o contador parado e o reset nunca saia. */
static int restart_ticks_left;
static int restart_tick_pending;
/*
 * Configuracao do MONITOR (2026-12-20): janela aberta no clique do texto
 * "VBE WxH" da barra de topo. Dois seletores -- resolucao (as maiores acima
 * de 1024x768 e as menores abaixo) e cores (16/32 bits) -- e o botao
 * IMPLANTAR. Nao ha mudanca de modo em tempo real: o /service/fb e o arranque
 * fixam o modo VBE (o boot loader chama a BIOS). IMPLANTAR grava a linha
 * "vesa WxHxBB" no BOOT.CFG (ISO9660, /dev/c0d0p0) e abre o modal de reinicio
 * com temporizador; se o reinicio for cancelado, o BOOT.CFG original e'
 * reposto ("cancelar os ajustes do monitor").
 */
struct video_mode_row {
    int width;
    int height;
};
/*
 * Ordem de cima para baixo: maiores que 1024x768 em cima, menores em baixo.
 * 1366x768 (o modo dos portateis/ecras 16:9 e o que o operador tem no Windows)
 * tem mais pixeis que 1024x768 (1366*768 = 1049088 > 786432), por isso fica
 * ACIMA dele e abaixo de 1280x1024.
 */
static const struct video_mode_row video_mode_rows[] = {
    { 1600, 1200 },
    { 1280, 1024 },
    { 1366, 768 },
    { 1024, 768 },
    { 800, 600 },
    { 640, 480 }
};
#define VIDEO_MODE_ROWS \
    ((int)(sizeof(video_mode_rows) / sizeof(video_mode_rows[0])))
#define VIDEO_MODAL_W 420
#define VIDEO_MODAL_H 318
/*
 * Layout vertical do conteudo da janela do monitor: o desenho e o teste do
 * clique saem DESTES numeros (com a entrada 1366x768 a lista passou a ter 6
 * linhas e os seletores de cor/IMPLANTAR desceram uma linha).
 */
#define VIDEO_ROWS_Y 74
#define VIDEO_ROW_H 20
#define VIDEO_CORES_Y (VIDEO_ROWS_Y + VIDEO_MODE_ROWS * VIDEO_ROW_H + 6)
#define VIDEO_BPP_Y (VIDEO_CORES_Y + 14)
#define VIDEO_IMPLANT_Y (VIDEO_BPP_Y + 34)
#define VIDEO_MESSAGE_Y (VIDEO_IMPLANT_Y + 38)
#define VIDEO_BOOTCFG_DEVICE "/dev/c0d0p0"
#define VIDEO_BOOTCFG_BLOCK 2048U
/*
 * Candidatos para o ISO9660 que guarda o BOOT.CFG. No PC real o
 * /dev/c0d0p0 pode ser OUTRA particao (o disco interno do HP) -- o ISO vive
 * na particao que comeca no sector 0 do disco de arranque, e os nos de disco
 * inteiro (/dev/usb_diskN) tambem mostram o PVD no sector 16. O primeiro
 * candidato continua a ser o /dev/c0d0p0 da imagem de teste.
 */
static const char *const video_bootcfg_devices[] = {
    VIDEO_BOOTCFG_DEVICE,
    "/dev/c0d1p0", "/dev/c0d2p0", "/dev/c0d3p0",
    "/dev/usb_disk0", "/dev/usb_disk1", "/dev/usb_disk2", "/dev/usb_disk3",
    "/dev/usb_disk",
    "/dev/c0d0p1", "/dev/c0d1p1", "/dev/c0d2p1", "/dev/c0d3p1",
    "/dev/c0d0p2", "/dev/c0d1p2", "/dev/c0d2p2", "/dev/c0d3p2",
    "/dev/c0d0p3", "/dev/c0d1p3", "/dev/c0d2p3", "/dev/c0d3p3"
};
static char video_bootcfg_device[40];   /* no' onde o BOOT.CFG foi achado */
static int video_bootcfg_device_index = -1;
/* Offset do inicio do volume ISO9660 dentro do no' (0 no caso normal). E' o
 * "registo" que torna a gravacao independente da disposicao do disco; ver
 * video_bootcfg_scan_iso(). */
static unsigned int video_bootcfg_base;
static int video_modal_active;
static int video_sel_row;           /* indice em video_mode_rows[] */
static int video_sel_bpp;           /* 16 ou 32 bits */
static int video_sel_focus;         /* 0 resolucao, 1 cores, 2 implantar */
static char video_modal_message[128];
static int video_bootcfg_pending;   /* BOOT.CFG gravado, a espera do reinicio */
static int video_bootcfg_backup_valid;
static unsigned char video_bootcfg_backup[VIDEO_BOOTCFG_BLOCK];
static unsigned int video_bootcfg_backup_size;
static unsigned int video_bootcfg_backup_extent;
static unsigned int video_bootcfg_backup_record; /* offset absoluto do record */
static unsigned int video_bootcfg_backup_base;   /* base do volume no backup */
/* Registo persistente do modo de video no LBA 1 do disco fixo (AHCI). */
#define VIDEO_RECORD_MAGIC "GTVESA01"
#define VIDEO_RECORD_LBA 1U
#define VIDEO_RECORD_SECTOR 512U
static unsigned char video_record_backup[VIDEO_RECORD_SECTOR];
static int video_record_backup_valid;
static int video_record_used;       /* 1 = a escolha foi para o registo */
static int dock_restore_slot = -1;   /* janela minimizada com F5 a restaurar */
static int cursor_x;
static int cursor_y;
static int dragging_window = -1;
static int drag_dx;
static int drag_dy;
static int file_drag_slot = -1;
static int file_drag_x, file_drag_y, file_drag_moved, file_drag_open;

/*
 * --------------------- Ambiente de trabalho e protetor de ecra -----------
 *
 * O ambiente de trabalho e a pasta /desktop (criada no arranque). Arrastar um
 * ficheiro ou pasta do Eolita para o fundo copia-o para la (mesma maquinaria
 * do copiar/colar do Eolita) e o icone aparece no ambiente de trabalho.
 *
 * O protetor de ecra entra depois de SCREENSAVER_IDLE_SECONDS sem qualquer
 * evento de entrada (teclado ou rato) e sai ao primeiro evento; a arte "@j@"
 * anima com um gradiente ciano -> azul -> magenta -> rosa -> dourado.
 */
#define DESKTOP_DIR "/desktop"
#define DESKTOP_LABEL "Ambiente de trabalho"
/* Pasta que os icones do ambiente de trabalho mostram (a raiz do RAM-disk). */
#define DESKTOP_ICON_DIR DESKTOP_DIR
#define DESKTOP_ICON_MAX 12
#define DESKTOP_ICON_W 120
#define DESKTOP_ICON_H 64
#define SCREENSAVER_IDLE_SECONDS 60
#define SCREENSAVER_TICKS (SCREENSAVER_IDLE_SECONDS * (1000 / RESTART_TICK_MS))
#define SCREENSAVER_STEP_TICKS 5
#define SCREENSAVER_PHASE_MAX 1000
#define SCREENSAVER_ROWS 14
#define SCREENSAVER_COLUMNS 28

static char desktop_icon_name[DESKTOP_ICON_MAX][EOLITE_NAME_MAX + 1];
static int desktop_icon_is_dir[DESKTOP_ICON_MAX];
static int desktop_icon_count;
static int desktop_window_slot = -1;
static unsigned long desktop_icons_stamp;
static unsigned long screensaver_idle_ticks;
static unsigned int screensaver_phase;
static int screensaver_on;
static void eolite_drop(void);

/* ------------------ Dock de letras: uso, ordem e submenus --------------- */

/* Soma do uso dos programas com a inicial `letter` (0 se nao existir). */
static unsigned int dock_letter_use(char letter)
{
    int i;
    unsigned int total = 0u;

    for (i = 0; i < APP_KIND_COUNT; i++) {
        if (app_catalog[i].letter == letter)
            total += dock_use[app_catalog[i].kind];
    }
    return total;
}

/*
 * Reconstroi a faixa de letras do dock: uma letra por inicial existente no
 * catalogo (e so essas -- "de A a Z conforme existam programas"), ordenada
 * por uso decrescente e, em caso de empate, alfabeticamente. Com todos os
 * contadores a zero (primeiro arranque) a faixa sai alfabetica.
 */
static void dock_rebuild_letters(void)
{
    char letters[APP_KIND_COUNT];
    int count = 0;
    int i;

    for (i = 0; i < APP_KIND_COUNT; i++) {
        char letter = app_catalog[i].letter;
        int seen = 0;
        int j;

        for (j = 0; j < count; j++) {
            if (letters[j] == letter)
                seen = 1;
        }
        if (!seen)
            letters[count++] = letter;
    }
    for (i = 1; i < count; i++) {
        char current = letters[i];
        unsigned int use = dock_letter_use(current);
        int j = i - 1;

        while (j >= 0 && (dock_letter_use(letters[j]) < use ||
                (dock_letter_use(letters[j]) == use &&
                 letters[j] > current))) {
            letters[j + 1] = letters[j];
            j--;
        }
        letters[j + 1] = current;
    }
    for (i = 0; i < count; i++)
        dock_letters[i] = letters[i];
    dock_letter_count = count;
    if (dock_letter_page + DOCK_VISIBLE_LETTERS > dock_letter_count) {
        dock_letter_page = dock_letter_count - DOCK_VISIBLE_LETTERS;
        if (dock_letter_page < 0)
            dock_letter_page = 0;
    }
}

/*
 * Contagem de uso por programa, em /var/run/girotron-dock-usage. A chave e
 * o indice do catalogo (estavel) e a letra vai atras como comentario para o
 * ficheiro se poder ler a olho.
 */
static void dock_usage_load(void)
{
    FILE *file;
    char line[80];
    unsigned int loaded[APP_KIND_COUNT];
    int i;

    for (i = 0; i < APP_KIND_COUNT; i++)
        loaded[i] = 0u;
    file = fopen(DOCK_USAGE_PATH, "r");
    if (file != NULL) {
        while (fgets(line, sizeof(line), file) != NULL) {
            int kind;
            unsigned int count;

            if (line[0] == '#')
                continue;
            if (sscanf(line, "%d %u", &kind, &count) == 2) {
                if (kind >= 0 && kind < APP_KIND_COUNT)
                    loaded[app_catalog[kind].kind] = count;
            }
        }
        fclose(file);
    }
    /* SOMA ao que ja foi contado nesta sessao em vez de substituir: o
     * primeiro frame (e a janela inicial) ja contaram uso antes de o
     * ficheiro ser lido. */
    for (i = 0; i < APP_KIND_COUNT; i++)
        dock_use[i] += loaded[i];
    dock_usage_loaded = 1;
    dock_rebuild_letters();
}

static void dock_usage_save(void)
{
    FILE *file;
    int i;

    /* A marca baixa ANTES do fopen: se /var/run nao for gravavel, o desktop
     * nao pode ficar a tentar gravar em cada frame do ciclo. */
    dock_use_dirty = 0;
    file = fopen(DOCK_USAGE_PATH, "w");
    if (file == NULL)
        return;
    fprintf(file, "# girotron dock usage v1 (indice usos letra)\n");
    for (i = 0; i < APP_KIND_COUNT; i++)
        fprintf(file, "%d %u %c\n", i, dock_use[app_catalog[i].kind],
            app_catalog[i].letter);
    fclose(file);
}

/*
 * Conta um uso e reordena o dock. Chamado em open_window() e na
 * restauracao de uma janela minimizada, pelo que o rato e o teclado contam
 * exactamente da mesma maneira.
 */
static void dock_note_use(enum app_kind app)
{
    if (app < 0 || app >= APP_KIND_COUNT)
        return;
    dock_use[app]++;
    dock_use_dirty = 1;
    dock_rebuild_letters();
}

/*
 * Programa da linha `row` do submenu aberto pela letra `letter`. As linhas
 * sao os programas dessa inicial por uso decrescente (empate pela ordem do
 * catalogo). Devolve -1 quando a linha nao existe.
 */
static int dock_menu_kind(char letter, int row)
{
    int order[APP_KIND_COUNT];
    int count = 0;
    int i;

    if (row < 0)
        return -1;
    for (i = 0; i < APP_KIND_COUNT; i++) {
        if (app_catalog[i].letter == letter)
            order[count++] = i;
    }
    for (i = 1; i < count; i++) {
        int current = order[i];
        unsigned int use = dock_use[app_catalog[current].kind];
        int j = i - 1;

        while (j >= 0 &&
               dock_use[app_catalog[order[j]].kind] < use) {
            order[j + 1] = order[j];
            j--;
        }
        order[j + 1] = current;
    }
    if (row >= count)
        return -1;
    return app_catalog[order[row]].kind;
}

static int dock_letter_rows(char letter)
{
    int i;
    int count = 0;

    for (i = 0; i < APP_KIND_COUNT; i++) {
        if (app_catalog[i].letter == letter)
            count++;
    }
    return count;
}

/*
 * Segundos que faltam para o reinicio automatico. Usa o relogio de parede
 * quando ele existe e, quando time() falha (maquina sem RTC), o contador de
 * ticks de 50 ms do ciclo principal. Sendo o unico sitio que faz esta
 * conta, o texto do modal e a accao automatica nunca divergem.
 */
static long restart_seconds_left(void)
{
    if (restart_started_at != (time_t)0) {
        time_t now = time(NULL);

        if (now != (time_t)-1) {
            long elapsed = (long)(now - restart_started_at);
            long remaining = 10 - elapsed;

            return remaining > 0 ? remaining : 0;
        }
    }
    return (long)(((long)restart_ticks_left * RESTART_TICK_MS + 999) / 1000);
}

static char product_status[160] =
    "PCI: aguardando | AT_WINI: aguardando | HDC: aguardando";
static time_t status_last_check;
/* Detalhe do HDC recolhido SO por accao do utilizador (clique, TAB, ENTER).
 * O desenho nunca pede IPC: o servico HDC faz I/O lento no disco USB (dezenas
 * de segundos por operacao), e a sonda antiga em filho era morta a meio de um
 * sendrec, deixando o servico encravado e a interface congelada. */
static girotron_hdc_status_t storage_detail;
static int storage_detail_result;
static int storage_detail_valid;
static char storage_log[STORAGE_LOG_CAPACITY];
static char storage_log_next[STORAGE_LOG_CAPACITY];
static size_t storage_log_length;
static time_t storage_log_last_check;

static int open_framebuffer(void);
static void refresh_storage_detail(void);
static void hdc_status_token(char *token, size_t capacity);
static void read_status_component(const char *path, char *value,
    size_t capacity);
static void draw_storage_diagnostics(struct app_window *window, int top);
static void draw_usb_disk_presence(int x, int y);
static void console_reset(int slot);
/* INET manual (2026-12-01): ativa o inet a pedido (botao/console). */
static void net_activate(void);
/* Modal de configuracao de internet (DHCP ou IP estatico, CTRL+ALT+N). */
static void netcfg_modal_open(void);
static int netcfg_modal_key(const struct input_event *event);
static void draw_netcfg_modal(void);
static int refresh_storage_diagnostics(void);
static void scroll_storage_log(struct app_window *window, int direction);
static int read_startup_diagnostics(
    char lines[STARTUP_LOG_LINES][STARTUP_LOG_LINE_LENGTH]);
static int request_usb_start(void);
static int dirty = 1;
static int input_failed;

static void remember_usb_hid_id(int id, int *ids, unsigned int *count)
{
    unsigned int i;

    if (id <= 0 || *count >= USB_HID_INPUT_ID_CAPACITY)
        return;
    for (i = 0; i < *count; i++) {
        if (ids[i] == id)
            return;
    }
    ids[(*count)++] = id;
}

static void refresh_usb_hid_status(void)
{
    struct stat status;
    FILE *log;
    char line[192];
    off_t size;
    time_t mtime;

    if (stat("/var/run/girotron-usb-hid.log", &status) != 0)
        return;
    size = status.st_size;
    mtime = status.st_mtime;
    if (size == usb_hid_log_size && mtime == usb_hid_log_mtime)
        return;
    log = fopen("/var/run/girotron-usb-hid.log", "r");
    if (log == NULL)
        return;

    usb_hid_keyboard_id_count = 0;
    usb_hid_mouse_id_count = 0;
    usb_hid_keyboard_report_count = 0;
    usb_hid_mouse_report_count = 0;
    while (fgets(line, sizeof(line), log) != NULL) {
        char *ids = strstr(line, "input IDs keyboard=");
        int keyboard_id;
        int mouse_id;

        if (ids != NULL &&
            sscanf(ids, "input IDs keyboard=%d mouse=%d", &keyboard_id,
                &mouse_id) == 2) {
            remember_usb_hid_id(keyboard_id, usb_hid_keyboard_ids,
                &usb_hid_keyboard_id_count);
            remember_usb_hid_id(mouse_id, usb_hid_mouse_ids,
                &usb_hid_mouse_id_count);
        }
        if (strstr(line, "keyboard report received") != NULL)
            usb_hid_keyboard_report_count++;
        if (strstr(line, "mouse report received") != NULL)
            usb_hid_mouse_report_count++;
    }
    (void)fclose(log);
    usb_hid_log_size = size;
    usb_hid_log_mtime = mtime;
}

static int input_id_is_usb_hid(unsigned int id, const int *ids,
    unsigned int count)
{
    unsigned int i;

    for (i = 0; i < count; i++) {
        if (id == (unsigned int)ids[i])
            return 1;
    }
    return 0;
}

static void count_input_source(const struct input_event *event, int mouse)
{
    unsigned int device_id = event->devid;

    refresh_usb_hid_status();
    if (mouse) {
        if (input_id_is_usb_hid(device_id, usb_hid_mouse_ids,
                usb_hid_mouse_id_count))
            usb_hid_mouse_event_count++;
        else if (device_id == PCKBD_MOUSE_ID)
            pckbd_mouse_event_count++;
        else if (usb_hid_mouse_id_count == 0 &&
            device_id >= USB_HID_MOUSE_FIRST_ID &&
            device_id <= USB_HID_MOUSE_LAST_ID)
            usb_hid_mouse_event_count++;
        else
            other_mouse_event_count++;
    } else {
        if (input_id_is_usb_hid(device_id, usb_hid_keyboard_ids,
                usb_hid_keyboard_id_count))
            usb_hid_keyboard_event_count++;
        else if (device_id == PCKBD_KEYBOARD_ID)
            pckbd_keyboard_event_count++;
        else if (usb_hid_keyboard_id_count == 0 &&
            device_id >= USB_HID_KEYBOARD_FIRST_ID &&
            device_id <= USB_HID_KEYBOARD_LAST_ID)
            usb_hid_keyboard_event_count++;
        else
            other_keyboard_event_count++;
    }
}

static void report_input_sources(void)
{
    time_t now = time(NULL);

    if (now == (time_t)-1 || now == input_source_report_last)
        return;
    input_source_report_last = now;
    fprintf(stderr,
        "GIROTRON_INPUT_SOURCES: keyboard total=%llu pckbd=%llu "
        "usb_hid=%llu other=%llu; mouse total=%llu pckbd=%llu "
        "usb_hid=%llu other=%llu\n",
        keyboard_event_count, pckbd_keyboard_event_count,
        usb_hid_keyboard_event_count, other_keyboard_event_count,
        mouse_event_count, pckbd_mouse_event_count,
        usb_hid_mouse_event_count, other_mouse_event_count);
}

static uint32_t rgb(unsigned int red, unsigned int green, unsigned int blue)
{
    return (red << 16) | (green << 8) | blue;
}

static void fill_rect(int x, int y, int width, int height, uint32_t color)
{
    int row;
    int left = x < 0 ? 0 : x;
    int top = y < 0 ? 0 : y;
    int right = x + width > (int)screen_width ?
        (int)screen_width : x + width;
    int bottom = y + height > (int)screen_height ?
        (int)screen_height : y + height;

    if (left >= right || top >= bottom)
        return;
    for (row = top; row < bottom; row++) {
        uint32_t *line = (uint32_t *)((uint8_t *)pixels +
            (size_t)row * stride);
        int col;
        for (col = left; col < right; col++)
            line[col] = color;
    }
}

/* Mistura uma cor sobre o que ja esta no framebuffer (alpha 0..255), para o
 * balao de notificacao ficar translucido como no Android. */
static void fill_rect_blend(int x, int y, int width, int height,
    uint32_t color, unsigned int alpha)
{
    int row;
    int left = x < 0 ? 0 : x;
    int top = y < 0 ? 0 : y;
    int right = x + width > (int)screen_width ?
        (int)screen_width : x + width;
    int bottom = y + height > (int)screen_height ?
        (int)screen_height : y + height;
    uint32_t source_red = (color >> 16) & 0xff;
    uint32_t source_green = (color >> 8) & 0xff;
    uint32_t source_blue = color & 0xff;

    if (alpha > 255)
        alpha = 255;
    if (left >= right || top >= bottom || alpha == 0)
        return;
    for (row = top; row < bottom; row++) {
        uint32_t *line = (uint32_t *)((uint8_t *)pixels +
            (size_t)row * stride);
        int col;
        for (col = left; col < right; col++) {
            uint32_t previous = line[col];
            uint32_t red = (previous >> 16) & 0xff;
            uint32_t green = (previous >> 8) & 0xff;
            uint32_t blue = previous & 0xff;

            red = (source_red * alpha + red * (255u - alpha)) / 255u;
            green = (source_green * alpha + green * (255u - alpha)) / 255u;
            blue = (source_blue * alpha + blue * (255u - alpha)) / 255u;
            line[col] = (red << 16) | (green << 8) | blue;
        }
    }
}

/*
 * Cantos arredondados. Estas rotinas sao a base visual comum da interface:
 * janelas, botoes, icones do dock, barra de estado e balao MSG usam-nas para
 * o mesmo raio em todo o ambiente.
 */

/* Raiz quadrada inteira (sem libm) usada no tracado dos quartos de circulo. */
static unsigned int round_sqrt(unsigned int value)
{
    unsigned int root = 0;
    unsigned int bit = 1u << 30;

    while (bit > value)
        bit >>= 2;
    while (bit != 0) {
        if (value >= root + bit) {
            value -= root + bit;
            root = (root >> 1) + bit;
        } else {
            root >>= 1;
        }
        bit >>= 2;
    }
    return root;
}

/* Deslocamento horizontal do canto na linha `row` de um retangulo de altura
 * `height` com cantos de raio `radius`: 0 no miolo e crescente nos extremos. */
static int round_coner_inset(int row, int height, int radius)
{
    int distance;
    int half;
    int half_distance;
    int difference;
    unsigned int inside;

    if (radius <= 0 || height <= 0 || row < 0 || row >= height)
        return 0;
    if (row < radius)
        distance = radius - 1 - row;
    else if (row >= height - radius)
        distance = row - (height - radius);
    else
        return 0;
    half = 2 * radius;
    half_distance = 2 * distance + 1;
    difference = half * half - half_distance * half_distance;
    inside = difference > 0 ? round_sqrt((unsigned int)difference) : 0u;
    return radius - (int)(inside / 2u);
}

/* Retangulo de cantos arredondados. radius <= 0 desenha um retangulo normal
 * e o desenho fica sempre cortado aos limites do ecra. */
static void fill_round_rect(int x, int y, int width, int height, int radius,
    uint32_t color)
{
    int row;

    if (width <= 0 || height <= 0)
        return;
    if (radius > width / 2)
        radius = width / 2;
    if (radius > height / 2)
        radius = height / 2;
    if (radius <= 0) {
        fill_rect(x, y, width, height, color);
        return;
    }
    for (row = 0; row < height; row++) {
        int inset = round_coner_inset(row, height, radius);
        int span = width - 2 * inset;

        if (span > 0)
            fill_rect(x + inset, y + row, span, 1, color);
    }
}

/* Como fill_round_rect, mas mistura a cor sobre o fundo (alpha 0..255), para
 * o balao MSG continuar translucido como no Android. */
static void fill_round_rect_blend(int x, int y, int width, int height,
    int radius, uint32_t color, unsigned int alpha)
{
    int row;

    if (width <= 0 || height <= 0)
        return;
    if (radius > width / 2)
        radius = width / 2;
    if (radius > height / 2)
        radius = height / 2;
    if (radius <= 0) {
        fill_rect_blend(x, y, width, height, color, alpha);
        return;
    }
    for (row = 0; row < height; row++) {
        int inset = round_coner_inset(row, height, radius);
        int span = width - 2 * inset;

        if (span > 0)
            fill_rect_blend(x + inset, y + row, span, 1, color, alpha);
    }
}

/* Contono de `thickness` pixels com os mesmos cantos arredondados. */
static void draw_round_outline(int x, int y, int width, int height,
    int radius, int thickness, uint32_t color)
{
    int row;

    if (width <= 0 || height <= 0 || thickness <= 0)
        return;
    if (radius > width / 2)
        radius = width / 2;
    if (radius > height / 2)
        radius = height / 2;
    if (thickness > height / 2)
        thickness = height / 2;
    if (radius <= 0) {
        fill_rect(x, y, width, thickness, color);
        fill_rect(x, y + height - thickness, width, thickness, color);
        fill_rect(x, y, thickness, height, color);
        fill_rect(x + width - thickness, y, thickness, height, color);
        return;
    }
    for (row = 0; row < height; row++) {
        int inset = round_coner_inset(row, height, radius);

        if (row < thickness || row >= height - thickness) {
            fill_rect(x + inset, y + row, width - 2 * inset, 1, color);
            continue;
        }
        fill_rect(x + inset, y + row, thickness, 1, color);
        fill_rect(x + width - inset - thickness, y + row, thickness, 1,
            color);
    }
}

static void draw_circle(int center_x, int center_y, int radius,
    uint32_t color)
{
    int y;
    for (y = -radius; y <= radius; y++) {
        int x;
        for (x = -radius; x <= radius; x++) {
            if (x * x + y * y <= radius * radius)
                fill_rect(center_x + x, center_y + y, 1, 1, color);
        }
    }
}

/*
 * Icone "֍" (sinal da eternidade) da barra superior: oito petalas em volta
 * de um miolo vazado. E desenhado a primitivas porque a fonte 5x7 nao tem
 * glifo para este simbolo. Fica ao lado da resolucao e e o atalho do modal
 * que reinicia ou desliga o sistema.
 */
static const int eternity_petal_dx[8] = { 10, 7, 0, -7, -10, -7, 0, 7 };
static const int eternity_petal_dy[8] = { 0, 7, 10, 7, 0, -7, -10, -7 };

static void draw_eternity_icon(int center_x, int center_y, int radius,
    uint32_t ink, uint32_t paper)
{
    int k;

    if (radius < 4)
        radius = 4;
    for (k = 0; k < 8; k++) {
        int dx = eternity_petal_dx[k] * radius / 20;
        int dy = eternity_petal_dy[k] * radius / 20;

        draw_circle(center_x + dx, center_y + dy, radius / 2, ink);
    }
    draw_circle(center_x, center_y, radius / 2, paper);
    draw_circle(center_x, center_y, radius / 5, ink);
}

/*
 * Caixa do icone "֍" na barra superior, ao lado do texto "VBE WxH". E a
 * unica funcao que calcula esta posicao, para o desenho e o clique
 * apontarem exactamente aos mesmos pixeis. Devolve 0 quando o icone nao
 * cabe no ecra.
 */
static int eternity_button_box(int *box_x, int *box_y, int *box_size)
{
    char mode_text[32];
    int mode_width;
    int icon_x;

    snprintf(mode_text, sizeof(mode_text), "VBE %ux%u", screen_width,
        screen_height);
    /* draw_text() usa 6 px por caracter a escala 1. */
    mode_width = (int)strlen(mode_text) * 6;
    if (mode_width + 20 >= (int)screen_width)
        return 0;
    icon_x = (int)screen_width - mode_width - 14 - ETERNITY_BUTTON - 10;
    if (icon_x <= 4)
        return 0;
    if (box_x != NULL)
        *box_x = icon_x;
    if (box_y != NULL)
        *box_y = 3;
    if (box_size != NULL)
        *box_size = ETERNITY_BUTTON;
    return 1;
}

/* ================= Regra de padding das janelas (uma so) =================
 *
 * Todo o texto desenhado DENTRO de uma janela respeita a margem interior:
 * WINDOW_PAD_X pixels a esquerda e a direita da moldura. A regra e imposta no
 * unico sitio por onde passa TODO o texto (draw_text/draw_text_raw), que
 * recortam os glifos que sairiam do retangulo ativo e trocam o fim de uma
 * linha comprida por "...". Assim qualquer programa -- mesmo um que se
 * esqueca de medir a largura -- nunca escreve por cima da moldura lateral.
 * Fora das janelas (barra de tarefas, dock, baloes, modais) o recorte fica
 * desligado e o desenho continua a ser limitado so pelo ecra.
 */
#define WINDOW_PAD_X 12
#define WINDOW_PAD_Y 4
static int text_clip_active;
static int text_clip_left;
static int text_clip_top;
static int text_clip_right;
static int text_clip_bottom;

/* 1 quando o glifo (x,y) cabe no recorte ativo (ou quando nao ha recorte). */
static int text_clip_ok(int x, int y, int scale)
{
    if (!text_clip_active)
        return 1;
    if (x < text_clip_left || x + 6 * scale > text_clip_right)
        return 0;
    if (y < text_clip_top || y + 7 * scale > text_clip_bottom)
        return 0;
    return 1;
}

/*
 * Corta uma linha que nao cabe na margem, terminando em "...". Devolve o
 * proprio `text` quando cabe (ou quando nao ha recorte ativo, ou quando o
 * texto tem varias linhas -- ai o recorte e feito glifo a glifo).
 */
static const char *text_fit_to_clip(int x, const char *text, int scale,
    char *out, size_t capacity)
{
    size_t length = strlen(text);
    int unit = 6 * scale;
    int room;

    if (!text_clip_active || strchr(text, '\n') != NULL)
        return text;
    if (text_clip_right - x >= (int)length * unit)
        return text;                       /* cabe: nada a cortar */
    if (length + 1 > capacity)
        return text;                       /* enorme: recorte por glifo */
    room = (text_clip_right - x) / unit;
    if (room < 4)
        return text;                       /* nem o "..." cabe */
    if ((size_t)room >= capacity)
        return text;
    memcpy(out, text, (size_t)(room - 3));
    out[room - 3] = '.';
    out[room - 2] = '.';
    out[room - 1] = '.';
    out[room] = '\0';
    return out;
}

/* Liga o recorte ao retangulo interior da janela (margem incluida). */
static void window_clip_begin(const struct app_window *window)
{
    text_clip_left = window->x + WINDOW_PAD_X;
    text_clip_right = window->x + window->width - WINDOW_PAD_X;
    text_clip_top = window->y + TITLE_HEIGHT + WINDOW_PAD_Y;
    text_clip_bottom = window->y + window->height - WINDOW_PAD_Y;
    /* Janela muito estreita: a margem nunca come o espaco todo. */
    if (text_clip_right < text_clip_left + 6)
        text_clip_right = window->x + window->width - 4;
    if (text_clip_bottom < text_clip_top + 7)
        text_clip_bottom = window->y + window->height - 2;
    text_clip_active = 1;
}

/* Recorte da barra de titulo: a esquerda dos botoes coloridos, a direita da
 * margem. Sem isto um titulo comprido passava por cima da moldura. */
static void window_clip_title(const struct app_window *window)
{
    text_clip_left = window->x + 74;
    text_clip_right = window->x + window->width - WINDOW_PAD_X;
    text_clip_top = window->y + 2;
    text_clip_bottom = window->y + TITLE_HEIGHT - 2;
    if (text_clip_right < text_clip_left + 6)
        text_clip_right = window->x + window->width - 4;
    text_clip_active = 1;
}

static void text_clip_end(void)
{
    text_clip_active = 0;
}

/* ===================== Texto com paragrafos (wrapping) ====================
 *
 * draw_text() desenha uma linha e o recorte corta o que nao cabe. Para as
 * AREAS DE TEXTO (consola/sonda, registos, modais) cortar nao chega: o texto
 * tem de continuar na linha seguinte, dentro da margem. Estas funcoes fazem o
 * contrario do corte -- partem o paragrafo nas palavras.
 *
 * A largura de referencia e a margem interior (recorte ativo), pelo que o
 * resultado respeita sempre o padding global da janela.
 */

/* O paragrafo desenha-se com draw_text_raw (definido mais abaixo). */
static void draw_text_raw(int x, int y, const char *text, uint32_t color,
    int scale);

/* Uma linha visual em preparacao (usada pelo iterador abaixo). */
typedef struct {
    const char *text;
    size_t length;
    size_t index;
    int columns;          /* caracteres que cabem por linha */
} text_wrap_t;

/* Caracteres que cabem entre `x` e `limit_x` (pelo menos 1). */
static int text_columns(int x, int limit_x, int scale)
{
    int unit = 6 * scale;
    int columns = (limit_x - x) / unit;

    return columns > 0 ? columns : 1;
}

/* Limite direito efetivo: o recorte ativo aperta-o quando existe. */
static int text_limit(int limit_x)
{
    if (text_clip_active && text_clip_right < limit_x)
        return text_clip_right;
    return limit_x;
}

static void text_wrap_begin(text_wrap_t *wrap, const char *text, size_t length,
    int columns)
{
    wrap->text = text;
    wrap->length = text == NULL ? 0 : length;
    wrap->index = 0;
    wrap->columns = columns > 0 ? columns : 1;
}

/*
 * Proxima linha visual em `out` (ja sem espacos nas pontas). Devolve 1 enquanto
 * houver texto. '\n' produz uma linha vazia (paragrafo); palavras maiores do que
 * a linha sao cortadas, nunca desaparecem.
 */
static int text_wrap_next(text_wrap_t *wrap, char *out, size_t capacity)
{
    size_t start;
    size_t end;
    size_t cut;
    size_t length;
    size_t probe;

    if (capacity == 0)
        return 0;
    out[0] = '\0';
    if (wrap->index >= wrap->length)
        return 0;
    start = wrap->index;
    if (wrap->text[start] == '\n') {           /* linha vazia */
        wrap->index = start + 1;
        return 1;
    }
    end = start;
    while (end < wrap->length && wrap->text[end] != '\n')
        end++;
    if (end - start <= (size_t)wrap->columns) {
        cut = end;
        length = end - start;
    } else {
        cut = start + (size_t)wrap->columns;
        /* Recua ate ao ultimo espaco para nao partir palavras. */
        probe = cut;
        while (probe > start && wrap->text[probe] != ' ' &&
                wrap->text[probe] != '\t')
            probe--;
        if (probe > start && probe < cut &&
                probe - start >= (size_t)(wrap->columns / 2))
            cut = probe;
        length = cut - start;
        while (length > 0 && (wrap->text[start + length - 1] == ' ' ||
                wrap->text[start + length - 1] == '\t'))
            length--;
    }
    if (length + 1 > capacity)
        length = capacity - 1;
    memcpy(out, wrap->text + start, length);
    out[length] = '\0';
    /* O espaco que serviu de corte fica consumido. */
    if (cut < wrap->length && (wrap->text[cut] == ' ' ||
            wrap->text[cut] == '\t'))
        cut++;
    wrap->index = cut;
    return 1;
}

/* Numero de linhas visuais de um paragrafo na largura [x, limit_x). */
static int text_paragraph_lines(int x, int limit_x, const char *text, int scale)
{
    text_wrap_t wrap;
    char line[256];
    int limit = text_limit(limit_x);
    int count = 0;

    text_wrap_begin(&wrap, text, strlen(text), text_columns(x, limit, scale));
    while (text_wrap_next(&wrap, line, sizeof(line)))
        count++;
    return count;
}

/*
 * Desenha um paragrafo com wrapping e devolve o y a seguir a ultima linha.
 * `max_lines` limita as linhas desenhadas (0 = todas).
 */
static int draw_text_paragraph(int x, int y, int limit_x, const char *text,
    uint32_t color, int scale, int line_height, int max_lines)
{
    text_wrap_t wrap;
    char line[256];
    int limit = text_limit(limit_x);
    int drawn = 0;

    text_wrap_begin(&wrap, text, strlen(text), text_columns(x, limit, scale));
    while ((max_lines <= 0 || drawn < max_lines) &&
            text_wrap_next(&wrap, line, sizeof(line))) {
        if (line[0] != '\0')
            draw_text_raw(x, y, line, color, scale);
        y += line_height;
        drawn++;
    }
    return y;
}

/* Paragrafo a partir da linha `skip` (para areas de texto com scroll). */
static int draw_text_paragraph_from(int x, int y, int limit_x, const char *text,
    uint32_t color, int scale, int line_height, int skip, int max_lines)
{
    text_wrap_t wrap;
    char line[256];
    int limit = text_limit(limit_x);
    int row = 0;
    int drawn = 0;

    text_wrap_begin(&wrap, text, strlen(text), text_columns(x, limit, scale));
    while (text_wrap_next(&wrap, line, sizeof(line))) {
        if (row++ < skip)
            continue;
        if (max_lines > 0 && drawn >= max_lines)
            break;
        if (line[0] != '\0')
            draw_text_raw(x, y, line, color, scale);
        y += line_height;
        drawn++;
    }
    return y;
}

static void draw_text(int x, int y, const char *text, uint32_t color,
    int scale)
{
    char fitted[512];
    const unsigned char *p;
    int start_x = x;

    text = text_fit_to_clip(x, text, scale, fitted, sizeof(fitted));
    p = (const unsigned char *)text;

    while (*p != '\0') {
        unsigned char ch = *p++;
        int col;
        if (ch == '\n') {
            x = start_x;
            y += 9 * scale;
            continue;
        }
        if (!text_clip_ok(x, y, scale)) {
            x += 6 * scale;
            continue;
        }
        uint8_t glyph_text[5];

        /* ABNT2: as letras acentuadas (Latin-1) sao compostas em
         * render_glyph(); draw_text preserva o maiusculas/minusculas
         * apenas no ASCII porque as maiusculas acentuadas nao tem
         * espaco para o diacritico nesta fonte de 5x7. */
        if (ch < 128)
            ch = (unsigned char)toupper(ch);
        render_glyph(ch, glyph_text);
        for (col = 0; col < 5; col++) {
            int row;
            for (row = 0; row < 7; row++) {
                if (glyph_text[col] & (1U << row))
                    fill_rect(x + col * scale, y + row * scale,
                        scale, scale, color);
            }
        }
        x += 6 * scale;
    }
}

/* ======================= Eolita GiroTron (explorador) ====================
 *
 * Explorador nativo inspirado na interface do Eolite 0.90.4 do KolibriOS
 * (estudada a partir de eolite.png e do History, ja que o Eolite.kex vem
 * comprimido em kpack e nao tem codigo legivel):
 *   - duas colunas: locais/acoes/preview + listagem;
 *   - barra de caminho editavel com botao de ir (Goto);
 *   - toolbar: retroceder, avancar, subir, cortar, copiar, colar, novo;
 *   - colunas File/Type/Size, ".." no topo e barra de deslocamento;
 *   - F2 renomear, Del apagar, F6 criar pasta, F7 novo ficheiro,
 *     F3 pre-visualizar, F4 editar, F5 atualizar, F9 copiar, F10 cortar,
 *     F11 colar; o clipboard e o ficheiro /var/run/girotron-clipboard.txt.
 *
 * Dois backends: FAT12/16/32 cru (girotron_fat, /dev/c0d0pN e
 * /dev/usb_disk*) e o sistema de ficheiros MINIX montado (RAM-disk) via libc.
 * ======================================================================== */

/* (Os parametros do Eolita e os seus tipos estao no topo do ficheiro, antes
 * do struct app_window.) Os globais por baixo ficam por janela. */

static eolite_item_t eolite_items[MAX_WINDOWS][EOLITE_MAX_ITEMS];
static eolite_source_t eolite_sources[EOLITE_SOURCES_MAX];
static int eolite_source_count;
static gfat_t eolite_volumes[MAX_WINDOWS];
static int eolite_volume_open[MAX_WINDOWS];
static int eolite_volume_fd[MAX_WINDOWS];
/* 1 quando o fd do volume foi aberto em O_RDWR (o gfat so escreve se for 1). */
static int eolite_volume_writable_fd[MAX_WINDOWS];

/*
 * Tipo de volume montado em cada janela. A escolha e feita na montagem: o FAT
 * e tentado primeiro (leitura e escrita) e, se falhar, tenta-se o NTFS
 * (somente leitura, com girotron_ntfs.c). Assim as fontes continuam a ser
 * "volumes de bloco" e quem navega so precisa de saber qual das duas
 * bibliotecas falar.
 */
#define EOLITE_VOLUME_NONE 0
#define EOLITE_VOLUME_FAT 1
#define EOLITE_VOLUME_NTFS 2
static int eolite_volume_kind[MAX_WINDOWS];
static gntfs_t eolite_ntfs_volumes[MAX_WINDOWS];

static int eolite_ntfs_backend(int slot)
{
    if (slot < 0 || slot >= MAX_WINDOWS)
        return 0;
    return eolite_volume_kind[slot] == EOLITE_VOLUME_NTFS;
}

/*
 * Escrita -> cache do disco -> prato. O at_wini/ahci so mandam o FLUSH CACHE
 * (comando ATA) quando o dispositivo e fechado ou quando lho pedem: sem este
 * pedido, um reset perde os ultimos setores escritos. Foi exactamente o que
 * aconteceu no primeiro ensaio em disco real, em que o sonda.txt apareceu na
 * listagem e desapareceu no arranque seguinte.
 */
static int eolite_flush_fd(int fd)
{
    if (fd >= 0)
        return ioctl(fd, DIOCFLUSH) == 0 ? 0 : -errno;
    return 0;
}

/* Ultimo erro da biblioteca NTFS, em texto ("" quando nao ha nada a dizer). */
static const char *eolite_ntfs_reason(int slot)
{
    if (!eolite_ntfs_backend(slot))
        return "";
    return gntfs_last_error(&eolite_ntfs_volumes[slot]);
}

/* Raiz do volume montado: cluster FAT ou registo 5 do $MFT no NTFS. */
static uint32_t eolite_volume_root(int slot)
{
    if (eolite_ntfs_backend(slot))
        return GNTFS_ROOT_RECORD;
    return eolite_volumes[slot].root_cluster;
}

static void eolite_refresh(struct app_window *window, int slot);
static void eolite_draw(struct app_window *window, int slot);
static void draw_focus_outline(int x, int y, int width, int height,
    uint32_t color);
static void eolite_key(struct app_window *window, int slot,
    const struct input_event *event);
static void eolite_click(struct app_window *window, int slot, int local_x,
    int y, int content_y);
static void eolite_enter(struct app_window *window, int slot);
static void fill_rect(int x, int y, int width, int height, uint32_t color);
static void draw_text_raw(int x, int y, const char *text, uint32_t color,
    int scale);
static void draw_button(int x, int y, int width, int height,
    const char *label, uint32_t color);
static void eolite_path_join(const char *directory, const char *name,
    char *out, size_t capacity);
static void eolite_type_of(const char *name, int is_directory, char *out,
    size_t capacity);
static void eolite_size_text(uint32_t size, char *out, size_t capacity);
static int eolite_full_path2(const char *directory, const char *name,
    char *out, size_t capacity);
static int eolite_minix_backend(const struct app_window *window);
static int eolite_remove_item(struct app_window *window, int slot,
    const char *name);
static int eolite_rename_item(struct app_window *window, int slot,
    const char *from, const char *to);
static int eolite_mkdir_item(struct app_window *window, int slot,
    const char *name);
static int eolite_create_file(struct app_window *window, int slot,
    const char *name);
static int eolite_read_block(struct app_window *window, int slot,
    uint32_t dir_cluster, const char *dir_path, const char *name,
    uint32_t offset, char *buffer, uint32_t length);
static int eolite_write_block(struct app_window *window, int slot,
    uint32_t dir_cluster, const char *dir_path, const char *name,
    uint32_t offset, const char *buffer, uint32_t length, int create);
static void eolite_copy_selected(struct app_window *window,
    const eolite_item_t *item);
static void eolite_paste_run(struct app_window *window, int slot);
static int eolite_volume_has_name(struct app_window *window, int slot,
    const char *name);
static void eolite_ntfs_request_write(struct app_window *window, int slot);
static void eolite_copy_text_clipboard(struct app_window *window, int slot);
static int eolite_flush_volume(const struct app_window *window, int slot);
/* A caixa de mensagem (MSX_box) vive no fim do ficheiro, junto das modais. */
static void msx_box(const char *title, const char *text);
static const char *eolite_error_text(int code);
static void eolite_keep_selection_visible(struct app_window *window);
static eolite_item_t *eolite_selected_item(struct app_window *window,
    int slot);
static void eolite_begin_name(struct app_window *window, int action,
    const char *initial);
static void eolite_apply_name(struct app_window *window, int slot);
static void eolite_delete_selected(struct app_window *window, int slot);
static int eolite_item_is_directory(const eolite_item_t *item);
/* Ambiente de trabalho e protetor de ecra (implementados antes de draw_desktop). */
static int desktop_window_ensure(int *slot);
static void desktop_icons_rescan(void);
static void desktop_dir_ensure(void);
static void screensaver_reset(void);
static void screensaver_draw(void);
static void eolite_verify_volumes(void);
static void eolite_diag_request(const char *device);
static void eolite_verify_line(char *out, size_t capacity);
static void desktop_boot_log(const char *format, ...);
/* Rato na janela das Associacoes (implementada no fim do ficheiro). */
static void assoc_click(struct app_window *window, int local_x, int y,
    int content_y);
static void eolite_edit_key(struct app_window *window, int slot, int code,
    char ch);
static void eolite_list_key(struct app_window *window, int slot, int code,
    char ch);
static void eolite_fill_item(eolite_item_t *item, const char *name,
    uint8_t attr, uint32_t size, uint32_t cluster);
static int eolite_list_fat(int slot, uint32_t cluster, int show_parent);
static int eolite_list_minix(struct app_window *window, int slot,
    int show_parent);
static int eolite_full_path(const struct app_window *window, const char *name,
    char *out, size_t capacity);
static int eolite_write_text(struct app_window *window, int slot,
    const char *name, const char *text, int length);
static int eolite_read_text(struct app_window *window, int slot,
    const eolite_item_t *item);
static int eolite_show_parent(const struct app_window *window, int slot);
static int eolite_compare(const void *left, const void *right);
static void eolite_close_volume(int slot);
/* Botao CR: scandisk da unidade aberta (definido junto dos comandos embutidos
 * do console, que reaproveita). */
static void eolite_corrigir(struct app_window *window, int slot);
static void eolite_scan_sources(void);
/* Sonda de volumes do arranque: so' arranca com a ENTRADA VIVA (teclado/rato)
 * ou no prazo de seguranca -- ver o comentario de eolite_diag_autorun. */
static void eolite_boot_scan_poll(void);
/* Inventario dos discos e pendrives em /dev: corre SEMPRE num filho (o
 * `opendir("/dev")` e IPC para o devman e pode bloquear -- regra R3). O pai so
 * recebe os nomes pelo relatorio de texto da sonda.
 *
 * 2026-12-17 (arquitetura): o numero de DISCOS vem do driver (um `open()` do
 * no do disco: sem driver da ENXIO), o numero de PARTICOES vem da tabela de
 * particoes do proprio disco (MBR/GPT), e os PENDRIVES vem da enumeracao do
 * devmand (nos `usb_diskN`), com tecto. Ver eolite_scan_block_nodes(). */
static void eolite_scan_block_nodes(void);
static int eolite_disk_node(const char *name);
static int eolite_disk_partition_index(const char *name);
static int eolite_read_partition_table(int fd, unsigned char *used);
static void eolite_add_hd_disk(const char *node);
/* Linhas visiveis do painel de unidades e da lista do Eolita: saem da altura
 * da janela (eolite_goto_rows/eolite_list_rows, junto ao desenho), pelo que o
 * Eolita deixa de ter um numero fixo de linhas. */
static int eolite_goto_rows(const struct app_window *window);
static int eolite_list_rows(const struct app_window *window);
static int eolite_open_source(struct app_window *window, int slot);
static void eolite_refresh(struct app_window *window, int slot);
/* Sonda de unidade (§33): abre a unidade num FILHO, com limite de tempo, antes
 * de o desktop lhe tocar -- um no sem driver nao pode congelar a interface. */
static int eolite_device_probe(const char *device, int *errp);
/* Texto curto do errno da sonda, para caber na linha da janela e no ecra. */
static const char *eolite_probe_errno_text(int error);

/* ------------------------------ Icones (bitmaps) -------------------------
 * O Eolite do KolibriOS mostra um icone junto de cada ficheiro e de cada
 * botao da barra, e um icone de unidade na lista Goto. Aqui os icones sao
 * "montados" a partir de primitivas graficas (retangulos de 1 pixel e linhas
 * de Bresenham) numa caixa de 12x12: da o mesmo aspecto sem precisar de
 * ficheiros de imagem nem de decodificadores, e mantem a fonte 5x7 como unico
 * recurso tipografico do desktop.
 */
#define EOLITE_ICON_DIM 12

enum eolite_icon_id {
    EOLITE_ICON_FOLDER,
    EOLITE_ICON_FILE,
    EOLITE_ICON_IMAGE,
    EOLITE_ICON_ARCHIVE,
    EOLITE_ICON_EXEC,
    EOLITE_ICON_HDD,
    EOLITE_ICON_USB,
    EOLITE_ICON_RAM,
    EOLITE_ICON_PARENT,
    EOLITE_ICON_BACK,
    EOLITE_ICON_FORWARD,
    EOLITE_ICON_UP,
    EOLITE_ICON_CUT,
    EOLITE_ICON_COPY,
    EOLITE_ICON_PASTE,
    EOLITE_ICON_NEWDIR,
    EOLITE_ICON_VIEW,
    EOLITE_ICON_EDIT,
    EOLITE_ICON_COUNT
};

static void eolite_icon_plot(int x, int y, uint32_t color)
{
    fill_rect(x, y, 1, 1, color);
}

/* Linha de 1 pixel: monta setas, tesouras, lapis e cantos dobrados. */
static void eolite_icon_line(int x0, int y0, int x1, int y1, uint32_t color)
{
    int dx = x1 > x0 ? x1 - x0 : x0 - x1;
    int dy = y1 > y0 ? y1 - y0 : y0 - y1;
    int step_x = x0 < x1 ? 1 : -1;
    int step_y = y0 < y1 ? 1 : -1;
    int error = dx - dy;
    int guard = 0;

    for (;;) {
        eolite_icon_plot(x0, y0, color);
        if ((x0 == x1 && y0 == y1) || guard++ > 64)
            break;
        if (2 * error >= -dy) {
            error -= dy;
            x0 += step_x;
        }
        if (2 * error <= dx) {
            error += dx;
            y0 += step_y;
        }
    }
}

/* direction: 0 = direita, 1 = esquerda, 2 = cima. */
static void eolite_icon_triangle(int x, int y, int size, int direction,
    uint32_t color)
{
    int half = size / 2;
    int row;

    for (row = 0; row < size; row++) {
        int stage = direction == 2 ? row + 1 :
            half + 1 - (row > half ? row - half : half - row);
        int left = x;

        if (stage <= 0)
            continue;
        if (direction == 2)
            left = x + (size - stage) / 2;
        else if (direction == 1)
            left = x + size - stage;
        fill_rect(left, y + row, stage, 1, color);
    }
}

/* Folha com canto dobrado: base dos icones de ficheiro. */
static void eolite_icon_page(int x, int y, uint32_t paper, uint32_t ink)
{
    fill_rect(x + 1, y, 8, 12, paper);
    fill_rect(x + 1, y, 8, 1, ink);
    fill_rect(x + 1, y + 11, 8, 1, ink);
    fill_rect(x + 1, y, 1, 12, ink);
    fill_rect(x + 8, y, 1, 12, ink);
    fill_rect(x + 2, y, 3, 3, paper);
    fill_rect(x + 5, y, 4, 3, paper);
    fill_rect(x + 5, y + 3, 4, 1, ink);
    fill_rect(x + 5, y, 1, 3, ink);
}

/* Desenha o icone pedido na caixa (x, y) de 12x12 pixeis. */
static void eolite_draw_icon(int x, int y, int icon)
{
    uint32_t ink = rgb(148, 163, 184);

    switch (icon) {
    case EOLITE_ICON_FOLDER:
        fill_rect(x + 1, y + 1, 4, 2, rgb(180, 83, 9));
        fill_rect(x, y + 3, 12, 9, rgb(245, 158, 11));
        fill_rect(x, y + 3, 12, 1, rgb(253, 230, 138));
        fill_rect(x, y + 11, 12, 1, rgb(180, 83, 9));
        break;
    case EOLITE_ICON_FILE:
        eolite_icon_page(x, y, rgb(255, 255, 255), ink);
        eolite_icon_line(x + 3, y + 5, x + 7, y + 5, rgb(100, 116, 139));
        eolite_icon_line(x + 3, y + 7, x + 7, y + 7, rgb(100, 116, 139));
        eolite_icon_line(x + 3, y + 9, x + 6, y + 9, rgb(100, 116, 139));
        break;
    case EOLITE_ICON_IMAGE:
        eolite_icon_page(x, y, rgb(255, 255, 255), ink);
        fill_rect(x + 3, y + 4, 2, 2, rgb(250, 204, 21));
        fill_rect(x + 3, y + 10, 6, 1, rgb(22, 163, 74));
        eolite_icon_triangle(x + 3, y + 5, 6, 2, rgb(34, 197, 94));
        break;
    case EOLITE_ICON_ARCHIVE:
        fill_rect(x + 1, y + 1, 8, 11, rgb(217, 119, 6));
        fill_rect(x + 1, y + 1, 8, 1, rgb(254, 215, 170));
        fill_rect(x + 4, y + 3, 2, 2, rgb(255, 255, 255));
        fill_rect(x + 4, y + 6, 2, 2, rgb(255, 255, 255));
        fill_rect(x + 4, y + 9, 2, 2, rgb(255, 255, 255));
        break;
    case EOLITE_ICON_EXEC:
        eolite_icon_page(x, y, rgb(255, 255, 255), ink);
        fill_rect(x + 3, y + 4, 6, 6, rgb(37, 99, 235));
        fill_rect(x + 3, y + 4, 6, 2, rgb(30, 64, 175));
        fill_rect(x + 4, y + 7, 4, 1, rgb(219, 234, 254));
        fill_rect(x + 4, y + 9, 2, 1, rgb(219, 234, 254));
        break;
    case EOLITE_ICON_HDD:
        fill_rect(x, y + 2, 12, 8, rgb(71, 85, 105));
        fill_rect(x, y + 2, 12, 1, rgb(148, 163, 184));
        fill_rect(x + 1, y + 6, 10, 1, rgb(30, 41, 59));
        fill_rect(x + 9, y + 4, 2, 2, rgb(34, 197, 94));
        fill_rect(x, y + 10, 12, 1, rgb(51, 65, 85));
        break;
    case EOLITE_ICON_USB:
        fill_rect(x + 5, y, 3, 2, rgb(203, 213, 225));
        fill_rect(x + 4, y + 2, 5, 10, rgb(22, 163, 74));
        fill_rect(x + 4, y + 2, 5, 1, rgb(134, 239, 172));
        fill_rect(x + 5, y + 5, 3, 1, rgb(255, 255, 255));
        break;
    case EOLITE_ICON_RAM:
        fill_rect(x + 1, y + 2, 10, 7, rgb(124, 58, 237));
        fill_rect(x + 1, y + 2, 10, 1, rgb(196, 181, 253));
        fill_rect(x + 2, y + 3, 1, 5, rgb(255, 255, 255));
        fill_rect(x + 4, y + 3, 1, 5, rgb(255, 255, 255));
        fill_rect(x + 6, y + 3, 1, 5, rgb(255, 255, 255));
        fill_rect(x + 8, y + 3, 1, 5, rgb(255, 255, 255));
        fill_rect(x + 2, y + 9, 1, 2, ink);
        fill_rect(x + 5, y + 9, 1, 2, ink);
        fill_rect(x + 8, y + 9, 1, 2, ink);
        break;
    case EOLITE_ICON_PARENT:
        eolite_draw_icon(x, y, EOLITE_ICON_FOLDER);
        fill_rect(x + 5, y + 6, 2, 5, rgb(255, 255, 255));
        eolite_icon_triangle(x + 3, y + 4, 6, 2, rgb(255, 255, 255));
        break;
    case EOLITE_ICON_BACK:
        fill_rect(x + 1, y + 2, 2, 8, rgb(226, 232, 240));
        eolite_icon_triangle(x + 4, y + 2, 6, 1, rgb(226, 232, 240));
        break;
    case EOLITE_ICON_FORWARD:
        fill_rect(x + 9, y + 2, 2, 8, rgb(226, 232, 240));
        eolite_icon_triangle(x + 2, y + 2, 6, 0, rgb(226, 232, 240));
        break;
    case EOLITE_ICON_UP:
        fill_rect(x + 1, y + 9, 10, 2, rgb(255, 255, 255));
        eolite_icon_triangle(x + 1, y + 1, 10, 2, rgb(255, 255, 255));
        break;
    case EOLITE_ICON_CUT:
        eolite_icon_line(x + 3, y + 1, x + 8, y + 8, rgb(255, 255, 255));
        eolite_icon_line(x + 4, y + 1, x + 9, y + 8, rgb(255, 255, 255));
        eolite_icon_line(x + 9, y + 1, x + 4, y + 8, rgb(255, 255, 255));
        eolite_icon_line(x + 8, y + 1, x + 3, y + 8, rgb(255, 255, 255));
        fill_rect(x + 1, y + 8, 3, 3, rgb(255, 255, 255));
        fill_rect(x + 8, y + 8, 3, 3, rgb(255, 255, 255));
        break;
    case EOLITE_ICON_COPY:
        eolite_icon_page(x, y, rgb(191, 219, 254), rgb(37, 99, 235));
        eolite_icon_page(x + 3, y + 3, rgb(255, 255, 255), rgb(37, 99, 235));
        break;
    case EOLITE_ICON_PASTE:
        fill_rect(x + 1, y + 1, 10, 11, rgb(217, 119, 6));
        fill_rect(x + 4, y, 4, 2, rgb(120, 53, 15));
        fill_rect(x + 3, y + 4, 6, 7, rgb(255, 255, 255));
        eolite_icon_line(x + 4, y + 6, x + 7, y + 6, rgb(148, 163, 184));
        eolite_icon_line(x + 4, y + 8, x + 7, y + 8, rgb(148, 163, 184));
        break;
    case EOLITE_ICON_NEWDIR:
        eolite_draw_icon(x, y, EOLITE_ICON_FOLDER);
        fill_rect(x + 6, y + 5, 1, 6, rgb(255, 255, 255));
        fill_rect(x + 4, y + 7, 5, 1, rgb(255, 255, 255));
        break;
    case EOLITE_ICON_VIEW:
        eolite_icon_line(x + 1, y + 6, x + 5, y + 3, rgb(255, 255, 255));
        eolite_icon_line(x + 5, y + 3, x + 10, y + 6, rgb(255, 255, 255));
        eolite_icon_line(x + 10, y + 6, x + 5, y + 9, rgb(255, 255, 255));
        eolite_icon_line(x + 5, y + 9, x + 1, y + 6, rgb(255, 255, 255));
        fill_rect(x + 4, y + 4, 4, 4, rgb(219, 234, 254));
        fill_rect(x + 5, y + 5, 2, 2, rgb(15, 23, 42));
        break;
    case EOLITE_ICON_EDIT:
        eolite_icon_line(x + 2, y + 9, x + 8, y + 3, rgb(255, 255, 255));
        eolite_icon_line(x + 3, y + 9, x + 9, y + 3, rgb(255, 255, 255));
        fill_rect(x + 1, y + 10, 3, 2, rgb(250, 204, 21));
        fill_rect(x + 8, y + 1, 3, 3, rgb(148, 163, 184));
        break;
    default:
        break;
    }
}

/* Icone correspondente a uma entrada da lista (pasta, texto, imagem...). */
static int eolite_icon_for_item(const eolite_item_t *item)
{
    const char *dot;

    if (item == NULL)
        return EOLITE_ICON_FILE;
    if (strcmp(item->name, "..") == 0)
        return EOLITE_ICON_PARENT;
    if (item->attr & GFAT_ATTR_DIRECTORY)
        return EOLITE_ICON_FOLDER;
    dot = strrchr(item->name, '.');
    if (dot == NULL)
        return EOLITE_ICON_FILE;
    if (strcasecmp(dot, ".bmp") == 0 || strcasecmp(dot, ".png") == 0 ||
        strcasecmp(dot, ".gif") == 0 || strcasecmp(dot, ".jpg") == 0 ||
        strcasecmp(dot, ".pcx") == 0 || strcasecmp(dot, ".ico") == 0)
        return EOLITE_ICON_IMAGE;
    if (strcasecmp(dot, ".zip") == 0 || strcasecmp(dot, ".gz") == 0 ||
        strcasecmp(dot, ".tar") == 0 || strcasecmp(dot, ".7z") == 0 ||
        strcasecmp(dot, ".rar") == 0 || strcasecmp(dot, ".kex") == 0)
        return EOLITE_ICON_ARCHIVE;
    if (strcasecmp(dot, ".exe") == 0 || strcasecmp(dot, ".com") == 0 ||
        strcasecmp(dot, ".elf") == 0 || strcasecmp(dot, ".out") == 0)
        return EOLITE_ICON_EXEC;
    return EOLITE_ICON_FILE;
}

/* Icone da unidade na lista Goto (RAM-disk, disco rigido, pendrive). */
static int eolite_icon_for_source(const eolite_source_t *source)
{
    if (source->backend == EOLITE_BACKEND_MINIX)
        return EOLITE_ICON_RAM;
    if (strncmp(source->label, "USB", 3) == 0)
        return EOLITE_ICON_USB;
    return EOLITE_ICON_HDD;
}

/* Le um bloco de um ficheiro nomeado em (dir_cluster, dir_path). 0 = fim. */
static int eolite_read_block(struct app_window *window, int slot,
    uint32_t dir_cluster, const char *dir_path, const char *name,
    uint32_t offset, char *buffer, uint32_t length)
{
    if (eolite_minix_backend(window)) {
        char full[EOLITE_PATH_MAX + EOLITE_NAME_MAX + 2];
        int fd;
        int bytes;

        eolite_full_path2(dir_path, name, full, sizeof(full));
        fd = open(full, O_RDONLY);
        if (fd < 0)
            return -errno;
        if (lseek(fd, (off_t)offset, SEEK_SET) < 0) {
            close(fd);
            return -errno;
        }
        bytes = (int)read(fd, buffer, length);
        close(fd);
        return bytes < 0 ? -errno : bytes;
    }
    if (eolite_ntfs_backend(slot)) {
        gntfs_dirent_t entry;

        if (!eolite_volume_open[slot])
            return -EIO;
        if (gntfs_dir_find(&eolite_ntfs_volumes[slot], dir_cluster, name,
                &entry) != 1)
            return -ENOENT;
        return gntfs_read(&eolite_ntfs_volumes[slot], &entry, offset, buffer,
            length);
    }
    {
        gfat_dirent_t entry;

        if (!eolite_volume_open[slot])
            return -EIO;
        if (gfat_dir_find(&eolite_volumes[slot], dir_cluster, name,
                &entry) != 0)
            return -ENOENT;
        return gfat_read(&eolite_volumes[slot], &entry, offset, buffer, length);
    }
}

static int eolite_write_block(struct app_window *window, int slot,
    uint32_t dir_cluster, const char *dir_path, const char *name,
    uint32_t offset, const char *buffer, uint32_t length, int create)
{
    if (eolite_minix_backend(window)) {
        char full[EOLITE_PATH_MAX + EOLITE_NAME_MAX + 2];
        int fd;
        int written;

        eolite_full_path2(dir_path, name, full, sizeof(full));
        fd = open(full, create ? (O_WRONLY | O_CREAT | O_TRUNC) : O_WRONLY,
            0644);
        if (fd < 0)
            return -errno;
        if (lseek(fd, (off_t)offset, SEEK_SET) < 0) {
            close(fd);
            return -errno;
        }
        written = (int)write(fd, buffer, length);
        close(fd);
        return written < 0 ? -errno : written;
    }
    if (eolite_ntfs_backend(slot)) {
        gntfs_t *ntfs = &eolite_ntfs_volumes[slot];

        /*
         * NTFS so escreve depois de o utilizador o pedir (F8 chama
         * gntfs_mount_rw). Sem isso a biblioteca responde -EROFS sozinha.
         */
        if (!eolite_volume_open[slot] || !ntfs->writable)
            return -EROFS;
        return gntfs_write_file(ntfs, dir_cluster, name, offset, buffer,
            length, create, NULL);
    }
    {
        gfat_dirent_t entry;
        int result;

        if (!eolite_volume_open[slot] || !eolite_volumes[slot].writable)
            return -EROFS;
        result = gfat_dir_find(&eolite_volumes[slot], dir_cluster, name,
            &entry);
        if (result != 0) {
            if (!create)
                return result;
            result = gfat_create(&eolite_volumes[slot], dir_cluster, name, 0,
                &entry);
            if (result != 0)
                return result;
        } else if (create) {
            result = gfat_truncate(&eolite_volumes[slot], &entry);
            if (result != 0)
                return result;
        }
        return gfat_write(&eolite_volumes[slot], &entry, offset, buffer,
            length);
    }
}

/* ------------------------ Previa de imagem (Eolita) ----------------------
 *
 * Ate' 2026-12-19 um PNG/JPG/GIF/BMP aberto no Eolita caia no visor de TEXTO:
 * o ecra enchia-se de binario. Agora, quando a extensao e' de imagem, o
 * ficheiro e' descodificado para uma imagem RGB em memoria (uma so, em cache)
 * e desenhada no contentor de ficheiros (eolite_draw_image).
 *
 * Descodificadores proprios, sem dependencias novas:
 *   - PNG  (8/16 bits, tipos 0/2/3/6, sem entrelacamento): o IDAT e' um
 *          DEFLATE com cabecalho zlib de 2 bytes -> usa o ginflate_raw() que
 *          ja' descomprime os .tgz do pkgin;
 *   - GIF  (primeiro fotograma, LZW, com ou sem entrelacamento);
 *   - BMP  (24/32 bits sem compressao, top-down ou bottom-up);
 *   - JPEG baseline (SOF0/SOF1, 8 bits, 1 ou 3 componentes, 4:4:4/4:2:2/
 *          4:2:0, IDCT inteira) -- o progressivo ainda mostra um aviso.
 */
#define EOLITE_IMAGE_MAX_BYTES (8u * 1024u * 1024u)
#define EOLITE_IMAGE_MAX_PIXELS 2000000

static uint32_t *eolite_image_pixels;   /* 0x00RRGGBB, 1 imagem em cache */
static int eolite_image_width;
static int eolite_image_height;
static char eolite_image_path[EOLITE_PATH_MAX + EOLITE_NAME_MAX + 2];

static void eolite_image_forget(void)
{
    free(eolite_image_pixels);
    eolite_image_pixels = NULL;
    eolite_image_width = 0;
    eolite_image_height = 0;
    eolite_image_path[0] = '\0';
}

/* ------------------- Fundo do ambiente de trabalho (imagem) ---------------
 *
 * Pedido do operador (2026-12-20): botao no topo do Eolita para fixar a imagem
 * aberta no visor como fundo do ambiente de trabalho, ESTICADA a todo o ecra
 * ("full stretch", sem manter a proporcao).
 *
 * O fundo e' redesenhado em TODOS os frames (draw_desktop), por isso nao se
 * guarda a imagem original: ao fixar, a imagem e' reamostrada UMA vez para o
 * tamanho exacto do ecra e guardada em RGB565 (2 bytes/pixel, ~1,5 MB em
 * 1024x768). O blit por frame e' so' uma leitura da tabela + conversao de
 * bits, sem divisoes nem redimensionamento.
 */
static uint16_t *wallpaper_pixels;
static int wallpaper_active;

static void wallpaper_forget(void)
{
    free(wallpaper_pixels);
    wallpaper_pixels = NULL;
    wallpaper_active = 0;
}

/* Fixa a imagem aberta no Eolita (eolite_image_pixels) como fundo do ecra.
 * Devolve 0 em caso de sucesso. */
static int wallpaper_set_from_eolite(void)
{
    int image_w = eolite_image_width;
    int image_h = eolite_image_height;
    int screen_w = (int)screen_width;
    int screen_h = (int)screen_height;
    uint16_t *buffer;
    int y;

    if (eolite_image_pixels == NULL || image_w <= 0 || image_h <= 0 ||
        screen_w <= 0 || screen_h <= 0)
        return -1;
    buffer = (uint16_t *)malloc((size_t)screen_w * (size_t)screen_h *
        sizeof(uint16_t));
    if (buffer == NULL)
        return -1;
    for (y = 0; y < screen_h; y++) {
        int sy = (int)((long long)y * image_h / screen_h);
        const uint32_t *source = eolite_image_pixels +
            (size_t)sy * (size_t)image_w;
        uint16_t *row = buffer + (size_t)y * (size_t)screen_w;
        int sx = 0;
        int acc = 0;
        int x;

        for (x = 0; x < screen_w; x++) {
            uint32_t colour = source[sx];

            row[x] = (uint16_t)(((colour >> 8) & 0xF800u) |
                ((colour >> 5) & 0x07E0u) | ((colour >> 3) & 0x001Fu));
            /* sx = x*image_w/screen_w por acumulador (sem divisao por pixel) */
            acc += image_w;
            while (acc >= screen_w) {
                acc -= screen_w;
                sx++;
            }
            if (sx >= image_w)
                sx = image_w - 1;
        }
    }
    free(wallpaper_pixels);
    wallpaper_pixels = buffer;
    wallpaper_active = 1;
    return 0;
}

/* Pinta o fundo (ecra inteiro) com a imagem fixada, RGB565 -> 0x00RRGGBB. */
static void wallpaper_draw(void)
{
    uint32_t y;

    if (!wallpaper_active || wallpaper_pixels == NULL)
        return;
    for (y = 0; y < screen_height; y++) {
        uint32_t *row = (uint32_t *)((uint8_t *)pixels + (size_t)y * stride);
        const uint16_t *source = wallpaper_pixels +
            (size_t)y * (size_t)screen_width;
        uint32_t x;

        for (x = 0; x < screen_width; x++) {
            uint32_t colour = source[x];

            row[x] = ((colour & 0xF800u) << 8) | ((colour & 0x07E0u) << 5) |
                ((colour & 0x001Fu) << 3);
        }
    }
}

static unsigned int eolite_image_be32(const unsigned char *p)
{
    return ((unsigned int)p[0] << 24) | ((unsigned int)p[1] << 16) |
        ((unsigned int)p[2] << 8) | (unsigned int)p[3];
}

static unsigned int eolite_image_le16(const unsigned char *p)
{
    return (unsigned int)p[0] | ((unsigned int)p[1] << 8);
}

static unsigned int eolite_image_le32(const unsigned char *p)
{
    return (unsigned int)p[0] | ((unsigned int)p[1] << 8) |
        ((unsigned int)p[2] << 16) | ((unsigned int)p[3] << 24);
}

/* Extensao de imagem (as mesmas que o Eolita mostra como "Image"). */
static int eolite_image_is_name(const char *name)
{
    const char *dot = strrchr(name, '.');

    if (dot == NULL)
        return 0;
    return strcasecmp(dot, ".png") == 0 || strcasecmp(dot, ".gif") == 0 ||
        strcasecmp(dot, ".bmp") == 0 || strcasecmp(dot, ".jpg") == 0 ||
        strcasecmp(dot, ".jpeg") == 0 || strcasecmp(dot, ".pcx") == 0;
}

/* BMP sem compressao (24/32 bits). */
static int eolite_image_decode_bmp(const unsigned char *data, size_t length,
    uint32_t **out_pixels, int *out_width, int *out_height)
{
    unsigned int offset;
    unsigned int dib;
    int width;
    int height;
    int top_down = 0;
    unsigned int bpp;
    unsigned int compression;
    unsigned int bytes_per_pixel;
    unsigned int stride;
    uint32_t *pixels;
    int x;
    int y;

    if (length < 54 || data[0] != 'B' || data[1] != 'M')
        return -EINVAL;
    offset = eolite_image_le32(data + 10);
    dib = eolite_image_le32(data + 14);
    if (dib < 40)
        return -EINVAL;
    width = (int)eolite_image_le32(data + 18);
    height = (int)eolite_image_le32(data + 22);
    if (height < 0) {
        top_down = 1;
        height = -height;
    }
    bpp = eolite_image_le16(data + 28);
    compression = eolite_image_le32(data + 30);
    if (width <= 0 || height <= 0)
        return -EINVAL;
    if (bpp != 24 && bpp != 32)
        return -EINVAL;
    if (compression != 0 && !(bpp == 32 && compression == 3))
        return -EINVAL;
    if ((long long)width * height > EOLITE_IMAGE_MAX_PIXELS)
        return -EINVAL;
    bytes_per_pixel = bpp / 8;
    stride = ((unsigned int)width * bytes_per_pixel + 3) & ~3u;
    if ((long long)offset + (long long)stride * height > (long long)length)
        return -EINVAL;
    pixels = malloc((size_t)width * (size_t)height * sizeof(uint32_t));
    if (pixels == NULL)
        return -ENOMEM;
    for (y = 0; y < height; y++) {
        const unsigned char *line = data + offset + (size_t)(top_down ?
            y : height - 1 - y) * stride;
        uint32_t *dst = pixels + (size_t)y * (size_t)width;

        for (x = 0; x < width; x++) {
            const unsigned char *p = line + (size_t)x * bytes_per_pixel;

            dst[x] = ((uint32_t)p[2] << 16) | ((uint32_t)p[1] << 8) |
                (uint32_t)p[0];
        }
    }
    *out_pixels = pixels;
    *out_width = width;
    *out_height = height;
    return 0;
}

/* PNG sem entrelacamento (8/16 bits, cinzento/RGB/paleta/cinzento+alfa/RGBA). */
static int eolite_image_decode_png(const unsigned char *data, size_t length,
    uint32_t **out_pixels, int *out_width, int *out_height)
{
    gbuf_t idat;
    gbuf_t raw;
    const char *error = NULL;
    size_t offset = 8;
    unsigned int width = 0;
    unsigned int height = 0;
    int depth = 0;
    int color = 0;
    int interlace = 0;
    unsigned char palette[256 * 3];
    int palette_count = 0;
    int channels;
    int bytes_per_pixel;
    int stride;
    uint32_t *pixels = NULL;
    int result = -EINVAL;
    unsigned int x;
    unsigned int y;

    gbuf_init(&idat);
    gbuf_init(&raw);
    while (offset + 8 <= length) {
        unsigned int chunk_length = eolite_image_be32(data + offset);
        const unsigned char *type = data + offset + 4;
        const unsigned char *body = data + offset + 8;

        if ((long long)offset + 12 + (long long)chunk_length >
            (long long)length)
            break;
        if (memcmp(type, "IHDR", 4) == 0 && chunk_length >= 13) {
            width = eolite_image_be32(body);
            height = eolite_image_be32(body + 4);
            depth = body[8];
            color = body[9];
            interlace = body[12];
        } else if (memcmp(type, "PLTE", 4) == 0) {
            palette_count = (int)(chunk_length / 3);
            if (palette_count > 256)
                palette_count = 256;
            memcpy(palette, body, (size_t)palette_count * 3);
        } else if (memcmp(type, "IDAT", 4) == 0) {
            if (gbuf_append(&idat, body, chunk_length) != 0) {
                result = -ENOMEM;
                goto png_out;
            }
        } else if (memcmp(type, "IEND", 4) == 0) {
            break;
        }
        offset += 12 + (size_t)chunk_length;
    }
    if (width == 0 || height == 0 || interlace != 0 ||
        (depth != 8 && depth != 16))
        goto png_out;
    if ((long long)width * height > EOLITE_IMAGE_MAX_PIXELS)
        goto png_out;
    switch (color) {
    case 0: channels = 1; break;
    case 2: channels = 3; break;
    case 3: channels = 1; break;
    case 4: channels = 2; break;
    case 6: channels = 4; break;
    default: goto png_out;
    }
    if (color == 3 && palette_count == 0)
        goto png_out;
    bytes_per_pixel = channels * (depth / 8);
    stride = (int)width * bytes_per_pixel;
    if (idat.length < 2 || (idat.data[0] & 0x0f) != 8)
        goto png_out;
    /* O IDAT e' um fluxo zlib: CMF/FLG (2 bytes) + DEFLATE + Adler-32. O
     * ginflate_raw() le o DEFLATE e para no fim do bloco final. */
    if (ginflate_raw(idat.data + 2, idat.length - 2, &raw, &error) != 0)
        goto png_out;
    if ((long long)raw.length < ((long long)stride + 1) * height)
        goto png_out;
    /* Desfiltragem das linhas (filtros 0..4 do PNG), no proprio buffer. */
    for (y = 0; y < height; y++) {
        unsigned char *line = raw.data + (size_t)y * ((size_t)stride + 1);
        unsigned char filter = line[0];
        unsigned char *current = line + 1;
        const unsigned char *previous = y > 0 ?
            raw.data + (size_t)(y - 1) * ((size_t)stride + 1) + 1 : NULL;

        for (x = 0; x < (unsigned int)stride; x++) {
            int a = x >= (unsigned int)bytes_per_pixel ?
                current[x - bytes_per_pixel] : 0;
            int b = previous != NULL ? previous[x] : 0;
            int c = (previous != NULL && x >= (unsigned int)bytes_per_pixel) ?
                previous[x - bytes_per_pixel] : 0;
            int value = current[x];

            switch (filter) {
            case 0: break;
            case 1: value += a; break;
            case 2: value += b; break;
            case 3: value += (a + b) / 2; break;
            case 4: {
                int p = a + b - c;
                int pa = p > a ? p - a : a - p;
                int pb = p > b ? p - b : b - p;
                int pc = p > c ? p - c : c - p;

                value += (pa <= pb && pa <= pc) ? a : (pb <= pc ? b : c);
                break;
            }
            default: goto png_out;
            }
            current[x] = (unsigned char)(value & 0xff);
        }
    }
    pixels = malloc((size_t)width * (size_t)height * sizeof(uint32_t));
    if (pixels == NULL) {
        result = -ENOMEM;
        goto png_out;
    }
    for (y = 0; y < height; y++) {
        const unsigned char *current = raw.data +
            (size_t)y * ((size_t)stride + 1) + 1;
        uint32_t *dst = pixels + (size_t)y * (size_t)width;

        for (x = 0; x < width; x++) {
            const unsigned char *p = current +
                (size_t)x * (size_t)bytes_per_pixel;
            unsigned int red;
            unsigned int green;
            unsigned int blue;

            if (color == 3) {
                unsigned int index = current[x];

                if ((int)index >= palette_count)
                    index = 0;
                red = palette[index * 3];
                green = palette[index * 3 + 1];
                blue = palette[index * 3 + 2];
            } else if (color == 0 || color == 4) {
                red = green = blue = p[0];
            } else {
                red = p[0];
                green = p[1];
                blue = p[2];
            }
            dst[x] = ((uint32_t)red << 16) | ((uint32_t)green << 8) |
                (uint32_t)blue;
        }
    }
    *out_pixels = pixels;
    *out_width = (int)width;
    *out_height = (int)height;
    result = 0;
png_out:
    if (result != 0)
        free(pixels);
    gbuf_free(&idat);
    gbuf_free(&raw);
    return result;
}

/* LZW do GIF: um byte (indice de cor) por pixel, em `out`. */
static int eolite_image_gif_lzw(const unsigned char *data, size_t length,
    int min_code_size, unsigned char *out, size_t out_size)
{
    unsigned short prefix[4096];
    unsigned char suffix[4096];
    unsigned char first[4096];
    unsigned char stack[4096];
    int clear;
    int end;
    int next;
    int code_size;
    size_t bit = 0;
    size_t written = 0;
    unsigned int old = 0xffff;
    int i;

    if (min_code_size < 2 || min_code_size > 11)
        return -EINVAL;
    clear = 1 << min_code_size;
    end = clear + 1;
    next = end + 1;
    code_size = min_code_size + 1;
    for (i = 0; i < clear; i++) {
        prefix[i] = 0xffff;
        suffix[i] = (unsigned char)i;
        first[i] = (unsigned char)i;
    }
    while (written < out_size) {
        unsigned int code = 0;
        unsigned int incoming;
        unsigned int c;
        int bits;
        int top = 0;

        for (bits = 0; bits < code_size; bits++) {
            size_t byte = bit >> 3;

            if (byte >= length)
                return 0;      /* fim do fluxo: vale o que ja' saiu */
            code |= (unsigned int)((data[byte] >> (bit & 7)) & 1u) << bits;
            bit++;
        }
        incoming = code;
        if (code == (unsigned int)clear) {
            next = end + 1;
            code_size = min_code_size + 1;
            old = 0xffff;
            continue;
        }
        if (code == (unsigned int)end)
            break;
        if (code > (unsigned int)next)
            return -EINVAL;
        if (old == 0xffff) {
            if (code >= (unsigned int)clear)
                return -EINVAL;
            out[written++] = (unsigned char)code;
            old = code;
            continue;
        }
        if (code == (unsigned int)next) {
            /* Kasai: a cadeia e' a de `old` mais o primeiro caractere dela. */
            stack[top++] = first[old];
            c = old;
        } else {
            c = code;
        }
        while (c >= (unsigned int)clear) {
            if (top >= 4096 || prefix[c] == 0xffff)
                return -EINVAL;
            stack[top++] = suffix[c];
            c = prefix[c];
        }
        stack[top++] = (unsigned char)c;
        if (next < 4096) {
            prefix[next] = (unsigned short)old;
            suffix[next] = (unsigned char)c;
            first[next] = first[old];
            next++;
            if (next == (1 << code_size) && code_size < 12)
                code_size++;
        }
        old = incoming;
        while (top > 0 && written < out_size)
            out[written++] = stack[--top];
    }
    return 0;
}

/* Linha de destino de uma linha guardada num GIF entrelacado. */
static int eolite_image_gif_row(int y, int height, int interlaced)
{
    int pass;
    int base = 0;

    if (!interlaced)
        return y;
    for (pass = 0; pass < 4; pass++) {
        int start = pass == 0 ? 0 : pass == 1 ? 4 : pass == 2 ? 2 : 1;
        int step = (pass == 0 || pass == 1) ? 8 : pass == 2 ? 4 : 2;
        int count = (height - start + step - 1) / step;

        if (count < 0)
            count = 0;
        if (y < base + count)
            return start + (y - base) * step;
        base += count;
    }
    return y;
}

/* GIF: descodifica o PRIMEIRO fotograma (fundo + imagem sobreposto). */
static int eolite_image_decode_gif(const unsigned char *data, size_t length,
    uint32_t **out_pixels, int *out_width, int *out_height)
{
    int width;
    int height;
    unsigned char palette[256 * 3];
    int palette_count = 0;
    int transparent = -1;
    size_t offset = 13;
    unsigned char *canvas;
    uint32_t *pixels;
    int have_image = 0;
    int x;
    int y;

    if (length < 13 || memcmp(data, "GIF8", 4) != 0)
        return -EINVAL;
    width = (int)eolite_image_le16(data + 6);
    height = (int)eolite_image_le16(data + 8);
    if (width <= 0 || height <= 0 ||
        (long long)width * height > EOLITE_IMAGE_MAX_PIXELS)
        return -EINVAL;
    if (data[10] & 0x80) {
        int size = 1 << ((data[10] & 0x07) + 1);

        if (offset + (size_t)size * 3 > length)
            return -EINVAL;
        memcpy(palette, data + offset, (size_t)size * 3);
        palette_count = size;
        offset += (size_t)size * 3;
    }
    canvas = malloc((size_t)width * (size_t)height);
    if (canvas == NULL)
        return -ENOMEM;
    memset(canvas, 0, (size_t)width * (size_t)height);
    while (offset < length) {
        unsigned char block = data[offset++];

        if (block == 0x3b)
            break;
        if (block == 0x21) {
            unsigned char label;

            if (offset >= length)
                break;
            label = data[offset++];
            while (offset < length) {
                unsigned int size = data[offset++];

                if (size == 0)
                    break;
                if (offset + size > length)
                    break;
                if (label == 0xf9 && size >= 4 && (data[offset] & 0x01))
                    transparent = data[offset + 3];
                offset += size;
            }
            continue;
        }
        if (block == 0x2c) {
            int left;
            int top;
            int iw;
            int ih;
            int interlaced;
            unsigned char min_code;
            gbuf_t lzw;

            if (offset + 9 > length)
                break;
            left = (int)eolite_image_le16(data + offset);
            top = (int)eolite_image_le16(data + offset + 2);
            iw = (int)eolite_image_le16(data + offset + 4);
            ih = (int)eolite_image_le16(data + offset + 6);
            interlaced = (data[offset + 8] & 0x40) != 0;
            if (data[offset + 8] & 0x80) {
                int size = 1 << ((data[offset + 8] & 0x07) + 1);

                offset += 9;
                if (offset + (size_t)size * 3 > length)
                    break;
                memcpy(palette, data + offset, (size_t)size * 3);
                palette_count = size;
                offset += (size_t)size * 3;
            } else {
                offset += 9;
            }
            if (offset >= length)
                break;
            min_code = data[offset++];
            gbuf_init(&lzw);
            while (offset < length) {
                unsigned int size = data[offset++];

                if (size == 0)
                    break;
                if (offset + size > length)
                    break;
                if (gbuf_append(&lzw, data + offset, size) != 0)
                    break;
                offset += size;
            }
            if (iw > 0 && ih > 0 && (long long)iw * ih <=
                    EOLITE_IMAGE_MAX_PIXELS && lzw.length > 0) {
                unsigned char *frame = malloc((size_t)iw * (size_t)ih);

                if (frame != NULL) {
                    if (eolite_image_gif_lzw(lzw.data, lzw.length, min_code,
                            frame, (size_t)iw * (size_t)ih) == 0) {
                        for (y = 0; y < ih; y++) {
                            int dy = top + eolite_image_gif_row(y, ih,
                                interlaced);
                            const unsigned char *source =
                                frame + (size_t)y * (size_t)iw;

                            if (dy < 0 || dy >= height)
                                continue;
                            for (x = 0; x < iw; x++) {
                                int dx = left + x;

                                if (dx < 0 || dx >= width)
                                    continue;
                                if ((int)source[x] == transparent)
                                    continue;
                                canvas[(size_t)dy * (size_t)width + (size_t)dx] =
                                    source[x];
                            }
                        }
                        have_image = 1;
                    }
                    free(frame);
                }
            }
            gbuf_free(&lzw);
            break;              /* so' o primeiro fotograma */
        }
        break;                  /* bloco desconhecido */
    }
    if (!have_image) {
        free(canvas);
        return -EINVAL;
    }
    pixels = malloc((size_t)width * (size_t)height * sizeof(uint32_t));
    if (pixels == NULL) {
        free(canvas);
        return -ENOMEM;
    }
    for (y = 0; y < height; y++) {
        for (x = 0; x < width; x++) {
            unsigned int index = canvas[(size_t)y * (size_t)width + (size_t)x];

            if ((int)index >= palette_count)
                index = 0;
            pixels[(size_t)y * (size_t)width + (size_t)x] =
                ((uint32_t)palette[index * 3] << 16) |
                ((uint32_t)palette[index * 3 + 1] << 8) |
                (uint32_t)palette[index * 3 + 2];
        }
    }
    free(canvas);
    *out_pixels = pixels;
    *out_width = width;
    *out_height = height;
    return 0;
}

/*
 * JPEG baseline (2026-12-19, S21): SOF0/SOF1, 8 bits, 1 ou 3 componentes,
 * amostragem 4:4:4/4:2:2/4:2:0, um scan interleaved com Huffman e reinicios
 * opcionais (DRI/RSTn). O JPEG progressivo (SOF2) e os modos sem perdas nao
 * sao suportados -- o Eolita avisa em vez de mostrar lixo. O IDCT e' inteiro
 * (constantes do IJG, sem double): no MINIX/TCG uma IDCT em virgula flutuante
 * por bloco arrastaria o ciclo do desktop.
 */
#define EOLITE_JPEG_MAX_COMPONENTS 3
#define EOLITE_JPEG_MAX_HUFF 4
#define EOLITE_JPEG_CONST_BITS 13
#define EOLITE_JPEG_PASS1_BITS 2
#define EOLITE_JPEG_DESCALE(x, n) (((x) + (1L << ((n) - 1))) >> (n))
#define EOLITE_JPEG_FIX_0_298631336 2446L
#define EOLITE_JPEG_FIX_0_390180644 3196L
#define EOLITE_JPEG_FIX_0_541196100 4433L
#define EOLITE_JPEG_FIX_0_765366865 6270L
#define EOLITE_JPEG_FIX_0_899976223 7373L
#define EOLITE_JPEG_FIX_1_175875602 9633L
#define EOLITE_JPEG_FIX_1_501321110 12299L
#define EOLITE_JPEG_FIX_1_847759065 15137L
#define EOLITE_JPEG_FIX_1_961570560 16069L
#define EOLITE_JPEG_FIX_2_053119869 16819L
#define EOLITE_JPEG_FIX_2_562915447 20995L
#define EOLITE_JPEG_FIX_3_072711026 25172L

typedef struct {
    unsigned char bits[17];       /* bits[len] = codigos desse comprimento */
    unsigned char values[256];
    int maxcode[17];              /* primeiro codigo + quantidade, -1 = vazio */
    int valoffset[17];            /* indice do primeiro valor desse comprimento */
} eolite_jpeg_huff_t;

typedef struct {
    int id;
    int h, v;                     /* amostragem horizontal/vertical (1..4) */
    int tq;                       /* tabela de quantizacao */
    int dc, ac;                   /* tabelas Huffman do scan */
    int pred;                     /* preditor DC */
    unsigned char *plane;         /* amostras 8 bits (blocos alinhados a 8 px) */
    int stride;
} eolite_jpeg_comp_t;

typedef struct {
    const unsigned char *data;
    size_t length;
    size_t pos;
    int width, height;
    int ncomp;
    int scan_done;
    eolite_jpeg_comp_t comp[EOLITE_JPEG_MAX_COMPONENTS];
    unsigned short qt[4][64];
    eolite_jpeg_huff_t dc[EOLITE_JPEG_MAX_HUFF];
    eolite_jpeg_huff_t ac[EOLITE_JPEG_MAX_HUFF];
    int restart_interval;
    int restart_seen;
    int eof;
    unsigned int bitbuf;
    int bitcnt;
} eolite_jpeg_t;

/* Ordem em zigzag (indice do fluxo -> indice natural do bloco 8x8). */
static const unsigned char eolite_jpeg_zigzag[64] = {
     0,  1,  8, 16,  9,  2,  3, 10,
    17, 24, 32, 25, 18, 11,  4,  5,
    12, 19, 26, 33, 40, 48, 41, 34,
    27, 20, 13,  6,  7, 14, 21, 28,
    35, 42, 49, 56, 57, 50, 43, 36,
    29, 22, 15, 23, 30, 37, 44, 51,
    58, 59, 52, 45, 38, 31, 39, 46,
    53, 60, 61, 54, 47, 55, 62, 63
};

/* Tabela Huffman: bits[1..16] (ja' no formato do DHT) + valores. */
static void eolite_jpeg_build_huff(eolite_jpeg_huff_t *h,
    const unsigned char *bits, const unsigned char *values)
{
    int len, k = 0, code = 0;

    h->bits[0] = 0;
    for (len = 1; len <= 16; len++) {
        h->bits[len] = bits[len];
        h->valoffset[len] = k;
        h->maxcode[len] = bits[len] > 0 ? code + bits[len] : -1;
        if (bits[len] > 0)
            memcpy(h->values + k, values + k, bits[len]);
        k += bits[len];
        code = (code + bits[len]) << 1;
    }
}

/* Le o proximo byte do fluxo: 0xFF00 -> 0xFF; RSTn poe restart_seen. */
static int eolite_jpeg_byte(eolite_jpeg_t *j)
{
    int b;
    size_t ffpos;

    if (j->pos >= j->length) {
        j->eof = 1;
        return 0;
    }
    b = j->data[j->pos++];
    if (b != 0xff)
        return b;
    ffpos = j->pos - 1;
    while (j->pos < j->length && j->data[j->pos] == 0xff)
        j->pos++;
    if (j->pos >= j->length) {
        j->eof = 1;
        return 0;
    }
    b = j->data[j->pos++];
    if (b == 0x00)
        return 0xff;
    if (b >= 0xd0 && b <= 0xd7) {
        j->restart_seen = 1;
        return 0;
    }
    j->pos = ffpos;               /* marcador de verdade (EOI...): para aqui */
    j->eof = 1;
    return 0;
}

static int eolite_jpeg_bit(eolite_jpeg_t *j)
{
    if (j->bitcnt <= 0) {
        j->bitbuf = (unsigned int)eolite_jpeg_byte(j);
        j->bitcnt = 8;
    }
    j->bitcnt--;
    return (int)((j->bitbuf >> j->bitcnt) & 1U);
}

static int eolite_jpeg_bits(eolite_jpeg_t *j, int count)
{
    int value = 0;

    while (count-- > 0)
        value = (value << 1) | eolite_jpeg_bit(j);
    return value;
}

static int eolite_jpeg_extend(int value, int bits)
{
    if (bits <= 0)
        return 0;
    if (value < (1 << (bits - 1)))
        value += 1 - (1 << bits);
    return value;
}

static int eolite_jpeg_huff(eolite_jpeg_t *j, const eolite_jpeg_huff_t *h)
{
    int len, code = 0;

    for (len = 1; len <= 16; len++) {
        code = (code << 1) | eolite_jpeg_bit(j);
        if (h->maxcode[len] >= 0 && code < h->maxcode[len])
            return h->values[h->valoffset[len] + code -
                (h->maxcode[len] - h->bits[len])];
    }
    return -1;
}

/* Depois de cada intervalo de reinicio: procura o marcador RSTn. */
static int eolite_jpeg_restart(eolite_jpeg_t *j)
{
    int guard;

    j->bitcnt = 0;
    if (j->restart_seen) {
        j->restart_seen = 0;
        return 0;
    }
    for (guard = 0; guard < 16; guard++) {
        int b;

        if (j->pos >= j->length)
            return -1;
        b = j->data[j->pos++];
        if (b != 0xff)
            continue;
        while (j->pos < j->length && j->data[j->pos] == 0xff)
            j->pos++;
        if (j->pos >= j->length)
            return -1;
        b = j->data[j->pos++];
        if (b >= 0xd0 && b <= 0xd7)
            return 0;
        if (b == 0x00)
            continue;
        return -1;
    }
    return -1;
}

/* IDCT 8x8 inteira (estrutura do jidctint do IJG): coef -> 8 linhas em out. */
static void eolite_jpeg_idct(const short *coef, unsigned char *out, int stride)
{
    long tmp0, tmp1, tmp2, tmp3, tmp10, tmp11, tmp12, tmp13;
    long z1, z2, z3, z4, z5;
    short ws[64];
    int ctr, i;

    /* Passagem 1: colunas (com o atalho do DC sozinho). */
    for (ctr = 0; ctr < 8; ctr++) {
        const short *in = coef + ctr;
        short *w = ws + ctr;

        if (in[8] == 0 && in[16] == 0 && in[24] == 0 && in[32] == 0 &&
            in[40] == 0 && in[48] == 0 && in[56] == 0) {
            short dc = (short)(in[0] << EOLITE_JPEG_PASS1_BITS);

            for (i = 0; i < 8; i++)
                w[i * 8] = dc;
            continue;
        }
        z2 = in[16]; z3 = in[48];
        z1 = (z2 + z3) * EOLITE_JPEG_FIX_0_541196100;
        tmp2 = z1 + z3 * (-EOLITE_JPEG_FIX_1_847759065);
        tmp3 = z1 + z2 * EOLITE_JPEG_FIX_0_765366865;
        z2 = in[0]; z3 = in[32];
        tmp0 = (z2 + z3) << EOLITE_JPEG_CONST_BITS;
        tmp1 = (z2 - z3) << EOLITE_JPEG_CONST_BITS;
        tmp10 = tmp0 + tmp3; tmp13 = tmp0 - tmp3;
        tmp11 = tmp1 + tmp2; tmp12 = tmp1 - tmp2;

        tmp0 = in[56]; tmp1 = in[40]; tmp2 = in[24]; tmp3 = in[8];
        z1 = tmp0 + tmp3; z2 = tmp1 + tmp2; z3 = tmp0 + tmp2; z4 = tmp1 + tmp3;
        z5 = (z3 + z4) * EOLITE_JPEG_FIX_1_175875602;
        tmp0 *= EOLITE_JPEG_FIX_0_298631336;
        tmp1 *= EOLITE_JPEG_FIX_2_053119869;
        tmp2 *= EOLITE_JPEG_FIX_3_072711026;
        tmp3 *= EOLITE_JPEG_FIX_1_501321110;
        z1 *= -EOLITE_JPEG_FIX_0_899976223;
        z2 *= -EOLITE_JPEG_FIX_2_562915447;
        z3 *= -EOLITE_JPEG_FIX_1_961570560;
        z4 *= -EOLITE_JPEG_FIX_0_390180644;
        z3 += z5; z4 += z5;
        tmp0 += z1 + z3; tmp1 += z2 + z4;
        tmp2 += z2 + z3; tmp3 += z1 + z4;

        w[0] = (short)EOLITE_JPEG_DESCALE(tmp10 + tmp3,
            EOLITE_JPEG_CONST_BITS - EOLITE_JPEG_PASS1_BITS);
        w[56] = (short)EOLITE_JPEG_DESCALE(tmp10 - tmp3,
            EOLITE_JPEG_CONST_BITS - EOLITE_JPEG_PASS1_BITS);
        w[8] = (short)EOLITE_JPEG_DESCALE(tmp11 + tmp2,
            EOLITE_JPEG_CONST_BITS - EOLITE_JPEG_PASS1_BITS);
        w[48] = (short)EOLITE_JPEG_DESCALE(tmp11 - tmp2,
            EOLITE_JPEG_CONST_BITS - EOLITE_JPEG_PASS1_BITS);
        w[16] = (short)EOLITE_JPEG_DESCALE(tmp12 + tmp1,
            EOLITE_JPEG_CONST_BITS - EOLITE_JPEG_PASS1_BITS);
        w[40] = (short)EOLITE_JPEG_DESCALE(tmp12 - tmp1,
            EOLITE_JPEG_CONST_BITS - EOLITE_JPEG_PASS1_BITS);
        w[24] = (short)EOLITE_JPEG_DESCALE(tmp13 + tmp0,
            EOLITE_JPEG_CONST_BITS - EOLITE_JPEG_PASS1_BITS);
        w[32] = (short)EOLITE_JPEG_DESCALE(tmp13 - tmp0,
            EOLITE_JPEG_CONST_BITS - EOLITE_JPEG_PASS1_BITS);
    }
    /* Passagem 2: linhas + nivelamento (+128) e limite 0..255. */
    for (ctr = 0; ctr < 8; ctr++) {
        const short *in = ws + ctr * 8;
        unsigned char *p = out + (size_t)ctr * (size_t)stride;
        long v;

        if (in[1] == 0 && in[2] == 0 && in[3] == 0 && in[4] == 0 &&
            in[5] == 0 && in[6] == 0 && in[7] == 0) {
            /* in[0] ja' vem escalado por 1 << PASS1_BITS da 1.a passagem
             * (atalho da coluna DC ou DESCALE com CONST_BITS-PASS1_BITS);
             * nao se volta a multiplicar -- o jidctint do IJG faz so'
             * DESCALE(ws[0], PASS1_BITS+3). */
            int dc = (int)EOLITE_JPEG_DESCALE((long)in[0],
                EOLITE_JPEG_PASS1_BITS + 3) + 128;

            if (dc < 0) dc = 0;
            if (dc > 255) dc = 255;
            for (i = 0; i < 8; i++)
                p[i] = (unsigned char)dc;
            continue;
        }
        z2 = in[2]; z3 = in[6];
        z1 = (z2 + z3) * EOLITE_JPEG_FIX_0_541196100;
        tmp2 = z1 + z3 * (-EOLITE_JPEG_FIX_1_847759065);
        tmp3 = z1 + z2 * EOLITE_JPEG_FIX_0_765366865;
        tmp0 = ((long)in[0] + (long)in[4]) << EOLITE_JPEG_CONST_BITS;
        tmp1 = ((long)in[0] - (long)in[4]) << EOLITE_JPEG_CONST_BITS;
        tmp10 = tmp0 + tmp3; tmp13 = tmp0 - tmp3;
        tmp11 = tmp1 + tmp2; tmp12 = tmp1 - tmp2;

        tmp0 = in[7]; tmp1 = in[5]; tmp2 = in[3]; tmp3 = in[1];
        z1 = tmp0 + tmp3; z2 = tmp1 + tmp2; z3 = tmp0 + tmp2; z4 = tmp1 + tmp3;
        z5 = (z3 + z4) * EOLITE_JPEG_FIX_1_175875602;
        tmp0 *= EOLITE_JPEG_FIX_0_298631336;
        tmp1 *= EOLITE_JPEG_FIX_2_053119869;
        tmp2 *= EOLITE_JPEG_FIX_3_072711026;
        tmp3 *= EOLITE_JPEG_FIX_1_501321110;
        z1 *= -EOLITE_JPEG_FIX_0_899976223;
        z2 *= -EOLITE_JPEG_FIX_2_562915447;
        z3 *= -EOLITE_JPEG_FIX_1_961570560;
        z4 *= -EOLITE_JPEG_FIX_0_390180644;
        z3 += z5; z4 += z5;
        tmp0 += z1 + z3; tmp1 += z2 + z4;
        tmp2 += z2 + z3; tmp3 += z1 + z4;

        v = EOLITE_JPEG_DESCALE(tmp10 + tmp3,
            EOLITE_JPEG_CONST_BITS + EOLITE_JPEG_PASS1_BITS + 3) + 128;
        p[0] = (unsigned char)(v < 0 ? 0 : (v > 255 ? 255 : v));
        v = EOLITE_JPEG_DESCALE(tmp10 - tmp3,
            EOLITE_JPEG_CONST_BITS + EOLITE_JPEG_PASS1_BITS + 3) + 128;
        p[7] = (unsigned char)(v < 0 ? 0 : (v > 255 ? 255 : v));
        v = EOLITE_JPEG_DESCALE(tmp11 + tmp2,
            EOLITE_JPEG_CONST_BITS + EOLITE_JPEG_PASS1_BITS + 3) + 128;
        p[1] = (unsigned char)(v < 0 ? 0 : (v > 255 ? 255 : v));
        v = EOLITE_JPEG_DESCALE(tmp11 - tmp2,
            EOLITE_JPEG_CONST_BITS + EOLITE_JPEG_PASS1_BITS + 3) + 128;
        p[6] = (unsigned char)(v < 0 ? 0 : (v > 255 ? 255 : v));
        v = EOLITE_JPEG_DESCALE(tmp12 + tmp1,
            EOLITE_JPEG_CONST_BITS + EOLITE_JPEG_PASS1_BITS + 3) + 128;
        p[2] = (unsigned char)(v < 0 ? 0 : (v > 255 ? 255 : v));
        v = EOLITE_JPEG_DESCALE(tmp12 - tmp1,
            EOLITE_JPEG_CONST_BITS + EOLITE_JPEG_PASS1_BITS + 3) + 128;
        p[5] = (unsigned char)(v < 0 ? 0 : (v > 255 ? 255 : v));
        v = EOLITE_JPEG_DESCALE(tmp13 + tmp0,
            EOLITE_JPEG_CONST_BITS + EOLITE_JPEG_PASS1_BITS + 3) + 128;
        p[3] = (unsigned char)(v < 0 ? 0 : (v > 255 ? 255 : v));
        v = EOLITE_JPEG_DESCALE(tmp13 - tmp0,
            EOLITE_JPEG_CONST_BITS + EOLITE_JPEG_PASS1_BITS + 3) + 128;
        p[4] = (unsigned char)(v < 0 ? 0 : (v > 255 ? 255 : v));
    }
}

/* Descodifica o scan (Huffman + desquantizacao + IDCT) para os planos. */
static int eolite_jpeg_decode_scan(eolite_jpeg_t *j, int ns,
    const int *scan_comp, int mcu_cols, int mcu_rows)
{
    int mcu, total = mcu_cols * mcu_rows;
    short block[64];

    for (mcu = 0; mcu < total; mcu++) {
        int ci;

        if (j->restart_interval > 0 && mcu > 0 &&
            mcu % j->restart_interval == 0) {
            int k;

            if (eolite_jpeg_restart(j) != 0)
                return -1;
            for (k = 0; k < j->ncomp; k++)
                j->comp[k].pred = 0;
        }
        for (ci = 0; ci < ns; ci++) {
            eolite_jpeg_comp_t *c = &j->comp[scan_comp[ci]];
            int bh_max = ns > 1 ? c->h : 1;
            int bv_max = ns > 1 ? c->v : 1;
            int bh, bv;

            for (bv = 0; bv < bv_max; bv++) {
                for (bh = 0; bh < bh_max; bh++) {
                    int bx, by, k;

                    if (ns > 1) {
                        bx = (mcu % mcu_cols) * c->h + bh;
                        by = (mcu / mcu_cols) * c->v + bv;
                    } else {
                        bx = mcu % mcu_cols;
                        by = mcu / mcu_cols;
                    }
                    memset(block, 0, sizeof(block));
                    k = eolite_jpeg_huff(j, &j->dc[c->dc]);
                    if (k < 0)
                        return -1;
                    c->pred += eolite_jpeg_extend(eolite_jpeg_bits(j, k), k);
                    block[0] = (short)(c->pred * (int)j->qt[c->tq][0]);
                    k = 1;
                    while (k < 64) {
                        int rs = eolite_jpeg_huff(j, &j->ac[c->ac]);
                        int s, r, natural;

                        if (rs < 0)
                            return -1;
                        s = rs & 15;
                        r = rs >> 4;
                        if (s == 0) {
                            if (r == 15) {
                                k += 16;
                                continue;
                            }
                            break;      /* EOB */
                        }
                        k += r;
                        if (k > 63)
                            break;
                        natural = eolite_jpeg_zigzag[k];
                        block[natural] = (short)(
                            eolite_jpeg_extend(eolite_jpeg_bits(j, s), s) *
                            (int)j->qt[c->tq][natural]);
                        k++;
                    }
                    if (j->eof)
                        return -1;
                    /* Os planos sao alinhados a blocos de 8 px (ver o SOS):
                     * bx/ by nunca passam do fim do plano. */
                    eolite_jpeg_idct(block,
                        c->plane + (size_t)(by * 8) * (size_t)c->stride +
                            (size_t)(bx * 8), c->stride);
                }
            }
        }
    }
    return 0;
}

static void eolite_jpeg_free_planes(eolite_jpeg_t *j)
{
    int k;

    for (k = 0; k < EOLITE_JPEG_MAX_COMPONENTS; k++) {
        free(j->comp[k].plane);
        j->comp[k].plane = NULL;
    }
}

/*
 * JPEG baseline -> 0x00RRGGBB. Devolve 0, -ENOMEM (demasiado grande/sem
 * memoria) ou -EINVAL (progressivo, corrompido, 4 componentes...).
 */
static int eolite_image_decode_jpeg(const unsigned char *data, size_t length,
    uint32_t **out_pixels, int *out_width, int *out_height)
{
    eolite_jpeg_t j;
    int max_h = 1, max_v = 1;
    int mcu_cols = 0, mcu_rows = 0;
    uint32_t *pixels = NULL;
    int result = -EINVAL;

    if (length < 4 || data[0] != 0xff || data[1] != 0xd8)
        return -EINVAL;
    memset(&j, 0, sizeof(j));
    j.data = data;
    j.length = length;
    j.pos = 2;

    while (j.pos + 1 < length) {
        int marker, k;
        size_t seglen, segend, p;

        if (data[j.pos] != 0xff) {
            j.pos++;
            continue;
        }
        while (j.pos < length && data[j.pos] == 0xff)
            j.pos++;
        if (j.pos >= length)
            break;
        marker = data[j.pos++];
        if (marker == 0xd8 || marker == 0x01 ||
            (marker >= 0xd0 && marker <= 0xd7))
            continue;
        if (marker == 0xd9)
            break;
        if (j.pos + 2 > length)
            goto done;
        seglen = ((size_t)data[j.pos] << 8) | (size_t)data[j.pos + 1];
        if (seglen < 2 || j.pos + seglen > length)
            goto done;
        p = j.pos + 2;
        segend = j.pos + seglen;
        if (marker == 0xdb) {           /* DQT */
            while (p < segend) {
                int pq = data[p] >> 4, tq = data[p] & 15;

                p++;
                if (tq > 3)
                    goto done;
                for (k = 0; k < 64; k++) {
                    if (pq != 0) {
                        if (p + 1 >= segend)
                            goto done;
                        j.qt[tq][eolite_jpeg_zigzag[k]] = (unsigned short)(
                            ((unsigned)data[p] << 8) | data[p + 1]);
                        p += 2;
                    } else {
                        if (p >= segend)
                            goto done;
                        j.qt[tq][eolite_jpeg_zigzag[k]] = data[p++];
                    }
                }
            }
        } else if (marker == 0xc0 || marker == 0xc1) {  /* SOF0/SOF1 */
            int n;

            if (segend - p < 6 || data[p] != 8)
                goto done;
            j.height = ((int)data[p + 1] << 8) | data[p + 2];
            j.width = ((int)data[p + 3] << 8) | data[p + 4];
            n = data[p + 5];
            if (j.width < 1 || j.height < 1 || n < 1 ||
                n > EOLITE_JPEG_MAX_COMPONENTS)
                goto done;
            if ((long long)j.width * j.height > EOLITE_IMAGE_MAX_PIXELS) {
                result = -ENOMEM;
                goto done;
            }
            if (segend - p < (size_t)(6 + 3 * n))
                goto done;
            j.ncomp = n;
            for (k = 0; k < n; k++) {
                eolite_jpeg_comp_t *c = &j.comp[k];

                c->id = data[p + 6 + 3 * k];
                c->h = data[p + 7 + 3 * k] >> 4;
                c->v = data[p + 7 + 3 * k] & 15;
                c->tq = data[p + 8 + 3 * k];
                if (c->h < 1 || c->h > 4 || c->v < 1 || c->v > 4 || c->tq > 3)
                    goto done;
                if (c->h > max_h) max_h = c->h;
                if (c->v > max_v) max_v = c->v;
            }
        } else if (marker >= 0xc2 && marker <= 0xcf && marker != 0xc4 &&
            marker != 0xcc) {
            /* SOF2 (progressivo), SOF3 (sem perdas), SOF5..SOF15: nao
             * suportados. O 0xc4 (DHT) e o 0xcc (DAC) caem nos ramos
             * seguintes -- o DAC e' simplesmente ignorado. */
            goto done;
        } else if (marker == 0xc4) {    /* DHT */
            while (p < segend) {
                int tc, th, count = 0, len;
                unsigned char bits[17];

                if (p + 17 > segend)
                    goto done;
                tc = data[p] >> 4;
                th = data[p] & 15;
                if (tc > 1 || th > 3)
                    goto done;
                bits[0] = 0;
                for (len = 1; len <= 16; len++) {
                    bits[len] = data[p + len];
                    count += bits[len];
                }
                p += 17;
                if (count > 256 || p + (size_t)count > segend)
                    goto done;
                if (tc == 0)
                    eolite_jpeg_build_huff(&j.dc[th], bits, data + p);
                else
                    eolite_jpeg_build_huff(&j.ac[th], bits, data + p);
                p += (size_t)count;
            }
        } else if (marker == 0xdd) {    /* DRI */
            if (segend - p < 2)
                goto done;
            j.restart_interval = ((int)data[p] << 8) | data[p + 1];
        } else if (marker == 0xda) {    /* SOS */
            int ns, scan_comp[EOLITE_JPEG_MAX_COMPONENTS];

            if (j.ncomp == 0 || j.width == 0 || j.scan_done)
                goto done;
            if (segend - p < 1)
                goto done;
            ns = data[p++];
            if (ns < 1 || ns > j.ncomp ||
                segend - p < (size_t)(ns * 2 + 3))
                goto done;
            for (k = 0; k < ns; k++) {
                int cs = data[p], tdta = data[p + 1], ci;

                p += 2;
                for (ci = 0; ci < j.ncomp; ci++)
                    if (j.comp[ci].id == cs)
                        break;
                if (ci >= j.ncomp)
                    goto done;
                j.comp[ci].dc = tdta >> 4;
                j.comp[ci].ac = tdta & 15;
                if (j.comp[ci].dc > 3 || j.comp[ci].ac > 3)
                    goto done;
                scan_comp[k] = ci;
            }
            j.pos = p + 3;              /* Ss, Se, Ah/Al */
            j.scan_done = 1;
            if (ns == 1) {
                eolite_jpeg_comp_t *c = &j.comp[scan_comp[0]];

                mcu_cols = (j.width * c->h + 8 * max_h - 1) / (8 * max_h);
                mcu_rows = (j.height * c->v + 8 * max_v - 1) / (8 * max_v);
            } else {
                mcu_cols = (j.width + 8 * max_h - 1) / (8 * max_h);
                mcu_rows = (j.height + 8 * max_v - 1) / (8 * max_v);
            }
            for (k = 0; k < j.ncomp; k++) {
                eolite_jpeg_comp_t *c = &j.comp[k];
                int bw = ns > 1 ? mcu_cols * c->h : mcu_cols;
                int bh = ns > 1 ? mcu_rows * c->v : mcu_rows;

                c->stride = bw * 8;
                c->plane = malloc((size_t)c->stride * (size_t)(bh * 8));
                if (c->plane == NULL) {
                    result = -ENOMEM;
                    goto done;
                }
                memset(c->plane, 0, (size_t)c->stride * (size_t)(bh * 8));
            }
            if (eolite_jpeg_decode_scan(&j, ns, scan_comp, mcu_cols,
                    mcu_rows) != 0)
                goto done;
            break;                      /* um so' scan: acabou */
        }
        j.pos = segend;
    }
    /* Converto para 0x00RRGGBB: 1 componente = cinzento; 3 = YCbCr. */
    if (!j.scan_done || j.ncomp < 1)
        goto done;
    pixels = malloc((size_t)j.width * (size_t)j.height * sizeof(uint32_t));
    if (pixels == NULL) {
        result = -ENOMEM;
        goto done;
    }
    {
        eolite_jpeg_comp_t *c0 = &j.comp[0];
        eolite_jpeg_comp_t *c1 = j.ncomp >= 3 ? &j.comp[1] : NULL;
        eolite_jpeg_comp_t *c2 = j.ncomp >= 3 ? &j.comp[2] : NULL;
        int x, y;

        for (y = 0; y < j.height; y++) {
            const unsigned char *row0 = c0->plane +
                (size_t)(y * c0->v / max_v) * (size_t)c0->stride;
            const unsigned char *row1 = c1 != NULL ? c1->plane +
                (size_t)(y * c1->v / max_v) * (size_t)c1->stride : NULL;
            const unsigned char *row2 = c2 != NULL ? c2->plane +
                (size_t)(y * c2->v / max_v) * (size_t)c2->stride : NULL;
            uint32_t *dst = pixels + (size_t)y * (size_t)j.width;

            for (x = 0; x < j.width; x++) {
                int yv = row0[x * c0->h / max_h];

                if (row1 != NULL && row2 != NULL) {
                    int cb = row1[x * c1->h / max_h] - 128;
                    int cr = row2[x * c2->h / max_h] - 128;
                    int r = yv + ((91881 * cr) >> 16);
                    int g = yv - ((22554 * cb + 46802 * cr) >> 16);
                    int b = yv + ((116130 * cb) >> 16);

                    if (r < 0) r = 0;
                    if (r > 255) r = 255;
                    if (g < 0) g = 0;
                    if (g > 255) g = 255;
                    if (b < 0) b = 0;
                    if (b > 255) b = 255;
                    dst[x] = ((uint32_t)r << 16) | ((uint32_t)g << 8) |
                        (uint32_t)b;
                } else {
                    dst[x] = ((uint32_t)yv << 16) | ((uint32_t)yv << 8) |
                        (uint32_t)yv;
                }
            }
        }
    }
    *out_pixels = pixels;
    *out_width = j.width;
    *out_height = j.height;
    result = 0;

done:
    eolite_jpeg_free_planes(&j);
    if (result != 0)
        free(pixels);
    return result;
}

/*
 * Abre `item` no visor de imagem: le o ficheiro (ate' EOLITE_IMAGE_MAX_BYTES)
 * para memoria, descodifica-o pelo conteudo (assinatura, nao pela extensao) e
 * guarda-o na cache (uma imagem de cada vez). Devolve 0 em sucesso; em erro
 * `*note` explica o motivo (vai para a linha de estado do Eolita).
 */
static int eolite_image_load(struct app_window *window, int slot,
    const eolite_item_t *item, const char **note)
{
    char full[EOLITE_PATH_MAX + EOLITE_NAME_MAX + 2];
    unsigned char *bytes;
    size_t want;
    size_t total = 0;
    uint32_t *pixels = NULL;
    int width = 0;
    int height = 0;
    int result;

    eolite_full_path2(window->eolite_dir, item->name, full, sizeof(full));
    if (strcmp(full, eolite_image_path) == 0 && eolite_image_pixels != NULL)
        return 0;
    if (!eolite_minix_backend(window) && !eolite_volume_open[slot]) {
        *note = "unidade fechada";
        return -EIO;
    }
    want = item->size;
    if (want == 0 || want > EOLITE_IMAGE_MAX_BYTES)
        want = EOLITE_IMAGE_MAX_BYTES;
    bytes = malloc(want);
    if (bytes == NULL) {
        *note = "sem memoria para a imagem";
        return -ENOMEM;
    }
    while (total < want) {
        uint32_t chunk = (uint32_t)(want - total > 65536 ?
            65536 : want - total);
        /* O eolite_read_block procura o NOME dentro da pasta atual (dir
         * cluster): passa-se o cluster da PASTA (window->eolite_cluster), o
         * mesmo que eolite_read_text(). Com item->cluster (o 1.o cluster do
         * ficheiro) o gfat_dir_find procurava o nome dentro dos dados da
         * imagem e nunca encontrava nada -- era isto que fazia as imagens
         * "nao abrirem" nos volumes FAT/NTFS. */
        int got = eolite_read_block(window, slot,
            (uint32_t)window->eolite_cluster, window->eolite_dir, item->name,
            (uint32_t)total, (char *)bytes + total, chunk);

        if (got <= 0)
            break;
        total += (size_t)got;
        if ((uint32_t)got < chunk)
            break;
    }
    if (total < 8) {
        free(bytes);
        *note = "ficheiro vazio ou ilegivel";
        return -EIO;
    }
    if (bytes[0] == 0x89 && bytes[1] == 'P' && bytes[2] == 'N' &&
        bytes[3] == 'G')
        result = eolite_image_decode_png(bytes, total, &pixels, &width,
            &height);
    else if (memcmp(bytes, "GIF8", 4) == 0)
        result = eolite_image_decode_gif(bytes, total, &pixels, &width,
            &height);
    else if (bytes[0] == 'B' && bytes[1] == 'M')
        result = eolite_image_decode_bmp(bytes, total, &pixels, &width,
            &height);
    else if (total >= 3 && bytes[0] == 0xff && bytes[1] == 0xd8 &&
        bytes[2] == 0xff)
        result = eolite_image_decode_jpeg(bytes, total, &pixels, &width,
            &height);
    else {
        free(bytes);
        *note = "formato de imagem desconhecido";
        return -EINVAL;
    }
    free(bytes);
    if (result != 0) {
        *note = result == -ENOMEM ?
            "imagem grande demais (max. 2 M pixeis) ou sem memoria" :
            "imagem invalida (ou JPEG progressivo, ainda sem suporte)";
        return result;
    }
    eolite_image_forget();
    eolite_image_pixels = pixels;
    eolite_image_width = width;
    eolite_image_height = height;
    snprintf(eolite_image_path, sizeof(eolite_image_path), "%s", full);
    *note = NULL;
    return 0;
}

/* ------------------------ Clipboard (entre unidades) ---------------------
 * O Eolite permite copiar/cortar em qualquer unidade e colar noutra. Para
 * isso o clipboard guarda a *origem* completa: backend, dispositivo FAT (ou
 * caminho MINIX), pasta e cluster de origem. A unidade de origem e aberta
 * numa ligacao propria (eolite_clip_volume) para nao mexer no volume que a
 * janela esta a mostrar, e o copiar desce recursivamente nas pastas.
 */
#define EOLITE_COPY_DEPTH 8
#define EOLITE_COPY_ITEMS 64

typedef struct {
    int backend;
    gfat_t *fat;      /* volume FAT de origem (NULL quando MINIX ou NTFS) */
    gntfs_t *ntfs;    /* volume NTFS de origem (somente leitura) */
    char dir[EOLITE_PATH_MAX];
    uint32_t cluster; /* cluster FAT ou referencia no $MFT */
} eolite_origin_t;

static gfat_t eolite_clip_volume;
static gntfs_t eolite_clip_ntfs;
static int eolite_clip_kind;
static int eolite_clip_volume_open;
static int eolite_clip_volume_fd = -1;
static char eolite_clip_volume_device[EOLITE_PATH_MAX];

static void eolite_clip_close(void)
{
    if (eolite_clip_volume_open) {
        if (eolite_clip_kind == EOLITE_VOLUME_NTFS)
            gntfs_unmount(&eolite_clip_ntfs);
        gfat_sync(&eolite_clip_volume);
        gfat_unmount(&eolite_clip_volume);
        eolite_clip_volume_open = 0;
    }
    eolite_clip_kind = EOLITE_VOLUME_NONE;
    if (eolite_clip_volume_fd >= 0) {
        /* Um corte escreveu na unidade de origem: gravar antes de fechar. */
        eolite_flush_fd(eolite_clip_volume_fd);
        close(eolite_clip_volume_fd);
        eolite_clip_volume_fd = -1;
    }
    eolite_clip_volume_device[0] = '\0';
}

/* Abre (ou reaproveita) a unidade de origem do clipboard: FAT ou NTFS. */
static int eolite_clip_open(const char *device)
{
    int result;

    if (device == NULL || device[0] == '\0')
        return -EINVAL;
    if (eolite_clip_volume_open &&
        strcmp(eolite_clip_volume_device, device) == 0)
        return 0;
    eolite_clip_close();
    eolite_clip_volume_fd = open(device, O_RDWR);
    if (eolite_clip_volume_fd < 0)
        eolite_clip_volume_fd = open(device, O_RDONLY);
    if (eolite_clip_volume_fd < 0)
        return -errno;
    result = gfat_mount(&eolite_clip_volume, eolite_clip_volume_fd, 1, 0);
    if (result != 0) {
        gfat_unmount(&eolite_clip_volume);
        close(eolite_clip_volume_fd);
        eolite_clip_volume_fd = open(device, O_RDONLY);
        if (eolite_clip_volume_fd >= 0)
            result = gfat_mount(&eolite_clip_volume, eolite_clip_volume_fd, 0,
                0);
    }
    if (result == 0) {
        eolite_clip_kind = EOLITE_VOLUME_FAT;
    } else {
        /*
         * Nao e FAT: pode ser NTFS. Copiar *de* NTFS passa a funcionar; colar
         * *em* NTFS continua a dar -EROFS (a biblioteca so le).
         */
        gntfs_unmount(&eolite_clip_ntfs);
        if (eolite_clip_volume_fd >= 0)
            close(eolite_clip_volume_fd);
        eolite_clip_volume_fd = open(device, O_RDONLY);
        if (eolite_clip_volume_fd >= 0)
            result = gntfs_mount(&eolite_clip_ntfs, eolite_clip_volume_fd, 0);
        if (result != 0) {
            eolite_clip_close();
            return result;
        }
        eolite_clip_kind = EOLITE_VOLUME_NTFS;
    }
    eolite_clip_volume_open = 1;
    snprintf(eolite_clip_volume_device, sizeof(eolite_clip_volume_device),
        "%s", device);
    return 0;
}

/* Marca o item selecionado como origem de copia/corte (ficheiro ou pasta). */
static void eolite_copy_selected(struct app_window *window,
    const eolite_item_t *item)
{
    if (item == NULL)
        return;
    snprintf(window->eolite_clipboard, sizeof(window->eolite_clipboard), "%s",
        item->name);
    snprintf(window->eolite_clipboard_dir,
        sizeof(window->eolite_clipboard_dir), "%s", window->eolite_dir);
    window->eolite_clipboard_source = window->eolite_source;
    window->eolite_clipboard_cluster = window->eolite_cluster;
    window->eolite_clipboard_backend =
        eolite_sources[window->eolite_source].backend;
    window->eolite_clipboard_is_dir = eolite_item_is_directory(item) ? 1 : 0;
    window->eolite_clipboard_size = item->size;
    snprintf(window->eolite_clipboard_device,
        sizeof(window->eolite_clipboard_device), "%s",
        eolite_sources[window->eolite_source].device);
    snprintf(window->eolite_message, sizeof(window->eolite_message),
        "%s %s %s", window->eolite_clipboard_cut ? "cortar" : "copiar",
        window->eolite_clipboard_is_dir ? "pasta" : "ficheiro", item->name);
}

/* Lista um diretorio de origem (independente da janela) para copiar pastas. */
static int eolite_origin_list(const eolite_origin_t *origin, eolite_item_t *out,
    int capacity)
{
    int count = 0;

    if (origin->ntfs != NULL) {
        gntfs_dir_t directory;
        gntfs_dirent_t entry;
        int result;

        result = gntfs_dir_open(origin->ntfs, origin->cluster, &directory);
        if (result != 0)
            return result;
        for (;;) {
            result = gntfs_dir_next(&directory, &entry);
            if (result <= 0)
                break;
            if (entry.is_system)
                continue;
			if (count >= capacity) {
				gntfs_dir_close(&directory);
				return -E2BIG;
			}
            eolite_fill_item(&out[count], entry.name,
                entry.is_dir ? GFAT_ATTR_DIRECTORY : GFAT_ATTR_ARCHIVE,
                (uint32_t)entry.size, (uint32_t)entry.mft_ref);
            count++;
        }
        gntfs_dir_close(&directory);
        return count;
    }
    if (origin->backend == EOLITE_BACKEND_MINIX) {
        DIR *directory = opendir(origin->dir);
        struct dirent *entry;
        struct stat info;
        char full[EOLITE_PATH_MAX + EOLITE_NAME_MAX + 2];

        if (directory == NULL)
            return -errno;
        while ((entry = readdir(directory)) != NULL) {
            if (entry->d_name[0] == '.' &&
                (entry->d_name[1] == '\0' ||
                    (entry->d_name[1] == '.' && entry->d_name[2] == '\0')))
                continue;
            if (count >= capacity) {
                closedir(directory);
                return -E2BIG;
            }
            eolite_full_path2(origin->dir, entry->d_name, full, sizeof(full));
            if (stat(full, &info) != 0)
                continue;
            eolite_fill_item(&out[count], entry->d_name,
                S_ISDIR(info.st_mode) ? GFAT_ATTR_DIRECTORY :
                    GFAT_ATTR_ARCHIVE, (uint32_t)info.st_size, 0);
            count++;
        }
        closedir(directory);
        return count;
    }
    {
        gfat_dir_t dir;
        gfat_dirent_t entry;
        int result;

        if (origin->fat == NULL)
            return -EINVAL;
        result = gfat_dir_open(origin->fat, origin->cluster, &dir);
        if (result != 0)
            return result;
        for (;;) {
            result = gfat_dir_next(&dir, &entry);
            if (result < 0)
                return result;
            if (result == 0)
                break;
            if (count >= capacity)
                return -E2BIG;
            eolite_fill_item(&out[count], entry.name, entry.attr, entry.size,
                entry.first_cluster);
            count++;
        }
        return count;
    }
}

/* Le um bloco de um ficheiro da origem (mesma semantica do read_block). */
static int eolite_origin_read(const eolite_origin_t *origin, const char *name,
    uint32_t offset, char *buffer, uint32_t length)
{
    if (origin->ntfs != NULL) {
        gntfs_dirent_t entry;

        if (gntfs_dir_find(origin->ntfs, origin->cluster, name, &entry) != 1)
            return -ENOENT;
        return gntfs_read(origin->ntfs, &entry, offset, buffer, length);
    }
    if (origin->backend == EOLITE_BACKEND_MINIX) {
        char full[EOLITE_PATH_MAX + EOLITE_NAME_MAX + 2];
        int fd;
        int bytes;

        eolite_full_path2(origin->dir, name, full, sizeof(full));
        fd = open(full, O_RDONLY);
        if (fd < 0)
            return -errno;
        if (lseek(fd, (off_t)offset, SEEK_SET) < 0) {
            close(fd);
            return -errno;
        }
        bytes = (int)read(fd, buffer, length);
        close(fd);
        return bytes < 0 ? -errno : bytes;
    }
    {
        gfat_dirent_t entry;

        if (origin->fat == NULL)
            return -EINVAL;
        if (gfat_dir_find(origin->fat, origin->cluster, name, &entry) != 0)
            return -ENOENT;
        return gfat_read(origin->fat, &entry, offset, buffer, length);
    }
}


/* Apaga o item na origem (usado pelo "cortar" entre unidades). */
static int eolite_origin_remove(const eolite_origin_t *origin,
    const char *name)
{
    if (origin->backend == EOLITE_BACKEND_MINIX) {
        char full[EOLITE_PATH_MAX + EOLITE_NAME_MAX + 2];

        eolite_full_path2(origin->dir, name, full, sizeof(full));
        return remove(full) == 0 ? 0 : -errno;
    }
    if (origin->fat == NULL || !origin->fat->writable)
        return -EROFS;
    return gfat_remove(origin->fat, origin->cluster, name);
}

/* Cria (ou reutiliza) uma pasta na pasta mostrada pela janela. */
static int eolite_mkdir_at(struct app_window *window, int slot,
    const char *name, uint32_t *cluster_out)
{
    if (eolite_minix_backend(window)) {
        char full[EOLITE_PATH_MAX + EOLITE_NAME_MAX + 2];

        eolite_full_path2(window->eolite_dir, name, full, sizeof(full));
        if (mkdir(full, 0755) != 0 && errno != EEXIST)
            return -errno;
        if (cluster_out != NULL)
            *cluster_out = 0;
        return 0;
    }
    if (eolite_ntfs_backend(slot)) {
        gntfs_dirent_t ntfs_entry;
        gntfs_t *ntfs = &eolite_ntfs_volumes[slot];
        int result;

        if (!ntfs->writable)
            return -EROFS;              /* F8 poe o NTFS em escrita */
        result = gntfs_dir_find(ntfs, window->eolite_cluster, name,
            &ntfs_entry);
        if (result == 1) {
            if (!ntfs_entry.is_dir)
                return -EEXIST;
            if (cluster_out != NULL)
                *cluster_out = (uint32_t)ntfs_entry.mft_ref;
            return 0;
        }
        if (result < 0)
            return result;
        result = gntfs_create_dir(ntfs, window->eolite_cluster, name,
            &ntfs_entry);
        if (result < 0)
            return result;
        if (cluster_out != NULL)
            *cluster_out = (uint32_t)ntfs_entry.mft_ref;
        return 0;
    }
    {
        gfat_dirent_t entry;
        int result;

        if (!eolite_volume_open[slot] || !eolite_volumes[slot].writable)
            return -EROFS;
        if (gfat_dir_find(&eolite_volumes[slot], window->eolite_cluster, name,
                &entry) == 0) {
            if (cluster_out != NULL)
                *cluster_out = entry.first_cluster;
            return 0;
        }
        result = gfat_create(&eolite_volumes[slot], window->eolite_cluster,
            name, 1, &entry);
        if (result != 0)
            return result;
        if (cluster_out != NULL)
            *cluster_out = entry.first_cluster;
        return 0;
    }
}

/* Copia um item (ficheiro, ou pasta com todo o conteudo) para a pasta atual.
 * O destino e sempre o backend que a janela esta a mostrar, pelo que serve
 * para FAT->FAT, FAT->MINIX, MINIX->FAT e MINIX->MINIX. */
static int eolite_copy_into(struct app_window *window, int slot,
    const eolite_origin_t *origin, const eolite_item_t *item, int depth)
{
    static char buffer[EOLITE_COPY_BUFFER];

    if (depth > EOLITE_COPY_DEPTH)
        return -ELOOP;
    /* Never truncate an existing destination, especially the source itself. */
    if (eolite_volume_has_name(window, slot, item->name))
        return -EEXIST;
    if (eolite_item_is_directory(item)) {
        eolite_item_t children[EOLITE_COPY_ITEMS];
        eolite_origin_t sub = *origin;
        char saved_dir[EOLITE_PATH_MAX];
        uint32_t saved_cluster = (uint32_t)window->eolite_cluster;
        uint32_t child_cluster = 0;
        int count;
        int index;
        int result;

        result = eolite_mkdir_at(window, slot, item->name, &child_cluster);
        if (result != 0)
            return result;
        if (origin->backend == EOLITE_BACKEND_MINIX) {
            if ((int)strlen(origin->dir) + (int)strlen(item->name) + 2 >
                (int)sizeof(sub.dir))
                return -ENAMETOOLONG;
            eolite_path_join(origin->dir, item->name, sub.dir,
                sizeof(sub.dir));
        } else {
            sub.cluster = item->cluster;
        }
        count = eolite_origin_list(&sub, children, EOLITE_COPY_ITEMS);
        if (count < 0)
            return count;
        snprintf(saved_dir, sizeof(saved_dir), "%s", window->eolite_dir);
        if (eolite_minix_backend(window)) {
            char nested[EOLITE_PATH_MAX];

            eolite_path_join(window->eolite_dir, item->name, nested,
                sizeof(nested));
            snprintf(window->eolite_dir, sizeof(window->eolite_dir), "%s",
                nested);
        } else {
            window->eolite_cluster = (int)child_cluster;
        }
        result = 0;
        for (index = 0; index < count; index++) {
            result = eolite_copy_into(window, slot, &sub, &children[index],
                depth + 1);
            if (result < 0)
                break;
        }
        snprintf(window->eolite_dir, sizeof(window->eolite_dir), "%s",
            saved_dir);
        window->eolite_cluster = (int)saved_cluster;
        return result;
    }
    {
        uint32_t offset = 0;
        int total = 0;
        int got;

        while ((got = eolite_origin_read(origin, item->name, offset, buffer,
                sizeof(buffer))) > 0) {
            int wrote = eolite_write_block(window, slot,
                (uint32_t)window->eolite_cluster, window->eolite_dir,
                item->name, offset, buffer, (uint32_t)got, offset == 0);

            if (wrote < 0)
                return wrote;
            if (wrote != got)
                return -EIO;
            offset += (uint32_t)got;
            total += got;
        }
        if (got < 0)
            return got;
        if (offset != item->size)
            return -EIO;
        if (offset == 0) {
            got = eolite_write_block(window, slot,
                (uint32_t)window->eolite_cluster, window->eolite_dir,
                item->name, 0, buffer, 0, 1);
            if (got < 0)
                return got;
        }
        return total;
    }
}

/* Existe entrada com este nome na pasta que a janela mostra? */
static int eolite_volume_has_name(struct app_window *window, int slot,
    const char *name)
{
    char full[EOLITE_PATH_MAX + EOLITE_NAME_MAX + 2];

    if (eolite_minix_backend(window)) {
        eolite_full_path2(window->eolite_dir, name, full, sizeof(full));
        return access(full, F_OK) == 0;
    }
    if (eolite_ntfs_backend(slot)) {
        gntfs_dirent_t ntfs_entry;

        return gntfs_dir_find(&eolite_ntfs_volumes[slot],
            (uint64_t)window->eolite_cluster, name, &ntfs_entry) == 1;
    }
    if (!eolite_volume_open[slot])
        return 0;
    {
        gfat_dirent_t entry;

        return gfat_dir_find(&eolite_volumes[slot],
            (uint32_t)window->eolite_cluster, name, &entry) == 0;
    }
}

/*
 * F11 sem nada marcado: escreve o clipboard do console/sonda como ficheiro na
 * pasta atual. E assim que o relatorio da sonda chega ao disco, mesmo depois de
 * a janela do console ter sido fechada (o ficheiro vive em /var/run).
 */
/*
 * Le o ficheiro de volta pelo DISPOSITIVO (ligacao propria, O_RDONLY) e
 * compara-o com o que se quis gravar. E a unica forma de provar que a
 * gravacao terminou: o volume que a janela tem aberto guarda setores em
 * cache, e essa cache esconderia exactamente a falha que se quer apanhar
 * (tamanho no diretorio mas dados a meio no disco).
 */
static int eolite_verify_fat_write(const struct app_window *window,
    uint32_t dir_cluster, const char *name, const char *expected,
    uint32_t length, gfat_status_t *status_out)
{
    gfat_t check;
    gfat_dirent_t entry;
    char buffer[EOLITE_COPY_BUFFER];
    const char *device;
    uint32_t offset = 0;
    int fd;
    int result;

    if (status_out != NULL)
        memset(status_out, 0, sizeof(*status_out));
    if (window->eolite_source < 0 ||
        window->eolite_source >= eolite_source_count)
        return -EINVAL;
    device = eolite_sources[window->eolite_source].device;
    if (device == NULL || device[0] == '\0')
        return -ENODEV;
    fd = open(device, O_RDONLY);
    if (fd < 0)
        return -errno;
    result = gfat_mount(&check, fd, 0, 0);
    if (result != 0) {
        close(fd);
        return result;
    }
    result = gfat_dir_find(&check, dir_cluster, name, &entry);
    if (result == 0 && entry.size != length)
        result = -EIO;              /* tamanho no diretorio != gravado */
    while (result == 0 && offset < length) {
        uint32_t chunk = length - offset;
        int got;

        if (chunk > sizeof(buffer))
            chunk = sizeof(buffer);
        got = gfat_read(&check, &entry, offset, buffer, chunk);
        if (got != (int)chunk ||
            memcmp(buffer, expected + offset, chunk) != 0)
            result = -EIO;
        else
            offset += chunk;
    }
    /*
     * Estado do volume como o Windows 10 o vai ver (o que faz correr o chkdsk):
     * FATs iguais, cadeias, clusters perdidos, FSInfo e o bit de volume sujo.
     * Le-se pelo MESMO descritor so de leitura da releitura -- e o disco, nao a
     * cache de quem escreveu.
     */
    if (status_out != NULL)
        (void)gfat_status(&check, status_out);
    gfat_unmount(&check);
    close(fd);
    return result;
}

static void eolite_paste_clipboard_text(struct app_window *window, int slot)
{
    static char text[SONDA_WRITE_MAX];
    char name[EOLITE_NAME_MAX];
    char footer[160];
    size_t got = 0;
    int fd;
    int index;
    int wrote;
    int verified = 0;
    int verify_error = 0;
    gfat_status_t fat_state;

    memset(&fat_state, 0, sizeof(fat_state));

    fd = open(CONSOLE_CLIPBOARD_PATH, O_RDONLY);
    if (fd < 0) {
        snprintf(window->eolite_message, sizeof(window->eolite_message),
            "sem clipboard do console");
        return;
    }
    for (;;) {
        ssize_t bytes;

        if (got + 1 >= sizeof(text)) {
            got = sizeof(text) - 1;   /* relatorio maior: corta no fim */
            break;
        }
        bytes = read(fd, text + got, sizeof(text) - 1 - got);
        if (bytes <= 0)
            break;
        got += (size_t)bytes;
    }
    close(fd);
    text[got] = '\0';
    if (got == 0) {
        snprintf(window->eolite_message, sizeof(window->eolite_message),
            "clipboard vazio");
        return;
    }
    /*
     * Fim de ficheiro correcto: newline final e, para o relatorio da sonda,
     * uma linha "== fim da sonda: N bytes ==". Era o que faltava para o
     * ficheiro nao terminar a meio de uma linha no Windows.
     */
    if (text[got - 1] != '\n') {
        text[got++] = '\n';
        text[got] = '\0';
    }
    if (strncmp(text, "SONDA GIROTRON", 14) == 0) {
        if (got + sizeof(footer) < sizeof(text)) {
            int footer_length = snprintf(footer, sizeof(footer),
                "== fim da sonda: %u bytes ==\n", (unsigned)got);

            if (footer_length > 0 &&
                got + (size_t)footer_length < sizeof(text)) {
                memcpy(text + got, footer, (size_t)footer_length);
                got += (size_t)footer_length;
                text[got] = '\0';
            }
        }
    }

    snprintf(name, sizeof(name), "%s", SONDA_CLIPBOARD_NAME);
    for (index = 1; index < 10 && eolite_volume_has_name(window, slot, name);
            index++)
        snprintf(name, sizeof(name), "sonda-%d.md", index);

    wrote = eolite_write_block(window, slot,
        (uint32_t)window->eolite_cluster, window->eolite_dir, name, 0, text,
        (uint32_t)got, 1);
    if (wrote < 0) {
        snprintf(window->eolite_message, sizeof(window->eolite_message),
            "erro ao escrever %s (%d: %s)%s%s", name, wrote,
            eolite_error_text(wrote),
            eolite_ntfs_reason(slot)[0] != '\0' ? " - " : "",
            eolite_ntfs_reason(slot));
        msx_box("Gravacao no disco", window->eolite_message);
        return;
    }
    /* FLUSH CACHE: sem isto um reset leva o ficheiro recem-escrito. */
    if (eolite_flush_volume(window, slot) != 0) {
        msx_box("Gravacao incompleta", "Falha ao sincronizar metadados ou cache "
            "do dispositivo. Nao considerar o ficheiro guardado.");
        window->eolite_needs_refresh = 1;
        return;
    }
    window->eolite_needs_refresh = 1;
    if (wrote != (int)got) {
        snprintf(window->eolite_message, sizeof(window->eolite_message),
            "A gravacao ficou incompleta: %s com %d de %u bytes", name, wrote,
            (unsigned)got);
        msx_box("Gravacao no disco", window->eolite_message);
        return;
    }
    /* Verificacao no dispositivo: so a FAT deixa reler por outra ligacao. */
    if (!eolite_minix_backend(window) && !eolite_ntfs_backend(slot)) {
        memset(&fat_state, 0, sizeof(fat_state));
        /*
         * Antes de dizer "gravado", o volume fica como o Windows o deixa: com o
         * bit de encerrado limpo em FAT[1]. Sem isto, um volume que o Windows
         * marcou sujo (desligar sem ejetar, Fast Startup) faz o chkdsk correr
         * no arranque seguinte -- e e o chkdsk que "repara" e so depois mostra
         * o sonda.txt.
         */
        if (eolite_volume_open[slot] && eolite_volumes[slot].writable &&
            eolite_volumes[slot].fat_bits != 0) {
            (void)gfat_mark_clean(&eolite_volumes[slot]);
            (void)gfat_sync(&eolite_volumes[slot]);
            eolite_flush_volume(window, slot);
        }
        verify_error = eolite_verify_fat_write(window,
            (uint32_t)window->eolite_cluster, name, text, (uint32_t)got,
            &fat_state);
        verified = verify_error == 0;
        /* O veredicto fica em /var/run para a sonda o publicar. */
        {
            FILE *log = fopen("/var/run/girotron-fat-verify.log", "w");

            if (log != NULL) {
                fprintf(log, "ficheiro=%s bytes=%u releitura=%s\n",
                    name, (unsigned)got, verified ? "igual" : "diferente");
                fprintf(log, "volume: sujo=%s erro_grave=%s FAT#1=%s "
                    "perdidos=%u cadeias_mas=%u ficheiros=%u livres_fat=%u "
                    "livres_fsinfo=%u\n",
                    fat_state.dirty ? "SIM" : "nao",
                    fat_state.hard_error ? "sim" : "nao",
                    fat_state.fats_differ == 0 ? "igual a FAT#0" :
                        (fat_state.fats_differ > 0 ? "DIFERENTE" : "nao comparado"),
                    fat_state.lost_clusters, fat_state.bad_chains,
                    fat_state.files, fat_state.free_fat, fat_state.free_fsinfo);
                fclose(log);
            }
        }
    }
    {
        /*
         * Dizer em QUE unidade gravou: o F11 sem nada marcado grava na pasta
         * atual, e no ensaio no HP o ficheiro foi para a RAM-disk sem o
         * utilizador dar por isso. A mensagem mostra o rotulo da fonte
         * (ex.: "USB usb_disk0p0") e se a gravacao foi verificada.
         *
         * O resultado vai para a CAIXA MSX (modal com OK): e uma conclusao de
         * escrita no disco, o utilizador tem de a ver e confirmar.
         */
        const char *unit = "";
        char report[420];
        char fat_line[160];

        if (window->eolite_source >= 0 &&
                window->eolite_source < eolite_source_count)
            unit = eolite_sources[window->eolite_source].label;
        /*
         * Resumo do volume na linguagem do Windows: e o que decide se ele pede
         * o scandisk ao montar a unidade.
         */
        if (verified) {
            if (fat_state.fats_differ == 0 && fat_state.lost_clusters == 0 &&
                fat_state.bad_chains == 0 && !fat_state.dirty)
                snprintf(fat_line, sizeof(fat_line),
                    "Volume limpo: FAT#1=FAT#0, sem clusters perdidos, FSInfo "
                    "consultado. Compatibilidade Windows ainda nao comprovada.");
            else
                snprintf(fat_line, sizeof(fat_line),
                    "Volume: FAT#1=%s, perdidos=%u, cadeias mas=%u, sujo=%s.",
                    fat_state.fats_differ == 0 ? "igual" : "diferente",
                    fat_state.lost_clusters, fat_state.bad_chains,
                    fat_state.dirty ? "SIM" : "nao");
        } else {
            fat_line[0] = '\0';
        }
        if (verify_error != 0)
            snprintf(report, sizeof(report),
                "A verificacao falhou (%d).\n\n%s/%s: %u bytes escritos, mas "
                "a releitura pelo dispositivo nao confere com o original. "
                "NAO remova a unidade: repita a gravacao.",
                verify_error, unit, name, (unsigned)got);
        else if (verified)
            snprintf(report, sizeof(report),
                "Gravado e verificado no disco.\n\n%s/%s: %u bytes, lidos de "
                "volta pelo dispositivo (ligacao propria, so de leitura) e "
                "iguais ao que se escreveu.\n\n%s", unit, name, (unsigned)got,
                fat_line);
        else
            snprintf(report, sizeof(report),
                "Gravado no disco.\n\n%s/%s: %u bytes. Esta unidade nao "
                "permite a releitura de verificacao (so a FAT permite).",
                unit, name, (unsigned)got);
        snprintf(window->eolite_message, sizeof(window->eolite_message),
            "%s", report);
        msx_box("Gravacao no disco", report);
    }
}

static void eolite_paste_run(struct app_window *window, int slot)
{
    eolite_item_t item;
    eolite_origin_t origin;
    int result;

    if (window->eolite_clipboard[0] == '\0') {
        snprintf(window->eolite_message, sizeof(window->eolite_message),
            "clipboard vazio (F9 copia, F10 corta)");
        return;
    }
    /* Raw FAT/NTFS references cannot safely establish ancestry yet. Refuse
     * same-volume directory copies rather than recurse into our own output. */
    if (window->eolite_clipboard_is_dir &&
        window->eolite_clipboard_source == window->eolite_source) {
        if (window->eolite_clipboard_backend == EOLITE_BACKEND_MINIX) {
            char source_path[EOLITE_PATH_MAX + EOLITE_NAME_MAX + 2];
            size_t length;

            eolite_full_path2(window->eolite_clipboard_dir,
                window->eolite_clipboard, source_path, sizeof(source_path));
            length = strlen(source_path);
            if (strncmp(window->eolite_dir, source_path, length) == 0 &&
                (window->eolite_dir[length] == '\0' ||
                 window->eolite_dir[length] == '/')) {
                snprintf(window->eolite_message, sizeof(window->eolite_message),
                    "recusado: pasta de destino dentro da origem");
                return;
            }
        } else {
            snprintf(window->eolite_message, sizeof(window->eolite_message),
                "pasta na mesma unidade: copie para outra unidade primeiro");
            return;
        }
    }
    memset(&origin, 0, sizeof(origin));
    origin.backend = window->eolite_clipboard_backend;
    origin.cluster = window->eolite_clipboard_cluster;
    snprintf(origin.dir, sizeof(origin.dir), "%s",
        window->eolite_clipboard_dir);
    if (origin.backend == EOLITE_BACKEND_FAT) {
        result = eolite_clip_open(window->eolite_clipboard_device);
        if (result != 0) {
            snprintf(window->eolite_message, sizeof(window->eolite_message),
                "origem %s inacessivel (%d)",
                window->eolite_clipboard_device, result);
            return;
        }
        origin.fat = &eolite_clip_volume;
        if (eolite_clip_kind == EOLITE_VOLUME_NTFS)
            origin.ntfs = &eolite_clip_ntfs;
    }
    eolite_fill_item(&item, window->eolite_clipboard,
        window->eolite_clipboard_is_dir ? GFAT_ATTR_DIRECTORY :
            GFAT_ATTR_ARCHIVE, window->eolite_clipboard_size,
        window->eolite_clipboard_cluster);
    result = eolite_copy_into(window, slot, &origin, &item, 0);
    if (result < 0) {
        snprintf(window->eolite_message, sizeof(window->eolite_message),
            "erro ao colar %s (%d: %s)%s%s", item.name, result,
            eolite_error_text(result),
            eolite_ntfs_reason(slot)[0] != '\0' ? " - " : "",
            eolite_ntfs_reason(slot));
        eolite_clip_close();
        return;
    }
    if (window->eolite_clipboard_cut) {
        int removed;

        /* A move must not remove its source before the destination commits. */
        if (eolite_flush_volume(window, slot) != 0) {
            snprintf(window->eolite_message, sizeof(window->eolite_message),
                "falha de sincronizacao: origem preservada");
            eolite_clip_close();
            return;
        }
        window->eolite_clipboard_cut = 0;
        removed = eolite_origin_remove(&origin, item.name);
        if (removed != 0) {
            if (origin.ntfs != NULL)
                snprintf(window->eolite_message,
                    sizeof(window->eolite_message),
                    "copiado; origem NTFS e so de leitura");
            else
                snprintf(window->eolite_message,
                    sizeof(window->eolite_message),
                    "colado; origem nao removida (%d)", removed);
            eolite_clip_close();
            window->eolite_needs_refresh = 1;
            return;
        }
        window->eolite_clipboard[0] = '\0';
    }
    if (window->eolite_clipboard_is_dir)
        snprintf(window->eolite_message, sizeof(window->eolite_message),
            "pasta %s colada no destino (gravado)", item.name);
    else
        snprintf(window->eolite_message, sizeof(window->eolite_message),
            "colado %s (%d bytes, gravado no disco)", item.name, result);
    if (eolite_flush_volume(window, slot) != 0)
        snprintf(window->eolite_message, sizeof(window->eolite_message),
            "ERRO de sincronizacao: copia nao confirmada no dispositivo");
    eolite_clip_close();
    window->eolite_needs_refresh = 1;
}

/* ------------------------------- Navegacao ------------------------------- */

static int eolite_open_source(struct app_window *window, int slot);
static int eolite_read_text(struct app_window *window, int slot,
    const eolite_item_t *item);
static void eolite_refresh(struct app_window *window, int slot);

static uint32_t eolite_stack[MAX_WINDOWS][16];
static int eolite_depth[MAX_WINDOWS];

static void eolite_go_up(struct app_window *window, int slot)
{
    char path[EOLITE_PATH_MAX];

    if (eolite_minix_backend(window)) {
        if (strcmp(window->eolite_dir, "/") == 0)
            return;
    } else {
        if ((uint32_t)window->eolite_cluster == eolite_volume_root(slot))
            return;
        if (eolite_depth[slot] > 0) {
            eolite_depth[slot]--;
            window->eolite_cluster = eolite_stack[slot][eolite_depth[slot]];
        } else {
            window->eolite_cluster = eolite_volume_root(slot);
        }
    }
    eolite_path_join(window->eolite_dir, "..", path, sizeof(path));
    snprintf(window->eolite_dir, sizeof(window->eolite_dir), "%s", path);
    window->eolite_selected = 0;
    window->eolite_scroll = 0;
    window->eolite_needs_refresh = 1;
}

static void eolite_descend(struct app_window *window, int slot,
    const char *name, uint32_t cluster)
{
    char path[EOLITE_PATH_MAX];

    if (strcmp(name, "..") == 0) {
        eolite_go_up(window, slot);
        return;
    }
    if (!eolite_minix_backend(window)) {
        if (eolite_depth[slot] < 16)
            eolite_stack[slot][eolite_depth[slot]++] = window->eolite_cluster;
        window->eolite_cluster = cluster != 0 ? cluster :
            eolite_volume_root(slot);
    }
    eolite_path_join(window->eolite_dir, name, path, sizeof(path));
    snprintf(window->eolite_dir, sizeof(window->eolite_dir), "%s", path);
    window->eolite_selected = 0;
    window->eolite_scroll = 0;
    window->eolite_needs_refresh = 1;
}

/* ENTER na lista: entra em pastas e abre ficheiros para ver/editar. */
static int eolite_is_executable(struct app_window *window, const char *name)
{
    char full[EOLITE_PATH_MAX * 2];
    struct stat st;

    if (name == NULL || name[0] == '\0')
        return 0;
    if (eolite_minix_backend(window)) {
        if (!eolite_full_path(window, name, full, sizeof(full)))
            snprintf(full, sizeof(full), "%s", name);
        if (stat(full, &st) != 0)
            return 0;
        return (st.st_mode & 0111) != 0;
    }
    /* Backend FAT/NTFS: sem modo executavel fiavel; o arranque vai pelo
     * programa associado ou pela shell. */
    return 0;
}

static void eolite_enter(struct app_window *window, int slot)
{
    eolite_item_t *item = eolite_selected_item(window, slot);
    char ext[ASSOC_EXT_MAX];
    char prog[ASSOC_PROG_MAX];
    char full[EOLITE_PATH_MAX * 2];
    assoc_entry_t entries[ASSOC_MAX];
    int nassoc;

    if (item == NULL)
        return;
    if ((item->attr & GFAT_ATTR_DIRECTORY) != 0) {
        eolite_descend(window, slot, item->name, item->cluster);
        return;
    }
    if (!eolite_full_path(window, item->name, full, sizeof(full)))
        snprintf(full, sizeof(full), "%s", item->name);

    /* 1) Binario compativel: executa directo na interface (filho, sem
     *    bloquear o ciclo) com o proprio caminho como argv[0]. */
    if (eolite_is_executable(window, item->name)) {
        pid_t child = fork();
        if (child == 0) {
            execl(full, full, (char *)NULL);
            _exit(127);
        }
        snprintf(window->eolite_message, sizeof(window->eolite_message),
            "a executar %s", item->name);
        return;
    }

    /* 2) Programa associado a extensao: lanca-o com o ficheiro como
     *    parametro (ex.: wav -> /usr/bin/player <ficheiro>). */
    nassoc = assoc_load_file(ASSOC_PATH_RAM, entries, ASSOC_MAX);
    if (nassoc > 0 && assoc_ext_of(item->name, ext, sizeof(ext)) &&
        assoc_find(entries, nassoc, ext, prog, sizeof(prog))) {
        pid_t child = fork();
        if (child == 0) {
            execl(prog, prog, full, (char *)NULL);
            _exit(127);
        }
        snprintf(window->eolite_message, sizeof(window->eolite_message),
            "%s -> %s", ext, prog);
        return;
    }

    /* 3) Imagem (2026-12-19): PNG/GIF/BMP abrem na previa como imagem, em vez
     *    de cairem no visor de texto e encherem o ecra de binario. Um JPEG
     *    (ainda sem descodificador) mostra o aviso em vez do lixo. */
    if (eolite_image_is_name(item->name)) {
        const char *note = NULL;

        if (eolite_image_load(window, slot, item, &note) == 0) {
            snprintf(window->eolite_input, sizeof(window->eolite_input),
                "%s", item->name);
            window->eolite_input_length = (int)strlen(window->eolite_input);
            window->eolite_mode = EOLITE_MODE_PREVIEW;
            window->eolite_image_view = 1;
            window->eolite_text_row = 0;
            snprintf(window->eolite_message, sizeof(window->eolite_message),
                "%s: %dx%d (F3 volta)", item->name, eolite_image_width,
                eolite_image_height);
        } else {
            snprintf(window->eolite_message, sizeof(window->eolite_message),
                "%s", note != NULL ? note : "imagem invalida");
        }
        return;
    }

    /* 4) Sem programa: abre a SHELL com a linha ja escrita
     *    ("prog ficheiro" pronto a executar com ENTER) -- o mesmo para o
     *    console, que recebe a linha unica. So texto legivel cai na
     *    previa quando nao ha forma de o executar. */
    {
        int is_text = 0;
        size_t i;
        for (i = 0; item->name[i] != '\0'; i++) {
            const char *txt_exts[] = { ".txt", ".log", ".md", ".c", ".h", NULL };
            int k;
            for (k = 0; txt_exts[k] != NULL; k++) {
                size_t nl = strlen(item->name), el = strlen(txt_exts[k]);
                if (nl >= el && strcmp(item->name + nl - el, txt_exts[k]) == 0)
                    is_text = 1;
            }
            break;
        }
        if (!is_text) {
            int sslot = open_window(APP_SHELL);
            if (sslot >= 0) {
                char line[CONSOLE_INPUT_MAX + 1];
                snprintf(line, sizeof(line), "%s %s", item->name, full);
                shell_prefill_line(&windows[sslot], line);
                snprintf(window->eolite_message,
                    sizeof(window->eolite_message),
                    "shell: %s", item->name);
                return;
            }
        }
    }
    if (eolite_read_text(window, slot, item) < 0) {
        snprintf(window->eolite_message, sizeof(window->eolite_message),
            "nao foi possivel ler %s", item->name);
        return;
    }
    snprintf(window->eolite_input, sizeof(window->eolite_input), "%s",
        item->name);
    window->eolite_input_length = (int)strlen(window->eolite_input);
    window->eolite_mode = EOLITE_MODE_PREVIEW;
}

/* Barra de caminho: aceita uma unidade ("usb0", "c0d0p0"), ".." ou caminho. */
static void eolite_goto(struct app_window *window, int slot, const char *target)
{
    int index;

    if (target[0] == '\0')
        return;
    for (index = 0; index < eolite_source_count; index++) {
        if (strstr(eolite_sources[index].label, target) != NULL ||
            strstr(eolite_sources[index].device, target) != NULL) {
            window->eolite_source = index;
            if (index < window->eolite_source_scroll)
                window->eolite_source_scroll = index;
            if (index >=
                window->eolite_source_scroll + eolite_goto_rows(window))
                window->eolite_source_scroll =
                    index - eolite_goto_rows(window) + 1;
            eolite_depth[slot] = 0;
            eolite_open_source(window, slot);
            window->eolite_selected = 0;
            window->eolite_scroll = 0;
            window->eolite_needs_refresh = 1;
            return;
        }
    }
    if (strcmp(target, "..") == 0) {
        eolite_go_up(window, slot);
        return;
    }
    if (eolite_minix_backend(window)) {
        char path[EOLITE_PATH_MAX];

        if (target[0] == '/')
            snprintf(path, sizeof(path), "%s", target);
        else
            eolite_path_join(window->eolite_dir, target, path, sizeof(path));
        snprintf(window->eolite_dir, sizeof(window->eolite_dir), "%s", path);
        window->eolite_selected = 0;
        window->eolite_scroll = 0;
        window->eolite_needs_refresh = 1;
        return;
    }
    {
        char path[EOLITE_PATH_MAX];
        uint32_t child_cluster = 0;

        if (!eolite_volume_open[slot])
            return;
        if (eolite_ntfs_backend(slot)) {
            gntfs_dirent_t ntfs_entry;
            if (gntfs_dir_find(&eolite_ntfs_volumes[slot],
                    (uint64_t)window->eolite_cluster, target,
                    &ntfs_entry) != 1 || !ntfs_entry.is_dir) {
                snprintf(window->eolite_message, sizeof(window->eolite_message),
                    "caminho NTFS invalido: %s", target);
                return;
            }
            child_cluster = (uint32_t)ntfs_entry.mft_ref;
        } else {
            gfat_dirent_t entry;
            if (gfat_lookup(&eolite_volumes[slot], window->eolite_cluster,
                    target, &entry) != 0 ||
                (entry.attr & GFAT_ATTR_DIRECTORY) == 0) {
                snprintf(window->eolite_message, sizeof(window->eolite_message),
                    "caminho FAT invalido: %s", target);
                return;
            }
            child_cluster = entry.first_cluster;
        }
        if (target[0] == '/')
            snprintf(path, sizeof(path), "%s", target);
        else
            eolite_path_join(window->eolite_dir, target, path, sizeof(path));
        snprintf(window->eolite_dir, sizeof(window->eolite_dir), "%s", path);
        if (eolite_depth[slot] < 16)
            eolite_stack[slot][eolite_depth[slot]++] = window->eolite_cluster;
        window->eolite_cluster = child_cluster;
        window->eolite_selected = 0;
        window->eolite_scroll = 0;
        window->eolite_needs_refresh = 1;
    }
}

static void eolite_add_source(const char *label, const char *device,
    int backend)
{
    eolite_source_t *source;
    int index;

    for (index = 0; index < eolite_source_count; index++) {
        source = &eolite_sources[index];
        if (source->backend == backend &&
            strcmp(source->device, device) == 0)
            return;
    }
    if (eolite_source_count >= EOLITE_SOURCES_MAX)
        return;
    source = &eolite_sources[eolite_source_count];
    snprintf(source->label, sizeof(source->label), "%s", label);
    snprintf(source->device, sizeof(source->device), "%s", device);
    source->backend = backend;
    eolite_source_count++;
}

/* ---------------- Sonda de volumes (instrumentacao, filho) --------------- */
/*
 * Instrumentacao da pagina inicial (2026-12-11): para cada fonte do Eolita,
 * diz o que o no faz -- tipo de entrada em /dev, errno do open, se o FAT
 * monta, se o NTFS monta.
 *
 * A sonda NAO decide a lista de fontes: essa e a de eolite_scan_sources (a
 * forma da primeira implementacao, nomes fixos /dev/c0d%dp%d e
 * /dev/usb_disk%dp%d). Aqui so se MEDE o que existe.
 *
 * Corre SEMPRE num processo filho com `alarm()`: um `open` de um no sem driver
 * (ou de um ponto de montagem do devman) pode ficar a espera do servidor, e no
 * processo do desktop isso significava perder teclado e rato (2026-12-10).
 * O filho escreve uma linha de texto por fonte em EOLITE_DIAG_PATH (ficheiro
 * da RAM, nunca um dispositivo) e o pai so o le (eolite_verify_volumes) para o
 * desenhar. Como cada linha vai com fflush, um relatorio cortado pelo alarm
 * continua a valer: a marca "fim" e que diz que esta completo.
 */
#define EOLITE_DIAG_PATH "/tmp/girotron-sonda-volumes.txt"
#define EOLITE_DIAG_SECONDS 20
#define EOLITE_DIAG_LINES 24
#define EOLITE_DIAG_TEXT 128
/* Linhas de detalhe que a pagina inicial desenha. */
#define EOLITE_DIAG_SHOWN 3
/*
 * Segunda oportunidade: os drivers do disco (at_wini/ahci) e o proprio
 * `usb_storage` sao servicos do `rc` e podem ficar prontos DEPOIS de a primeira
 * sonda medir (no ensaio do pendrive, 2026-12-11: o `usb_disk6` so apareceu
 * depois de a sonda ter dito "0 USB"). Se nenhuma fonte montou, volta-se a
 * varrer /dev e a medir a cada EOLITE_DIAG_RETRY segundos, no maximo
 * EOLITE_DIAG_RETRIES vezes -- o pendrive entra no painel Goto sozinho, sem
 * precisar de reiniciar o GiroTron.
 */
#define EOLITE_DIAG_RETRY 20
/*
 * Repeticoes automaticas da sonda (2026-12-17): eram 45 x 20 s = 15 MINUTOS a
 * varrer /dev e a abrir particoes quando nada montava. No PC real isso era a
 * "sonda que nunca termina": cada ronda faz open()/mount FAT/NTFS em cada
 * `cNdMpK` e enche a fila do VFS/devman -- o teclado e o rato voltam a falhar
 * enquanto ela dura. Tres repeticoes (1 min) chegam para o driver do disco
 * aparecer depois da primeira medicao; passado isso, a lista e' refeita a
 * pedido (F5/Eolita), que e' uma accao explicita do utilizador.
 *
 * 2026-12-20: UMA so' ronda automatica. O relato "a montagem das particoes do
 * HD esta' lenta" veio das rondas de 20 s repetidas no arranque: cada uma abre
 * e monta as particoes outra vez e o VFS fica ocupado. A lista refaz-se a
 * pedido (abrir o Eolita / F5), que e' quando o utilizador esta' a olhar.
 */
#define EOLITE_DIAG_RETRIES 1
/*
 * Prazo de seguranca (segundos) da sonda de volumes do ARRANQUE. A sonda so'
 * pode correr depois de a entrada estar publicada (ver eolite_diag_autorun);
 * este prazo e' a ultima rede, para a lista de unidades nunca ficar vazia
 * quando o utilizador nao toca em nada: nessa altura o rc ja' terminou o
 * start_keyboard_services() (os `service up` do input/pckbd tem 20 s de tecto).
 */
#define EOLITE_BOOT_SCAN_DELAY 90
/*
 * Tecto (segundos) a' espera do veredicto do disco do rc (ver
 * eolite_rc_disk_verdict). Se o rc nunca escrever o veredicto final, a sonda
 * arranca mesmo assim ao fim deste prazo -- a lista de unidades nao pode ficar
 * vazia para sempre por causa de um ficheiro de estado que nao aparece. 180 s
 * cobre a fase toda do rc (PCI/HDAudio + at_wini/ahci) com folga; medido em
 * QEMU: o veredicto chega ~40 s depois do primeiro frame.
 */
#define EOLITE_BOOT_SCAN_WAIT_MAX 180

enum {
    EOLITE_DIAG_IDLE = 0, /* ainda nao lancada */
    EOLITE_DIAG_RUNNING,  /* filho a sondar */
    EOLITE_DIAG_DONE,     /* relatorio com "fim" aplicado */
    EOLITE_DIAG_PARTIAL   /* filho morto pelo alarm: relatorio incompleto */
};

static pid_t eolite_diag_pid;
static time_t eolite_diag_started;
static time_t eolite_diag_next;   /* quando repetir a sonda (0 = nao repetir) */
static int eolite_diag_attempts;
static int eolite_diag_scan_usb;  /* 1 = o pedido (F5) inclui o varrimento USB */
/*
 * SONDA A PEDIDO (2026-12-20, relato 3 do PC real): "retire sondas de
 * verificacoes de espaco e coloque ... quando o utilizador clicar sobre alguma
 * unidade".
 *
 * `eolite_diag_full` = 1 so' quando o utilizador pede a sonda completa (F5).
 * `eolite_diag_target` = o dispositivo da unidade em que clicou (botao
 * esquerdo); vazio = nenhum. Sem nenhum dos dois, o filho da sonda faz APENAS
 * o recenseamento de nomes (`/dev` + tabela de particoes, ~16 ms) e NAO abre
 * nem monta nenhuma particao -- nem `gfat_mount`/`gntfs_mount` nem a leitura
 * do espaco livre (`volume_info`). Era esse I/O de disco (16-250 ms por
 * particao, em cada ronda) que deixava a interface lenta quando tocava no HD.
 */
static int eolite_diag_full;
static char eolite_diag_target[EOLITE_PATH_MAX];
static int eolite_diag_pending;   /* pedido a espera do filho anterior */
/*
 * AUTORUN da sonda de volumes -- 0 no arranque da interface (2026-12-16).
 *
 * O filho da sonda percorre /dev e abre nos de bloco (`cNdMpK`, `usb_disk*`):
 * cada `access()`/`opendir()`/`open()` desses e' IPC para o devman, o MESMO
 * servidor que publica /dev/kbdmux e /dev/mousemux em start_keyboard_services()
 * do rc. Com a sonda a correr no primeiro instante, esses pedidos ficavam em
 * fila a' frente da publicacao desses nos e o desktop abria SEM teclado e SEM
 * rato no PC real -- exactamente o que o Eolita ja' tinha medido quando o
 * `usb_storage`/devman estava ocupado (ver eolite_scan_hd_disks).
 *
 * Ordem fixa e nao negociavel:
 *     1. frame/interface       (draw_desktop + flush_framebuffer)
 *     2. ENTRADA publicada     (rc: start_keyboard_services)
 *     3. so' agora a sonda     (filho, com alarm)
 * Quem liga o autorun e' eolite_boot_scan_poll(), chamado no ciclo: no primeiro
 * evento de teclado/rato (prova de que a entrada responde) ou, em ultimo caso,
 * aos EOLITE_BOOT_SCAN_DELAY segundos. Abrir a janela do Eolita tambem liga o
 * autorun -- e' um pedido explicito do utilizador.
 */
static int eolite_diag_autorun;
static int eolite_boot_scan_done;
static time_t desktop_boot_stamp;   /* instante em que a interface arrancou */
static int eolite_diag_mounted;   /* volumes que montaram no ultimo relatorio */
static int eolite_diag_state;
static int eolite_diag_complete;
static char eolite_diag_summary[EOLITE_DIAG_TEXT + 64];
static char eolite_diag_lines[EOLITE_DIAG_LINES][EOLITE_DIAG_TEXT];
static int eolite_diag_line_count;

/*
 * Nos `usb_disk*` que a sonda viu em /dev, em texto ("usb_disk2" ou
 * "usb_disk2,usb_disk2p0"). Quem percorre /dev e' o FILHO da sonda; o ciclo
 * principal le esta lista.
 *
 * Isto existe porque `usb_disk_presence()` (usada pelo estado do produto e pelo
 * aviso de USB) fazia `opendir("/dev")` + `stat()` a cada iteracao do ciclo:
 * com o devman calmo e' barato, mas com o devman ocupado a publicar ou a
 * limpar o `usb_storage` (varrimento HDC do rc) uma dessas chamadas prende e o
 * ciclo para -- relogio parado, teclado e rato sem efeito (2026-12-12).
 */
static char eolite_usb_census[EOLITE_DIAG_TEXT];
static int eolite_usb_census_ready;

/*
 * `/dev/audio` existe? A sonda (filho) ve isso no recenseamento de /dev
 * (`censo|audio: presente`) e o ciclo principal usa esta copia em texto. O
 * desktop espreitava o no por `access()` no arranque, a cada 10 s (estado do
 * som) e a cada 200 ms (som de abertura): com o devman ocupado isso prende o
 * ciclo -- a mesma armadilha que deixou o GiroTron sem teclado e sem rato
 * (2026-12-12).
 */
static int eolite_audio_census_ready;
static int eolite_audio_present;
static int eolite_mixer_present;

static int eolite_audio_present_cached(void)
{
    return eolite_audio_census_ready && eolite_audio_present;
}

static int eolite_mixer_present_cached(void)
{
    return eolite_audio_census_ready && eolite_mixer_present;
}

/* Nome curto do errno (a linha tem de caber no ecra da pagina inicial). */
static const char *eolite_diag_errno_name(int error)
{
    switch (error) {
    case 0: return "ok";
    case EACCES: return "EACCES(13)"; /* ATAPI/DVD: ahci_open poe em RO */
    case ENXIO: return "ENXIO(6)";    /* disco/porta sem dispositivo */
    case ENODEV: return "ENODEV(19)";
    case EIO: return "EIO(5)";
    case ENOENT: return "ENOENT(2)";
    default: break;
    }
    return "erro";
}

/* Tipo da entrada: blk = no de bloco, dir = pasta/ponto de montagem do devman. */
static void eolite_diag_kind(const char *path, char *out, size_t capacity)
{
    struct stat info;

    if (stat(path, &info) != 0) {
        snprintf(out, capacity, "sem-no");
        return;
    }
    if (S_ISBLK(info.st_mode))
        snprintf(out, capacity, "blk");
    else if (S_ISCHR(info.st_mode))
        snprintf(out, capacity, "chr");
    else if (S_ISDIR(info.st_mode))
        snprintf(out, capacity, "dir");
    else if (S_ISREG(info.st_mode))
        snprintf(out, capacity, "reg");
    else
        snprintf(out, capacity, "outro");
}

/* Resultado da sonda de um volume (FAT e, se falhar, NTFS). */
typedef struct {
    int mounted;         /* 1 = FAT ou NTFS aceitou o volume */
    int open_error;      /* errno do open(); 0 = abriu */
    int fat_result;
    int ntfs_result;
    const char *fs_name; /* "FAT32"/"FAT16" quando montou em FAT */
    /*
     * Tamanho e espaco livre (2026-12-16): e' o que o Gerenciador de Status
     * mostra por particao. Vem do proprio sistema de ficheiros (BPB/FAT/FSInfo
     * no FAT, $Bitmap no NTFS) por gfat_volume_info()/gntfs_volume_info(); sem
     * FAT/NTFS montado fica so' o tamanho do dispositivo (lseek em /dev).
     */
    char label[24];       /* rotulo gravado no volume ("" = sem rotulo) */
    uint64_t total_bytes; /* 0 = desconhecido */
    uint64_t free_bytes;  /* 0 = desconhecido */
    int free_known;       /* 1 = free_bytes medido (0 = nao mostrar livre) */
} eolite_diag_probe_t;

/*
 * "95 MB" / "14.9 GB" -- tamanho legivel para as linhas do ecra. Sem `%f`: a
 * casa decimal dos GB e' calculada em inteiros (decimos truncados).
 */
static void eolite_vol_size_text(char *out, size_t capacity, uint64_t bytes)
{
    uint64_t mb = bytes / (1024ULL * 1024ULL);

    if (mb >= 1024ULL)
        snprintf(out, capacity, "%llu.%llu GB",
            (unsigned long long)(mb / 1024ULL),
            (unsigned long long)((mb % 1024ULL) * 10ULL / 1024ULL));
    else
        snprintf(out, capacity, "%llu MB", (unsigned long long)mb);
}

/*
 * Sentinela de `open_error` para uma fonte que a sonda NAO abre de proposito
 * (disco USB): a leitura faz-se quando o utilizador abre a fonte no Eolita.
 * Ver §40 de USB-ERROS-E-RESOLUCOES.md.
 */
#define EOLITE_PROBE_ON_DEMAND (-1)

static void eolite_diag_probe(const char *device, eolite_diag_probe_t *probe)
{
    static gfat_t fat;
    static gntfs_t ntfs;
    int fd;

    memset(probe, 0, sizeof(*probe));
    /* -1 = ainda nao tentado (distingue "nao abriu" de "abriu mas nao monta"). */
    probe->fat_result = -1;
    probe->ntfs_result = -1;
    fd = open(device, O_RDONLY);
    if (fd < 0) {
        probe->open_error = errno != 0 ? errno : EIO;
        return;
    }
    memset(&fat, 0, sizeof(fat));
    probe->fat_result = gfat_mount(&fat, fd, 0, 0);
    if (probe->fat_result == 0) {
        probe->fs_name = gfat_type_name(&fat);
        probe->mounted = 1;
        /* Tamanho e espaco livre do volume (BPB + FAT/FSInfo). */
        if (gfat_volume_info(&fat, probe->label, sizeof(probe->label),
                &probe->total_bytes, &probe->free_bytes) == 0)
            probe->free_known = 1;
    } else {
        memset(&ntfs, 0, sizeof(ntfs));
        probe->ntfs_result = gntfs_mount(&ntfs, fd, 0);
        if (probe->ntfs_result == 0) {
            uint64_t used = 0;

            probe->fs_name = "NTFS";
            probe->mounted = 1;
            /* O NTFS da' o USADO (0 = desconhecido); o livre e' total - usado. */
            if (gntfs_volume_info(&ntfs, probe->label, sizeof(probe->label),
                    &probe->total_bytes, &used) == 0 && used != 0 &&
                    used <= probe->total_bytes) {
                probe->free_bytes = probe->total_bytes - used;
                probe->free_known = 1;
            }
            gntfs_unmount(&ntfs);
        }
    }
    gfat_unmount(&fat);
    /*
     * Sem FAT/NTFS montado (ex.: particao MINIX) fica ao menos o tamanho do
     * dispositivo. Espaco livre so' existe com sistema de ficheiros montado.
     */
    if (!probe->mounted && probe->total_bytes == 0) {
        off_t size = lseek(fd, 0, SEEK_END);

        if (size > 0)
            probe->total_bytes = (uint64_t)size;
        (void)lseek(fd, 0, SEEK_SET);
    }
    close(fd);
}
/*
 * As duas linhas de uma fonte no relatorio:
 *   vol|HD c0d0p1: FAT32 OK      -- vai para a linha "VOLUMES:" do ecra
 *                                  (o mesmo texto da primeira implementacao)
 *   dev|HD c0d0p1 /dev/c0d0p1 blk open=ok FAT=0 NTFS=-1 MONTA (FAT32)
 *
 * A linha `vol|` so se escreve para o que MONTA: a linha verde da pagina
 * inicial passa a ser a lista dos volumes montados (era assim na primeira
 * implementacao) e nunca um "open erro 6" solto. O motivo de cada falha fica
 * na linha `dev|` (com o nome do errno e o que ele quer dizer) e no relatorio
 * completo em EOLITE_DIAG_PATH.
 */
static void eolite_diag_write_source(FILE *file,
    const eolite_source_t *source, const char *kind,
    const eolite_diag_probe_t *probe)
{
    char detail[EOLITE_DIAG_TEXT];
    char size_text[24];
    char free_text[24];
    const char *fs = probe->fs_name != NULL ? probe->fs_name : "?";

    eolite_vol_size_text(size_text, sizeof(size_text), probe->total_bytes);
    eolite_vol_size_text(free_text, sizeof(free_text), probe->free_bytes);
    if (probe->total_bytes == 0)
        size_text[0] = '\0';   /* desconhecido: nao mostrar "0 MB" */
    /*
     * Linha `vol|`: o volume que MONTA, com o tamanho e o espaco livre -- e' o
     * que o Gerenciador de Status mostra por particao. Ex.:
     *   vol|HD c0d0p1: FAT32 (95 MB, 41 MB livres)
     * O rotulo gravado no volume, quando existe, fica antes do tamanho.
     */
    if (probe->mounted) {
        char fs_text[48];
        const char *rotulo = "";

        /* gfat_volume_info() devolve o tipo de FS quando o volume nao tem
         * rotulo gravado: so' se mostra o rotulo quando e' mesmo um rotulo. */
        if (probe->label[0] != '\0' && strcmp(probe->label, fs) != 0)
            rotulo = probe->label;
        if (rotulo[0] != '\0')
            snprintf(fs_text, sizeof(fs_text), "%s %s", fs, rotulo);
        else
            snprintf(fs_text, sizeof(fs_text), "%s", fs);
        if (probe->total_bytes == 0)
            fprintf(file, "vol|%s: %s\n", source->label, fs_text);
        else if (probe->free_known)
            fprintf(file, "vol|%s: %s (%s, %s livres)\n", source->label,
                fs_text, size_text, free_text);
        else
            fprintf(file, "vol|%s: %s (%s)\n", source->label, fs_text,
                size_text);
    }
    if (probe->mounted)
        snprintf(detail, sizeof(detail),
            "%s %s %s open=ok FAT=%d NTFS=%d MONTA (%s) %s%s", source->label,
            source->device, kind, probe->fat_result, probe->ntfs_result, fs,
            size_text, probe->free_known ? " (livre medido)" : "");
    else if (probe->open_error == EOLITE_PROBE_ON_DEMAND)
        snprintf(detail, sizeof(detail),
            "%s %s %s NAO LIDO (a pedido: abra a fonte no Eolita) %s",
            source->label, source->device, kind, size_text);
    else if (probe->open_error != 0)
        snprintf(detail, sizeof(detail),
            "%s %s %s open=%s FAT=- NTFS=- NAO MONTA (%s)",
            source->label, source->device, kind,
            eolite_diag_errno_name(probe->open_error),
            eolite_probe_errno_text(probe->open_error));
    else
        snprintf(detail, sizeof(detail),
            "%s %s %s open=ok FAT=%d NTFS=%d NAO MONTA (sem volume FAT/NTFS) %s",
            source->label, source->device, kind, probe->fat_result,
            probe->ntfs_result, size_text);
    fprintf(file, "dev|%s\n", detail);
    fflush(file);
}

/*
 * O filho: sonda cada fonte de bloco, escreve o relatorio e sai. Ordem:
 * fontes (o que interessa) -> resumo -> recenseamento de /dev -> "fim".
 * Cada linha sai com fflush para o alarm nao levar o que ja foi medido.
 */
/* Milissegundos entre dois instantes (para o rasto de tempos da sonda). */
static unsigned int eolite_diag_ms(const struct timeval *start,
    const struct timeval *end)
{
    long sec = (long)end->tv_sec - (long)start->tv_sec;
    long usec = (long)end->tv_usec - (long)start->tv_usec;

    if (usec < 0) {
        sec--;
        usec += 1000000L;
    }
    if (sec < 0)
        return 0;
    return (unsigned int)(sec * 1000L + usec / 1000L);
}

/* `nome` e' um no de bloco de /dev deste sistema? (sem `stat()`: pelo nome) */
static int eolite_diag_dev_is_block(const char *name)
{
    if (strncmp(name, "usb_disk", 8) == 0)
        return 1;
    if (name[0] == 'c' && isdigit((unsigned char)name[1]) &&
        name[2] == 'd' && isdigit((unsigned char)name[3]))
        return 1;
    return 0;
}

static void eolite_diag_child(void)
{
    static eolite_diag_probe_t probes[EOLITE_SOURCES_MAX];
    static char kinds[EOLITE_SOURCES_MAX][8];
    FILE *file;
    DIR *directory;
    struct dirent *entry;
    char summary[EOLITE_DIAG_TEXT];
    struct timeval diag_start;
    struct timeval diag_mark;
    int minix = 0;
    int hd = 0;
    int usb = 0;
    int mounted = 0;
    int failed = 0;
    int by_request = 0;   /* unidades HD que so' serao sondadas ao clique */
    int total = 0;
    int blocks = 0;
    int dirs = 0;
    int census = 0;
    int parent_count;
    int pass;
    int index;

    gettimeofday(&diag_start, NULL);
    diag_mark = diag_start;
    alarm(EOLITE_DIAG_SECONDS);
    file = fopen(EOLITE_DIAG_PATH, "w");
    if (file == NULL)
        _exit(1);
    /*
     * Discos ATA/AHCI (`cNdM`) e pendrives (`usb_diskN`): a varredura de /dev
     * corre aqui, no filho. Um `access()`/`opendir()` a um no de
     * dispositivo e IPC para o devman e, com o devman ocupado (a publicar ou a
     * limpar o `usb_storage` no varrimento HDC do rc), prende. No processo do
     * desktop isto era FATAL: o Eolita so abre a entrada (/dev/kbdmux,
     * /dev/mousemux) DEPOIS do scan de fontes, pelo que uma chamada presa aqui
     * deixava o GiroTron sem teclado e sem rato -- e com o relogio parado,
     * porque o ciclo principal nunca chegava a correr. O que se descobrir aqui
     * e anunciado ao pai em linhas `src|` (escritas e sincronizadas de
     * imediato), e o pai limita-se a juntar as fontes: nunca abre um no.
     */
    parent_count = eolite_source_count;
    /* O pendrive primeiro: a lista tem teto (EOLITE_SOURCES_MAX) e os discos
     * ATA/AHCI, mesmo os que nao tem driver, gastam uma entrada por particao.
     * Era esta a ordem que fazia a sonda contar "0 USB" com o pendrive
     * publicado (ensaio nsB, 2026-12-12). */
    eolite_scan_block_nodes();
    {
        struct timeval agora;

        gettimeofday(&agora, NULL);
        desktop_boot_log("diag: scan /dev (discos) %d ms, fontes=%d",
            (int)eolite_diag_ms(&diag_mark, &agora), eolite_source_count);
        diag_mark = agora;
    }
    /* §45 (2026-12-12): o contentor de Unidades so' recebe particoes HD
     * REAIS, que montam em FAT/NTFS. Antes, toda a node `cNdMpK` de /dev
     * entrava no Goto -- incluindo discos que nao existem (c0d1, c0d2...) e
     * particoes sem driver, que diziam OPEN=ENXIO(6) e nao abriam nada.
     * Quem prova e' esta sonda, aqui no filho: so' se anuncia `src|` de HD
     * depois de eolite_diag_probe() montar (mais abaixo). O USB continua a
     * entrar ja' aqui, sem abrir (politica §40: ler so' a pedido do
     * utilizador, para nao prender o VFS no arranque). */
    for (index = parent_count; index < eolite_source_count; index++) {
        if (strncmp(eolite_sources[index].device, "/dev/usb_disk", 13) != 0)
            continue;
        fprintf(file, "src|%s|%s%c", eolite_sources[index].label,
            eolite_sources[index].device, 10);
    }
    fflush(file);
    for (index = 0; index < eolite_source_count; index++) {
        const eolite_source_t *source = &eolite_sources[index];

        kinds[index][0] = '\0';
        memset(&probes[index], 0, sizeof(probes[index]));
        if (source->backend == EOLITE_BACKEND_MINIX) {
            minix++;
            continue;
        }
        eolite_diag_kind(source->device, kinds[index], sizeof(kinds[index]));
        if (strncmp(source->device, "/dev/usb_disk", 13) == 0) {
            /*
             * POLITICA 2026-12-12 (§40, opcao 4 escolhida pelo operador): a
             * sonda NAO abre o disco USB. Nesta emulacao OHCI cada operacao ao
             * pendrive leva ~50 s e o VFS do MINIX e' um servidor unico:
             * sondar as particoes a cada ronda punha o ciclo do desktop a ~0,5
             * iteracoes por segundo e o relogio da barra atrasado (medido no
             * ensaio nsB: TICK50=352 em 200 s de bancada). A fonte entra na
             * mesma no Goto e a leitura acontece quando o utilizador a abre.
             */
            usb++;
            probes[index].open_error = EOLITE_PROBE_ON_DEMAND;
            continue;
        }
        /*
         * SONDA A PEDIDO (2026-12-20): sem `eolite_diag_full` (F5) e sem ser a
         * unidade em que o utilizador clicou (`eolite_diag_target`), a particao
         * NAO e' aberta nem montada -- apenas se anuncia o nome para a unidade
         * aparecer no Goto. E' aqui que estava a lentidao "quando a interface
         * toca no HD": cada `eolite_diag_probe` abre o dispositivo, monta
         * FAT/NTFS e le o espaco livre (`volume_info`) -- I/O de disco com o
         * VFS (servidor unico) ocupado.
         */
        if (!eolite_diag_full &&
            (eolite_diag_target[0] == '\0' ||
             strcmp(source->device, eolite_diag_target) != 0)) {
            hd++;
            by_request++;
            probes[index].open_error = EOLITE_PROBE_ON_DEMAND;
            if (index >= parent_count) {
                fprintf(file, "src|%s|%s%c", source->label,
                    source->device, 10);
                fflush(file);
            }
            continue;
        }
        eolite_diag_probe(source->device, &probes[index]);
        {
            struct timeval agora;

            gettimeofday(&agora, NULL);
            desktop_boot_log("diag: sonda %s %d ms (monta=%d open=%d)",
                source->device, (int)eolite_diag_ms(&diag_mark, &agora),
                probes[index].mounted, probes[index].open_error);
            diag_mark = agora;
        }
        hd++;
        if (probes[index].mounted) {
            mounted++;
            /* §45: so' as particoes HD que montam (FAT/NTFS) entram no
             * contentor de Unidades -- ver comentario junto a parent_count.
             * O pai acrescenta-as ao Goto; as que falharam ficam so' na
             * linha `dev|` do diagnostico, nunca como unidade clicavel. */
            if (index >= parent_count)
                fprintf(file, "src|%s|%s%c", source->label,
                    source->device, 10);
        } else
            failed++;
        fflush(file);
    }
    /*
     * Primeiro as que MONTAM, depois as que falham: a linha "VOLUMES:" mostra
     * so as tres primeiras, e assim sao as boas.
     */
    for (pass = 0; pass < 2; pass++) {
        for (index = 0; index < eolite_source_count; index++) {
            const eolite_source_t *source = &eolite_sources[index];

            if (source->backend == EOLITE_BACKEND_MINIX)
                continue;
            if ((probes[index].mounted ? 0 : 1) != pass)
                continue;
            eolite_diag_write_source(file, source, kinds[index],
                &probes[index]);
        }
    }
    /*
     * O resumo sai ANTES do recenseamento de /dev: se o `opendir`/`stat` de um
     * ponto de montagem prender, o alarm mata o filho e o que ja esta escrito
     * (fontes e resumo) chega para o ecra.
     */
    snprintf(summary, sizeof(summary),
        "%d fontes: %d MINIX, %d HD, %d USB | %d montam, %d sem FAT/NTFS, "
        "%d a pedido (clique/F5)",
        eolite_source_count, minix, hd, usb, mounted, failed, by_request);
    fprintf(file, "sum|%s\n", summary);
    fflush(file);
    /* /dev: quantos nos ha e de que tipo (diz se o MAKEDEV os criou). */
    directory = opendir("/dev");
    if (directory != NULL) {
        char usb_names[EOLITE_DIAG_TEXT];
        size_t used = 0;
        int usb_seen = 0;
        int audio_seen = 0;
        int mixer_seen = 0;

        usb_names[0] = '\0';
        census = 1;
        while ((entry = readdir(directory)) != NULL) {
            if (entry->d_name[0] == '.')
                continue;
            total++;
            /*
             * `/dev/audio`: o painel do som pergunta por ele no arranque, a
             * cada 10 s e a cada 200 ms (som de abertura). O `access()` a um no
             * de dispositivo e IPC para o devman e o ciclo principal nao pode
             * faze-lo -- o que aqui se ve e anunciado como `censo|audio:`.
             */
            if (strcmp(entry->d_name, "audio") == 0)
                audio_seen = 1;
            if (strcmp(entry->d_name, "mixer") == 0)
                mixer_seen = 1;
            /*
             * Nomes dos pendrives: o devmand da-lhes a instancia dele
             * (usb_disk2, usb_disk6, ...). Ao escrever os que existem, a
             * pagina inicial diz se o problema e a descoberta do Eolita ou a
             * falta do no (o script `block` do devmand).
             */
            if (strncmp(entry->d_name, "usb_disk", 8) == 0 &&
                    usb_seen < 6) {
                int written = snprintf(usb_names + used,
                    sizeof(usb_names) - used, "%s%s", used != 0 ? " " : "",
                    entry->d_name);

                if (written > 0 && (size_t)written < sizeof(usb_names) - used)
                    used += (size_t)written;
                usb_seen++;
            }
            /*
             * 2026-12-18: SEM `stat()` por entrada. /dev tem 551 nos e cada
             * `stat()` e' uma volta ao VFS/devman: eram 551 idas por sonda
             * (medido com o rasto `diag: censo /dev`: 100-416 ms, mais do que
             * a sonda toda aos discos) para um numero que sai do proprio nome.
             * Os nos de bloco deste sistema sao `cNdM`, `cNdMpK`, `cNdMpKsJ` e
             * `usb_disk*` (ver eolite_diag_dev_is_block).
             */
            if (eolite_diag_dev_is_block(entry->d_name))
                blocks++;
        }
        closedir(directory);
        if (usb_seen > 0)
            fprintf(file, "censo|/dev pendrive: %s%c", usb_names, 10);
        else
            fprintf(file, "censo|/dev pendrive: nenhum no usb_disk*%c", 10);
        fprintf(file, "censo|audio: %s mixer: %s%c",
            audio_seen ? "presente" : "ausente",
            mixer_seen ? "presente" : "ausente", 10);
        fflush(file);
    }
    if (census)
        fprintf(file, "censo|/dev: %d nos, %d blk, %d dir\n", total, blocks,
            dirs);
    else
        fprintf(file, "censo|/dev nao foi possivel listar\n");
    {
        struct timeval agora;

        gettimeofday(&agora, NULL);
        desktop_boot_log("diag: censo /dev %d ms (nos=%d blk=%d)",
            (int)eolite_diag_ms(&diag_mark, &agora), total, blocks);
        desktop_boot_log("diag: total %d ms",
            (int)eolite_diag_ms(&diag_start, &agora));
    }
    /* Quantos volumes montaram: o pai usa-o para decidir se repete a sonda. */
    fprintf(file, "montam|%d\n", mounted);
    fprintf(file, "fim\n");
    fflush(file);
    fclose(file);
    _exit(0);
}

/* Lanca a sonda (uma so de cada vez). */
static void eolite_diag_start(void)
{
    pid_t child;

    if (eolite_diag_pid > 0)
        return;
    child = fork();
    if (child == 0) {
        eolite_diag_child();
        _exit(0);
    }
    if (child < 0)
        return;
    eolite_diag_pid = child;
    eolite_diag_started = time(NULL);
    eolite_diag_state = EOLITE_DIAG_RUNNING;
    eolite_diag_attempts++;
}

/*
 * Sonda UMA unidade a pedido do utilizador (clique com o botao esquerdo na
 * lista de Unidades do Eolita). E' a unica forma de a particao ser aberta,
 * montada e medida (espaco livre) -- no arranque e nas rondas de fundo nada
 * disso acontece (ver eolite_diag_full/eolite_diag_target).
 *
 * Se o filho anterior ainda estiver a correr (o recenseamento de nomes, que
 * dura ~16 ms), o pedido fica em espera e e' servido no fim (eolite_diag_poll).
 */
static void eolite_diag_request(const char *device)
{
    if (device == NULL || device[0] == '\0')
        return;
    snprintf(eolite_diag_target, sizeof(eolite_diag_target), "%s", device);
    eolite_diag_full = 0;
    /* O pedido do utilizador nao conta como ronda automatica. */
    eolite_diag_attempts = 0;
    if (eolite_diag_pid > 0) {
        eolite_diag_pending = 1;
        return;
    }
    desktop_boot_log("Eolita: sonda a pedido de %s", device);
    eolite_diag_start();
    dirty = 1;
}

/*
 * Recolhe o relatorio no ciclo principal: aqui so ha `waitpid` e a leitura do
 * ficheiro de texto (eolite_verify_volumes). Nenhum dispositivo e aberto no
 * processo do desktop.
 */
static void eolite_diag_poll(void)
{
    int status;
    time_t now;

    if (eolite_diag_pid <= 0) {
        /*
         * Sem sonda a correr: se a ultima nao viu nenhum volume a montar e
         * ainda ha tentativas, volta a medir (os drivers do disco podem ter
         * ficado prontos depois da primeira medicao).
         */
        if (eolite_diag_next != (time_t)0) {
            now = time(NULL);
            if (now != (time_t)-1 && now >= eolite_diag_next) {
                eolite_diag_next = (time_t)0;
                /*
                 * A nova tentativa volta a varrer /dev e a medir -- tudo dentro
                 * do filho (eolite_diag_child), que tambem anuncia os pendrives
                 * que entretanto apareceram. Nada de I/O de dispositivos no
                 * processo do desktop.
                 */
                eolite_diag_start();
                dirty = 1;
            }
        }
        return;
    }
    if (waitpid(eolite_diag_pid, &status, WNOHANG) != eolite_diag_pid) {
        now = time(NULL);

        /* O filho tem alarm; isto e so a rede de seguranca do pid. */
        if (now != (time_t)-1 && eolite_diag_started != (time_t)0 &&
            now - eolite_diag_started > (time_t)EOLITE_DIAG_SECONDS + 5) {
            kill(eolite_diag_pid, SIGKILL);
            (void)waitpid(eolite_diag_pid, &status, 0);
            eolite_diag_pid = 0;
            eolite_diag_state = EOLITE_DIAG_PARTIAL;
            eolite_diag_full = 0;
            eolite_diag_target[0] = '\0';
            eolite_diag_pending = 0;
            eolite_verify_volumes();
            dirty = 1;
        }
        return;
    }
    eolite_diag_pid = 0;
    eolite_diag_state = EOLITE_DIAG_DONE;
    eolite_verify_volumes();
    /*
     * O rc.local cria /desktop/sons (e os atalhos copiados) DEPOIS de a
     * interface aparecer. A sonda termina nessa altura: este e' o momento
     * natural para refazer a lista de icones UMA vez, sem esperar pelo rescan
     * de seguranca do ciclo (que e' de 10 em 10 s para nao pesar no VFS).
     */
    desktop_icons_rescan();
    eolite_diag_scan_usb = 0;  /* proximas tentativas automaticas nao varrem USB */
    /*
     * Fim da sonda pedida (clique/F5): o pedido e' de uma so' vez. Se ficou um
     * clique a espera (o utilizador clicou noutra unidade enquanto o filho
     * corria), e' agora que ele e' servido.
     */
    eolite_diag_full = 0;
    eolite_diag_target[0] = '\0';
    if (eolite_diag_pending) {
        eolite_diag_pending = 0;
        eolite_diag_start();
        dirty = 1;
        return;
    }
    now = time(NULL);
    if (eolite_diag_mounted == 0 &&
            eolite_diag_attempts < EOLITE_DIAG_RETRIES && now != (time_t)-1)
        eolite_diag_next = now + (time_t)EOLITE_DIAG_RETRY;
    dirty = 1;
}

/* Deteta as unidades: RAM-disk (MINIX) e particoes FAT de HD/USB. */
/* ------------------------------ Operacoes -------------------------------- */

/* ------------------------------- Desenho --------------------------------- */

#define EOLITE_TOOLBAR_Y 8
#define EOLITE_PANEL_W 148
#define EOLITE_LIST_X (EOLITE_PANEL_W + 20)
#define EOLITE_GOTO_Y 44
/*
 * Contentor de ficheiros A DIREITA do contentor de Unidades (2026-12-17): era
 * desenhado POR BAIXO do painel "Goto" (EOLITE_LIST_Y = EOLITE_ACTION_Y + 84) e
 * a janela ficava com o Goto em cima e a lista em baixo. Agora os dois
 * contentores partilham o topo e cada um estica-se ate' ao fundo.
 */
#define EOLITE_LIST_Y EOLITE_GOTO_Y
/* Espaco reservado no fundo da coluna esquerda: teclas (3 linhas) e a linha de
 * estado da janela (EOLITE_LEFT_FOOT + 22). */
#define EOLITE_LEFT_FOOT 58
/*
 * Folga entre o fim do contentor de unidades e a primeira linha das teclas
 * informativas do fundo (2026-12-18): o contentor ocupava toda a altura
 * disponivel e a moldura (e a ultima unidade) passavam por cima dos textos
 * "F2/F6/F7...", "G vai para...". Subtrai-se esta folga ao calculo das linhas
 * para o contentor de disco acabar ACIMA das teclas.
 */
#define EOLITE_HINTS_GAP 40
/*
 * Descida do topo dos dois contentores, em percentagem da altura da janela
 * (2026-12-18). O campo de pesquisa (caixa entre toolbar_y+22 e toolbar_y+36)
 * e o rotulo "Buscar" ficavam por cima do titulo "File/Type/Size" e da
 * primeira unidade, que comecavam em TITLE_HEIGHT + EOLITE_GOTO_Y (44). Os
 * contentores descem 5% da altura da janela: em 1024x768 sao 30 px e o campo
 * de pesquisa (e a caixa branca) deixam de tocar nos titulos.
 */
#define EOLITE_TOP_DROP_PCT 5

/* Topo dos contentores, relativo ao interior da janela (abaixo do titulo). */
static int eolite_goto_top(const struct app_window *window)
{
    return EOLITE_GOTO_Y + window->height * EOLITE_TOP_DROP_PCT / 100;
}

/* Linhas de unidades que caibem no painel esquerdo. */
static int eolite_goto_rows(const struct app_window *window)
{
    int rows = (window->height - TITLE_HEIGHT - eolite_goto_top(window) -
        EOLITE_LEFT_FOOT - EOLITE_HINTS_GAP) / 13;

    if (rows < 1)
        rows = 1;
    if (rows > EOLITE_SOURCES_MAX)
        rows = EOLITE_SOURCES_MAX;
    return rows;
}

/*
 * Linha (relativa ao interior da janela) onde ACABA a moldura do contentor de
 * unidades: goto_top - 5 (a moldura sobe 5 px) + linhas * 13 + 16 (a moldura
 * desce 16 px abaixo da ultima linha). O contentor de ficheiros usa esta mesma
 * linha de fim, pelo que os dois contentores tem o MESMO comprimento vertical e
 * nenhum deles chega aos textos de teclas do fundo.
 */
static int eolite_sources_bottom(const struct app_window *window)
{
    return eolite_goto_top(window) - 5 + eolite_goto_rows(window) * 13 + 16;
}

/* Linhas de ficheiros que caibem na lista (coluna direita). */
static int eolite_list_rows(const struct app_window *window)
{
    int rows = (eolite_sources_bottom(window) -
        (eolite_goto_top(window) + 14)) / 15;

    if (rows < 1)
        rows = 1;
    if (rows > EOLITE_MAX_ITEMS)
        rows = EOLITE_MAX_ITEMS;
    return rows;
}

/*
 * --------------------- Previa de texto: linhas e rolagem -----------------
 *
 * O visor de texto do Eolita (modo PREVIEW) mostra uma janela de linhas do
 * ficheiro. Para o texto nao passar a moldura do contentor e para se poder
 * ler o ficheiro todo, as linhas visiveis contam-se a partir do fundo do
 * contentor (eolite_sources_bottom) e o estado guarda a primeira linha
 * visivel (eolite_text_row): setas sobem/descem uma linha, PgUp/PgDn um ecra.
 */
#define EOLITE_TEXT_LINE_MAX 128

/* Linhas visiveis na previa de texto (as mesmas que o desenho usa). */
static int eolite_preview_rows(const struct app_window *window)
{
    /* Topo do texto = goto_top + 16; fundo = sources_bottom - 6 (moldura). */
    int rows = (eolite_sources_bottom(window) - 22 -
        eolite_goto_top(window)) / 13;

    if (rows < 1)
        rows = 1;
    return rows;
}

/* Numero de linhas do texto em previa (uma por '\n', mais a ultima). */
static int eolite_text_line_count(const struct app_window *window)
{
    int lines = 1;
    int i;

    for (i = 0; i < window->eolite_text_length; i++)
        if (window->eolite_text[i] == '\n')
            lines++;
    return lines;
}

/* Indice no buffer da primeira posicao da linha `row` (0 = inicio). */
static size_t eolite_text_line_start(const struct app_window *window,
    int row)
{
    size_t index = 0;
    int line = 0;

    while (index < (size_t)window->eolite_text_length && line < row) {
        if (window->eolite_text[index] == '\n')
            line++;
        index++;
    }
    return index;
}

/* Muda a primeira linha visivel da previa, com limites (0 .. total-ecra). */
static void eolite_text_scroll(struct app_window *window, int delta)
{
    int total = eolite_text_line_count(window);
    int max_row = total - eolite_preview_rows(window);

    if (max_row < 0)
        max_row = 0;
    window->eolite_text_row += delta;
    if (window->eolite_text_row < 0)
        window->eolite_text_row = 0;
    if (window->eolite_text_row > max_row)
        window->eolite_text_row = max_row;
}

/*
 * Desenha a imagem em cache (eolite_image_pixels) ajustada a' caixa
 * (left, top, width, height), mantendo a proporcao e centrada. Escreve
 * directamente em `pixels` (o flush diferencial compara esta memoria com o
 * ultimo ecra enviado, por isso o blit e' apanhado sem dirty extra).
 */
static void eolite_draw_image(int left, int top, int width, int height,
    const char *message)
{
    int image_w = eolite_image_width;
    int image_h = eolite_image_height;
    int draw_w;
    int draw_h;
    int origin_x;
    int origin_y;
    int dy;

    if (eolite_image_pixels == NULL || image_w <= 0 || image_h <= 0 ||
        width < 4 || height < 4) {
        draw_text_raw(left, top + 4, message != NULL ? message :
            "imagem indisponivel", rgb(185, 28, 28), 1);
        return;
    }
    draw_w = width;
    draw_h = height;
    if ((long long)image_w * draw_h > (long long)image_h * draw_w)
        draw_h = (int)((long long)image_h * draw_w / image_w);
    else
        draw_w = (int)((long long)image_w * draw_h / image_h);
    if (draw_w < 1)
        draw_w = 1;
    if (draw_h < 1)
        draw_h = 1;
    origin_x = left + (width - draw_w) / 2;
    origin_y = top + (height - draw_h) / 2;
    for (dy = 0; dy < draw_h; dy++) {
        int sy = (int)((long long)dy * image_h / draw_h);
        const uint32_t *source = eolite_image_pixels +
            (size_t)sy * (size_t)image_w;
        uint32_t *row;
        int dx;

        if (origin_y + dy < 0 || origin_y + dy >= (int)screen_height)
            continue;
        row = (uint32_t *)((uint8_t *)pixels +
            (size_t)(origin_y + dy) * stride);
        for (dx = 0; dx < draw_w; dx++) {
            int px = origin_x + dx;
            int sx = (int)((long long)dx * image_w / draw_w);

            if (px < 0 || px >= (int)screen_width)
                continue;
            row[px] = source[sx];
        }
    }
}

/*
 * Barra de ferramentas do Eolita. Os botoes levam a PALAVRA INTEIRA (eram
 * prefixos de duas letras: "CT", "CP", "CL", "NP", "VR", "CR", "IR"). O desenho
 * e o teste do clique saem da MESMA tabela -- antes as zonas de clique estavam
 * escritas a mao em eolite_click e uma mudanca de rotulo partia o rato.
 */
enum eolite_tbtn {
    EOLITE_TBTN_BACK, EOLITE_TBTN_FORWARD, EOLITE_TBTN_UP,
    EOLITE_TBTN_CUT, EOLITE_TBTN_COPY, EOLITE_TBTN_PASTE,
    EOLITE_TBTN_MKDIR, EOLITE_TBTN_VIEW, EOLITE_TBTN_FIX,
    EOLITE_TBTN_WALLPAPER, EOLITE_TBTN_NAME
};

typedef struct {
    int x;              /* relativo ao canto superior esquerdo da janela */
    int width;
    int action;
} eolite_tbtn_t;

/* 8 botoes da esquerda + CORRIGIR + NOMEAR + FUNDO (imagem aberta no visor). */
#define EOLITE_TBTN_MAX 11

static const char *eolite_tbtn_label(int action)
{
    switch (action) {
    case EOLITE_TBTN_CUT:   return "CORTAR";
    case EOLITE_TBTN_COPY:  return "COPIAR";
    case EOLITE_TBTN_PASTE: return "COLAR";
    case EOLITE_TBTN_MKDIR: return "PASTA";
    case EOLITE_TBTN_VIEW:  return "VER";
    case EOLITE_TBTN_FIX:   return "CORRIGIR";
    case EOLITE_TBTN_WALLPAPER: return "FUNDO";
    case EOLITE_TBTN_NAME:  return "NOMEAR";
    default:                return "";
    }
}

static uint32_t eolite_tbtn_color(int action)
{
    switch (action) {
    case EOLITE_TBTN_UP:    return rgb(30, 64, 175);
    case EOLITE_TBTN_CUT:   return rgb(124, 58, 237);
    case EOLITE_TBTN_COPY:  return rgb(37, 99, 235);
    case EOLITE_TBTN_PASTE: return rgb(22, 163, 74);
    case EOLITE_TBTN_MKDIR: return rgb(217, 119, 6);
    case EOLITE_TBTN_FIX:   return rgb(190, 18, 60);
    case EOLITE_TBTN_WALLPAPER: return rgb(13, 148, 136);
    case EOLITE_TBTN_NAME:  return rgb(22, 163, 74);
    default:                return rgb(71, 85, 105);
    }
}

/*
 * Preenche a tabela de botoes: esquerda, os tres icones de navegacao e as
 * palavras; direita, CORRIGIR e NOMEAR encostados a margem. Devolve o numero.
 */
static int eolite_toolbar_buttons(const struct app_window *window,
    eolite_tbtn_t *out, int max)
{
    static const struct { const char *label; int action; int width; } spec[] = {
        { "",       EOLITE_TBTN_BACK,    30 },
        { "",       EOLITE_TBTN_FORWARD, 30 },
        { "",       EOLITE_TBTN_UP,      30 },
        { "CORTAR", EOLITE_TBTN_CUT,     0 },
        { "COPIAR", EOLITE_TBTN_COPY,    0 },
        { "COLAR",  EOLITE_TBTN_PASTE,   0 },
        { "PASTA",  EOLITE_TBTN_MKDIR,   0 },
        { "VER",    EOLITE_TBTN_VIEW,    0 }
    };
    int count = 0;
    int x = 14;
    int right;
    int i;

    for (i = 0; i < (int)(sizeof(spec) / sizeof(spec[0])); i++) {
        int width = spec[i].width;

        if (count >= max)
            return count;
        if (width == 0)
            width = (int)strlen(spec[i].label) * 12 + 12;
        out[count].x = x;
        out[count].width = width;
        out[count].action = spec[i].action;
        count++;
        x += width + 4;
    }
    /* Direita: CORRIGIR (scandisk da unidade aberta) e NOMEAR (renomear o
     * que esta' escolhido). So' entram se houver espaco a direita. */
    right = window->width - 14;
    {
        int fix_width = (int)strlen(eolite_tbtn_label(EOLITE_TBTN_FIX)) *
            12 + 12;
        int name_width = (int)strlen(eolite_tbtn_label(EOLITE_TBTN_NAME)) *
            12 + 12;
        int start = right - fix_width - 4 - name_width;

        if (count + 2 <= max && start > x) {
            out[count].x = start;
            out[count].width = fix_width;
            out[count].action = EOLITE_TBTN_FIX;
            count++;
            out[count].x = right - name_width;
            out[count].width = name_width;
            out[count].action = EOLITE_TBTN_NAME;
            count++;
            /*
             * FUNDO: fixa a imagem aberta no visor como fundo do ambiente de
             * trabalho (esticada a todo o ecra). So' existe com uma imagem
             * aberta (eolite_image_view) e fica a' esquerda de CORRIGIR.
             */
            if (window->eolite_image_view && count < max) {
                int fundo_width = (int)strlen(
                    eolite_tbtn_label(EOLITE_TBTN_WALLPAPER)) * 12 + 12;
                int fundo_x = start - 4 - fundo_width;

                if (fundo_x > x) {
                    out[count].x = fundo_x;
                    out[count].width = fundo_width;
                    out[count].action = EOLITE_TBTN_WALLPAPER;
                    count++;
                }
            }
        }
    }
    return count;
}

static void eolite_draw(struct app_window *window, int slot)
{
    int x = window->x + 14;
    int toolbar_y = window->y + TITLE_HEIGHT + EOLITE_TOOLBAR_Y;
    int list_x = window->x + EOLITE_LIST_X;
    int goto_y = window->y + TITLE_HEIGHT + eolite_goto_top(window);
    int list_y = goto_y;
    int rows = eolite_goto_rows(window);
    eolite_tbtn_t buttons[EOLITE_TBTN_MAX];
    int button_count = eolite_toolbar_buttons(window, buttons,
        EOLITE_TBTN_MAX);
    int row;
    int button;
    char line[EOLITE_PATH_MAX + 24];
    char size_text[16];

    /*
     * Botoes do topo com a palavra inteira (2026-12-17): eram prefixos de duas
     * letras ("CT", "CP", "CL", "NP", "VR", "CR", "IR"). As posicoes saem da
     * tabela de eolite_toolbar_buttons(), a mesma que o rato usa no clique.
     */
    for (button = 0; button < button_count; button++) {
        int action = buttons[button].action;
        int bx = window->x + buttons[button].x;
        int icon_x = bx + (buttons[button].width - EOLITE_ICON_DIM) / 2;

        draw_button(bx, toolbar_y, buttons[button].width, 20,
            eolite_tbtn_label(action), eolite_tbtn_color(action));
        if (action == EOLITE_TBTN_BACK)
            eolite_draw_icon(icon_x, toolbar_y + 4, EOLITE_ICON_BACK);
        else if (action == EOLITE_TBTN_FORWARD)
            eolite_draw_icon(icon_x, toolbar_y + 4, EOLITE_ICON_FORWARD);
        else if (action == EOLITE_TBTN_UP)
            eolite_draw_icon(icon_x, toolbar_y + 4, EOLITE_ICON_UP);
    }
    draw_text_raw(x, toolbar_y + 26, "Buscar", rgb(37, 99, 235), 1);
    if (window->eolite_mode == EOLITE_MODE_NAME)
        snprintf(line, sizeof(line), "%s_", window->eolite_input);
    else
        snprintf(line, sizeof(line), "%s", window->eolite_dir);
    /*
     * Campo de pesquisa (a direita do rotulo "Buscar", acima da lista de
     * ficheiros): tem uma borda que MUDA DE COR quando o campo recebe o foco
     * -- a tecla 'g' (ou 'o') chama eolite_begin_name(window, 4, "") e poe o
     * modo em EOLITE_MODE_NAME. Em repouso a borda e' cinza (a mesma cor do
     * painel das unidades sem foco, ver draw_focus_outline mais abaixo).
     * O fundo branco fica por baixo do texto do caminho/pesquisa.
     */
    {
        int field_x = list_x - 5;
        int field_y = toolbar_y + 22;
        int field_w = window->x + window->width - 10 - field_x;
        uint32_t field_edge = window->eolite_mode == EOLITE_MODE_NAME ?
            rgb(37, 99, 235) : rgb(203, 213, 225);

        if (field_w < 40)
            field_w = 40;
        fill_rect(field_x + 1, field_y + 1, field_w - 2, 12,
            rgb(255, 255, 255));
        fill_rect(field_x + 1, field_y, field_w - 2, 1, field_edge);
        fill_rect(field_x + 1, field_y + 13, field_w - 2, 1, field_edge);
        fill_rect(field_x, field_y + 1, 1, 12, field_edge);
        fill_rect(field_x + field_w - 1, field_y + 1, 1, 12, field_edge);
    }
    draw_text_raw(list_x, toolbar_y + 26, line, rgb(15, 23, 42), 1);

    draw_text_raw(x, goto_y, "Unidades:", rgb(37, 99, 235), 1);
    draw_button(x + 84, goto_y - 3, 24, 14, "UP",
        window->eolite_source_scroll > 0 ? rgb(71, 85, 105) :
            rgb(148, 163, 184));
    draw_button(x + 110, goto_y - 3, 24, 14, "DN",
        window->eolite_source_scroll + rows < eolite_source_count ?
            rgb(71, 85, 105) : rgb(148, 163, 184));
    for (row = 0; row < rows; row++) {
        int index = window->eolite_source_scroll + row;
        int item_y = goto_y + 14 + row * 13;

        if (index >= eolite_source_count)
            break;
        if (index == window->eolite_source)
            fill_rect(x - 2, item_y - 1, EOLITE_PANEL_W, 12,
                rgb(219, 234, 254));
        eolite_draw_icon(x, item_y - 2,
            eolite_icon_for_source(&eolite_sources[index]));
        draw_text_raw(x + 17, item_y, eolite_sources[index].label,
            rgb(15, 23, 42), 1);
    }
    /* Moldura do painel com o foco do teclado: azul nas unidades, cinza na
     * lista (TAB troca, ver eolite_key). */
    draw_focus_outline(x - 4, goto_y - 5, EOLITE_PANEL_W + 4,
        rows * 13 + 16,
        window->eolite_focus == EOLITE_FOCUS_SOURCES ? rgb(37, 99, 235) :
            rgb(203, 213, 225));
    /*
     * O contentor de ficheiros tem a MESMA altura do contentor de unidades
     * (2026-12-18): a moldura comeca no mesmo y e acaba na mesma linha
     * (eolite_sources_bottom), pelo que os dois "comprimentos" batem e nenhum
     * desce ate' aos textos de teclas do fundo. A cor segue o foco do teclado.
     */
    draw_focus_outline(list_x - 4, goto_y - 5,
        window->x + window->width - 10 - (list_x - 4),
        eolite_sources_bottom(window) - (eolite_goto_top(window) - 5),
        window->eolite_focus == EOLITE_FOCUS_LIST ? rgb(37, 99, 235) :
            rgb(203, 213, 225));
    /*
     * Teclas no fundo da COLUNA ESQUERDA (o contentor de ficheiros esta' a
     * direita): linhas curtas, para nao invadirem a lista.
     */
    {
        int hint_y = window->y + window->height - EOLITE_LEFT_FOOT - 22;

        draw_text_raw(x, hint_y, "F2/F6/F7 renomear/pasta/novo", 
            rgb(51, 65, 85), 1);
        draw_text_raw(x, hint_y + 12, "Del apagar  F8 NTFS  F9-F11 copiar",
            rgb(51, 65, 85), 1);
        draw_text_raw(x, hint_y + 24, "F3 ver (setas/PgUp)  F4 editar",
            rgb(51, 65, 85), 1);
        draw_text_raw(x, hint_y + 36, "TAB foco  G vai para  ENTER monta",
            rgb(51, 65, 85), 1);
    }

    if (window->eolite_mode == EOLITE_MODE_PREVIEW ||
        window->eolite_mode == EOLITE_MODE_EDIT) {
        /*
         * O texto fica DENTRO da moldura do contentor (2026-12-19). Antes o
         * ciclo desenhava eolite_list_rows() + 6 linhas a partir de list_y+16 e
         * o fim do ficheiro saia por baixo da moldura e do fundo da janela.
         * Agora as linhas visiveis saem do espaco que existe entre o topo do
         * texto e a linha de fundo do contentor, e no modo PREVIEW as setas
         * sobem/descem uma linha e o PgUp/PgDn um ecra (para ver o ficheiro
         * todo).
         */
        int text_top = list_y + 16;
        int text_bottom = window->y + TITLE_HEIGHT +
            eolite_sources_bottom(window) - 6;
        int rows_visible = (text_bottom - text_top) / 13;
        /* -16: 10 px de margem da janela + 6 px para o texto/imagem nao tocar
         * na linha direita da moldura do contentor. */
        int text_cols = (window->x + window->width - 16 - list_x) / 6;

        if (rows_visible < 1)
            rows_visible = 1;
        if (text_cols < 8)
            text_cols = 8;
        if (window->eolite_image_view) {
            int left = list_x;
            int width = window->x + window->width - 16 - left;

            draw_text_raw(list_x, list_y, "IMAGEM (F3 volta a lista)",
                rgb(37, 99, 235), 1);
            eolite_draw_image(left, text_top, width,
                text_bottom - text_top, window->eolite_message);
            draw_text_raw(x, window->y + window->height - 22,
                window->eolite_message, rgb(71, 85, 105), 1);
            return;
        }
        {
            int total = eolite_text_line_count(window);
            int first = window->eolite_text_row;
            size_t index;
            int text_row = 0;
            char counter[64];
            char visible[EOLITE_TEXT_LINE_MAX];

            if (first < 0)
                first = 0;
            if (first > total - 1)
                first = total - 1;
            index = eolite_text_line_start(window, first);
            draw_text_raw(list_x, list_y,
                window->eolite_mode == EOLITE_MODE_EDIT ?
                    "EDITAR (F4 grava)" : "PREVIEW (F3 volta, F4 edita)",
                rgb(37, 99, 235), 1);
            snprintf(counter, sizeof(counter), "linha %d de %d  (setas/PgUp)",
                first + 1, total);
            draw_text_raw(list_x + 200, list_y, counter,
                rgb(71, 85, 105), 1);
            while (text_row < rows_visible) {
                size_t used = 0;
                int limit = text_cols - 1;

                if (limit > (int)sizeof(visible) - 1)
                    limit = (int)sizeof(visible) - 1;
                while (window->eolite_text[index] != '\0' &&
                    window->eolite_text[index] != '\n' &&
                    (int)used < limit)
                    visible[used++] = window->eolite_text[index++];
                visible[used] = '\0';
                if (window->eolite_text[index] == '\n')
                    index++;
                draw_text_raw(list_x, text_top + text_row * 13, visible,
                    rgb(15, 23, 42), 1);
                text_row++;
                if (window->eolite_text[index] == '\0')
                    break;
            }
        }
        draw_text_raw(x, window->y + window->height - 22,
            window->eolite_message, rgb(71, 85, 105), 1);
        return;
    }

    draw_text_raw(list_x, list_y, "File", rgb(37, 99, 235), 1);
    draw_text_raw(list_x + 220, list_y, "Type", rgb(37, 99, 235), 1);
    draw_text_raw(list_x + 300, list_y, "Size", rgb(37, 99, 235), 1);
    for (row = 0; row < eolite_list_rows(window); row++) {
        int index = window->eolite_scroll + row;
        eolite_item_t *item;
        int item_y = list_y + 14 + row * 15;

        if (index >= window->eolite_count)
            break;
        item = &eolite_items[slot][index];
        if (index == window->eolite_selected)
            fill_rect(list_x - 2, item_y - 2,
                window->width - EOLITE_LIST_X - 20, 14, rgb(219, 234, 254));
        snprintf(line, sizeof(line), "%s", item->name);
        eolite_draw_icon(list_x, item_y - 3, eolite_icon_for_item(item));
        draw_text_raw(list_x + 16, item_y, line,
            (item->attr & GFAT_ATTR_DIRECTORY) ? rgb(30, 64, 175) :
                rgb(15, 23, 42), 1);
        draw_text_raw(list_x + 220, item_y, item->type, rgb(71, 85, 105), 1);
        eolite_size_text(item->size, size_text, sizeof(size_text));
        draw_text_raw(list_x + 300, item_y, size_text, rgb(71, 85, 105), 1);
    }
    if (window->eolite_count == 0) {
        /*
         * Quando a unidade nao abriu, a razao (a mensagem da sonda de unidade)
         * e o que interessa: a linha de estado da janela encosta ao fundo do
         * ecra e fica escondida, por isso a razao aparece aqui, na lista.
         */
        const char *empty_text = "pasta vazia ou sem acesso";

        if (!eolite_minix_backend(window) && !eolite_volume_open[slot] &&
            window->eolite_message[0] != '\0')
            empty_text = window->eolite_message;
        draw_text_raw(list_x, list_y + 14, empty_text, rgb(185, 28, 28), 1);
    }
    draw_text_raw(x, window->y + window->height - 22, window->eolite_message,
        rgb(71, 85, 105), 1);
}

static int eolite_full_path2(const char *directory, const char *name,
    char *out, size_t capacity)
{
    size_t length = strlen(directory);
    int need_slash = length > 0 && directory[length - 1] != '/';

    return snprintf(out, capacity, "%s%s%s", directory,
        need_slash ? "/" : "", name);
}

static void eolite_click(struct app_window *window, int slot, int local_x,
    int y, int content_y)
{
    int local_y = y - content_y;
    int goto_top = eolite_goto_top(window);
    eolite_item_t *item = eolite_selected_item(window, slot);

    dirty = 1;
    /*
     * Barra de ferramentas: as zonas de clique saem da MESMA tabela que o
     * desenho (eolite_toolbar_buttons) -- antes eram numeros escritos a mao e
     * os rotulos com palavra inteira deixavam o rato a bater no vizinho.
     */
    if (local_y >= EOLITE_TOOLBAR_Y && local_y <= EOLITE_TOOLBAR_Y + 20) {
        eolite_tbtn_t buttons[EOLITE_TBTN_MAX];
        int count = eolite_toolbar_buttons(window, buttons, EOLITE_TBTN_MAX);
        int index;

        for (index = 0; index < count; index++) {
            if (local_x < buttons[index].x ||
                local_x > buttons[index].x + buttons[index].width)
                continue;
            switch (buttons[index].action) {
            case EOLITE_TBTN_BACK:
                eolite_go_up(window, slot);
                break;
            case EOLITE_TBTN_FORWARD:
                window->eolite_needs_refresh = 1;
                break;
            case EOLITE_TBTN_UP:
                eolite_go_up(window, slot);
                break;
            case EOLITE_TBTN_CUT:
                if (item != NULL && strcmp(item->name, "..") != 0) {
                    window->eolite_clipboard_cut = 1;
                    eolite_copy_selected(window, item);
                }
                break;
            case EOLITE_TBTN_COPY:
                if (item != NULL && strcmp(item->name, "..") != 0) {
                    window->eolite_clipboard_cut = 0;
                    eolite_copy_selected(window, item);
                }
                break;
            case EOLITE_TBTN_PASTE:
                eolite_paste_run(window, slot);
                break;
            case EOLITE_TBTN_MKDIR:
                eolite_begin_name(window, 3, "novo.txt");
                break;
            case EOLITE_TBTN_VIEW:
                if (item != NULL && !eolite_item_is_directory(item) &&
                    eolite_read_text(window, slot, item) >= 0) {
                    snprintf(window->eolite_input,
                        sizeof(window->eolite_input), "%s", item->name);
                    window->eolite_input_length =
                        (int)strlen(window->eolite_input);
                    window->eolite_mode = EOLITE_MODE_PREVIEW;
                }
                break;
            case EOLITE_TBTN_FIX:
                /* CORRIGIR: scandisk/corrigir da unidade aberta. */
                eolite_corrigir(window, slot);
                break;
            case EOLITE_TBTN_WALLPAPER:
                /* FUNDO: fixa a imagem aberta no ambiente de trabalho,
                 * esticada a todo o ecra. */
                if (wallpaper_set_from_eolite() == 0) {
                    snprintf(window->eolite_message,
                        sizeof(window->eolite_message),
                        "%s: fixada como fundo do ambiente de trabalho",
                        window->eolite_input);
                } else {
                    snprintf(window->eolite_message,
                        sizeof(window->eolite_message),
                        "nao consegui fixar a imagem como fundo");
                }
                desktop_boot_log("eolita: %s", window->eolite_message);
                break;
            case EOLITE_TBTN_NAME:
                eolite_begin_name(window, 4, window->eolite_dir);
                break;
            default:
                break;
            }
            return;
        }
        return;
    }
    if (local_y >= goto_top - 3 &&
        local_y < goto_top + 12 &&
        local_x >= 98 && local_x < 148) {
        int rows = eolite_goto_rows(window);
        int max_scroll = eolite_source_count - rows;

        if (max_scroll < 0)
            max_scroll = 0;
        if (local_x < 122 && window->eolite_source_scroll > 0)
            window->eolite_source_scroll--;
        else if (local_x >= 124 &&
            window->eolite_source_scroll < max_scroll)
            window->eolite_source_scroll++;
        return;
    }
    /* So' as colunas do painel "Unidades" (moldura em x-4 .. x-4+PANEL_W+4,
     * ou seja local_x 10..162): SEM esta guarda de local_x qualquer clique na
     * LISTA de ficheiros (a direita) caia aqui e trocava de unidade em vez de
     * abrir/leccionar o ficheiro -- o visor de imagem e o resto da lista
     * ficavam inacessiveis ao rato (visto no ensaio S21 de 2026-12-19). */
    if (local_x >= 0 && local_x < EOLITE_LIST_X &&
        local_y >= goto_top + 14 &&
        local_y < goto_top + 14 + eolite_goto_rows(window) * 13) {
        int row = (local_y - (goto_top + 14)) / 13;
        int index = window->eolite_source_scroll + row;

        if (index >= 0 && index < eolite_source_count) {
            /*
             * Clique com o botao esquerdo numa unidade = o pedido explicito
             * para a sondar (2026-12-20): e' AQUI que a particao e' aberta,
             * montada e medida (tamanho/espaco livre). No arranque nada disso
             * acontece -- ver eolite_diag_full/eolite_diag_target.
             */
            if (eolite_sources[index].backend != EOLITE_BACKEND_MINIX)
                eolite_diag_request(eolite_sources[index].device);
            window->eolite_source = index;
            window->eolite_focus = EOLITE_FOCUS_SOURCES;
            eolite_depth[slot] = 0;
            eolite_open_source(window, slot);
            window->eolite_selected = 0;
            window->eolite_scroll = 0;
            window->eolite_needs_refresh = 1;
        }
        return;
    }
    if (local_x >= EOLITE_LIST_X && local_y >= goto_top + 14) {
        int index = window->eolite_scroll +
            (local_y - goto_top - 14) / 15;

        if (index >= 0 && index < window->eolite_count) {
            window->eolite_focus = EOLITE_FOCUS_LIST;
            file_drag_open = index == window->eolite_selected;
            window->eolite_selected = index;
            file_drag_slot = slot;
            file_drag_x = cursor_x;
            file_drag_y = cursor_y;
            file_drag_moved = 0;
            eolite_keep_selection_visible(window);
        }
    }
}

static int eolite_minix_backend(const struct app_window *window)
{
    return eolite_sources[window->eolite_source].backend ==
        EOLITE_BACKEND_MINIX;
}

/*
 * Fecha uma operacao de escrita: manda o FLUSH CACHE ao disco (e, no backend
 * MINIX, sincroniza o sistema de ficheiros). Chamar so no fim de uma operacao
 * do utilizador -- um flush por cada bloco de 4 kB tornaria a copia lentissima.
 */
static int eolite_flush_volume(const struct app_window *window, int slot)
{
    int result;

    if (window != NULL && eolite_minix_backend(window)) {
        sync();                  /* RAM-disk/VFS: nao ha FLUSH CACHE ATA aqui */
        return 0;
    }
    /*
     * FAT: fechar a transacao ANTES de mandar o FLUSH CACHE ao disco.
     * gfat_sync() grava o FSInfo (clusters livres e dica do proximo livre).
     * Sem isto o volume ficava com metadados velhos: o Windows 10, ao montar
     * o pendrive, encontrava o FSInfo a apontar para espaco ja ocupado,
     * mandava "reparar" o volume e o sonda.txt aparecia cortado/corrompido
     * depois dessa reparacao.
     */
    if (slot >= 0 && slot < MAX_WINDOWS && eolite_volume_open[slot] &&
        !eolite_ntfs_backend(slot)) {
        /* O volume fica com o bit de encerrado limpo: e o que impede o Windows
         * de correr o chkdsk (e de "reparar" o ficheiro recem-gravado). */
        result = gfat_sync(&eolite_volumes[slot]);
        if (result != 0)
            return result;
        result = eolite_flush_fd(eolite_volume_fd[slot]);
        if (result != 0)
            return result;
        result = gfat_mark_clean(&eolite_volumes[slot]);
        if (result != 0)
            return result;
    }
    if (eolite_clip_volume_open && eolite_clip_kind != EOLITE_VOLUME_NTFS) {
        result = gfat_sync(&eolite_clip_volume);
        if (result != 0)
            return result;
        result = eolite_flush_fd(eolite_clip_volume_fd);
        if (result != 0)
            return result;
        result = gfat_mark_clean(&eolite_clip_volume);
        if (result != 0)
            return result;
    }
    if (slot >= 0 && slot < MAX_WINDOWS) {
        result = eolite_flush_fd(eolite_volume_fd[slot]);
        if (result != 0)
            return result;
        if (eolite_volume_fd[slot] >= 0)
            (void)fsync(eolite_volume_fd[slot]);
    }
    result = eolite_flush_fd(eolite_clip_volume_fd);
    if (result != 0)
        return result;
    if (eolite_clip_volume_fd >= 0)
        (void)fsync(eolite_clip_volume_fd);
    return 0;
}

static int eolite_remove_item(struct app_window *window, int slot,
    const char *name)
{
    if (eolite_minix_backend(window)) {
        char full[EOLITE_PATH_MAX + EOLITE_NAME_MAX + 2];

        eolite_full_path2(window->eolite_dir, name, full, sizeof(full));
        return remove(full) == 0 ? 0 : -errno;
    }
    if (eolite_ntfs_backend(slot)) {
        gntfs_t *ntfs = &eolite_ntfs_volumes[slot];

        if (!ntfs->writable)
            return -EROFS;
        return gntfs_delete_file(ntfs, window->eolite_cluster, name);
    }
    if (!eolite_volume_open[slot] || !eolite_volumes[slot].writable)
        return -EROFS;
    return gfat_remove(&eolite_volumes[slot], window->eolite_cluster, name);
}

static int eolite_rename_item(struct app_window *window, int slot,
    const char *from, const char *to)
{
    if (eolite_minix_backend(window)) {
        char source[EOLITE_PATH_MAX + EOLITE_NAME_MAX + 2];
        char destination[EOLITE_PATH_MAX + EOLITE_NAME_MAX + 2];

        eolite_full_path2(window->eolite_dir, from, source, sizeof(source));
        eolite_full_path2(window->eolite_dir, to, destination,
            sizeof(destination));
        return rename(source, destination) == 0 ? 0 : -errno;
    }
    if (eolite_ntfs_backend(slot))
        return -ENOTSUP;               /* renomear em NTFS ainda nao existe */
    if (!eolite_volume_open[slot] || !eolite_volumes[slot].writable)
        return -EROFS;
    return gfat_rename(&eolite_volumes[slot], window->eolite_cluster, from, to);
}

static int eolite_mkdir_item(struct app_window *window, int slot,
    const char *name)
{
    if (eolite_minix_backend(window)) {
        char full[EOLITE_PATH_MAX + EOLITE_NAME_MAX + 2];

        eolite_full_path2(window->eolite_dir, name, full, sizeof(full));
        return mkdir(full, 0755) == 0 ? 0 : -errno;
    }
    if (eolite_ntfs_backend(slot)) {
        gntfs_t *ntfs = &eolite_ntfs_volumes[slot];

        if (!ntfs->writable)
            return -EROFS;
        return gntfs_create_dir(ntfs, window->eolite_cluster, name, NULL);
    }
    {
        gfat_dirent_t entry;

        if (!eolite_volume_open[slot] || !eolite_volumes[slot].writable)
            return -EROFS;
        return gfat_create(&eolite_volumes[slot], window->eolite_cluster,
            name, 1, &entry);
    }
}

static int eolite_create_file(struct app_window *window, int slot,
    const char *name)
{
    if (eolite_minix_backend(window)) {
        char full[EOLITE_PATH_MAX + EOLITE_NAME_MAX + 2];
        int fd;

        eolite_full_path2(window->eolite_dir, name, full, sizeof(full));
        fd = open(full, O_WRONLY | O_CREAT | O_EXCL, 0644);
        if (fd < 0)
            return -errno;
        close(fd);
        return 0;
    }
    if (eolite_ntfs_backend(slot)) {
        gntfs_t *ntfs = &eolite_ntfs_volumes[slot];
        int result;

        if (!ntfs->writable)
            return -EROFS;
        result = gntfs_write_file(ntfs, window->eolite_cluster, name, 0, NULL,
            0, 1, NULL);
        return result < 0 ? result : 0;
    }
    {
        gfat_dirent_t entry;

        if (!eolite_volume_open[slot] || !eolite_volumes[slot].writable)
            return -EROFS;
        return gfat_create(&eolite_volumes[slot], window->eolite_cluster,
            name, 0, &entry);
    }
}



/*
 * ------------------ Inventario dos discos de bloco (/dev) ------------------
 *
 * Arquitetura (2026-12-17, pedido do operador: "a quantidade de particoes deve
 * vir da leitura do MBR, a quantidade de discos HD deve vir do driver e as
 * portas USB tambem limitadas"):
 *
 *  - DISCOS: quem diz quantas unidades existem e' o DRIVER. O teste e' o
 *    `open()` do no do disco (`/dev/c0d0`, `/dev/c0d1`, ...): sem driver o
 *    no responde ENXIO (errno 6, "Device not configured"). O MAKEDEV cria
 *    TODOS os nos `cNdM` de antemao (336 nos `c*d*` no /dev do operador),
 *    pelo que a existencia do no NAO prova que ha disco.
 *  - PARTICOES: o numero vem da TABELA DE PARTICOES do proprio disco. Le-se o
 *    setor 0 (MBR: 4 entradas em 0x1BE, assinatura 0x55AA) e, quando a entrada
 *    e' o MBR protector (tipo 0xEE), o cabecalho GPT ("EFI PART", LBA 1). O
 *    `at_wini`/`ahci` so' publica p0..p3, pelo que o tecto e' 4. Nada de abrir
 *    `cNdMpK` que a tabela nao declara: era essa a causa das "62 fontes HD" da
 *    sonda e da lentidao do arranque (a 1.a ronda levava 130 s a abrir 62
 *    particoes inexistentes).
 *  - PENDRIVES: quem os enumera e' o `devmand` (o `usb_storage` publica
 *    `usb_diskN`, com N a instancia que ele atribui). So' contam os nos que
 *    existem, com tecto EOLITE_USB_DISKS_MAX; as particoes vem dos nos
 *    `usb_diskNpM` ja' publicados -- sem `open()`, porque a politica do
 *    projeto e' nao tocar no pendrive durante o arranque (§40).
 *
 * Tudo isto corre num unico `opendir("/dev")`, no FILHO da sonda: cada
 * `access()`/`open()` a um no de dispositivo e' IPC para o devman e, com o
 * devman ocupado, prende o VFS (regra R3).
 */
#define EOLITE_HD_DISKS_MAX 8
#define EOLITE_USB_DISKS_MAX 4
#define EOLITE_DISK_PARTS 4

/* Nome de disco inteiro: `cNdM` (ex.: c0d0). */
static int eolite_disk_node(const char *name)
{
    const char *p = name;

    if (*p++ != 'c' || !isdigit((unsigned char)*p++))
        return 0;
    if (*p++ != 'd' || !isdigit((unsigned char)*p++))
        return 0;
    return *p == '\0';
}

/* Nome de particao: `cNdMpK` -> K (0..9), ou -1 se nao for particao. */
static int eolite_disk_partition_index(const char *name)
{
    const char *p = name;

    if (*p++ != 'c' || !isdigit((unsigned char)*p++))
        return -1;
    if (*p++ != 'd' || !isdigit((unsigned char)*p++))
        return -1;
    if (*p++ != 'p' || !isdigit((unsigned char)*p++))
        return -1;
    if (*p != '\0')
        return -1;
    return name[5] - '0';
}

/*
 * Le a tabela de particoes do disco aberto em `fd` e marca em `used[]` quais
 * p0..p3 existem. Devolve quantas particoes a tabela declara (0 = sem tabela:
 * FAT "superfloppy", em que o volume e' o disco inteiro).
 */
static int eolite_read_partition_table(int fd, unsigned char *used)
{
    unsigned char mbr[512];
    int count = 0;
    int i;

    memset(used, 0, EOLITE_DISK_PARTS);
    if (lseek(fd, 0, SEEK_SET) != 0)
        return 0;
    if (read(fd, mbr, sizeof(mbr)) != (ssize_t)sizeof(mbr))
        return 0;
    if (mbr[510] != 0x55 || mbr[511] != 0xAA)
        return 0;
    for (i = 0; i < 4 && i < EOLITE_DISK_PARTS; i++) {
        unsigned char type = mbr[0x1BE + i * 16 + 4];

        if (type == 0)
            continue;
        if (type == 0xEE) {
            /* MBR protector do GPT: a tabela a serio esta' no LBA 1. */
            unsigned char gpt[512];
            u32_t entries_lba, entries, entry_size;

            if (lseek(fd, 512, SEEK_SET) != 512 ||
                read(fd, gpt, sizeof(gpt)) != (ssize_t)sizeof(gpt) ||
                memcmp(gpt, "EFI PART", 8) != 0)
                continue;
            entries_lba = (u32_t)gpt[72] | ((u32_t)gpt[73] << 8) |
                ((u32_t)gpt[74] << 16) | ((u32_t)gpt[75] << 24);
            entries = (u32_t)gpt[80] | ((u32_t)gpt[81] << 8) |
                ((u32_t)gpt[82] << 16) | ((u32_t)gpt[83] << 24);
            entry_size = (u32_t)gpt[84] | ((u32_t)gpt[85] << 8) |
                ((u32_t)gpt[86] << 16) | ((u32_t)gpt[87] << 24);
            if (entry_size == 0 || entry_size > 512)
                entry_size = 128;
            if (entries > EOLITE_DISK_PARTS)
                entries = EOLITE_DISK_PARTS;   /* so' p0..p3 */
            if (entries == 0 || entries_lba == 0)
                continue;
            {
                unsigned char table[512];
                u32_t offset = entries_lba * 512;
                int total = (int)(entries * entry_size);
                u32_t entry;

                if (total > (int)sizeof(table))
                    total = (int)sizeof(table);
                if (lseek(fd, (off_t)offset, SEEK_SET) != (off_t)offset ||
                    read(fd, table, (size_t)total) != (ssize_t)total)
                    continue;
                for (entry = 0; entry < entries; entry++) {
                    const unsigned char *e = table + entry * entry_size;
                    int k;

                    for (k = 0; k < 16; k++) {
                        if (e[k] != 0) {
                            used[entry] = 1;
                            count++;
                            break;
                        }
                    }
                }
            }
            continue;
        }
        used[i] = 1;
        count++;
    }
    return count;
}

/* Um disco ATA/AHCI: existe se o driver o servir; as particoes vem da tabela. */
static void eolite_add_hd_disk(const char *node)
{
    char path[EOLITE_PATH_MAX];
    char label[32];
    unsigned char used[EOLITE_DISK_PARTS];
    int fd;
    int count;
    int part;

    snprintf(path, sizeof(path), "/dev/%s", node);
    fd = open(path, O_RDONLY);
    if (fd < 0)
        return;             /* ENXIO (6): o driver nao serve esta unidade */
    count = eolite_read_partition_table(fd, used);
    close(fd);
    if (count > 0) {
        for (part = 0; part < EOLITE_DISK_PARTS; part++) {
            if (!used[part])
                continue;
            snprintf(path, sizeof(path), "/dev/%sp%d", node, part);
            snprintf(label, sizeof(label), "HD %sp%d", node, part);
            eolite_add_source(label, path, EOLITE_BACKEND_FAT);
        }
        return;
    }
    /* Sem tabela (FAT "superfloppy") ou tabela vazia: o disco e' o volume. */
    snprintf(path, sizeof(path), "/dev/%s", node);
    snprintf(label, sizeof(label), "HD %s", node);
    eolite_add_source(label, path, EOLITE_BACKEND_FAT);
}

/* Pendrive de disco inteiro: `usb_diskN` -> N, ou -1. */
static int eolite_usb_disk_index(const char *name)
{
    const char *p = name;
    int digits = 0;
    int value = 0;

    if (strncmp(p, "usb_disk", 8) != 0)
        return -1;
    p += 8;
    while (*p >= '0' && *p <= '9') {
        value = value * 10 + (*p - '0');
        p++;
        digits++;
    }
    return (digits > 0 && *p == '\0') ? value : -1;
}

/* Particao de pendrive: `usb_diskNpM` -> N e M. 0 = casou, -1 = nao. */
static int eolite_usb_part_index(const char *name, int *node, int *part)
{
    const char *p = name;
    int digits = 0;
    int value = 0;
    int index = 0;

    if (strncmp(p, "usb_disk", 8) != 0)
        return -1;
    p += 8;
    while (*p >= '0' && *p <= '9') {
        value = value * 10 + (*p - '0');
        p++;
        digits++;
    }
    if (digits == 0 || *p++ != 'p')
        return -1;
    digits = 0;
    while (*p >= '0' && *p <= '9') {
        index = index * 10 + (*p - '0');
        p++;
        digits++;
    }
    if (digits == 0 || *p != '\0' || index >= EOLITE_DISK_PARTS)
        return -1;
    *node = value;
    *part = index;
    return 0;
}

/* Lugar do pendrive `node` na tabela local (tecto EOLITE_USB_DISKS_MAX). */
static int eolite_usb_slot(int *nodes, int *count, int node)
{
    int index;

    for (index = 0; index < *count; index++) {
        if (nodes[index] == node)
            return index;
    }
    if (*count >= EOLITE_USB_DISKS_MAX)
        return -1;
    nodes[*count] = node;
    (*count)++;
    return *count - 1;
}

/*
 * A varredura unica de /dev: discos (pelo driver + tabela de particoes) e
 * pendrives (pela enumeracao do devmand). Ver o bloco de comentario acima.
 *
 * Um unico `opendir("/dev")` para tudo: cada `access()`/`open()` a um no de
 * dispositivo e' IPC para o devman, e com o devman ocupado (a publicar ou a
 * limpar o `usb_storage` no varrimento do rc) uma delas prende. Como o Eolita
 * so abre a entrada (/dev/kbdmux, /dev/mousemux) DEPOIS do scan de fontes,
 * uma chamada presa aqui significava ficar sem teclado e sem rato -- por isso
 * esta varredura corre no filho da sonda, nunca no processo do desktop, e o
 * que encontra e' anunciado em linhas `src|`.
 */
static void eolite_scan_block_nodes(void)
{
    DIR *directory;
    struct dirent *entry;
    int usb_node[EOLITE_USB_DISKS_MAX];
    unsigned char usb_part[EOLITE_USB_DISKS_MAX][EOLITE_DISK_PARTS];
    int usb_count = 0;
    int hd_count = 0;
    int i;
    int k;

    memset(usb_node, 0, sizeof(usb_node));
    memset(usb_part, 0, sizeof(usb_part));
    directory = opendir("/dev");
    if (directory == NULL)
        return;
    while ((entry = readdir(directory)) != NULL) {
        if (eolite_disk_node(entry->d_name)) {
            if (hd_count < EOLITE_HD_DISKS_MAX) {
                eolite_add_hd_disk(entry->d_name);
                hd_count++;
            }
            continue;
        }
        if (eolite_disk_partition_index(entry->d_name) >= 0)
            continue;       /* particao de disco: vem da tabela do disco */
        if (!eolite_diag_scan_usb)
            continue;
        {
            int node = eolite_usb_disk_index(entry->d_name);
            int part;

            if (node >= 0) {
                (void)eolite_usb_slot(usb_node, &usb_count, node);
                continue;
            }
            if (eolite_usb_part_index(entry->d_name, &node, &part) == 0) {
                int slot = eolite_usb_slot(usb_node, &usb_count, node);

                if (slot >= 0)
                    usb_part[slot][part] = 1;
            }
        }
    }
    closedir(directory);

    /* Pendrives: as particoes que o devmand publicou; sem nenhuma, o disco. */
    for (i = 0; i < usb_count; i++) {
        int added = 0;

        for (k = 0; k < EOLITE_DISK_PARTS; k++) {
            char path[EOLITE_PATH_MAX];
            char label[40];

            if (!usb_part[i][k])
                continue;
            snprintf(path, sizeof(path), "/dev/usb_disk%dp%d", usb_node[i], k);
            snprintf(label, sizeof(label), "USB usb_disk%dp%d", usb_node[i], k);
            eolite_add_source(label, path, EOLITE_BACKEND_FAT);
            added = 1;
        }
        if (!added) {
            char path[EOLITE_PATH_MAX];
            char label[40];

            snprintf(path, sizeof(path), "/dev/usb_disk%d", usb_node[i]);
            snprintf(label, sizeof(label), "USB usb_disk%d", usb_node[i]);
            eolite_add_source(label, path, EOLITE_BACKEND_FAT);
        }
    }
}

/*
 * Deteta as unidades: RAM-disk (MINIX), o ambiente de trabalho e os volumes de
 * bloco que existem em /dev (particoes de disco IDE/AHCI e de pendrive USB).
 *
 * Esta e a forma da PRIMEIRA implementacao do Eolita (linha uiQ/uiL,
 * 2026-12-02) -- rotulo `HD c0dNpM` / `USB usb_diskNpM`, sem subparticoes
 * (`pNsM`: num disco de PC esses minors nao tem volume nenhum) -- mas com os
 * nomes vindos do recenseamento de /dev em vez de uma lista fixa: so assim um
 * pendrive que o devmand publica como `usb_disk6` aparece no Goto.
 *
 * Quem MEDE o que cada fonte faz (tipo em /dev, errno do open, FAT, NTFS) e a
 * sonda de instrumentacao eolite_diag_child(), que NAO mexe nesta lista: o
 * resultado fica no relatorio dela (EOLITE_DIAG_PATH) e no registo de
 * arranque -- as linhas "SONDA ..." sairam da pagina inicial em 2026-12-16.
 */
/*
 * Fontes MINIX (RAM-disk e ambiente de trabalho): idempotente e SEM sonda.
 * 2026-12-18: o `eolite_refresh()` chamava esta lista e, com o autorun ligado
 * (basta abrir o Eolita), cada atualizacao da listagem (abrir uma pasta, F5,
 * operacao de ficheiro) voltava a lancar o filho da sonda -- que percorre /dev
 * (551 nos) e abre as particoes do disco. Com o VFS a servir esse filho, o
 * `write()` do framebuffer do desktop ficava em fila: era a lentidao sentida
 * "ao abrir o Eolita". A sonda pede-se UMA vez: no arranque
 * (eolite_boot_scan_poll), ao abrir a janela e no F5 explicito.
 */
static void eolite_scan_sources_list(void)
{
    desktop_dir_ensure();
    eolite_add_source("RAM-disk /", "", EOLITE_BACKEND_MINIX);
    /*
     * O ambiente de trabalho (/desktop) e uma fonte MINIX como a RAM-disk: e o
     * destino do arrastar/soltar do Eolita e tem de aparecer no Goto para o
     * utilizador o poder abrir (e para o clique num icone ter onde entrar).
     */
    eolite_add_source(DESKTOP_LABEL, DESKTOP_DIR, EOLITE_BACKEND_MINIX);
}

static void eolite_scan_sources(void)
{
    eolite_scan_sources_list();
    /*
     * Volumes de bloco. Quem os descobre -- e quem paga o preco do I/O -- e o
     * filho da sonda (eolite_diag_child): aqui NAO se faz `access()`,
     * `opendir()` nem `open()` a nenhum no de dispositivo. Esta funcao corre no
     * processo do desktop (arranque, teclas, F5) e uma unica chamada presa a
     * espera do devman deixava a interface parada e sem teclado nem rato
     * (medido: com o pendrive ligado e o varrimento HDC do rc a mexer no
     * `usb_storage`, as capturas do ecra ficavam identicas). O filho anuncia o
     * que existe em linhas `src|` e o pai junta-as ao Goto em
     * eolite_verify_volumes() -- so RAM-disk e ambiente de trabalho nascem
     * aqui, que sao fontes MINIX (nenhum dispositivo).
     */
    /* Instrumentacao: um filho (com alarm) mede o que cada fonte faz e o
     * resultado e recolhido no ciclo principal por eolite_diag_poll(). No
     * arranque o autorun esta' DESLIGADO (eolite_diag_autorun): quem o liga e'
     * eolite_boot_scan_poll(), ja' com a entrada publicada -- ver o comentario
     * de eolite_diag_autorun. */
    if (eolite_diag_autorun)
        eolite_diag_start();
}

/* Junta um nome ao diretorio atual (aceita ".."). */
static void eolite_path_join(const char *directory, const char *name,
    char *out, size_t capacity)
{
    size_t length = strlen(directory);

    if (name == NULL || name[0] == '\0') {
        snprintf(out, capacity, "%s", directory);
        return;
    }
    if (strcmp(name, "..") == 0) {
        size_t index = length;

        while (index > 1 && directory[index - 1] == '/')
            index--;
        while (index > 1 && directory[index - 1] != '/')
            index--;
        if (index < 1)
            index = 1;
        snprintf(out, capacity, "%.*s", (int)index, directory);
        if (out[0] == '\0')
            snprintf(out, capacity, "/");
        return;
    }
    if (length == 0 || strcmp(directory, "/") == 0) {
        snprintf(out, capacity, "/%s", name);
        return;
    }
    if (directory[length - 1] == '/')
        snprintf(out, capacity, "%s%s", directory, name);
    else
        snprintf(out, capacity, "%s/%s", directory, name);
}

/* Tipo mostrado na coluna Type, como no Eolite. */
static void eolite_type_of(const char *name, int is_directory, char *out,
    size_t capacity)
{
    const char *dot;

    if (is_directory) {
        snprintf(out, capacity, "<DIR>");
        return;
    }
    dot = strrchr(name, '.');
    if (dot == NULL || dot[1] == '\0') {
        snprintf(out, capacity, "File");
        return;
    }
    if (!strcasecmp(dot, ".txt") || !strcasecmp(dot, ".log") ||
        !strcasecmp(dot, ".doc") || !strcasecmp(dot, ".ini") ||
        !strcasecmp(dot, ".c") || !strcasecmp(dot, ".h") ||
        !strcasecmp(dot, ".sh") || !strcasecmp(dot, ".md") ||
        !strcasecmp(dot, ".csv"))
        snprintf(out, capacity, "Text");
    else if (!strcasecmp(dot, ".png") || !strcasecmp(dot, ".jpg") ||
        !strcasecmp(dot, ".gif") || !strcasecmp(dot, ".bmp") ||
        !strcasecmp(dot, ".pcx"))
        snprintf(out, capacity, "Image");
    else if (!strcasecmp(dot, ".zip") || !strcasecmp(dot, ".7z") ||
        !strcasecmp(dot, ".rar") || !strcasecmp(dot, ".gz") ||
        !strcasecmp(dot, ".tar"))
        snprintf(out, capacity, "Archive");
    else if (!strcasecmp(dot, ".exe") || !strcasecmp(dot, ".com"))
        snprintf(out, capacity, "Win32 Exec");
    else if (!strcasecmp(dot, ".mp3") || !strcasecmp(dot, ".wav") ||
        !strcasecmp(dot, ".ogg"))
        snprintf(out, capacity, "Audio");
    else if (!strcasecmp(dot, ".kex"))
        snprintf(out, capacity, "KEX");
    else {
        snprintf(out, capacity, "%s", dot + 1);
        out[3] = '\0';
    }
}

static void eolite_size_text(uint32_t size, char *out, size_t capacity)
{
    if (size < 1024)
        snprintf(out, capacity, "%u b", (unsigned)size);
    else if (size < 1024u * 1024u)
        snprintf(out, capacity, "%u Kb", (unsigned)((size + 512) / 1024));
    else
        snprintf(out, capacity, "%u Mb",
            (unsigned)((size + (512u * 1024u)) / (1024u * 1024u)));
}

/* Igual a draw_text mas preserva a caixa do texto. O console e o explorador
 * de ficheiros precisam de "devmand-debug.log" e nao "DEVMAND-DEBUG.LOG". */
static void draw_text_raw(int x, int y, const char *text, uint32_t color,
    int scale)
{
    char fitted[512];
    const unsigned char *p;
    int start_x = x;

    text = text_fit_to_clip(x, text, scale, fitted, sizeof(fitted));
    p = (const unsigned char *)text;

    while (*p != '\0') {
        unsigned char ch = *p++;
        int col;
        if (ch == '\n') {
            x = start_x;
            y += 9 * scale;
            continue;
        }
        if (!text_clip_ok(x, y, scale)) {
            x += 6 * scale;
            continue;
        }
        uint8_t glyph_raw[5];

        /* ABNT2: glifos Latin-1 compostos (ver render_glyph()). */
        render_glyph(ch, glyph_raw);
        for (col = 0; col < 5; col++) {
            int row;
            for (row = 0; row < 7; row++) {
                if (glyph_raw[col] & (1U << row))
                    fill_rect(x + col * scale, y + row * scale,
                        scale, scale, color);
            }
        }
        x += 6 * scale;
    }
}

/* Botao com cantos arredondados (sombra + face + rotulo centrado). */
static void draw_button(int x, int y, int width, int height,
    const char *label, uint32_t color)
{
    int label_width = (int)strlen(label) * 12;
    int label_x = x + (width - label_width) / 2;

    if (label_x < x + 4)
        label_x = x + 4;
    fill_round_rect(x, y + 2, width, height, BUTTON_RADIUS, rgb(15, 23, 42));
    fill_round_rect(x, y, width, height - 2, BUTTON_RADIUS, color);
    draw_text(label_x, y + (height - 14) / 2, label,
        rgb(255, 255, 255), 2);
}

/* Contono de foco com cantos arredondados (mesmo raio dos paineis). */
static void draw_focus_outline(int x, int y, int width, int height,
    uint32_t color)
{
    draw_round_outline(x, y, width, height, PANEL_RADIUS, 2, color);
}

/*
 * MSG("texto") -- aviso do tipo "toast" do Android (equivale ao balao de
 * mensagens do KolibriOS). Aparece no topo do ecra, com fundo escuro
 * translucido, borda branca e letras brancas, e desaparece sozinho.
 * Deve ser usado por programas e por avisos do sistema.
 */
#define MSG_DURATION 4
#define MSG_MAX_TEXT 96
#define MSG(text) girotron_msg_show(text)

static char msg_text[MSG_MAX_TEXT + 1];
static time_t msg_until;
static int msg_visible;

static void girotron_msg_show(const char *text)
{
    if (text == NULL)
        return;
    snprintf(msg_text, sizeof(msg_text), "%s", text);
    msg_until = time(NULL) + MSG_DURATION;
    msg_visible = 1;
    dirty = 1;
}

/* Esconde o balao quando o prazo passa; devolve 1 se o ecra precisa redesenho. */
static int msg_tick(void)
{
    time_t now;

    if (!msg_visible)
        return 0;
    now = time(NULL);
    if (now == (time_t)-1 || now < msg_until)
        return 0;
    msg_visible = 0;
    return 1;
}

static void draw_msg_bubble(void)
{
    /* Balão de status desativado a pedido do utilizador (a sonda.md substitui-o). */
    return;
    int text_width;
    int width;
    int height = 34;
    int x;
    int y = 40;

    if (!msg_visible)
        return;
    text_width = (int)strlen(msg_text) * 6;
    width = text_width + 36;
    if (width > (int)screen_width - 40)
        width = (int)screen_width - 40;
    x = ((int)screen_width - width) / 2;
    /* Sombra suave, fundo translucido, borda branca e texto branco, tudo com
     * cantos arredondados (fill_round_rect_blend + draw_round_outline). */
    fill_round_rect_blend(x + 3, y + 4, width, height, MSG_RADIUS,
        rgb(0, 0, 0), 70);
    fill_round_rect_blend(x, y, width, height, MSG_RADIUS,
        rgb(17, 24, 39), 214);
    draw_round_outline(x, y, width, height, MSG_RADIUS, 2,
        rgb(255, 255, 255));
    draw_text(x + 18, y + 13, msg_text, rgb(255, 255, 255), 1);
}

static const char *app_title(enum app_kind app)
{
    if (app < 0 || app >= APP_KIND_COUNT)
        return "GiroTron";
    return app_catalog[app].title;
}

static int app_slot(enum app_kind app)
{
    int i;
    for (i = 0; i < MAX_WINDOWS; i++) {
        if (windows[i].open && windows[i].app == app)
            return i;
    }
    return -1;
}

/* Indice da letra do programa na faixa do dock (-1 se nao estiver la). */
static int dock_letter_index_for_app(enum app_kind app)
{
    char letter;
    int i;

    if (app < 0 || app >= APP_KIND_COUNT)
        return -1;
    letter = app_catalog[app].letter;
    for (i = 0; i < dock_letter_count; i++) {
        if (dock_letters[i] == letter)
            return i;
    }
    return -1;
}

static void raise_window(int slot)
{
    int i;
    for (i = 0; i < z_count; i++) {
        if (z_order[i] == slot) {
            for (; i + 1 < z_count; i++)
                z_order[i] = z_order[i + 1];
            break;
        }
    }
    z_order[z_count - 1] = slot;
    active_window = slot;
    windows[slot].minimized = 0;
}

static void llm_reset(struct app_window *window)
{
    memset(window->llm_input, 0, sizeof window->llm_input);
    window->llm_input_length = 0;
    window->llm_reply[0] = '\0';
    window->llm_model[0] = '\0';
    window->llm_source_index = 0;
    window->llm_file_index = 0;
    window->llm_file_scroll = 0;
    window->llm_file_count = 0;
    window->llm_focus = 0;
    window->llm_child = -1;
    window->llm_child_kind = 0;
    window->llm_subpath[0] = '\0';
    snprintf(window->llm_source, sizeof window->llm_source, "%s", llm_devices[0]);
    snprintf(window->llm_status, sizeof window->llm_status,
        "Escolha um modelo .bin (tokenizer embutido) e escreva no chat");
}

static void llm_start_list(struct app_window *window)
{
    pid_t child = fork();
    if (child == 0) {
        int fd = open(LLM_LIST_PATH, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (fd >= 0) { (void)dup2(fd, 1); (void)dup2(fd, 2); if (fd > 2) close(fd); }
        if (window->llm_subpath[0] != '\0')
            execl("/usr/bin/girotron_llm", "girotron_llm", "ls",
                window->llm_source, window->llm_subpath, (char *)NULL);
        else
            execl("/usr/bin/girotron_llm", "girotron_llm", "ls",
                window->llm_source, (char *)NULL);
        _exit(127);
    }
    if (child > 0) { window->llm_child = child; window->llm_child_kind = 1; }
}

static void llm_read_list(struct app_window *window)
{
    FILE *file = fopen(LLM_LIST_PATH, "r");
    char line[128];

    window->llm_file_count = 0;
    window->llm_file_index = 0;
    window->llm_file_scroll = 0;
    /* Entrada "..": "..." no topo do contentor para voltar ao nivel anterior. */
    if (window->llm_subpath[0] != '\0') {
        snprintf(window->llm_files[0], LLM_NAME_MAX, "..");
        window->llm_file_is_dir[0] = 1;
        window->llm_file_count = 1;
    }
    if (file == NULL)
        return;
    while (fgets(line, sizeof line, file) != NULL &&
           window->llm_file_count < LLM_FILES_MAX) {
        char *p = line;
        size_t n;

        while (*p == ' ')
            p++;
        if (p[0] == '=' || p[0] == '\0')
            continue;
        if (p[0] == '<') {
            p += 5;
            while (*p == ' ')
                p++;
            n = strlen(p);
            while (n > 0 && (p[n - 1] == '\n' || p[n - 1] == '\r'))
                p[--n] = '\0';
            snprintf(window->llm_files[window->llm_file_count],
                LLM_NAME_MAX, "%s", p);
            window->llm_file_is_dir[window->llm_file_count] = 1;
            window->llm_file_count++;
        } else if (isdigit((unsigned char)p[0])) {
            char *name = strchr(p, ' ');
            if (name == NULL)
                continue;
            while (*name == ' ')
                name++;
            n = strlen(name);
            while (n > 0 && (name[n - 1] == '\n' || name[n - 1] == '\r'))
                name[--n] = '\0';
            snprintf(window->llm_files[window->llm_file_count],
                LLM_NAME_MAX, "%s", name);
            window->llm_file_is_dir[window->llm_file_count] = 0;
            window->llm_file_count++;
        }
    }
    (void)fclose(file);
    snprintf(window->llm_status, sizeof window->llm_status,
        "%d ficheiro(s) em %s%s%s", window->llm_file_count,
        window->llm_source, window->llm_subpath[0] ? "/" : "",
        window->llm_subpath);
}

/* Arranca o servico em segundo plano (so uma vez) com o modelo escolhido. */
static void llm_start_service(struct app_window *window)
{
    pid_t child;
    const char *model;

    if (access("/var/run/girotron-llm.endpoint", F_OK) == 0)
        return;
    model = window->llm_model[0] ? window->llm_model : "TinyChat15M.bin";
    child = fork();
    if (child == 0) {
        /* Sem dispositivo fixo: o daemon procura o modelo em todas as FAT
         * candidatas (g_fat_cands, inclui /dev/c0d0p3 -- a FAT do modelo
         * dentro da imagem) e so' arranca quando o utilizador envia a 1a
         * mensagem, muito depois de o rc.local ter encontrado as particoes
         * do HD real. */
        execl("/usr/bin/girotron_llm", "girotron_llm", "daemon",
            (char *)NULL);
        _exit(127);
    }
    if (child > 0)
        snprintf(window->llm_status, sizeof window->llm_status,
            "servico a carregar %s ...", model);
}

static void llm_log_append(struct app_window *window, const char *text,
                           size_t length)
{
    size_t cap = sizeof(window->llm_log) - 1;

    if (length > cap) {
        text += length - cap;
        length = cap;
    }
    if (window->llm_log_len + length > cap) {
        size_t drop = window->llm_log_len + length - cap;
        if (drop > window->llm_log_len)
            drop = window->llm_log_len;
        memmove(window->llm_log, window->llm_log + drop,
            window->llm_log_len - drop);
        window->llm_log_len -= drop;
    }
    memcpy(window->llm_log + window->llm_log_len, text, length);
    window->llm_log_len += length;
    window->llm_log[window->llm_log_len] = '\0';
}

static void llm_outline(int x, int y, int w, int h, uint32_t color)
{
    fill_rect(x, y, w, 2, color);
    fill_rect(x, y + h - 2, w, 2, color);
    fill_rect(x, y, 2, h, color);
    fill_rect(x + w - 2, y, 2, h, color);
}

static void llm_send(struct app_window *window)
{
    FILE *file;
    pid_t child;
    char line[LLM_INPUT_MAX + 8];
    int n;

    if (window->llm_input_length == 0 || window->llm_child > 0)
        return;
    /* Garantir o servico agora (1a mensagem), e nao ao abrir a janela. */
    llm_start_service(window);
    /* Registar o prompt no historico (fica visivel e serve de contexto). */
    n = snprintf(line, sizeof line, "> %s\n", window->llm_input);
    llm_log_append(window, line, (size_t)n);
    /* Contexto = cauda do historico; o servico acrescenta depois o RAG HDC. */
    file = fopen(LLM_PROMPT_PATH, "w");
    if (file != NULL) {
        size_t hist = window->llm_log_len;
        const char *histp = window->llm_log;
        if (hist > 400) {
            histp += hist - 400;
            hist = 400;
        }
        (void)fwrite(histp, 1, hist, file);
        (void)fclose(file);
    }
    (void)remove(LLM_REPLY_PATH);
    snprintf(window->llm_status, sizeof window->llm_status, "a gerar...");
    child = fork();
    if (child == 0) {
        execl("/usr/bin/girotron_llm", "girotron_llm", "ask-file",
            "1.0", "256", LLM_PROMPT_PATH, LLM_REPLY_PATH, (char *)NULL);
        _exit(127);
    }
    if (child > 0) { window->llm_child = child; window->llm_child_kind = 2; }
    window->llm_input_length = 0;
    window->llm_input[0] = '\0';
}

/* Chamado no ciclo principal: recolhe o resultado do filho (listagem/chat). */
static void llm_poll(void)
{
    int i;

    for (i = 0; i < MAX_WINDOWS; i++) {
        struct app_window *w = &windows[i];
        int status;

        if (!w->open || w->app != APP_LLM || w->llm_child <= 0)
            continue;
        if (waitpid(w->llm_child, &status, WNOHANG) != w->llm_child)
            continue;
        if (w->llm_child_kind == 1) {
            llm_read_list(w);
        } else if (w->llm_child_kind == 2) {
            FILE *file = fopen(LLM_REPLY_PATH, "r");
            size_t got = 0;
            if (file != NULL) {
                got = fread(w->llm_reply, 1, LLM_REPLY_MAX - 1, file);
                (void)fclose(file);
            }
            w->llm_reply[got] = '\0';
            llm_log_append(w, w->llm_reply, got);
            llm_log_append(w, "\n", 1);
            snprintf(w->llm_status, sizeof w->llm_status,
                "resposta (%u bytes)", (unsigned)got);
        }
        w->llm_child = -1;
        w->llm_child_kind = 0;
        dirty = 1;
    }
}

/* Entra numa pasta (com ".." para voltar) ou escolhe um modelo .bin. */
static void llm_enter_selected(struct app_window *window)
{
    const char *name;
    size_t n;

    if (window->llm_file_count <= 0)
        return;
    name = window->llm_files[window->llm_file_index];
    n = strlen(name);
    if (window->llm_file_is_dir[window->llm_file_index]) {
        if (strcmp(name, "..") == 0) {
            char *slash = strrchr(window->llm_subpath, '/');
            if (slash != NULL)
                *slash = '\0';
            else
                window->llm_subpath[0] = '\0';
        } else {
            size_t cur = strlen(window->llm_subpath);
            if (cur + n + 2 < sizeof window->llm_subpath) {
                if (cur > 0)
                    window->llm_subpath[cur++] = '/';
                memcpy(window->llm_subpath + cur, name, n + 1);
            }
        }
        window->llm_file_index = 0;
        llm_start_list(window);
    } else if (n > 4 && strcmp(name + n - 4, ".bin") == 0) {
        snprintf(window->llm_model, sizeof window->llm_model, "%s", name);
        snprintf(window->llm_status, sizeof window->llm_status,
            "modelo: %s (tokenizer embutido)", name);
    }
}

static char llm_event_char(const struct input_event *event)
{
    int code = event->code;

    if (code >= INPUT_KEY_A && code <= INPUT_KEY_Z)
        return (char)('a' + (code - INPUT_KEY_A));
    if (code >= INPUT_KEY_1 && code <= INPUT_KEY_9)
        return (char)('1' + (code - INPUT_KEY_1));
    if (code == INPUT_KEY_0) return '0';
    if (code == INPUT_KEY_SPACEBAR) return ' ';
    if (code == INPUT_KEY_PERIOD) return '.';
    if (code == INPUT_KEY_COMMA) return ',';
    if (code == INPUT_KEY_DASH) return '-';
    if (code == INPUT_KEY_SLASH) return '/';
    return 0;
}

static void llm_key(struct app_window *window, const struct input_event *event)
{
    int code = event->code;
    char ch;

    if (event->value != INPUT_PRESS)
        return;
    if (code == INPUT_KEY_ESCAPE) {
        /* ESC fecha a janela do Utilitario IA. */
        window->open = 0;
        window->minimized = 0;
        active_window = -1;
        dirty = 1;
        return;
    }
    if (code == INPUT_KEY_TAB) {
        window->llm_focus = (window->llm_focus + 1) % 3;
        return;
    }
    if (window->llm_focus == 0) {
        if (code == INPUT_KEY_UP_ARROW && window->llm_source_index > 0)
            window->llm_source_index--;
        else if (code == INPUT_KEY_DOWN_ARROW &&
                 window->llm_source_index + 1 < LLM_DEVICE_COUNT)
            window->llm_source_index++;
        else if (code == INPUT_KEY_ENTER) {
            snprintf(window->llm_source, sizeof window->llm_source, "%s",
                llm_devices[window->llm_source_index]);
            llm_start_list(window);
        }
        return;
    }
    if (window->llm_focus == 1) {
        if (code == INPUT_KEY_UP_ARROW && window->llm_file_index > 0)
            window->llm_file_index--;
        else if (code == INPUT_KEY_DOWN_ARROW &&
                 window->llm_file_index + 1 < window->llm_file_count)
            window->llm_file_index++;
        else if (code == INPUT_KEY_ENTER)
            llm_enter_selected(window);
        return;
    }
    if (code == INPUT_KEY_ENTER) {
        llm_send(window);
        return;
    }
    if (code == INPUT_KEY_BACKSPACE) {
        if (window->llm_input_length > 0)
            window->llm_input[--window->llm_input_length] = '\0';
        return;
    }
    ch = llm_event_char(event);
    if (ch != 0 && window->llm_input_length < LLM_INPUT_MAX) {
        window->llm_input[window->llm_input_length++] = ch;
        window->llm_input[window->llm_input_length] = '\0';
    }
}

/* Desenha texto com quebra automatica de linha dentro de max_width. */
static void llm_draw_wrapped(int x, int y, int max_width, const char *text,
                             uint32_t color, int line_h, int max_lines)
{
    char line[160];
    int ypos = y;
    int lines = 0;
    int cols = max_width / 6;   /* largura aproximada do glifo (modo 1x) */

    if (cols < 1)
        cols = 1;
    if (cols > (int)sizeof(line) - 1)
        cols = (int)sizeof(line) - 1;
    while (*text != '\0' && lines < max_lines) {
        int take = 0;
        while (take < cols && text[take] != '\0' && text[take] != '\n')
            take++;
        if (take == cols && text[take] != '\0' && text[take] != '\n') {
            int back = take;
            while (back > 0 && text[back] != ' ')
                back--;
            if (back > cols / 2)
                take = back;
        }
        memcpy(line, text, (size_t)take);
        line[take] = '\0';
        draw_text(x, ypos, line, color, 1);
        ypos += line_h;
        lines++;
        text += take;
        while (*text == ' ' || *text == '\n')
            text++;
    }
}

static void draw_llm(struct app_window *window)
{
    int x = window->x + 14;
    int y = window->y + 40;
    int w = window->width - 28;
    int h = window->height - 54;
    int lw = w * 30 / 100;      /* coluna esquerda: unidades + ficheiros */
    int rw = w - lw;            /* coluna direita: chat (~70%) */
    int half = h / 2;
    int i;
    uint32_t ink = rgb(15, 23, 42);
    uint32_t dim = rgb(100, 116, 139);
    uint32_t sel = rgb(37, 99, 235);
    const char *tail;
    size_t rlen;

    fill_rect(x - 4, y - 6, lw, h + 12, rgb(241, 245, 249));
    fill_rect(x + lw, y - 6, rw, h + 12, rgb(248, 250, 252));
    if (window->llm_focus == 0)
        fill_rect(x - 4, y - 6, lw, 2, sel);
    else if (window->llm_focus == 1)
        fill_rect(x - 4, y + half, lw, 2, sel);

    draw_text(x + 4, y, "UNIDADES", ink, 1);
    for (i = 0; i < LLM_DEVICE_COUNT; i++) {
        uint32_t c = (window->llm_focus == 0 &&
                      i == window->llm_source_index) ? sel : dim;
        draw_text(x + 6, y + 16 + i * 12, llm_devices[i], c, 1);
    }

    draw_text(x + 4, y + half, "FICHEIROS", ink, 1);
    for (i = window->llm_file_scroll;
         i < window->llm_file_count && i < window->llm_file_scroll + 8; i++) {
        uint32_t c = (window->llm_focus == 1 &&
                      i == window->llm_file_index) ? sel : dim;
        char line[72];
        snprintf(line, sizeof line, "%s%s",
            window->llm_file_is_dir[i] ? "[D] " : "    ",
            window->llm_files[i]);
        draw_text(x + 6, y + half + 16 + (i - window->llm_file_scroll) * 12,
            line, c, 1);
    }

    draw_text(x + lw + 10, y, "CHAT", ink, 1);
    draw_text(x + lw + 10, y + 16, window->llm_status, dim, 1);
    draw_text(x + lw + 10, y + 30,
        window->llm_model[0] ? window->llm_model :
        "TinyChat15M.bin (padrao; tokenizer embutido)", dim, 1);

    /* campo de resposta (com borda) + auto-rolagem para o fim */
    llm_outline(x + lw + 6, y + 44, rw - 12, h - 90, rgb(37, 99, 235));
    rlen = window->llm_log_len;
    tail = window->llm_log;
    if (rlen > 560)
        tail += rlen - 560;
    llm_draw_wrapped(x + lw + 10, y + 50, rw - 24, tail, ink, 12,
        (h - 100) / 12 > 0 ? (h - 100) / 12 : 1);

    /* entrada de prompt (borda verde-amarela) + botao ENVIAR */
    fill_rect(x + lw + 10, y + h - 24, rw - 130, 22, rgb(255, 255, 255));
    llm_outline(x + lw + 10, y + h - 24, rw - 130, 22, rgb(154, 205, 50));
    llm_draw_wrapped(x + lw + 16, y + h - 18, rw - 150, window->llm_input,
        ink, 12, 1);
    fill_rect(x + lw + rw - 108, y + h - 24, 100, 22,
        (window->llm_focus == 2) ? rgb(22, 163, 74) : rgb(148, 163, 184));
    draw_text(x + lw + rw - 92, y + h - 18, "ENVIAR", rgb(255, 255, 255), 1);
}

static void llm_click(struct app_window *window, int local_x, int local_y)
{
    int w = window->width - 28;
    int h = window->height - 54;
    int lw = w * 30 / 100;
    int rw = w - lw;
    int half = h / 2;
    int base_x = 14;
    int base_y = 40;

    /* botao ENVIAR */
    if (local_x >= base_x + lw + rw - 108 && local_x <= base_x + lw + rw - 8 &&
        local_y >= base_y + h - 24 && local_y <= base_y + h - 2) {
        llm_send(window);
        dirty = 1;
        return;
    }
    /* lista de UNIDADES */
    if (local_x >= base_x && local_x <= base_x + lw &&
        local_y >= base_y + 16 &&
        local_y < base_y + 16 + LLM_DEVICE_COUNT * 12) {
        int idx = (local_y - (base_y + 16)) / 12;
        if (idx >= 0 && idx < LLM_DEVICE_COUNT) {
            window->llm_source_index = idx;
            window->llm_focus = 0;
            snprintf(window->llm_source, sizeof window->llm_source, "%s",
                llm_devices[idx]);
            llm_start_list(window);
            dirty = 1;
        }
        return;
    }
    /* lista de FICHEIROS */
    if (local_x >= base_x && local_x <= base_x + lw &&
        local_y >= base_y + half + 16 &&
        local_y < base_y + half + 16 + 8 * 12) {
        int idx = window->llm_file_scroll +
                  (local_y - (base_y + half + 16)) / 12;
        if (idx >= 0 && idx < window->llm_file_count) {
            window->llm_file_index = idx;
            window->llm_focus = 1;
            if (window->llm_file_is_dir[idx])
                llm_enter_selected(window);
            dirty = 1;
        }
        return;
    }
    /* area do chat: foco na entrada */
    if (local_x > base_x + lw) {
        window->llm_focus = 2;
        dirty = 1;
    }
}

static int open_window(enum app_kind app)
{
    int slot;

    /* Contar o uso aqui, no unico caminho que cria janelas: rato, teclado e
     * atalho do dock passam todos por ca e contam da mesma maneira. */
    dock_note_use(app);
    slot = app_slot(app);
    if (slot >= 0) {
        /* A lista da pasta de sons so e lida em acoes do utilizador (abrir a
         * janela): um opendir da RAM-root no ciclo principal podia bloquear a
         * interface. Abrir o Player outra vez atualiza a lista. */
        if (app == APP_PLAYER) {
            player_list_rescan();
            dirty = 1;
        }
        raise_window(slot);
        dirty = 1;
        return slot;
    }
    for (slot = 0; slot < MAX_WINDOWS; slot++) {
        if (!windows[slot].open)
            break;
    }
    if (slot == MAX_WINDOWS) {
        slot = z_order[0];
        windows[slot].open = 0;
        z_count--;
        memmove(z_order, z_order + 1, (size_t)z_count * sizeof(z_order[0]));
    }
    memset(&windows[slot], 0, sizeof(windows[slot]));
    windows[slot].open = 1;
    windows[slot].app = app;
    windows[slot].width = (int)screen_width * 3 / 5;
    windows[slot].height = (int)screen_height * 3 / 5;
    if (app == APP_HOME) {
        windows[slot].width = (int)screen_width * 4 / 5;
        windows[slot].height = (int)screen_height * 4 / 5;
    }
    if (app == APP_STORAGE) {
        windows[slot].width = (int)screen_width * 4 / 5;
        windows[slot].height = (int)screen_height * 4 / 5;
        windows[slot].storage_log_follow = 1;
    }
    if (app == APP_STATUS) {
        /* O painel de diagnostico (particoes + registo de arranque) precisa
         * de altura para as linhas todas. */
        windows[slot].width = (int)screen_width * 4 / 5;
        windows[slot].height = (int)screen_height * 4 / 5;
    }
    if (app == APP_TERMINAL)
        console_reset(slot);
    if (app == APP_STATUS)
        status_refresh(&windows[slot]);
    if (app == APP_PROCS)
        procs_refresh(&windows[slot]);
    if (app == APP_SHELL) {
        /* Shell CMD real: PTY interactivo por omissao (master do desktop,
         * filho /bin/sh -i no escravo). O canal capturado do Terminal
         * continua como reserva se nao houver /dev/ptyp* livre. */
        windows[slot].width = (int)screen_width * 4 / 5;
        windows[slot].height = (int)screen_height * 4 / 5;
        shell_reset(&windows[slot]);
        (void)shell_pty_start(&windows[slot]);
    }
    if (app == APP_PLAYER) {
        /* O Player precisa de espaco para a lista e para o transporte. */
        windows[slot].width = (int)screen_width * 3 / 4;
        windows[slot].height = (int)screen_height * 3 / 5;
        windows[slot].player_selected = 0;
        windows[slot].player_scroll = 0;
        windows[slot].player_volume = som_volume;
        windows[slot].player_muted = som_muted;
        som_volume_load();
        player_list_rescan();
        snprintf(windows[slot].player_message,
            sizeof(windows[slot].player_message),
            "Enter/play: toca a faixa escolhida");
    }
    if (app == APP_LLM) {
        /* Utilitario IA: mais espaco para os dois contentores + chat. */
        windows[slot].width = (int)screen_width * 4 / 5;
        windows[slot].height = (int)screen_height * 4 / 5;
        llm_reset(&windows[slot]);
        llm_start_list(&windows[slot]);
        /* NAO arrancar o servico aqui: carregar o modelo (58 MB) da FAT ao
         * abrir a janela satura o VFS (servidor unico) e prendia o teclado e
         * o rato. O servico arranca so' quando o utilizador envia a 1a
         * mensagem (acao explicita). */
    }
    if (app == APP_FILES) {
        /* O Eolita ganha mais espaco: duas colunas, acoes e listagem. */
        windows[slot].width = (int)screen_width * 4 / 5;
        windows[slot].height = (int)screen_height * 4 / 5;
        /* Abrir o Eolita E' um pedido explicito do utilizador (o clique/tecla
         * so existe com a entrada viva): a sonda de volumes pode correr. */
        eolite_diag_autorun = 1;
        eolite_boot_scan_done = 1;
        eolite_scan_sources();
        eolite_depth[slot] = 0;
        windows[slot].eolite_source = 0;
        windows[slot].eolite_mode = EOLITE_MODE_LIST;
        windows[slot].eolite_selected = 0;
        windows[slot].eolite_scroll = 0;
        snprintf(windows[slot].eolite_message,
            sizeof(windows[slot].eolite_message),
            "ENTER entrar  F5 atualiza+grava  F6 pasta  F7 ficheiro  "
            "F8 NTFS escrita  F9/F10 marcar  F11 colar/sonda  F12 texto");
        eolite_open_source(&windows[slot], slot);
        eolite_refresh(&windows[slot], slot);
        /* Associacoes: ler o PRIMEIRO FAT/USB acessivel (/GIROTRON.EXT) para
         * a RAM ao abrir o Eolita -- num filho, nunca no ciclo (mux.bd). Se
         * ja houver GIROTRON.EXT na FAT, ela ganha sobre a RAM antiga. */
        assoc_load_from_fat_async(&windows[slot]);
    }
    if (windows[slot].width < 340)
        windows[slot].width = 340;
    /*
     * Eolita: a barra de ferramentas passou a ter as palavras inteiras
     * (CORTAR/COPIAR/COLAR/PASTA/VER + CORRIGIR/NOMEAR) e os dois contentores
     * lado a lado (Unidades a esquerda, ficheiros a direita). 700 px e' o
     * minimo para tudo caber sem se sobrepor; o tecto do ecra aplica-se depois.
     */
    if (windows[slot].app == APP_FILES && windows[slot].width < 700)
        windows[slot].width = 700;
    if (windows[slot].height < 220)
        windows[slot].height = 220;
    if (windows[slot].width > (int)screen_width - 24)
        windows[slot].width = (int)screen_width - 24;
    if (windows[slot].height > (int)screen_height - 120)
        windows[slot].height = (int)screen_height - 120;
    windows[slot].x = ((int)screen_width - windows[slot].width) / 2 +
        ((z_count % 3) * 18);
    windows[slot].y = 58 + ((z_count % 3) * 18);
    if (windows[slot].x + windows[slot].width > (int)screen_width - 8)
        windows[slot].x = (int)screen_width - windows[slot].width - 8;
    windows[slot].restore_x = windows[slot].x;
    windows[slot].restore_y = windows[slot].y;
    windows[slot].restore_width = windows[slot].width;
    windows[slot].restore_height = windows[slot].height;
    z_order[z_count++] = slot;
    active_window = slot;
    dirty = 1;
    return slot;
}

/*
 * Abre (ou restaura) o programa escolhido no dock. Se o F5 tinha
 * minimizado essa janela, volta exactamente a ela (com o volume e a pasta
 * onde o utilizador estava); so abre uma janela nova quando nao ha nada
 * para restaurar.
 */
static void dock_open_app(enum app_kind app)
{
    if (app < 0 || app >= APP_KIND_COUNT)
        return;
    if (dock_restore_slot >= 0 && windows[dock_restore_slot].open &&
        windows[dock_restore_slot].app == app) {
        int slot = dock_restore_slot;

        /* Restaurar uma janela minimizada nao passa por open_window(), pelo
         * que o uso e contado aqui (nos dois caminhos conta uma vez so). */
        dock_note_use(app);
        dock_restore_slot = -1;
        raise_window(slot);
        dirty = 1;
        return;
    }
    open_window(app);
}

/*
 * Reencontra o indice da letra do submenu na faixa atual. O uso reordena
 * `dock_letters` a cada programa aberto, pelo que o submenu aberto tem de
 * seguir a LETRA e nao a posicao onde ela estava quando foi aberto.
 */
static int dock_menu_sync(void)
{
    int i;

    if (dock_menu_symbol == '\0')
        return -1;
    for (i = 0; i < dock_letter_count; i++) {
        if (dock_letters[i] == dock_menu_symbol) {
            dock_menu_letter = i;
            return i;
        }
    }
    dock_menu_letter = -1;
    return -1;
}

/* Abre o submenu vertical (para cima) da letra `letter_index` da faixa. */
static void dock_open_menu(int letter_index)
{
    if (letter_index < 0 || letter_index >= dock_letter_count)
        return;
    if (dock_letter_rows(dock_letters[letter_index]) <= 0)
        return;
    dock_menu_letter = letter_index;
    dock_menu_symbol = dock_letters[letter_index];
    dock_menu_index = 0;
    dirty = 1;
}

static void dock_close_menu(void)
{
    if (dock_menu_letter < 0 && dock_menu_symbol == '\0')
        return;
    dock_menu_letter = -1;
    dock_menu_symbol = '\0';
    dock_menu_index = 0;
    dirty = 1;
}

/*
 * Abre a linha realcada do submenu aberto. Devolve 1 quando abriu alguma
 * coisa (o chamador larga a entrada), 0 quando o submenu nao estava aberto.
 */
static int dock_menu_activate(void)
{
    int kind;

    if (dock_menu_sync() < 0)
        return 0;
    kind = dock_menu_kind(dock_menu_symbol, dock_menu_index);
    if (kind < 0) {
        dock_close_menu();
        return 1;
    }
    dock_close_menu();
    dock_open_app((enum app_kind)kind);
    return 1;
}

/* Desloca a faixa de letras em `step` posicoes (setas "<" e ">"). */
static void dock_page_by(int step)
{
    int maximum = dock_letter_count - DOCK_VISIBLE_LETTERS;

    if (maximum < 0)
        maximum = 0;
    dock_letter_page += step;
    if (dock_letter_page < 0)
        dock_letter_page = 0;
    if (dock_letter_page > maximum)
        dock_letter_page = maximum;
    dirty = 1;
}

/* O dock pode registar a abertura do modal antes da definicao mais abaixo. */
static void desktop_boot_log(const char *format, ...);

/*
 * Geometria da faixa do dock. Fica num sitio so porque o desenho, o clique
 * e o submenu tem de apontar exactamente aos mesmos pixeis.
 */
static void dock_geometry(int *bar_x, int *bar_y, int *bar_width)
{
    int shown = dock_letter_count - dock_letter_page;
    int width;

    if (shown < 0)
        shown = 0;
    if (shown > DOCK_VISIBLE_LETTERS)
        shown = DOCK_VISIBLE_LETTERS;
    width = 2 * DOCK_ARROW_WIDTH + shown * DOCK_LETTER_WIDTH + 16;
    if (width < DOCK_MIN_WIDTH)
        width = DOCK_MIN_WIDTH;
    if (bar_x != NULL)
        *bar_x = ((int)screen_width - width) / 2;
    if (bar_y != NULL)
        *bar_y = (int)screen_height - 66;
    if (bar_width != NULL)
        *bar_width = width;
}

/* X do botao da letra na posicao `slot` da faixa visivel. */
static int dock_letter_x(int slot)
{
    int bar_x;

    dock_geometry(&bar_x, NULL, NULL);
    return bar_x + DOCK_ARROW_WIDTH + 8 + slot * DOCK_LETTER_WIDTH;
}

/* Cor do botao da letra: a do primeiro programa com essa inicial. */
static uint32_t dock_letter_color(char letter)
{
    int i;

    for (i = 0; i < APP_KIND_COUNT; i++) {
        if (app_catalog[i].letter == letter)
            return app_catalog[i].color;
    }
    return 0x475569;
}

/*
 * Garante que a letra com foco (teclado) esta dentro da faixa visivel,
 * empurrando a pagina se for preciso. Sem isto, o TAB podia focar uma letra
 * que o utilizador nao ve.
 */
static void dock_focus_visible(void)
{
    if (dock_focus_index < 0)
        return;
    if (dock_focus_index < dock_letter_page)
        dock_letter_page = dock_focus_index;
    if (dock_focus_index >= dock_letter_page + DOCK_VISIBLE_LETTERS)
        dock_letter_page = dock_focus_index - DOCK_VISIBLE_LETTERS + 1;
    if (dock_letter_page < 0)
        dock_letter_page = 0;
}

/*
 * Foco numa letra do dock: a pagina acompanha e o submenu dessa letra abre
 * logo. E o que faltava -- antes as setas so moviam o foco e era preciso
 * ENTER para ver o submenu. Agora selecionar (rato, TAB ou setas) abre o
 * submenu, e navegar de letra em letra vai trocando de submenu.
 */
static void dock_focus_letter(int index)
{
    if (dock_letter_count <= 0) {
        dock_focus_index = -1;
        dock_close_menu();
        return;
    }
    index %= dock_letter_count;
    if (index < 0)
        index += dock_letter_count;
    dock_focus_index = index;
    dock_focus_visible();
    dock_open_menu(index);
}

/*
 * Rato sobre a faixa de letras: o foco segue o ponteiro e, se ja houver um
 * submenu aberto, ele troca para a letra debaixo do rato (sem clique).
 * Devolve 1 quando o ponteiro esta sobre uma letra.
 */
static int dock_hover_update(void)
{
    int bar_x;
    int bar_y;
    int bar_width;
    int slot;
    int letter_index;

    dock_geometry(&bar_x, &bar_y, &bar_width);
    if (cursor_y < bar_y || cursor_y >= bar_y + DOCK_BAR_HEIGHT)
        return 0;
    if (cursor_x < bar_x + DOCK_ARROW_WIDTH + 8 ||
        cursor_x >= bar_x + bar_width - DOCK_ARROW_WIDTH - 8)
        return 0;
    slot = (cursor_x - (bar_x + DOCK_ARROW_WIDTH + 8)) / DOCK_LETTER_WIDTH;
    letter_index = dock_letter_page + slot;
    if (letter_index < 0 || letter_index >= dock_letter_count)
        return 0;
    if (dock_focus_index != letter_index)
        dock_focus_index = letter_index;
    if (dock_menu_symbol != '\0' &&
        dock_letters[letter_index] != dock_menu_symbol)
        dock_open_menu(letter_index);
    return 1;
}

/*
 * Caixa do submenu do dock, ja na posicao final: abre PARA CIMA a partir do
 * botao da letra. Devolve 0 quando nao ha submenu aberto.
 */
static int dock_menu_box(int *panel_x, int *panel_y, int *panel_width,
    int *panel_height)
{
    int bar_y;
    int slot;
    int rows;
    int width;
    int height;
    int x;
    int y;

    if (dock_menu_sync() < 0)
        return 0;
    rows = dock_letter_rows(dock_menu_symbol);
    if (rows <= 0)
        return 0;
    dock_geometry(NULL, &bar_y, NULL);
    slot = dock_menu_letter - dock_letter_page;
    width = DOCK_MENU_WIDTH;
    height = 26 + rows * DOCK_MENU_ROW_HEIGHT + 22;
    x = dock_letter_x(slot);
    if (x + width > (int)screen_width - 8)
        x = (int)screen_width - 8 - width;
    if (x < 8)
        x = 8;
    y = bar_y - 8 - height;
    if (y < 34)
        y = 34;
    if (panel_x != NULL)
        *panel_x = x;
    if (panel_y != NULL)
        *panel_y = y;
    if (panel_width != NULL)
        *panel_width = width;
    if (panel_height != NULL)
        *panel_height = height;
    return 1;
}

/*
 * Abre o modal que reinicia ou desliga. Arma os DOIS relogios: o de parede
 * (time()) e o de recurso (ticks de 50 ms). Sem o segundo, uma maquina sem
 * RTC ficava com time() a devolver -1, o contador parado e o reset nunca
 * saia -- era o defeito do modal.
 */
static void restart_open_modal(const char *origin)
{
    restart_modal_active = 1;
    restart_focus = 0;
    restart_started_at = time(NULL);
    if (restart_started_at == (time_t)-1)
        restart_started_at = (time_t)0;
    restart_ticks_left = RESTART_TOTAL_TICKS;
    restart_tick_pending = 0;
    restart_last_shown = (time_t)-1;
    dirty = 1;
    desktop_boot_log("modal de reinicio aberto por %s (10 s)", origin);
}

static void close_window(int slot)
{
    int i;
    for (i = 0; i < z_count; i++) {
        if (z_order[i] == slot) {
            for (; i + 1 < z_count; i++)
                z_order[i] = z_order[i + 1];
            z_count--;
            break;
        }
    }
    windows[slot].open = 0;
    if (windows[slot].app == APP_FILES) {
        /* Fechar o Eolita grava o cache do disco (o at_wini/ahci so mandam o
         * FLUSH CACHE no close do dispositivo ou a pedido) e liberta o volume
         * e o descritor, para o proximo Eolita montar de fresco. */
        eolite_close_volume(slot);
    }
    active_window = z_count > 0 ? z_order[z_count - 1] : -1;
    dirty = 1;
}

static void toggle_maximize(int slot)
{
    struct app_window *window = &windows[slot];
    if (!window->maximized) {
        window->restore_x = window->x;
        window->restore_y = window->y;
        window->restore_width = window->width;
        window->restore_height = window->height;
        window->x = 8;
        window->y = 38;
        window->width = (int)screen_width - 16;
        window->height = (int)screen_height - 126;
        window->maximized = 1;
    } else {
        window->x = window->restore_x;
        window->y = window->restore_y;
        window->width = window->restore_width;
        window->height = window->restore_height;
        window->maximized = 0;
    }
    dirty = 1;
}

/* ------------------- Desenho do Player de audio -------------------------- */
/*
 * Lista de faixas da pasta de sons a esquerda e, a direita, o transporte
 * (anterior / play-pausa / stop / seguinte), a barra de progresso com os
 * tempos e a barra de volume. Tudo o que estes botoes fazem e escrever um
 * comando no fifo do /usr/bin/player.
 */

/* Milisegundos para "m:ss". */
static void player_format_time(int milliseconds, char *buffer, size_t size)
{
    int seconds = milliseconds / 1000;

    if (seconds < 0)
        seconds = 0;
    snprintf(buffer, size, "%d:%02d", seconds / 60, seconds % 60);
}

/* Barra com moldura: `percent` de 0 a 100. */
static void player_draw_bar(int x, int y, int width, int height, int percent,
    uint32_t color)
{
    int filled;

    if (percent < 0)
        percent = 0;
    if (percent > 100)
        percent = 100;
    fill_rect(x, y, width, height, rgb(226, 232, 240));
    filled = width * percent / 100;
    if (filled > 0)
        fill_rect(x, y, filled, height, color);
    /* Moldura: quatro linhas finas (nao ha helper de contorno). */
    fill_rect(x, y, width, 1, rgb(148, 163, 184));
    fill_rect(x, y + height - 1, width, 1, rgb(148, 163, 184));
    fill_rect(x, y, 1, height, rgb(148, 163, 184));
    fill_rect(x + width - 1, y, 1, height, rgb(148, 163, 184));
}

static void draw_player(struct app_window *window)
{
    int x = window->x + 20;
    int y = window->y + TITLE_HEIGHT + 16;
    int panel = x + 258;
    int panel_width = window->width - 296;
    char line[128];
    char position[16];
    char duration[16];
    int index;
    int percent = 0;
    int playing;

    if (panel_width < 120)
        panel_width = 120;
    draw_text(x, y, "PLAYER DE AUDIO", rgb(190, 24, 93), 1);
    snprintf(line, sizeof(line), "Pasta: %s", PLAYER_LIBRARY);
    draw_text(x, y + 18, line, rgb(100, 116, 139), 1);
    if (window->player_state[0] == '\0')
        draw_text(x, y + 36, "Estado: parado (clique em play)",
            rgb(100, 116, 139), 1);
    else {
        snprintf(line, sizeof(line), "Estado: %s", window->player_state);
        draw_text(x, y + 36, line, rgb(100, 116, 139), 1);
    }
    if (window->player_message[0] != '\0') {
        /* A mensagem vive na coluna da lista: corta-se em vez de invadir o
         * painel do transporte (que comeca em x+258). */
        char short_message[41];

        snprintf(short_message, sizeof(short_message), "%.40s",
            window->player_message);
        draw_text(x, y + 54, short_message, rgb(190, 24, 93), 1);
    }

    draw_text(x, y + 78, "FAIXAS", rgb(30, 41, 59), 1);
    for (index = 0; index < PLAYER_ROWS; index++) {
        int item = window->player_scroll + index;
        int row_y = y + 96 + index * 14;

        if (item >= player_list_count)
            break;
        if (item == window->player_selected)
            fill_rect(x - 4, row_y - 3, 240, 13, rgb(252, 231, 243));
        if (window->player_index == item)
            draw_text(x - 2, row_y, ">", rgb(190, 24, 93), 1);
        draw_text(x + 8, row_y, player_list[item],
            item == window->player_selected ? rgb(131, 24, 67) :
            rgb(51, 65, 85), 1);
    }
    if (player_list_count == 0)
        draw_text(x, y + 96, "(sem ficheiros .wav na pasta)",
            rgb(148, 163, 184), 1);

    draw_button(panel, window->y + TITLE_HEIGHT + PLAYER_BUTTON_Y,
        PLAYER_BUTTON_W, PLAYER_BUTTON_H, "|<", rgb(71, 85, 105));
    playing = strcmp(window->player_state, "tocando") == 0;
    draw_button(panel + PLAYER_BUTTON_W + PLAYER_BUTTON_GAP,
        window->y + TITLE_HEIGHT + PLAYER_BUTTON_Y, PLAYER_BUTTON_W,
        PLAYER_BUTTON_H, playing ? "PAUSA" : "PLAY", rgb(190, 24, 93));
    draw_button(panel + 2 * (PLAYER_BUTTON_W + PLAYER_BUTTON_GAP),
        window->y + TITLE_HEIGHT + PLAYER_BUTTON_Y, PLAYER_BUTTON_W,
        PLAYER_BUTTON_H, "STOP", rgb(71, 85, 105));
    draw_button(panel + 3 * (PLAYER_BUTTON_W + PLAYER_BUTTON_GAP),
        window->y + TITLE_HEIGHT + PLAYER_BUTTON_Y, PLAYER_BUTTON_W,
        PLAYER_BUTTON_H, ">|", rgb(71, 85, 105));

    if (window->player_duration_ms > 0)
        percent = window->player_position_ms * 100 /
            window->player_duration_ms;
    player_format_time(window->player_position_ms, position, sizeof(position));
    player_format_time(window->player_duration_ms, duration, sizeof(duration));
    snprintf(line, sizeof(line), "%s / %s   (%d%%)", position, duration,
        percent);
    draw_text(panel, y + 58, line, rgb(51, 65, 85), 1);
    snprintf(line, sizeof(line), "Faixa %d de %d", window->player_index + 1,
        window->player_count > 0 ? window->player_count : player_list_count);
    draw_text(panel + panel_width - (int)strlen(line) * 6, y + 58, line,
        rgb(100, 116, 139), 1);
    player_draw_bar(panel, y + 74, panel_width, 10, percent,
        rgb(219, 39, 119));

    snprintf(line, sizeof(line), "Volume %d%%%s", window->player_volume,
        window->player_muted ? " (mudo)" : "");
    draw_text(panel, y + 98, line, rgb(51, 65, 85), 1);
    draw_button(panel, y + 114, 22, 18, "-", rgb(71, 85, 105));
    player_draw_bar(panel + 28, y + 118, panel_width - 60, 10,
        window->player_muted ? 0 : window->player_volume, rgb(22, 163, 74));
    draw_button(panel + panel_width - 26, y + 114, 22, 18, "+",
        rgb(71, 85, 105));
    draw_text(panel, y + 140,
        "Setas: volume/fx   Espaco: play   S: stop   N/P: seguinte/anterior",
        rgb(148, 163, 184), 1);
    if (window->player_log[0] != '\0') {
        char log_line[128];

        snprintf(log_line, sizeof(log_line), "log: %.96s", window->player_log);
        draw_text(x, y + 160, log_line, rgb(120, 113, 108), 1);
    }
}

/* Cliques na janela do Player: faixas, transporte, progresso e volume. */
static void player_click(struct app_window *window, int local_x, int y,
    int content_y)
{
    int panel = window->x + 20 + 258;
    int panel_width = window->width - 296;
    int button_y = content_y + PLAYER_BUTTON_Y;
    int index;

    if (panel_width < 120)
        panel_width = 120;
    for (index = 0; index < PLAYER_ROWS; index++) {
        int item = window->player_scroll + index;
        int row_y = content_y + 16 + 96 + index * 14;

        if (item >= player_list_count)
            break;
        if (y >= row_y - 4 && y <= row_y + 11) {
            char command[192];

            window->player_selected = item;
            window->player_index = item;
            /* "once <ficheiro>": toca esta faixa e para (o player fica vivo). */
            snprintf(command, sizeof(command), "once %s/%s", PLAYER_LIBRARY,
                player_list[item]);
            player_command(command);
            snprintf(window->player_message, sizeof(window->player_message),
                "a tocar %s", player_list[item]);
            dirty = 1;
            return;
        }
    }
    if (y >= button_y && y <= button_y + PLAYER_BUTTON_H) {
        int offset = local_x - (panel - window->x);

        if (offset >= 0) {
            player_ensure_running();
            if (offset < PLAYER_BUTTON_W)
                player_command("prev");
            else if (offset < 2 * (PLAYER_BUTTON_W + PLAYER_BUTTON_GAP))
                player_command(strcmp(window->player_state, "tocando") == 0 ?
                    "pause" : "play");
            else if (offset < 3 * (PLAYER_BUTTON_W + PLAYER_BUTTON_GAP))
                player_command("stop");
            else if (offset < 4 * (PLAYER_BUTTON_W + PLAYER_BUTTON_GAP))
                player_command("next");
            window->player_message[0] = '\0';
            dirty = 1;
            return;
        }
    }
    if (y >= content_y + 16 + 74 && y <= content_y + 16 + 88) {
        int offset = local_x - (panel - window->x);
        char command[48];

        if (offset >= 0 && offset <= panel_width &&
            window->player_duration_ms > 0) {
            int seek = offset * window->player_duration_ms /
                (panel_width ? panel_width : 1);

            snprintf(command, sizeof(command), "seek %d", seek);
            player_command(command);
            dirty = 1;
        }
        return;
    }
    if (y >= content_y + 16 + 112 && y <= content_y + 16 + 136) {
        int offset = local_x - (panel - window->x);
        char command[48];
        int value = window->player_volume;

        if (offset >= 0) {
            if (offset < 26)
                value -= 5;
            else if (offset > panel_width - 30)
                value += 5;
            else if (panel_width > 60)
                value = (offset - 28) * 100 / (panel_width - 60);
            if (value < 0)
                value = 0;
            if (value > 100)
                value = 100;
            snprintf(command, sizeof(command), "vol %d", value);
            player_ensure_running();
            player_command(command);
            som_volume = value;
            som_muted = 0;
            som_volume_apply();
            window->player_volume = value;
            window->player_muted = 0;
            dirty = 1;
        }
        return;
    }
    (void)local_x;
}

static void draw_home(struct app_window *window)
{
    int x = window->x + 24;
    int y = window->y + TITLE_HEIGHT + 22;
    draw_text(x, y, "BEM-VINDO AO GIROTRON", rgb(30, 41, 59), 2);
    draw_text(x, y + 38, "GIROTRON - DESKTOP EXPERIMENTAL",
        rgb(71, 85, 105), 1);
    draw_text(x, y + 68, "Use o dock para abrir aplicativos.",
        rgb(71, 85, 105), 1);
    draw_text(x, y + 90, "Arraste a barra de titulo para mover.",
        rgb(71, 85, 105), 1);
    draw_text(x, y + 112, "Os botoes coloridos controlam a janela.",
        rgb(71, 85, 105), 1);
    draw_text(x, y + 134, "Teclado: TAB/setas navega; ENTER abre; ESC retona.",
        rgb(71, 85, 105), 1);
    draw_text(x, y + 156, "F5 minimiza; F6 maximiza/restaura janela.",
        rgb(71, 85, 105), 1);
    draw_text(x, y + 180, "HDC  - busca vetorial", rgb(37, 99, 235), 1);
    draw_text(x, y + 202, "DOCS - arquivos de texto", rgb(37, 99, 235), 1);
    draw_text(x, y + 224, "TERM - console GiroTron no terminal serial",
        rgb(37, 99, 235), 1);
    draw_text(x, y + 246, "DISK - persistencia HDC",
        rgb(15, 118, 110), 1);
}

static void draw_memory(struct app_window *window)
{
    int x = window->x + 18;
    int y = window->y + TITLE_HEIGHT + 16;
    int limit_x = window->x + window->width - WINDOW_PAD_X;
    int input_width = window->width - 36;
    int text_y = y + 108;
    char status[96];

    fill_rect(x, y, input_width, 28, rgb(241, 245, 249));
    /*
     * A consulta e o resultado sao texto do utilizador (ate 240 caracteres):
     * passam por paragrafos, logo ficam SEMPRE dentro da janela -- a consulta
     * corta na margem (campo de uma linha) e o resultado continua nas linhas
     * seguintes.
     */
    (void)draw_text_paragraph(x + 8, y + 8, x + input_width - 8,
        window->query[0] != '\0' ? window->query : "Digite uma busca...",
        window->query[0] != '\0' ? rgb(15, 23, 42) : rgb(100, 116, 139), 1,
        13, 1);
    if (window->memory_focus == MEMORY_FOCUS_QUERY)
        draw_focus_outline(x, y, input_width, 28, rgb(37, 99, 235));
    draw_button(x, y + 40, 112, 30, "BUSCAR",
        window->memory_lean_mode ? rgb(100, 116, 139) : rgb(37, 99, 235));
    draw_button(x + 122, y + 40, 122, 30, "APRENDER",
        window->memory_lean_mode ? rgb(13, 148, 136) : rgb(100, 116, 139));
    if (window->memory_focus == MEMORY_FOCUS_SEARCH)
        draw_focus_outline(x, y + 40, 112, 30, rgb(255, 255, 255));
    else if (window->memory_focus == MEMORY_FOCUS_LEARN)
        draw_focus_outline(x + 122, y + 40, 122, 30, rgb(255, 255, 255));
    draw_text(x, y + 88, window->memory_lean_mode ?
        "MODO: APRENDER" : "MODO: BUSCAR", rgb(30, 41, 59), 1);
    if (window->result[0] != '\0') {
        text_y = draw_text_paragraph(x, text_y, limit_x, window->result,
            rgb(30, 41, 59), 1, 13, 0);
    } else {
        snprintf(status, sizeof(status),
            "Memoria persistente HDC/SDM - ate %d caracteres",
            GIROTRON_HDC_MAX_TEXT);
        text_y = draw_text_paragraph(x, text_y, limit_x, status,
            rgb(71, 85, 105), 1, 13, 0);
    }
    /* A dica fica DEPOIS do texto: nunca e escrita por cima do resultado. */
    (void)draw_text_paragraph(x, text_y + 8, limit_x,
        "TAB/esq-dir: foco; cima/baixo: modo; ENTER ativa.",
        rgb(71, 85, 105), 1, 13, 0);
}

/* ---------------------------- Edicao / teclado --------------------------- */

static char key_to_char(uint16_t code);

static void eolite_begin_name(struct app_window *window, int action,
    const char *initial)
{
    window->eolite_action = action;
    window->eolite_mode = EOLITE_MODE_NAME;
    snprintf(window->eolite_input, sizeof(window->eolite_input), "%s",
        initial != NULL ? initial : "");
    window->eolite_input_length = (int)strlen(window->eolite_input);
}

/* Codigo de erro -> texto curto, para as mensagens do Eolita. */
static const char *eolite_error_text(int code)
{
    switch (code) {
    case 0:
        return "ok";
    case -EROFS:
        return "somente leitura (NTFS: F8 monta em escrita)";
    case -EACCES:
        return "sem permissao de escrita no dispositivo";
    case -ENOSPC:
        return "sem espaco (ou indice do diretorio cheio)";
    case -ENOTSUP:
        return "nao suportado nesta versao";
    case -ENOENT:
        return "nao existe";
    case -EEXIST:
        return "ja existe";
    case -ENOTEMPTY:
        return "pasta nao vazia";
    case -EISDIR:
        return "e uma pasta";
    case -ENOTDIR:
        return "nao e uma pasta";
    case -EIO:
        return "erro de E/S no dispositivo";
    case -ENOMEM:
        return "sem memoria";
    case -ERANGE:
        return "valor fora do intervalo (volume grande demais)";
    case -EINVAL:
        return "pedido invalido";
    case -ENAMETOOLONG:
        return "nome demasiado longo";
    default:
        return "erro";
    }
}

static void eolite_apply_name(struct app_window *window, int slot)
{
    int result = 0;

    if (window->eolite_input[0] == '\0') {
        window->eolite_mode = EOLITE_MODE_LIST;
        return;
    }
    if (window->eolite_action == 4) {
        char target[EOLITE_NAME_MAX];

        snprintf(target, sizeof(target), "%s", window->eolite_input);
        window->eolite_mode = EOLITE_MODE_LIST;
        eolite_goto(window, slot, target);
        return;
    }
    if (window->eolite_action == 1) {
        eolite_item_t *item = eolite_selected_item(window, slot);

        if (item != NULL)
            result = eolite_rename_item(window, slot, item->name,
                window->eolite_input);
    } else if (window->eolite_action == 2) {
        result = eolite_mkdir_item(window, slot, window->eolite_input);
    } else if (window->eolite_action == 3) {
        result = eolite_create_file(window, slot, window->eolite_input);
    }
    eolite_flush_volume(window, slot);
    if (result < 0 && eolite_ntfs_reason(slot)[0] != '\0')
        snprintf(window->eolite_message, sizeof(window->eolite_message),
            "%s: %d (%s) - %s", window->eolite_input, result,
            eolite_error_text(result), eolite_ntfs_reason(slot));
    else
        snprintf(window->eolite_message, sizeof(window->eolite_message),
            "%s: %d (%s)", window->eolite_input, result,
            result == 0 ? "gravado no disco" : eolite_error_text(result));
    window->eolite_mode = EOLITE_MODE_LIST;
    window->eolite_needs_refresh = 1;
}

static void eolite_delete_selected(struct app_window *window, int slot)
{
    eolite_item_t *item = eolite_selected_item(window, slot);
    int result;

    window->eolite_mode = EOLITE_MODE_LIST;
    if (item == NULL || strcmp(item->name, "..") == 0)
        return;
    result = eolite_remove_item(window, slot, item->name);
    eolite_flush_volume(window, slot);
    snprintf(window->eolite_message, sizeof(window->eolite_message),
        "apagar %s: %d (%s)", item->name, result,
        result == 0 ? "gravado no disco" : eolite_error_text(result));
    window->eolite_needs_refresh = 1;
}

static int eolite_item_is_directory(const eolite_item_t *item)
{
    return item != NULL && (item->attr & GFAT_ATTR_DIRECTORY) != 0;
}

static void eolite_edit_key(struct app_window *window, int slot, int code,
    char ch)
{
    if (code == INPUT_KEY_F4) {
        int result = eolite_write_text(window, slot, window->eolite_input,
            window->eolite_text, window->eolite_text_length);

        eolite_flush_volume(window, slot);
        snprintf(window->eolite_message, sizeof(window->eolite_message),
            "gravar %s: %d (%s)", window->eolite_input, result,
            result < 0 ? eolite_error_text(result) : "gravado no disco");
        window->eolite_mode = EOLITE_MODE_LIST;
        window->eolite_needs_refresh = 1;
        return;
    }
    if (code == INPUT_KEY_ENTER) {
        if (window->eolite_text_length < EOLITE_TEXT_MAX - 1) {
            window->eolite_text[window->eolite_text_length++] = '\n';
            window->eolite_text[window->eolite_text_length] = '\0';
        }
        return;
    }
    if (code == INPUT_KEY_BACKSPACE) {
        if (window->eolite_text_length > 0) {
            window->eolite_text_length--;
            window->eolite_text[window->eolite_text_length] = '\0';
        }
        return;
    }
    if (code == INPUT_KEY_SPACEBAR) {
        if (window->eolite_text_length < EOLITE_TEXT_MAX - 1) {
            window->eolite_text[window->eolite_text_length++] = ' ';
            window->eolite_text[window->eolite_text_length] = '\0';
        }
        return;
    }
    if (code == INPUT_KEY_F11) {
        /*
         * Colar o clipboard (texto do console/sonda, ou o que F12 copiou de
         * outro ficheiro) no ficheiro que esta a ser editado. No modo EDIT o
         * F11 nao fazia nada -- era por isso que "colar dentro do ficheiro"
         * falhava.
         */
        int fd = open(CONSOLE_CLIPBOARD_PATH, O_RDONLY);
        char clip[EOLITE_COPY_BUFFER];
        ssize_t got;

        if (fd < 0) {
            snprintf(window->eolite_message,
                sizeof(window->eolite_message), "sem clipboard para colar");
            return;
        }
        got = read(fd, clip, sizeof(clip));
        close(fd);
        if (got <= 0) {
            snprintf(window->eolite_message,
                sizeof(window->eolite_message),
                got < 0 ? "erro ao ler o clipboard" : "clipboard vazio");
            return;
        }
        {
            int room = EOLITE_TEXT_MAX - 1 - window->eolite_text_length;
            int copy = (int)got;

            if (copy > room)
                copy = room;
            if (copy > 0) {
                memcpy(window->eolite_text + window->eolite_text_length,
                    clip, (size_t)copy);
                window->eolite_text_length += copy;
                window->eolite_text[window->eolite_text_length] = '\0';
            }
            snprintf(window->eolite_message,
                sizeof(window->eolite_message), "colado %d bytes", copy);
        }
        return;
    }
    if (ch != '\0' && window->eolite_text_length < EOLITE_TEXT_MAX - 1) {
        window->eolite_text[window->eolite_text_length++] = ch;
        window->eolite_text[window->eolite_text_length] = '\0';
    }
}

/* --------------------- Volumes, listagem e ficheiros --------------------- */

/* ------------------- Teclado (modo lista e encaminhamento) --------------- */

static void eolite_list_key(struct app_window *window, int slot, int code,
    char ch)
{
    eolite_item_t *item = eolite_selected_item(window, slot);

    /*
     * Foco no contentor das unidades montadas (painel "Goto"): as setas
     * percorrem as fontes (RAM-disk, ambiente de trabalho, HD c0dNpM...),
     * ENTER abre/monta a escolhida e TAB volta a lista de ficheiros. E o
     * caminho de teclado para chegar as particoes sem rato.
     */
    if (window->eolite_focus == EOLITE_FOCUS_SOURCES) {
        int max_scroll;

        switch (code) {
        case INPUT_KEY_TAB:
        case INPUT_KEY_ESCAPE:
            window->eolite_focus = EOLITE_FOCUS_LIST;
            return;
        case INPUT_KEY_UP_ARROW:
            window->eolite_source--;
            break;
        case INPUT_KEY_DOWN_ARROW:
            window->eolite_source++;
            break;
        case INPUT_KEY_PAGE_UP:
            window->eolite_source -= eolite_goto_rows(window);
            break;
        case INPUT_KEY_PAGE_DOWN:
            window->eolite_source += eolite_goto_rows(window);
            break;
        case INPUT_KEY_HOME:
            window->eolite_source = 0;
            break;
        case INPUT_KEY_END:
            window->eolite_source = eolite_source_count - 1;
            break;
        case INPUT_KEY_ENTER:
            /* Monta/abre a unidade escolhida. */
            if (eolite_source_count > 0 &&
                window->eolite_source >= 0 &&
                window->eolite_source < eolite_source_count) {
                eolite_depth[slot] = 0;
                eolite_open_source(window, slot);
                window->eolite_selected = 0;
                window->eolite_scroll = 0;
                window->eolite_needs_refresh = 1;
                window->eolite_focus = EOLITE_FOCUS_LIST;
            }
            return;
        default:
            return;
        }
        if (window->eolite_source < 0)
            window->eolite_source = 0;
        if (window->eolite_source >= eolite_source_count)
            window->eolite_source =
                eolite_source_count > 0 ? eolite_source_count - 1 : 0;
        /* Manter a unidade escolhida visivel dentro do painel. */
        max_scroll = eolite_source_count - eolite_goto_rows(window);
        if (max_scroll < 0)
            max_scroll = 0;
        if (window->eolite_source < window->eolite_source_scroll)
            window->eolite_source_scroll = window->eolite_source;
        if (window->eolite_source >=
            window->eolite_source_scroll + eolite_goto_rows(window))
            window->eolite_source_scroll =
                window->eolite_source - eolite_goto_rows(window) + 1;
        if (window->eolite_source_scroll > max_scroll)
            window->eolite_source_scroll = max_scroll;
        if (window->eolite_source_scroll < 0)
            window->eolite_source_scroll = 0;
        return;
    }

    switch (code) {
    case INPUT_KEY_UP_ARROW:
        window->eolite_selected--;
        break;
    case INPUT_KEY_DOWN_ARROW:
        window->eolite_selected++;
        break;
    case INPUT_KEY_PAGE_UP:
        window->eolite_selected -= eolite_list_rows(window);
        break;
    case INPUT_KEY_PAGE_DOWN:
        window->eolite_selected += eolite_list_rows(window);
        break;
    case INPUT_KEY_HOME:
        window->eolite_selected = 0;
        break;
    case INPUT_KEY_END:
        window->eolite_selected = window->eolite_count - 1;
        break;
    case INPUT_KEY_ENTER:
        eolite_enter(window, slot);
        break;
    case INPUT_KEY_BACKSPACE:
        eolite_go_up(window, slot);
        break;
    case INPUT_KEY_F1:
        window->eolite_needs_refresh = 1;
        break;
    case INPUT_KEY_F2:
        if (item != NULL && strcmp(item->name, "..") != 0)
            eolite_begin_name(window, 1, item->name);
        break;
    case INPUT_KEY_F3:
    case INPUT_KEY_F4:
        if (item != NULL && !eolite_item_is_directory(item)) {
            /* Imagem: F3/F4 abrem o visor de imagem (nao ha edicao de
             * binario). */
            if (eolite_image_is_name(item->name)) {
                const char *note = NULL;

                if (eolite_image_load(window, slot, item, &note) == 0) {
                    snprintf(window->eolite_input,
                        sizeof(window->eolite_input), "%s", item->name);
                    window->eolite_input_length =
                        (int)strlen(window->eolite_input);
                    window->eolite_mode = EOLITE_MODE_PREVIEW;
                    window->eolite_image_view = 1;
                    window->eolite_text_row = 0;
                    snprintf(window->eolite_message,
                        sizeof(window->eolite_message),
                        "%s: %dx%d (F3 volta)", item->name,
                        eolite_image_width, eolite_image_height);
                } else {
                    snprintf(window->eolite_message,
                        sizeof(window->eolite_message), "%s",
                        note != NULL ? note : "imagem invalida");
                }
                break;
            }
            if (eolite_read_text(window, slot, item) >= 0) {
                snprintf(window->eolite_input,
                    sizeof(window->eolite_input), "%s", item->name);
                window->eolite_input_length =
                    (int)strlen(window->eolite_input);
                window->eolite_mode = code == INPUT_KEY_F4 ?
                    EOLITE_MODE_EDIT : EOLITE_MODE_PREVIEW;
            } else {
                snprintf(window->eolite_message,
                    sizeof(window->eolite_message), "erro ao ler %s",
                    item->name);
            }
        }
        break;
    case INPUT_KEY_F5:
        /* GiroTron 2026-12-13 (sec. 47): o F5 e o ponto que varre o USB. */
        eolite_diag_scan_usb = 1;
        /* F5 = sonda completa a pedido (todas as unidades, com montagem e
         * espaco livre). 2026-12-20: fora do F5 nada disso corre. */
        eolite_diag_full = 1;
        eolite_diag_target[0] = '\0';
        /* Atualizar a listagem *e* forcar o disco a gravar o que ainda esta no
         * cache (FLUSH CACHE); a atualizacao tambem volta a procurar unidades. */
        eolite_flush_volume(window, slot);
        /*
         * Voltar a procurar unidades: um pendrive ligado depois de o Eolita
         * abrir so aparece no Goto depois de uma nova varredura. A varredura
         * corre no filho da sonda (o pai nao abre nem lista /dev: e IPC para o
         * devman e pode bloquear -- regra R3), que anuncia o que encontrar.
         */
        eolite_diag_start();
        window->eolite_needs_refresh = 1;
        snprintf(window->eolite_message, sizeof(window->eolite_message),
            "fontes/lista atualizadas; cache gravado (FLUSH CACHE)");
        break;
    case INPUT_KEY_F6:
        eolite_begin_name(window, 2, "NOVA PASTA");
        break;
    case INPUT_KEY_F7:
        eolite_begin_name(window, 3, "novo.txt");
        break;
    case INPUT_KEY_F8:
        /* Pedido explicito de escrita num volume NTFS (o de arranque nunca). */
        eolite_ntfs_request_write(window, slot);
        break;
    case INPUT_KEY_DELETE:
        if (item != NULL && strcmp(item->name, "..") != 0) {
            window->eolite_mode = EOLITE_MODE_CONFIRM;
            snprintf(window->eolite_message, sizeof(window->eolite_message),
                "apagar %s? (s/n)", item->name);
        }
        break;
    case INPUT_KEY_F9:
    case INPUT_KEY_F10:
        if (item != NULL && strcmp(item->name, "..") != 0) {
            window->eolite_clipboard_cut = code == INPUT_KEY_F10;
            eolite_copy_selected(window, item);
        }
        break;
    case INPUT_KEY_F11:
        /* Sem nada marcado no Eolita, F11 escreve o clipboard do console (o
         * relatorio da sonda) na pasta atual. */
        if (window->eolite_clipboard[0] == '\0')
            eolite_paste_clipboard_text(window, slot);
        else
            eolite_paste_run(window, slot);
        break;
    case INPUT_KEY_F12:
        /* Copia o texto do ficheiro marcado para o clipboard do sistema. */
        eolite_copy_text_clipboard(window, slot);
        break;
    default:
        if (ch == 'c' && item != NULL && strcmp(item->name, "..") != 0) {
            window->eolite_clipboard_cut = 0;
            eolite_copy_selected(window, item);
        } else if (ch == 'x' && item != NULL &&
            strcmp(item->name, "..") != 0) {
            window->eolite_clipboard_cut = 1;
            eolite_copy_selected(window, item);
        } else if (ch == 'v') {
            if (window->eolite_clipboard[0] == '\0')
                eolite_paste_clipboard_text(window, slot);
            else
                eolite_paste_run(window, slot);
        } else if (ch == 'n') {
            eolite_begin_name(window, 3, "novo.txt");
        } else if (ch == 'k') {
            eolite_begin_name(window, 2, "NOVA PASTA");
        } else if (ch == 'g' || ch == 'o') {
            eolite_begin_name(window, 4, "");
        }
        break;
    }
    eolite_keep_selection_visible(window);
}

static void eolite_key(struct app_window *window, int slot,
    const struct input_event *event)
{
    int code = event->code;
    char ch = key_to_char((uint16_t)code);

    dirty = 1;
    if (window->eolite_mode == EOLITE_MODE_NAME) {
        if (code == INPUT_KEY_ENTER) {
            eolite_apply_name(window, slot);
            return;
        }
        if (code == INPUT_KEY_BACKSPACE) {
            if (window->eolite_input_length > 0) {
                window->eolite_input_length--;
                window->eolite_input[window->eolite_input_length] = '\0';
            }
            return;
        }
        if (ch != '\0' && window->eolite_input_length < EOLITE_NAME_MAX - 1) {
            window->eolite_input[window->eolite_input_length++] = ch;
            window->eolite_input[window->eolite_input_length] = '\0';
        }
        return;
    }
    if (window->eolite_mode == EOLITE_MODE_CONFIRM) {
        if (ch == 's' || ch == 'y' || code == INPUT_KEY_ENTER)
            eolite_delete_selected(window, slot);
        else
            window->eolite_mode = EOLITE_MODE_LIST;
        return;
    }
    if (window->eolite_mode == EOLITE_MODE_EDIT) {
        eolite_edit_key(window, slot, code, ch);
        return;
    }
    if (window->eolite_mode == EOLITE_MODE_PREVIEW) {
        /*
         * Visor de texto (2026-12-19): as setas sobem/descem UMA linha, o
         * PgUp/PgDn UM ecra e o HOME/END vao ao inicio/fim -- e' assim que se
         * le o ficheiro todo, ja' que o texto fica recortado pelo contentor.
         * Numa imagem qualquer uma destas teclas volta a' lista.
         */
        if (window->eolite_image_view) {
            if (code == INPUT_KEY_F3 || code == INPUT_KEY_F4 ||
                code == INPUT_KEY_BACKSPACE || code == INPUT_KEY_ESCAPE) {
                window->eolite_image_view = 0;
                window->eolite_mode = EOLITE_MODE_LIST;
                /* A imagem sai da memoria: no MINIX cada MB conta. */
                eolite_image_forget();
            }
            return;
        }
        if (code == INPUT_KEY_F4) {
            window->eolite_mode = EOLITE_MODE_EDIT;
        } else if (code == INPUT_KEY_F3 || code == INPUT_KEY_BACKSPACE) {
            window->eolite_mode = EOLITE_MODE_LIST;
            window->eolite_text_row = 0;
        } else if (code == INPUT_KEY_DOWN_ARROW) {
            eolite_text_scroll(window, 1);
        } else if (code == INPUT_KEY_UP_ARROW) {
            eolite_text_scroll(window, -1);
        } else if (code == INPUT_KEY_PAGE_DOWN) {
            eolite_text_scroll(window, eolite_preview_rows(window));
        } else if (code == INPUT_KEY_PAGE_UP) {
            eolite_text_scroll(window, -eolite_preview_rows(window));
        } else if (code == INPUT_KEY_HOME) {
            window->eolite_text_row = 0;
        } else if (code == INPUT_KEY_END) {
            eolite_text_scroll(window, eolite_text_line_count(window));
        }
        return;
    }
    /*
     * TAB troca o foco entre a lista de ficheiros e o contentor das unidades
     * montadas (painel "Goto"). Com o foco nas unidades, as setas percorrem-nas
     * e ENTER monta a escolhida (ver eolite_list_key).
     */
    if (code == INPUT_KEY_TAB) {
        window->eolite_focus = window->eolite_focus == EOLITE_FOCUS_SOURCES ?
            EOLITE_FOCUS_LIST : EOLITE_FOCUS_SOURCES;
        snprintf(window->eolite_message, sizeof(window->eolite_message),
            window->eolite_focus == EOLITE_FOCUS_SOURCES ?
                "foco nas unidades (setas escolhem, ENTER monta, TAB volta)" :
                "foco na lista de ficheiros (setas percorrem, ENTER abre)");
        return;
    }
    eolite_list_key(window, slot, code, ch);
}

static void eolite_fill_item(eolite_item_t *item, const char *name,
    uint8_t attr, uint32_t size, uint32_t cluster)
{
    int is_directory = (attr & GFAT_ATTR_DIRECTORY) != 0;

    memset(item, 0, sizeof(*item));
    snprintf(item->name, sizeof(item->name), "%s", name);
    eolite_type_of(name, is_directory, item->type, sizeof(item->type));
    item->size = size;
    item->cluster = cluster;
    item->attr = attr;
}

static void eolite_close_volume(int slot)
{
    int is_ntfs;

    if (slot < 0 || slot >= MAX_WINDOWS)
        return;
    if (eolite_volume_open[slot]) {
        is_ntfs = eolite_ntfs_backend(slot);
        if (is_ntfs) {
            gntfs_unmount(&eolite_ntfs_volumes[slot]);
        } else {
            /* Never touch the FAT object after an NTFS mount. The old code
             * did exactly that and could invalidate the next Eolite source. */
            (void)gfat_sync(&eolite_volumes[slot]);
            gfat_unmount(&eolite_volumes[slot]);
        }
        eolite_volume_open[slot] = 0;
    }
    eolite_volume_kind[slot] = EOLITE_VOLUME_NONE;
    if (eolite_volume_fd[slot] >= 0) {
        eolite_flush_fd(eolite_volume_fd[slot]);
        close(eolite_volume_fd[slot]);
        eolite_volume_fd[slot] = -1;
    }
}

/* ----------------- Sonda de unidade antes de a abrir (§33) ----------------
 * §33 do `USB-ERROS-E-RESOLUCOES.md`: um no de bloco cujo driver/servico nao
 * responda prende o `open()` no *processo do desktop* e a interface inteira
 * congela (o relogio da barra para). A regra dura do projeto (`.clinerules`,
 * R3) diz que I/O que pode bloquear nunca entra no tratamento de eventos.
 *
 * Aqui o `open()`+`read()` de prova corre num PROCESSO FILHO com `alarm()` e
 * devolve o resultado pelo `pipe`; o pai espera no `select()` no maximo
 * EOLITE_DEVICE_PROBE_MS. Sem resposta: SIGKILL no filho e a unidade fica
 * marcada -- o desktop NAO abre o no. Pior caso: pausa de 1,2 s (abaixo dos
 * 2 s que a regra de aprovacao admite para o relogio da barra parado).
 *
 * Resultados de `eolite_device_probe()`:
 *   EOLITE_PROBE_WRITABLE -- a unidade abre em O_RDWR e um setor le-se;
 *   EOLITE_PROBE_READONLY -- so ha acesso de leitura (ATAPI/DVD, permissoes);
 *   EOLITE_PROBE_ERROR    -- o driver respondeu com erro (errno em *errp);
 *   EOLITE_PROBE_BLOCKED  -- sem resposta do driver (unidade ignorada).
 */
#define EOLITE_DEVICE_PROBE_MS 1200

#define EOLITE_PROBE_ERROR    (-1)
#define EOLITE_PROBE_BLOCKED  (-2)
#define EOLITE_PROBE_READONLY 0
#define EOLITE_PROBE_WRITABLE 1

/*
 * Filhos que ficaram presos no IPC: mortos com SIGKILL e recolhidos depois,
 * sempre com `waitpid(WNOHANG)` -- o ciclo do desktop nunca espera por eles.
 */
#define EOLITE_PROBE_PENDING 8
static pid_t eolite_probe_pending[EOLITE_PROBE_PENDING];

static void eolite_probe_reap(void)
{
    int index;

    for (index = 0; index < EOLITE_PROBE_PENDING; index++) {
        pid_t child = eolite_probe_pending[index];

        if (child <= 0)
            continue;
        if (waitpid(child, NULL, WNOHANG) == child)
            eolite_probe_pending[index] = 0;
    }
}

static void eolite_probe_late(pid_t child)
{
    int index;

    for (index = 0; index < EOLITE_PROBE_PENDING; index++) {
        if (eolite_probe_pending[index] <= 0) {
            eolite_probe_pending[index] = child;
            return;
        }
    }
}

/* Texto curto do errno da sonda (a linha da janela tem 72 bytes). */
static const char *eolite_probe_errno_text(int error)
{
    switch (error) {
    case ENXIO:
        return "sem driver neste no";
    case EACCES:
        return "o driver recusa (so leitura?)";
    case ENODEV:
        return "nao suportado pelo driver";
    case ENOENT:
        return "no inexistente";
    case EIO:
        return "erro de E/S";
    default:
        return "open falhou";
    }
}

static int eolite_device_probe(const char *device, int *errp)
{
    unsigned char answer[sizeof(int) + 1];
    unsigned char sector[512];
    struct sigaction default_action;
    struct timeval timeout;
    fd_set set;
    int error = 0;
    int fds[2];
    int fd;
    pid_t child;
    ssize_t bytes;
    int selected;
    char code = 'E';

    if (errp != NULL)
        *errp = 0;
    if (device == NULL || device[0] == '\0')
        return EOLITE_PROBE_ERROR;
    eolite_probe_reap();
    if (pipe(fds) != 0)
        return EOLITE_PROBE_BLOCKED;   /* sem sonda nao se abre no escuro */
    child = fork();
    if (child < 0) {
        close(fds[0]);
        close(fds[1]);
        return EOLITE_PROBE_BLOCKED;
    }
    if (child == 0) {
        /*
         * Filho: prova o acesso e devolve 1 byte de codigo + o errno. O
         * SIGALRM volta ao comportamento normal porque o desktop o usa para
         * contar ticks; `alarm()` e a ultima rede (o pai desiste antes).
         */
        memset(&default_action, 0, sizeof(default_action));
        default_action.sa_handler = SIG_DFL;
        (void)sigaction(SIGALRM, &default_action, NULL);
        alarm(EOLITE_DEVICE_PROBE_MS / 1000 + 2);
        close(fds[0]);
        fd = open(device, O_RDWR);
        if (fd >= 0) {
            code = 'W';
        } else {
            error = errno;
            fd = open(device, O_RDONLY);
            if (fd >= 0) {
                code = 'R';
            } else {
                error = errno;
            }
        }
        if (fd >= 0) {
            /* O `open` pode responder e a LEITURA prender: le um setor. */
            if (read(fd, sector, sizeof(sector)) < 0) {
                code = 'E';
                error = errno;
            }
            close(fd);
        }
        answer[0] = (unsigned char)code;
        memcpy(answer + 1, &error, sizeof(error));
        (void)write(fds[1], answer, sizeof(answer));
        _exit(0);
    }
    close(fds[1]);
    FD_ZERO(&set);
    FD_SET(fds[0], &set);
    timeout.tv_sec = EOLITE_DEVICE_PROBE_MS / 1000;
    timeout.tv_usec = (EOLITE_DEVICE_PROBE_MS % 1000) * 1000;
    selected = select(fds[0] + 1, &set, NULL, NULL, &timeout);
    if (selected <= 0) {
        /* Sem resposta: matar o filho e NUNCA abrir este no no desktop. */
        (void)kill(child, SIGKILL);
        if (waitpid(child, NULL, WNOHANG) != child)
            eolite_probe_late(child);
        close(fds[0]);
        return EOLITE_PROBE_BLOCKED;
    }
    bytes = read(fds[0], answer, sizeof(answer));
    close(fds[0]);
    (void)waitpid(child, NULL, 0);  /* o filho escreveu e sai logo a seguir */
    if (bytes < (ssize_t)sizeof(answer))
        return EOLITE_PROBE_BLOCKED;
    memcpy(&error, answer + 1, sizeof(error));
    if (errp != NULL)
        *errp = error;
    if (answer[0] == (unsigned char)'W')
        return EOLITE_PROBE_WRITABLE;
    if (answer[0] == (unsigned char)'R')
        return EOLITE_PROBE_READONLY;
    return EOLITE_PROBE_ERROR;
}

/* Abre a fonte escolhida no painel Goto. */
static int eolite_open_source(struct app_window *window, int slot)
{
    eolite_source_t *source;
    int fat_result;
    int ntfs_result;
    int probe;
    int probe_error = 0;

    if (window->eolite_source < 0 ||
        window->eolite_source >= eolite_source_count)
        window->eolite_source = 0;
    source = &eolite_sources[window->eolite_source];
    eolite_close_volume(slot);
    window->eolite_cluster = 0;
    if (source->backend == EOLITE_BACKEND_MINIX) {
        snprintf(window->eolite_dir, sizeof(window->eolite_dir), "/");
        snprintf(window->eolite_message, sizeof(window->eolite_message),
            "%s (sistema MINIX)", source->label);
        return 0;
    }
    /*
     * Sonda primeiro (§33): o `open` no processo do desktop so acontece depois
     * de um filho o ter provado, com limite de tempo. Um no sem driver (ENXIO)
     * ou um driver preso dao uma mensagem -- nunca um desktop congelado.
     */
    probe = eolite_device_probe(source->device, &probe_error);
    eolite_volume_writable_fd[slot] = 0;
    if (probe == EOLITE_PROBE_BLOCKED) {
        snprintf(window->eolite_message, sizeof(window->eolite_message),
            "%s: sem resposta do driver (unidade ignorada)", source->device);
        return -1;
    }
    if (probe == EOLITE_PROBE_ERROR) {
        snprintf(window->eolite_message, sizeof(window->eolite_message),
            "%s: open erro %d - %s", source->device, probe_error,
            eolite_probe_errno_text(probe_error));
        return -1;
    }
    /*
     * Abrir com o modo que a sonda provou: O_RDWR quando a unidade deixou
     * escrever e O_RDONLY quando o driver (ATAPI/DVD) so da leitura.
     */
    eolite_volume_writable_fd[slot] = probe == EOLITE_PROBE_WRITABLE;
    eolite_volume_fd[slot] = open(source->device,
        eolite_volume_writable_fd[slot] ? O_RDWR : O_RDONLY);
    if (eolite_volume_fd[slot] < 0) {
        /* A sonda provou a unidade ha instantes: um erro aqui e do driver e
         * vale a pena voltar a tentar em leitura, sem O_RDWR. */
        eolite_volume_writable_fd[slot] = 0;
        eolite_volume_fd[slot] = open(source->device, O_RDONLY);
    }
    if (eolite_volume_fd[slot] < 0) {
        snprintf(window->eolite_message, sizeof(window->eolite_message),
            "%s: sem acesso (errno %d: %s)", source->device,
            errno != 0 ? errno : EIO, strerror(errno != 0 ? errno : EIO));
        return -1;
    }
    fat_result = gfat_mount(&eolite_volumes[slot], eolite_volume_fd[slot],
        eolite_volume_writable_fd[slot], 0);
    if (fat_result != 0) {
        gfat_unmount(&eolite_volumes[slot]);
        close(eolite_volume_fd[slot]);
        eolite_volume_fd[slot] = -1;
        eolite_volume_fd[slot] = open(source->device, O_RDONLY);
        if (eolite_volume_fd[slot] >= 0) {
            fat_result = gfat_mount(&eolite_volumes[slot],
                eolite_volume_fd[slot], 0, 0);
        } else {
            fat_result = -errno;
        }
    }
    if (fat_result == 0) {
        eolite_volume_kind[slot] = EOLITE_VOLUME_FAT;
    } else {
        /*
         * Nao e FAT (ou esta corrompido): tentar NTFS, sempre somente leitura.
         * E aqui que o tipo de volume e escolhido, sem que as fontes precisem
         * de saber o formato de cada disco.
         */
        gntfs_unmount(&eolite_ntfs_volumes[slot]);
        if (eolite_volume_fd[slot] >= 0) {
            close(eolite_volume_fd[slot]);
            eolite_volume_fd[slot] = -1;
        }
        eolite_volume_fd[slot] = open(source->device, O_RDONLY);
        if (eolite_volume_fd[slot] >= 0) {
            ntfs_result = gntfs_mount(&eolite_ntfs_volumes[slot],
                eolite_volume_fd[slot], 0);
        } else {
            ntfs_result = -errno;
        }
        if (ntfs_result != 0) {
            eolite_close_volume(slot);
            snprintf(window->eolite_message, sizeof(window->eolite_message),
                "%.20s FAT=%d NTFS=%d", source->device, fat_result,
                ntfs_result);
            return -1;
        }
        eolite_volume_kind[slot] = EOLITE_VOLUME_NTFS;
    }
    eolite_volume_open[slot] = 1;
    window->eolite_cluster = eolite_volume_root(slot);
    snprintf(window->eolite_dir, sizeof(window->eolite_dir), "/");
    if (eolite_ntfs_backend(slot)) {
        snprintf(window->eolite_message, sizeof(window->eolite_message),
            "%s %s", gntfs_type_name(&eolite_ntfs_volumes[slot]),
            eolite_ntfs_volumes[slot].writable ? "(escrita)" :
            "(F8 para escrita)");
    } else {
        snprintf(window->eolite_message, sizeof(window->eolite_message),
            "%s %s", gfat_type_name(&eolite_volumes[slot]),
            eolite_volumes[slot].writable ? "(escrita)" : "(somente leitura)");
    }
    return 0;
}

/*
 * F8: pedir escrita num volume NTFS. A montagem de escrita e sempre um pedido
 * explicito -- sem ela a biblioteca responde -EROFS a tudo o que escreve, e o
 * volume de arranque (RAM-disk, backend MINIX) nunca passa por aqui.
 */
static void eolite_ntfs_request_write(struct app_window *window, int slot)
{
    eolite_source_t *source;
    gntfs_t *ntfs;
    int fd;
    int r;

    if (eolite_minix_backend(window)) {
        snprintf(window->eolite_message, sizeof(window->eolite_message),
            "o volume de arranque (RAM-disk) nao se monta em escrita NTFS");
        return;
    }
    if (!eolite_ntfs_backend(slot)) {
        snprintf(window->eolite_message, sizeof(window->eolite_message),
            "F8 so se aplica a NTFS (%s)", gfat_type_name(&eolite_volumes[slot]));
        return;
    }
    ntfs = &eolite_ntfs_volumes[slot];
    if (ntfs->writable) {
        snprintf(window->eolite_message, sizeof(window->eolite_message),
            "NTFS ja esta montado para escrita");
        return;
    }
    source = &eolite_sources[window->eolite_source];
    /*
     * O F8 volta a abrir o mesmo no, tambem dentro do tratamento de eventos:
     * passa pela mesma sonda (§33) para o pior caso continuar a ser 1,2 s.
     */
    if (eolite_device_probe(source->device, NULL) == EOLITE_PROBE_BLOCKED) {
        snprintf(window->eolite_message, sizeof(window->eolite_message),
            "%s: sem resposta do driver (unidade ignorada)", source->device);
        return;
    }
    fd = open(source->device, O_RDWR);
    if (fd < 0) {
        snprintf(window->eolite_message, sizeof(window->eolite_message),
            "%s: sem acesso de escrita (errno %d: %s) -- o driver pode estar "
            "somente leitura", source->device, errno != 0 ? errno : EIO,
            strerror(errno != 0 ? errno : EIO));
        return;
    }
    gntfs_unmount(ntfs);
    if (eolite_volume_fd[slot] >= 0)
        close(eolite_volume_fd[slot]);
    eolite_volume_fd[slot] = fd;
    r = gntfs_mount_rw(ntfs, fd, 0);
    if (r < 0) {
        /* Voltar a leitura: a janela nao pode ficar sem volume nenhum. */
        const char *reason = gntfs_last_error(ntfs);

        gntfs_unmount(ntfs);
        close(fd);
        eolite_volume_fd[slot] = open(source->device, O_RDONLY);
        if (eolite_volume_fd[slot] >= 0)
            gntfs_mount(ntfs, eolite_volume_fd[slot], 0);
        snprintf(window->eolite_message, sizeof(window->eolite_message),
            "NTFS em escrita recusado (%d: %s)%s%s", r,
            eolite_error_text(r), reason[0] != '\0' ? " - " : "", reason);
        window->eolite_needs_refresh = 1;
        return;
    }
    window->eolite_needs_refresh = 1;
    snprintf(window->eolite_message, sizeof(window->eolite_message),
        "%s em escrita: F11 cola, F6 cria pasta, F12 copia texto",
        gntfs_type_name(ntfs));
}

static int eolite_list_fat(int slot, uint32_t cluster, int show_parent)
{
    gfat_dir_t dir;
    gfat_dirent_t entry;
    int count = 0;
    int result;

    if (!eolite_volume_open[slot])
        return -1;
    if (show_parent) {
        eolite_fill_item(&eolite_items[slot][0], "..", GFAT_ATTR_DIRECTORY, 0,
            cluster);
        count = 1;
    }
    result = gfat_dir_open(&eolite_volumes[slot], cluster, &dir);
    if (result != 0)
        return result;
    for (;;) {
        result = gfat_dir_next(&dir, &entry);
        if (result < 0)
            return result;
        if (result == 0)
            break;
        if (count >= EOLITE_MAX_ITEMS)
            break;
        eolite_fill_item(&eolite_items[slot][count], entry.name, entry.attr,
            entry.size, entry.first_cluster);
        count++;
    }
    return count;
}

/*
 * Lista uma pasta NTFS. Os itens usam o mesmo eolite_item_t do FAT: o campo
 * "cluster" passa a ser a referencia do registo no $MFT (e nao um cluster), que
 * e o que gntfs_dir_open espera. Os metaficheiros ($MFT, $Bitmap, ...) ficam
 * ocultos, como no KolibriOS.
 */
static int eolite_list_ntfs(int slot, uint64_t ref, int show_parent)
{
    gntfs_dir_t dir;
    gntfs_dirent_t entry;
    int count = 0;
    int result;

    if (!eolite_volume_open[slot])
        return -1;
    if (ref == 0)
        ref = GNTFS_ROOT_RECORD;
    if (show_parent) {
        eolite_fill_item(&eolite_items[slot][0], "..", GFAT_ATTR_DIRECTORY, 0,
            0);
        count = 1;
    }
    result = gntfs_dir_open(&eolite_ntfs_volumes[slot], ref, &dir);
    if (result != 0)
        return result;
    for (;;) {
        result = gntfs_dir_next(&dir, &entry);
        if (result <= 0)
            break;
        if (entry.is_system)
            continue;
        if (count >= EOLITE_MAX_ITEMS)
            break;
        eolite_fill_item(&eolite_items[slot][count], entry.name,
            entry.is_dir ? GFAT_ATTR_DIRECTORY : GFAT_ATTR_ARCHIVE,
            (uint32_t)entry.size, (uint32_t)entry.mft_ref);
        count++;
    }
    gntfs_dir_close(&dir);
    return count;
}

static int eolite_full_path(const struct app_window *window, const char *name,
    char *out, size_t capacity)
{
    size_t length = strlen(window->eolite_dir);
    int need_slash = length > 0 && window->eolite_dir[length - 1] != '/';

    return snprintf(out, capacity, "%s%s%s", window->eolite_dir,
        need_slash ? "/" : "", name);
}

static int eolite_list_minix(struct app_window *window, int slot,
    int show_parent)
{
    DIR *directory;
    struct dirent *entry;
    struct stat info;
    char full[EOLITE_PATH_MAX + EOLITE_NAME_MAX + 2];
    int count = 0;

    if (show_parent) {
        eolite_fill_item(&eolite_items[slot][0], "..", GFAT_ATTR_DIRECTORY, 0,
            0);
        count = 1;
    }
    directory = opendir(window->eolite_dir);
    if (directory == NULL)
        return -1;
    while ((entry = readdir(directory)) != NULL) {
        if (entry->d_name[0] == '.' &&
            (entry->d_name[1] == '\0' ||
                (entry->d_name[1] == '.' && entry->d_name[2] == '\0')))
            continue;
        if (count >= EOLITE_MAX_ITEMS)
            break;
        eolite_full_path(window, entry->d_name, full, sizeof(full));
        if (stat(full, &info) != 0)
            continue;
        eolite_fill_item(&eolite_items[slot][count], entry->d_name,
            S_ISDIR(info.st_mode) ? GFAT_ATTR_DIRECTORY : GFAT_ATTR_ARCHIVE,
            (uint32_t)info.st_size, 0);
        count++;
    }
    closedir(directory);
    return count;
}

/* --------------------------- Actualizacao da lista ----------------------- */

static int eolite_show_parent(const struct app_window *window, int slot)
{
    if (eolite_sources[window->eolite_source].backend == EOLITE_BACKEND_FAT)
        return eolite_volume_open[slot] != 0 &&
            (uint32_t)window->eolite_cluster != eolite_volume_root(slot);
    return strcmp(window->eolite_dir, "/") != 0;
}

/* Pastas primeiro, ".." sempre no topo, resto por ordem alfabetica. */
static int eolite_compare(const void *left, const void *right)
{
    const eolite_item_t *a = (const eolite_item_t *)left;
    const eolite_item_t *b = (const eolite_item_t *)right;
    int a_directory = (a->attr & GFAT_ATTR_DIRECTORY) != 0;
    int b_directory = (b->attr & GFAT_ATTR_DIRECTORY) != 0;

    if (strcmp(a->name, "..") == 0)
        return -1;
    if (strcmp(b->name, "..") == 0)
        return 1;
    if (a_directory != b_directory)
        return a_directory ? -1 : 1;
    return strcasecmp(a->name, b->name);
}

static void eolite_keep_selection_visible(struct app_window *window)
{
    if (window->eolite_selected < 0)
        window->eolite_selected = 0;
    if (window->eolite_selected >= window->eolite_count)
        window->eolite_selected = window->eolite_count > 0 ?
            window->eolite_count - 1 : 0;
    if (window->eolite_selected < window->eolite_scroll)
        window->eolite_scroll = window->eolite_selected;
    if (window->eolite_selected >=
        window->eolite_scroll + eolite_list_rows(window))
        window->eolite_scroll =
            window->eolite_selected - eolite_list_rows(window) + 1;
}

static void eolite_refresh(struct app_window *window, int slot)
{
    int count;
    int show_parent;

    /*
     * So' a lista MINIX (idempotente): uma atualizacao da listagem NAO volta a
     * lancar a sonda de volumes (filho que percorre /dev e abre as particoes).
     * Era esse o pedido repetido que atrasava o ciclo -- ver
     * eolite_scan_sources_list(). A sonda e' pedida ao abrir e no F5.
     */
    eolite_scan_sources_list();
    if (window->eolite_source_scroll + eolite_goto_rows(window) >
            eolite_source_count)
        window->eolite_source_scroll =
            eolite_source_count > eolite_goto_rows(window) ?
            eolite_source_count - eolite_goto_rows(window) : 0;
    if (window->eolite_source < 0 ||
        window->eolite_source >= eolite_source_count) {
        window->eolite_source = 0;
        window->eolite_source_scroll = 0;
        if (eolite_open_source(window, slot) != 0)
            goto mount_failed;
    }
    show_parent = eolite_show_parent(window, slot);
    if (eolite_sources[window->eolite_source].backend ==
            EOLITE_BACKEND_MINIX) {
        count = eolite_list_minix(window, slot, show_parent);
    } else {
        if (!eolite_volume_open[slot] &&
            eolite_open_source(window, slot) != 0)
            goto mount_failed;
        if (eolite_ntfs_backend(slot))
            count = eolite_list_ntfs(slot, window->eolite_cluster,
                show_parent);
        else
            count = eolite_list_fat(slot, window->eolite_cluster,
                show_parent);
    }
    if (count < 0) {
        snprintf(window->eolite_message, sizeof(window->eolite_message),
            "Falha ao listar (erro %d)", count);
        count = 0;
    }
    qsort(eolite_items[slot], (size_t)count, sizeof(eolite_item_t),
        eolite_compare);
    window->eolite_count = count;
    eolite_keep_selection_visible(window);
    window->eolite_needs_refresh = 0;
    return;

mount_failed:
    window->eolite_count = 0;
    window->eolite_selected = 0;
    window->eolite_scroll = 0;
    window->eolite_needs_refresh = 0;
}

static eolite_item_t *eolite_selected_item(struct app_window *window, int slot)
{
    if (window->eolite_count <= 0 || window->eolite_selected < 0 ||
        window->eolite_selected >= window->eolite_count)
        return NULL;
    return &eolite_items[slot][window->eolite_selected];
}

/* --------------------------- Ficheiros (texto) --------------------------- */

static int eolite_read_text(struct app_window *window, int slot,
    const eolite_item_t *item)
{
    int bytes;

    window->eolite_text[0] = '\0';
    window->eolite_text_length = 0;
    /* Nova leitura = visor de texto desde a primeira linha (sem imagem). */
    window->eolite_text_row = 0;
    window->eolite_image_view = 0;
    if (!eolite_minix_backend(window) && !eolite_volume_open[slot])
        return -EIO;
    bytes = eolite_read_block(window, slot, (uint32_t)window->eolite_cluster,
        window->eolite_dir, item->name, 0, window->eolite_text,
        EOLITE_TEXT_MAX - 1);
    if (bytes < 0)
        return bytes;
    window->eolite_text[bytes] = '\0';
    window->eolite_text_length = bytes;
    return bytes;
}

/*
 * F12: copiar o *texto* do ficheiro marcado para o clipboard do sistema (o
 * /var/run/girotron-clipboard.txt que o console e a sonda partilham). F11 sem
 * nada marcado no Eolita volta a escreve-lo como ficheiro na pasta atual --
 * inclusive quando a pasta esta num volume NTFS.
 */
static void eolite_copy_text_clipboard(struct app_window *window, int slot)
{
    eolite_item_t *item = eolite_selected_item(window, slot);
    int fd;
    int written;

    if (item == NULL || strcmp(item->name, "..") == 0) {
        snprintf(window->eolite_message, sizeof(window->eolite_message),
            "marque um ficheiro (F12 copia o texto para o clipboard)");
        return;
    }
    if (eolite_item_is_directory(item)) {
        snprintf(window->eolite_message, sizeof(window->eolite_message),
            "F12 so copia o texto de ficheiros");
        return;
    }
    if (eolite_read_text(window, slot, item) < 0) {
        snprintf(window->eolite_message, sizeof(window->eolite_message),
            "nao foi possivel ler %s", item->name);
        return;
    }
    fd = open(CONSOLE_CLIPBOARD_PATH, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        snprintf(window->eolite_message, sizeof(window->eolite_message),
            "sem acesso ao clipboard do sistema (errno %d)", errno);
        return;
    }
    written = (int)write(fd, window->eolite_text,
        (size_t)window->eolite_text_length);
    close(fd);
    if (written != window->eolite_text_length) {
        snprintf(window->eolite_message, sizeof(window->eolite_message),
            "erro ao escrever o clipboard (%d de %d bytes)", written,
            window->eolite_text_length);
        return;
    }
    snprintf(window->eolite_message, sizeof(window->eolite_message),
        "%s no clipboard do sistema (%d bytes); F11 sem marcacao cola-o",
        item->name, window->eolite_text_length);
}

static int eolite_write_text(struct app_window *window, int slot,
    const char *name, const char *text, int length)
{
    if (eolite_sources[window->eolite_source].backend ==
            EOLITE_BACKEND_MINIX) {
        char full[EOLITE_PATH_MAX + EOLITE_NAME_MAX + 2];
        int fd;
        int written;

        eolite_full_path(window, name, full, sizeof(full));
        fd = open(full, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (fd < 0)
            return -errno;
        written = (int)write(fd, text, (size_t)length);
        close(fd);
        return written == length ? 0 : -EIO;
    }
    if (eolite_ntfs_backend(slot)) {
        gntfs_t *ntfs = &eolite_ntfs_volumes[slot];
        int result;

        if (!ntfs->writable)
            return -EROFS;
        result = gntfs_write_file(ntfs, window->eolite_cluster, name, 0, text,
            (uint32_t)length, 1, NULL);
        return result == length ? 0 : (result < 0 ? result : -EIO);
    }
    {
        gfat_dirent_t entry;
        int result;

        if (!eolite_volume_open[slot])
            return -EIO;
        if (!eolite_volumes[slot].writable)
            return -EROFS;
        result = gfat_dir_find(&eolite_volumes[slot], window->eolite_cluster,
            name, &entry);
        if (result != 0) {
            result = gfat_create(&eolite_volumes[slot],
                window->eolite_cluster, name, 0, &entry);
            if (result != 0)
                return result;
        } else if (gfat_truncate(&eolite_volumes[slot], &entry) != 0) {
            return -EIO;
        }
        result = gfat_write(&eolite_volumes[slot], &entry, 0, text,
            (uint32_t)length);
        return result == length ? 0 : -EIO;
    }
}

static void draw_files(struct app_window *window)
{
    /* O Eolita e o explorador nativo: a janela passa o slot para aceder ao
     * estado (fonte, diretorio, lista) guardado fora do array de janelas. */
    eolite_draw(window, (int)(window - windows));
}

/* Console GiroTron.
 *
 * Modelo de execucao (a licao do freeze do HDC): o desktop NUNCA espera pelo
 * comando. Cada comando corre em /bin/sh -c num filho que escreve tudo num
 * ficheiro de /tmp, e o desktop le apenas os bytes novos em cada redesenho.
 * Nao ha wait(), select() com timeout nem SIGKILL a meio de IPC, pelo que um
 * comando bloqueado nunca congela a interface.
 *
 * O botao COPIAR grava o buffer em /var/run/girotron-clipboard.txt, o mesmo
 * clipboard que o explorador de ficheiros vai usar para copiar e colar. */

static char console_text[MAX_WINDOWS][CONSOLE_CAPACITY];
static size_t console_text_length[MAX_WINDOWS];
/* Ultimo relatorio da sonda (resumo): sobrevive a LIMPAR e a fechar a janela. */
static char sonda_report[SONDA_REPORT_MAX];
static size_t sonda_report_length;
/* Sonda em segundo plano: o comando `sonda` cria um PROCESSO FILHO (e o filho
 * que faz os open()/DIOCFLUSH/montagens) e o ciclo principal so recolhe o
 * relatorio do ficheiro quando ele termina. Com a sonda dentro do processo da
 * interface, cada relatorio congelava o ecra durante segundos no computador
 * real (HP EliteDesk 705 G1, 24-11-2026): sonda_mount_probe e
 * sonda_write_probe esperam por volumes que respondem devagar. */
static pid_t sonda_child_pid = -1;
static int sonda_child_slot = -1;
static char sonda_first_stamp[32];
/*
 * PROVA DE ESCRITA da sonda: 0 = desligada (o que o console faz por omissao).
 * sonda_write_probe() abre os nos de bloco em O_RDWR, manda DIOCFLUSH e monta
 * o NTFS em escrita; isso e' um teste de ESCRITA no disco e, num volume
 * grande, obriga a ler o $Bitmap/FAT inteiro. A sonda e' um retrato do
 * arranque: por omissao e' SO' LEITURA (2026-12-17). Liga-se com
 * "sonda" + "escrita" na linha dos parametros do console.
 */
static int sonda_write_probes;
/*
 * 1 = este processo e' o FILHO que escreve o relatorio. O console (texto) e' a
 * copia do pai: console_text_append() aqui e' trabalho perdido e suja paginas
 * que o fork copiou (COW). Ver sonda_store_full().
 */
static int sonda_child_mode;
/* Sinal que matou o filho da sonda (0 = terminou sozinho): o relatorio passa a
 * "PARCIAL" quando o alarm() do prazo (SONDA_CHILD_MAX_SECONDS) dispara. */
static int sonda_partial_signal;

static char key_to_char(uint16_t code);
static int launch_console(void);
static int console_probe(struct app_window *window, int slot);
static void console_button_activate(struct app_window *window, int slot);
static void compact_service_status(const char *status, char *compact,
    size_t capacity);
/* Comandos embutidos (ping/corrigir/formate): o filho escreve o resumo em
 * /tmp/girotron-console-<slot>.msx e o ciclo principal abre a caixa MSX. */
static void console_tool_show_msx(int slot);
static void eolite_job_poll(void);
/* O console usa as duas linhas (comando + parametros) para abrir o Eolita. */
static int desktop_open_folder(const char *path);

static void console_output_paths(int slot, char *output, size_t output_size,
    char *exit_path, size_t exit_size)
{
    snprintf(output, output_size, "/tmp/girotron-console-%d.out", slot);
    snprintf(exit_path, exit_size, "/tmp/girotron-console-%d.exit", slot);
}

static void console_text_append(int slot, const char *bytes, size_t length)
{
    char *buffer = console_text[slot];
    size_t used = console_text_length[slot];

    if (length >= CONSOLE_CAPACITY - 1) {
        bytes += length - (CONSOLE_CAPACITY - 2);
        length = CONSOLE_CAPACITY - 2;
        used = 0;
    }
    if (used + length > CONSOLE_CAPACITY - 1) {
        /* Descarta a metade mais antiga: o scrollback tem teto fixo. */
        size_t drop = used / 2;

        memmove(buffer, buffer + drop, used - drop);
        used -= drop;
    }
    if (length > 0)
        memcpy(buffer + used, bytes, length);
    used += length;
    buffer[used] = '\0';
    console_text_length[slot] = used;
}

static void console_text_append_text(int slot, const char *text)
{
    console_text_append(slot, text, strlen(text));
}

static void console_reset(int slot)
{
    console_text[slot][0] = '\0';
    console_text_length[slot] = 0;
    windows[slot].console_input[0] = '\0';
    windows[slot].console_input_length = 0;
    windows[slot].console_args[0] = '\0';
    windows[slot].console_args_length = 0;
    windows[slot].console_line = 0;
    windows[slot].console_read_offset = 0;
    windows[slot].console_scroll = 0;
    snprintf(windows[slot].result, sizeof(windows[slot].result),
        "Console limpo.");
    /* O ultimo relatorio da sonda vive em memoria: reaparece aqui mesmo que a
     * janela tenha sido fechada e reaberta (e o ficheiro do clipboard continua
     * em /var/run/girotron-clipboard.txt). */
    if (sonda_report_length > 0) {
        console_text_append_text(slot, "[sonda guardada em memoria]\n");
        console_text_append(slot, sonda_report, sonda_report_length);
        snprintf(windows[slot].result, sizeof(windows[slot].result),
            "Console limpo; sonda guardada (%u bytes). No Eolita, F11 "
            "escreve %s.", (unsigned)sonda_report_length,
            SONDA_CLIPBOARD_NAME);
    }
}

static int console_read_output(struct app_window *window, int slot)
{
    char output_path[64];
    char exit_path[64];
    char buffer[512];
    ssize_t bytes;
    int fd;
    int changed = 0;

    console_output_paths(slot, output_path, sizeof(output_path),
        exit_path, sizeof(exit_path));
    fd = open(output_path, O_RDONLY);
    if (fd < 0)
        return 0;
    if (lseek(fd, (off_t)window->console_read_offset, SEEK_SET) >= 0) {
        while ((bytes = read(fd, buffer, sizeof(buffer))) > 0) {
            console_text_append(slot, buffer, (size_t)bytes);
            window->console_read_offset += (size_t)bytes;
            changed = 1;
        }
    }
    close(fd);
    return changed;
}

static int console_reap(void)
{
    int slot;
    int status;
    int changed = 0;

    for (slot = 0; slot < MAX_WINDOWS; slot++) {
        if (windows[slot].console_pid <= 0)
            continue;
        if (waitpid(windows[slot].console_pid, &status, WNOHANG) ==
                windows[slot].console_pid) {
            windows[slot].console_pid = 0;
            changed = 1;
        }
    }
    return changed;
}

/* Chamado em cada iteracao do ciclo principal; nunca bloqueia. */
static int console_poll(void)
{
    int slot;
    int changed = 0;

    for (slot = 0; slot < MAX_WINDOWS; slot++) {
        struct app_window *window = &windows[slot];
        char output_path[64];
        char exit_path[64];
        char exit_text[32];
        int fd;
        ssize_t bytes;

        if (!window->open ||
            (window->app != APP_TERMINAL && window->app != APP_SHELL) ||
            !window->console_running)
            continue;
        if (console_read_output(window, slot))
            changed = 1;
        console_output_paths(slot, output_path, sizeof(output_path),
            exit_path, sizeof(exit_path));
        if (access(exit_path, F_OK) != 0)
            continue;
        /* Leitura final: o redesenho anterior pode ter passado a frente dos
         * ultimos bytes escritos antes do ficheiro de estado. */
        if (console_read_output(window, slot))
            changed = 1;
        fd = open(exit_path, O_RDONLY);
        if (fd >= 0) {
            bytes = read(fd, exit_text, sizeof(exit_text) - 1);
            close(fd);
            if (bytes > 0) {
                exit_text[bytes] = '\0';
                console_text_append_text(slot, "[saida ");
                console_text_append_text(slot, exit_text);
                console_text_append_text(slot, "]\n");
            }
        }
        window->console_running = 0;
        changed = 1;
        /* Comandos embutidos deixam o resumo para a caixa MSX. */
        console_tool_show_msx(slot);
    }
    if (console_reap())
        changed = 1;
    return changed;
}

/* ======================= Comandos embutidos do console ====================
 *
 * `ping`, `corrigir` e `formate` nao passam pelo /bin/sh: precisam das
 * bibliotecas FAT/NTFS e de sockets, que so este binario tem. Correm num
 * filho, escrevem no mesmo ficheiro de saida que os comandos externos (o
 * `console_poll` le-o do mesmo modo) e deixam o resumo num ficheiro proprio
 * -- quem abre a caixa MSX e o processo da interface, que e o unico que tem
 * ecra. Regra R3: o pai nunca espera pelo filho.
 */

typedef enum {
    CONSOLE_TOOL_NONE = 0,
    CONSOLE_TOOL_PING,
    CONSOLE_TOOL_SCAN,     /* corrigir / scandisk */
    CONSOLE_TOOL_FORMAT,   /* formate / format */
    CONSOLE_TOOL_INET,     /* inet / rede: ativa o inet (manual) */
    CONSOLE_TOOL_SENHA,    /* senha <senha> | senha limpar (LBA 2) */
    CONSOLE_TOOL_PKGIN
} console_tool_t;

/* Tecto do resumo (o mesmo da caixa MSX, ver msx_box). */
#define TOOL_MSX_TEXT 768

#define PING_ATTEMPTS 4
#define PING_TIMEOUT_DEFAULT 1   /* segundos entre respostas (o "timeup") */

static void console_tool_msx_path(int slot, char *path, size_t capacity)
{
    snprintf(path, capacity, "/tmp/girotron-console-%d.msx", slot);
}

static void eolite_job_msx_path(int slot, char *path, size_t capacity)
{
    snprintf(path, capacity, "/tmp/girotron-eolite-%d.msx", slot);
}

/* Resumo para a caixa: a primeira linha e o titulo, o resto o texto. */
static void msx_file_write(const char *path, const char *title,
    const char *body)
{
    FILE *file = fopen(path, "w");

    if (file == NULL)
        return;
    fprintf(file, "%s\n%s", title != NULL && title[0] != '\0' ? title :
        "GiroTron", body != NULL ? body : "");
    fclose(file);
}

/* Numeros da listagem do `corrigir` (1 = primeira unidade de bloco). */
static int tool_unit_get(int number, char *device, size_t capacity,
    char *label, size_t label_capacity)
{
    int index;
    int seen = 0;

    /* A lista de unidades do Eolita so e construida quando a janela abre. O
     * console tem de a ter antes disso, senao `corrigir` respondia "nenhuma
     * unidade" com os discos todos ligados. eolite_scan_sources e idempotente. */
    eolite_scan_sources();
    for (index = 0; index < eolite_source_count; index++) {
        if (eolite_sources[index].backend == EOLITE_BACKEND_MINIX)
            continue;
        seen++;
        if (seen != number)
            continue;
        snprintf(device, capacity, "%s", eolite_sources[index].device);
        if (label != NULL && label_capacity > 0)
            snprintf(label, label_capacity, "%s", eolite_sources[index].label);
        return 0;
    }
    return -ENOENT;
}

/*
 * Traduz o que o utilizador escreveu para um dispositivo de blocos. Aceita
 * /dev/c0d0p0, c0d0p0, usb_disk0p0, a etiqueta do Goto ("HD c0d0p0") e o
 * numero da listagem do `corrigir` sem argumentos.
 */
static int tool_unit_device(const char *argument, char *device, size_t capacity,
    char *label, size_t label_capacity)
{
    char path[EOLITE_PATH_MAX];
    int index;

    if (label != NULL && label_capacity > 0)
        label[0] = '\0';
    if (argument == NULL || argument[0] == '\0')
        return -EINVAL;
    eolite_scan_sources();
    while (*argument == ' ')
        argument++;
    if (argument[0] == '\0')
        return -EINVAL;
    if (strncmp(argument, "/dev/", 5) == 0) {
        snprintf(device, capacity, "%s", argument);
        if (label != NULL && label_capacity > 0)
            snprintf(label, label_capacity, "%s", argument + 5);
        return access(device, F_OK) == 0 ? 0 : -ENOENT;
    }
    if (argument[0] >= '0' && argument[0] <= '9' && strlen(argument) <= 2)
        return tool_unit_get(atoi(argument), device, capacity, label,
            label_capacity);
    for (index = 0; index < eolite_source_count; index++) {
        if (eolite_sources[index].backend == EOLITE_BACKEND_MINIX)
            continue;
        if (strcasecmp(eolite_sources[index].label, argument) == 0 ||
            strcasecmp(eolite_sources[index].device + 5, argument) == 0 ||
            strstr(eolite_sources[index].label, argument) != NULL ||
            strstr(eolite_sources[index].device, argument) != NULL) {
            snprintf(device, capacity, "%s", eolite_sources[index].device);
            if (label != NULL && label_capacity > 0)
                snprintf(label, label_capacity, "%s",
                    eolite_sources[index].label);
            return 0;
        }
    }
    /* Um no que ainda nao esta na lista (a lista e do arranque): tentar /dev. */
    snprintf(path, sizeof(path), "/dev/%.100s", argument);
    if (access(path, F_OK) == 0) {
        snprintf(device, capacity, "%s", path);
        if (label != NULL && label_capacity > 0)
            snprintf(label, label_capacity, "%s", argument);
        return 0;
    }
    return -ENOENT;
}

/* Nomes de /etc/hosts: o libc do MINIX nao traz gethostbyname. */
static int ping_hosts_lookup(const char *host, struct in_addr *address)
{
    FILE *file = fopen("/etc/hosts", "r");
    char line[256];
    int found = 0;

    if (file == NULL)
        return -1;
    while (!found && fgets(line, sizeof(line), file) != NULL) {
        char *cursor = line;

        while (*cursor == ' ' || *cursor == '\t')
            cursor++;
        if (*cursor == '#' || *cursor == '\n' || *cursor == '\0')
            continue;
        {
            char ip[64];
            size_t used = 0;

            while (*cursor != '\0' && *cursor != ' ' && *cursor != '\t' &&
                *cursor != '\n' && used + 1 < sizeof(ip))
                ip[used++] = *cursor++;
            ip[used] = '\0';
            while (*cursor != '\0') {
                char name[128];
                size_t length = 0;

                while (*cursor == ' ' || *cursor == '\t')
                    cursor++;
                if (*cursor == '\0' || *cursor == '\n' || *cursor == '#')
                    break;
                while (*cursor != '\0' && *cursor != ' ' &&
                    *cursor != '\t' && *cursor != '\n' &&
                    length + 1 < sizeof(name))
                    name[length++] = *cursor++;
                name[length] = '\0';
                if (length > 0 && strcasecmp(name, host) == 0 &&
                    inet_aton(ip, address) != 0) {
                    found = 1;
                    break;
                }
            }
        }
    }
    fclose(file);
    return found ? 0 : -1;
}

/* -------------------------------- ping ---------------------------------- */
/*
 * O inet do MINIX 3.3 nao expoe ICMP a utilizador (so TCP e UDP), por isso nao
 * ha `ping` classico nesta imagem. O que aqui se mede e a ida e volta de uma
 * ligacao TCP ao destino -- que e o que responde a pergunta "chego la?". Uma
 * porta fechada (RST) conta como resposta: o anfitriao esta vivo.
 *
 * Uso: ping <url|ip> [espera]
 *   A espera (segundos, 1..60) e o tempo maximo de cada tentativa e a pausa
 *   entre respostas; por omissao 1 s. Aceita http://host:porta/caminho.
 */
static int ping_parse(const char *argument, char *host, size_t capacity,
    uint16_t *port, int *timeout)
{
    char target[EOLITE_PATH_MAX];
    const char *cursor = argument;
    const char *scheme;
    const char *slash;
    char *body = target;
    size_t length = 0;
    int default_port = 80;

    *timeout = PING_TIMEOUT_DEFAULT;
    if (argument == NULL)
        return -EINVAL;
    while (*cursor == ' ')
        cursor++;
    if (*cursor == '\0')
        return -EINVAL;
    while (*cursor != '\0' && *cursor != ' ' &&
        length + 1 < sizeof(target))
        target[length++] = *cursor++;
    target[length] = '\0';
    while (*cursor == ' ')
        cursor++;
    if (*cursor != '\0') {
        int value = atoi(cursor);

        if (value > 0)
            *timeout = value > 60 ? 60 : value;
    }
    scheme = strstr(target, "://");
    if (scheme != NULL) {
        if (strncasecmp(target, "https", 5) == 0)
            default_port = 443;
        body = (char *)scheme + 3;
    }
    *port = (uint16_t)default_port;
    slash = strpbrk(body, ":/?#");
    if (slash != NULL && *slash == ':') {
        int value = atoi(slash + 1);

        if (value > 0 && value < 65536)
            *port = (uint16_t)value;
    }
    length = slash != NULL ? (size_t)(slash - body) : strlen(body);
    if (length == 0 || length >= capacity)
        return -EINVAL;
    memcpy(host, body, length);
    host[length] = '\0';
    return host[0] != '\0' ? 0 : -EINVAL;
}

static int ping_resolve(const char *host, struct in_addr *address)
{
    if (inet_aton(host, address) != 0)
        return 0;
    return ping_hosts_lookup(host, address);
}

/*
 * 1 = respondeu (porta aberta ou fechada), 0 = sem resposta dentro da espera,
 * < 0 = erro de rede (-errno). `microseconds` recebe o tempo de ida e volta.
 */
static int ping_probe(const struct sockaddr_in *target, int timeout,
    long *microseconds)
{
    struct timeval start;
    struct timeval now;
    struct timeval wait;
    fd_set set;
    socklen_t error_length = sizeof(int);
    int error = 0;
    int flags;
    int fd;
    int result;

    fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0)
        return -errno;
    flags = fcntl(fd, F_GETFL, 0);
    if (flags >= 0)
        (void)fcntl(fd, F_SETFL, flags | O_NONBLOCK);
    gettimeofday(&start, NULL);
    result = connect(fd, (const struct sockaddr *)target, sizeof(*target));
    if (result != 0 && errno != EINPROGRESS) {
        int saved = errno != 0 ? errno : EIO;

        close(fd);
        return -saved;
    }
    if (result != 0) {
        FD_ZERO(&set);
        FD_SET(fd, &set);
        wait.tv_sec = timeout > 0 ? timeout : 1;
        wait.tv_usec = 0;
        result = select(fd + 1, NULL, &set, NULL, &wait);
        if (result <= 0) {
            close(fd);
            return 0;
        }
        if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &error_length) != 0)
            error = errno;
    }
    gettimeofday(&now, NULL);
    if (microseconds != NULL)
        *microseconds = (now.tv_sec - start.tv_sec) * 1000000L +
            (now.tv_usec - start.tv_usec);
    close(fd);
    if (error == 0 || error == ECONNREFUSED)
        return 1;                    /* ligou, ou o anfitriao recusou: vivo */
    if (error == ENETUNREACH || error == EHOSTUNREACH || error == ENETDOWN)
        return -error;
    return 0;
}

/* Estado da rede (o que o netinit publicou) para o relatorio do ping. */
static void ping_net_status(char *out, size_t capacity)
{
    FILE *file = fopen("/var/run/girotron-net.status", "r");

    out[0] = '\0';
    if (file == NULL) {
        snprintf(out, capacity, "sem estado de rede (o netinit nao correu)");
        return;
    }
    if (fgets(out, (int)capacity, file) == NULL)
        out[0] = '\0';
    fclose(file);
    out[strcspn(out, "\r\n")] = '\0';
}

static void ping_time_text(long microseconds, char *out, size_t capacity)
{
    snprintf(out, capacity, "%ld.%01ld", microseconds / 1000,
        (microseconds % 1000) / 100);
}

static int tool_ping(const char *argument, const char *msx_path)
{
    char host[EOLITE_PATH_MAX];
    char summary[512];
    char timing[32];
    char timing_best[32];
    char timing_worst[32];
    char timing_average[32];
    char net_status[96];
    struct sockaddr_in target;
    uint16_t port = 0;
    int timeout = PING_TIMEOUT_DEFAULT;
    int attempt;
    int received = 0;
    int hard_error = 0;
    long best = 0;
    long worst = 0;
    long total = 0;

    if (ping_parse(argument, host, sizeof(host), &port, &timeout) != 0) {
        printf("uso: ping <url|ip> [espera-em-segundos]\n"
            "exemplos: ping 10.0.2.2     ping http://10.0.2.2/     "
            "ping 10.0.2.2 3\n");
        msx_file_write(msx_path, "Ping",
            "Falta o destino.\n\nuso: ping <url|ip> [espera]\n"
            "Sem espera indicada usa 1 s entre respostas.\n");
        return 1;
    }
    /* Sem porta indicada, a porta era 0 (connect a porta 0 e invalido):
     * `ping 8.8.8.8` nunca ligava. Usa-se 80 (HTTP), como `ping URL`. */
    if (port == 0)
        port = 80;
    memset(&target, 0, sizeof(target));
    target.sin_family = AF_INET;
    target.sin_port = htons(port);
    printf("PING %s (porta %u): %d tentativas, espera %d s entre respostas\n",
        host, (unsigned)port, PING_ATTEMPTS, timeout);
    printf("(o inet do MINIX nao expoe ICMP: mede-se a ligacao TCP; uma porta "
        "fechada conta como resposta)\n");
    /*
     * POLITICA (2026-12-02): o inet NAO arranca no boot nem automaticamente.
     * O `ping` tem de o dizer -- sem isto parece rede avariada quando esta
     * apenas desligada. Ver PROCEDIMENTO-GERAL.md R7.
     */
    printf("rede: arranque automatico do inet DESATIVADO por politica -- "
        "arranca a pedido: `inet` (ou `rede`) no terminal, ou CTRL+ALT+U > "
        "ATIVAR INET\n");
    /*
     * E o que a ultima tentativa de `inet` deixou escrito. Sem esta linha o
     * operador ve "desativado" mesmo depois de ter corrido o `inet` e nao
     * percebe que a tentativa falhou (era o caso de 2026-12-02: o netinit
     * parava em SEM-DRIVER e o `ping` falava so da politica).
     */
    {
        char attempt[128];

        read_status_component("/var/run/girotron-net.status", attempt,
            sizeof(attempt));
        if (attempt[0] != '\0')
            printf("inet: ultimo resultado do netinit: %s\n", attempt);
        else
            printf("inet: nenhuma tentativa registada (ainda nao correu "
                "`inet` nesta sessao)\n");
    }
    printf("\n");
    if (ping_resolve(host, &target.sin_addr) != 0) {
        printf("%s: nome nao resolvido (nao esta em /etc/hosts nem e um IPv4)\n",
            host);
        snprintf(summary, sizeof(summary),
            "PING %s\nNAO RESOLVIDO: use o IP ou ponha o nome em /etc/hosts",
            host);
        msx_file_write(msx_path, "Ping", summary);
        return 1;
    }
    printf("destino: %s:%u\n", inet_ntoa(target.sin_addr), (unsigned)port);
    for (attempt = 1; attempt <= PING_ATTEMPTS; attempt++) {
        long microseconds = 0;
        int result = ping_probe(&target, timeout, &microseconds);

        if (result > 0) {
            received++;
            total += microseconds;
            if (received == 1 || microseconds < best)
                best = microseconds;
            if (microseconds > worst)
                worst = microseconds;
            ping_time_text(microseconds, timing, sizeof(timing));
            printf("resposta de %s: seq=%d tempo=%s ms\n",
                inet_ntoa(target.sin_addr), attempt, timing);
        } else if (result == 0) {
            printf("tempo esgotado: seq=%d (sem resposta em %d s)\n", attempt,
                timeout);
        } else {
            printf("erro de rede: seq=%d %s (%d)\n", attempt, strerror(-result),
                -result);
            hard_error = 1;
            break;
        }
        if (attempt < PING_ATTEMPTS)
            sleep((unsigned)timeout);
    }
    ping_net_status(net_status, sizeof(net_status));
    printf("\n--- %s ---\n%d enviados, %d recebidos, %d%% de perda\n", host,
        attempt, received, (attempt - received) * 100 / attempt);
    if (received > 0) {
        ping_time_text(total / received, timing_average,
            sizeof(timing_average));
        ping_time_text(best, timing_best, sizeof(timing_best));
        ping_time_text(worst, timing_worst, sizeof(timing_worst));
        printf("min/medio/max = %s/%s/%s ms\n", timing_best, timing_average,
            timing_worst);
        snprintf(summary, sizeof(summary),
            "PING %s (porta %u)\n%d/%d respostas, %d%% de perda\n"
            "min/medio/max = %s/%s/%s ms", host, (unsigned)port, received,
            attempt, (attempt - received) * 100 / attempt, timing_best,
            timing_average, timing_worst);
    } else {
        printf("estado da rede: %s\n", net_status[0] != '\0' ? net_status :
            "desconhecido");
        snprintf(summary, sizeof(summary),
            "PING %s (porta %u)\nSEM RESPOSTA: %d tentativas, espera %d s\n"
            "estado da rede: %s\n"
            "inet: arranque automatico DESATIVADO por politica (`inet` no "
            "terminal ou CTRL+ALT+U > ATIVAR INET)", host, (unsigned)port,
            attempt, timeout, net_status[0] != '\0' ? net_status :
            "desconhecido");
    }
    printf("\n%s\n", summary);
    msx_file_write(msx_path, "Ping", summary);
    return received > 0 ? 0 : (hard_error ? 2 : 1);
}

/* ------------------------------ corrigir -------------------------------- */
/*
 * `corrigir` (alias `scandisk`): o gfat_status que ja existia passa a corrigir.
 * Sem argumentos lista as unidades com o veredicto; com uma unidade corre o
 * scandisk FAT (gfat_repair) ou, se for NTFS, limpa o bit dirty do $Volume.
 * Nada aqui inventa dados: o que nao se pode decidir sozinho fica no relatorio.
 */
static void scan_fsinfo_text(uint32_t value, char *out, size_t capacity)
{
    if (value == 0xFFFFFFFFu)
        snprintf(out, capacity, "?");
    else
        snprintf(out, capacity, "%u", (unsigned)value);
}

static void scan_status_text(const gfat_status_t *status, char *out,
    size_t capacity)
{
    char fsinfo[16];

    scan_fsinfo_text(status->free_fsinfo, fsinfo, sizeof(fsinfo));
    snprintf(out, capacity,
        "sujo=%d FAT#1=%s perdidos=%u cadeias=%u livres=%u FSInfo=%s",
        status->dirty,
        status->fats_differ < 0 ? "?" : (status->fats_differ != 0 ?
            "DIFERE" : "igual"), (unsigned)status->lost_clusters,
        (unsigned)status->bad_chains, (unsigned)status->free_fat, fsinfo);
}

/* Uma linha por unidade para a listagem do `corrigir` sem argumentos. */
static void scan_list_one(int number, const char *device, const char *label,
    char *out, size_t capacity)
{
    gfat_t fat;
    gntfs_t ntfs;
    int fd = open(device, O_RDONLY);

    if (fd < 0) {
        snprintf(out, capacity, "%2d  %-12s  sem acesso (errno %d)", number,
            label, errno != 0 ? errno : EIO);
        return;
    }
    memset(&fat, 0, sizeof(fat));
    if (gfat_mount(&fat, fd, 0, 0) == 0) {
        gfat_status_t status;

        if (gfat_status(&fat, &status) == 0) {
            int problems = status.dirty || status.fats_differ != 0 ||
                status.lost_clusters > 0;

            snprintf(out, capacity, "%2d  %-12s  %-6s %s%s", number, label,
                gfat_type_name(&fat), problems ? "PRECISA CORRIGIR: " :
                "limpo", problems ? (status.fats_differ != 0 ?
                    "FAT#1 difere" : (status.lost_clusters > 0 ?
                    "clusters perdidos" : "bits de estado")) : "");
        } else
            snprintf(out, capacity, "%2d  %-12s  %-6s (estado ilegivel)",
                number, label, gfat_type_name(&fat));
        gfat_unmount(&fat);
        close(fd);
        return;
    }
    memset(&ntfs, 0, sizeof(ntfs));
    if (gntfs_mount(&ntfs, fd, 0) == 0) {
        int dirty = -1;

        (void)gntfs_volume_dirty(&ntfs, &dirty);
        snprintf(out, capacity, "%2d  %-12s  %-6s $Volume %s%s", number, label,
            gntfs_type_name(&ntfs), dirty > 0 ? "SUJO" : dirty == 0 ?
            "limpo" : "?", dirty > 0 ? " (o Windows nao escreve la)" : "");
        gntfs_unmount(&ntfs);
    } else
        snprintf(out, capacity, "%2d  %-12s  desconhecido (nem FAT nem NTFS)",
            number, label);
    close(fd);
}

static int tool_scan(const char *argument, const char *msx_path)
{
    char device[EOLITE_PATH_MAX];
    char label[64];
    char line[200];
    char before[192];
    char after[192];
    char summary[TOOL_MSX_TEXT + 1];
    gfat_t fat;
    gntfs_t ntfs;
    int writable = 0;
    int fd;
    int result;
    int exit_code = 0;

    memset(before, 0, sizeof(before));
    memset(after, 0, sizeof(after));
    summary[0] = '\0';
    if (argument == NULL || argument[0] == '\0') {
        int index;
        int number = 0;
        size_t used = 0;

        printf("UNIDADES de bloco (use: corrigir <numero|etiqueta|/dev/no>)\n");
        eolite_scan_sources();
        used = (size_t)snprintf(summary, sizeof(summary), "UNIDADES\n");
        for (index = 0; index < eolite_source_count; index++) {
            if (eolite_sources[index].backend == EOLITE_BACKEND_MINIX)
                continue;
            number++;
            scan_list_one(number, eolite_sources[index].device,
                eolite_sources[index].label, line, sizeof(line));
            printf("  %s\n", line);
            if (used + strlen(line) + 2 < sizeof(summary))
                used += (size_t)snprintf(summary + used, sizeof(summary) - used,
                    "%s\n", line);
        }
        if (number == 0) {
            printf("  (nenhuma unidade de bloco encontrada)\n");
            snprintf(summary, sizeof(summary),
                "UNIDADES\nNenhuma unidade de bloco encontrada.\n");
        } else if (used + 40 < sizeof(summary))
            snprintf(summary + used, sizeof(summary) - used,
                "\nUse: corrigir <numero>\n");
        msx_file_write(msx_path, "Corrigir", summary);
        return 0;
    }
    result = tool_unit_device(argument, device, sizeof(device), label,
        sizeof(label));
    if (result != 0) {
        printf("unidade desconhecida: %s\n"
            "use `corrigir` sem argumentos para ver a lista\n", argument);
        msx_file_write(msx_path, "Corrigir",
            "Unidade desconhecida.\n\nUse `corrigir` sem argumentos para ver a "
            "lista de unidades.");
        return 1;
    }
    printf("== corrigir %s (%s) ==\n", label, device);
    fd = open(device, O_RDWR);
    writable = fd >= 0;
    if (fd < 0) {
        int error = errno != 0 ? errno : EIO;

        fd = open(device, O_RDONLY);
        if (fd < 0) {
            printf("sem acesso: %s (%d)\n", strerror(error), error);
            snprintf(summary, sizeof(summary),
                "CORRIGIR %s (%s)\nSem acesso: %s", label, device,
                strerror(error));
            msx_file_write(msx_path, "Corrigir", summary);
            return 1;
        }
        printf("aviso: aberto em somente leitura (%s) -- nada sera corrigido\n",
            strerror(error));
    }
    memset(&fat, 0, sizeof(fat));
    result = gfat_mount(&fat, fd, writable, 0);
    if (result == 0) {
        gfat_status_t before_status;
        gfat_status_t after_status;
        gfat_repair_t repair;
        int clean = 0;

        printf("volume %s, %s\n", gfat_type_name(&fat),
            fat.writable ? "escrita" : "somente leitura");
        if (gfat_status(&fat, &before_status) == 0) {
            scan_status_text(&before_status, before, sizeof(before));
            printf("antes : %s\n", before);
        }
        memset(&repair, 0, sizeof(repair));
        if (!fat.writable) {
            printf("sem escrita: o scandisk precisa da unidade aberta em "
                "escrita\n");
        } else if ((result = gfat_repair(&fat, &repair)) != 0) {
            int error = result < 0 ? -result : result;

            printf("ERRO ao corrigir: %s (%d)\n", strerror(error), error);
            exit_code = 1;
        } else {
            printf("corrigido: espelho=%s limpo=%s FAT[1]=%s perdidos "
                "libertados=%u FSInfo=%s\n",
                repair.mirror_fixed ? "sim" : "nao",
                repair.clean_bit_fixed ? "sim" : "nao",
                repair.state_fixed ? "sim" : "nao",
                (unsigned)repair.freed_clusters,
                repair.fsinfo_fixed ? "sim" : "nao");
            if (gfat_status(&fat, &after_status) == 0) {
                scan_status_text(&after_status, after, sizeof(after));
                printf("depois: %s\n", after);
                clean = after_status.dirty == 0 &&
                    after_status.fats_differ == 0 &&
                    after_status.lost_clusters == 0 &&
                    after_status.bad_chains == 0;
                if (!clean)
                    exit_code = 1;
            }
        }
        if (after[0] != '\0') {
            snprintf(summary, sizeof(summary),
                "CORRIGIR %s (%s) -- %s\n%s\n%s\n%s", label, device,
                gfat_type_name(&fat), before, after, clean ?
                "VEREDITO: volume consistente (o Windows nao deve pedir o "
                "chkdsk)" : "VEREDITO: ficaram pendencias (ver o registo no "
                "console)");
        } else
            snprintf(summary, sizeof(summary),
                "CORRIGIR %s (%s)\n%s\nNada foi corrigido.", label, device,
                before[0] != '\0' ? before : "estado ilegivel");
        gfat_unmount(&fat);
    } else {
        int fat_error = result;
        int ntfs_result;

        memset(&ntfs, 0, sizeof(ntfs));
        ntfs_result = gntfs_mount(&ntfs, fd, 0);
        if (ntfs_result != 0) {
            printf("nem FAT nem NTFS (gfat %d, gntfs %d)\n", fat_error,
                ntfs_result);
            snprintf(summary, sizeof(summary),
                "CORRIGIR %s (%s)\nNem FAT nem NTFS.", label, device);
            exit_code = 1;
        } else {
            int dirty = -1;

            printf("volume %s\n", gntfs_type_name(&ntfs));
            if (gntfs_volume_dirty(&ntfs, &dirty) != 0)
                dirty = -1;
            printf("$Volume: %s\n", dirty > 0 ? "MARCADO SUJO (o Windows nao "
                "escreve la)" : dirty == 0 ? "limpo" : "estado ilegivel");
            if (dirty > 0) {
                result = gntfs_mark_clean(&ntfs);
                if (result != 0) {
                    int error = result < 0 ? -result : result;

                    printf("nao foi possivel limpar o bit: %s (%d)%s%s\n",
                        strerror(error), error,
                        gntfs_last_error(&ntfs)[0] != '\0' ? " - " : "",
                        gntfs_last_error(&ntfs));
                    snprintf(summary, sizeof(summary),
                        "CORRIGIR %s (%s) -- NTFS\nO bit dirty nao foi "
                        "limpo: %s", label, device, strerror(error));
                    exit_code = 1;
                } else {
                    int check = -1;

                    (void)gntfs_volume_dirty(&ntfs, &check);
                    printf("bit dirty limpo (verificacao: %s)\n",
                        check == 0 ? "limpo" : "ainda sujo");
                    snprintf(summary, sizeof(summary),
                        "CORRIGIR %s (%s) -- NTFS\n$Volume marcado como "
                        "limpo.\n\nNota: um NTFS nao se verifica aqui -- isso "
                        "e o chkdsk no Windows (ou ntfsfix).", label, device);
                    exit_code = check == 0 ? 0 : 1;
                }
            } else {
                snprintf(summary, sizeof(summary),
                    "CORRIGIR %s (%s) -- NTFS\n$Volume ja estava limpo.\n\n"
                    "Um NTFS verifica-se com o chkdsk no Windows.", label,
                    device);
            }
            gntfs_unmount(&ntfs);
        }
    }
    if (ioctl(fd, DIOCFLUSH) == 0)
        printf("FLUSH CACHE (DIOCFLUSH) ok\n");
    else
        printf("FLUSH CACHE falhou (errno %d) -- desligar so depois de um "
            "fecho limpo\n", errno);
    close(fd);
    if (summary[0] == '\0')
        snprintf(summary, sizeof(summary), "CORRIGIR %s (%s)\nConcluido.",
            label, device);
    printf("\n%s\n", summary);
    msx_file_write(msx_path, "Corrigir", summary);
    return exit_code;
}

/* ------------------------------- formate -------------------------------- */
/*
 * `formate <unidade> [fat32|fat16|fat12]`: formatacao rapida (gfat_format), com
 * o mesmo espirito do `format` do DOS: escreve o BPB, o FSInfo (e a copia), as
 * duas FATs e o diretorio raiz; nao varre a area de dados. NTFS nao: isso exige
 * o Windows (ou um formatador NTFS que esta imagem nao tem), e o comando diz
 * isso em vez de fingir.
 */
static int tool_format(const char *argument, const char *msx_path)
{
    char unit[EOLITE_PATH_MAX];
    char device[EOLITE_PATH_MAX];
    char label[64];
    char type[16];
    char volume_label[32];
    char summary[TOOL_MSX_TEXT + 1];
    const char *cursor;
    gfat_format_t options;
    uint64_t total_bytes = 0;
    uint64_t free_bytes = 0;
    unsigned long long bytes;
    size_t length = 0;
    int fat_bits = 32;
    int fd;
    int result;
    int exit_code = 1;

    cursor = argument != NULL ? argument : "";
    while (*cursor == ' ')
        cursor++;
    while (*cursor != '\0' && *cursor != ' ' && length + 1 < sizeof(unit))
        unit[length++] = *cursor++;
    unit[length] = '\0';
    while (*cursor == ' ')
        cursor++;
    snprintf(type, sizeof(type), "%.15s", cursor);
    if (unit[0] == '\0') {
        printf("uso: formate <unidade> [fat32|fat16|fat12]\n"
            "exemplos: formate 1 fat32     formate /dev/c0d0p1 fat16\n"
            "AVISO: formate apaga tudo o que estiver na unidade.\n");
        msx_file_write(msx_path, "Formatar",
            "Falta a unidade.\n\nuso: formate <unidade> [fat32|fat16|fat12]\n"
            "AVISO: formate apaga tudo o que estiver na unidade.");
        return 1;
    }
    if (strncasecmp(type, "ntfs", 4) == 0) {
        printf("NTFS: formatar NTFS nao esta disponivel nesta imagem\n"
            "(exigiria um formatador NTFS; o Windows faz isso).\n"
            "Formatar em FAT: formate %s fat32\n", unit);
        msx_file_write(msx_path, "Formatar",
            "NTFS nao suportado.\n\nEsta imagem nao tem formatador NTFS -- "
            "use o Windows. Em FAT: formate <unidade> fat32.");
        return 1;
    }
    if (type[0] != '\0') {
        if (strstr(type, "12") != NULL)
            fat_bits = 12;
        else if (strstr(type, "16") != NULL)
            fat_bits = 16;
        else if (strstr(type, "32") != NULL)
            fat_bits = 32;
        else {
            printf("tipo desconhecido: %s (use fat32, fat16 ou fat12)\n", type);
            msx_file_write(msx_path, "Formatar",
                "Tipo desconhecido. Use fat32, fat16 ou fat12.");
            return 1;
        }
    }
    result = tool_unit_device(unit, device, sizeof(device), label, sizeof(label));
    if (result != 0) {
        printf("unidade desconhecida: %s\nuse `corrigir` sem argumentos para "
            "ver a lista\n", unit);
        msx_file_write(msx_path, "Formatar",
            "Unidade desconhecida.\n\nUse `corrigir` sem argumentos para ver a "
            "lista de unidades.");
        return 1;
    }
    printf("AVISO: formate apaga tudo o que estiver em %s (%s)\n", label,
        device);
    fd = open(device, O_RDWR);
    if (fd < 0) {
        int error = errno != 0 ? errno : EIO;

        printf("sem escrita em %s: %s (%d)\n", device, strerror(error), error);
        snprintf(summary, sizeof(summary), "FORMATAR %s (%s)\nSem escrita: %s",
            label, device, strerror(error));
        msx_file_write(msx_path, "Formatar", summary);
        return 1;
    }
    /*
     * O tamanho vem do DRIVER, por DIOCGETP (minix_sizeup), e nao do lseek:
     * num dispositivo de bloco do MINIX o lseek(fd, 0, SEEK_END) devolve 0
     * (nao ha "fim de ficheiro" para consultar), e era por isso que o
     * `formate` dizia que nao conseguia obter o tamanho. u64_t aguenta
     * discos grandes; o off_t de 32 bits rebentava acima de 2 GiB.
     */
    {
        u64_t device_size = 0;

        if (minix_sizeup(device, &device_size) != 0 ||
            (unsigned long long)device_size == 0) {
            off_t seeked = lseek(fd, 0, SEEK_END);

            if (seeked > 0)
                device_size = (u64_t)seeked;
        }
        bytes = (unsigned long long)device_size;
    }
    if (bytes == 0) {
        printf("nao foi possivel ler o tamanho de %s\n", device);
        snprintf(summary, sizeof(summary),
            "FORMATAR %s (%s)\nNao foi possivel ler o tamanho do dispositivo.",
            label, device);
        msx_file_write(msx_path, "Formatar", summary);
        close(fd);
        return 1;
    }
    printf("formate: %s -- %lld KiB, FAT%d rapida\n", device,
        (long long)(bytes / 1024), fat_bits);
    memset(&options, 0, sizeof(options));
    options.fat_bits = fat_bits;
    snprintf(options.label, sizeof(options.label), "GIROTRON");
    result = gfat_format(fd, (uint64_t)bytes / 512, &options);
    if (result != 0) {
        int error = result < 0 ? -result : result;

        printf("ERRO ao formatar: %s (%d)\n", strerror(error), error);
        printf("(o tipo pode nao servir a este tamanho: num disco grande use "
            "fat32; num pequeno, fat16/fat12)\n");
        snprintf(summary, sizeof(summary),
            "FORMATAR %s (%s)\nErro: %s (%d)\n\nO tipo pode nao servir a este "
            "tamanho -- experimente outro.", label, device, strerror(error),
            error);
    } else {
        gfat_t check;

        memset(&check, 0, sizeof(check));
        volume_label[0] = '\0';
        if (gfat_mount(&check, fd, 1, 0) == 0) {
            if (gfat_volume_info(&check, volume_label, sizeof(volume_label),
                    &total_bytes, &free_bytes) == 0)
                printf("volume: %s etiqueta=%s total=%llu KiB livres=%llu KiB\n",
                    gfat_type_name(&check),
                    volume_label[0] != '\0' ? volume_label : "?",
                    (unsigned long long)(total_bytes / 1024),
                    (unsigned long long)(free_bytes / 1024));
            gfat_unmount(&check);
        }
        snprintf(summary, sizeof(summary),
            "FORMATADO: %s (%s)\nFAT%d, etiqueta GIROTRON, %llu KiB, %llu KiB "
            "livres\n\nO volume ja pode ser aberto no Eolita.", label, device,
            fat_bits, (unsigned long long)(bytes / 1024),
            (unsigned long long)(free_bytes / 1024));
        exit_code = 0;
    }
    if (ioctl(fd, DIOCFLUSH) == 0)
        printf("FLUSH CACHE (DIOCFLUSH) ok\n");
    else
        printf("FLUSH CACHE falhou (errno %d)\n", errno);
    close(fd);
    printf("\n%s\n", summary);
    msx_file_write(msx_path, "Formatar", summary);
    return exit_code;
}

/* ------------------------- Lancar e despachar --------------------------- */

static int
tool_inet(const char *argument, const char *msx_path)
{
    FILE *file;

    (void)argument;
    net_activate();

    file = fopen(msx_path, "w");
    if (file != NULL) {
        fprintf(file, "INET\n");
        fprintf(file, "Rede: a ligar o inet (arranque manual).\n");
        fprintf(file, "Estado e log em /var/run/girotron-net.log.\n");
        fclose(file);
    }
    return 0;
}

/* Comando `senha` do console (definido junto ao registo da senha, no fim). */
static int tool_password(const char *argument, const char *msx_path);

static int console_tool_run(console_tool_t tool, const char *argument,
    const char *msx_path)
{
    switch (tool) {
    case CONSOLE_TOOL_PKGIN:
        {
            static const char *paths[] = {
                "/usr/pkg/bin/pkgin", "/usr/pkg/sbin/pkgin", "/usr/bin/pkgin"
            };
            char args[CONSOLE_INPUT_MAX + 1];
            char *argv[20];
            char *token;
            int count = 1;
            size_t index;

            snprintf(args, sizeof(args), "%s", argument);
            token = strtok(args, " \t");
            while (token != NULL && count < 19) {
                argv[count++] = token;
                token = strtok(NULL, " \t");
            }
            if (token != NULL) {
                msx_file_write(msx_path, "pkgin", "Demasiados argumentos.");
                return 1;
            }
            if (count == 1)
                argv[count++] = "-h";
            argv[count] = NULL;
            for (index = 0; index < sizeof(paths) / sizeof(paths[0]); index++) {
                if (access(paths[index], X_OK) != 0)
                    continue;
                argv[0] = (char *)paths[index];
                execv(paths[index], argv);
            }
            /*
             * Sem pkgin externo na imagem: o gestor embutido faz o trabalho com
             * o que existe (HTTP + gzip + tar). Nao corre scripts de instalacao
             * dos pacotes -- e diz isso na saida, para ninguem supor o contrario.
             * A rede continua a ser MANUAL (R7 do PROCEDIMENTO-GERAL): o
             * `update`/`install` so funcionam depois de o operador ligar o inet.
             */
            printf("pkgin embutido (http + gzip + tar; sem scripts de "
                "instalacao)\n");
            printf("rede: se estiver desligada, corra `inet` primeiro "
                "(arranque automatico desativado por politica)\n");
            argv[0] = (char *)"pkgin";
            return gpkgin_main(count, argv, stdout);
        }
    case CONSOLE_TOOL_PING:
        return tool_ping(argument, msx_path);
    case CONSOLE_TOOL_SCAN:
        return tool_scan(argument, msx_path);
    case CONSOLE_TOOL_FORMAT:
        return tool_format(argument, msx_path);
    case CONSOLE_TOOL_INET:
        return tool_inet(argument, msx_path);
    case CONSOLE_TOOL_SENHA:
        return tool_password(argument, msx_path);
    default:
        return 1;
    }
}

/*
 * Corre o comando num filho. O filho escreve a saida no ficheiro que o
 * `console_poll` ja le e o codigo de saida no ficheiro de estado; o pai segue
 * logo (nunca espera). Devolve o pid ou < 0.
 */
static pid_t console_tool_spawn(console_tool_t tool, const char *argument,
    const char *output_path, const char *exit_path, const char *msx_path)
{
    pid_t child = fork();

    if (child != 0)
        return child;
    {
        int fd = open(output_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);

        if (fd >= 0) {
            (void)dup2(fd, STDOUT_FILENO);
            (void)dup2(fd, STDERR_FILENO);
            if (fd > STDERR_FILENO)
                close(fd);
        }
    }
    {
        int code = console_tool_run(tool, argument, msx_path);
        int fd = open(exit_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);

        if (fd >= 0) {
            char text[16];
            int length = snprintf(text, sizeof(text), "%d", code);

            if (length > 0)
                (void)write(fd, text, (size_t)length);
            close(fd);
        }
    }
    _exit(0);
}

/* Nome do comando embutido no inicio da linha? Devolve o tipo e os argumentos. */
static console_tool_t console_tool_recognise(const char *command,
    char *argument, size_t capacity)
{
    static const struct {
        const char *name;
        console_tool_t tool;
    } tools[] = {
        { "ping", CONSOLE_TOOL_PING },
        { "corrigir", CONSOLE_TOOL_SCAN },
        { "scandisk", CONSOLE_TOOL_SCAN },
        { "formate", CONSOLE_TOOL_FORMAT },
        { "format", CONSOLE_TOOL_FORMAT },
        { "inet", CONSOLE_TOOL_INET },
        { "rede", CONSOLE_TOOL_INET },
        { "senha", CONSOLE_TOOL_SENHA },
        { "pkgin", CONSOLE_TOOL_PKGIN }
    };
    size_t index;

    for (index = 0; index < sizeof(tools) / sizeof(tools[0]); index++) {
        size_t length = strlen(tools[index].name);
        const char *rest;

        if (strncmp(command, tools[index].name, length) != 0)
            continue;
        rest = command + length;
        if (*rest != '\0' && *rest != ' ')
            continue;
        while (*rest == ' ')
            rest++;
        snprintf(argument, capacity, "%s", rest);
        return tools[index].tool;
    }
    return CONSOLE_TOOL_NONE;
}

/* Lanca um comando embutido a partir do console (a interface nao espera). */
static void console_run_tool(struct app_window *window, int slot,
    console_tool_t tool)
{
    char command[CONSOLE_INPUT_MAX + 1];
    char argument[CONSOLE_INPUT_MAX + 1];
    char output_path[64];
    char exit_path[64];
    char msx_path[64];
    pid_t child;

    snprintf(command, sizeof(command), "%s", window->console_input);
    console_text_append_text(slot, "\n$ ");
    console_text_append_text(slot, command);
    console_text_append_text(slot, "\n");
    (void)console_tool_recognise(command, argument, sizeof(argument));
    console_output_paths(slot, output_path, sizeof(output_path), exit_path,
        sizeof(exit_path));
    console_tool_msx_path(slot, msx_path, sizeof(msx_path));
    unlink(output_path);
    unlink(exit_path);
    unlink(msx_path);
    child = console_tool_spawn(tool, argument, output_path, exit_path,
        msx_path);
    if (child < 0) {
        console_text_append_text(slot,
            "[nao foi possivel lancar o comando]\n");
        return;
    }
    window->console_pid = child;
    window->console_running = 1;
    window->console_read_offset = 0;
    window->console_scroll = 0;
    window->console_input[0] = '\0';
    window->console_input_length = 0;
    snprintf(window->result, sizeof(window->result),
        "Comando em execucao (pid %d).", (int)child);
}

/* Abre a caixa MSX com o resumo que o filho deixou (se deixou). */
static void msx_show_file(const char *path)
{
    char buffer[TOOL_MSX_TEXT + 1];
    char *body;
    ssize_t got;
    int fd;

    fd = open(path, O_RDONLY);
    if (fd < 0)
        return;
    got = read(fd, buffer, sizeof(buffer) - 1);
    close(fd);
    unlink(path);
    if (got <= 0)
        return;
    buffer[got] = '\0';
    body = strchr(buffer, '\n');
    if (body == NULL) {
        msx_box("GiroTron", buffer);
        return;
    }
    *body++ = '\0';
    msx_box(buffer, body);
}

static void console_tool_show_msx(int slot)
{
    char path[64];

    console_tool_msx_path(slot, path, sizeof(path));
    msx_show_file(path);
}

/* ------------------- Eolita: botao CORRIGIR (scandisk) ------------------ */
/*
 * O botao CR do Eolita corre o mesmo scandisk do console na unidade ABERTA.
 * O volume e fechado antes (o reparador precisa do dispositivo inteiro) e
 * reaberto no fim; a caixa MSX diz o que se passou. O trabalho corre num filho,
 * pelo que a janela continua utilizavel enquanto o disco e varrido.
 */
#define EOLITE_JOB_MAX MAX_WINDOWS
static pid_t eolite_job_pid[EOLITE_JOB_MAX];

/* Drag-and-drop copies; it never silently deletes the source. The worker has
 * a private window/clipboard snapshot, while the desktop keeps drawing. */
/*
 * Copia o item arrastado para a janela Eolita de destino. Esta separado de
 * eolite_drop() para o arrastar/soltar para o ambiente de trabalho usar
 * exatamente a mesma maquinaria (clipboard + copia num filho, origem sempre
 * preservada) em vez de um segundo copiador.
 */
static void eolite_copy_to_window(struct app_window *from, int source,
    eolite_item_t *item, struct app_window *to, int slot)
{
    pid_t child;
    char path[64];

    (void)source;
    if (to == NULL || !to->open)
        return;
    if (to->app != APP_FILES || to->eolite_mode != EOLITE_MODE_LIST)
        return;
    if (eolite_job_pid[slot] > 0) {
        msx_box("Copiar", "Ja existe uma operacao nesta janela.");
        return;
    }
    /* A raw-volume copy has no canonical ancestor lookup. Reject same
     * volume directory drops instead of risking recursive self-copy. */
    if (eolite_item_is_directory(item) &&
        from->eolite_source == to->eolite_source) {
        msx_box("Copiar pasta", "Para pastas na mesma unidade use copiar/colar "
            "fora da pasta de origem. Arrastar pastas entre unidades e permitido.");
        return;
    }
    eolite_job_msx_path(slot, path, sizeof(path));
    unlink(path);
    child = fork();
    if (child < 0) {
        msx_box("Copiar", "Nao foi possivel iniciar a copia.");
        return;
    }
    if (child == 0) {
        to->eolite_clipboard_cut = 0;
        /* Save the complete source before changing the destination. */
        eolite_copy_selected(from, item);
        to->eolite_clipboard_backend = from->eolite_clipboard_backend;
        to->eolite_clipboard_source = from->eolite_clipboard_source;
        to->eolite_clipboard_cluster = from->eolite_clipboard_cluster;
        to->eolite_clipboard_is_dir = from->eolite_clipboard_is_dir;
        to->eolite_clipboard_size = from->eolite_clipboard_size;
        snprintf(to->eolite_clipboard, sizeof(to->eolite_clipboard),
            "%s", from->eolite_clipboard);
        snprintf(to->eolite_clipboard_dir, sizeof(to->eolite_clipboard_dir),
            "%s", from->eolite_clipboard_dir);
        snprintf(to->eolite_clipboard_device,
            sizeof(to->eolite_clipboard_device), "%s",
            from->eolite_clipboard_device);
        eolite_paste_run(to, slot);
        msx_file_write(path, "Copiar: arrastar e largar", to->eolite_message);
        _exit(0);
    }
    eolite_job_pid[slot] = child;
    snprintf(to->eolite_message, sizeof(to->eolite_message),
        "A copiar %s... (origem preservada)", item->name);
    dirty = 1;
}

static void eolite_drop(void)
{
    int source = file_drag_slot;
    int i;
    eolite_item_t *item;
    struct app_window *from;

    file_drag_slot = -1;
    if (source < 0 || !windows[source].open)
        return;
    from = &windows[source];
    if (!file_drag_moved) {
        if (file_drag_open)
            eolite_enter(from, source);
        return;
    }
    item = eolite_selected_item(from, source);
    if (item == NULL || strcmp(item->name, "..") == 0)
        return;
    for (i = z_count - 1; i >= 0; i--) {
        int slot = z_order[i];
        struct app_window *to = &windows[slot];

        if (to->minimized || cursor_x < to->x ||
            cursor_x >= to->x + to->width || cursor_y < to->y ||
            cursor_y >= to->y + to->height)
            continue;
        eolite_copy_to_window(from, source, item, to, slot);
        return;
    }
    /*
     * Nao caiu em nenhuma janela do Eolita: o destino e o AMBIENTE DE TRABALHO.
     * Cria-se um ATALHO (nao uma copia): o ficheiro escondido
     * /desktop/<nome>.origem guarda "<device>\n<pasta>" e o ambiente mostra so'
     * o nome final. O duplo-clique abre o Eolita na origem.
     */
    {
        char side[EOLITE_PATH_MAX + EOLITE_NAME_MAX + 16];
        const char *dev = (from->eolite_source >= 0 &&
            from->eolite_source < eolite_source_count) ?
            eolite_sources[from->eolite_source].device : "";
        FILE *file;

        snprintf(side, sizeof(side), "%s/%s.origem", DESKTOP_DIR, item->name);
        file = fopen(side, "w");
        if (file == NULL) {
            msx_box("Ambiente", "Nao consegui criar o atalho no ambiente de "
                "trabalho (/desktop).");
            return;
        }
        fprintf(file, "%s\n%s\n", dev, from->eolite_dir);
        fclose(file);
        desktop_icons_rescan();
        dirty = 1;
    }
}

static void eolite_corrigir(struct app_window *window, int slot)
{
    char output_path[64];
    char exit_path[64];
    char msx_path[64];
    char device[EOLITE_PATH_MAX];
    pid_t child;

    if (slot < 0 || slot >= EOLITE_JOB_MAX)
        return;
    if (eolite_job_pid[slot] > 0) {
        msx_box("Corrigir", "Ja esta a correr um scandisk nesta janela.\n"
            "Espere pela caixa com o resultado.");
        return;
    }
    if (window->eolite_source < 0 ||
        window->eolite_source >= eolite_source_count)
        return;
    if (eolite_sources[window->eolite_source].backend == EOLITE_BACKEND_MINIX) {
        msx_box("Corrigir", "Esta unidade e a RAM-disk (sistema MINIX, MFS).\n\n"
            "Nao ha FAT nem NTFS para corrigir aqui.\n"
            "Escolha uma unidade HD ou USB no Goto.");
        return;
    }
    snprintf(device, sizeof(device), "%s",
        eolite_sources[window->eolite_source].device);
    eolite_close_volume(slot);
    snprintf(output_path, sizeof(output_path), "/tmp/girotron-eolite-%d.out",
        slot);
    snprintf(exit_path, sizeof(exit_path), "/tmp/girotron-eolite-%d.exit", slot);
    eolite_job_msx_path(slot, msx_path, sizeof(msx_path));
    unlink(output_path);
    unlink(exit_path);
    unlink(msx_path);
    child = console_tool_spawn(CONSOLE_TOOL_SCAN, device, output_path,
        exit_path, msx_path);
    if (child < 0) {
        msx_box("Corrigir", "Nao foi possivel lancar o scandisk.");
        return;
    }
    eolite_job_pid[slot] = child;
    snprintf(window->eolite_message, sizeof(window->eolite_message),
        "corrigir %s...", device);
    dirty = 1;
}

/* Chamado no ciclo principal: recolhe os pedidos do Eolita sem bloquear. */
static void eolite_job_poll(void)
{
    int slot;

    /* Sonda de volumes (filho): aqui so se recolhe texto, sem I/O de disco. A
     * do arranque so' e' lancada quando a entrada estiver viva. */
    eolite_boot_scan_poll();
    eolite_diag_poll();
    for (slot = 0; slot < EOLITE_JOB_MAX; slot++) {
        int status;

        if (eolite_job_pid[slot] <= 0)
            continue;
        if (waitpid(eolite_job_pid[slot], &status, WNOHANG) !=
            eolite_job_pid[slot])
            continue;
        eolite_job_pid[slot] = 0;
        {
            char path[64];

            eolite_job_msx_path(slot, path, sizeof(path));
            msx_show_file(path);
        }
        if (windows[slot].open && windows[slot].app == APP_FILES) {
            (void)eolite_open_source(&windows[slot], slot);
            windows[slot].eolite_needs_refresh = 1;
        }
        dirty = 1;
    }
}

static void console_run(struct app_window *window, int slot)
{
    char command[CONSOLE_INPUT_MAX + 1];
    char script[CONSOLE_INPUT_MAX * 2 + 512];
    char output_path[64];
    char exit_path[64];
    pid_t child;
    int written;
    size_t args_length;

    if (window->console_input_length == 0 && window->console_args_length == 0)
        return;
    /* Espacos a mais no fim nao devem mudar o comando (nem esconder `sonda`). */
    while (window->console_input_length > 0 &&
        window->console_input[window->console_input_length - 1] == ' ') {
        window->console_input_length--;
        window->console_input[window->console_input_length] = '\0';
    }
    while (window->console_args_length > 0 &&
        window->console_args[window->console_args_length - 1] == ' ') {
        window->console_args_length--;
        window->console_args[window->console_args_length] = '\0';
    }
    if (window->console_input_length == 0 && window->console_args_length == 0)
        return;
    if (window->console_input_length == 0) {
        /* So parametros: nada a executar. */
        snprintf(window->result, sizeof(window->result),
            "Escreva o comando na linha de cima (a de baixo sao os "
            "parametros).");
        return;
    }
    memcpy(command, window->console_input, window->console_input_length + 1);
    /*
     * EOLITA pelas duas linhas: `eolita` + a pasta nos parametros abre o
     * explorador nessa pasta. E o uso pedido para a segunda linha -- o mesmo
     * vale para qualquer programa externo, que recebe os parametros como argv.
     */
    if (strcmp(command, "eolita") == 0 || strcmp(command, "explorador") == 0) {
        char folder[EOLITE_PATH_MAX];

        if (window->console_args_length > 0)
            snprintf(folder, sizeof(folder), "%s", window->console_args);
        else
            snprintf(folder, sizeof(folder), "/");
        if (folder[0] != '/') {
            char absolute[EOLITE_PATH_MAX];

            snprintf(absolute, sizeof(absolute), "/%s", folder);
            snprintf(folder, sizeof(folder), "%s", absolute);
        }
        window->console_input[0] = '\0';
        window->console_input_length = 0;
        window->console_args[0] = '\0';
        window->console_args_length = 0;
        window->console_line = 0;
        console_text_append_text(slot, "\n$ eolita ");
        console_text_append_text(slot, folder);
        console_text_append_text(slot, "\n");
        if (desktop_open_folder(folder))
            console_text_append_text(slot, "Eolita aberto nessa pasta.\n");
        else
            console_text_append_text(slot,
                "Nao foi possivel abrir o Eolita.\n");
        dirty = 1;
        return;
    }
    /* reboot / REBOOT / sair / SAIR: reset FORCADO sem esperar nada. */
    if (strcmp(command, "reboot") == 0 || strcmp(command, "REBOOT") == 0 ||
        strcmp(command, "sair") == 0 || strcmp(command, "SAIR") == 0) {
        console_text_append_text(slot, "\n[reboot forcado...]\n");
        (void)desktop_reboot(RB_AUTOBOOT);
        dirty = 1;
        return;
    }
    /* Sonda: binario independente /usr/bin/sonda (minix/commands/girotron_sonda)
     * que so' le os registos de /var/run e escreve o relatorio no clipboard.
     * O console lanca-o como os comandos externos: a saida vai para o ficheiro
     * do slot (console_poll le-o) e o filho e' recolhido por console_reap com
     * waitpid(WNOHANG) -- o ciclo da interface nunca espera por ele. */
    if (strcmp(command, "sonda") == 0) {
        console_output_paths(slot, output_path, sizeof(output_path),
            exit_path, sizeof(exit_path));
        unlink(output_path);
        unlink(exit_path);
        child = fork();
        if (child < 0) {
            console_text_append_text(slot,
                "\n[sonda] erro: nao foi possivel criar processo\n");
            snprintf(window->result, sizeof(window->result),
                "Falha ao lancar /usr/bin/sonda (errno %d).", errno);
            dirty = 1;
            return;
        }
        if (child == 0) {
            int console_out;

            console_out = open(output_path, O_WRONLY | O_CREAT | O_TRUNC,
                0644);
            if (console_out >= 0) {
                dup2(console_out, STDOUT_FILENO);
                dup2(console_out, STDERR_FILENO);
                close(console_out);
            }
            execl("/usr/bin/sonda", "sonda", (char *)NULL);
            _exit(127);
        }
        window->console_pid = child;
        window->console_running = 1;
        window->console_read_offset = 0;
        window->console_scroll = 0;
        window->console_input[0] = '\0';
        window->console_input_length = 0;
        window->console_args[0] = '\0';
        window->console_args_length = 0;
        window->console_line = 0;
        console_text_append_text(slot,
            "\n$ sonda (binario /usr/bin/sonda, leitura de /var/run)\n");
        snprintf(window->result, sizeof(window->result),
            "Sonda a correr (pid %d). O relatorio fica em "
            "/var/run/girotron-clipboard.txt.", (int)child);
        dirty = 1;
        return;
    }
    /* ping / corrigir / formate: tambem embutidos, num filho (a interface
     * continua viva enquanto o comando corre). */
    {
        char tool_argument[CONSOLE_INPUT_MAX + 1];
        console_tool_t tool = console_tool_recognise(command, tool_argument,
            sizeof(tool_argument));

        if (tool != CONSOLE_TOOL_NONE) {
            /* Sem parametros proprios na linha 2, vale o que la estiver. */
            if (tool_argument[0] == '\0' && window->console_args_length > 0)
                snprintf(tool_argument, sizeof(tool_argument), "%s",
                    window->console_args);
            console_run_tool(window, slot, tool);
            dirty = 1;
            return;
        }
    }
    console_text_append_text(slot, "\n$ ");
    console_text_append_text(slot, command);
    args_length = window->console_args_length;
    if (args_length > 0) {
        console_text_append_text(slot, " ");
        console_text_append_text(slot, window->console_args);
    }
    console_text_append_text(slot, "\n");
    console_output_paths(slot, output_path, sizeof(output_path),
        exit_path, sizeof(exit_path));
    /* Sem apagar os ficheiros antigos, o varrimento voltaria a ler a saida do
     * comando anterior a partir do offset zero. */
    unlink(output_path);
    unlink(exit_path);
    written = snprintf(script, sizeof(script),
        "exec >%s 2>&1; { %s%s%s ; }; printf '%%d' $? > %s",
        output_path, command,
        args_length > 0 ? " " : "", window->console_args, exit_path);
    if (written < 0 || (size_t)written >= sizeof(script)) {
        console_text_append_text(slot,
            "[comando demasiado longo para executar]\n");
        return;
    }
    child = fork();
    if (child < 0) {
        snprintf(window->result, sizeof(window->result),
            "Falha ao lancar o comando (errno %d).", errno);
        return;
    }
    if (child == 0) {
        execl("/bin/sh", "sh", "-c", script, (char *)NULL);
        _exit(127);
    }
    window->console_pid = child;
    window->console_running = 1;
    window->console_read_offset = 0;
    window->console_scroll = 0;
    window->console_input[0] = '\0';
    window->console_input_length = 0;
    window->console_args[0] = '\0';
    window->console_args_length = 0;
    window->console_line = 0;
    snprintf(window->result, sizeof(window->result),
        "Comando em execucao (pid %d).", (int)child);
}

static void console_copy(struct app_window *window, int slot)
{
    int fd;
    ssize_t bytes;

    fd = open(CONSOLE_CLIPBOARD_PATH, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        snprintf(window->result, sizeof(window->result),
            "Nao foi possivel escrever o clipboard (errno %d).", errno);
        return;
    }
    bytes = write(fd, console_text[slot], console_text_length[slot]);
    close(fd);
    if (bytes < 0) {
        snprintf(window->result, sizeof(window->result),
            "Falha ao copiar o log (errno %d).", errno);
        return;
    }
    snprintf(window->result, sizeof(window->result),
        "Log copiado (%u bytes) em %s.", (unsigned)console_text_length[slot],
        CONSOLE_CLIPBOARD_PATH);
}

/* Activa o botao que o TAB escolheu (o ENTER sem comando chega aqui). */
static void console_button_activate(struct app_window *window, int slot)
{
    switch (window->console_button_focus) {
    case CONSOLE_BUTTON_CLEAR:
        console_reset(slot);
        break;
    case CONSOLE_BUTTON_COPY:
        console_copy(window, slot);
        break;
    case CONSOLE_BUTTON_PROBE:
        /* O botao e' o `sonda` simples (so' leitura): a prova de escrita so'
         * se pede escrevendo `escrita` nos parametros. */
        console_probe(window, slot);
        break;
    default:
        console_run(window, slot);
        break;
    }
}

/* ============================= Sonda GiroTron =============================
 *
 * Comando `sonda` do console (embutido, nao passa pelo /bin/sh).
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

/* O que sobra do tecto do relatorio (SONDA_REPORT_MAX) para o que falta
 * escrever: a copia de um registo nunca passa disto. */
static size_t sonda_room;

/* Escreve no relatorio e guarda os primeiros 255 bytes no espelho em memoria
 * (sonda_report), o excerto que o console volta a mostrar depois de LIMPAR. */
static void sonda_emit(FILE *report, const char *bytes, size_t length)
{
    if (report == NULL || length == 0 || sonda_room == 0)
        return;
    if (length > sonda_room)
        length = sonda_room;
    fwrite(bytes, 1, length, report);
    sonda_room -= length;
    if (sonda_report_length < 255) {
        size_t keep = length;

        if (keep > 255 - sonda_report_length)
            keep = 255 - sonda_report_length;
        memcpy(sonda_report + sonda_report_length, bytes, keep);
        sonda_report_length += keep;
        sonda_report[sonda_report_length] = '\0';
    }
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
    if (strftime(value, capacity, TASKBAR_CLOCK_FORMAT, local) == 0)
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

static void sonda_report_header(FILE *report, time_t now)
{
    const char *stamp = now != (time_t)-1 ? ctime(&now) : NULL;

    sonda_line(report, "SONDA GIROTRON  %s",
        stamp != NULL ? stamp : "(hora indisponivel)\n");
    sonda_line(report, "== leitura dos registos de /var/run (so' leitura) ==\n");
    sonda_line(report, "  a sonda nao abre dispositivos, nao lanca processos, nao espera\n");
    sonda_line(report, "  nada e nao altera o sistema: copia os registos que o arranque, os\n");
    sonda_line(report, "  servicos e o Gerenciador de Status ja' gravaram em /var/run (RAM).\n");
    sonda_line(report, "  relatorio completo em " CONSOLE_CLIPBOARD_PATH "\n");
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
static void sonda_publish(struct app_window *window, int slot,
    unsigned long total)
{
    char excerpt[SONDA_CONSOLE_EXCERPT + 1];
    char size_text[32];
    FILE *report;
    size_t bytes;

    report = fopen(CONSOLE_CLIPBOARD_PATH, "r");
    bytes = report != NULL ? fread(excerpt, 1, SONDA_CONSOLE_EXCERPT, report)
                           : 0;
    if (report != NULL)
        fclose(report);
    excerpt[bytes] = '\0';
    if (bytes == SONDA_CONSOLE_EXCERPT) {
        char *cut = strrchr(excerpt, '\n');

        if (cut != NULL)
            *cut = '\0';
    }
    console_text_append_text(slot, "\n[sonda] leitura dos registos de "
        "/var/run:\n");
    console_text_append(slot, excerpt, strlen(excerpt));
    if (excerpt[0] != '\0' && excerpt[strlen(excerpt) - 1] != '\n')
        console_text_append_text(slot, "\n");
    snprintf(size_text, sizeof(size_text), "%lu", total);
    console_text_append_text(slot, "[sonda] relatorio completo (");
    console_text_append_text(slot, size_text);
    console_text_append_text(slot, " bytes) em " CONSOLE_CLIPBOARD_PATH
        "; F11 no Eolita grava " SONDA_CLIPBOARD_NAME ".\n");
    snprintf(window->result, sizeof(window->result),
        "Sonda pronta (%lu bytes) em " CONSOLE_CLIPBOARD_PATH
        "; F11 no Eolita grava " SONDA_CLIPBOARD_NAME ".", total);
    msx_box("Sonda GiroTron", window->result);
}

/*
 * O comando `sonda` (e o botao SONDA): le os registos de /var/run e escreve o
 * relatorio no clipboard, aqui, no processo da interface -- sem fork, sem
 * sleep, sem alarm e sem /dev. Sao ficheiros de /var/run (mfs, RAM): a leitura
 * e' barata e nao ha disco pelo meio (ver o cabecalho desta seccao).
 */
static int console_probe(struct app_window *window, int slot)
{
    FILE *report;
    time_t now = time(NULL);
    unsigned long total;

    console_text_append_text(slot,
        "\n$ sonda (so' leitura dos registos de /var/run)\n");
    report = fopen(CONSOLE_CLIPBOARD_PATH, "w");
    if (report == NULL) {
        snprintf(window->result, sizeof(window->result),
            "Sonda: nao foi possivel escrever %s (errno %d: %s).",
            CONSOLE_CLIPBOARD_PATH, errno, strerror(errno));
        msx_box("Sonda GiroTron", window->result);
        return -1;
    }
    sonda_room = SONDA_REPORT_MAX - SONDA_BUDGET_RESERVE;
    sonda_report_length = 0;
    sonda_report[0] = '\0';
    sonda_write_report(report, now);
    if (fclose(report) != 0) {
        snprintf(window->result, sizeof(window->result),
            "Sonda: falha ao fechar %s (errno %d: %s).",
            CONSOLE_CLIPBOARD_PATH, errno, strerror(errno));
        msx_box("Sonda GiroTron", window->result);
        return -1;
    }
    total = (unsigned long)((SONDA_REPORT_MAX - SONDA_BUDGET_RESERVE) - sonda_room);
    sonda_publish(window, slot, total);
    return 0;
}

/*
 * Linhas VISUAIS do console com a largura atual da janela. Uma linha logica
 * comprida (a sonda escreve linhas enormes) ocupa varias linhas visuais: e
 * esta contagem que o scroll usa, para o texto nunca sair da janela.
 */
static int console_visual_total(const struct app_window *window, int slot)
{
    text_wrap_t wrap;
    char line[CONSOLE_ROW_MAX];
    int x = window->x + WINDOW_PAD_X;
    int limit = window->x + window->width - WINDOW_PAD_X;
    int total = 0;

    if (slot < 0 || slot >= MAX_WINDOWS)
        return 0;
    text_wrap_begin(&wrap, console_text[slot], console_text_length[slot],
        text_columns(x, limit, 1));
    while (text_wrap_next(&wrap, line, sizeof(line)))
        total++;
    return total;
}

static void terminal_scroll(struct app_window *window, int code)
{
    int slot = (int)(window - windows);
    int maximum = console_visual_total(window, slot) - CONSOLE_VISIBLE_LINES;

    if (maximum < 0)
        maximum = 0;
    switch (code) {
    case INPUT_KEY_PAGE_UP:
        window->console_scroll += CONSOLE_VISIBLE_LINES;
        break;
    case INPUT_KEY_PAGE_DOWN:
        if (window->console_scroll > CONSOLE_VISIBLE_LINES)
            window->console_scroll -= CONSOLE_VISIBLE_LINES;
        else
            window->console_scroll = 0;
        break;
    case INPUT_KEY_DOWN_ARROW:
        if (window->console_scroll > 0)
            window->console_scroll--;
        break;
    default:
        window->console_scroll++;
        break;
    }
    /* Scroll em linhas VISUAIS: nunca passa do que existe. */
    if (window->console_scroll > (size_t)maximum)
        window->console_scroll = (size_t)maximum;
    dirty = 1;
}

static void terminal_key(struct app_window *window,
    const struct input_event *event)
{
    int slot = (int)(window - windows);
    char ch;

    if (event->code == INPUT_KEY_DOWN_ARROW) {
        /* Desce para a linha dos PARAMETROS (o que se escreve passa a ser o
         * argv do comando: `eolita` + `/usr`). */
        window->console_line = 1;
        dirty = 1;
        return;
    }
    if (event->code == INPUT_KEY_UP_ARROW) {
        window->console_line = 0;
        dirty = 1;
        return;
    }
    if (event->code == INPUT_KEY_TAB) {
        /* TAB percorre os botoes do console (EXECUTAR/LIMPAR/COPIAR/SONDA). */
        window->console_button_focus =
            (window->console_button_focus + 1) % CONSOLE_BUTTON_COUNT;
        dirty = 1;
        return;
    }
    if (event->code == INPUT_KEY_ENTER) {
        if (window->console_input_length == 0 &&
            window->console_args_length == 0)
            console_button_activate(window, slot);
        else
            console_run(window, slot);
        dirty = 1;
        return;
    }
    if (event->code == INPUT_KEY_BACKSPACE) {
        if (window->console_line == 1) {
            if (window->console_args_length > 0) {
                window->console_args_length--;
                window->console_args[window->console_args_length] = '\0';
            }
        } else if (window->console_input_length > 0) {
            window->console_input_length--;
            window->console_input[window->console_input_length] = '\0';
        }
        dirty = 1;
        return;
    }
    ch = key_to_char(event->code);
    if (ch == '\0')
        return;
    if (window->console_line == 1) {
        if (window->console_args_length < CONSOLE_INPUT_MAX) {
            window->console_args[window->console_args_length] = ch;
            window->console_args_length++;
            window->console_args[window->console_args_length] = '\0';
            dirty = 1;
        }
    } else if (window->console_input_length < CONSOLE_INPUT_MAX) {
        window->console_input[window->console_input_length] = ch;
        window->console_input_length++;
        window->console_input[window->console_input_length] = '\0';
        dirty = 1;
    }
}

static void terminal_click(struct app_window *window, int local_x, int y,
    int content_y)
{
    int slot = (int)(window - windows);
    int buttons_y = content_y + CONSOLE_BUTTON_OFFSET;
    int x = 20;

    if (y < buttons_y || y > buttons_y + CONSOLE_BUTTON_HEIGHT)
        return;
    if (local_x >= x && local_x <= x + CONSOLE_BUTTON_EXEC_WIDTH) {
        window->console_button_focus = CONSOLE_BUTTON_EXEC;
        console_run(window, slot);
    } else {
        x += CONSOLE_BUTTON_EXEC_WIDTH + CONSOLE_BUTTON_GAP;
        if (local_x >= x && local_x <= x + CONSOLE_BUTTON_CLEAR_WIDTH) {
            window->console_button_focus = CONSOLE_BUTTON_CLEAR;
            console_reset(slot);
        } else {
            x += CONSOLE_BUTTON_CLEAR_WIDTH + CONSOLE_BUTTON_GAP;
            if (local_x >= x && local_x <= x + CONSOLE_BUTTON_COPY_WIDTH) {
                window->console_button_focus = CONSOLE_BUTTON_COPY;
                console_copy(window, slot);
            } else {
                x += CONSOLE_BUTTON_COPY_WIDTH + CONSOLE_BUTTON_GAP;
                if (local_x >= x &&
                    local_x <= x + CONSOLE_BUTTON_PROBE_WIDTH) {
                    window->console_button_focus = CONSOLE_BUTTON_PROBE;
                    console_probe(window, slot);
                } else {
                    return;
                }
            }
        }
    }
    dirty = 1;
}

static void draw_terminal(struct app_window *window)
{
    int slot = (int)(window - windows);
    int x = window->x + WINDOW_PAD_X + 8;
    int limit_x = window->x + window->width - WINDOW_PAD_X;
    int title_y = window->y + TITLE_HEIGHT + CONSOLE_TITLE_OFFSET;
    int rows_y = window->y + TITLE_HEIGHT + CONSOLE_ROWS_OFFSET;
    int row = 0;
    size_t length = console_text_length[slot];
    const char *text = console_text[slot];

    /* Cabecalho: paragrafo (nunca sai da janela; parte-se nas palavras). */
    (void)draw_text_paragraph(x, title_y, limit_x,
        "Console: `sonda` + ENTER le os registos de /var/run; TAB escolhe "
        "botao; ALT+TAB janelas; COPIAR -> /var/run", rgb(37, 99, 235), 1,
        CONSOLE_LINE_HEIGHT, 2);
    if (length == 0) {
        int hint_y = rows_y;

        hint_y = draw_text_paragraph(x, hint_y, limit_x,
            "Escreva um comando e prima ENTER. Comandos uteis:",
            rgb(100, 116, 139), 1, CONSOLE_LINE_HEIGHT, 0);
        hint_y = draw_text_paragraph(x, hint_y, limit_x,
            "sonda  (so' leitura dos registos de /var/run; vai para o clipboard)",
            rgb(100, 116, 139), 1, CONSOLE_LINE_HEIGHT, 0);
        (void)draw_text_paragraph(x, hint_y, limit_x,
            "cat /var/run/devmand-debug.log; cat /var/run/girotron-boot.log",
            rgb(100, 116, 139), 1, CONSOLE_LINE_HEIGHT, 0);
    }
    /*
     * A saida e partida nas PALAVRAS: as linhas da sonda sao enormes e antes
     * saiam da janela (o texto ia para fora do painel). O scroll conta linhas
     * VISUAIS, por isso o texto continua todo legivel, uma janela de cada vez.
     */
    {
        text_wrap_t wrap;
        char visible[CONSOLE_ROW_MAX];
        int total = console_visual_total(window, slot);
        int first;
        int visual_row = 0;

        if (total > CONSOLE_VISIBLE_LINES)
            first = total - CONSOLE_VISIBLE_LINES -
                (int)window->console_scroll;
        else
            first = 0;
        if (first < 0)
            first = 0;
        text_wrap_begin(&wrap, text, length, text_columns(x, limit_x, 1));
        while (text_wrap_next(&wrap, visible, sizeof(visible))) {
            if (visual_row++ < first)
                continue;
            draw_text_raw(x, rows_y + row * CONSOLE_LINE_HEIGHT, visible,
                rgb(15, 23, 42), 1);
            if (++row >= CONSOLE_VISIBLE_LINES)
                break;
        }
    }
    {
        int input_y = window->y + TITLE_HEIGHT + CONSOLE_INPUT_OFFSET;
        int args_y = window->y + TITLE_HEIGHT + CONSOLE_ARGS_OFFSET;
        char input_line[CONSOLE_INPUT_MAX + 8];
        char args_line[CONSOLE_INPUT_MAX + 8];

        /*
         * Duas linhas: o COMANDO e os seus PARAMETROS. O marcador ">>" aponta
         * para a linha que esta a ser escrita (as setas sobe/desce mudam de
         * linha). Para o Eolita, os parametros sao a pasta a abrir:
         * `eolita` + `/usr`.
         */
        snprintf(input_line, sizeof(input_line), ">%s%s",
            window->console_input, window->console_running ? " ..." : "");
        (void)draw_text_paragraph(x, input_y, limit_x, input_line,
            window->console_line == 0 ? rgb(30, 41, 59) : rgb(100, 116, 139),
            1, CONSOLE_LINE_HEIGHT, 0);
        snprintf(args_line, sizeof(args_line), "P:%s",
            window->console_args);
        (void)draw_text_paragraph(x, args_y, limit_x, args_line,
            window->console_line == 1 ? rgb(30, 41, 59) : rgb(100, 116, 139),
            1, CONSOLE_LINE_HEIGHT, 0);
        if (window->console_scroll > 0)
            draw_text_raw(x, args_y + CONSOLE_LINE_HEIGHT + 2,
                "scroll ativo (setas/PgUp/PgDn)", rgb(100, 116, 139), 1);
    }
    {
        int buttons_y = window->y + TITLE_HEIGHT + CONSOLE_BUTTON_OFFSET;
        int clear_x = x + CONSOLE_BUTTON_EXEC_WIDTH + CONSOLE_BUTTON_GAP;
        int copy_x = clear_x + CONSOLE_BUTTON_CLEAR_WIDTH +
            CONSOLE_BUTTON_GAP;
        int probe_x = copy_x + CONSOLE_BUTTON_COPY_WIDTH +
            CONSOLE_BUTTON_GAP;
        int focus = window->console_button_focus;

        /* O botao com foco (TAB) fica com a cor viva; os outros mais apagados. */
        draw_button(x, buttons_y, CONSOLE_BUTTON_EXEC_WIDTH,
            CONSOLE_BUTTON_HEIGHT, "EXECUTAR",
            focus == CONSOLE_BUTTON_EXEC ? rgb(37, 99, 235) :
                rgb(148, 163, 184));
        draw_button(clear_x, buttons_y, CONSOLE_BUTTON_CLEAR_WIDTH,
            CONSOLE_BUTTON_HEIGHT, "LIMPAR",
            focus == CONSOLE_BUTTON_CLEAR ? rgb(100, 116, 139) :
                rgb(203, 213, 225));
        draw_button(copy_x, buttons_y, CONSOLE_BUTTON_COPY_WIDTH,
            CONSOLE_BUTTON_HEIGHT, "COPIAR",
            focus == CONSOLE_BUTTON_COPY ? rgb(22, 163, 74) :
                rgb(187, 247, 208));
        draw_button(probe_x, buttons_y, CONSOLE_BUTTON_PROBE_WIDTH,
            CONSOLE_BUTTON_HEIGHT, "SONDA",
            focus == CONSOLE_BUTTON_PROBE ? rgb(217, 119, 6) :
                rgb(253, 186, 116));
        if (window->result[0] != '\0')
            (void)draw_text_paragraph(x, buttons_y + CONSOLE_BUTTON_HEIGHT + 10,
                window->x + window->width - WINDOW_PAD_X, window->result,
                rgb(71, 85, 105), 1, CONSOLE_LINE_HEIGHT, 3);
    }
}

static void draw_storage(struct app_window *window)
{
    int x = window->x + 20;
    int y = window->y + TITLE_HEIGHT + 20;
    int result;
    char status_text[96];
    char boot_status[96];
    char at_wini_status[64];
    char pci_status[64];
    char usb_status[96];
    const char *device_path;
    girotron_hdc_status_t status;

    draw_button(x, y, 142, 28, "HDC / FORMATAR",
        window->storage_tab == 0 ? rgb(37, 99, 235) : rgb(100, 116, 139));
    draw_button(x + 152, y, 142, 28, "USB POS-BOOT",
        window->storage_tab == 1 ? rgb(37, 99, 235) : rgb(100, 116, 139));
    y += 36;
    if (window->storage_tab == 1) {
        read_status_component("/var/run/girotron-usb.status",
            usb_status, sizeof(usb_status));
        if (usb_status[0] == '\0')
            snprintf(usb_status, sizeof(usb_status), "desativado");
        draw_text(x, y, "SERVICOS USB DESATIVADOS DURANTE O BOOT.",
            rgb(30, 41, 59), 1);
        draw_text(x, y + 22,
            "Solicite aqui a ativacao posterior de devmand e usbd.",
            rgb(71, 85, 105), 1);
        snprintf(status_text, sizeof(status_text), "USB: %s", usb_status);
        draw_text(x, y + 48, status_text, rgb(30, 41, 59), 1);
        draw_button(x, y + 82, 190, 34, "ATIVAR USB AGORA",
            strncmp(usb_status, "desativado", 10) == 0 ?
                rgb(37, 99, 235) : rgb(100, 116, 139));
        if (window->result[0] != '\0')
            draw_text(x, y + 128, window->result, rgb(30, 41, 59), 1);
        draw_storage_diagnostics(window, y + 148);
        return;
    }

    /* Sem IPC no desenho: o estado do servico vem do ficheiro escrito pelo rc
     * e o detalhe da regiao so existe depois de uma accao do utilizador. */
    read_status_component("/var/run/girotron-hdc-boot.status",
        boot_status, sizeof(boot_status));
    if (boot_status[0] == '\0' || strcmp(boot_status, "ativo") != 0) {
        window->storage_confirmation = 0;
        read_status_component("/var/run/girotron-at-wini.status",
            at_wini_status, sizeof(at_wini_status));
        read_status_component("/var/run/girotron-pci.status",
            pci_status, sizeof(pci_status));
        snprintf(status_text, sizeof(status_text), "DISCO: %s",
            GIROTRON_HDC_RAW_DEVICE_UNCONFIGURED);
        draw_text(x, y, status_text, rgb(30, 41, 59), 1);
        if (boot_status[0] == '\0')
            snprintf(status_text, sizeof(status_text),
                "HDC: nao-iniciado (status ausente)");
        else
            snprintf(status_text, sizeof(status_text), "HDC: %s",
                boot_status);
        draw_text(x, y + 30, status_text, rgb(185, 28, 28), 1);
        if (at_wini_status[0] != '\0') {
            snprintf(status_text, sizeof(status_text), "AT_WINI: %s",
                at_wini_status);
            draw_text(x, y + 50, status_text, rgb(71, 85, 105), 1);
        }
        if (pci_status[0] != '\0') {
            snprintf(status_text, sizeof(status_text), "PCI: %s",
                pci_status);
            draw_text(x, y + 70, status_text, rgb(71, 85, 105), 1);
        }
        draw_usb_disk_presence(x, y + 92);
        if (window->result[0] != '\0')
            draw_text(x, y + 128, window->result, rgb(30, 41, 59), 1);
        draw_storage_diagnostics(window, y + 148);
        return;
    }
    if (!storage_detail_valid) {
        snprintf(status_text, sizeof(status_text), "DISCO: %s",
            GIROTRON_HDC_RAW_DEVICE_UNCONFIGURED);
        draw_text(x, y, status_text, rgb(30, 41, 59), 1);
        draw_text(x, y + 30,
            "HDC ativo; detalhe por recolher (clique/TAB actualiza).",
            rgb(71, 85, 105), 1);
        draw_usb_disk_presence(x, y + 92);
        if (window->result[0] != '\0')
            draw_text(x, y + 128, window->result, rgb(30, 41, 59), 1);
        draw_storage_diagnostics(window, y + 148);
        return;
    }
    status = storage_detail;
    result = storage_detail_result;
    if (result != 0) {
        memset(&status, 0, sizeof(status));
        status.state = GIROTRON_HDC_STATE_IPC_FAILED;
        status.error = result;
    }
    if (window->storage_confirmation &&
        status.state != GIROTRON_HDC_STATE_NOT_FORMATTED) {
        window->storage_confirmation = 0;
    }
    device_path = status.device_path[0] != '\0' ?
        status.device_path : GIROTRON_HDC_RAW_DEVICE_UNCONFIGURED;

    if (window->storage_confirmation) {
        draw_text(x, y, "FORMATAR DISCO HDC?",
            rgb(185, 28, 28), 1);
        snprintf(status_text, sizeof(status_text), "DISCO: %s", device_path);
        draw_text(x, y + 20, status_text, rgb(30, 41, 59), 1);
        snprintf(status_text, sizeof(status_text),
            "LBA INICIAL: %u", status.region_start_lba);
        draw_text(x, y + 38, status_text, rgb(30, 41, 59), 1);
        snprintf(status_text, sizeof(status_text), "REGIAO: %u SETORES (%u MIB)",
            status.region_sectors, status.region_sectors / 2048);
        draw_text(x, y + 56, status_text, rgb(30, 41, 59), 1);
        draw_text(x, y + 74, "MBR 0XDA VALIDADA. CONFIRME MANUALMENTE.",
            rgb(185, 28, 28), 1);
        draw_text(x, y + 92, "ENTER confirma; ESC cancela.",
            rgb(71, 85, 105), 1);
        draw_button(x, y + 120, 110, 34, "CANCELAR", rgb(100, 116, 139));
        draw_button(x + 128, y + 120, 174, 34, "CONFIRMAR",
            rgb(185, 28, 28));
        draw_storage_diagnostics(window, y + 164);
        return;
    }

    snprintf(status_text, sizeof(status_text), "DISCO: %s", device_path);
    draw_text(x, y, status_text, rgb(30, 41, 59), 1);
    switch (status.state) {
    case GIROTRON_HDC_STATE_ENDPOINT_ABSENT:
        snprintf(status_text, sizeof(status_text),
            "Endpoint HDC ausente (errno %d).", status.error);
        draw_text(x, y + 30, status_text, rgb(185, 28, 28), 1);
        break;
    case GIROTRON_HDC_STATE_IPC_FAILED:
        snprintf(status_text, sizeof(status_text),
            "Falha IPC HDC (erro %d).", status.error);
        draw_text(x, y + 30, status_text, rgb(185, 28, 28), 1);
        break;
    case GIROTRON_HDC_STATE_DEVICE_ERROR:
        snprintf(status_text, sizeof(status_text),
            "Erro dispositivo (errno %d).", status.error);
        draw_text(x, y + 30, status_text, rgb(185, 28, 28), 1);
        break;
    case GIROTRON_HDC_STATE_NOT_FORMATTED:
        draw_text(x, y + 30, "Regiao nao formatada; MBR 0XDA valida.",
            rgb(185, 28, 28), 1);
        break;
    case GIROTRON_HDC_STATE_READY:
        snprintf(status_text, sizeof(status_text),
            "Regiao pronta; registros: %d.", status.record_count);
        draw_text(x, y + 30, status_text, rgb(21, 128, 61), 1);
        break;
    }
    if (status.region_sectors != 0) {
        snprintf(status_text, sizeof(status_text),
            "LBA %u; %u setores (%u MIB).",
            status.region_start_lba, status.region_sectors,
            status.region_sectors / 2048);
        draw_text(x, y + 50, status_text, rgb(71, 85, 105), 1);
    }
    if (status.state == GIROTRON_HDC_STATE_NOT_FORMATTED) {
        draw_button(x, y + 82, 120, 34, "FORMATAR", rgb(37, 99, 235));
    } else {
        /* Sem botao a ocupar a area: mostra sempre se ha disco USB. */
        draw_usb_disk_presence(x, y + 92);
    }
    if (window->result[0] != '\0') {
        draw_text(x, y + 128, window->result, rgb(30, 41, 59), 1);
    }
    draw_storage_diagnostics(window, y + 148);
}

static void draw_window(int slot)
{
    struct app_window *window = &windows[slot];
    uint32_t title = slot == active_window ?
        rgb(248, 250, 252) : rgb(226, 232, 240);
    int x = window->x;
    int y = window->y;
    int title_y = y + TITLE_HEIGHT / 2;
    int band = TITLE_HEIGHT - WINDOW_RADIUS;
    int row;

    if (!window->open || window->minimized)
        return;
    if (band < 0)
        band = 0;
    fill_round_rect(x + 5, y + 7, window->width, window->height,
        WINDOW_RADIUS, rgb(15, 23, 42));
    fill_round_rect(x, y, window->width, window->height, WINDOW_RADIUS,
        rgb(255, 255, 255));
    /* Barra de titulo com os cantos superiores redondos. */
    fill_round_rect(x, y, window->width, TITLE_HEIGHT, WINDOW_RADIUS, title);
    /* A base da barra tem de ficar reta: fecha os recortes que o mesmo raio
     * deixou abertos nos dois cantos inferiores da barra. */
    for (row = band; row < TITLE_HEIGHT; row++) {
        fill_rect(x, y + row, WINDOW_RADIUS, 1, title);
        fill_rect(x + window->width - WINDOW_RADIUS, y + row,
            WINDOW_RADIUS, 1, title);
    }
    fill_rect(x, y + TITLE_HEIGHT, window->width, 1, rgb(203, 213, 225));
    draw_circle(x + 16, title_y, 6, rgb(239, 68, 68));
    draw_circle(x + 36, title_y, 6, rgb(234, 179, 8));
    draw_circle(x + 56, title_y, 6, rgb(34, 197, 94));
    /* O titulo tambem obedece a margem: um nome comprido acaba em "...". */
    window_clip_title(window);
    draw_text(x + 74, y + 10, app_title(window->app),
        rgb(51, 65, 85), 1);
    text_clip_end();

    /* Regra de padding: tudo o que o programa desenhar fica dentro da
     * margem interior da janela (ver o bloco no topo do ficheiro). */
    window_clip_begin(window);
    switch (window->app) {
    case APP_HOME: draw_home(window); break;
    case APP_MEMORY: draw_memory(window); break;
    case APP_FILES: draw_files(window); break;
    case APP_TERMINAL: draw_terminal(window); break;
    case APP_STORAGE: draw_storage(window); break;
    case APP_PLAYER: draw_player(window); break;
    case APP_LLM: draw_llm(window); break;
    case APP_STATUS: draw_status(window); break;
    case APP_PROCS: draw_procs(window); break;
    case APP_ASSOC: draw_assoc(window); break;
    case APP_SHELL: draw_shell(window); break;
    }
    text_clip_end();
}

static void draw_cursor(void)
{
    int i;
    for (i = 0; i < 13; i++) {
        fill_rect(cursor_x, cursor_y + i, 1, 1, rgb(15, 23, 42));
        if (i < 9)
            fill_rect(cursor_x + i / 2, cursor_y + i, 1, 1,
                rgb(255, 255, 255));
    }
    for (i = 0; i < 7; i++)
        fill_rect(cursor_x + 2 + i, cursor_y + 7 + i, 2, 1,
            rgb(15, 23, 42));
}

/*
 * Relogio da barra de tarefas (topo do ecra).
 *
 * O ciclo principal chama taskbar_clock_tick() em cada iteracao (o mesmo sitio
 * do balao MSG): quando o segundo muda, o texto muda e o ecra e redesenhado.
 * localtime() respeita o fuso do MINIX (TZ) e nao le o RTC: e um calculo, pelo
 * que nao acrescenta I/O ao ciclo.
 */
static char taskbar_clock[TASKBAR_CLOCK_MAX];
static time_t taskbar_clock_second = (time_t)-1;

static int taskbar_clock_tick(void)
{
    time_t now = time(NULL);
    struct tm *local;
    char text[TASKBAR_CLOCK_MAX];

    if (now == (time_t)-1 || now == taskbar_clock_second)
        return 0;
    local = localtime(&now);
    if (local == NULL)
        return 0;
    if (strftime(text, sizeof(text), TASKBAR_CLOCK_FORMAT, local) == 0)
        return 0;
    taskbar_clock_second = now;
    if (strcmp(text, taskbar_clock) == 0)
        return 0;
    snprintf(taskbar_clock, sizeof(taskbar_clock), "%s", text);
    return 1;
}

/*
 * Modal do CTRL+ALT+DEL: reiniciar com contagem regressiva de 10 s ou apagar
 * (power off). Desenhado por cima de tudo no fim de draw_desktop().
 */
/* Prototipos: o modal usa funcoes definidas mais abaixo no ficheiro. */
static void desktop_boot_log(const char *format, ...);
static int open_input_devices(void);
static void close_input_devices(void);

/* ==================== Modal de drivers (CTRL+ALT+U) ======================
 *
 * Janela modal para ver e gerir os drivers de dispositivos sem sair da
 * interface. Le o que o sistema ja publica (os /var/run/girotron-*.status, o
 * girotron-hdc.log e o devmand-debug.log) e oferece tres acoes:
 *
 *   RELER   - volta a ler o estado (nunca escreve no disco)
 *   ENTRADA - reabre /dev/kbdmux e /dev/mousemux sem reiniciar o desktop
 *             (ver PRINCIPIO-DA-INTERFACE.md: a entrada e importante e nunca
 *             bloqueante)
 *   FECHAR  - sai da modal
 *
 * E tambem o lugar onde a politica de controladores fica visivel: diz qual
 * HCD ficou ativo e avisa quando o teclado/rato podem estar a vir so da
 * emulacao PS/2 do BIOS (o que explica o teclado que morre quando o driver
 * toma o EHCI -- ver _tools/resalvas-intel-amd.md, secao 8).
 */
#define DRIVERS_MODAL_LINES 20
#define DRIVERS_MODAL_ACTIONS 5

static int drivers_modal_active;
static int drivers_modal_focus;
static int drivers_modal_lines;
/* Linhas ja roladas na area de texto (PgUp/PgDn). */
static int drivers_modal_scroll;
static char drivers_modal_text[DRIVERS_MODAL_LINES][80];
static const char *const drivers_modal_actions[DRIVERS_MODAL_ACTIONS] = {
    "RELER", "ENTRADA", "INET", "REDE", "FECHAR"
};

static void drivers_modal_add(const char *format, ...)
{
    va_list args;

    if (drivers_modal_lines >= DRIVERS_MODAL_LINES)
        return;
    va_start(args, format);
    vsnprintf(drivers_modal_text[drivers_modal_lines],
        sizeof(drivers_modal_text[0]), format, args);
    va_end(args);
    drivers_modal_lines++;
}

static void drivers_modal_add_component(const char *label, const char *path)
{
    char status[64];

    read_status_component(path, status, sizeof(status));
    drivers_modal_add("%-8s: %s", label, status[0] != '\0' ? status :
        "(sem ficheiro)");
}

/*
 * Conta linhas de um ficheiro que contenham uma marca (o devmand-debug.log e
 * o diario dos drivers). Devolve -1 e o errno quando o ficheiro nao existe.
 */
static int drivers_modal_count(const char *path, const char *needle, int *error)
{
    FILE *file;
    char line[256];
    int count = 0;

    *error = 0;
    file = fopen(path, "r");
    if (file == NULL) {
        *error = errno;
        return -1;
    }
    while (fgets(line, sizeof(line), file) != NULL) {
        if (strstr(line, needle) != NULL)
            count++;
    }
    fclose(file);
    return count;
}

/*
 * Primeira linha de um ficheiro (os contadores do usbd vivem numa so linha:
 * /var/run/girotron-urbstats).
 */
static void drivers_modal_first_line(const char *path, char *out,
    size_t capacity)
{
    FILE *file = fopen(path, "r");

    out[0] = '\0';
    if (file == NULL)
        return;
    if (fgets(out, (int)capacity, file) != NULL)
        out[strcspn(out, "\r\n")] = '\0';
    fclose(file);
}

/* Ultima linha do diario do USB que contenha a marca (o HCD ativo). */
static void drivers_modal_last_line(const char *path, const char *needle,
    char *out, size_t capacity)
{
    FILE *file;
    char line[256];

    out[0] = '\0';
    file = fopen(path, "r");
    if (file == NULL)
        return;
    while (fgets(line, sizeof(line), file) != NULL) {
        char *found = strstr(line, needle);

        if (found == NULL)
            continue;
        found += strlen(needle);
        while (*found == ' ' || *found == ':')
            found++;
        snprintf(out, capacity, "%s", found);
    }
    fclose(file);
}

static void drivers_modal_refresh(void)
{
    char hcd[64];
    char ports[64];
    char urbs[96];
    int error;
    int matched;
    int launched;
    int parse_errors;

    drivers_modal_lines = 0;
    drivers_modal_scroll = 0;
    drivers_modal_add("Drivers de dispositivos (CTRL+ALT+U)");
    drivers_modal_add_component("USB", "/var/run/girotron-usb.status");
    drivers_modal_add_component("PCI", "/var/run/girotron-pci.status");
    drivers_modal_add_component("ENTRADA", "/var/run/girotron-input.status");
    drivers_modal_add_component("PCKBD", "/var/run/girotron-pckbd.status");
    drivers_modal_add_component("HDC", "/var/run/girotron-hdc-boot.status");

    /*
     * O HCD e quem decide tudo: se ele nao ve dispositivos nas portas,
     * nenhum driver pode aparecer. A modal diz isso com numeros, porque foi
     * exatamente aqui que o teste de hardware de 2026-11-28 mostrou
     * "ports/devices 5/0" (teclado e rato ligados as portas do xHCI, que o
     * menu 4 nao inicializa).
     */
    drivers_modal_last_line("/var/run/girotron-hdc.log",
        "active host controller", hcd, sizeof(hcd));
    drivers_modal_last_line("/var/run/girotron-hdc.log",
        "ports/devices", ports, sizeof(ports));
    if (hcd[0] == '\0')
        drivers_modal_add("HCD ativo: (o usbd ainda nao publicou)");
    else if (ports[0] == '\0')
        drivers_modal_add("HCD ativo: %s", hcd);
    else
        drivers_modal_add("HCD ativo: %s  portas/disp: %s", hcd, ports);

    /* URBs: submits=0 com 0 dispositivos = problema fisico, nao driver. */
    drivers_modal_first_line("/var/run/girotron-urbstats", urbs,
        sizeof(urbs));
    drivers_modal_add("URBs: %s", urbs[0] != '\0' ? urbs :
        "(sem /var/run/girotron-urbstats)");

    /*
     * Um .cfg invalido faz o devmand rejeitar o ficheiro TODO e nenhum driver
     * USB chega a ser registado. O lexer do devmand (usb_scan.l) nao tem
     * comentarios: texto solto no ficheiro produz tokens e erro de sintaxe --
     * foi por isso que o usb_hid.cfg com comentarios deixou o teclado e o
     * rato USB "ausentes". A modal conta esses erros e grita.
     */
    parse_errors = drivers_modal_count("/var/run/devmand-debug.log",
        "parsing error", &error);
    matched = drivers_modal_count("/var/run/devmand-debug.log",
        "matched for", &error);
    launched = drivers_modal_count("/var/run/devmand-debug.log",
        "launched driver", &error);
    if (parse_errors > 0)
        drivers_modal_add("ALERTA: %d erro(s) de sintaxe nos .cfg (driver "
            "USB nao registado)", parse_errors);
    else if (matched < 0)
        drivers_modal_add("devman: sem /var/run/devmand-debug.log");
    else
        drivers_modal_add("devman: interfaces=%d drivers lancados=%d",
            matched, launched > 0 ? launched : 0);

    drivers_modal_add("kbdmux=%s mousemux=%s usb_kbd=%s usb_mouse=%s",
        access("/dev/kbdmux", R_OK) == 0 ? "ok" : "ausente",
        access("/dev/mousemux", R_OK) == 0 ? "ok" : "ausente",
        access("/dev/usb_keyboard0", R_OK) == 0 ? "ok" : "ausente",
        access("/dev/usb_mouse0", R_OK) == 0 ? "ok" : "ausente");
    drivers_modal_add("usb_disk0=%s usb_disk2=%s pedido USB=%s",
        access("/dev/usb_disk0", R_OK) == 0 ? "ok" : "ausente",
        access("/dev/usb_disk2", R_OK) == 0 ? "ok" : "ausente",
        access("/var/run/girotron-usb.request", F_OK) == 0 ?
            "pendente" : "nenhum");
    /*
     * Conexao de rede: o estado que o /etc/girotron-netinit publica. Sem esta
     * linha, "a internet nao funciona" nao diz se a rede nunca arrancou
     * (falta /etc/girotron-net-enable), se nao ha driver, ou se o inet/DHCP
     * falhou. O `ping` do Eolita usa exatamente este estado no relatorio.
     */
    {
        char net[64];

        read_status_component("/var/run/girotron-net.status", net,
            sizeof(net));
        if (!net[0])
            snprintf(net, sizeof(net), "sem estado (netinit nao correu)");
        drivers_modal_add("REDE: %s", net);
        drivers_modal_add("INTERNET: %s",
            access("/etc/girotron-net-enable", F_OK) == 0 ?
                "ligada (comando ping ativo)" :
                "desligada (falta /etc/girotron-net-enable)");
    }
    drivers_modal_add(" ");
    drivers_modal_add("Portas AZUIS sao do xHCI; com o EHCI forcado");
    drivers_modal_add("ligue teclado/pen na porta USB 2.0 (preta).");
    drivers_modal_add("HCD com 0 dispositivos = nada a enumerar.");
    drivers_modal_add("ENTRADA reabre kbdmux/mousemux sem reiniciar.");
}

static void drivers_modal_open(void)
{
    drivers_modal_refresh();
    drivers_modal_active = 1;
    drivers_modal_focus = 0;
    dirty = 1;
    desktop_boot_log("modal de drivers aberta (CTRL+ALT+U)");
}

static void drivers_modal_run_action(void)
{
    switch (drivers_modal_focus) {
    case 0:
        drivers_modal_refresh();
        dirty = 1;
        break;
    case 1:
        /* Repor entrada: fecha e reabre, para nao ficar um fd morto. */
        close_input_devices();
        (void)open_input_devices();
        drivers_modal_refresh();
        desktop_boot_log("modal de drivers: entrada reposta "
            "(teclado=%s rato=%s)",
            keyboard_fd >= 0 ? "aberto" : "ausente",
            mouse_fd >= 0 ? "aberto" : "ausente");
        dirty = 1;
        break;
    case 2:
        /* ATIVAR INET: arranca o inet agora (manual). net_activate corre
         * num filho, pelo que a interface nao espera (R3). */
        net_activate();
        drivers_modal_refresh();
        desktop_boot_log("modal de drivers: ATIVAR INET pedido");
        dirty = 1;
        break;
    case 3:
        /* REDE: modal de configuracao de internet (DHCP ou IP estatico). */
        netcfg_modal_open();
        break;
    default:
        drivers_modal_active = 0;
        dirty = 1;
        break;
    }
}

/* Devolve 1 quando consumiu a tecla (a modal engole a entrada enquanto aberta). */
static int drivers_modal_key(const struct input_event *event)
{
    if (!drivers_modal_active)
        return 0;
    if (event->value != INPUT_PRESS)
        return 1;
    switch (event->code) {
    case INPUT_KEY_ESCAPE:
    case INPUT_KEY_F10:
        drivers_modal_active = 0;
        dirty = 1;
        return 1;
    case INPUT_KEY_TAB:
    case INPUT_KEY_RIGHT_ARROW:
    case INPUT_KEY_DOWN_ARROW:
        drivers_modal_focus = (drivers_modal_focus + 1) %
            DRIVERS_MODAL_ACTIONS;
        dirty = 1;
        return 1;
    case INPUT_KEY_LEFT_ARROW:
    case INPUT_KEY_UP_ARROW:
        drivers_modal_focus = (drivers_modal_focus +
            DRIVERS_MODAL_ACTIONS - 1) % DRIVERS_MODAL_ACTIONS;
        dirty = 1;
        return 1;
    case INPUT_KEY_PAGE_UP:
        drivers_modal_scroll -= 5;
        if (drivers_modal_scroll < 0)
            drivers_modal_scroll = 0;
        dirty = 1;
        return 1;
    case INPUT_KEY_PAGE_DOWN:
        drivers_modal_scroll += 5;
        dirty = 1;
        return 1;
    case INPUT_KEY_ENTER:
        drivers_modal_run_action();
        return 1;
    case INPUT_KEY_R:
        drivers_modal_refresh();
        dirty = 1;
        return 1;
    default:
        return 1;
    }
}

static void draw_drivers_modal(void)
{
    int box_w = 600;
    int box_h = 420;
    int x;
    int y;
    int i;
    int button_y;
    int text_x;
    int text_limit;
    int body_y;
    int visible;
    int total;
    char body[DRIVERS_MODAL_LINES * 80 + 1];
    size_t used = 0;

    if (!drivers_modal_active)
        return;
    if (box_w > (int)screen_width - 20)
        box_w = (int)screen_width - 20;
    if (box_h > (int)screen_height - 40)
        box_h = (int)screen_height - 40;
    if (box_h < 240)
        box_h = 240;
    x = ((int)screen_width - box_w) / 2;
    y = ((int)screen_height - box_h) / 2;
    if (y < 30)
        y = 30;
    text_x = x + 18;
    text_limit = x + box_w - 18;
    button_y = y + box_h - 40;

    /* Sombra/borda para destacar o modal do resto do ecra. */
    fill_round_rect(x - 3, y - 3, box_w + 6, box_h + 6, WINDOW_RADIUS + 2,
        rgb(15, 23, 42));
    fill_round_rect(x, y, box_w, box_h, WINDOW_RADIUS, rgb(255, 255, 255));
    draw_text(x + 18, y + 12, "DRIVERS DE DISPOSITIVOS", rgb(15, 23, 42), 2);
    /* Primeira linha do relatorio (atalho) em destaque, com wrapping. */
    if (drivers_modal_lines > 0)
        (void)draw_text_paragraph(text_x, y + 38, text_limit,
            drivers_modal_text[0], rgb(37, 99, 235), 1, 15, 2);

    /*
     * O resto e UM paragrafo: cada linha do relatorio e partida nas palavras,
     * pelo que nada sai do painel. PgUp/PgDn rolam quando nao cabe.
     */
    body[0] = '\0';
    for (i = 1; i < drivers_modal_lines; i++) {
        int written = snprintf(body + used, sizeof(body) - used, "%s%s",
            used > 0 ? "\n" : "", drivers_modal_text[i]);

        if (written <= 0 || (size_t)written >= sizeof(body) - used)
            break;
        used += (size_t)written;
    }
    body_y = y + 60;
    visible = (button_y - 26 - body_y) / 15;
    if (visible < 1)
        visible = 1;
    total = text_paragraph_lines(text_x, text_limit, body, 1);
    if (drivers_modal_scroll > total - visible)
        drivers_modal_scroll = total - visible;
    if (drivers_modal_scroll < 0)
        drivers_modal_scroll = 0;
    (void)draw_text_paragraph_from(text_x, body_y, text_limit, body,
        rgb(51, 65, 85), 1, 15, drivers_modal_scroll, visible);

    if (total > visible) {
        char indicator[48];

        snprintf(indicator, sizeof(indicator), "linha %d-%d de %d",
            drivers_modal_scroll + 1, drivers_modal_scroll + visible, total);
        draw_text(text_x, button_y - 20, indicator, rgb(100, 116, 139), 1);
        draw_text(x + box_w - 18 - 16 * 6, button_y - 20, "PgUp/PgDn rolam",
            rgb(100, 116, 139), 1);
    } else {
        draw_text(text_x, button_y - 20,
            "TAB/setas escolhem, ENTER confirma, ESC fecha",
            rgb(100, 116, 139), 1);
    }

    for (i = 0; i < DRIVERS_MODAL_ACTIONS; i++) {
        int bx = x + 14 + i * 116;
        uint32_t color = i == drivers_modal_focus ? rgb(37, 99, 235) :
            rgb(71, 85, 105);

        draw_button(bx, button_y, 110, 28, drivers_modal_actions[i], color);
        if (i == drivers_modal_focus)
            draw_focus_outline(bx - 3, button_y - 3, 116, 34,
                rgb(37, 99, 235));
    }
}

/*
 * -------------------- CONFIGURACAO DE INTERNET ---------------------------
 *
 * Modal (CTRL+ALT+N e botao "REDE" no modal de drivers) que deixa o operador
 * escolher DHCP ou IP estatico. Existe porque no PC real o DHCP nem sempre
 * entrega um endereco -- e sem IP o ai_netd falhava com
 * "socket: Device not configured (6)". O que se grava aqui vai para
 * /var/run/girotron-netcfg; o /etc/girotron-netinit le esse ficheiro e aplica
 * ifconfig/add_route (estatico) ou dhcpd (DHCP).
 */
#define NETCFG_FOCUS_COUNT 5      /* 0=modo, 1=ip, 2=mascara, 3=gw, 4=aplicar */
static int netcfg_active;
static int netcfg_focus;
static int netcfg_static;         /* 0 = DHCP, 1 = estatico */
static char netcfg_ip[16] = "192.168.1.50";
static char netcfg_mask[16] = "255.255.255.0";
static char netcfg_gw[16] = "192.168.1.1";
static char netcfg_note[72];

/* Tecla -> caractere de IP (so digitos e ponto). */
static char netcfg_key_char(int code)
{
    if (code >= INPUT_KEY_1 && code <= INPUT_KEY_9)
        return (char)('1' + (code - INPUT_KEY_1));
    if (code == INPUT_KEY_0)
        return '0';
    if (code == INPUT_KEY_PERIOD)
        return '.';
    return '\0';
}

/* Campo de texto em edicao (1=ip, 2=mascara, 3=gw); 0 fora da edicao. */
static char *netcfg_field(int focus)
{
    if (focus == 1)
        return netcfg_ip;
    if (focus == 2)
        return netcfg_mask;
    if (focus == 3)
        return netcfg_gw;
    return NULL;
}

static void netcfg_load(void)
{
    FILE *file;
    char line[80];

    netcfg_static = 0;
    snprintf(netcfg_ip, sizeof(netcfg_ip), "192.168.1.50");
    snprintf(netcfg_mask, sizeof(netcfg_mask), "255.255.255.0");
    snprintf(netcfg_gw, sizeof(netcfg_gw), "192.168.1.1");
    file = fopen("/var/run/girotron-netcfg", "r");
    if (file == NULL)
        return;
    while (fgets(line, (int)sizeof(line), file) != NULL) {
        line[strcspn(line, "\r\n")] = '\0';
        if (strncmp(line, "MODO=", 5) == 0)
            netcfg_static = strcmp(line + 5, "estatico") == 0;
        else if (strncmp(line, "IP=", 3) == 0 && line[3] != '\0')
            snprintf(netcfg_ip, sizeof(netcfg_ip), "%s", line + 3);
        else if (strncmp(line, "MASCARA=", 8) == 0 && line[8] != '\0')
            snprintf(netcfg_mask, sizeof(netcfg_mask), "%s", line + 8);
        else if (strncmp(line, "GATEWAY=", 8) == 0 && line[8] != '\0')
            snprintf(netcfg_gw, sizeof(netcfg_gw), "%s", line + 8);
    }
    fclose(file);
}

static void netcfg_apply(void)
{
    FILE *file = fopen("/var/run/girotron-netcfg", "w");

    if (file != NULL) {
        fprintf(file, "MODO=%s\n", netcfg_static ? "estatico" : "dhcp");
        fprintf(file, "IP=%s\n", netcfg_ip);
        fprintf(file, "MASCARA=%s\n", netcfg_mask);
        fprintf(file, "GATEWAY=%s\n", netcfg_gw);
        fclose(file);
    }
    net_activate();
    snprintf(netcfg_note, sizeof(netcfg_note), "%s: a ligar... ver REDE no "
        "painel de drivers", netcfg_static ? "estatico" : "DHCP");
    desktop_boot_log("config internet: modo=%s ip=%s mascara=%s gw=%s",
        netcfg_static ? "estatico" : "dhcp", netcfg_ip, netcfg_mask,
        netcfg_gw);
    dirty = 1;
}

static void netcfg_modal_open(void)
{
    netcfg_load();
    netcfg_active = 1;
    netcfg_focus = 0;
    netcfg_note[0] = '\0';
    dirty = 1;
    desktop_boot_log("config internet: modal aberto");
}

static int netcfg_modal_key(const struct input_event *event)
{
    char *field;
    char ch;

    if (!netcfg_active)
        return 0;
    if (event->value != INPUT_PRESS)
        return 1;
    switch (event->code) {
    case INPUT_KEY_ESCAPE:
    case INPUT_KEY_F10:
        netcfg_active = 0;
        dirty = 1;
        return 1;
    case INPUT_KEY_TAB:
    case INPUT_KEY_DOWN_ARROW:
        netcfg_focus = (netcfg_focus + 1) % NETCFG_FOCUS_COUNT;
        dirty = 1;
        return 1;
    case INPUT_KEY_UP_ARROW:
        netcfg_focus = (netcfg_focus + NETCFG_FOCUS_COUNT - 1) %
            NETCFG_FOCUS_COUNT;
        dirty = 1;
        return 1;
    case INPUT_KEY_LEFT_ARROW:
    case INPUT_KEY_RIGHT_ARROW:
    case INPUT_KEY_SPACEBAR:
        if (netcfg_focus == 0) {
            netcfg_static = !netcfg_static;
            dirty = 1;
        }
        return 1;
    case INPUT_KEY_BACKSPACE:
        field = netcfg_field(netcfg_focus);
        if (field != NULL && field[0] != '\0') {
            field[strlen(field) - 1] = '\0';
            dirty = 1;
        }
        return 1;
    case INPUT_KEY_ENTER:
        netcfg_apply();
        return 1;
    default:
        field = netcfg_field(netcfg_focus);
        ch = netcfg_key_char(event->code);
        if (field != NULL && ch != '\0' && strlen(field) + 1 < 16) {
            size_t length = strlen(field);

            field[length] = ch;
            field[length + 1] = '\0';
            dirty = 1;
        }
        return 1;
    }
}

static void draw_netcfg_modal(void)
{
    static const char *const labels[3] = { "IP:", "Mascara:", "Gateway:" };
    char *values[3];
    int box_w = 600;
    int box_h = 300;
    int x;
    int y;
    int i;
    int start_y;
    int button_y;

    if (!netcfg_active)
        return;
    values[0] = netcfg_ip;
    values[1] = netcfg_mask;
    values[2] = netcfg_gw;
    if (box_w > (int)screen_width - 20)
        box_w = (int)screen_width - 20;
    if (box_h > (int)screen_height - 40)
        box_h = (int)screen_height - 40;
    x = ((int)screen_width - box_w) / 2;
    y = ((int)screen_height - box_h) / 2;
    if (y < 30)
        y = 30;
    start_y = y + 54;
    button_y = y + box_h - 38;

    fill_round_rect(x - 3, y - 3, box_w + 6, box_h + 6, WINDOW_RADIUS + 2,
        rgb(15, 23, 42));
    fill_round_rect(x, y, box_w, box_h, WINDOW_RADIUS, rgb(255, 255, 255));
    draw_text(x + 18, y + 12, "CONFIGURAR INTERNET", rgb(15, 23, 42), 2);

    draw_text(x + 18, start_y, "Modo:", rgb(51, 65, 85), 1);
    draw_button(x + 90, start_y - 5, 86, 24, "DHCP",
        netcfg_static ? rgb(71, 85, 105) : rgb(37, 99, 235));
    draw_button(x + 184, start_y - 5, 110, 24, "ESTATICO",
        netcfg_static ? rgb(37, 99, 235) : rgb(71, 85, 105));
    if (netcfg_focus == 0)
        draw_focus_outline(x + 87, start_y - 8, 210, 30, rgb(37, 99, 235));

    for (i = 0; i < 3; i++) {
        int row_y = start_y + 40 + i * 38;

        draw_text(x + 18, row_y, labels[i], rgb(51, 65, 85), 1);
        fill_round_rect(x + 120, row_y - 5, 300, 26, BUTTON_RADIUS,
            rgb(241, 245, 249));
        draw_text(x + 128, row_y, values[i], rgb(15, 23, 42), 1);
        if (netcfg_focus == i + 1)
            draw_focus_outline(x + 117, row_y - 8, 306, 32, rgb(37, 99, 235));
    }
    if (netcfg_note[0] != '\0')
        draw_text(x + 18, start_y + 40 + 3 * 38, netcfg_note, rgb(180, 83, 9),
            1);

    draw_button(x + 18, button_y, 120, 28, "APLICAR",
        netcfg_focus == 4 ? rgb(37, 99, 235) : rgb(71, 85, 105));
    if (netcfg_focus == 4)
        draw_focus_outline(x + 15, button_y - 3, 126, 34, rgb(37, 99, 235));
    draw_text(x + 156, button_y + 6, "TAB muda campo; ENTER aplica; ESC fecha",
        rgb(100, 116, 139), 1);
}

static void draw_restart_modal(void)
{
    int box_w = 460;
    int box_h = 156;
    int x;
    int y;
    long remaining;
    char line[96];

    if (!restart_modal_active)
        return;
    if (box_w > (int)screen_width - 40)
        box_w = (int)screen_width - 40;
    x = ((int)screen_width - box_w) / 2;
    y = ((int)screen_height - box_h) / 2;
    if (y < 34)
        y = 34;
    remaining = restart_seconds_left();
    if (remaining < 0)
        remaining = 0;

    /* Sombra/borda para destacar o modal do resto do ecra. */
    fill_round_rect(x - 3, y - 3, box_w + 6, box_h + 6, WINDOW_RADIUS + 2,
        rgb(15, 23, 42));
    fill_round_rect(x, y, box_w, box_h, WINDOW_RADIUS, rgb(255, 255, 255));
    draw_text(x + 18, y + 14,
        restart_failed ? "FALHOU - ENTER TENTA DE NOVO" : "REINICIAR O SISTEMA?",
        restart_failed ? rgb(185, 28, 28) : rgb(15, 23, 42), 2);
    snprintf(line, sizeof(line),
        "Reinicio automatico em %ld s (ENTER reinicia, ESC cancela)",
        remaining);
    draw_text(x + 18, y + 46, line, rgb(51, 65, 85), 1);
    draw_text(x + 18, y + 64,
        "TAB escolhe o botao; APAGAR desliga o sistema.",
        rgb(100, 116, 139), 1);

    {
        int button_y = y + box_h - 42;
        int left_x = x + 18;
        int right_x = x + box_w - 18 - 120;

        draw_button(left_x, button_y, 120, 28, "REINICIAR",
            restart_focus == 0 ? rgb(37, 99, 235) : rgb(71, 85, 105));
        draw_button(right_x, button_y, 120, 28, "APAGAR",
            restart_focus == 1 ? rgb(185, 28, 28) : rgb(71, 85, 105));
        draw_focus_outline(restart_focus == 0 ? left_x - 3 : right_x - 3,
            button_y - 3, 126, 34,
            restart_focus == 0 ? rgb(37, 99, 235) : rgb(185, 28, 28));
    }
}

/* ================= Configuracao do monitor (VBE) - 2026-12-20 =============
 *
 * Janela aberta no clique do texto "VBE WxH" da barra de topo: dois seletores
 * (resolucao -- maiores acima de 1024x768, menores abaixo -- e cores 16/32
 * bits) e o botao IMPLANTAR. O modo VBE e' fixado no arranque pelo boot
 * loader (BIOS) e o /service/fb le-o uma vez: por isso IMPLANTAR grava a
 * linha "vesa WxHxBB" da entrada 1 do BOOT.CFG (ISO9660 em /dev/c0d0p0) e
 * abre o modal de reinicio com temporizador. Se o reinicio for cancelado, o
 * BOOT.CFG original e' reposto. No arranque seguinte o monitor le a nova
 * linha; se o firmware nao tiver esse modo, o menu (entradas 2..5, com
 * "vesa 1024x768x32") continua a servir de recuperacao.
 */
static unsigned int video_le32(const unsigned char *p)
{
    return (unsigned int)p[0] | ((unsigned int)p[1] << 8) |
        ((unsigned int)p[2] << 16) | ((unsigned int)p[3] << 24);
}

static void video_put_le32(unsigned char *p, unsigned int value)
{
    p[0] = (unsigned char)(value & 0xff);
    p[1] = (unsigned char)((value >> 8) & 0xff);
    p[2] = (unsigned char)((value >> 16) & 0xff);
    p[3] = (unsigned char)((value >> 24) & 0xff);
}

static void video_put_be32(unsigned char *p, unsigned int value)
{
    p[0] = (unsigned char)((value >> 24) & 0xff);
    p[1] = (unsigned char)((value >> 16) & 0xff);
    p[2] = (unsigned char)((value >> 8) & 0xff);
    p[3] = (unsigned char)(value & 0xff);
}

static int video_pread(int fd, unsigned int offset, unsigned char *buffer,
    size_t length)
{
    size_t done = 0;

    while (done < length) {
        ssize_t n;

        if (lseek(fd, (off_t)(offset + done), SEEK_SET) == (off_t)-1)
            return -1;
        n = read(fd, buffer + done, length - done);
        if (n <= 0)
            return -1;
        done += (size_t)n;
    }
    return 0;
}

static int video_pwrite(int fd, unsigned int offset,
    const unsigned char *buffer, size_t length)
{
    size_t done = 0;

    while (done < length) {
        ssize_t n;

        if (lseek(fd, (off_t)(offset + done), SEEK_SET) == (off_t)-1)
            return -1;
        n = write(fd, buffer + done, length - done);
        if (n <= 0)
            return -1;
        done += (size_t)n;
    }
    return 0;
}

/* Procura o BOOT.CFG no ISO9660 de /dev/c0d0p0: PVD no sector 16, directorio
 * raiz no record de offset 156 do PVD, e o record "BOOT.CFG;1" (ou sem ";1")
 * nesse directorio. Devolve extensao (LBA de 2048), tamanho e o offset
 * absoluto do proprio directory record (para actualizar o tamanho). */
static int video_bootcfg_locate(int fd, unsigned int base,
    unsigned int *extent, unsigned int *size, unsigned int *record_offset)
{
    unsigned char pvd[VIDEO_BOOTCFG_BLOCK];
    unsigned char directory[VIDEO_BOOTCFG_BLOCK];
    unsigned int root_extent, root_size, off;

    if (video_pread(fd, base + 16U * VIDEO_BOOTCFG_BLOCK, pvd,
            sizeof(pvd)) != 0)
        return -1;
    if (pvd[1] != 'C' || pvd[2] != 'D' || pvd[3] != '0' ||
        pvd[4] != '0' || pvd[5] != '1')
        return -2;
    root_extent = video_le32(pvd + 156 + 2);
    root_size = video_le32(pvd + 156 + 10);
    if (root_extent == 0 || root_size == 0 || root_size > sizeof(directory))
        return -3;
    if (video_pread(fd, base + root_extent * VIDEO_BOOTCFG_BLOCK, directory,
            root_size) != 0)
        return -4;
    off = 0;
    while (off + 33 <= root_size) {
        unsigned int length = directory[off];
        unsigned int name_length;
        const char *name;

        if (length == 0) {
            unsigned int next =
                (off / VIDEO_BOOTCFG_BLOCK + 1) * VIDEO_BOOTCFG_BLOCK;

            if (next <= off)
                break;
            off = next;
            continue;
        }
        if (off + length > root_size)
            break;
        name_length = directory[off + 32];
        name = (const char *)(directory + off + 33);
        if ((name_length == 10 && memcmp(name, "BOOT.CFG;1", 10) == 0) ||
            (name_length == 8 && memcmp(name, "BOOT.CFG", 8) == 0)) {
            *extent = video_le32(directory + off + 2);
            *size = video_le32(directory + off + 10);
            *record_offset = base + root_extent * VIDEO_BOOTCFG_BLOCK + off;
            return 0;
        }
        off += length;
    }
    return -5;
}

/*
 * Procura o inicio do volume ISO9660 (registro persistente do modo de video,
 * 2026-12-20): o PVD tem "CD001" no offset 1 do seu sector e vive no sector 16
 * do volume. O operador relatou que o painel do monitor "nao consegue gravar":
 * se o ISO nao comeca no byte 0 do no' (particao com offset, disco inteiro,
 * outra disposicao de fabrico), a leitura do sector 16 dava outra coisa e a
 * gravacao desistia. Aqui varrem-se os primeiros 256 KiB a' procura da
 * assinatura e devolve-se o offset do volume (`base`); todas as leituras e
 * escritas passam a somar esse base.
 */
static int video_bootcfg_scan_iso(int fd, unsigned int *base_out)
{
    const size_t window = 256u * 1024u;
    unsigned char *buffer = (unsigned char *)malloc(window);
    size_t off;

    if (buffer == NULL)
        return -1;
    if (video_pread(fd, 0, buffer, window) != 0) {
        free(buffer);
        return -2;
    }
    for (off = 0; off + 40 <= window; off += VIDEO_BOOTCFG_BLOCK) {
        if (memcmp(buffer + off + 1, "CD001", 5) != 0)
            continue;
        if (off >= 16u * VIDEO_BOOTCFG_BLOCK) {
            *base_out = (unsigned int)(off - 16u * VIDEO_BOOTCFG_BLOCK);
            free(buffer);
            return 0;
        }
    }
    free(buffer);
    return -3;
}

/* Grava o conteudo (num unico bloco de 2048, com zeros no resto) e acerta o
 * tamanho do ficheiro no directory record (LE em +10, BE em +14). */
static int video_bootcfg_write(int fd, const unsigned char *content,
    unsigned int size, unsigned int extent, unsigned int record_offset)
{
    unsigned char block[VIDEO_BOOTCFG_BLOCK];
    unsigned char field[4];

    if (size == 0 || size > VIDEO_BOOTCFG_BLOCK)
        return -1;
    memset(block, 0, sizeof(block));
    memcpy(block, content, size);
    if (video_pwrite(fd, video_bootcfg_base + extent * VIDEO_BOOTCFG_BLOCK,
            block, sizeof(block)) != 0)
        return -2;
    video_put_le32(field, size);
    if (video_pwrite(fd, record_offset + 10, field, 4) != 0)
        return -3;
    video_put_be32(field, size);
    if (video_pwrite(fd, record_offset + 14, field, 4) != 0)
        return -4;
    return 0;
}

/*
 * Abre o primeiro candidato que tenha um ISO9660 valido (PVD "CD001" no sector
 * 16) e localiza o BOOT.CFG. Devolve o fd (>= 0) e preenche extensao, tamanho e
 * o offset do directory record; `path_out` recebe o no' que serviu. Sem isto o
 * desktop abria so' o /dev/c0d0p0 e no HP real (onde esse no' e' outra coisa)
 * desistia com "erro 2 no ISO/BOOT.CFG" -- o erro que o operador viu.
 */
static int video_bootcfg_open(unsigned int *extent, unsigned int *size,
    unsigned int *record_offset, const char **path_out)
{
    int count = (int)(sizeof(video_bootcfg_devices) /
        sizeof(video_bootcfg_devices[0]));
    int first = video_bootcfg_device_index >= 0 ?
        video_bootcfg_device_index : 0;
    int attempt;

    for (attempt = 0; attempt < count; attempt++) {
        int index = (first + attempt) % count;
        int fd = open(video_bootcfg_devices[index], O_RDWR);

        if (fd < 0)
            continue;
        /* 1) ISO no inicio do no' (caso normal: /dev/c0d0p0, usb_diskN).
         * 2) ISO atras de um offset: procura a assinatura "CD001" nos
         *    primeiros 256 KiB e passa a usar esse `base` (registro
         *    persistente -- ver video_bootcfg_scan_iso). */
        if (video_bootcfg_locate(fd, 0, extent, size, record_offset) == 0) {
            video_bootcfg_base = 0;
        } else {
            unsigned int base = 0;

            if (video_bootcfg_scan_iso(fd, &base) != 0 ||
                video_bootcfg_locate(fd, base, extent, size,
                    record_offset) != 0) {
                close(fd);
                continue;
            }
            video_bootcfg_base = base;
        }
        video_bootcfg_device_index = index;
        snprintf(video_bootcfg_device, sizeof(video_bootcfg_device), "%s",
            video_bootcfg_devices[index]);
        if (path_out != NULL)
            *path_out = video_bootcfg_device;
        return fd;
    }
    return -1;
}

/* ================= Registo persistente do modo de video ==================
 *
 * O painel do monitor tem de gravar a escolha onde ela sobreviva ao reinicio.
 * O ISO/BOOT.CFG do pendrive NAO e' gravavel -- o operador confirmou-o: "nao
 * existe processo capaz de gravar no disco USB". O registo vai para o LBA 1
 * do disco fixo (o AHCI c0d0), entre o MBR (LBA 0) e a 1a particao (tipico:
 * LBA 2048); o monitor de arranque le esse sector dos discos 0x80..0x83
 * (`girotron_vesa_record()` em boot2.c) e aplica o modo, mandando sobre o
 * `vesa` do BOOT.CFG (vbe_override_set() em vbe.c).
 *
 * Formato (512 bytes, tudo little-endian):
 *   0..7   "GTVESA01"
 *   8..11  largura
 *   12..15 altura
 *   16..19 bits por pixel (16 ou 32)
 *   20..23 soma dos bytes 0..19 (validacao)
 */
static const char *const video_record_devices[] = {
    "/dev/c0d0", "/dev/c0d1", "/dev/c1d0", "/dev/c2d0", "/dev/c3d0"
};

/* Abre o primeiro disco fixo com MBR e espaco livre no LBA 1. */
static int video_record_open(const char **device_out)
{
    unsigned char mbr[VIDEO_RECORD_SECTOR];
    unsigned int index;

    for (index = 0; index < sizeof(video_record_devices) /
            sizeof(video_record_devices[0]); index++) {
        unsigned int part_type, start_lba;
        int fd = open(video_record_devices[index], O_RDWR);

        if (fd < 0)
            continue;
        if (video_pread(fd, 0, mbr, sizeof(mbr)) != 0 || mbr[510] != 0x55 ||
            mbr[511] != 0xAA) {
            close(fd);
            continue;
        }
        part_type = mbr[446 + 4];
        start_lba = (unsigned int)mbr[446 + 8] |
            ((unsigned int)mbr[446 + 9] << 8) |
            ((unsigned int)mbr[446 + 10] << 16) |
            ((unsigned int)mbr[446 + 11] << 24);
        /* O LBA 1 so' e' livre se a 1a particao nao comecar nele. */
        if (part_type == 0 || start_lba < 2) {
            close(fd);
            continue;
        }
        if (device_out != NULL)
            *device_out = video_record_devices[index];
        return fd;
    }
    return -1;
}

static int video_record_write(int width, int height, int bpp)
{
    unsigned char sector[VIDEO_RECORD_SECTOR];
    const char *device = NULL;
    unsigned int i, sum;
    int fd;

    fd = video_record_open(&device);
    if (fd < 0)
        return -1;
    if (!video_record_backup_valid) {
        if (video_pread(fd, VIDEO_RECORD_LBA * VIDEO_RECORD_SECTOR,
                video_record_backup, sizeof(video_record_backup)) != 0) {
            close(fd);
            return -2;
        }
        video_record_backup_valid = 1;
    }
    memset(sector, 0, sizeof(sector));
    memcpy(sector, VIDEO_RECORD_MAGIC, 8);
    video_put_le32(sector + 8, (unsigned int)width);
    video_put_le32(sector + 12, (unsigned int)height);
    video_put_le32(sector + 16, (unsigned int)bpp);
    sum = 0;
    for (i = 0; i < 20; i++)
        sum += sector[i];
    video_put_le32(sector + 20, sum);
    if (video_pwrite(fd, VIDEO_RECORD_LBA * VIDEO_RECORD_SECTOR, sector,
            sizeof(sector)) != 0) {
        close(fd);
        return -3;
    }
    sync();
    close(fd);
    video_record_used = 1;
    desktop_boot_log("monitor: registo de video gravado em %s LBA %u "
        "(vesa %dx%dx%d)", device, (unsigned)VIDEO_RECORD_LBA, width, height,
        bpp);
    return 0;
}

/* Repoe o sector do LBA 1 tal como estava antes da primeira gravacao. */
static int video_record_restore(void)
{
    const char *device = NULL;
    int fd, result;

    if (!video_record_backup_valid)
        return -1;
    fd = video_record_open(&device);
    if (fd < 0)
        return -2;
    result = video_pwrite(fd, VIDEO_RECORD_LBA * VIDEO_RECORD_SECTOR,
        video_record_backup, sizeof(video_record_backup));
    if (result == 0) {
        sync();
        video_record_used = 0;
        desktop_boot_log("monitor: registo de video anulado (LBA %u "
            "reposto em %s)", (unsigned)VIDEO_RECORD_LBA, device);
    }
    close(fd);
    return result;
}

/* ================= Senha de arranque (registo no LBA 2 do disco) ========
 *
 * Pedido de 2026-12-20: "defina a senha na interface via shell com o comando
 * `senha <senha>` e tambem no console com a mesma sintaxe; toda vez que o
 * comando se repete, uma nova senha e' injetada no segundo LBA disponivel,
 * com fallback para disco USB (a escrita USB sera' corrigida no futuro)".
 *
 * Pedido de 2026-12-21: a confirmacao da senha sai da interface e passa para
 * o monitor de arranque, ANTES do menu de opcoes de inicializacao, lendo
 * apenas o LBA 2 (int 13h) -- ver `girotron_pass_gate()` em boot2.c. O
 * desktop fica sem ecra de bloqueio: a interface entra directamente.
 *
 * O registo vive no LBA 2 do disco fixo (o LBA 0 e' o MBR, o LBA 1 e' o
 * registo do modo de video), entre o MBR e a 1a particao -- a mesma tecnica
 * do VBE. Se o LBA 2 nao estiver livre, tenta o 3, 4 ... ate' 8; no fim tenta
 * os discos USB (/dev/usb_disk*).
 *
 * Formato (512 B, little-endian):
 *   0..7    "GTPASS01"
 *   8       versao (1)
 *   9       kdf (1 = SHA-256 iterado com salt)
 *   10..11  iteracoes
 *   12..27  salt (16 B)
 *   28..59  hash (32 B)
 *   60..63  CRC32 dos bytes 0..59
 *   64..511 zeros
 *
 * A senha nunca e' gravada em claro. O salt vem de tempo/pid (nao ha' gerador
 * criptografico neste sistema). Isto e' um PIN de arranque: o setor e' legivel
 * por qualquer outro SO -- nao cifra os dados.
 *
 * TAMANHO DA SENHA: o registo ocupa um LBA (512 B); o cabecalho fixo tem 64 B
 * e o resto do setor fica livre. A senha (que nao vai para o setor, so' o
 * hash) tem de caber nesse espaco livre: PASS_MAX_TEXT = 512 - 64 = 448
 * caracteres. `senha <senha>` recusa gravar acima disso com mensagem de erro
 * (antes truncava em silencio) e o prompt do monitor usa o mesmo limite.
 */
#define PASS_RECORD_MAGIC "GTPASS01"
#define PASS_RECORD_FIRST_LBA 2U
#define PASS_RECORD_LAST_LBA 8U
#define PASS_RECORD_SECTOR 512U
#define PASS_RECORD_HEADER 64U
#define PASS_SALT_LEN 16U
#define PASS_HASH_LEN 32U
#define PASS_ITERATIONS 1000U
#define PASS_MAX_TEXT (PASS_RECORD_SECTOR - PASS_RECORD_HEADER)

struct pass_sha256 {
    uint32_t state[8];
    uint64_t bits;
    unsigned char block[64];
    size_t used;
};

static const uint32_t pass_sha_k[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u,
    0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u,
    0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu,
    0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u,
    0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u,
    0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u,
    0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u,
    0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
    0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
};

static uint32_t pass_rotr(uint32_t value, unsigned int bits)
{
    return (value >> bits) | (value << (32u - bits));
}

static void pass_sha256_block(struct pass_sha256 *ctx, const unsigned char *p)
{
    uint32_t w[64];
    uint32_t a, b, c, d, e, f, g, h;
    int i;

    for (i = 0; i < 16; i++)
        w[i] = ((uint32_t)p[i * 4] << 24) | ((uint32_t)p[i * 4 + 1] << 16) |
            ((uint32_t)p[i * 4 + 2] << 8) | (uint32_t)p[i * 4 + 3];
    for (i = 16; i < 64; i++) {
        uint32_t s0 = pass_rotr(w[i - 15], 7) ^ pass_rotr(w[i - 15], 18) ^
            (w[i - 15] >> 3);
        uint32_t s1 = pass_rotr(w[i - 2], 17) ^ pass_rotr(w[i - 2], 19) ^
            (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    a = ctx->state[0]; b = ctx->state[1]; c = ctx->state[2];
    d = ctx->state[3]; e = ctx->state[4]; f = ctx->state[5];
    g = ctx->state[6]; h = ctx->state[7];
    for (i = 0; i < 64; i++) {
        uint32_t s1 = pass_rotr(e, 6) ^ pass_rotr(e, 11) ^ pass_rotr(e, 25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t t1 = h + s1 + ch + pass_sha_k[i] + w[i];
        uint32_t s0 = pass_rotr(a, 2) ^ pass_rotr(a, 13) ^ pass_rotr(a, 22);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t t2 = s0 + maj;

        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }
    ctx->state[0] += a; ctx->state[1] += b; ctx->state[2] += c;
    ctx->state[3] += d; ctx->state[4] += e; ctx->state[5] += f;
    ctx->state[6] += g; ctx->state[7] += h;
}

static void pass_sha256_init(struct pass_sha256 *ctx)
{
    ctx->state[0] = 0x6a09e667u; ctx->state[1] = 0xbb67ae85u;
    ctx->state[2] = 0x3c6ef372u; ctx->state[3] = 0xa54ff53au;
    ctx->state[4] = 0x510e527fu; ctx->state[5] = 0x9b05688cu;
    ctx->state[6] = 0x1f83d9abu; ctx->state[7] = 0x5be0cd19u;
    ctx->bits = 0;
    ctx->used = 0;
}

static void pass_sha256_update(struct pass_sha256 *ctx, const void *data,
    size_t length)
{
    const unsigned char *bytes = (const unsigned char *)data;

    ctx->bits += (uint64_t)length * 8u;
    while (length > 0) {
        size_t take = 64u - ctx->used;

        if (take > length)
            take = length;
        memcpy(ctx->block + ctx->used, bytes, take);
        ctx->used += take;
        bytes += take;
        length -= take;
        if (ctx->used == 64u) {
            pass_sha256_block(ctx, ctx->block);
            ctx->used = 0;
        }
    }
}

static void pass_sha256_final(struct pass_sha256 *ctx, unsigned char out[32])
{
    uint64_t bits = ctx->bits;
    size_t i;

    ctx->block[ctx->used++] = 0x80;
    if (ctx->used > 56u) {
        while (ctx->used < 64u)
            ctx->block[ctx->used++] = 0;
        pass_sha256_block(ctx, ctx->block);
        ctx->used = 0;
    }
    while (ctx->used < 56u)
        ctx->block[ctx->used++] = 0;
    for (i = 0; i < 8; i++)
        ctx->block[56 + i] = (unsigned char)(bits >> (56 - i * 8));
    pass_sha256_block(ctx, ctx->block);
    for (i = 0; i < 8; i++) {
        out[i * 4] = (unsigned char)(ctx->state[i] >> 24);
        out[i * 4 + 1] = (unsigned char)(ctx->state[i] >> 16);
        out[i * 4 + 2] = (unsigned char)(ctx->state[i] >> 8);
        out[i * 4 + 3] = (unsigned char)(ctx->state[i]);
    }
}

static uint32_t pass_crc32(const unsigned char *data, size_t length)
{
    uint32_t crc = 0xFFFFFFFFUL;
    size_t i;
    int bit;

    for (i = 0; i < length; i++) {
        crc ^= data[i];
        for (bit = 0; bit < 8; bit++)
            crc = (crc & 1u) ? (crc >> 1) ^ 0xEDB88320UL : (crc >> 1);
    }
    return crc ^ 0xFFFFFFFFUL;
}

/* SHA-256 iterado com salt (PBKDF2 simplificado). */
static void pass_kdf(const char *password,
    const unsigned char salt[PASS_SALT_LEN], unsigned short iterations,
    unsigned char out[PASS_HASH_LEN])
{
    struct pass_sha256 ctx;
    unsigned char buffer[PASS_HASH_LEN];
    unsigned int i;

    pass_sha256_init(&ctx);
    pass_sha256_update(&ctx, salt, PASS_SALT_LEN);
    pass_sha256_update(&ctx, password, strlen(password));
    pass_sha256_final(&ctx, out);
    for (i = 1; i < iterations; i++) {
        pass_sha256_init(&ctx);
        pass_sha256_update(&ctx, out, PASS_HASH_LEN);
        pass_sha256_update(&ctx, salt, PASS_SALT_LEN);
        pass_sha256_final(&ctx, buffer);
        memcpy(out, buffer, PASS_HASH_LEN);
    }
}

static const char *const pass_devices[] = {
    "/dev/c0d0", "/dev/c0d1", "/dev/c0d2", "/dev/c0d3",
    "/dev/c1d0", "/dev/c1d1", "/dev/c2d0", "/dev/c3d0",
    "/dev/usb_disk0", "/dev/usb_disk1", "/dev/usb_disk2", "/dev/usb_disk3",
    "/dev/usb_disk"
};

/*
 * Abre um disco para o registo da senha: exige MBR valido (55 AA) e uma 1a
 * particao que comece depois do LBA candidato (o sector nao pode pertencer a
 * particao nenhuma). Tenta o LBA 2; se nao estiver livre, o 3 ... o 8; no fim
 * os discos USB (a escrita USB ainda nao existe -- fica para quando houver).
 */
static int pass_record_find(int write, unsigned int *lba_out,
    const char **device_out)
{
    unsigned char mbr[PASS_RECORD_SECTOR];
    unsigned int index;
    unsigned int lba;

    for (index = 0; index < sizeof(pass_devices) / sizeof(pass_devices[0]);
            index++) {
        int fd = open(pass_devices[index], write ? O_RDWR : O_RDONLY);
        unsigned int start;

        if (fd < 0)
            continue;
        if (video_pread(fd, 0, mbr, sizeof(mbr)) != 0 || mbr[510] != 0x55 ||
            mbr[511] != 0xAA || mbr[446 + 4] == 0) {
            close(fd);
            continue;
        }
        start = (unsigned int)mbr[446 + 8] |
            ((unsigned int)mbr[446 + 9] << 8) |
            ((unsigned int)mbr[446 + 10] << 16) |
            ((unsigned int)mbr[446 + 11] << 24);
        for (lba = PASS_RECORD_FIRST_LBA; lba <= PASS_RECORD_LAST_LBA;
                lba++) {
            if (lba < start) {
                *lba_out = lba;
                if (device_out != NULL)
                    *device_out = pass_devices[index];
                return fd;
            }
        }
        close(fd);
    }
    return -1;
}

static int pass_record_write(const char *password)
{
    unsigned char sector[PASS_RECORD_SECTOR];
    unsigned char salt[PASS_SALT_LEN];
    unsigned char hash[PASS_HASH_LEN];
    unsigned int lba = 0;
    unsigned int i;
    const char *device = NULL;
    uint32_t seed;
    int fd;

    if (password == NULL || password[0] == '\0')
        return -1;
    /* A senha (so' o hash vai para o setor) tem de caber no espaco livre do
     * LBA 2: 512 - 64 = PASS_MAX_TEXT caracteres. Recusa em vez de truncar. */
    if (strlen(password) > PASS_MAX_TEXT)
        return -4;
    fd = pass_record_find(1, &lba, &device);
    if (fd < 0)
        return -2;
    seed = (uint32_t)time(NULL) ^ ((uint32_t)getpid() << 16) ^ 0x9E3779B9UL;
    for (i = 0; i < PASS_SALT_LEN; i++) {
        seed = seed * 1103515245UL + 12345UL;
        salt[i] = (unsigned char)((seed >> 16) & 0xFFu);
    }
    pass_kdf(password, salt, PASS_ITERATIONS, hash);
    memset(sector, 0, sizeof(sector));
    memcpy(sector, PASS_RECORD_MAGIC, 8);
    sector[8] = 1;                       /* versao */
    sector[9] = 1;                       /* kdf: sha256 iterado */
    sector[10] = (unsigned char)(PASS_ITERATIONS & 0xFFu);
    sector[11] = (unsigned char)((PASS_ITERATIONS >> 8) & 0xFFu);
    memcpy(sector + 12, salt, PASS_SALT_LEN);
    memcpy(sector + 28, hash, PASS_HASH_LEN);
    video_put_le32(sector + 60, pass_crc32(sector, 60));
    if (video_pwrite(fd, lba * PASS_RECORD_SECTOR, sector,
            sizeof(sector)) != 0) {
        close(fd);
        return -3;
    }
    sync();
    close(fd);
    desktop_boot_log("senha: registo gravado em %s LBA %u (sha256 x%u)",
        device, lba, (unsigned)PASS_ITERATIONS);
    return 0;
}

static int pass_record_clear(void)
{
    unsigned char sector[PASS_RECORD_SECTOR];
    unsigned int lba = 0;
    const char *device = NULL;
    int fd;

    fd = pass_record_find(1, &lba, &device);
    if (fd < 0)
        return -2;
    memset(sector, 0, sizeof(sector));
    if (video_pwrite(fd, lba * PASS_RECORD_SECTOR, sector,
            sizeof(sector)) != 0) {
        close(fd);
        return -3;
    }
    sync();
    close(fd);
    desktop_boot_log("senha: registo apagado em %s LBA %u", device, lba);
    return 0;
}

/*
 * Comando `senha` (shell e console, mesma sintaxe):
 *   senha <senha nova>   grava um registo novo no LBA 2 (ou 3..8/USB)
 *   senha limpar         apaga o registo (o arranque deixa de pedir senha)
 *   senha                mostra a ajuda
 * A senha nunca vai para o log nem para o eco. O comprimento maximo e'
 * PASS_MAX_TEXT (512 - 64 = 448): acima disso o comando recusa gravar com
 * mensagem de erro (ver a validacao em pass_record_write).
 */
static int password_command(const char *argument, char *report,
    size_t capacity)
{
    char text[PASS_MAX_TEXT + 1];
    size_t length;
    int code;

    while (*argument == ' ' || *argument == '\t')
        argument++;
    length = strlen(argument);
    while (length > 0 && (argument[length - 1] == ' ' ||
            argument[length - 1] == '\t' || argument[length - 1] == '\n' ||
            argument[length - 1] == '\r'))
        length--;
    if (length > PASS_MAX_TEXT) {
        /* Validacao do tamanho: a senha tem de caber no espaco livre do LBA 2
         * (512 - 64 = 448 caracteres). Recusa em vez de truncar em silencio. */
        snprintf(report, capacity,
            "senha demasiado longa: %lu caracteres (maximo %u para caber no LBA 2)",
            (unsigned long)length, (unsigned)PASS_MAX_TEXT);
        desktop_boot_log("senha: recusada com %lu caracteres (maximo %u)",
            (unsigned long)length, (unsigned)PASS_MAX_TEXT);
        return 1;
    }
    memcpy(text, argument, length);
    text[length] = '\0';
    if (length == 0) {
        snprintf(report, capacity,
            "uso: senha <senha nova>   |   senha limpar");
        return 1;
    }
    if (strcasecmp(text, "limpar") == 0 || strcmp(text, "-") == 0) {
        code = pass_record_clear();
        if (code == 0) {
            snprintf(report, capacity,
                "senha removida (registo apagado no LBA 2)");
            return 0;
        }
        snprintf(report, capacity,
            "nao consegui apagar o registo da senha (erro %d)", code);
        return 1;
    }
    code = pass_record_write(text);
    if (code == 0) {
        snprintf(report, capacity,
            "senha definida (registo no LBA 2 do disco)");
        return 0;
    }
    if (code == -4)
        snprintf(report, capacity,
            "senha demasiado longa: maximo %u caracteres para caber no LBA 2",
            (unsigned)PASS_MAX_TEXT);
    else
        snprintf(report, capacity,
            "nao consegui gravar a senha (erro %d)", code);
    return 1;
}

/* Versao do console (ferramenta embutida, corre no filho como as outras). */
static int tool_password(const char *argument, const char *msx_path)
{
    char report[200];
    int code = password_command(argument, report, sizeof(report));

    printf("%s\n", report);
    msx_file_write(msx_path, "Senha", report);
    return code;
}

/*
 * (2026-12-21) O ecra de bloqueio do desktop foi removido: a confirmacao da
 * senha passou para o monitor de arranque (`girotron_pass_gate()` em boot2.c),
 * que a pede ANTES do menu de opcoes de inicializacao. Aqui fica apenas o
 * comando `senha` (shell e console) que grava/apaga o registo no LBA 2.
 */

/* (2026-12-21) O ecra de bloqueio (desenho, leitura de teclas e sonda do
 * disco) foi removido: a senha e' pedida no monitor de arranque. */





/* Troca o comando "vesa ..." da PRIMEIRA linha menu= (a entrada 1, escolhida
 * pelo default=1) por "vesa WxHxBB". Guarda o original para poder repor. */
static int video_bootcfg_apply_mode(int width, int height, int bpp)
{
    unsigned char original[VIDEO_BOOTCFG_BLOCK];
    unsigned char updated[VIDEO_BOOTCFG_BLOCK];
    unsigned int extent = 0, size = 0, record = 0;
    char command[32];
    unsigned int line_start, line_end, cmd_start, cmd_end, new_size, cmd_len;
    const char *device = NULL;
    int fd, result;

    /*
     * 1) Registo persistente no disco fixo (LBA 1): e' o que o monitor de
     *    arranque le (girotron_vesa_record em boot2.c). E' o caminho normal
     *    no PC real -- o ISO/BOOT.CFG vive no pendrive, que nao e' gravavel.
     */
    if (video_record_write(width, height, bpp) == 0)
        return 0;
    desktop_boot_log("monitor: registo no disco indisponivel; a tentar o "
        "BOOT.CFG do ISO");
    fd = video_bootcfg_open(&extent, &size, &record, &device);
    if (fd < 0)
        return -12;
    desktop_boot_log("monitor: ISO/BOOT.CFG encontrado em %s (extensao %u, "
        "%u bytes)", device, extent, size);
    if (size == 0 || size > VIDEO_BOOTCFG_BLOCK) {
        close(fd);
        return -6;
    }
    if (video_pread(fd, video_bootcfg_base + extent * VIDEO_BOOTCFG_BLOCK,
            original, size) != 0) {
        close(fd);
        return -7;
    }
    if (!video_bootcfg_backup_valid) {
        memcpy(video_bootcfg_backup, original, size);
        video_bootcfg_backup_size = size;
        video_bootcfg_backup_extent = extent;
        video_bootcfg_backup_record = record;
        video_bootcfg_backup_base = video_bootcfg_base;
        video_bootcfg_backup_valid = 1;
    }
    line_start = 0;
    while (line_start < size) {
        line_end = line_start;
        while (line_end < size && original[line_end] != '\n')
            line_end++;
        if (line_end - line_start >= 5 &&
            memcmp(original + line_start, "menu=", 5) == 0)
            break;
        line_start = line_end + 1;
    }
    if (line_start >= size) {
        close(fd);
        return -8;
    }
    cmd_start = line_start;
    while (cmd_start < line_end && original[cmd_start] != ':')
        cmd_start++;
    if (cmd_start >= line_end) {
        close(fd);
        return -9;
    }
    cmd_start++;
    while (cmd_start < line_end && original[cmd_start] == ' ')
        cmd_start++;
    if (cmd_start + 5 > line_end ||
        memcmp(original + cmd_start, "vesa ", 5) != 0) {
        close(fd);
        return -10;
    }
    cmd_end = cmd_start;
    while (cmd_end < line_end && original[cmd_end] != ';')
        cmd_end++;
    snprintf(command, sizeof(command), "vesa %dx%dx%d", width, height, bpp);
    cmd_len = (unsigned int)strlen(command);
    new_size = cmd_len + (size - (cmd_end - cmd_start));
    if (new_size > VIDEO_BOOTCFG_BLOCK) {
        close(fd);
        return -11;
    }
    memcpy(updated, original, cmd_start);
    memcpy(updated + cmd_start, command, cmd_len);
    memcpy(updated + cmd_start + cmd_len, original + cmd_end, size - cmd_end);
    result = video_bootcfg_write(fd, updated, new_size, extent, record);
    close(fd);
    if (result != 0)
        return -20 + result;
    desktop_boot_log("monitor: BOOT.CFG vesa %dx%dx%d gravado (%u bytes)",
        width, height, bpp, new_size);
    return 0;
}

/* Repoe o BOOT.CFG lido antes da primeira gravacao (cancelar ajustes). */
static int video_bootcfg_restore(void)
{
    unsigned int extent = 0, size = 0, record = 0;
    int fd, result;

    if (video_record_used) {
        result = video_record_restore();
        if (result == 0)
            return 0;
        desktop_boot_log("monitor: falhou repor o registo do disco (%d)",
            result);
    }
    if (!video_bootcfg_backup_valid)
        return -1;
    fd = video_bootcfg_open(&extent, &size, &record, NULL);
    if (fd < 0)
        return -2;
    /* Repor no MESMO volume de onde se leu o original (o open pode ter achado
     * outro candidato com ISO; o registo do backup manda). */
    video_bootcfg_base = video_bootcfg_backup_base;
    result = video_bootcfg_write(fd, video_bootcfg_backup,
        video_bootcfg_backup_size, video_bootcfg_backup_extent,
        video_bootcfg_backup_record);
    close(fd);
    if (result == 0)
        desktop_boot_log("monitor: BOOT.CFG original reposto (%u bytes)",
            video_bootcfg_backup_size);
    return result;
}

/* Caixa de clique do texto "VBE WxH" na barra de topo (ao lado do SOM). */
static void video_mode_box(int *x, int *y, int *width, int *height)
{
    char mode_text[32];
    int mode_width;

    snprintf(mode_text, sizeof(mode_text), "VBE %ux%u", screen_width,
        screen_height);
    mode_width = (int)strlen(mode_text) * 6;
    *width = mode_width + 8;
    *height = 22;
    *x = (int)screen_width - mode_width - 14 - 4;
    if (*x < 8)
        *x = 8;
    *y = 4;
}

static void video_modal_box(int *x, int *y, int *width, int *height)
{
    int box_w = VIDEO_MODAL_W;
    int box_h = VIDEO_MODAL_H;

    if (box_w > (int)screen_width - 40)
        box_w = (int)screen_width - 40;
    if (box_h > (int)screen_height - 60)
        box_h = (int)screen_height - 60;
    *x = ((int)screen_width - box_w) / 2;
    *y = ((int)screen_height - box_h) / 2;
    if (*y < 34)
        *y = 34;
    if (width != NULL)
        *width = box_w;
    if (height != NULL)
        *height = box_h;
}

static void video_modal_open(void)
{
    int row;

    video_sel_row = -1;
    for (row = 0; row < VIDEO_MODE_ROWS; row++) {
        if (video_mode_rows[row].width == (int)screen_width &&
            video_mode_rows[row].height == (int)screen_height) {
            video_sel_row = row;
            break;
        }
    }
    if (video_sel_row < 0)
        video_sel_row = 2;      /* actual fora da lista: 1024x768 */
    video_sel_bpp = framebuffer_bits_per_pixel == 16 ? 16 : 32;
    video_sel_focus = 0;
    snprintf(video_modal_message, sizeof(video_modal_message),
        "actual: %ux%u, %u bits", screen_width, screen_height,
        framebuffer_bits_per_pixel);
    video_modal_active = 1;
    dirty = 1;
    desktop_boot_log("monitor: janela de configuracao aberta (actual %ux%u "
        "%u bpp)", screen_width, screen_height, framebuffer_bits_per_pixel);
}

static void video_modal_close(void)
{
    video_modal_active = 0;
    dirty = 1;
}

/* Se havia um modo gravado a espera do reinicio, repoe o BOOT.CFG original. */
static void video_cancel_pending_adjustments(void)
{
    if (!video_bootcfg_pending)
        return;
    if (video_bootcfg_restore() == 0) {
        snprintf(video_modal_message, sizeof(video_modal_message),
            "reinicio cancelado: ajustes do monitor revertidos");
        desktop_boot_log("monitor: reinicio cancelado; ajustes revertidos");
    } else {
        snprintf(video_modal_message, sizeof(video_modal_message),
            "reinicio cancelado: falhou repor o BOOT.CFG");
    }
    video_bootcfg_pending = 0;
    dirty = 1;
}

/* IMPLANTAR: grava o "vesa WxHxBB" no BOOT.CFG e abre o modal de reinicio
 * (o mesmo do CTRL+ALT+DEL, com temporizador de 10 s). */
static void video_apply_pending_mode(void)
{
    int width, height, bpp, result;
    char detail[64];

    if (video_sel_row < 0 || video_sel_row >= VIDEO_MODE_ROWS)
        video_sel_row = 0;
    width = video_mode_rows[video_sel_row].width;
    height = video_mode_rows[video_sel_row].height;
    bpp = video_sel_bpp == 16 ? 16 : 32;
    if (width == (int)screen_width && height == (int)screen_height &&
        bpp == (int)framebuffer_bits_per_pixel) {
        snprintf(video_modal_message, sizeof(video_modal_message),
            "ja' e' o modo actual (%dx%dx%d)", width, height, bpp);
        dirty = 1;
        return;
    }
    result = video_bootcfg_apply_mode(width, height, bpp);
    if (result != 0) {
        if (result <= -1000)
            snprintf(detail, sizeof(detail), "abrir %s: %s",
                VIDEO_BOOTCFG_DEVICE, strerror(-(result + 1000)));
        else if (result == -12)
            snprintf(detail, sizeof(detail),
                "sem ISO/BOOT.CFG em c0d*p*/usb_disk*");
        else
            snprintf(detail, sizeof(detail), "erro %d no ISO/BOOT.CFG",
                -result);
        snprintf(video_modal_message, sizeof(video_modal_message),
            "nao consegui gravar: %s", detail);
        desktop_boot_log("monitor: falhou gravar vesa %dx%dx%d (%s)",
            width, height, bpp, detail);
        dirty = 1;
        return;
    }
    video_bootcfg_pending = 1;
    snprintf(video_modal_message, sizeof(video_modal_message),
        "implantado: vesa %dx%dx%d - reinicie para aplicar",
        width, height, bpp);
    desktop_boot_log("monitor: vesa %dx%dx%d implantado no BOOT.CFG; "
        "a abrir o modal de reinicio", width, height, bpp);
    restart_open_modal("configuracao do monitor");
    dirty = 1;
}

static void video_modal_click(void)
{
    int x, y, w, h, i;

    video_modal_box(&x, &y, &w, &h);
    if (cursor_x < x || cursor_x >= x + w ||
        cursor_y < y || cursor_y >= y + h) {
        video_modal_close();
        return;
    }
    for (i = 0; i < VIDEO_MODE_ROWS; i++) {
        int row_y = y + VIDEO_ROWS_Y + i * VIDEO_ROW_H;

        if (cursor_y >= row_y - 2 && cursor_y < row_y + 18 &&
            cursor_x >= x + 18 && cursor_x < x + w - 18) {
            video_sel_row = i;
            video_sel_focus = 0;
            dirty = 1;
            return;
        }
    }
    if (cursor_y >= y + VIDEO_BPP_Y && cursor_y < y + VIDEO_BPP_Y + 24) {
        if (cursor_x >= x + 24 && cursor_x < x + 120) {
            video_sel_bpp = 16;
            video_sel_focus = 1;
            dirty = 1;
            return;
        }
        if (cursor_x >= x + 132 && cursor_x < x + 228) {
            video_sel_bpp = 32;
            video_sel_focus = 1;
            dirty = 1;
            return;
        }
    }
    if (cursor_y >= y + VIDEO_IMPLANT_Y &&
        cursor_y < y + VIDEO_IMPLANT_Y + 28 &&
        cursor_x >= x + 24 && cursor_x < x + 156) {
        video_sel_focus = 2;
        video_apply_pending_mode();
        return;
    }
}

static void draw_video_modal(void)
{
    int x, y, w, h, i;
    char line[96];

    if (!video_modal_active)
        return;
    video_modal_box(&x, &y, &w, &h);
    fill_round_rect(x - 3, y - 3, w + 6, h + 6, WINDOW_RADIUS + 2,
        rgb(15, 23, 42));
    fill_round_rect(x, y, w, h, WINDOW_RADIUS, rgb(255, 255, 255));
    draw_text(x + 18, y + 12, "CONFIGURAR MONITOR (VBE)", rgb(15, 23, 42), 2);
    snprintf(line, sizeof(line),
        "actual: %ux%u, %u bits (aplica no proximo arranque)",
        screen_width, screen_height, framebuffer_bits_per_pixel);
    draw_text(x + 18, y + 40, line, rgb(51, 65, 85), 1);
    draw_text(x + 18, y + 56,
        "RESOLUCAO (maiores acima de 1024x768, menores abaixo):",
        rgb(37, 99, 235), 1);
    for (i = 0; i < VIDEO_MODE_ROWS; i++) {
        int row_y = y + VIDEO_ROWS_Y + i * VIDEO_ROW_H;
        int is_actual = (video_mode_rows[i].width == (int)screen_width &&
            video_mode_rows[i].height == (int)screen_height);
        int chosen = i == video_sel_row;

        if (chosen)
            fill_round_rect(x + 18, row_y - 2, w - 36, 18, 4,
                rgb(219, 234, 254));
        if (chosen && video_sel_focus == 0)
            draw_focus_outline(x + 15, row_y - 5, w - 30, 24, rgb(37, 99, 235));
        snprintf(line, sizeof(line), "%s%dx%d%s",
            chosen ? "> " : "  ", video_mode_rows[i].width,
            video_mode_rows[i].height, is_actual ? "  (actual)" : "");
        draw_text(x + 26, row_y, line,
            is_actual ? rgb(22, 163, 74) : rgb(15, 23, 42), 1);
    }
    draw_text(x + 18, y + VIDEO_CORES_Y, "CORES:", rgb(37, 99, 235), 1);
    draw_button(x + 24, y + VIDEO_BPP_Y, 96, 24, "16 BITS",
        video_sel_bpp == 16 ? rgb(37, 99, 235) : rgb(148, 163, 184));
    draw_button(x + 132, y + VIDEO_BPP_Y, 96, 24, "32 BITS",
        video_sel_bpp == 32 ? rgb(37, 99, 235) : rgb(148, 163, 184));
    if (video_sel_focus == 1)
        draw_focus_outline(video_sel_bpp == 16 ? x + 21 : x + 129,
            y + VIDEO_BPP_Y - 3, 102, 30, rgb(37, 99, 235));
    draw_button(x + 24, y + VIDEO_IMPLANT_Y, 132, 28, "IMPLANTAR",
        video_sel_focus == 2 ? rgb(22, 163, 74) : rgb(37, 99, 235));
    if (video_sel_focus == 2)
        draw_focus_outline(x + 21, y + VIDEO_IMPLANT_Y - 3, 138, 34,
            rgb(37, 99, 235));
    draw_text(x + 170, y + VIDEO_IMPLANT_Y + 10, "ENTER implanta  ESC fecha",
        rgb(100, 116, 139), 1);
    draw_text(x + 18, y + VIDEO_MESSAGE_Y, video_modal_message,
        rgb(51, 65, 85), 1);
}

static int video_modal_key(const struct input_event *event)
{
    if (!video_modal_active)
        return 0;
    if (event->value != INPUT_PRESS)
        return 1;
    if (event->code == INPUT_KEY_ESCAPE) {
        video_modal_close();
        return 1;
    }
    if (event->code == INPUT_KEY_UP_ARROW) {
        if (video_sel_row > 0)
            video_sel_row--;
        video_sel_focus = 0;
        dirty = 1;
        return 1;
    }
    if (event->code == INPUT_KEY_DOWN_ARROW) {
        if (video_sel_row < VIDEO_MODE_ROWS - 1)
            video_sel_row++;
        video_sel_focus = 0;
        dirty = 1;
        return 1;
    }
    if (event->code == INPUT_KEY_LEFT_ARROW ||
        event->code == INPUT_KEY_RIGHT_ARROW) {
        video_sel_bpp = video_sel_bpp == 16 ? 32 : 16;
        video_sel_focus = 1;
        dirty = 1;
        return 1;
    }
    if (event->code == INPUT_KEY_TAB) {
        video_sel_focus = (video_sel_focus + 1) % 3;
        dirty = 1;
        return 1;
    }
    if (event->code == INPUT_KEY_ENTER) {
        video_apply_pending_mode();
        return 1;
    }
    return 1;
}

/* Confirmacao do modal de reinicio (ENTER ou clique em REINICIAR/APAGAR). */
static void restart_modal_confirm(void)
{
    int how = restart_focus == 0 ? RB_AUTOBOOT : RB_POWERDOWN;

    dirty = 1;
    desktop_boot_log("CTRL+ALT+DEL: %s pedido",
        how == RB_AUTOBOOT ? "reinicio" : "power off");
    if (desktop_reboot(how) == 0) {
        /* Pedido entregue: o sistema vai reiniciar/desligar. */
        restart_modal_active = 0;
        restart_failed = 0;
    } else {
        /* Nenhum caminho atuou: manter o modal com o aviso. */
        restart_failed = 1;
    }
}

/* Fecha o modal SEM reiniciar: os ajustes do monitor a espera do reinicio sao
 * cancelados (BOOT.CFG original reposto). */
static void restart_modal_cancel(void)
{
    restart_modal_active = 0;
    restart_failed = 0;
    video_cancel_pending_adjustments();
    dirty = 1;
}

/* ======================= MSX_box: aviso modal com OK =====================
 *
 * Caixa de mensagem do GiroTron (o "MSX_box" da interface): aparece por cima de
 * tudo, com barra de titulo, texto com paragrafos (wrapping e scroll) e um botao
 * OK. Fecha com OK, ENTER ou ESC. E o sitio certo para resultados que o
 * utilizador tem de VER e confirmar -- por exemplo "gravado e verificado".
 */
#define MSX_MAX_TEXT 768
#define MSX_VISIBLE_LINES 10
#define MSX_WIDTH 560
#define MSX_LINE_HEIGHT 14
#define MSX_OK_WIDTH 96
#define MSX_OK_HEIGHT 28

static int msx_active;
static int msx_scroll;
static char msx_title[64];
static char msx_text[MSX_MAX_TEXT + 1];

/* Linhas visiveis e altura da caixa (desenho e clique usam o mesmo). */
static int msx_layout(int *box_x, int *box_y, int *box_w, int *box_h,
    int *rows_out)
{
    int width = MSX_WIDTH;
    int rows;
    int height;
    int x;
    int y;

    if (width > (int)screen_width - 40)
        width = (int)screen_width - 40;
    if (width < 200)
        width = (int)screen_width - 20;
    rows = text_paragraph_lines(0, width - 36, msx_text, 1);
    if (rows > MSX_VISIBLE_LINES)
        rows = MSX_VISIBLE_LINES;
    if (rows < 1)
        rows = 1;
    height = 42 + rows * MSX_LINE_HEIGHT + 56;
    if (height > (int)screen_height - 40)
        height = (int)screen_height - 40;
    x = ((int)screen_width - width) / 2;
    y = ((int)screen_height - height) / 2;
    if (y < 34)
        y = 34;
    if (box_x != NULL)
        *box_x = x;
    if (box_y != NULL)
        *box_y = y;
    if (box_w != NULL)
        *box_w = width;
    if (box_h != NULL)
        *box_h = height;
    if (rows_out != NULL)
        *rows_out = rows;
    return rows;
}

/* Retangulo do botao OK (o unico sitio que o calcula). */
static void msx_ok_box(int *ok_x, int *ok_y)
{
    int box_x;
    int box_y;
    int box_w;
    int box_h;

    (void)msx_layout(&box_x, &box_y, &box_w, &box_h, NULL);
    if (ok_x != NULL)
        *ok_x = box_x + box_w - 18 - MSX_OK_WIDTH;
    if (ok_y != NULL)
        *ok_y = box_y + box_h - 40;
}

static void msx_close(void)
{
    if (!msx_active)
        return;
    msx_active = 0;
    msx_scroll = 0;
    dirty = 1;
}

/* Abre a caixa. O que o utilizador tem de confirmar passa por aqui. */
static void msx_box(const char *title, const char *text)
{
    if (text == NULL)
        return;
    snprintf(msx_title, sizeof(msx_title), "%s",
        title != NULL && title[0] != '\0' ? title : "GiroTron");
    snprintf(msx_text, sizeof(msx_text), "%s", text);
    msx_active = 1;
    msx_scroll = 0;
    dirty = 1;
}

static void draw_msx_box(void)
{
    int box_x;
    int box_y;
    int box_w;
    int box_h;
    int rows;
    int text_x;
    int text_limit_x;
    int text_y;
    int total;
    int row;
    int ok_x;
    int ok_y;

    if (!msx_active)
        return;
    msx_layout(&box_x, &box_y, &box_w, &box_h, &rows);
    text_x = box_x + 18;
    text_limit_x = box_x + box_w - 18;
    total = text_paragraph_lines(text_x, text_limit_x, msx_text, 1);
    if (msx_scroll > total - rows)
        msx_scroll = total - rows;
    if (msx_scroll < 0)
        msx_scroll = 0;

    fill_round_rect(box_x - 3, box_y - 3, box_w + 6, box_h + 6,
        WINDOW_RADIUS + 2, rgb(15, 23, 42));
    fill_round_rect(box_x, box_y, box_w, box_h, WINDOW_RADIUS,
        rgb(255, 255, 255));
    /* Barra de titulo igual a das janelas (a caixa e uma janela modal). */
    fill_round_rect(box_x, box_y, box_w, TITLE_HEIGHT, WINDOW_RADIUS,
        rgb(241, 245, 249));
    for (row = TITLE_HEIGHT - WINDOW_RADIUS; row < TITLE_HEIGHT; row++) {
        fill_rect(box_x, box_y + row, WINDOW_RADIUS, 1, rgb(241, 245, 249));
        fill_rect(box_x + box_w - WINDOW_RADIUS, box_y + row,
            WINDOW_RADIUS, 1, rgb(241, 245, 249));
    }
    fill_rect(box_x, box_y + TITLE_HEIGHT, box_w, 1, rgb(203, 213, 225));
    draw_circle(box_x + 16, box_y + TITLE_HEIGHT / 2, 6, rgb(239, 68, 68));
    draw_circle(box_x + 36, box_y + TITLE_HEIGHT / 2, 6, rgb(234, 179, 8));
    draw_circle(box_x + 56, box_y + TITLE_HEIGHT / 2, 6, rgb(34, 197, 94));
    draw_text(box_x + 74, box_y + 10, msx_title, rgb(51, 65, 85), 1);

    text_y = box_y + 40;
    draw_text_paragraph_from(text_x, text_y, text_limit_x, msx_text,
        rgb(30, 41, 59), 1, MSX_LINE_HEIGHT, msx_scroll, rows);
    if (total > rows) {
        char indicator[48];

        snprintf(indicator, sizeof(indicator), "linha %d-%d de %d",
            msx_scroll + 1, msx_scroll + rows, total);
        draw_text(text_x, box_y + box_h - 62, indicator,
            rgb(100, 116, 139), 1);
        draw_text(text_x + 300, box_y + box_h - 62,
            "setas/PgUp/PgDn rolam", rgb(100, 116, 139), 1);
    }

    msx_ok_box(&ok_x, &ok_y);
    draw_button(ok_x, ok_y, MSX_OK_WIDTH, MSX_OK_HEIGHT, "OK",
        rgb(37, 99, 235));
    draw_focus_outline(ok_x - 3, ok_y - 3, MSX_OK_WIDTH + 6,
        MSX_OK_HEIGHT + 6, rgb(37, 99, 235));
    draw_text(text_x, ok_y + 10, "ENTER ou ESC fecham a caixa",
        rgb(100, 116, 139), 1);
}

/* Teclas do modal: consome tudo enquanto a caixa estiver aberta. */
static int msx_key(const struct input_event *event)
{
    if (!msx_active)
        return 0;
    if (event->value != INPUT_PRESS)
        return 1;
    switch (event->code) {
    case INPUT_KEY_ENTER:
    case INPUT_KEY_ESCAPE:
        msx_close();
        return 1;
    case INPUT_KEY_UP_ARROW:
        if (msx_scroll > 0)
            msx_scroll--;
        dirty = 1;
        return 1;
    case INPUT_KEY_DOWN_ARROW:
        msx_scroll++;
        dirty = 1;
        return 1;
    case INPUT_KEY_PAGE_UP:
        msx_scroll -= MSX_VISIBLE_LINES;
        if (msx_scroll < 0)
            msx_scroll = 0;
        dirty = 1;
        return 1;
    case INPUT_KEY_PAGE_DOWN:
        msx_scroll += MSX_VISIBLE_LINES;
        dirty = 1;
        return 1;
    default:
        return 1;             /* modal: nenhuma tecla chega a janela */
    }
}

/* ======================= Icones do ambiente de trabalho ================== */
/*
 * O ambiente de trabalho mostra as PASTAS DO RAM-DISK (a raiz `/` do sistema
 * MINIX), visiveis desde o primeiro frame. Um clique num icone abre essa pasta
 * no Eolita (a janela do explorador), que e o pedido do operador: as pastas do
 * ramdisk a vista e a um clique de distancia.
 *
 * O arrastar/soltar continua a copiar para /desktop (a pasta de trabalho), que
 * por viver na raiz aparece tambem como um icone.
 */
static void desktop_dir_ensure(void)
{
    /* A raiz do ramdisk existe sempre; /desktop e so o destino das copias. */
    if (mkdir(DESKTOP_DIR, 0755) != 0 && errno != EEXIST && errno != EROFS) {
        desktop_boot_log("nao foi possivel criar %s (erro %d: %s)",
            DESKTOP_DIR, errno, strerror(errno));
    }
}

static int desktop_entry_is_directory(const char *name)
{
    char path[EOLITE_PATH_MAX];
    struct stat info;

    snprintf(path, sizeof(path), "%s/%s", DESKTOP_ICON_DIR, name);
    if (stat(path, &info) != 0)
        return 0;
    return S_ISDIR(info.st_mode) ? 1 : 0;
}

static void desktop_icons_rescan(void)
{
    DIR *directory;
    struct dirent *entry;
    int count = 0;

    desktop_dir_ensure();
    /*
     * NAO se zera `desktop_icon_count` antes do `opendir`: quando o VFS esta'
     * ocupado (a sonda de volumes/montagem a decorrer), o `opendir` devolve
     * NULL e a lista ficava vazia -- os atalhos do ambiente de trabalho
     * DESAPARECIAM e voltavam no ciclo seguinte (o "poe e tira" do relato de
     * 2026-12-20). Sem lista nova, mantem-se a que ja' estava no ecra.
     */
    directory = opendir(DESKTOP_ICON_DIR);
    if (directory == NULL)
        return;
    while ((entry = readdir(directory)) != NULL && count < DESKTOP_ICON_MAX) {
        if (strcmp(entry->d_name, ".") == 0 ||
            strcmp(entry->d_name, "..") == 0)
            continue;
        /* /dev e /sys sao maquinas, nao pastas de ficheiros: fora dos icones. */
        if (strcmp(entry->d_name, "dev") == 0 ||
            strcmp(entry->d_name, "sys") == 0)
            continue;
        /* Atalho <nome>.origem: mostra SÓ o nome final (o caminho de origem
         * fica escondido dentro do proprio ficheiro). */
        {
            size_t len = strlen(entry->d_name);

            if (len > 7 && strcmp(entry->d_name + len - 7, ".origem") == 0) {
                len -= 7;
                if (len >= sizeof(desktop_icon_name[count]))
                    len = sizeof(desktop_icon_name[count]) - 1;
                memcpy(desktop_icon_name[count], entry->d_name, len);
                desktop_icon_name[count][len] = '\0';
                desktop_icon_is_dir[count] = 0;
                count++;
                continue;
            }
        }
        snprintf(desktop_icon_name[count], sizeof(desktop_icon_name[count]),
            "%s", entry->d_name);
        desktop_icon_is_dir[count] = desktop_entry_is_directory(entry->d_name);
        count++;
    }
    closedir(directory);
    /*
     * Registo (2026-12-20): uma linha SO' quando a lista muda. Sem isto nao se
     * distingue "o /desktop nao tem entradas" de "o opendir falhou" no PC real
     * (sem serial) -- e o utilizador ve os atalhos aparecerem e desaparecerem.
     */
    if (count != desktop_icon_count)
        desktop_boot_log("ambiente: %d icone(s) em %s", count, DESKTOP_DIR);
    desktop_icon_count = count;
}

static void desktop_icon_geometry(int index, int *x, int *y)
{
    *x = 16 + (index % 6) * DESKTOP_ICON_W;
    *y = 44 + (index / 6) * DESKTOP_ICON_H;
}

static int desktop_icon_hit(int pointer_x, int pointer_y)
{
    int index;

    for (index = 0; index < desktop_icon_count; index++) {
        int x;
        int y;

        desktop_icon_geometry(index, &x, &y);
        if (pointer_x >= x && pointer_x < x + DESKTOP_ICON_W - 8 &&
            pointer_y >= y && pointer_y < y + DESKTOP_ICON_H - 8)
            return index;
    }
    return -1;
}

static void draw_desktop_icons(void)
{
    int index;

    for (index = 0; index < desktop_icon_count; index++) {
        int x;
        int y;

        desktop_icon_geometry(index, &x, &y);
        fill_round_rect(x, y, DESKTOP_ICON_W - 8, DESKTOP_ICON_H - 8, 6,
            rgb(255, 255, 255));
        fill_round_rect(x + 8, y + 8, 20, 20, 4,
            desktop_icon_is_dir[index] ? rgb(250, 204, 21) : rgb(37, 99, 235));
        draw_text_raw(x + 36, y + 16, desktop_icon_is_dir[index] ? "[dir]" :
            "[fich]", rgb(100, 116, 139), 1);
        draw_text_raw(x + 8, y + 38, desktop_icon_name[index],
            rgb(30, 41, 59), 1);
    }
}

/*
 * Slot da janela Eolita apontada ao ambiente de trabalho, criada a pedido. E o
 * destino do arrastar/soltar para o fundo e o que um clique num icone abre.
 * Devolve 0 quando /desktop nao esta na lista de fontes.
 */
static int desktop_window_ensure(int *slot)
{
    int index;

    if (desktop_window_slot >= 0 && desktop_window_slot < MAX_WINDOWS &&
        windows[desktop_window_slot].open &&
        windows[desktop_window_slot].app == APP_FILES) {
        *slot = desktop_window_slot;
        return 1;
    }
    eolite_scan_sources();
    for (index = 0; index < eolite_source_count; index++) {
        if (strcmp(eolite_sources[index].device, DESKTOP_DIR) == 0)
            break;
    }
    if (index >= eolite_source_count)
        return 0;
    open_window(APP_FILES);
    if (z_count <= 0)
        return 0;
    *slot = z_order[z_count - 1];
    windows[*slot].eolite_source = index;
    eolite_open_source(&windows[*slot], *slot);
    eolite_refresh(&windows[*slot], *slot);
    desktop_window_slot = *slot;
    dirty = 1;
    return 1;
}

/* ============================= Som / audio =============================== */
/*
 * O MINIX 3.3.0 NAO tem driver HDAudio: o upstream R3.3.0 so traz es1370,
 * es1371 e sb16 (confirmado na arvore oficial). O HP EliteDesk 705 G1 usa HDA
 * (codec Realtek), pelo que neste hardware o som nao e possivel -- e o icone
 * diz exatamente isso em vez de prometer o que nao existe.
 *
 * Para o hardware que o MINIX suporta, o desktop arranca o driver num filho
 * (a interface nunca espera -- regra R3) e publica o estado em
 * /var/run/girotron-som.status, que o icone no topo mostra.
 */
#define SOM_STATUS_PATH "/var/run/girotron-som.status"
#define SOM_LOG_PATH "/var/run/girotron-som.log"
#define SOM_PCI_LOG "/var/run/girotron-som-pci.log"
#define SOM_LOCK_PATH "/var/run/girotron-som.lock"
#define SOM_TEXT_MAX 640
#define SOM_VOLUME_PATH "/var/run/girotron-som.volume"

static char som_status[120] = "a verificar";
static int som_ready;                 /* 1 = /dev/audio ja existe */
static unsigned long som_last_poll;
/*
 * Volume de software (0..100) e mudo: as variaveis vivem no topo do ficheiro
 * (o Player tambem as usa). O valor fica guardado em
 * /var/run/girotron-som.volume, aparece na barra da caixa de som e e aplicado
 * ao mixer sempre que um driver suportado o disponibilize.
 */

/* Barra de 10 blocos (cada bloco 10%): "####------" = 40%. */
static const char *som_volume_bar(void)
{
    static char bar[16];
    int filled = som_muted ? 0 : (som_volume + 5) / 10;
    int index;

    if (filled < 0)
        filled = 0;
    if (filled > 10)
        filled = 10;
    for (index = 0; index < 10; index++)
        bar[index] = index < filled ? '#' : '-';
    bar[10] = '\0';
    return bar;
}

static void som_volume_load(void)
{
    FILE *file = fopen(SOM_VOLUME_PATH, "r");
    int value = -1;
    int muted = 0;

    if (file == NULL)
        return;
    if (fscanf(file, "%d %d", &value, &muted) >= 1 && value >= 0 &&
        value <= 100) {
        som_volume = value;
        som_muted = muted != 0;
    }
    fclose(file);
}

/*
 * Rele o volume partilhado (/var/run/girotron-som.volume) e diz se mudou. E a
 * fonte de verdade: o desktop escreve-o quando o utilizador mexe no volume e o
 * player escreve-o quando recebe "vol". Aqui apanham mudancas feitas pelo
 * player ou pelo console, sem o ciclo principal ter de andar sempre a ler.
 */
static int som_volume_sync(void)
{
    int volume = som_volume;
    int muted = som_muted;

    som_volume_load();
    return som_volume != volume || som_muted != muted;
}

static void som_volume_apply(void)
{
    FILE *file = fopen(SOM_VOLUME_PATH, "w");

    if (file == NULL)
        return;
    fprintf(file, "%d %d\n", som_volume, som_muted ? 1 : 0);
    fclose(file);
}

static void som_status_load(void)
{
    FILE *file;
    char line[128];

    som_ready = eolite_audio_present_cached();
    file = fopen(SOM_STATUS_PATH, "r");
    if (file == NULL) {
        snprintf(som_status, sizeof(som_status), som_ready ? "ativo" :
            "sem driver");
        return;
    }
    if (fgets(line, sizeof(line), file) != NULL) {
        size_t length = strlen(line);

        while (length > 0 && (line[length - 1] == '\n' ||
                line[length - 1] == '\r'))
            line[--length] = '\0';
        snprintf(som_status, sizeof(som_status), "%s", line);
    }
    fclose(file);
}

/*
 * Estado INICIAL dos servicos que so' arrancam a pedido (som, rede) e do
 * teste de IA do kernel, publicado em /var/run para a sonda (so' leitura) os
 * mostrar em vez de "ausente". Nao arranca, nao reinicia e nao chama servico
 * nenhum: escreve o que o desktop ja' sabe (o censo de /dev para o som, a
 * ausencia das flags para a IA) e SO' quando o ficheiro ainda nao existe --
 * quem o produz a serio (som_activate, /etc/girotron-netinit, o servico
 * minixai_kernel_test) escreve sempre por cima. O_EXCL garante que nunca
 * apaga o resultado de quem chegar primeiro.
 */
static void status_publish_once(const char *path, const char *text)
{
    int fd;

    if (access(path, F_OK) == 0)
        return;
    fd = open(path, O_WRONLY | O_CREAT | O_EXCL, 0644);
    if (fd < 0)
        return;
    (void)write(fd, text, strlen(text));
    (void)write(fd, "\n", 1);
    (void)close(fd);
}

static void idle_status_publish(void)
{
    static int net_ia_done;
    static int som_done;

    if (!net_ia_done) {
        net_ia_done = 1;
        /* R7: a rede nunca arranca no boot (o netinit corre a pedido pelo
         * icone de rede / `inet`). O estado diz isso mesmo. */
        status_publish_once("/var/run/girotron-net.status",
            "desativado (a pedido: icone de rede / netinit)");
        /* O rc.local so' corre o teste de IA quando /etc/girotron-ai-kernel-test
         * (ou .conf) existe; sem as flags o estado e' "desativado" e mais
         * nada -- nunca se escreve por cima de um teste que esta' a correr. */
        if (access("/etc/girotron-ai-kernel-test", F_OK) != 0 &&
            access("/etc/girotron-ai-kernel-test.conf", F_OK) != 0)
            status_publish_once("/var/run/girotron-ai-kernel-test.status",
                "desativado (falta /etc/girotron-ai-kernel-test)");
    }
    /* O som espera pelo censo de /dev (o filho da sonda de volumes): so'
     * depois de sabermos se /dev/audio existe e' que o estado publicado e'
     * verdadeiro. A regra mantem-se: o som so' arranca a pedido. */
    if (!som_done && eolite_audio_census_ready) {
        som_done = 1;
        status_publish_once(SOM_STATUS_PATH,
            eolite_audio_present_cached() ? "ativo" :
                "desativado (a pedido: icone de som)");
    }
}

/* --------------------- Player de audio: implementacao ------------------- */
/* (as constantes, as variaveis e os prototipos estao no topo do ficheiro,
 * porque o open_window e o desenho da janela aparecem antes daqui.) */

/* Envia um comando ao player. Nunca bloqueia (fifo O_NONBLOCK). Se o player
 * nao estiver a correr, o comando fica em /var/run/girotron-player.request e o
 * player aplica-o ao arrancar -- e o que faz o botao PLAY funcionar depois de
 * uma reproducao anterior ter terminado. */
static void player_command(const char *command)
{
    int fd = open(PLAYER_CMD_PATH, O_WRONLY | O_NONBLOCK);

    if (fd < 0) {
        FILE *file = fopen(PLAYER_REQUEST_PATH, "a");

        if (file != NULL) {
            fprintf(file, "%s\n", command);
            fclose(file);
        }
        player_launch_once();
        return;
    }
    if (write(fd, command, strlen(command)) > 0) {
        if (write(fd, "\n", 1) < 0) {
            /* fifo fechado a meio: ignorar */
        }
    }
    close(fd);
}

/* Lanca o player num filho (a interface nunca espera). */
static void player_launch(const char *path)
{
    pid_t child = fork();

    if (child < 0)
        return;
    if (child != 0)
        return;
    {
        int log = open(PLAYER_LOG_PATH, O_WRONLY | O_CREAT | O_APPEND, 0644);

        if (log >= 0) {
            (void)dup2(log, STDOUT_FILENO);
            (void)dup2(log, STDERR_FILENO);
            if (log > STDERR_FILENO)
                close(log);
        }
    }
    if (path != NULL && path[0] != '\0')
        execl("/usr/bin/player", "player", path, (char *)NULL);
    else
        execl("/usr/bin/player", "player", PLAYER_LIBRARY, (char *)NULL);
    _exit(127);
}

/* Lanca o player no maximo uma vez por gesto (~2,5 s), para o par
 * "carregar faixa" + "play" nao abrir dois processos. */
static void player_launch_once(void)
{
    if (player_launch_stamp != 0 &&
        desktop_idle_ticks - player_launch_stamp < 50)
        return;
    player_launch_stamp = desktop_idle_ticks ? desktop_idle_ticks : 1;
    player_launch(NULL);
}

/* Se o player nao estiver a correr (o fifo so existe enquanto ele corre),
 * lanca-o. O comando seguinte fica no pedido pendente e e aplicado ao arrancar. */
static void player_ensure_running(void)
{
    if (access(PLAYER_CMD_PATH, F_OK) == 0)
        return;
    player_launch_once();
}

/* Lista os .wav da pasta de sons (para a lista da janela). */
static void player_list_rescan(void)
{
    DIR *directory;
    struct dirent *entry;

    player_list_count = 0;
    directory = opendir(PLAYER_LIBRARY);
    if (directory == NULL)
        return;
    while ((entry = readdir(directory)) != NULL && player_list_count <
        PLAYER_LIST_MAX) {
        size_t length = strlen(entry->d_name);

        if (entry->d_name[0] == '.' || length < 5 ||
            strcasecmp(entry->d_name + length - 4, ".wav") != 0)
            continue;
        snprintf(player_list[player_list_count],
            sizeof(player_list[player_list_count]), "%s", entry->d_name);
        player_list_count++;
    }
    closedir(directory);
}

/* Le as ultimas linhas do log do player, para a janela as poder mostrar.
 * E o unico caminho de diagnostico que chega ao ecra: o log do player nao
 * passa pelo console do arranque. */
static void player_log_load(char *out, size_t size)
{
    FILE *file = fopen(PLAYER_LOG_PATH, "r");
    char line[128];
    char previous[128];

    out[0] = '\0';
    previous[0] = '\0';
    if (file == NULL)
        return;
    while (fgets(line, sizeof(line), file) != NULL) {
        size_t length = strlen(line);

        while (length > 0 && (line[length - 1] == '\n' ||
                line[length - 1] == '\r'))
            line[--length] = '\0';
        if (length == 0)
            continue;
        if (previous[0] != '\0')
            snprintf(out, size, "%.50s | %.50s", previous, line);
        else
            snprintf(out, size, "%.100s", line);
        snprintf(previous, sizeof(previous), "%s", line);
    }
    fclose(file);
}

/* Le o estado publicado pelo player. Devolve 1 se algo mudou. */
static int player_poll(void)
{
    FILE *file;
    char line[256];
    char *fields[8];
    int count = 0;
    int changed = 0;
    int slot;
    char *cursor;

    if (desktop_idle_ticks - player_last_poll < PLAYER_POLL_TICKS)
        return 0;
    player_last_poll = desktop_idle_ticks;
    for (slot = 0; slot < MAX_WINDOWS; slot++) {
        if (windows[slot].open && windows[slot].app == APP_PLAYER) {
            player_log_load(windows[slot].player_log,
                sizeof(windows[slot].player_log));
            break;
        }
    }

    file = fopen(PLAYER_STATE_PATH, "r");
    if (file == NULL)
        return 0;
    if (fgets(line, sizeof(line), file) == NULL) {
        fclose(file);
        return 0;
    }
    fclose(file);
    {
        size_t length = strlen(line);

        while (length > 0 && (line[length - 1] == '\n' ||
                line[length - 1] == '\r'))
            line[--length] = '\0';
    }
    cursor = line;
    while (count < 8) {
        char *separator = strchr(cursor, '|');

        fields[count++] = cursor;
        if (separator == NULL)
            break;
        *separator = '\0';
        cursor = separator + 1;
    }
    if (count < 8)
        return 0;
    /*
     * O volume NAO se copia do estado: a fonte de verdade e
     * /var/run/girotron-som.volume (que o desktop escreve quando o utilizador
     * mexe e o player quando recebe "vol"). O estado do player fica atras
     * enquanto ele nao corre, e copia-lo fazia a barra voltar ao valor antigo
     * (o volume ficava "no vai e vem").
     */
    for (slot = 0; slot < MAX_WINDOWS; slot++) {
        struct app_window *window = &windows[slot];
        int index, total, position, duration;
        int volume = som_volume;
        int muted = som_muted;

        if (!window->open || window->app != APP_PLAYER)
            continue;
        index = atoi(fields[1]);
        total = atoi(fields[2]);
        position = atoi(fields[3]);
        duration = atoi(fields[4]);
        if (strcmp(window->player_state, fields[0]) != 0 ||
            window->player_index != index || window->player_count != total ||
            window->player_position_ms != position ||
            window->player_duration_ms != duration ||
            window->player_volume != volume ||
            window->player_muted != muted ||
            strcmp(window->player_track, fields[7]) != 0)
            changed = 1;
        snprintf(window->player_state, sizeof(window->player_state), "%s",
            fields[0]);
        snprintf(window->player_track, sizeof(window->player_track), "%s",
            fields[7]);
        window->player_index = index;
        window->player_count = total;
        window->player_position_ms = position;
        window->player_duration_ms = duration;
        window->player_volume = volume;
        window->player_muted = muted;
    }
    return changed;
}

/*
 * Teclas de transporte do Player. Chamada pelo handle_key SO quando a janela
 * do Player esta ativa: as setas horizontais mudam o volume, as verticais
 * escolhem a faixa da lista, o espaco toca/pausa, N/P mudam de faixa e S para.
 */
static void player_key(struct app_window *window,
    const struct input_event *event)
{
    char command[48];

    /* Som A PEDIDO: com as particoes ja' montadas, garantir o audio antes de
     * tocar (regra: nunca no arranque, so' depois de montar as particoes). */
    if (event->value == INPUT_PRESS)
        som_activate();
    switch (event->code) {
    case INPUT_KEY_LEFT_ARROW:
    case INPUT_KEY_RIGHT_ARROW:
        som_volume += event->code == INPUT_KEY_RIGHT_ARROW ? 5 : -5;
        if (som_volume < 0)
            som_volume = 0;
        if (som_volume > 100)
            som_volume = 100;
        som_muted = 0;
        snprintf(command, sizeof(command), "vol %d", som_volume);
        player_ensure_running();
        player_command(command);
        som_volume_apply();
        window->player_volume = som_volume;
        window->player_muted = 0;
        break;
    case INPUT_KEY_UP_ARROW:
    case INPUT_KEY_DOWN_ARROW:
        window->player_selected +=
            event->code == INPUT_KEY_DOWN_ARROW ? 1 : -1;
        if (window->player_selected < 0)
            window->player_selected = 0;
        if (player_list_count > 0 &&
            window->player_selected >= player_list_count)
            window->player_selected = player_list_count - 1;
        if (window->player_selected < window->player_scroll)
            window->player_scroll = window->player_selected;
        if (window->player_selected >= window->player_scroll + PLAYER_ROWS)
            window->player_scroll = window->player_selected - PLAYER_ROWS + 1;
        break;
    case INPUT_KEY_SPACEBAR:
        player_ensure_running();
        player_command(strcmp(window->player_state, "tocando") == 0 ?
            "pause" : "play");
        break;
    case INPUT_KEY_N:
    case INPUT_KEY_P:
        player_ensure_running();
        player_command(event->code == INPUT_KEY_N ? "next" : "prev");
        break;
    case INPUT_KEY_S:
        player_ensure_running();
        player_command("stop");
        break;
    default:
        break;
    }
}

/*
 * Procura e arranca um controlador de som suportado. Corre num filho com o
 * mesmo caminho dos servicos do arranque (service -c up), espera pelo /proc/pci
 * e nunca bloqueia a interface.
 */
static void som_activate(void)
{
    pid_t child;

    if (access(SOM_LOCK_PATH, F_OK) == 0)
        return;
    child = fork();
    if (child < 0)
        return;
    if (child != 0)
        return;
    {
        int log = open(SOM_LOG_PATH, O_WRONLY | O_CREAT | O_APPEND, 0644);

        if (log >= 0) {
            (void)dup2(log, STDOUT_FILENO);
            (void)dup2(log, STDERR_FILENO);
            if (log > STDERR_FILENO)
                close(log);
        }
    }
    execl("/bin/sh", "sh", "-c",
        "mkdir " SOM_LOCK_PATH " 2>/dev/null || exit 0; "
        "trap 'rmdir " SOM_LOCK_PATH " 2>/dev/null' 0; "
        "echo 'a procurar controlador de som' > " SOM_STATUS_PATH "; "
        /* procfs A PEDIDO: sem /proc nao existe /proc/pci.
         * O mount tem de usar rslabel=procfs (o nome do servico em
         * /etc/system.conf:384). Sem isso o VFS pede um label gerado
         * (fs_106_29f) que o RS nao conhece e responde 215
         * ("endpoint is not alive") -- a mesma forma que ja funciona
         * para o devman (-o rw,rslabel=devman). O exit fica no log: 0|16
         * e' sucesso, 215 e' benigno (endpoint anterior morto), como no
         * rc.local. Nunca no arranque: so' aqui, a pedido. */
        "rs_try() { /bin/service -c up \"/service/$1\"; s=$?; "
        "echo \"service up /service/$1 exit=$s\"; "
        "case $s in 0|16|215) return 0 ;; *) return $s ;; esac; }; "
        "rs_try procfs >/dev/null 2>&1 || :; "
        "/bin/mkdir /proc 2>/dev/null || :; "
        "if ! /bin/mount -t procfs -o rslabel=procfs none /proc "
        ">/dev/null 2>&1; then "
        "/bin/mount -t procfs none /proc >/dev/null 2>&1 || :; fi; "
        /* 3 tentativas curtas (2026-12-18): eram 20 voltas de cat + grep +
         * sleep (~60 filhos em 20 s) a competir com o ciclo da interface. O
         * teste [ -s ] faz o mesmo sem um grep por volta. */
        "i=0; while [ \"$i\" -lt 3 ]; do "
        "  /bin/cat /proc/pci > " SOM_PCI_LOG " 2>/dev/null || :; "
        "  if [ -s " SOM_PCI_LOG " ]; then break; fi; "
        "  i=$((i + 1)); sleep 1; done; "
        "drv=; "
        "/usr/bin/grep -qi '1274:5000' " SOM_PCI_LOG " && drv=es1370; "
        "/usr/bin/grep -qiE '1274:(1371|5880)' " SOM_PCI_LOG " && drv=es1371; "
        "if [ -z \"$drv\" ]; then "
        "  if [ -x /service/hdaudio ]; then drv=hdaudio; "
        "  else echo 'sem controlador suportado' "
        "> " SOM_STATUS_PATH "; exit 0; fi; fi; "
        /* Nos de audio: SEMPRE pelo /dev/MAKEDEV (major 13, audio/mixer),
         * nunca mknod manual -- um mknod com minor errado cria um no que
         * abre mas nao e' o dispositivo do driver, e o som "toca" em
         * silencio (player a correr, nada no altifalante). Limpa qualquer
         * no errado anterior antes de recriar. */
        "/bin/rm -f /dev/audio /dev/mixer 2>/dev/null || :; "
        "/bin/sh /dev/MAKEDEV audio mixer >/dev/null 2>&1 || :; "
        /* O label TEM de ser o nome que existe em /etc/system.conf (hdaudio,
         * es1370, es1371). O antigo "-label audio_0" nao existe no system.conf
         * e o RS respondia exactamente o que se via em
         * /var/run/girotron-som.log:
         *   Request 0x700 to RS failed: specified endpoint is not alive (215)
         * O 16/215 e' benigno (endpoint anterior morto), como no rc.local. */
        /* BUG CORRIGIDO (2026-12-14): a forma antiga
         *   if service ...; then return 0; fi; st=$?
         * perdia o $? a' entrada do if: o estado final era sempre 0 e o
         * som anunciava "<drv> ativo" sem o driver ter subido (por isso "o
         * player toca mas nada sai"). Passa a ser a mesma forma do
         * rc.local (start_boot_service): corre, regista exit=, aceita
         * 0|16 como sucesso, trata 215 como benigno (endpoint anterior
         * morto) e repete UMA vez antes de declarar falha. */
        "try_start() { "
        "for tent in 1 2; do "
        "/bin/service -c up \"/service/$1\"; s=$?; "
        "echo \"service up /service/$1 exit=$s (tentativa $tent)\"; "
        "case $s in 0|16) return 0 ;; 215) return 0 ;; esac; "
        "sleep 1; done; return $s; }; "
        /* So' declara "ativo" se os nos existirem DEPOIS do service up:
         * o MAKEDEV inicial pode ter corrido antes de o driver publicar os
         * nos, e um status "ativo" sem /dev/audio e' o falso positivo que
         * se via ("player toca, nada no altifalante"). Repete o MAKEDEV
         * uma vez apos o up. */
        "audio_nodes_ok() { [ -c /dev/audio ] && [ -c /dev/mixer ]; }; "
        "som_ok() { "
        "  if audio_nodes_ok; then return 0; fi; "
        "  /bin/sh /dev/MAKEDEV audio mixer >/dev/null 2>&1 || :; "
        "  sleep 1; audio_nodes_ok; }; "
        "if try_start \"$drv\" && som_ok; then "
        "echo \"$drv ativo\" > " SOM_STATUS_PATH "; "
        "elif [ \"$drv\" != hdaudio ] && [ -x /service/hdaudio ] && "
        "        try_start hdaudio && som_ok; then "
        "  echo 'hdaudio ativo (alternativa)' > " SOM_STATUS_PATH "; "
        "else echo \"$drv falhou (sem /dev/audio|mixer)\" > "
        SOM_STATUS_PATH "; fi",
        (char *)NULL);
    _exit(127);
}

/*
 * Caixa do icone no topo, ao lado da resolucao que a barra mostra.
 *
 * BUG CORRIGIDO (2026-12-20, relatado no PC real): a caixa do SOM comecava no
 * MESMO x que a do icone "֍" (reiniciar/desligar) e, como o SOM e' testado
 * primeiro no handle_click(), o clique no lado esquerdo do SOM (que e' onde o
 * "֍" esta' desenhado por cima) abria a caixa do som -- e o modal de
 * reinicio/desligar nunca abria. Agora o SOM fica a' ESQUERDA do "֍", sem
 * sobreposicao: cada icone tem a sua zona de clique.
 */
static void som_icon_box(int *x, int *y, int *width, int *height)
{
    char mode_text[32];
    int mode_width;
    int icon_x;
    int icon_y;
    int icon_size;

    snprintf(mode_text, sizeof(mode_text), "VBE %ux%u", screen_width,
        screen_height);
    mode_width = (int)strlen(mode_text) * 6;
    *width = 48;
    *height = 14;
    if (eternity_button_box(&icon_x, &icon_y, &icon_size)) {
        *x = icon_x - *width - 8;
        *y = 8;
    } else {
        *x = (int)screen_width - mode_width - 14 - *width - 10;
        *y = 8;
    }
    if (*x < 8)
        *x = 8;
}

static void som_icon_draw(void)
{
    int x;
    int y;
    int width;
    int height;
    uint32_t color;

    som_icon_box(&x, &y, &width, &height);
    if (som_ready)
        color = rgb(74, 222, 128);            /* verdadeiro: canal presente */
    else if (strncmp(som_status, "sem controlador", 15) == 0)
        color = rgb(148, 163, 184);           /* cinza: hardware nao suportado */
    else
        color = rgb(250, 204, 21);            /* amarelo: a procurar */
    fill_round_rect(x, y, width, height, 4, rgb(30, 41, 59));
    /* Altifalante sem imagens: caixa + duas barras de onda. */
    fill_rect(x + 6, y + 5, 3, 4, color);
    fill_rect(x + 9, y + 2, 2, 10, color);
    if (som_ready) {
        fill_rect(x + 12, y + 4, 1, 6, color);
        fill_rect(x + 14, y + 6, 1, 2, color);
    }
    draw_text_raw(x + 18, y + 4, "SOM", color, 1);
}

/* Clique no icone: a caixa diz o estado real e porque nao ha som. */
static void som_report(void)
{
    char text[SOM_TEXT_MAX];
    char detail[160];
    FILE *file;

    detail[0] = '\0';
    file = fopen(SOM_LOG_PATH, "r");
    if (file != NULL) {
        char line[96];

        if (fgets(line, sizeof(line), file) != NULL) {
            size_t length = strlen(line);

            while (length > 0 && (line[length - 1] == '\n' ||
                    line[length - 1] == '\r'))
                line[--length] = '\0';
            snprintf(detail, sizeof(detail), "\nlog: %s", line);
        }
        fclose(file);
    }
    snprintf(text, sizeof(text),
        "Controlador de som\n\n"
        "%s\n"
        "volume: [%s] %d%%%s\n\n"
        "estado: %s\n"
        "/dev/audio: %s\n"
        "/dev/mixer: %s%s\n\n"
        "Teclas nesta caixa: <- e -> mudam o volume (-5%% / +5%%), M liga e "
        "desliga o mudo, ENTER ou ESC fecham.\n\n"
        "O MINIX 3.3.0 so traz es1370, es1371 e sb16: nao existe driver "
        "HDAudio nesta versao do sistema. Num PC com HDA (Intel/Realtek, como "
        "o HP EliteDesk 705 G1) nao ha som possivel sem um driver novo.",
        som_muted ? "MUDO (o volume fica guardado)" : "som ligado",
        som_volume_bar(), som_volume, som_muted ? " (mudo)" : "",
        som_status,
        eolite_audio_present_cached() ? "presente" : "ausente",
        eolite_mixer_present_cached() ? "presente" : "ausente",
        detail);
    msx_box("Som", text);
}

/* ---------------- Auto-verificacao dos volumes de bloco ------------------ */
/*
 * Monta (SO LEITURA) cada volume de bloco encontrado e guarda uma linha por
 * volume. E a prova visivel, no ecra, de que as particoes do HD montam -- sem
 * precisar de abrir o Eolita e clicar (no QEMU de teste seria impossivel: a
 * entrada emulada nao entrega eventos).
 */
#define EOLITE_VERIFY_MAX 4
#define EOLITE_VERIFY_TEXT 96

static char eolite_verify[EOLITE_VERIFY_MAX][EOLITE_VERIFY_TEXT];
static int eolite_verify_count;

/*
 * Aplica o relatorio da sonda de instrumentacao (EOLITE_DIAG_PATH, escrito
 * pelo filho eolite_diag_child) ao que a pagina inicial mostra: as entradas
 * "vol|" dao a linha "VOLUMES:" (o mesmo texto da primeira implementacao) e as
 * "dev|" as linhas de detalhe "SONDA ...". O resumo ("sum|") e o recenseamento
 * de /dev ("censo|") juntam-se numa so linha.
 *
 * Aqui NAO se abre dispositivo nenhum: enquanto o filho nao acabar (ou se ele
 * nao escrever relatorio), nada muda e a linha do ecra diz que a sonda corre.
 */
static void eolite_verify_volumes(void)
{
    FILE *file;
    char line[EOLITE_DIAG_TEXT * 2];
    int count = 0;

    if (eolite_diag_state != EOLITE_DIAG_DONE &&
        eolite_diag_state != EOLITE_DIAG_PARTIAL)
        return;
    file = fopen(EOLITE_DIAG_PATH, "r");
    if (file == NULL)
        return;
    eolite_verify_count = 0;
    eolite_diag_line_count = 0;
    eolite_diag_summary[0] = '\0';
    eolite_diag_complete = 0;
    eolite_diag_mounted = 0;
    while (fgets(line, sizeof(line), file) != NULL) {
        size_t length = strcspn(line, "\r\n");

        line[length] = '\0';
        if (strncmp(line, "fim", 3) == 0) {
            eolite_diag_complete = 1;
            continue;
        }
        if (strncmp(line, "sum|", 4) == 0) {
            snprintf(eolite_diag_summary, sizeof(eolite_diag_summary), "%s",
                line + 4);
            continue;
        }
        if (strncmp(line, "censo|/dev pendrive:", 20) == 0) {
            /*
             * "censo|/dev pendrive: usb_disk2 usb_disk6" ou
             * "censo|/dev pendrive: nenhum no usb_disk*". Guarda-se em texto
             * (virgulas, como o painel mostra) para o ciclo principal nunca
             * precisar de percorrer /dev.
             */
            const char *names = line + 20;
            size_t used = 0;

            while (*names == ' ')
                names++;
            eolite_usb_census[0] = '\0';
            eolite_usb_census_ready = 1;
            if (strncmp(names, "nenhum", 6) != 0) {
                while (*names != '\0' &&
                       used + 1 < sizeof(eolite_usb_census)) {
                    if (used != 0)
                        eolite_usb_census[used++] = ',';
                    while (*names != '\0' && *names != ' ' &&
                           used + 1 < sizeof(eolite_usb_census))
                        eolite_usb_census[used++] = *names++;
                    while (*names == ' ')
                        names++;
                }
                eolite_usb_census[used] = '\0';
            }
            continue;
        }
        if (strncmp(line, "censo|audio:", 12) == 0) {
            const char *value = line + 12;
            const char *mixer = strstr(line, "mixer:");

            while (*value == ' ')
                value++;
            eolite_audio_census_ready = 1;
            eolite_audio_present = strncmp(value, "presente", 8) == 0;
            eolite_mixer_present = mixer != NULL &&
                strncmp(mixer + 6, " presente", 9) == 0;
            continue;
        }
        if (strncmp(line, "censo|", 6) == 0) {
            size_t used = strlen(eolite_diag_summary);

            if (used > 0 && used + 4 < sizeof(eolite_diag_summary))
                snprintf(eolite_diag_summary + used,
                    sizeof(eolite_diag_summary) - used, " | %s", line + 6);
            continue;
        }
        if (strncmp(line, "montam|", 7) == 0) {
            eolite_diag_mounted = atoi(line + 7);
            continue;
        }
        if (strncmp(line, "src|", 4) == 0) {
            /*
             * Fonte descoberta pelo filho (pendrive): "<rotulo>|<dispositivo>".
             * O pai so junta ao painel Goto -- nenhum dispositivo e aberto.
             */
            char *separator = strchr(line + 4, '|');

            if (separator != NULL) {
                *separator = '\0';
                eolite_add_source(line + 4, separator + 1,
                    EOLITE_BACKEND_FAT);
            }
            continue;
        }
        if (strncmp(line, "vol|", 4) == 0) {
            if (count < EOLITE_VERIFY_MAX) {
                snprintf(eolite_verify[count], EOLITE_VERIFY_TEXT, "%s",
                    line + 4);
                count++;
            }
            continue;
        }
        if (strncmp(line, "dev|", 4) == 0) {
            if (eolite_diag_line_count < EOLITE_DIAG_LINES) {
                snprintf(eolite_diag_lines[eolite_diag_line_count],
                    EOLITE_DIAG_TEXT, "%s", line + 4);
                eolite_diag_line_count++;
            }
            continue;
        }
    }
    fclose(file);
    /*
     * A ordem (as que MONTAM primeiro) vem do filho, tal como escreve as
     * linhas: o pai limita-se a copiar as EOLITE_VERIFY_MAX primeiras.
     */
    eolite_verify_count = count;
    if (!eolite_diag_complete)
        eolite_diag_state = EOLITE_DIAG_PARTIAL;
    if (eolite_diag_summary[0] != '\0')
        desktop_boot_log("Eolita: sonda %s", eolite_diag_summary);
}

/*
 * A linha "VOLUMES:" da pagina inicial: as tres primeiras entradas do
 * relatorio -- as que MONTAM, porque e por essa ordem que o filho as escreve.
 * Sem relatorio, diz que a sonda da instrumentacao esta a correr.
 */
static void eolite_verify_line(char *out, size_t capacity)
{
    int index;
    size_t used = 0;
    int running = eolite_diag_state == EOLITE_DIAG_IDLE ||
        eolite_diag_state == EOLITE_DIAG_RUNNING;

    out[0] = '\0';
    if (eolite_verify_count == 0) {
        if (!eolite_diag_autorun && !eolite_boot_scan_done) {
            /* Arranque: a sonda espera pela entrada E pelo fim da fase do rc
             * (disco/particoes/audio) -- ver eolite_boot_scan_poll. */
            snprintf(out, capacity, "VOLUMES: sonda espera a entrada e o "
                "disco do rc");
            return;
        }
        snprintf(out, capacity, "VOLUMES: %s", running ?
            "sonda FAT/NTFS a correr (processo filho)" :
            "nenhum volume montou (ver linha SONDA)");
        return;
    }
    for (index = 0; index < eolite_verify_count && index < 3; index++)
        used += snprintf(out + used, capacity - used, "%s%s",
            index > 0 ? " | " : "VOLUMES: ", eolite_verify[index]);
}

/*
 * Abre a janela do Eolita numa pasta do ramdisk (backend MINIX). Reutiliza a
 * janela do ambiente de trabalho, se ja existir, e traz-a para a frente.
 */
static int desktop_open_folder(const char *path)
{
    int slot;

    if (!desktop_window_ensure(&slot))
        return 0;
    windows[slot].eolite_source = 0;      /* 0 = RAM-disk (backend MINIX) */
    snprintf(windows[slot].eolite_dir, sizeof(windows[slot].eolite_dir), "%s",
        path);
    eolite_depth[slot] = 0;
    eolite_open_source(&windows[slot], slot);
    eolite_refresh(&windows[slot], slot);
    windows[slot].minimized = 0;
    raise_window(slot);
    dirty = 1;
    return 1;
}

/* ==================== Protetor de ecra "@j@" (2x RGB) ==================== */
/*
 * Arte replicante inspirada no HTML de referencia: grelha 14x28 de blocos
 * "@j@", gradiente diagonal animado (ciano -> azul -> magenta -> rosa ->
 * dourado). Desenhada a scale 2: 36 px por bloco, 1008 px para 28 colunas,
 * o que cabe num ecra de 1024. Cada bloco e texto, pelo que nao ha imagem
 * nenhuma a carregar do disco.
 */
static const char * const screensaver_grid[SCREENSAVER_ROWS] = {
    "0011111100000000000011111100",
    "0111111110000110000111111110",
    "1100000011000110001100000011",
    "1100000011000000001100000011",
    "1100111111000110001100111111",
    "1101111111000110001101111111",
    "1101100011000110001101100011",
    "1101100011000110001101100011",
    "1101111111000110001101111111",
    "1100111111000110001100111111",
    "0110000000000110000110000000",
    "0011111110000110000011111110",
    "0000000000011110000000000000",
    "0000000000011100000000000000"
};

static uint32_t screensaver_color(int column, int row, unsigned int phase)
{
    static const int stops[5][3] = {
        {   0, 245, 255 },   /* ciano neon */
        {  80, 140, 255 },   /* azul eletrico */
        { 210,  60, 255 },   /* magenta neon */
        { 255, 110, 170 },   /* rosa vibrante */
        { 255, 210,  80 }    /* dourado */
    };
    long t;
    long scaled;
    int index;
    int fraction;

    t = (long)column * 750 / (SCREENSAVER_COLUMNS - 1) +
        (long)row * 250 / (SCREENSAVER_ROWS - 1) + (long)phase;
    t %= SCREENSAVER_PHASE_MAX;
    if (t < 0)
        t += SCREENSAVER_PHASE_MAX;
    scaled = t * 4;
    index = (int)(scaled / SCREENSAVER_PHASE_MAX);
    fraction = (int)(scaled % SCREENSAVER_PHASE_MAX);
    if (index > 3) {
        index = 3;
        fraction = SCREENSAVER_PHASE_MAX - 1;
    }
    return rgb(
        (stops[index][0] * (SCREENSAVER_PHASE_MAX - fraction) +
         stops[index + 1][0] * fraction) / SCREENSAVER_PHASE_MAX,
        (stops[index][1] * (SCREENSAVER_PHASE_MAX - fraction) +
         stops[index + 1][1] * fraction) / SCREENSAVER_PHASE_MAX,
        (stops[index][2] * (SCREENSAVER_PHASE_MAX - fraction) +
         stops[index + 1][2] * fraction) / SCREENSAVER_PHASE_MAX);
}

/* Qualquer evento de entrada tira o protetor e recomeca a contagem. */
static void screensaver_reset(void)
{
    screensaver_idle_ticks = 0;
    if (screensaver_on) {
        screensaver_on = 0;
        dirty = 1;
        desktop_boot_log("protetor de ecra desligado por atividade do "
            "utilizador");
    }
}

static void screensaver_draw(void)
{
    int row;
    int column;
    const int scale = 2;
    const int cell_width = 6 * 3 * scale;    /* "@j@" = 3 caracteres */
    const int cell_height = 9 * scale;
    int origin_x =
        ((int)screen_width - SCREENSAVER_COLUMNS * cell_width) / 2;
    int origin_y =
        ((int)screen_height - SCREENSAVER_ROWS * cell_height) / 2;

    if (origin_x < 0)
        origin_x = 0;
    if (origin_y < 30)
        origin_y = 30;
    fill_rect(0, 0, (int)screen_width, (int)screen_height, rgb(7, 9, 15));
    for (row = 0; row < SCREENSAVER_ROWS; row++) {
        for (column = 0; column < SCREENSAVER_COLUMNS; column++) {
            if (screensaver_grid[row][column] != '1')
                continue;
            draw_text_raw(origin_x + column * cell_width,
                origin_y + row * cell_height, "@j@",
                screensaver_color(column, row, screensaver_phase), scale);
        }
    }
    draw_text_raw(origin_x, origin_y + SCREENSAVER_ROWS * cell_height + 10,
        "GiroTron - protetor de ecra (@j@). Teclado ou rato para voltar.",
        rgb(107, 130, 166), 1);
}

/*
 * 2026-12-18: estado dos indicadores USB/NET da barra de tarefas. Eram dois
 * `access()` ao /var/run dentro do draw_desktop() -- IPC ao VFS no desenho, a
 * mesma armadilha que prendia os frames quando o VFS esta' ocupado. O ciclo
 * atualiza estes bits na seccao "usb" (refresh_started_indicators), antes de
 * desenhar.
 */
static int usbd_started_seen;
static int inet_started_seen;
/*
 * 2026-12-21: estado do icone NET. Antes havia so' dois tons (cinza e amarelo,
 * este ultimo so' pelo `/var/run/girotron-inet.started`), pelo que o icone
 * NUNCA ficava verde mesmo com a rede pronta -- era a queixa do operador
 * ("o icone no topo so' amarelo nunca chega a ficar verde"). Agora o icone
 * segue o que o /etc/girotron-netinit publica em /var/run/girotron-net.status:
 *   0 = cinza    -- desligada (sem estado ou "DESATIVADA")
 *   1 = amarelo  -- a ligar ("A-LIGAR", ou CONFIGURADO sem prova de internet)
 *   2 = verde    -- pronta ("CONFIGURADO ... internet=internet")
 *   3 = vermelho -- falhou (SEM-*, DRIVER-FALHOU, INET-FALHOU, PCI-*, CONFIG-*)
 */
static int net_indicator;
static time_t net_indicator_checked;
/*
 * GT-S57 (2026-12-25): o operador via o "USB" do topo a PISCAR amarelo/cinza
 * depois de `rede`/`inet`.  Amarelo = marcador visto; cinza = nao visto.  O
 * `access()` ao /var/run/girotron-usbd.started era feito em TODAS as
 * iteracoes do ciclo (20 Hz) e, com o VFS ocupado pelo netinit (service
 * up/down, o `hostaddr` preso 20 s por candidato, os registos), um `stat`
 * falhado (na sonda S50 o VFS do HP chegou a responder EINVAL) punha o
 * indicador em cinza durante um frame e amarelo no seguinte.
 *
 * O /var/run/girotron-usbd.started e' criado UMA vez pelo rc.local e nunca
 * removido: passa a ser PEGAJOSO (depois de visto fica amarelo ate' ao fim da
 * sessao) e lido no maximo uma vez por segundo.  O
 * /var/run/girotron-inet.started e' removido pelo netinit quando derruba o
 * inet, por isso nao e' pegajoso -- mas tambem so' se le uma vez por segundo e
 * precisa de duas falhas seguidas para voltar a 0 (nao pisca).
 */
static time_t started_checked;
static int inet_started_misses;

static int net_status_classify(const char *status)
{
    if (status[0] == '\0')
        return 0;
    /* O desktop publica "desativado (a pedido: ...)" (minusculas) no arranque;
     * o netinit escreve "DESATIVADA". */
    if (strncasecmp(status, "desativad", 9) == 0)
        return 0;
    if (strncmp(status, "A-LIGAR", 7) == 0)
        return 1;
    if (strncmp(status, "CONFIGURADO", 11) == 0)
        return strstr(status, "internet=internet") != NULL ? 2 : 1;
    if (strncmp(status, "SEM-", 4) == 0 ||
        strncmp(status, "DRIVER-", 7) == 0 ||
        strncmp(status, "INET-", 5) == 0 ||
        strncmp(status, "PCI-", 4) == 0 ||
        strncmp(status, "CONFIG-", 7) == 0)
        return 3;
    return 1;
}

static void refresh_started_indicators(void)
{
    time_t now = time(NULL);

    /* GT-S57: marcadores de /var/run no maximo uma vez por segundo, com o USB
     * pegajoso (ver o comentario das variaveis). */
    if (started_checked == 0 || now != started_checked) {
        started_checked = now;
        if (!usbd_started_seen)
            usbd_started_seen =
                access("/var/run/girotron-usbd.started", F_OK) == 0;
        if (access("/var/run/girotron-inet.started", F_OK) == 0) {
            inet_started_seen = 1;
            inet_started_misses = 0;
        } else if (inet_started_seen && ++inet_started_misses >= 2) {
            inet_started_seen = 0;
            inet_started_misses = 0;
        }
    }
    /*
     * O estado da rede le-se no maximo uma vez por segundo (e de 3 em 3 s
     * quando ja' esta' pronta ou falhada): um open/read ao VFS em cada
     * iteracao de 50 ms e' o IPC que a regra R3 manda evitar no ciclo.
     */
    if (net_indicator_checked == 0 ||
            (net_indicator <= 1 && now - net_indicator_checked >= 1) ||
            (net_indicator >= 2 && now - net_indicator_checked >= 3)) {
        char status[96];

        read_status_component("/var/run/girotron-net.status", status,
            sizeof(status));
        net_indicator = net_status_classify(status);
        if (net_indicator == 0 && inet_started_seen)
            net_indicator = 1;   /* inet iniciado mas sem estado publicado */
        net_indicator_checked = now;
    }
}

static void draw_desktop(void)
{
    int i;
    int dock_width;
    int dock_x;
    int dock_y;
    int status_y = (int)screen_height - 108;
    int shown = dock_letter_count - dock_letter_page;
    int menu_x;
    int menu_y;
    int menu_width;
    int menu_height;
    char input_status_line[256];
    char service_status_line[192];

    /* Protetor de ecra ativo: o ecra e so a arte "@j@" -- nem janelas nem
     * barra enquanto o utilizador nao tocar no teclado ou no rato. */
    if (screensaver_on) {
        screensaver_draw();
        return;
    }
    /*
     * O refresh do log do usb_hid (stat + leitura) saiu daqui: e' IPC ao VFS
     * dentro do desenho. O ciclo chama-o na seccao "usb", antes de desenhar
     * (ver o laco principal).
     */
    if (shown < 0)
        shown = 0;
    if (shown > DOCK_VISIBLE_LETTERS)
        shown = DOCK_VISIBLE_LETTERS;
    dock_geometry(&dock_x, &dock_y, &dock_width);

    /* Fundo: imagem fixada no Eolita (esticada a todo o ecra) ou a cor lisa. */
    if (wallpaper_active && wallpaper_pixels != NULL)
        wallpaper_draw();
    else
        fill_rect(0, 0, (int)screen_width, (int)screen_height,
            rgb(219, 234, 254));
    /* Icones do ambiente de trabalho: ficam por baixo das janelas. */
    draw_desktop_icons();
    fill_rect(0, 0, (int)screen_width, 30, rgb(15, 23, 42));
    /* Barra de tarefas: o relogio ocupa o lugar do antigo titulo "GIROTRON" e o
     * canto direito fica com o modo de video (assim nao ha titulo repetido). */
    taskbar_clock_tick();
    draw_text(14, 10, taskbar_clock[0] != '\0' ? taskbar_clock : "GIROTRON",
        rgb(226, 232, 240), 1);
    /*
     * O contador de teclas saiu da barra: era ruido em cima do relogio e nao
     * ajudava. O numero continua a contar e continua publicado no registo de
     * arranque e na sonda ("TECLADO:N"), apenas deixou de ser desenhado.
     * Em vez dele fica o icone "֍" ao lado da resolucao: e o atalho do modal
     * que reinicia ou desliga o sistema.
     */
    {
        char mode_text[32];
        int mode_width;
        int box_x;
        int box_y;
        int box_size;

        snprintf(mode_text, sizeof(mode_text), "VBE %ux%u", screen_width,
            screen_height);
        mode_width = (int)strlen(mode_text) * 6;
        if (mode_width + 20 < (int)screen_width) {
            int vx;
            int vy;
            int vw;
            int vh;

            /* O modo de video na barra e' o botao da configuracao do
             * monitor (janela do clique): fundo redondo como o SOM. */
            video_mode_box(&vx, &vy, &vw, &vh);
            fill_round_rect(vx, vy, vw, vh, 4,
                video_modal_active ? rgb(37, 99, 235) : rgb(30, 41, 59));
            draw_text((int)screen_width - mode_width - 14, 10, mode_text,
                video_modal_active ? rgb(255, 255, 255) : rgb(203, 213, 225),
                1);
        }
        /* Icone de som ao lado da resolucao (estado real do controlador). */
        som_icon_draw();
        if (eternity_button_box(&box_x, &box_y, &box_size)) {
            fill_round_rect(box_x, box_y, box_size, box_size, 5,
                rgb(30, 41, 59));
            draw_eternity_icon(box_x + box_size / 2, box_y + box_size / 2, 8,
                rgb(226, 232, 240), rgb(30, 41, 59));
            /* Live device indicators, not claims about native GPU/audio. */
            if (box_x > 360) {
                draw_text(box_x - 148, 10, "K", keyboard_fd >= 0 ?
                    rgb(74, 222, 128) : rgb(248, 113, 113), 1);
                draw_text(box_x - 128, 10, "M", mouse_fd >= 0 ?
                    rgb(74, 222, 128) : rgb(248, 113, 113), 1);
                draw_text(box_x - 108, 10, "USB",
                    usbd_started_seen ?
                    rgb(250, 204, 21) : rgb(148, 163, 184), 1);
                draw_text(box_x - 76, 10, "NET",
                    net_indicator == 2 ? rgb(74, 222, 128) :
                    net_indicator == 3 ? rgb(248, 113, 113) :
                    net_indicator == 1 ? rgb(250, 204, 21) :
                    rgb(148, 163, 184), 1);
            }
        }
    }

    for (i = 0; i < z_count; i++)
        draw_window(z_order[i]);

    /* Barra de status acima do dock OCULTA a pedido do utilizador: a sonda.md
     * substitui-a (nao se desenha o fundo branco nem as linhas de estado). */
    (void)status_y;
    if (mouse_fd >= 0) {
        snprintf(input_status_line, sizeof(input_status_line),
            "K PCKBD:%llu USB_HID:%llu OTHER:%llu | "
            "M PCKBD:%llu USB_HID:%llu OTHER:%llu | "
            "USB reports K/M:%u/%u | T50:%lu F:%d E:%lu",
            pckbd_keyboard_event_count, usb_hid_keyboard_event_count,
            other_keyboard_event_count, pckbd_mouse_event_count,
            usb_hid_mouse_event_count, other_mouse_event_count,
            usb_hid_keyboard_report_count, usb_hid_mouse_report_count,
            desktop_idle_ticks, desktop_frames,
            desktop_empty_readiness_count);
    } else if (mouse_open_error != 0) {
        snprintf(input_status_line, sizeof(input_status_line),
            "K PCKBD:%llu USB_HID:%llu OTHER:%llu | "
            "M PCKBD:%llu USB_HID:%llu OTHER:%llu ERR:%d | "
            "USB reports K/M:%u/%u | T50:%lu F:%d E:%lu",
            pckbd_keyboard_event_count, usb_hid_keyboard_event_count,
            other_keyboard_event_count, pckbd_mouse_event_count,
            usb_hid_mouse_event_count, other_mouse_event_count,
            mouse_open_error, usb_hid_keyboard_report_count,
            usb_hid_mouse_report_count, desktop_idle_ticks, desktop_frames,
            desktop_empty_readiness_count);
    } else {
        snprintf(input_status_line, sizeof(input_status_line),
            "K PCKBD:%llu USB_HID:%llu OTHER:%llu | "
            "M PCKBD:%llu USB_HID:%llu OTHER:%llu WAITING | "
            "USB reports K/M:%u/%u | T50:%lu F:%d E:%lu",
            pckbd_keyboard_event_count, usb_hid_keyboard_event_count,
            other_keyboard_event_count, pckbd_mouse_event_count,
            usb_hid_mouse_event_count, other_mouse_event_count,
            usb_hid_keyboard_report_count, usb_hid_mouse_report_count,
            desktop_idle_ticks, desktop_frames,
            desktop_empty_readiness_count);
    }
    (void)input_status_line;   /* barra de estado oculta */
    (void)service_status_line;   /* PCI|AT_WINI|HDC|DISCO oculto (sonda.md) */

    fill_round_rect(dock_x, dock_y, dock_width, DOCK_BAR_HEIGHT,
        DOCK_RADIUS + 4, rgb(248, 250, 252));
    fill_rect(dock_x + DOCK_RADIUS + 4, dock_y,
        dock_width - 2 * (DOCK_RADIUS + 4), 1, rgb(203, 213, 225));
    /* Setas "<" e ">" nas laterais: deslocam a faixa de letras visiveis. */
    {
        int arrow_y = dock_y + 12;
        int back_ok = dock_letter_page > 0;
        int forward_ok = dock_letter_page + DOCK_VISIBLE_LETTERS <
            dock_letter_count;

        fill_round_rect(dock_x + 6, arrow_y, DOCK_ARROW_WIDTH - 8, 32,
            DOCK_RADIUS, back_ok ? rgb(37, 99, 235) : rgb(226, 232, 240));
        draw_text(dock_x + 13, arrow_y + 12, "<",
            back_ok ? rgb(255, 255, 255) : rgb(148, 163, 184), 1);
        fill_round_rect(dock_x + dock_width - DOCK_ARROW_WIDTH + 2, arrow_y,
            DOCK_ARROW_WIDTH - 8, 32, DOCK_RADIUS,
            forward_ok ? rgb(37, 99, 235) : rgb(226, 232, 240));
        draw_text(dock_x + dock_width - DOCK_ARROW_WIDTH + 9, arrow_y + 12,
            ">", forward_ok ? rgb(255, 255, 255) : rgb(148, 163, 184), 1);
    }
    /* Um botao por letra existente no catalogo, na ordem de uso. */
    for (i = 0; i < shown; i++) {
        int letter_index = dock_letter_page + i;
        char letter = dock_letters[letter_index];
        char label[2];
        int icon_x = dock_letter_x(i);
        int icon_y = dock_y + 5;
        int focused = letter_index == dock_focus_index;
        int opened = 0;
        int k;

        for (k = 0; k < APP_KIND_COUNT; k++) {
            int slot;

            if (app_catalog[k].letter != letter)
                continue;
            slot = app_slot(app_catalog[k].kind);
            if (slot >= 0 && !windows[slot].minimized)
                opened = 1;
        }
        if (focused) {
            fill_round_rect(icon_x - 3, icon_y - 3, 50, 48, DOCK_RADIUS + 3,
                rgb(15, 23, 42));
            fill_round_rect(icon_x - 1, icon_y - 1, 46, 44, DOCK_RADIUS + 2,
                rgb(255, 255, 255));
        }
        if (opened)
            fill_round_rect(icon_x + 20, dock_y + 49, 4, 3, 1,
                rgb(37, 99, 235));
        fill_round_rect(icon_x, icon_y, 44, 42, DOCK_RADIUS,
            dock_letter_color(letter));
        label[0] = letter;
        label[1] = '\0';
        draw_text(icon_x + 13, icon_y + 12, label, rgb(255, 255, 255), 2);
    }
    /*
     * Submenu da letra escolhida: abre PARA CIMA a partir do botao, com uma
     * linha por programa dessa inicial, ordenada por uso, e cada linha e
     * clicavel para abrir o programa.
     */
    if (dock_menu_box(&menu_x, &menu_y, &menu_width, &menu_height)) {
        int rows = dock_letter_rows(dock_menu_symbol);
        int row;

        fill_round_rect(menu_x - 3, menu_y - 3, menu_width + 6,
            menu_height + 6, WINDOW_RADIUS + 2, rgb(15, 23, 42));
        fill_round_rect(menu_x, menu_y, menu_width, menu_height,
            WINDOW_RADIUS, rgb(255, 255, 255));
        {
            char heading[24];

            snprintf(heading, sizeof(heading), "LETRA %c (%d)",
                dock_menu_symbol, rows);
            draw_text(menu_x + 14, menu_y + 9, heading, rgb(15, 23, 42), 1);
            draw_text(menu_x + menu_width - 70, menu_y + 9, "USOS",
                rgb(100, 116, 139), 1);
        }
        for (row = 0; row < rows; row++) {
            int kind = dock_menu_kind(dock_menu_symbol, row);
            int row_y = menu_y + 26 + row * DOCK_MENU_ROW_HEIGHT;
            int selected = row == dock_menu_index;
            char uses[24];

            if (kind < 0)
                continue;
            if (selected)
                fill_round_rect(menu_x + 6, row_y, menu_width - 12,
                    DOCK_MENU_ROW_HEIGHT - 3, 6, rgb(37, 99, 235));
            draw_text(menu_x + 16, row_y + 8,
                app_title((enum app_kind)kind),
                selected ? rgb(255, 255, 255) : rgb(15, 23, 42), 1);
            snprintf(uses, sizeof(uses), "%u", dock_use[kind]);
            draw_text(menu_x + menu_width - 30, row_y + 8, uses,
                selected ? rgb(255, 255, 255) : rgb(100, 116, 139), 1);
        }
        draw_text(menu_x + 14, menu_y + menu_height - 15,
            "ENTER ABRE - ESC FECHA", rgb(100, 116, 139), 1);
    }
    if (file_drag_slot >= 0 && file_drag_moved)
        draw_text(cursor_x + 12, cursor_y + 12, "COPIAR +",
            rgb(37, 99, 235), 1);
    draw_msg_bubble();
    draw_video_modal();
    draw_restart_modal();
    draw_drivers_modal();
    draw_netcfg_modal();
    /* A caixa MSX fica sempre por cima das janelas: e modal. */
    draw_msx_box();
    /* (2026-12-21) Sem ecra de bloqueio: a senha e' pedida no monitor de
     * arranque (girotron_pass_gate em boot2.c). */
    /*
     * O CURSOR E O ULTIMO (2026-12-02). E a unica coisa que tem de estar sempre
     * por cima de tudo -- janelas, baloes e qualquer modal. Desenhado antes dos
     * modais, eles passavam-lhe por cima e o rato "desaparecia" enquanto havia
     * uma caixa aberta. Nao mexe no arranque: e so ordem de desenho.
     */
    draw_cursor();
}

/* Quantos blocos de linhas o ultimo flush_framebuffer() escreveu (rasto). */
static int flush_last_blocks;

/*
 * Envia ao /dev/fb0 um bloco de linhas ja' convertido em framebuffer_output.
 * E' a parte de escrita do flush diferencial abaixo.
 */
static int write_framebuffer_rows(uint32_t first, uint32_t count)
{
    size_t offset = (size_t)first * framebuffer_line_length;
    size_t total = (size_t)count * framebuffer_line_length;
    size_t written = 0;

    if (lseek(framebuffer_fd, (off_t)offset, SEEK_SET) < 0)
        return -1;
    while (written < total) {
        ssize_t result = write(framebuffer_fd,
            framebuffer_output + offset + written, total - written);
        if (result < 0 && errno == EINTR)
            continue;
        if (result <= 0) {
            if (result == 0)
                errno = EIO;
            return -1;
        }
        written += (size_t)result;
    }
    return 0;
}

/*
 * FLUSH DIFERENCIAL (2026-12-18). O vigia do ciclo mediu cada
 * flush_framebuffer() em ~2,5 s de media (ate' 58 s no pior caso) em TCG: o
 * write() levava os 3 MiB do ecra inteiro ao /dev/fb0 em cada frame, e como o
 * ciclo so' ganha um frame por segundo para o relogio da barra, ficava quase
 * todo dentro do write -- era esta a lentidao e o atraso das teclas.
 * Agora compara-se cada linha com a que foi enviada da ultima vez
 * (framebuffer_output guarda o ultimo ecra enviado) e so' se escrevem as
 * linhas que MUDARAM -- no caso tipico (so' o relogio) sao 30 linhas em vez
 * de 768. O ecra enviado fica identico: as linhas iguais ja' la' estao.
 */
static int flush_framebuffer(void)
{
    static uint16_t converted[4096];
    uint32_t row;
    uint32_t block_first = 0;
    int block_open = 0;
    int blocks = 0;

    for (row = 0; row < screen_height; row++) {
        const uint32_t *source = (const uint32_t *)
            ((const uint8_t *)pixels + (size_t)row * stride);
        uint8_t *destination = framebuffer_output +
            (size_t)row * framebuffer_line_length;
        int changed;

        if (framebuffer_bits_per_pixel == 32) {
            size_t bytes = (size_t)screen_width * sizeof(*source);

            changed = memcmp(destination, source, bytes) != 0;
            if (changed)
                memcpy(destination, source, bytes);
        } else {
            /* 16 bpp (RGB565): converte para a linha temporaria, compara e
             * so' copia para o buffer de saida se a linha mudou. */
            uint16_t *rgb565 = (uint16_t *)destination;
            uint32_t column;

            if (screen_width > sizeof(converted) / sizeof(converted[0]))
                return -1;
            for (column = 0; column < screen_width; column++) {
                uint32_t color = source[column];

                converted[column] = (uint16_t)(
                    (((color >> 19) & 0x1f) << 11) |
                    (((color >> 10) & 0x3f) << 5) |
                    ((color >> 3) & 0x1f));
            }
            changed = memcmp(rgb565, converted,
                (size_t)screen_width * sizeof(uint16_t)) != 0;
            if (changed)
                memcpy(rgb565, converted,
                    (size_t)screen_width * sizeof(uint16_t));
        }
        if (changed) {
            if (!block_open) {
                block_first = row;
                block_open = 1;
            }
        } else if (block_open) {
            blocks++;
            if (write_framebuffer_rows(block_first, row - block_first) != 0)
                return -1;
            block_open = 0;
        }
    }
    if (block_open) {
        blocks++;
        if (write_framebuffer_rows(block_first, screen_height - block_first) != 0)
            return -1;
    }
    flush_last_blocks = blocks;
    return 0;
}

/*
 * Registo do arranque: o mesmo ficheiro que o rc escreve e que a sonda le.
 * O desktop precisa de deixar rasto quando a entrada falha -- sem rato a
 * janela abre mas nao se pode clicar, e isso nao pode ficar invisivel. So
 * acrescenta linhas e nunca cria o ficheiro (o dono e o rc).
 */
static void desktop_boot_log(const char *format, ...)
{
    char stamp[32];
    struct tm *local_now;
    time_t now = time(NULL);
    va_list args;
    FILE *log;

    log = fopen("/var/run/girotron-boot.log", "a");
    if (log == NULL)
        return;
    local_now = localtime(&now);
    if (local_now != NULL &&
            strftime(stamp, sizeof(stamp), "%Y-%m-%dT%H:%M:%S", local_now) > 0)
        fprintf(log, "%s ", stamp);
    fputs("GiroTron Desktop: ", log);
    va_start(args, format);
    vfprintf(log, format, args);
    va_end(args);
    fputc('\n', log);
    fclose(log);
}

enum startup_log_filter {
    STARTUP_LOG_FILTER_ALL,
    STARTUP_LOG_FILTER_USB,
    STARTUP_LOG_FILTER_INPUT
};

static int startup_log_line_matches(const char *line, int filter)
{
    if (filter == STARTUP_LOG_FILTER_ALL)
        return 1;
    if (filter == STARTUP_LOG_FILTER_USB) {
        if (strstr(line, "worker alive") != NULL ||
                strstr(line, "worker sleep") != NULL ||
                strstr(line, "worker woke") != NULL)
            return 0;
        return strstr(line, "USBD") != NULL ||
            strstr(line, "HCD") != NULL ||
            strstr(line, "USB") != NULL ||
            strstr(line, "xHCI") != NULL ||
            strstr(line, "OHCI") != NULL ||
            strstr(line, "EHCI") != NULL ||
            strstr(line, "UHCI") != NULL;
    }
    return strstr(line, "INPUT") != NULL ||
        strstr(line, "input_init") != NULL ||
        strstr(line, "ds_subscribe") != NULL ||
        strstr(line, "chardriver_announce") != NULL ||
        strstr(line, "TTY_INPUT_UP") != NULL ||
        strstr(line, "keyboard") != NULL ||
        strstr(line, "mouse") != NULL;
}

static void append_startup_diagnostic(
    char lines[STARTUP_LOG_LINES][STARTUP_LOG_LINE_LENGTH],
    int *count, const char *label, const char *text)
{
    if (*count >= STARTUP_LOG_LINES)
        return;
    snprintf(lines[*count], STARTUP_LOG_LINE_LENGTH, "%s> %s", label, text);
    (*count)++;
}

static void read_startup_log_source(
    const char *path, const char *label, int filter, int max_lines,
    const char *empty_text,
    char lines[STARTUP_LOG_LINES][STARTUP_LOG_LINE_LENGTH], int *count)
{
    FILE *log;
    char source[256];
    char selected[STARTUP_LOG_LINES][STARTUP_LOG_LINE_LENGTH];
    long file_length;
    long start;
    int close_error;
    int read_error = 0;
    int i;
    int selected_count = 0;

    log = fopen(path, "r");
    if (log == NULL) {
        snprintf(source, sizeof(source), "log ausente (errno %d)",
            errno != 0 ? errno : EIO);
        append_startup_diagnostic(lines, count, label, source);
        return;
    }
    if (fseek(log, 0, SEEK_END) != 0 ||
            (file_length = ftell(log)) < 0) {
        int error = errno != 0 ? errno : EIO;
        (void)fclose(log);
        snprintf(source, sizeof(source), "seek falhou (errno %d)", error);
        append_startup_diagnostic(lines, count, label, source);
        return;
    }
    start = file_length > STARTUP_LOG_SCAN_BYTES ?
        file_length - STARTUP_LOG_SCAN_BYTES : 0;
    if (fseek(log, start, SEEK_SET) != 0) {
        int error = errno != 0 ? errno : EIO;
        (void)fclose(log);
        snprintf(source, sizeof(source), "seek falhou (errno %d)", error);
        append_startup_diagnostic(lines, count, label, source);
        return;
    }
    if (start > 0)
        (void)fgets(source, sizeof(source), log);
    while (fgets(source, sizeof(source), log) != NULL) {
        size_t length = strcspn(source, "\r\n");
        int index;

        source[length] = '\0';
        if (!startup_log_line_matches(source, filter))
            continue;
        if (selected_count < max_lines) {
            index = selected_count++;
        } else {
            memmove(selected, selected + 1,
                (max_lines - 1) * sizeof(selected[0]));
            index = max_lines - 1;
        }
        snprintf(selected[index], STARTUP_LOG_LINE_LENGTH, "%s", source);
    }
    if (ferror(log)) {
        read_error = errno != 0 ? errno : EIO;
        fprintf(stderr, "GiroTron Desktop: erro lendo %s: %s\n",
            path, strerror(read_error));
    }
    if (fclose(log) != 0) {
        close_error = errno != 0 ? errno : EIO;
        if (read_error == 0)
            read_error = close_error;
        fprintf(stderr, "GiroTron Desktop: erro fechando %s: %s\n",
            path, strerror(close_error));
    }
    if (read_error != 0) {
        snprintf(source, sizeof(source), "leitura falhou (errno %d)",
            read_error);
        append_startup_diagnostic(lines, count, label, source);
        return;
    }
    if (selected_count == 0) {
        append_startup_diagnostic(lines, count, label, empty_text);
        return;
    }
    for (i = 0; i < selected_count; i++)
        append_startup_diagnostic(lines, count, label, selected[i]);
}

static int read_startup_diagnostics(
    char lines[STARTUP_LOG_LINES][STARTUP_LOG_LINE_LENGTH])
{
    static char cached_lines[STARTUP_LOG_LINES]
        [STARTUP_LOG_LINE_LENGTH];
    static int cached_count = -1;
    static time_t cached_at = (time_t)-1;
    int count = 0;
    time_t now = time(NULL);

    if (cached_count >= 0 && now != (time_t)-1 && now == cached_at) {
        memcpy(lines, cached_lines, cached_count * sizeof(lines[0]));
        return cached_count;
    }

    read_startup_log_source("/var/run/girotron-boot.log", "BOOT",
        STARTUP_LOG_FILTER_ALL, 3, "sem linhas de boot",
        lines, &count);
    read_startup_log_source("/var/run/girotron-hdc.log", "USB/HCD",
        STARTUP_LOG_FILTER_USB, 2, "sem linhas USBD/HCD",
        lines, &count);
    read_startup_log_source("/var/run/girotron-input.log", "INPUT_TRACE",
        STARTUP_LOG_FILTER_INPUT, 2, "sem marcadores de input",
        lines, &count);
    read_startup_log_source("/var/run/girotron-input.log", "INPUT_LOG",
        STARTUP_LOG_FILTER_ALL, 2, "log input vazio",
        lines, &count);
    read_startup_log_source("/var/run/girotron-input-service.log",
        "INPUT_SERVICE", STARTUP_LOG_FILTER_ALL, 2,
        "sem saida do servico input", lines, &count);
    read_startup_log_source("/var/run/girotron-pckbd-service.log",
        "PCKBD_SERVICE", STARTUP_LOG_FILTER_ALL, 2,
        "sem saida do servico pckbd", lines, &count);
    read_startup_log_source("/var/run/girotron-rc-errors.log", "RC_ERROR",
        STARTUP_LOG_FILTER_ALL, 2, "sem erros registrados",
        lines, &count);
    if (count > 0)
        memcpy(cached_lines, lines, count * sizeof(lines[0]));
    cached_count = count;
    cached_at = now;
    return count;
}

static int open_input_devices(void)
{
    keyboard_fd = open("/dev/kbdmux", O_RDONLY | O_NONBLOCK);
    if (keyboard_fd < 0) {
        keyboard_open_error = errno;
        /*
         * PRINCIPIO DA INTERFACE: o teclado e o rato sao importantes
         * para a navegacao, mas NUNCA bloqueiam a interface.
         *
         * Antes, sem /dev/kbdmux o desktop nao abria: o
         * wait_for_desktop_devices() repetia a tentativa 300x (300 s)
         * com sleep(1) e depois desistia -- a interface ficava preta e
         * o sistema parecia travado. O pior caso e exactamente quando
         * o usbd toma as portas ao BIOS: a emulacao PS/2 morre e o
         * kbdmux/mousemux podem nao abrir durante o arranque. O
         * desktop tem de aparecer na mesma e voltar a tentar a entrada
         * mais tarde (try_reopen_input_devices()), sem reiniciar.
         */
        fprintf(stderr, "GiroTron Desktop: open /dev/kbdmux falhou "
            "(errno %d: %s); a interface abre na mesma, sem teclado\n",
            keyboard_open_error, strerror(keyboard_open_error));
        desktop_boot_log("entrada ausente: /dev/kbdmux indisponivel "
            "(errno %d: %s); interface a arrancar sem entrada; volta a "
            "tentar no ciclo", keyboard_open_error,
            strerror(keyboard_open_error));
        keyboard_fd = -1;
    } else {
        keyboard_open_error = 0;
        fprintf(stderr, "GiroTron Desktop: /dev/kbdmux aberto (fd %d; "
            "stdin_tty=%s)\n", keyboard_fd,
            isatty(STDIN_FILENO) ? "sim" : "nao");
    }

    mouse_fd = open("/dev/mousemux", O_RDONLY | O_NONBLOCK);
    if (mouse_fd < 0) {
        mouse_open_error = errno;
        /*
         * FALLBACK (2026-11-27): o rato deixou de ser obrigatorio. Antes,
         * sem /dev/mousemux o desktop nao abria de todo -- e no PC real
         * isso significava ficar SEM interface nenhuma. Agora abre na
         * mesma, so com teclado (o ciclo de entrada ja trata de
         * mouse_fd < 0), avisa no registo e volta a tentar abrir o rato
         * mais tarde, sem nunca deixar o utilizador sem interface.
         */
        fprintf(stderr, "GiroTron Desktop: open /dev/mousemux falhou "
            "(errno %d: %s); a interface abre na mesma, so com teclado\n",
            mouse_open_error, strerror(mouse_open_error));
        desktop_boot_log("entrada parcial: /dev/mousemux indisponivel "
            "(errno %d: %s); interface a arrancar so com teclado",
            mouse_open_error, strerror(mouse_open_error));
        mouse_fd = -1;
    } else {
        mouse_open_error = 0;
        fprintf(stderr, "GiroTron Desktop: /dev/mousemux aberto (fd %d)\n",
            mouse_fd);
    }

    if (keyboard_fd < 0 || mouse_fd < 0) {
        input_failed = 1;
        input_retry_last = time(NULL);
        return 0;
    }

    input_failed = 0;
    desktop_boot_log("entrada completa: /dev/kbdmux e /dev/mousemux abertos");
    return 0;
}

static void close_input_devices(void)
{
    if (keyboard_fd >= 0)
        close(keyboard_fd);
    if (mouse_fd >= 0)
        close(mouse_fd);
    keyboard_fd = -1;
    mouse_fd = -1;
}

static void close_framebuffer(void)
{
    if (framebuffer_fd >= 0)
        close(framebuffer_fd);
    framebuffer_fd = -1;
    free(pixels);
    pixels = NULL;
    free(framebuffer_output);
    framebuffer_output = NULL;
    framebuffer_bytes = 0;
}

static void read_status_component(const char *path, char *value,
                                  size_t capacity)
{
    int fd;
    ssize_t bytes;
    size_t i;

    if (capacity == 0)
        return;
    value[0] = '\0';
    fd = open(path, O_RDONLY);
    if (fd < 0)
        return;
    bytes = read(fd, value, capacity - 1);
    if (bytes < 0) {
        int error = errno;
        close(fd);
        fprintf(stderr, "GiroTron Desktop: erro lendo estado %s: %s\n",
            path, strerror(error));
        return;
    }
    if (close(fd) != 0)
        fprintf(stderr, "GiroTron Desktop: erro fechando estado %s: %s\n",
            path, strerror(errno));
    value[bytes] = '\0';
    for (i = 0; i < (size_t)bytes; i++) {
        unsigned char ch = (unsigned char)value[i];
        if (ch == '\n' || ch == '\r') {
            value[i] = '\0';
            break;
        }
        if (ch < 32 || ch > 126)
            value[i] = '?';
    }
}

/* Devolve "ausente" ou a lista dos nos de bloco dos discos USB presentes em
 * /dev (por exemplo "usb_disk2"). Ao contrario do estado dos servicos, isto
 * responde sempre a pergunta "ha disco ligado?", que era o que faltava no
 * painel: sem o disco o HDC nao tem dispositivo cru e qualquer pedido IPC
 * falha sem dizer por que.
 *
 * A lista NAO e' recolhida aqui: quem percorre /dev e' o filho da sonda e o que
 * ele viu fica em eolite_usb_census (texto). Antes esta funcao fazia
 * `opendir("/dev")` + `stat()` a cada chamada e e' chamada pelo ciclo principal
 * (estado do produto e aviso de USB): com o devman ocupado (varrimento HDC do
 * rc a mexer no `usb_storage`) prendia o ciclo -- relogio parado, teclado e rato
 * sem efeito (2026-12-12). */
static void usb_disk_presence(char *value, size_t capacity)
{
    if (capacity == 0)
        return;
    if (!eolite_usb_census_ready || eolite_usb_census[0] == '\0') {
        snprintf(value, capacity, "ausente");
        return;
    }
    snprintf(value, capacity, "%s", eolite_usb_census);
}

/* Mostra no painel se ha disco USB reconhecido e o estado do usbd e do HDC,
 * independentemente de o pedido IPC ao servico HDC ter falhado. */
static void draw_usb_disk_presence(int x, int y)
{
    char disks[64];
    char usb_status[64];
    char hdc_status[64];
    char line[128];
    int absent;

    usb_disk_presence(disks, sizeof(disks));
    read_status_component("/var/run/girotron-usb.status", usb_status,
        sizeof(usb_status));
    read_status_component("/var/run/girotron-hdc-boot.status", hdc_status,
        sizeof(hdc_status));
    absent = strcmp(disks, "ausente") == 0;
    snprintf(line, sizeof(line), "DISCO USB: %s", disks);
    draw_text(x, y, line, absent ? rgb(185, 28, 28) : rgb(21, 128, 61), 1);
    if (usb_status[0] == '\0')
        snprintf(usb_status, sizeof(usb_status), "sem estado");
    if (hdc_status[0] == '\0')
        snprintf(hdc_status, sizeof(hdc_status), "sem estado");
    snprintf(line, sizeof(line), "USB: %s; HDC: %s", usb_status, hdc_status);
    draw_text(x, y + 18, line, rgb(71, 85, 105), 1);
}

/*
 * Nota: houve aqui uma sonda ao HDC em processo filho, com select e SIGKILL,
 * para o painel nunca bloquear. Foi removida: matar o filho a meio de um
 * ipc_sendrec deixava o servico HDC encravado (a interface congelava depois,
 * ao formatar ou ao abrir o painel) e cada fork atravessava o desktop inteiro.
 * O estado passou a vir de /var/run e o detalhe so e pedido por accao do
 * utilizador (refresh_storage_detail).
 */

/* Recolhe o detalhe do HDC. Chamada apenas por accao do utilizador (clique na
 * janela, TAB ou ENTER/FORMATAR): o servico responde devagar porque faz I/O no
 * disco USB, pelo que nunca pode ser consultado durante o desenho. */
static void refresh_storage_detail(void)
{
    girotron_hdc_status_t status;

    memset(&status, 0, sizeof(status));
    storage_detail_result = girotron_ipc_raw_status(&status);
    storage_detail = status;
    storage_detail_valid = 1;
}

/*
 * Estado do HDC para a barra de estado, lido apenas de /var/run (sem IPC e sem
 * fork): cada texto escrito pelo rc tem um veredicto curto e a presenca do disco
 * USB entra no veredicto (sem-disco).
 */
static void hdc_status_token(char *token, size_t capacity)
{
    char boot[96];
    char disks[64];
    int disk_present;
    int error;

    if (capacity == 0)
        return;
    read_status_component("/var/run/girotron-hdc-boot.status", boot,
        sizeof(boot));
    usb_disk_presence(disks, sizeof(disks));
    disk_present = strcmp(disks, "ausente") != 0;
    if (boot[0] == '\0') {
        if (disk_present)
            snprintf(token, capacity, "nao-iniciado");
        else
            snprintf(token, capacity, "nao-iniciado/sem-disco");
    } else if (strcmp(boot, "ativo") == 0) {
        if (disk_present)
            snprintf(token, capacity, "ativo");
        else
            snprintf(token, capacity, "ativo-sem-disco");
    } else if (strncmp(boot, "aguardando", 10) == 0) {
        if (disk_present)
            snprintf(token, capacity, "aguardando");
        else
            snprintf(token, capacity, "aguardando/sem-disco");
    } else if (strncmp(boot, "iniciando", 9) == 0) {
        snprintf(token, capacity, "iniciando");
    } else if (strncmp(boot, "desativado", 10) == 0) {
        snprintf(token, capacity, "off");
    } else if (strncmp(boot, "tempo esgotado", 14) == 0) {
        snprintf(token, capacity, "timeout");
    } else if (sscanf(boot, "indisponivel (erro %d)", &error) == 1) {
        snprintf(token, capacity, "erro %d", error);
    } else if (strncmp(boot, "indisponivel", 12) == 0) {
        snprintf(token, capacity, "indisponivel");
    } else {
        snprintf(token, capacity, "outro:%s", boot);
    }
}

/* Avisa na interface (balao MSG) quando um disco USB aparece ou desaparece. */
static void poll_usb_detection(void)
{
    static char last_presence[64];
    static int started;
    char presence[64];
    char text[MSG_MAX_TEXT + 1];

    usb_disk_presence(presence, sizeof(presence));
    if (!started) {
        snprintf(last_presence, sizeof(last_presence), "%s", presence);
        started = 1;
        return;
    }
    if (strcmp(presence, last_presence) == 0)
        return;
    if (strcmp(presence, "ausente") == 0)
        snprintf(text, sizeof(text), "USB removido");
    else
        snprintf(text, sizeof(text), "USB detectado: %s", presence);
    snprintf(last_presence, sizeof(last_presence), "%s", presence);
    MSG(text);
}

static void append_storage_log_text(size_t *used, const char *text,
                                    size_t length, int *truncated)
{
    size_t available = STORAGE_LOG_CAPACITY - 1 - *used;

    if (length > available) {
        length = available;
        *truncated = 1;
    }
    if (length > 0) {
        memcpy(storage_log_next + *used, text, length);
        *used += length;
    }
    storage_log_next[*used] = '\0';
}

static void append_storage_diagnostic_file(size_t *used, int *truncated,
                                           const char *path)
{
    static const char omitted[] =
        "[inicio omitido: exibindo trecho final do arquivo]\n";
    char header[256];
    char error_text[96];
    struct stat status;
    off_t offset = 0;
    int descriptor;
    int length;

    if (*used >= STORAGE_LOG_CAPACITY - 2) {
        *truncated = 1;
        return;
    }
    length = snprintf(header, sizeof(header), "\nARQUIVO: %s\n", path);
    if (length > 0 && (size_t)length < sizeof(header))
        append_storage_log_text(used, header, (size_t)length, truncated);

    descriptor = open(path, O_RDONLY);
    if (descriptor < 0) {
        int error = errno != 0 ? errno : EIO;

        /* "inexistente" nao e "indisponivel": o primeiro diagnostico leu
         * "ARQUIVO: ... indisponivel (errno 2)" como se fosse o estado de um
         * servico, quando era so um ficheiro que o arranque nunca criou. */
        length = snprintf(error_text, sizeof(error_text),
            "%s (errno %d: %s)\n",
            error == ENOENT ? "inexistente, o arranque nunca o criou"
                            : "indisponivel",
            error, strerror(error));
        if (length > 0 && (size_t)length < sizeof(error_text))
            append_storage_log_text(used, error_text, (size_t)length,
                truncated);
        return;
    }
    if (fstat(descriptor, &status) != 0) {
        int error = errno != 0 ? errno : EIO;
        close(descriptor);
        length = snprintf(error_text, sizeof(error_text),
            "fstat falhou (errno %d)\n", error);
        if (length > 0 && (size_t)length < sizeof(error_text))
            append_storage_log_text(used, error_text, (size_t)length,
                truncated);
        return;
    }
    if (status.st_size == 0) {
        length = snprintf(error_text, sizeof(error_text),
            "existe mas esta vazio (0 bytes)\n");
        if (length > 0 && (size_t)length < sizeof(error_text))
            append_storage_log_text(used, error_text, (size_t)length,
                truncated);
        close(descriptor);
        return;
    }

    if (status.st_size > 0 &&
        (uint64_t)status.st_size >
            STORAGE_LOG_CAPACITY - 1 - *used) {
        size_t available = STORAGE_LOG_CAPACITY - 1 - *used;
        size_t marker_length = sizeof(omitted) - 1;

        *truncated = 1;
        if (available <= marker_length + 1) {
            close(descriptor);
            return;
        }
        available -= marker_length;
        offset = status.st_size - (off_t)available;
        if (lseek(descriptor, offset, SEEK_SET) < 0) {
            int error = errno != 0 ? errno : EIO;
            close(descriptor);
            length = snprintf(error_text, sizeof(error_text),
                "seek falhou (errno %d)\n", error);
            if (length > 0 && (size_t)length < sizeof(error_text))
                append_storage_log_text(used, error_text,
                    (size_t)length, truncated);
            return;
        }
        if (offset > 0) {
            char byte;
            for (;;) {
                ssize_t bytes = read(descriptor, &byte, 1);
                if (bytes < 0 && errno == EINTR)
                    continue;
                if (bytes <= 0)
                    break;
                offset++;
                if (byte == '\n')
                    break;
            }
        }
        append_storage_log_text(used, omitted, marker_length, truncated);
    }

    while (*used < STORAGE_LOG_CAPACITY - 1) {
        ssize_t bytes = read(descriptor, storage_log_next + *used,
            STORAGE_LOG_CAPACITY - 1 - *used);
        if (bytes < 0 && errno == EINTR)
            continue;
        if (bytes < 0) {
            int error = errno != 0 ? errno : EIO;
            length = snprintf(error_text, sizeof(error_text),
                "read falhou (errno %d)\n", error);
            if (length > 0 && (size_t)length < sizeof(error_text))
                append_storage_log_text(used, error_text,
                    (size_t)length, truncated);
            break;
        }
        if (bytes == 0)
            break;
        *used += (size_t)bytes;
        storage_log_next[*used] = '\0';
    }
    if (close(descriptor) != 0)
        *truncated = 1;
    if (*used == STORAGE_LOG_CAPACITY - 1)
        *truncated = 1;
}

/*
 * Ha' alguma janela "Persistencia HDC" aberta? Os registos que o painel mostra
 * (`refresh_storage_diagnostics`, ate' 64 KB lidos de 9 ficheiros) so' sao
 * lidos quando ha alguem a olhar para eles: o ciclo principal deixou de os
 * varrer a cada segundo com tudo fechado (2026-12-17) -- essa leitura de
 * fundo era trabalho constante a competir com o desenho e com a entrada.
 */
static int storage_window_open(void)
{
    int i;

    for (i = 0; i < MAX_WINDOWS; i++)
        if (windows[i].open && windows[i].app == APP_STORAGE)
            return 1;
    return 0;
}

static int refresh_storage_diagnostics(void)
{
    static const char *const paths[] = {
        "/var/run/girotron-hdc.log",
        "/var/run/girotron-rc-errors.log",
        "/var/run/girotron-input.log",
        "/var/run/girotron-pci.status",
        "/var/run/girotron-at-wini.status",
        "/var/run/girotron-hdc-boot.status",
        "/var/run/girotron-hdc.status",
        "/var/run/girotron-usb.status",
        "/var/run/devmand-debug.log"
    };
    const char truncated_text[] =
        "\n[diagnosticos truncados pelo limite do painel]\n";
    size_t used = 0;
    size_t i;
    time_t now = time(NULL);
    int truncated = 0;

    if (now == (time_t)-1 || now == storage_log_last_check)
        return 0;
    storage_log_last_check = now;
    storage_log_next[0] = '\0';
    for (i = 0; i < sizeof(paths) / sizeof(paths[0]); i++)
        append_storage_diagnostic_file(&used, &truncated, paths[i]);

    if (truncated) {
        size_t marker_length = sizeof(truncated_text) - 1;
        if (used + marker_length >= STORAGE_LOG_CAPACITY)
            used = STORAGE_LOG_CAPACITY - marker_length - 1;
        memcpy(storage_log_next + used, truncated_text, marker_length);
        used += marker_length;
    }
    storage_log_next[used] = '\0';
    if (used == storage_log_length &&
        memcmp(storage_log, storage_log_next, used + 1) == 0)
        return 0;
    memcpy(storage_log, storage_log_next, used + 1);
    storage_log_length = used;
    if (active_window >= 0 && windows[active_window].open &&
        windows[active_window].app == APP_STORAGE)
        return 1;
    return 0;
}

static size_t next_storage_log_line(size_t offset, size_t columns,
                                    char *line, size_t capacity)
{
    size_t written = 0;

    while (offset < storage_log_length && written < columns &&
        written + 1 < capacity) {
        unsigned char byte = (unsigned char)storage_log[offset++];
        if (byte == '\n')
            break;
        if (byte == '\r')
            continue;
        line[written++] = byte < 32 ? ' ' : (char)byte;
    }
    line[written] = '\0';
    return offset;
}

static size_t storage_log_line_count(size_t columns)
{
    char line[256];
    size_t offset = 0;
    size_t count = 0;

    while (offset < storage_log_length) {
        size_t next = next_storage_log_line(offset, columns, line,
            sizeof(line));
        if (next == offset)
            break;
        offset = next;
        count++;
    }
    return count;
}

static void draw_storage_diagnostics(struct app_window *window, int top)
{
    int x = window->x + 18;
    int width = window->width - 36;
    int bottom = window->y + window->height - 12;
    int log_y = top + 20;
    int columns;
    int visible;
    size_t total_lines;
    size_t max_scroll;
    size_t offset = 0;
    size_t line_number = 0;
    size_t scroll;
    int drawn = 0;
    char line[256];

    if (top >= bottom)
        return;
    fill_rect(x, top, width, bottom - top, rgb(248, 250, 252));
    draw_text(x + 4, top + 4,
        "LOGS HDC PCI AT_WINI INPUT (SETAS: ROLAR; ATUALIZACAO AUTOMATICA)",
        rgb(30, 41, 59), 1);
    columns = (width - 12) / 6;
    if (columns < 1)
        columns = 1;
    if (columns > (int)sizeof(line) - 1)
        columns = (int)sizeof(line) - 1;
    visible = (bottom - log_y) / STORAGE_LOG_LINE_HEIGHT;
    if (visible < 0)
        visible = 0;
    total_lines = storage_log_line_count((size_t)columns);
    max_scroll = total_lines > (size_t)visible ?
        total_lines - (size_t)visible : 0;
    if (window->storage_log_follow) {
        scroll = max_scroll;
    } else {
        scroll = window->storage_log_scroll;
        if (scroll > max_scroll)
            scroll = max_scroll;
    }
    window->storage_log_scroll = scroll;
    if (storage_log_length == 0) {
        draw_text(x + 4, log_y, "Nenhum log HDC disponivel.",
            rgb(100, 116, 139), 1);
        return;
    }

    while (offset < storage_log_length && drawn < visible) {
        size_t next = next_storage_log_line(offset, (size_t)columns, line,
            sizeof(line));
        if (next == offset)
            break;
        if (line_number >= scroll) {
            draw_text(x + 4, log_y + drawn * STORAGE_LOG_LINE_HEIGHT,
                line, rgb(51, 65, 85), 1);
            drawn++;
        }
        offset = next;
        line_number++;
    }
}

static void scroll_storage_log(struct app_window *window, int direction)
{
    int content_y = window->y + TITLE_HEIGHT + 56;
    int log_top = content_y + (window->storage_confirmation ? 164 : 148);
    int visible = (window->y + window->height - 12 -
        (log_top + 20)) / STORAGE_LOG_LINE_HEIGHT;
    size_t total_lines = storage_log_line_count(
        (size_t)((window->width - 48) / 6));
    size_t max_scroll = visible > 0 && total_lines > (size_t)visible ?
        total_lines - (size_t)visible : 0;

    if (direction < 0) {
        if (window->storage_log_follow) {
            window->storage_log_follow = 0;
            window->storage_log_scroll = max_scroll;
        }
        if (window->storage_log_scroll > 0)
            window->storage_log_scroll--;
    } else if (!window->storage_log_follow) {
        if (window->storage_log_scroll < max_scroll)
            window->storage_log_scroll++;
        if (window->storage_log_scroll >= max_scroll)
            window->storage_log_follow = 1;
    }
}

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

static int refresh_product_status(void)
{
    char pci[64];
    char at_wini[64];
    char disk[64];
    char pci_short[32];
    char at_wini_short[32];
    char hdc_short[32];
    char updated[sizeof(product_status)];
    time_t now = time(NULL);

    if (now == (time_t)-1 || now == status_last_check)
        return 0;
    status_last_check = now;
    read_status_component("/var/run/girotron-pci.status",
        pci, sizeof(pci));
    read_status_component("/var/run/girotron-at-wini.status",
        at_wini, sizeof(at_wini));
    compact_service_status(pci, pci_short, sizeof(pci_short));
    compact_service_status(at_wini, at_wini_short, sizeof(at_wini_short));
    /* Veredicto conclusivo do HDC (nunca "indefinido"), com o disco USB. */
    hdc_status_token(hdc_short, sizeof(hdc_short));
    usb_disk_presence(disk, sizeof(disk));
    snprintf(updated, sizeof(updated),
        "PCI:%s | AT_WINI:%s | HDC:%s | DISCO:%s",
        pci_short, at_wini_short, hdc_short, disk);
    if (strcmp(product_status, updated) == 0)
        return 0;
    snprintf(product_status, sizeof(product_status), "%s", updated);
    return 1;
}

/*
 * PRINCIPIO DA INTERFACE: so o framebuffer e essencial.
 *
 * O laco continua a ser o do framebuffer (300 tentativas = 300 s, porque o
 * servico de framebuffer pode demorar a subir), mas a entrada deixou de
 * fazer parte da condicao: e tentada uma vez e, se nao abrir, a interface
 * sai na mesma. O ciclo principal chama try_reopen_input_devices() a cada
 * 5 s, pelo que o teclado/rato voltam assim que aparecerem -- sem
 * reiniciar o desktop e sem nunca deixar o utilizador sem interface.
 */
/* Quantas vezes se espera pelo /dev/fb0 (1 s cada). Eram 300 (300 s): com o
 * servico fb a subir em segundos, esperar 5 minutos so atrasa o diagnostico
 * quando algo esta mal (a tela fica preta e o utilizador nao sabe por que). */
#define FB_WAIT_ATTEMPTS 40

static int wait_for_desktop_devices(void)
{
    int attempt;
    int last_error = ENXIO;

    for (attempt = 0; attempt < FB_WAIT_ATTEMPTS; attempt++) {
        if (open_framebuffer() != 0) {
            last_error = errno;
            close_framebuffer();
            if (attempt % 10 == 0) {
                fprintf(stderr, "GiroTron Desktop: aguardando "
                    "framebuffer (tentativa %d/%d, errno %d: %s)\n",
                    attempt + 1, FB_WAIT_ATTEMPTS, last_error,
                    strerror(last_error));
                desktop_boot_log("aguardando framebuffer: tentativa "
                    "%d/%d, errno %d: %s", attempt + 1, FB_WAIT_ATTEMPTS,
                    last_error, strerror(last_error));
            }
            sleep(1);
            continue;
        }
        if (screen_width < 480 || screen_height < 320) {
            fprintf(stderr, "GiroTron Desktop: resolucao minima 480x320.\n");
            close_framebuffer();
            errno = EINVAL;
            return -1;
        }
        /*
         * Framebuffer pronto. A ENTRADA NAO E ABERTA AQUI (2026-11-29): o
         * open() de /dev/kbdmux ou /dev/mousemux pode ficar preso a espera
         * do servidor de entrada enquanto o usbd toma as portas ao BIOS, e
         * se isso acontecer neste ponto o modo VBE ja esta posto -- o ecra
         * fica preto e nao aparece interface nenhuma (era o sintoma "so
         * arranca quando teclo"). Quem pinta o primeiro frame e
         * girotron_desktop(), e a entrada e aberta logo a seguir, uma vez
         * (besta esforco) e outra vez no ciclo a cada 5 s.
         */
        desktop_boot_log("framebuffer pronto (%ux%u); interface a pintar o "
            "primeiro frame antes de abrir a entrada", screen_width,
            screen_height);
        return 0;
    }
    errno = last_error;
    fprintf(stderr, "GiroTron Desktop: framebuffer indisponivel "
        "apos 300 tentativas (errno %d: %s)\n",
        last_error, strerror(last_error));
    return -1;
}

/*
 * Reabre so os dispositivos de entrada que faltam, sem tocar nos que ja
 * estao abertos (o desktop perde os eventos se fechar e reabrir um fd que
 * esta bom). E o que devolve o teclado/rato a interface sem reiniciar.
 */
static void try_reopen_input_devices(void)
{
    if (keyboard_fd < 0) {
        keyboard_fd = open("/dev/kbdmux", O_RDONLY | O_NONBLOCK);
        if (keyboard_fd >= 0) {
            keyboard_open_error = 0;
            desktop_boot_log("entrada: /dev/kbdmux abriu mais tarde "
                "(fd %d); teclado de volta sem reiniciar", keyboard_fd);
            dirty = 1;
        }
    }
    if (mouse_fd < 0) {
        mouse_fd = open("/dev/mousemux", O_RDONLY | O_NONBLOCK);
        if (mouse_fd >= 0) {
            mouse_open_error = 0;
            desktop_boot_log("entrada: /dev/mousemux abriu mais tarde "
                "(fd %d); rato de volta sem reiniciar", mouse_fd);
            dirty = 1;
        }
    }
    if (keyboard_fd >= 0 && mouse_fd >= 0)
        input_failed = 0;
}

/*
 * -------------------- Vigia do ciclo e dos processos ---------------------
 *
 * Pedido do operador (2026-12-18): a interface responde com atraso e suspeita
 * -se de um processo a esfomear o ciclo. O procfs NAO monta nesta imagem (ver
 * o comentario de procs_refresh), pelo que o retrato dos processos e' a tabela
 * do PM -- getsysinfo(PM_PROC_NR, SI_PROC_TAB) --, a mesma fonte do Gerenciador
 * de Processos. A cada segundo o vigia:
 *   - conta os processos em estado R (a correr); quem aparecer em R em todas
 *     as amostras e' quem esta' a consumir os ciclos;
 *   - mede o periodo entre iteracoes do ciclo (esperado 50 ms) e a duracao de
 *     cada desenho completo (gettimeofday), contando as iteracoes acima de
 *     200 ms;
 *   - publica o resumo em /var/run/girotron-cpu.status (texto) para a sonda e
 *     para o Gerenciador de Status lerem.
 * Nao lanca processos, nao espera por servicos e nao monta nada: le' a tabela
 * do PM e escreve um ficheiro pequeno na RAM (tmp + rename).
 */
#define WATCHDOG_PATH "/var/run/girotron-cpu.status"
#define WATCHDOG_TMP_PATH "/var/run/girotron-cpu.tmp"
#define WATCHDOG_SUSPECTS 8
#define WATCHDOG_NAME 16
#define WATCHDOG_SLOW_MS 200

struct watchdog_suspect {
    int pid;
    int runs;
    char name[WATCHDOG_NAME];
};

static struct watchdog_suspect watchdog_suspects[WATCHDOG_SUSPECTS];
static int watchdog_samples;
static int watchdog_processes;
static unsigned long watchdog_iterations;
static unsigned long watchdog_iterations_last;
static unsigned int watchdog_loops_per_second;
static unsigned int watchdog_loop_max_ms;
static unsigned int watchdog_loop_slow;
static unsigned int watchdog_draw_max_ms;
static unsigned int watchdog_draw_total_ms;
static unsigned int watchdog_draw_count;
static struct timeval watchdog_last;
static int watchdog_have_last;
static struct timeval watchdog_second_last;
static int watchdog_have_second;
/* CPU do proprio desktop (times(): utime+stime em ticks do relogio do sistema). */
#define WATCHDOG_HZ 60
static unsigned long watchdog_cpu_last;
static unsigned int watchdog_cpu_percent;
/* Retrato dos processos (pid nome; ...) para o diagnostico pelo despejo. */
static char watchdog_proc_list[640];
/*
 * Perfil do ciclo por seccao: quanto tempo de CPU (em ms, por segundo) cada
 * parte do ciclo gasta. E' o que diz QUAL poll e' o caro, sem adivinhar.
 */
#define WATCHDOG_SECTIONS 8
#define WATCHDOG_SEC_INPUT 0
#define WATCHDOG_SEC_PRODUTO 1
#define WATCHDOG_SEC_RELOGIO 2
#define WATCHDOG_SEC_USB 3
#define WATCHDOG_SEC_CONSOLE 4
#define WATCHDOG_SEC_JOBS 5
#define WATCHDOG_SEC_DRAW 6
#define WATCHDOG_SEC_OUTROS 7
static const char *const watchdog_section_name[WATCHDOG_SECTIONS] = {
    "input", "produto", "relogio", "usb", "console", "jobs", "draw", "outros"
};
static unsigned int watchdog_section_ms[WATCHDOG_SECTIONS];
static unsigned int watchdog_section_max[WATCHDOG_SECTIONS];
static unsigned int watchdog_section_avg[WATCHDOG_SECTIONS];
static int watchdog_section_seconds;

/* 1 quando as flags do PM dizem "a correr" (nem zombie, nem parado, nem preso). */
static int watchdog_state_r(unsigned int flags)
{
    if (flags & (ZOMBIE | TRACE_ZOMBIE | PROC_STOPPED | TRACE_STOPPED |
            EXITING | WAITING | SIGSUSPENDED))
        return 0;
    return 1;
}

/* Soma um "visto em R" ao processo; a tabela guarda os 8 mais vistos. */
static void watchdog_note_process(int pid, const char *name)
{
    int i;
    int free_slot = -1;
    int lowest = 0;

    for (i = 0; i < WATCHDOG_SUSPECTS; i++) {
        if (watchdog_suspects[i].pid == pid) {
            watchdog_suspects[i].runs++;
            return;
        }
        if (watchdog_suspects[i].pid == 0 && free_slot < 0)
            free_slot = i;
        if (watchdog_suspects[i].runs < watchdog_suspects[lowest].runs)
            lowest = i;
    }
    i = free_slot >= 0 ? free_slot : lowest;
    watchdog_suspects[i].pid = pid;
    watchdog_suspects[i].runs = 1;
    snprintf(watchdog_suspects[i].name, sizeof(watchdog_suspects[i].name),
        "%s", name);
}

/* Uma amostra da tabela do PM (a cada segundo). */
static void watchdog_sample(void)
{
    struct mproc mtab[NR_PROCS];
    struct tms cpu;
    size_t used = 0;
    int i;

    if (getsysinfo(PM_PROC_NR, SI_PROC_TAB, mtab, sizeof(mtab)) != 0)
        return;
    watchdog_samples++;
    watchdog_processes = 0;
    watchdog_proc_list[0] = '\0';
    for (i = 0; i < NR_PROCS; i++) {
        const struct mproc *mp = &mtab[i];

        if (mp->mp_magic != MP_MAGIC || !(mp->mp_flags & IN_USE) ||
                mp->mp_pid <= 0)
            continue;
        watchdog_processes++;
        if (used + 24 < sizeof(watchdog_proc_list))
            used += (size_t)snprintf(watchdog_proc_list + used,
                sizeof(watchdog_proc_list) - used, "%d %s; ",
                (int)mp->mp_pid,
                mp->mp_name[0] != '\0' ? mp->mp_name : "?");
        if (!watchdog_state_r(mp->mp_flags))
            continue;
        if ((int)mp->mp_pid == (int)getpid())
            continue;           /* o proprio desktop nunca e' o suspeito */
        watchdog_note_process((int)mp->mp_pid,
            mp->mp_name[0] != '\0' ? mp->mp_name : "?");
    }
    /* Quanto CPU o proprio desktop gastou neste segundo (ticks/HZ). */
    if (times(&cpu) != (clock_t)-1) {
        unsigned long now = (unsigned long)cpu.tms_utime +
            (unsigned long)cpu.tms_stime;

        if (watchdog_samples > 1 && now >= watchdog_cpu_last)
            watchdog_cpu_percent = (unsigned int)((now - watchdog_cpu_last) *
                100UL / WATCHDOG_HZ);
        watchdog_cpu_last = now;
    }
}

/* Escreve o resumo do vigia (tmp + rename, como os restantes estados). */
static void watchdog_publish(void)
{
    char text[1280];
    size_t used = 0;
    int i;
    int fd;

    used += (size_t)snprintf(text + used, sizeof(text) - used,
        "vigia: iteracoes/s=%u loop_max_ms=%u loop_lentas=%u "
        "draw_max_ms=%u draw_media_ms=%u cpu_self=%u%% "
        "processos=%d amostras=%d\n",
        watchdog_loops_per_second, watchdog_loop_max_ms,
        watchdog_loop_slow, watchdog_draw_max_ms,
        watchdog_draw_count != 0 ?
            watchdog_draw_total_ms / watchdog_draw_count : 0,
        watchdog_cpu_percent, watchdog_processes, watchdog_samples);
    for (i = 0; i < WATCHDOG_SUSPECTS; i++) {
        if (watchdog_suspects[i].pid == 0 || used + 56 >= sizeof(text))
            continue;
        used += (size_t)snprintf(text + used, sizeof(text) - used,
            "em R: pid %d %s (%d de %d amostras)\n",
            watchdog_suspects[i].pid, watchdog_suspects[i].name,
            watchdog_suspects[i].runs, watchdog_samples);
    }
    if (used + 40 < sizeof(text)) {
        used += (size_t)snprintf(text + used, sizeof(text) - used,
            "secoes(ms/s):");
        for (i = 0; i < WATCHDOG_SECTIONS && used + 24 < sizeof(text); i++)
            used += (size_t)snprintf(text + used, sizeof(text) - used,
                " %s=%u", watchdog_section_name[i],
                watchdog_section_avg[i]);
        used += (size_t)snprintf(text + used, sizeof(text) - used, "\n");
    }
    if (used + 24 < sizeof(text))
        used += (size_t)snprintf(text + used, sizeof(text) - used,
            "procs: %s\n", watchdog_proc_list);
    fd = open(WATCHDOG_TMP_PATH, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0)
        return;
    if (write(fd, text, used) != (ssize_t)used) {
        close(fd);
        unlink(WATCHDOG_TMP_PATH);
        return;
    }
    close(fd);
    if (rename(WATCHDOG_TMP_PATH, WATCHDOG_PATH) != 0)
        unlink(WATCHDOG_TMP_PATH);
}

/* Chamado a cada segundo pelo ciclo (desktop_idle_tick). */
static void watchdog_second(void)
{
    int i;

    watchdog_loops_per_second = (unsigned int)(watchdog_iterations -
        watchdog_iterations_last);
    watchdog_iterations_last = watchdog_iterations;
    /* O acumulado desde o ultimo segundo e' exatamente o ms/s da seccao. */
    watchdog_section_seconds = 1;
    for (i = 0; i < WATCHDOG_SECTIONS; i++) {
        watchdog_section_avg[i] = watchdog_section_ms[i];
        watchdog_section_ms[i] = 0;
    }
    watchdog_sample();
    watchdog_publish();
    /* Vigia (2026-12-18): o resumo tambem vai para o registo de arranque, que
     * e' o que a sonda e o despejo de RAM mostram. A cada 10 s para nao encher
     * o registo (e o disco RAM). */
    if (watchdog_samples % 10 == 0)
        desktop_boot_log("vigia: iter/s=%u loop_max=%u draw_max=%u "
            "draw_med=%u cpu_self=%u%% amostras=%d topo=%s/%d",
            watchdog_loops_per_second, watchdog_loop_max_ms,
            watchdog_draw_max_ms,
            watchdog_draw_count != 0 ?
                watchdog_draw_total_ms / watchdog_draw_count : 0,
            watchdog_cpu_percent, watchdog_samples,
            watchdog_suspects[0].pid != 0 ? watchdog_suspects[0].name : "-",
            watchdog_suspects[0].runs);
}

/* Tempo de uma seccao do ciclo (input, produto, relogio, usb, console...). */
static void watchdog_note_section(int index, unsigned int ms)
{
    if (index < 0 || index >= WATCHDOG_SECTIONS)
        return;
    watchdog_section_ms[index] += ms;
    if (ms > watchdog_section_max[index])
        watchdog_section_max[index] = ms;
}

/* Milissegundos entre dois instantes (gettimeofday). */
static unsigned int watchdog_ms_since(const struct timeval *start,
    const struct timeval *end)
{
    long sec = (long)end->tv_sec - (long)start->tv_sec;
    long usec = (long)end->tv_usec - (long)start->tv_usec;

    if (usec < 0) {
        sec--;
        usec += 1000000L;
    }
    if (sec < 0)
        return 0;
    return (unsigned int)(sec * 1000L + usec / 1000L);
}

/* Periodo entre iteracoes consecutivas do ciclo (50 ms em repouso). */
static void watchdog_note_iteration(void)
{
    struct timeval now;

    gettimeofday(&now, NULL);
    if (watchdog_have_last) {
        unsigned int ms = watchdog_ms_since(&watchdog_last, &now);

        if (ms > watchdog_loop_max_ms)
            watchdog_loop_max_ms = ms;
        if (ms >= WATCHDOG_SLOW_MS)
            watchdog_loop_slow++;
    }
    watchdog_last = now;
    watchdog_have_last = 1;
    watchdog_iterations++;
    /*
     * O vigia nao depende do temporizador do ciclo (desktop_idle_tick): se o
     * ciclo ficar preso numa seccao, a amostra tem de continuar a sair. Aqui
     * conta o tempo real entre iteracoes.
     */
    if (!watchdog_have_second) {
        watchdog_second_last = now;
        watchdog_have_second = 1;
    } else if (watchdog_ms_since(&watchdog_second_last, &now) >= 1000) {
        watchdog_second_last = now;
        watchdog_second();
    }
}

/* Duracao de um desenho completo (draw_desktop + flush_framebuffer). */
static void watchdog_note_draw(unsigned int ms)
{
    if (ms > watchdog_draw_max_ms)
        watchdog_draw_max_ms = ms;
    watchdog_draw_total_ms += ms;
    watchdog_draw_count++;
}

/*
 * Teto da taxa de desenho (2026-12-18). Cada frame completo (draw_desktop +
 * flush_framebuffer) custa ~28 ms de CPU neste convidado, e o rato em
 * movimento marca `dirty` a cada evento: com o ciclo a 20-38 Hz o desktop
 * chegou a desenhar 23 frames/s -- 60-68% de CPU no vigia (cpu_self=68%,
 * draw_media_ms=28) e o teclado/rato a esperar por cada repintura. Aqui o
 * desenho fica limitado a um frame a cada DESKTOP_DRAW_MIN_MS; o pedido nao
 * se perde: enquanto o intervalo nao passa `dirty` continua a 1 e o frame
 * sai no ciclo seguinte (no maximo 100 ms depois).
 */
#define DESKTOP_DRAW_MIN_MS 100
static int desktop_draw_due(void)
{
    static struct timeval last_draw;
    static int have_last;
    struct timeval now;

    gettimeofday(&now, NULL);
    if (have_last && watchdog_ms_since(&last_draw, &now) < DESKTOP_DRAW_MIN_MS)
        return 0;
    last_draw = now;
    have_last = 1;
    return 1;
}

static void desktop_idle_tick(void)
{
    restart_tick_pending = 1;
    desktop_idle_ticks++;
    /*
     * Protetor de ecra: o mesmo contador de ticks de 50 ms conta a
     * inatividade. Com o protetor ativo serve de animacao -- a fase avanca a
     * cada SCREENSAVER_STEP_TICKS (200 ms) para nao repintar os 392 blocos
     * "@j@" a 20 Hz.
     */
    screensaver_idle_ticks++;
    if (screensaver_on) {
        if (screensaver_idle_ticks % SCREENSAVER_STEP_TICKS == 0) {
            screensaver_phase =
                (screensaver_phase + 8) % SCREENSAVER_PHASE_MAX;
            dirty = 1;
        }
    } else if (screensaver_idle_ticks >= SCREENSAVER_TICKS) {
        screensaver_on = 1;
        screensaver_phase = 0;
        dirty = 1;
        desktop_boot_log("protetor de ecra ativo apos %d s sem atividade",
            SCREENSAVER_IDLE_SECONDS);
    }
    if (desktop_idle_ticks % DESKTOP_HEARTBEAT_TICKS == 0)
        dirty = 1;
    if (desktop_idle_ticks % (10 * DESKTOP_HEARTBEAT_TICKS) == 0) {
        /* O formatador do boot-log nao conhece %lu/%llu (saia o texto tal e
         * qual, sem numeros); com %d ve-se mesmo ate onde o ciclo chegou, o
         * que e o que se le do despejo de RAM quando a interface prende. */
        desktop_boot_log("desktop loop: iter=%d tick50=%d frames=%d "
            "teclado=%d rato=%d empty_ready=%d", (int)loop_trace_iter,
            (int)desktop_idle_ticks, desktop_frames,
            (int)keyboard_event_count, (int)mouse_event_count,
            (int)desktop_empty_readiness_count);
        desktop_boot_log("desktop heartbeat: tick50=%lu frames=%d "
            "teclado=%llu rato=%llu empty_ready=%lu",
            desktop_idle_ticks, desktop_frames, keyboard_event_count,
            mouse_event_count, desktop_empty_readiness_count);
    }
}

static int launch_console(void)
{
    pid_t child;
    int status;
    int result = 0;

    close_input_devices();
    child = fork();
    if (child < 0) {
        fprintf(stderr, "GiroTron Desktop: nao foi possivel iniciar "
            "o console: %s\n", strerror(errno));
        result = -1;
    } else if (child == 0) {
        close(framebuffer_fd);
        execlp("girotron", "girotron", (char *)NULL);
        fprintf(stderr, "GiroTron Desktop: comando girotron indisponivel: "
            "%s\n", strerror(errno));
        _exit(127);
    } else {
        while (waitpid(child, &status, 0) < 0) {
            if (errno == EINTR)
                continue;
            fprintf(stderr, "GiroTron Desktop: erro ao aguardar console: "
                "%s\n", strerror(errno));
            result = -1;
            break;
        }
    }
    if (open_input_devices() != 0) {
        fprintf(stderr, "GiroTron Desktop: nao foi possivel reabrir "
            "entrada: %s\n", strerror(errno));
        input_failed = 1;
        return -1;
    }
    dirty = 1;
    return result;
}

static void run_memory_query(struct app_window *window)
{
    char recalled[GIROTRON_HDC_MAX_TEXT + 1];
    int similarity;
    int result;

    if (window->query[0] == '\0') {
        snprintf(window->result, sizeof(window->result),
            "Digite um texto antes de buscar.");
        return;
    }
    result = girotron_ipc_recall(window->query, strlen(window->query),
        recalled, sizeof(recalled), &similarity);
    if (result == ENOENT) {
        snprintf(window->result, sizeof(window->result),
            "Nenhuma memoria semelhante encontrada.");
    } else if (result != 0) {
        snprintf(window->result, sizeof(window->result),
            "Servico HDC indisponivel (erro %d).", result);
    } else {
        snprintf(window->result, sizeof(window->result), "%s", recalled);
    }
}

static void run_memory_lean(struct app_window *window)
{
    int record_count;
    int result;

    if (window->query[0] == '\0') {
        snprintf(window->result, sizeof(window->result),
            "Digite um texto antes de aprender.");
        return;
    }
    result = girotron_ipc_learn(window->query, strlen(window->query),
        &record_count);
    if (result != 0) {
        snprintf(window->result, sizeof(window->result),
            "Falha ao aprender (erro %d).", result);
    } else {
        snprintf(window->result, sizeof(window->result),
            "Texto aprendido; registros: %d.", record_count);
    }
}

static void confirm_storage_format(struct app_window *window)
{
    girotron_hdc_status_t status;
    int record_count;
    int result = girotron_ipc_raw_status(&status);

    window->storage_confirmation = 0;
    if (result != 0) {
        snprintf(window->result, sizeof(window->result),
            "Falha IPC HDC (erro %d).", result);
        return;
    }
    if (status.state != GIROTRON_HDC_STATE_NOT_FORMATTED) {
        switch (status.state) {
        case GIROTRON_HDC_STATE_ENDPOINT_ABSENT:
            snprintf(window->result, sizeof(window->result),
                "Endpoint HDC ausente (errno %d).", status.error);
            break;
        case GIROTRON_HDC_STATE_IPC_FAILED:
            snprintf(window->result, sizeof(window->result),
                "Falha IPC HDC (erro %d).", status.error);
            break;
        case GIROTRON_HDC_STATE_DEVICE_ERROR:
            snprintf(window->result, sizeof(window->result),
                "Erro dispositivo (errno %d).", status.error);
            break;
        case GIROTRON_HDC_STATE_READY:
            snprintf(window->result, sizeof(window->result),
                "Regiao pronta; nao foi reformatada.");
            break;
        case GIROTRON_HDC_STATE_NOT_FORMATTED:
            break;
        }
        return;
    }
    result = girotron_ipc_format(&record_count);
    if (result == 0) {
        snprintf(window->result, sizeof(window->result),
            "Regiao formatada; registros: %d.", record_count);
        refresh_storage_detail();
    } else {
        snprintf(window->result, sizeof(window->result),
            "Falha ao formatar (erro %d).", result);
    }
}

static void start_storage_confirmation(struct app_window *window)
{
    girotron_hdc_status_t status;
    int result;

    refresh_storage_detail();
    status = storage_detail;
    result = storage_detail_result;
    if (result == 0 &&
        status.state == GIROTRON_HDC_STATE_NOT_FORMATTED) {
        window->storage_confirmation = 1;
        window->result[0] = '\0';
    } else if (result != 0) {
        snprintf(window->result, sizeof(window->result),
            "Falha IPC HDC (erro %d).", result);
    } else if (status.state == GIROTRON_HDC_STATE_ENDPOINT_ABSENT) {
        snprintf(window->result, sizeof(window->result),
            "Endpoint HDC ausente (errno %d).", status.error);
    } else if (status.state == GIROTRON_HDC_STATE_IPC_FAILED) {
        snprintf(window->result, sizeof(window->result),
            "Falha IPC HDC (erro %d).", status.error);
    } else if (status.state == GIROTRON_HDC_STATE_DEVICE_ERROR) {
        snprintf(window->result, sizeof(window->result),
            "Erro dispositivo (errno %d).", status.error);
    } else {
        snprintf(window->result, sizeof(window->result),
            "Regiao pronta; nao foi reformatada.");
    }
}

static int request_usb_start(void)
{
    const char request_path[] = "/var/run/girotron-usb.request";
    char usb_status[96];
    int descriptor;

    read_status_component("/var/run/girotron-usb.status",
        usb_status, sizeof(usb_status));
    if (usb_status[0] != '\0' &&
        strncmp(usb_status, "desativado", 10) != 0) {
        return 1;
    }
    descriptor = open(request_path, O_WRONLY | O_NONBLOCK);
    if (descriptor < 0)
        return -1;
    if (write(descriptor, "start\n", 6) != 6) {
        int error = errno != 0 ? errno : EIO;
        close(descriptor);
        errno = error;
        return -1;
    }
    if (close(descriptor) != 0) {
        int error = errno != 0 ? errno : EIO;
        errno = error;
        return -1;
    }
    return 0;
}

static void toggle_window_maximize(int slot)
{
    toggle_maximize(slot);
}

static void click_window(int slot, int x, int y)
{
    struct app_window *window = &windows[slot];
    int local_x = x - window->x;
    int local_y = y - window->y;
    int content_y = window->y + TITLE_HEIGHT;

    raise_window(slot);
    if (local_y < TITLE_HEIGHT) {
        if (local_x < 27) {
            close_window(slot);
        } else if (local_x < 47) {
            window->minimized = 1;
            active_window = -1;
            dirty = 1;
        } else if (local_x < 68) {
            toggle_window_maximize(slot);
        } else if (!window->maximized) {
            dragging_window = slot;
            drag_dx = x - window->x;
            drag_dy = y - window->y;
        }
        return;
    }
    if (window->app == APP_MEMORY &&
        y >= content_y + 56 && y <= content_y + 86) {
        if (local_x >= 18 && local_x <= 130) {
            window->memory_lean_mode = 0;
            run_memory_query(window);
            dirty = 1;
        } else if (local_x >= 140 && local_x <= 262) {
            window->memory_lean_mode = 1;
            run_memory_lean(window);
            dirty = 1;
        }
    } else if (window->app == APP_FILES) {
        eolite_click(window, (int)(window - windows), local_x, y, content_y);
    } else if (window->app == APP_TERMINAL) {
        terminal_click(window, local_x, y, content_y);
    } else if (window->app == APP_PLAYER) {
        player_click(window, local_x, y, content_y);
    } else if (window->app == APP_LLM) {
        llm_click(window, local_x, local_y);
    } else if (window->app == APP_ASSOC) {
        assoc_click(window, local_x, y, content_y);
    } else if (window->app == APP_STORAGE) {
        refresh_storage_detail();
        if (local_y >= TITLE_HEIGHT + 20 &&
            local_y <= TITLE_HEIGHT + 48) {
            if (!window->storage_confirmation &&
                local_x >= 20 && local_x <= 162)
                window->storage_tab = 0;
            else if (!window->storage_confirmation &&
                local_x >= 172 && local_x <= 314)
                window->storage_tab = 1;
            dirty = 1;
            return;
        }
        if (window->storage_tab == 1) {
            char usb_status[96];
            read_status_component("/var/run/girotron-usb.status",
                usb_status, sizeof(usb_status));
            if (local_y >= TITLE_HEIGHT + 56 + 82 &&
                local_y <= TITLE_HEIGHT + 56 + 116 &&
                local_x >= 20 && local_x <= 210) {
                int request_result = request_usb_start();
                if (request_result >= 0) {
                    snprintf(window->result, sizeof(window->result),
                        request_result == 0 ?
                            "Solicitacao USB enviada." :
                            "USB ja solicitado ou ativo.");
                } else {
                    int error = errno != 0 ? errno : EIO;
                    snprintf(window->result, sizeof(window->result),
                        "Falha ao solicitar USB (errno %d).", error);
                }
                dirty = 1;
            }
            return;
        }
        girotron_hdc_status_t status;
        int status_result = girotron_ipc_raw_status(&status);
        int can_format = status_result == 0 &&
            status.state == GIROTRON_HDC_STATE_NOT_FORMATTED;
        int button_y = TITLE_HEIGHT + 56 +
            (window->storage_confirmation ? 120 : 82);

        if (!can_format) {
            window->storage_confirmation = 0;
        }
        if (can_format && local_y >= button_y &&
            local_y <= button_y + 34) {
            if (!window->storage_confirmation &&
                local_x >= 20 && local_x <= 140) {
                start_storage_confirmation(window);
                dirty = 1;
            } else if (window->storage_confirmation &&
                local_x >= 20 && local_x <= 130) {
                window->storage_confirmation = 0;
                snprintf(window->result, sizeof(window->result),
                    "Formatacao cancelada.");
                dirty = 1;
            } else if (window->storage_confirmation &&
                local_x >= 148 && local_x <= 322) {
                confirm_storage_format(window);
                dirty = 1;
            }
        }
    }
}

static void handle_click(void)
{
    int dock_width;
    int dock_y;
    int i;

    /*
     * 0) Caixa MSX aberta: e modal. So o botao OK (ou ENTER/ESC) a fecha; o
     *    clique nunca chega as janelas nem ao dock por baixo.
     */
    if (msx_active) {
        int ok_x;
        int ok_y;

        msx_ok_box(&ok_x, &ok_y);
        if (cursor_x >= ok_x && cursor_x < ok_x + MSX_OK_WIDTH &&
            cursor_y >= ok_y && cursor_y < ok_y + MSX_OK_HEIGHT)
            msx_close();
        return;
    }

    /*
     * 0.2) Modal de reinicio (temporizador): e modal. Clicar em REINICIAR ou
     *      APAGAR confirma; clicar fora da caixa cancela o reinicio e, se
     *      havia um modo do monitor implantado, repoe o BOOT.CFG original.
     */
    if (restart_modal_active) {
        int box_w = 460;
        int box_h = 156;
        int rx, ry;

        if (box_w > (int)screen_width - 40)
            box_w = (int)screen_width - 40;
        rx = ((int)screen_width - box_w) / 2;
        ry = ((int)screen_height - box_h) / 2;
        if (ry < 34)
            ry = 34;
        if (cursor_x < rx || cursor_x >= rx + box_w ||
            cursor_y < ry || cursor_y >= ry + box_h) {
            restart_modal_cancel();
            return;
        }
        {
            int button_y = ry + box_h - 42;
            int left_x = rx + 18;
            int right_x = rx + box_w - 18 - 120;

            if (cursor_y >= button_y && cursor_y < button_y + 28) {
                if (cursor_x >= left_x && cursor_x < left_x + 120) {
                    restart_focus = 0;
                    restart_modal_confirm();
                    return;
                }
                if (cursor_x >= right_x && cursor_x < right_x + 120) {
                    restart_focus = 1;
                    restart_modal_confirm();
                    return;
                }
            }
        }
        return;
    }

    /*
     * 0.3) Janela de configuracao do monitor (VBE): modal (seletores de
     *      resolucao/cores e botao IMPLANTAR). Clique fora fecha.
     */
    if (video_modal_active) {
        video_modal_click();
        return;
    }

    /*
     * 0.35) Texto "VBE WxH" da barra de topo: abre a configuracao do monitor.
     */
    {
        int vx;
        int vy;
        int vw;
        int vh;

        video_mode_box(&vx, &vy, &vw, &vh);
        if (cursor_x >= vx && cursor_x < vx + vw &&
            cursor_y >= vy && cursor_y < vy + vh) {
            video_modal_open();
            return;
        }
    }

    /*
     * 0.4) Icone "֍" da barra superior (reiniciar/desligar) e icone de som.
     *      As duas caixas sao separadas -- o SOM fica a' ESQUERDA do "֍" (ver
     *      som_icon_box): antes sobrepunham-se e o SOM, testado primeiro, comia
     *      o clique do "֍", pelo que o modal de reinicio/desligar nunca abria
     *      (defeito relatado no PC real, 2026-12-20). O "֍" e' testado primeiro.
     */
    {
        int box_x;
        int box_y;
        int box_size;

        if (eternity_button_box(&box_x, &box_y, &box_size) &&
            cursor_x >= box_x && cursor_x < box_x + box_size &&
            cursor_y >= box_y && cursor_y < box_y + box_size) {
            restart_open_modal("icone da barra");
            return;
        }
    }
    /*
     * 0.45) Icone de som (topo, a' esquerda do "֍"): a caixa diz o estado do
     *       controlador e explica quando o hardware e HDA e nao ha driver.
     */
    {
        int som_x;
        int som_y;
        int som_width;
        int som_height;

        som_icon_box(&som_x, &som_y, &som_width, &som_height);
        if (cursor_x >= som_x && cursor_x < som_x + som_width &&
            cursor_y >= som_y && cursor_y < som_y + som_height) {
            /* A PEDIDO: com as particoes montadas, arrancar o audio agora. */
            som_activate();
            som_report();
            return;
        }
    }

    /*
     * 0.5) Icones do ambiente de trabalho. O clique e testado DEPOIS das
     *      janelas (ver o fim da funcao): as janelas sao desenhadas por cima
     *      dos icones, e testar os icones primeiro roubava os cliques da barra
     *      de titulo -- era o que deixava os botoes de fechar/minimizar/
     *      maximizar sem resposta quando uma janela caia sobre um icone.
     */

    dock_geometry(NULL, &dock_y, &dock_width);

    /*
     * 1) Submenu do dock aberto: come o clique todo. Clicar numa linha abre
     *    o programa; clicar fora fecha o submenu (uma camada modal simples,
     *    como o balao MSG).
     */
    if (dock_menu_letter >= 0) {
        int panel_x;
        int panel_y;
        int panel_width;
        int panel_height;

        if (dock_menu_box(&panel_x, &panel_y, &panel_width, &panel_height)) {
            int rows = dock_letter_rows(dock_menu_symbol);
            int row;

            for (row = 0; row < rows; row++) {
                int row_y = panel_y + 26 + row * DOCK_MENU_ROW_HEIGHT;

                if (cursor_x >= panel_x + 6 &&
                    cursor_x < panel_x + panel_width - 6 &&
                    cursor_y >= row_y &&
                    cursor_y < row_y + DOCK_MENU_ROW_HEIGHT - 3) {
                    dock_menu_index = row;
                    (void)dock_menu_activate();
                    return;
                }
            }
        }
        dock_close_menu();
        return;
    }

    dock_focus_index = -1;

    /* 2) (O icone "֍" da barra ja' foi testado em 0.4, antes do SOM.) */

    /* 3) Faixa do dock: setas "<"/">" de navegacao e botoes de letra. */
    if (cursor_y >= dock_y && cursor_y < dock_y + DOCK_BAR_HEIGHT) {
        int bar_x;

        dock_geometry(&bar_x, NULL, &dock_width);
        if (cursor_x >= bar_x + 6 &&
            cursor_x < bar_x + DOCK_ARROW_WIDTH - 2) {
            dock_page_by(-1);
            return;
        }
        if (cursor_x >= bar_x + dock_width - DOCK_ARROW_WIDTH + 2 &&
            cursor_x < bar_x + dock_width + 6) {
            dock_page_by(1);
            return;
        }
        if (cursor_x >= bar_x + DOCK_ARROW_WIDTH + 8 &&
            cursor_x < bar_x + dock_width - DOCK_ARROW_WIDTH - 8) {
            int slot = (cursor_x - (bar_x + DOCK_ARROW_WIDTH + 8)) /
                DOCK_LETTER_WIDTH;
            int letter_index = dock_letter_page + slot;

            if (slot >= 0 && slot < DOCK_VISIBLE_LETTERS &&
                letter_index >= 0 && letter_index < dock_letter_count) {
                dock_focus_index = letter_index;
                dock_open_menu(letter_index);
                return;
            }
        }
    }
    for (i = z_count - 1; i >= 0; i--) {
        int slot = z_order[i];
        struct app_window *window = &windows[slot];
        if (!window->minimized && cursor_x >= window->x &&
            cursor_x < window->x + window->width &&
            cursor_y >= window->y &&
            cursor_y < window->y + window->height) {
            click_window(slot, cursor_x, cursor_y);
            return;
        }
    }
    /*
     * Icones do ambiente de trabalho, agora DEPOIS das janelas: as janelas sao
     * desenhadas por cima dos icones, portanto um clique dentro de uma janela
     * pertence-lhe (e a barra de titulo volta a ter os botoes a funcionar
     * mesmo quando a janela cai sobre um icone). Fora das janelas os icones
     * continuam a abrir o Eolita como antes.
     */
    {
        int icon = desktop_icon_hit(cursor_x, cursor_y);

        if (icon >= 0) {
            char folder[EOLITE_PATH_MAX];

            char side[EOLITE_PATH_MAX + EOLITE_NAME_MAX + 16];
            FILE *sf;

            /* Atalho (<nome>.origem) -> abre o Eolita na ORIGEM gravada. */
            snprintf(side, sizeof(side), DESKTOP_ICON_DIR "/%s.origem",
                desktop_icon_name[icon]);
            sf = fopen(side, "r");
            if (sf != NULL) {
                char line_dev[EOLITE_PATH_MAX];
                char line_dir[EOLITE_PATH_MAX];
                size_t n;

                line_dev[0] = '\0';
                line_dir[0] = '\0';
                if (fgets(line_dev, sizeof(line_dev), sf) == NULL)
                    line_dev[0] = '\0';
                if (fgets(line_dir, sizeof(line_dir), sf) == NULL)
                    line_dir[0] = '\0';
                fclose(sf);
                for (n = 0; line_dev[n] != '\0'; n++)
                    if (line_dev[n] == '\n') { line_dev[n] = '\0'; break; }
                for (n = 0; line_dir[n] != '\0'; n++)
                    if (line_dir[n] == '\n') { line_dir[n] = '\0'; break; }
                if (line_dir[0] == '\0')
                    snprintf(line_dir, sizeof(line_dir), "%s", DESKTOP_ICON_DIR);
                /* Origem noutra unidade (FAT/NTFS/USB): eolite_goto aceita o
                 * nome do dispositivo ("c0d0p2", "usb0", ...). */
                if (line_dev[0] != '\0' && strcmp(line_dev, "/") != 0) {
                    open_window(APP_FILES);
                    if (z_count > 0) {
                        int slot = z_order[z_count - 1];
                        char *walk = line_dir;
                        char comp[EOLITE_NAME_MAX + 1];

                        eolite_goto(&windows[slot], slot, line_dev);
                        /* SALTO EXACTO: num volume FAT/NTFS o eolite_goto aceita
                         * um unico nome de pasta, por isso percorre-se a pasta
                         * guardada componente a componente. */
                        while (*walk == '/')
                            walk++;
                        while (*walk != '\0') {
                            size_t n = 0;

                            while (*walk != '\0' && *walk != '/') {
                                if (n < sizeof(comp) - 1)
                                    comp[n++] = *walk;
                                walk++;
                            }
                            comp[n] = '\0';
                            while (*walk == '/')
                                walk++;
                            if (comp[0] != '\0' && strcmp(comp, ".") != 0)
                                eolite_goto(&windows[slot], slot, comp);
                        }
                        dirty = 1;
                        return;
                    }
                }
                /* (a) RAM-disk/outros: abrir o Eolita NA PASTA EXATA guardada,
                 * via eolite_goto (o desktop_open_folder nao aterrava no sitio). */
                open_window(APP_FILES);
                if (z_count > 0) {
                    int slot = z_order[z_count - 1];

                    eolite_goto(&windows[slot], slot, line_dir);
                    dirty = 1;
                    return;
                }
                desktop_open_folder(line_dir);
                return;
            }
            /* Pasta -> abre-a no Eolita; ficheiro -> abre a pasta do ambiente.
             * Os icones vivem em /desktop (antes liam "/"). */
            if (desktop_icon_is_dir[icon])
                snprintf(folder, sizeof(folder), DESKTOP_ICON_DIR "/%s",
                    desktop_icon_name[icon]);
            else
                snprintf(folder, sizeof(folder), "%s", DESKTOP_ICON_DIR);
            /* Abrir o Eolita na pasta do icone (eolite_goto aterra no sitio). */
            open_window(APP_FILES);
            if (z_count > 0) {
                int slot = z_order[z_count - 1];

                eolite_goto(&windows[slot], slot, folder);
                dirty = 1;
                return;
            }
            desktop_open_folder(folder);
            return;
        }
    }
    active_window = -1;
    dirty = 1;
}

/*
 * ===================== ABNT2 (teclado portugues/brasileiro) ==============
 *
 * O desktop recebe keycodes USB (INPUT_KEY_*) e tradu-los em caracteres. O
 * mapa anterior era o US, e num teclado ABNT2 isso trocava sete teclas:
 *
 *      US [ {   ->   agudo / crase        US ] }  ->  [ {
 *      US \ |   ->   ] }                  US ; :  ->  c com cedilha
 *      US ' "   ->   til / circunflexo    US ` ~  ->  ' "
 *      Non-US \ and | (0x64)              ->  \ |
 *
 * As teclas de acento sao MORTAS: ficam pendentes e compoem a letra seguinte
 * (agudo + a = a com agudo). Shift alterna a variante da tecla, Caps Lock so
 * afecta letras e AltGr da os caracteres que o ABNT2 traz nessa camada (por
 * agora / e ?, porque a fonte de 5x7 nao tem glifo para os restantes).
 *
 * Os caracteres acentuados usam Latin-1 (1 byte, como o resto do texto) e sao
 * desenhados por render_glyph().
 */
enum abnt2_dead {
    ABNT2_DEAD_NONE = 0,
    ABNT2_DEAD_ACUTE,      /* tecla do agudo (0x2F sem Shift)       */
    ABNT2_DEAD_GRAVE,      /* tecla da crase (0x2F com Shift)       */
    ABNT2_DEAD_TILDE,      /* tecla do til (0x34 sem Shift)         */
    ABNT2_DEAD_CIRC,       /* tecla do circunflexo (0x34 com Shift) */
    ABNT2_DEAD_TREMA       /* Shift+6 no ABNT2                      */
};

static int shift_down;
static int altgr_down;
static int caps_lock;
static int abnt2_dead_accent;

/* Caracter de uma tecla, antes de aplicar um acento pendente. */
static char abnt2_base_char(uint16_t code)
{
    if (code >= INPUT_KEY_A && code <= INPUT_KEY_Z) {
        int upper = shift_down ^ (caps_lock != 0);

        return (char)((upper ? 'A' : 'a') + code - INPUT_KEY_A);
    }
    if (code >= INPUT_KEY_1 && code <= INPUT_KEY_0) {
        static const char digits[] = "1234567890";
        static const char shifted_digits[] = "!@#$%&*()";
        int index = code == INPUT_KEY_0 ? 9 : (int)(code - INPUT_KEY_1);

        if (index == 5) {
            /* ABNT2: a tecla 6 tem o trema no Shift (6 e trema). */
            if (shift_down) {
                abnt2_dead_accent = ABNT2_DEAD_TREMA;
                return '\0';
            }
            return '6';
        }
        return shift_down ? shifted_digits[index] : digits[index];
    }
    switch (code) {
    case INPUT_KEY_SPACEBAR: return ' ';
    case INPUT_KEY_DASH: return shift_down ? '_' : '-';
    case INPUT_KEY_EQUAL: return shift_down ? '+' : '=';
    /* ABNT2: a tecla do agudo/crase (US abre-parentesis-retangular). */
    case INPUT_KEY_OPEN_BRACKET:
        abnt2_dead_accent = shift_down ? ABNT2_DEAD_GRAVE : ABNT2_DEAD_ACUTE;
        return '\0';
    case INPUT_KEY_CLOSE_BRACKET: return shift_down ? '{' : '[';
    case INPUT_KEY_BACKSLASH: return shift_down ? '}' : ']';
    /* ABNT2: c com cedilha na tecla do ponto-e-virgula do US. */
    case INPUT_KEY_SEMICOLON: return (char)(shift_down ? 0xC7 : 0xE7);
    /* ABNT2: a tecla do til/circunflexo (US apostrofo/aspas). */
    case INPUT_KEY_APOSTROPH:
        abnt2_dead_accent = shift_down ? ABNT2_DEAD_CIRC : ABNT2_DEAD_TILDE;
        return '\0';
    /* ABNT2: a tecla do apostrofo/aspas (US crase/til). */
    case INPUT_KEY_GRAVE_ACCENT: return shift_down ? '"' : '\'';
    /* ABNT2: a barra invertida (Keyboard Non-US backslash and bar). */
    case INPUT_KEY_EUROPE_2: return shift_down ? '|' : '\\';
    case INPUT_KEY_COMMA: return shift_down ? '<' : ',';
    case INPUT_KEY_PERIOD: return shift_down ? '>' : '.';
    case INPUT_KEY_SLASH: return shift_down ? '?' : '/';
    default: break;
    }
    return '\0';
}

/* Aplica o acento pendente a um caracter base (devolve '\0' se nao compoe). */
static char abnt2_compose(char base)
{
    switch (abnt2_dead_accent) {
    case ABNT2_DEAD_ACUTE:
        switch (base) {
        case 'a': return (char)0xE1; case 'A': return (char)0xC1;
        case 'e': return (char)0xE9; case 'E': return (char)0xC9;
        case 'i': return (char)0xED; case 'I': return (char)0xCD;
        case 'o': return (char)0xF3; case 'O': return (char)0xD3;
        case 'u': return (char)0xFA; case 'U': return (char)0xDA;
        case 'c': return (char)0xE7; case 'C': return (char)0xC7;
        default: break;
        }
        break;
    case ABNT2_DEAD_GRAVE:
        switch (base) {
        case 'a': return (char)0xE0; case 'A': return (char)0xC0;
        case 'e': return (char)0xE8; case 'E': return (char)0xC8;
        case 'i': return (char)0xEC; case 'I': return (char)0xCC;
        case 'o': return (char)0xF2; case 'O': return (char)0xD2;
        case 'u': return (char)0xF9; case 'U': return (char)0xD9;
        default: break;
        }
        break;
    case ABNT2_DEAD_TILDE:
        switch (base) {
        case 'a': return (char)0xE3; case 'A': return (char)0xC3;
        case 'o': return (char)0xF5; case 'O': return (char)0xD5;
        default: break;
        }
        break;
    case ABNT2_DEAD_CIRC:
        switch (base) {
        case 'a': return (char)0xE2; case 'A': return (char)0xC2;
        case 'e': return (char)0xEA; case 'E': return (char)0xCA;
        case 'i': return (char)0xEE; case 'I': return (char)0xCE;
        case 'o': return (char)0xF4; case 'O': return (char)0xD4;
        case 'u': return (char)0xFB; case 'U': return (char)0xDB;
        default: break;
        }
        break;
    case ABNT2_DEAD_TREMA:
        switch (base) {
        case 'u': return (char)0xFC; case 'U': return (char)0xDC;
        default: break;
        }
        break;
    default:
        break;
    }
    /* Acento morto seguido de espaco: sai o proprio acento (como no Windows). */
    if (base == ' ') {
        switch (abnt2_dead_accent) {
        case ABNT2_DEAD_ACUTE: return '\'';
        case ABNT2_DEAD_GRAVE: return '`';
        case ABNT2_DEAD_TILDE: return '~';
        case ABNT2_DEAD_CIRC: return '^';
        default: break;
        }
    }
    return '\0';
}

static char key_to_char(uint16_t code)
{
    char base;
    char composed;

    /* AltGr: camada extra do ABNT2 (so o que a fonte de 5x7 sabe desenhar). */
    if (altgr_down) {
        switch (code) {
        case INPUT_KEY_Q: return '/';
        case INPUT_KEY_W: return '?';
        default: return '\0';
        }
    }
    base = abnt2_base_char(code);
    if (base == '\0')
        return '\0';
    if (abnt2_dead_accent != ABNT2_DEAD_NONE) {
        composed = abnt2_compose(base);
        abnt2_dead_accent = ABNT2_DEAD_NONE;
        if (composed != '\0')
            return composed;
    }
    return base;
}


/*
 * ALT+TAB: percorre SO as janelas de programas ativos -- abertas e nao
 * minimizadas. Uma janela minimizada com F5 nao e um destino valido e nao e
 * ressuscitada por engano. Como o ALT+TAB e tratado em handle_key() antes de
 * qualquer janela, o Eolita nunca engole a combinacao (o TAB continua a ser
 * do explorador, mas nao quando o ALT esta premido).
 */
static void cycle_window(void)
{
    int current;
    int step;
    int index;

    if (z_count <= 0)
        return;
    current = z_count;
    if (active_window >= 0) {
        for (index = 0; index < z_count; index++) {
            if (z_order[index] == active_window) {
                current = index;
                break;
            }
        }
    }
    /* z_order termina na janela do topo, portanto o passo vai para tras. */
    for (step = 1; step <= z_count; step++) {
        int candidate = current - step;

        while (candidate < 0)
            candidate += z_count;
        if (!windows[z_order[candidate]].minimized) {
            raise_window(z_order[candidate]);
            dirty = 1;
            return;
        }
    }
}

/*
 * Reinicio/power-off pedido pelo CTRL+ALT+DEL. O desktop corre como root a
 * partir do rc, por isso o PM_REBOOT e permitido; se falhar, fica no registo
 * e no stderr (nunca fecha o modal em silencio).
 */
/*
 * Escreve o script de reinicio na RAM (/tmp/girotron-reboot.sh) e corre-o.
 *
 * Porque um script e nao o reboot(2) directo: o reboot(2) e tratado pelo PM,
 * que manda o VFS sincronizar e desmontar tudo (do_sync + unmount_all). No
 * GiroTron ja se viu o girotron_hdc/USB a prender o VFS num pedido de I/O;
 * nesse estado o reboot nunca chega ao kernel e o ecra fica parado -- era o
 * "ctrl+alt+del nao reinicia". O script para primeiro esses servicos, cada um
 * com tempo limite (para nunca ficar preso), sincroniza e so depois pede o
 * reinicio. O registo fica em /var/run/girotron-reboot.log.
 */
static int desktop_reboot_script(const char *path)
{
    static const char script[] =
        "#!/bin/sh\n"
        "mode=\"${1:-reboot}\"\n"
        "exec >>/var/run/girotron-reboot.log 2>&1\n"
        "echo \"== reinicio pedido ($mode): $(date) ==\"\n"
        "stop_service() {\n"
        "    svc=\"$1\"\n"
        "    label=\"$2\"\n"
        "    limit=\"$3\"\n"
        "    [ -x \"$svc\" ] || return 0\n"
        "    if [ -n \"$label\" ]; then\n"
        "        /bin/service down \"$label\" &\n"
        "    else\n"
        "        /bin/service down \"$svc\" &\n"
        "    fi\n"
        "    pid=$!\n"
        "    ( sleep \"$limit\"; kill -TERM \"$pid\" 2>/dev/null; "
        "sleep 1; kill -KILL \"$pid\" 2>/dev/null ) &\n"
        "    timer=$!\n"
        "    wait \"$pid\"\n"
        "    result=$?\n"
        "    kill \"$timer\" 2>/dev/null\n"
        "    wait \"$timer\" 2>/dev/null\n"
        "    echo \"stop $svc (label=$label) exit=$result\"\n"
        "    return 0\n"
        "}\n"
        /* FECHAR SEM ESPERA e FORCAR: dispara os `service down` e, logo a seguir,
         * mata (SIGKILL) quem segura o VFS/disco -- o PM nao consegue reiniciar
         * enquanto um servico estiver preso num pedido de I/O. Depois sync e
         * reboot directo. */
        /* RESET FORCADO, SEM ESPERAR NADA (pedido 2026-12-15): dispara os
         * `service down` em fundo, mata JA' (SIGKILL) quem segura o VFS/disco
         * e chama /sbin/reboot|/sbin/poweroff de imediato -- sem sleep, sem
         * wait, sem esperar servico nenhum. O reboot continua a ser o do
         * MINIX (nao ha INT 19 a partir do desktop: e' modo real, no monitor
         * de boot, opcao 7 do menu); o que muda e' nao dar tempo ao PM para
         * ficar preso num pedido de I/O. */
        "for lbl in girotron_hdc usb_storage usbd devmand ahci_0 at_wini_0 inet; do\n"
        "    /bin/service down \"$lbl\" >/dev/null 2>&1 &\n"
        "done\n"
        "for p in $(/usr/bin/ps -e 2>/dev/null | /usr/bin/awk '$0 ~ /girotron_hdc|usb_storage|usbd|devmand|ahci|at_wini/ {print $1}'); do\n"
        "    /bin/kill -9 \"$p\" 2>/dev/null || true\n"
        "done\n"
        "sync\n"
        "case \"$mode\" in\n"
        "poweroff) echo /sbin/poweroff; /sbin/poweroff ;;\n"
        "*) echo /sbin/reboot; /sbin/reboot ;;\n"
        "esac\n"
        "echo \"aviso: /sbin/$mode nao atuou\"\n"
        "exit 1\n";
    FILE *file = fopen(path, "w");

    if (file == NULL)
        return -1;
    fputs(script, file);
    fclose(file);
    return 0;
}

static int desktop_reboot(int how)
{
    static const char script_path[] = "/tmp/girotron-reboot.sh";
    const char *mode = how == RB_POWERDOWN ? "poweroff" : "reboot";
    const char *tool = how == RB_POWERDOWN ? "/sbin/poweroff" : "/sbin/reboot";
    pid_t child;

    /* 1. CAMINHO FORCADO PRIMEIRO: o reboot(2) directo pode BLOQUEAR no PM
     *    enquanto um servico estiver preso num pedido de I/O -- e nesse caso
     *    nunca se chegava ao script (era o "ctrl+alt+del nao faz nada", nem no
     *    ENTER nem no fim dos 10 s). O pedido vai para um filho que mata os
     *    bloqueadores do VFS/disco e chama /sbin/reboot|/sbin/poweroff. */
    if (desktop_reboot_script(script_path) == 0) {
        child = fork();
        if (child == 0) {
            execl("/bin/sh", "sh", script_path, mode, (char *)NULL);
            _exit(127);
        }
        if (child > 0) {
            desktop_boot_log("%s: caminho FORCADO lancado (pid %d)",
                mode, (int)child);
            return 0;
        }
    }

    /* 2. Se o fork falhou, tentar o reboot(2) directo (pode bloquear). */
    errno = 0;
    if (reboot(how, "") == 0)
        return 0;
    desktop_boot_log("reboot(%d) directo falhou (%s)", how, strerror(errno));

    /* 3. Ultimo recurso: substituir o desktop pela ferramenta do sistema. */
    desktop_boot_log("%s: ultimo recurso, exec %s", mode, tool);
    execl(tool, tool, (char *)NULL);
    desktop_boot_log("exec %s falhou (%s)", tool, strerror(errno));
    return -1;
}

static void handle_key(const struct input_event *event)
{
    struct app_window *window;
    size_t length;
    char ch;

    /* CTRL: registar press/release (CTRL+ALT+DEL abre o reinicio). */
    if (event->code == INPUT_KEY_LEFT_CTRL ||
        event->code == INPUT_KEY_RIGHT_CTRL) {
        ctrl_down = event->value == INPUT_PRESS;
        return;
    }
    /*
     * ABNT2: o mapa de teclado precisa do estado dos modificadores (ver
     * abnt2_base_char). O Shift e o Caps Lock decidem a caixa da letra e
     * o AltGr abre a camada extra; o Alt direito conta para os dois,
     * porque em teclados ABNT2 e ele que faz de AltGr.
     */
    if (event->code == INPUT_KEY_LEFT_SHIFT ||
        event->code == INPUT_KEY_RIGHT_SHIFT) {
        shift_down = event->value == INPUT_PRESS;
        return;
    }
    if (event->code == INPUT_KEY_CAPS_LOCK) {
        if (event->value == INPUT_PRESS)
            caps_lock = !caps_lock;
        return;
    }
    if (event->code == INPUT_KEY_RIGHT_ALT) {
        altgr_down = event->value == INPUT_PRESS;
        alt_down = event->value == INPUT_PRESS;
        return;
    }
    /* Backspace cancela um acento morto pendente. */
    if (event->value == INPUT_PRESS &&
        event->code == INPUT_KEY_BACKSPACE)
        abnt2_dead_accent = ABNT2_DEAD_NONE;
    /* ALT nao faz nada sozinho, mas e preciso saber que esta premido: o
     * ALT+TAB permuta as janelas abertas. */
    if (event->code == INPUT_KEY_LEFT_ALT ||
        event->code == INPUT_KEY_RIGHT_ALT) {
        alt_down = event->value == INPUT_PRESS;
        return;
    }
    /*
     * Caixa MSX (mensagem com OK): fica ACIMA de todas as outras modais --
     * enquanto estiver aberta, so ela responde as teclas.
     */
    if (msx_key(event))
        return;
    /*
     * Modal de drivers (CTRL+ALT+U): enquanto aberta engole a entrada, tal
     * como o modal de reinicio. Fica antes dele para a modal mais recente
     * ser a que responde.
     */
    /* Modal de configuracao de internet: fica ACIMA do modal de drivers
     * para receber as teclas de edicao (digitos, TAB, ENTER, ESC). */
    if (netcfg_modal_key(event))
        return;
    if (drivers_modal_key(event))
        return;
    /* Modal de reinicio: e modal -- engole as teclas enquanto estiver aberto. */
    if (restart_modal_active) {
        if (event->value != INPUT_PRESS)
            return;
        if (event->code == INPUT_KEY_ESCAPE) {
            restart_modal_cancel();     /* cancela e reverte o monitor */
            return;
        }
        if (event->code == INPUT_KEY_TAB) {
            restart_focus = 1 - restart_focus;
            dirty = 1;
            return;
        }
        if (event->code == INPUT_KEY_ENTER) {
            restart_modal_confirm();
            return;
        }
        return;
    }
    /* Janela de configuracao do monitor (VBE): modal. */
    if (video_modal_key(event))
        return;
    /*
     * Utilitario IA (llama2): com a janela ativa, as teclas pertencem-lhe
     * (contentor de unidades, contentor de ficheiros e linha de chat).
     */
    if (active_window >= 0 && windows[active_window].open &&
        windows[active_window].app == APP_LLM) {
        llm_key(&windows[active_window], event);
        dirty = 1;
        return;
    }
    /* Status / Processos / Associacoes: janelas proprias, teclas proprias
     * (mesmo padrao do LLM; nunca no caminho do dock nem do input). */
    if (active_window >= 0 && windows[active_window].open &&
        windows[active_window].app == APP_STATUS) {
        status_key(&windows[active_window], event);
        dirty = 1;
        return;
    }
    if (active_window >= 0 && windows[active_window].open &&
        windows[active_window].app == APP_PROCS) {
        procs_key(&windows[active_window], event);
        dirty = 1;
        return;
    }
    if (active_window >= 0 && windows[active_window].open &&
        windows[active_window].app == APP_ASSOC) {
        assoc_key(&windows[active_window], event);
        dirty = 1;
        return;
    }
    if (active_window >= 0 && windows[active_window].open &&
        windows[active_window].app == APP_SHELL) {
        shell_key(&windows[active_window], event);
        dirty = 1;
        return;
    }
    /*
     * Player de audio: com a janela do Player ativa, as teclas de transporte
     * pertencem-lhe. Este bloco fica ANTES do dock de letras de proposito: o
     * dock tem foco proprio (submenu) e engoliria o espaco e as setas, que sao
     * exatamente os controlos do Player.
     */
    if (active_window >= 0 && windows[active_window].open &&
        windows[active_window].app == APP_PLAYER &&
        event->value == INPUT_PRESS &&
        (event->code == INPUT_KEY_SPACEBAR || event->code == INPUT_KEY_N ||
         event->code == INPUT_KEY_P || event->code == INPUT_KEY_S ||
         event->code == INPUT_KEY_LEFT_ARROW ||
         event->code == INPUT_KEY_RIGHT_ARROW ||
         event->code == INPUT_KEY_UP_ARROW ||
         event->code == INPUT_KEY_DOWN_ARROW)) {
        player_key(&windows[active_window], event);
        dirty = 1;
        return;
    }
    /* ATALHO: ALT+P abre o Player de audio (o dock tem a mesma letra 'P' no
     * submenu, ao lado do "Persistencia HDC"). */
    if (alt_down && event->value == INPUT_PRESS &&
        event->code == INPUT_KEY_P) {
        open_window(APP_PLAYER);
        dirty = 1;
        return;
    }
    /*
     * Tecla Windows (GUI): captura GLOBAL. Move o foco para o dock e abre
     * logo o submenu da 1a letra, para o TAB/setas navegarem os botoes. As
     * modais acima (MSX/drivers/reinicio) tem prioridade e nunca chegam
     * aqui. (O pckbd entrega 0x5B/0x5C e o usb_hid a usage 0xE3 como
     * INPUT_KEY_LEFT_GUI/RIGHT_GUI.)
     */
    if (event->code == INPUT_KEY_LEFT_GUI ||
        event->code == INPUT_KEY_RIGHT_GUI) {
        if (event->value == INPUT_PRESS) {
            active_window = -1;
            dock_focus_letter(0);
            desktop_boot_log("tecla Windows: dock em foco (submenu aberto)");
            dirty = 1;
        }
        return;
    }
    /*
     * Submenu do dock de letras: e modal enquanto estiver aberto (setas
     * movem a linha, ENTER abre, ESC fecha). Fica antes do encaminhamento
     * para as janelas, para que o Eolita nunca engula o submenu.
     */
    if (dock_menu_symbol != '\0') {
        int rows;

        if (event->value != INPUT_PRESS)
            return;
        rows = dock_letter_rows(dock_menu_symbol);
        /*
         * Setas horizontais trocam de LETRA (e o submenu segue o foco), que
         * e o "ao navegar tambem ir trocando e abrindo os submenus". As
         * verticais percorrem os programas da letra; ENTER abre o realcado.
         */
        if (event->code == INPUT_KEY_LEFT_ARROW ||
            event->code == INPUT_KEY_RIGHT_ARROW) {
            int step = event->code == INPUT_KEY_LEFT_ARROW ? -1 : 1;
            int index = dock_menu_sync();

            if (index < 0)
                index = 0;
            dock_focus_letter(index + step);
            dirty = 1;
            return;
        }
        if (event->code == INPUT_KEY_TAB) {
            /* TAB tambem percorre os botoes (letras) com o submenu aberto. */
            int index = dock_menu_sync();

            if (index < 0)
                index = 0;
            dock_focus_letter(index + 1);
            dirty = 1;
            return;
        }
        if (event->code == INPUT_KEY_UP_ARROW && rows > 0) {
            dock_menu_index = (dock_menu_index + rows - 1) % rows;
            dirty = 1;
            return;
        }
        if (event->code == INPUT_KEY_DOWN_ARROW && rows > 0) {
            dock_menu_index = (dock_menu_index + 1) % rows;
            dirty = 1;
            return;
        }
        if (event->code == INPUT_KEY_ENTER) {
            (void)dock_menu_activate();
            return;
        }
        if (event->code == INPUT_KEY_ESCAPE) {
            dock_close_menu();
            dirty = 1;
            return;
        }
        dock_close_menu();
        dirty = 1;
        return;
    }
    if (event->value != INPUT_PRESS)
        return;
    /* CTRL+ALT+DEL: abre o modal de reinicio (nada e escrito no disco). */
    if (event->code == INPUT_KEY_DELETE && ctrl_down && alt_down) {
        restart_open_modal("CTRL+ALT+DEL");
        return;
    }
    /*
     * CTRL+ALT+U: modal de drivers. Existe porque a gestao dos drivers
     * (qual HCD ficou ativo, se o teclado veio do USB ou da emulacao PS/2
     * do BIOS) nao pode depender de reiniciar o sistema para se perceber.
     */
    if (event->code == INPUT_KEY_U && ctrl_down && alt_down) {
        drivers_modal_open();
        return;
    }
    /* CTRL+ALT+N: modal de configuracao de internet (DHCP/IP estatico). */
    if (event->code == INPUT_KEY_N && ctrl_down && alt_down) {
        netcfg_modal_open();
        return;
    }
    if (event->code == INPUT_KEY_ESCAPE) {
        if (active_window >= 0 && windows[active_window].open &&
            windows[active_window].app == APP_STORAGE &&
            windows[active_window].storage_confirmation) {
            windows[active_window].storage_confirmation = 0;
            snprintf(windows[active_window].result,
                sizeof(windows[active_window].result),
                "Formatacao cancelada.");
        } else {
            if (active_window >= 0)
                close_window(active_window);
            active_window = -1;
            dock_focus_index = 0;
        }
        dirty = 1;
        return;
    }
    if (event->code == INPUT_KEY_LEFT_ARROW ||
        event->code == INPUT_KEY_RIGHT_ARROW ||
        event->code == INPUT_KEY_UP_ARROW ||
        event->code == INPUT_KEY_DOWN_ARROW) {
        if (active_window >= 0 && windows[active_window].open &&
            windows[active_window].app == APP_FILES) {
            eolite_key(&windows[active_window], active_window, event);
            return;
        }
        if (active_window >= 0 && windows[active_window].open &&
            windows[active_window].app == APP_TERMINAL) {
            terminal_scroll(&windows[active_window], event->code);
            return;
        }
        if (active_window >= 0 &&
            windows[active_window].open &&
            windows[active_window].app == APP_STORAGE &&
            !windows[active_window].storage_confirmation &&
            (event->code == INPUT_KEY_LEFT_ARROW ||
             event->code == INPUT_KEY_RIGHT_ARROW)) {
            windows[active_window].storage_tab =
                1 - windows[active_window].storage_tab;
            dirty = 1;
            return;
        }
        if (active_window >= 0 &&
            windows[active_window].open &&
            windows[active_window].app == APP_STORAGE &&
            (event->code == INPUT_KEY_UP_ARROW ||
             event->code == INPUT_KEY_DOWN_ARROW)) {
            scroll_storage_log(&windows[active_window],
                event->code == INPUT_KEY_UP_ARROW ? -1 : 1);
            dirty = 1;
            return;
        }
        if (active_window >= 0 &&
            windows[active_window].app == APP_MEMORY &&
            (event->code == INPUT_KEY_UP_ARROW ||
             event->code == INPUT_KEY_DOWN_ARROW)) {
            windows[active_window].memory_lean_mode =
                !windows[active_window].memory_lean_mode;
            dirty = 1;
            return;
        }
        if (active_window >= 0 &&
            windows[active_window].app == APP_MEMORY) {
            int direction = event->code == INPUT_KEY_LEFT_ARROW ? -1 : 1;
            windows[active_window].memory_focus =
                (enum memory_focus_target)(
                    (windows[active_window].memory_focus + direction +
                     MEMORY_FOCUS_COUNT) % MEMORY_FOCUS_COUNT);
            dirty = 1;
            return;
        }
        if (active_window >= 0) {
            active_window = -1;
            dock_focus_index = 0;
        } else if (dock_focus_index < 0) {
            dock_focus_index = 0;
        }
        /* As setas percorrem a faixa de letras do dock; a pagina acompanha o
         * foco e o submenu da letra abre logo (navegar troca de submenu). */
        if (dock_letter_count <= 0) {
            dock_focus_index = -1;
            dock_close_menu();
        } else {
            int index = dock_focus_index;

            if (index < 0)
                index = 0;
            else if (event->code == INPUT_KEY_LEFT_ARROW ||
                event->code == INPUT_KEY_UP_ARROW)
                index--;
            else
                index++;
            dock_focus_letter(index);
        }
        dirty = 1;
        return;
    }
    if (event->code == INPUT_KEY_TAB) {
        if (alt_down) {
            cycle_window();
            return;
        }
        if (active_window >= 0 && windows[active_window].open &&
            windows[active_window].app == APP_TERMINAL) {
            /* TAB percorre os botoes do console (nao desfoca a janela). */
            terminal_key(&windows[active_window], event);
            dirty = 1;
            return;
        }
        if (active_window >= 0 && windows[active_window].open &&
            windows[active_window].app == APP_FILES) {
            /* TAB pertence ao explorador: nao desfoca a janela. Troca o foco
             * entre a lista de ficheiros e o contentor das unidades (setas
             * percorrem as unidades, ENTER monta a escolhida). */
            eolite_key(&windows[active_window], active_window, event);
            dirty = 1;
            return;
        }
        if (active_window >= 0 && windows[active_window].open &&
            windows[active_window].app == APP_MEMORY) {
            windows[active_window].memory_focus =
                (enum memory_focus_target)
                    ((windows[active_window].memory_focus + 1) %
                     MEMORY_FOCUS_COUNT);
        } else if (active_window >= 0 && windows[active_window].open &&
            windows[active_window].app == APP_STORAGE &&
            !windows[active_window].storage_confirmation) {
            windows[active_window].storage_tab =
                1 - windows[active_window].storage_tab;
        } else if (active_window >= 0) {
            active_window = -1;
            /* O TAB que tira o foco da janela ja abre o submenu da 1a letra:
             * selecionar um botao do dock e abrir o submenu, num passo so. */
            dock_focus_letter(0);
        } else {
            int index = dock_focus_index + 1;

            if (dock_focus_index < 0)
                index = 0;
            /* TAB tambem selecciona: o submenu da letra abre de imediato. */
            dock_focus_letter(index);
        }
        dirty = 1;
        return;
    }
    if (active_window >= 0 && windows[active_window].open &&
        event->code == INPUT_KEY_F5 &&
        windows[active_window].app != APP_FILES) {
        /* F5 minimiza para o dock -- mas no Eolita (APP_FILES) o F5 e do
         * explorador: atualiza a listagem e grava o cache do disco. Antes
         * disto, o F5 minimizava a janela a meio de uma operacao e parecia
         * que a interface "morria". */
        dock_restore_slot = active_window;
        windows[active_window].minimized = 1;
        dock_focus_index =
            dock_letter_index_for_app(windows[active_window].app);
        if (dock_focus_index < 0)
            dock_focus_index = 0;
        dock_focus_visible();
        active_window = -1;
        dirty = 1;
        return;
    }
    if (active_window >= 0 && windows[active_window].open &&
        event->code == INPUT_KEY_F6) {
        toggle_window_maximize(active_window);
        return;
    }
    if (event->code == INPUT_KEY_ENTER && active_window < 0 &&
        dock_focus_index >= 0) {
        /* ENTER sobre uma letra abre o SUBMENU (e nao logo o programa): e
         * dentro do submenu que se escolhe a linha. */
        if (dock_focus_index >= dock_letter_count)
            dock_focus_index = dock_letter_count > 0 ? 0 : -1;
        if (dock_focus_index >= 0) {
            dock_open_menu(dock_focus_index);
            return;
        }
    }
    if (active_window < 0 || !windows[active_window].open)
        return;
    window = &windows[active_window];
    if (window->app == APP_STORAGE) {
        if (window->storage_tab == 1) {
            if (event->code == INPUT_KEY_ENTER) {
                int request_result = request_usb_start();
                if (request_result >= 0) {
                    snprintf(window->result, sizeof(window->result),
                        request_result == 0 ?
                            "Solicitacao USB enviada." :
                            "USB ja solicitado ou ativo.");
                } else {
                    int error = errno != 0 ? errno : EIO;
                    snprintf(window->result, sizeof(window->result),
                        "Falha ao solicitar USB (errno %d).", error);
                }
            }
        } else if (window->storage_confirmation) {
            ch = key_to_char(event->code);
            if (event->code == INPUT_KEY_ENTER || ch == 'y') {
                confirm_storage_format(window);
            } else if (ch == 'n') {
                window->storage_confirmation = 0;
                snprintf(window->result, sizeof(window->result),
                    "Formatacao cancelada.");
            }
        } else if (event->code == INPUT_KEY_ENTER) {
            start_storage_confirmation(window);
        }
        dirty = 1;
        return;
    }
    if (window->app == APP_FILES) {
        eolite_key(window, (int)(window - windows), event);
        return;
    }
    if (window->app == APP_TERMINAL) {
        /* F2 mantem o antigo "ABRIR CONSOLE" (console serial do GiroTron). */
        if (event->code == INPUT_KEY_F2) {
            if (launch_console() != 0)
                fprintf(stderr,
                    "GiroTron Desktop: retono do console com erro\n");
            dirty = 1;
            return;
        }
        terminal_key(window, event);
        return;
    }
    if (window->app != APP_MEMORY)
        return;
    if (event->code == INPUT_KEY_ENTER) {
        if (window->memory_focus == MEMORY_FOCUS_SEARCH) {
            window->memory_lean_mode = 0;
            run_memory_query(window);
        } else if (window->memory_focus == MEMORY_FOCUS_LEARN) {
            window->memory_lean_mode = 1;
            run_memory_lean(window);
        } else if (window->memory_lean_mode) {
            run_memory_lean(window);
        } else {
            run_memory_query(window);
        }
        dirty = 1;
    } else if (window->memory_focus == MEMORY_FOCUS_QUERY &&
        event->code == INPUT_KEY_BACKSPACE) {
        length = strlen(window->query);
        if (length > 0)
            window->query[length - 1] = '\0';
        dirty = 1;
    } else if (window->memory_focus == MEMORY_FOCUS_QUERY &&
        (ch = key_to_char(event->code)) != '\0') {
        length = strlen(window->query);
        if (length < GIROTRON_HDC_MAX_TEXT) {
            window->query[length] = ch;
            window->query[length + 1] = '\0';
            dirty = 1;
        }
    }
}

static void process_mouse_events(const struct input_event *events,
    size_t count)
{
    size_t i;
    if (count > 0) {
        mouse_event_count += (unsigned long long)count;
        dirty = 1;
    }
    for (i = 0; i < count; i++) {
        const struct input_event *event = &events[i];
        count_input_source(event, 1);
        if (event->page == INPUT_PAGE_GD &&
            (event->flags & INPUT_FLAG_REL) != 0) {
            /* Velocidade do ponteiro x2 (pedido 2026-12-15): o clamp aos
             * limites do ecra logo abaixo mantem-se igual. */
            if (event->code == INPUT_GD_X)
                cursor_x += event->value * 2;
            else if (event->code == INPUT_GD_Y)
                cursor_y -= event->value * 2;
            if (cursor_x < 0) cursor_x = 0;
            if (cursor_y < 0) cursor_y = 0;
            if (cursor_x >= (int)screen_width)
                cursor_x = (int)screen_width - 1;
            if (cursor_y >= (int)screen_height)
                cursor_y = (int)screen_height - 1;
            if (file_drag_slot >= 0 &&
                (abs(cursor_x - file_drag_x) > 5 ||
                 abs(cursor_y - file_drag_y) > 5))
                file_drag_moved = 1;
            if (dragging_window >= 0) {
                struct app_window *window = &windows[dragging_window];
                window->x = cursor_x - drag_dx;
                window->y = cursor_y - drag_dy;
                if (window->x < 0) window->x = 0;
                if (window->y < 30) window->y = 30;
            } else if (file_drag_slot < 0 && dock_hover_update()) {
                /* Rato sobre uma letra do dock: foco e (se ja havia um
                 * submenu aberto) troca para essa letra sem clique. */
                dirty = 1;
            }
            dirty = 1;
        } else if (event->page == INPUT_PAGE_BUTTON &&
            event->code == INPUT_BUTTON_1) {
            if (event->value == INPUT_PRESS) {
                file_drag_slot = -1;
                handle_click();
            } else {
                eolite_drop();
                dragging_window = -1;
            }
        }
    }
    if (count > 0) {
        screensaver_reset();
        report_input_sources();
    }
}

static int input_pipe_pending;

/*
 * O leitor filho informa backlog pelo pipe. Nao sondar /dev/kbdmux ou
 * /dev/mousemux com select de timeout zero: nesse guest, select pode ignorar
 * o timeout e prender o ciclo que desenha a interface.
 */
static int
frame_deferred(void)
{
    static int deferred;

    if (input_pipe_pending && deferred < 4) {
        deferred++;
        return 1;
    }
    deferred = 0;
    return 0;
}

/*
 * ioctl de LEITURA do framebuffer (FBIOGET_VSCREENINFO = _IOR('V', 1, ...) e
 * FBIOGET_FSCREENINFO = _IOR('V', 3, ...)).
 *
 * BUG CORRIGIDO (2026-12-20): aqui usava-se 0x80000000 (IOC_IN, o bit do
 * _IOW) nos pedidos de leitura. Em MINIX `_IOR` e' IOC_OUT = 0x40000000 e
 * `_IOW` e' IOC_IN = 0x80000000 (sys/ioccom.h), por isso o servico fb
 * respondia sempre ENOTTY (errno 25) -- o "o servico nao tem
 * FBIOGET_VSCREENINFO" que aqui estava escrito era falso: o numero e' que ia
 * com a direccao trocada. O desktop so' funcionava a 1024x768 porque caia no
 * FBIOPUT_VSCREENINFO com o MESMO modo do arranque (o servico aceita-o); em
 * qualquer outro modo (800x600, 1366x768) o PUT e' recusado com EINVAL e a
 * interface nunca abria (ensaios S32/S35: "aguardando framebuffer ... errno
 * 22: Invalid argument").
 *
 * Tenta primeiro IOC_OUT com o tamanho nativo e as variantes historicas de
 * tamanho; depois IOC_IN (compatibilidade) e a versao sem tamanho.
 */
static int fb_query(int fd, unsigned char number, void *buffer)
{
    unsigned long request;
    unsigned long size;

    request = 0x40000000UL | (0x56UL << 8) | number;
    if (ioctl(fd, request, buffer) == 0)
        return 0;
    for (size = 0; size <= 0xFF; size++) {
        request = 0x40000000UL | (size << 16) | (0x56UL << 8) | number;
        if (ioctl(fd, request, buffer) == 0)
            return 0;
    }
    request = 0x80000000UL | (0x56UL << 8) | number;
    if (ioctl(fd, request, buffer) == 0)
        return 0;
    for (size = 0; size <= 0xFF; size++) {
        request = 0x80000000UL | (size << 16) | (0x56UL << 8) | number;
        if (ioctl(fd, request, buffer) == 0)
            return 0;
    }
    request = (0x56UL << 8) | number;
    if (ioctl(fd, request, buffer) == 0)
        return 0;
    errno = ENOTTY;
    return -1;
}

static int open_framebuffer(void)
{
    struct fb_var_screeninfo variable;
    struct fb_fix_screeninfo fixed;
    unsigned char var_raw[256];
    unsigned char fix_raw[256];
    uint64_t required, pixel_storage, row_bytes;
    int fix_from_kernel = 0;
    int query_result;
    const char *stage = "abrir /dev/fb0";

    memset(var_raw, 0, sizeof(var_raw));
    memset(fix_raw, 0, sizeof(fix_raw));
    memset(&variable, 0, sizeof(variable));
    memset(&fixed, 0, sizeof(fixed));
    framebuffer_fd = open("/dev/fb0", O_RDWR);
    if (framebuffer_fd < 0)
        return -1;
    query_result = fb_query(framebuffer_fd, 1, var_raw);
    if (query_result != 0) {
        /*
         * Rede de seguranca (2026-12-20): se o FBIOGET_VSCREENINFO falhar (o
         * `fb_query` agora usa a direccao certa, IOC_OUT), le-se o modo REAL
         * pelo sys_getinfo(GET_KINFO_FRAMEBUFFER) -- o mesmo que o servico fb
         * usa -- em vez de pedir 1024x768x32 no PUT (o PUT com outro modo e'
         * recusado com EINVAL: arch_put_varscreeninfo so aceita o modo do
         * arranque).
         */
        struct minix_framebuffer_info info;
        struct fb_var_screeninfo pedido;
        int info_result;

        memset(&info, 0, sizeof(info));
        info_result = sys_getinfo(GET_KINFO_FRAMEBUFFER, &info,
            (int)sizeof(info), NULL, 0);
        desktop_boot_log("framebuffer: fb_query=%d errno=%d; kernel: r=%d "
            "magic=0x%lx %ux%u depth=%u stride=%u phys=0x%llx", query_result,
            errno, info_result, (unsigned long)info.mfi_magic,
            (unsigned)info.mfi_width, (unsigned)info.mfi_height,
            (unsigned)info.mfi_depth, (unsigned)info.mfi_stride,
            (unsigned long long)info.mfi_physaddr);
        if (info_result == 0 &&
            info.mfi_width > 0 && info.mfi_height > 0 &&
            (info.mfi_depth == 16 || info.mfi_depth == 32)) {
            memset(&pedido, 0, sizeof(pedido));
            pedido.xres = info.mfi_width;
            pedido.yres = info.mfi_height;
            pedido.xres_virtual = info.mfi_width;
            pedido.yres_virtual = info.mfi_height;
            pedido.bits_per_pixel = info.mfi_depth;
            pedido.red.offset = info.mfi_rpos;
            pedido.red.length = info.mfi_rnum;
            pedido.green.offset = info.mfi_gpos;
            pedido.green.length = info.mfi_gnum;
            pedido.blue.offset = info.mfi_bpos;
            pedido.blue.length = info.mfi_bnum;
            memcpy(var_raw, &pedido, sizeof(pedido));
            memset(&fixed, 0, sizeof(fixed));
            fixed.line_length = info.mfi_stride;
            fix_from_kernel = 1;
        } else {
            memset(&pedido, 0, sizeof(pedido));
            pedido.xres = 1024;
            pedido.yres = 768;
            pedido.bits_per_pixel = 32;
            if (ioctl(framebuffer_fd, FBIOPUT_VSCREENINFO, &pedido) != 0)
                goto fail;
            memcpy(var_raw, &pedido, sizeof(pedido));
        }
    }
    memcpy(&variable, var_raw, sizeof(variable));
    if (!fix_from_kernel) {
        if (fb_query(framebuffer_fd, 3, fix_raw) != 0) {
            /* Sem FBIOGET_FSCREENINFO: a linha e o que a resolucao/bpp implicam. */
            memset(&fixed, 0, sizeof(fixed));
            fixed.line_length = variable.xres * (variable.bits_per_pixel / 8U);
        } else {
            memcpy(&fixed, fix_raw, sizeof(fixed));
        }
    }
    /*
     * O servico fb desta imagem devolve a struct do PUT sem os bitfields RGB
     * (red/green/blue a zeros) e a validacao abaixo recusava o modo com EINVAL.
     * O framebuffer desta placa e XRGB8888 (stride 4096 a 1024 pixeis), por isso
     * assume-se 8-8-8 quando o driver nao reporta nada.
     */
    if (variable.bits_per_pixel == 32 && variable.red.length == 0 &&
        variable.green.length == 0 && variable.blue.length == 0) {
        variable.red.offset = 16;
        variable.red.length = 8;
        variable.green.offset = 8;
        variable.green.length = 8;
        variable.blue.offset = 0;
        variable.blue.length = 8;
    }
    if (variable.xres == 0 || variable.yres == 0 ||
        variable.xres > 8192 || variable.yres > 8192 ||
        (variable.bits_per_pixel != 16 &&
         variable.bits_per_pixel != 32)) {
        stage = "xres/yres/bpp";
        errno = EINVAL;
        goto fail;
    }
    if (variable.bits_per_pixel == 32) {
        if (variable.red.offset != 16 || variable.green.offset != 8 ||
            variable.blue.offset != 0 || variable.red.length != 8 ||
            variable.green.length != 8 || variable.blue.length != 8) {
            stage = "bitfields RGB 8-8-8";
            errno = EINVAL;
            goto fail;
        }
    } else if (variable.red.offset != 11 || variable.green.offset != 5 ||
        variable.blue.offset != 0 || variable.red.length != 5 ||
        variable.green.length != 6 || variable.blue.length != 5) {
        stage = "bitfields RGB 5-6-5";
        errno = EINVAL;
        goto fail;
    }
    row_bytes = (uint64_t)variable.xres *
        (variable.bits_per_pixel / 8U);
    if (fixed.line_length < row_bytes ||
        fixed.line_length % (variable.bits_per_pixel / 8U) != 0) {
        stage = "line_length";
        errno = EINVAL;
        goto fail;
    }
    required = (uint64_t)fixed.line_length * variable.yres;
    pixel_storage = (uint64_t)variable.xres * variable.yres *
        sizeof(*pixels);
    if (required == 0 || required > 64ULL * 1024 * 1024 ||
        pixel_storage == 0 || pixel_storage > 64ULL * 1024 * 1024) {
        stage = "tamanho do framebuffer";
        errno = EINVAL;
        goto fail;
    }
    framebuffer_bytes = (size_t)required;
    screen_width = variable.xres;
    screen_height = variable.yres;
    stride = screen_width * sizeof(*pixels);
    framebuffer_line_length = fixed.line_length;
    framebuffer_bits_per_pixel = variable.bits_per_pixel;
    pixels = calloc(1, (size_t)pixel_storage);
    framebuffer_output = calloc(1, framebuffer_bytes);
    if (pixels == NULL || framebuffer_output == NULL) {
        stage = "calloc";
        goto fail;
    }
    cursor_x = (int)screen_width / 2;
    cursor_y = (int)screen_height / 2;
    /* Deixa no registo o que o /dev/fb0 reportou: sem isto, um ecra preto com o
     * desktop a desenhar nao se distingue de um desktop parado (foi o que
     * aconteceu no HP EliteDesk 705 G1, 24-11-2026). */
    desktop_boot_log("framebuffer %ux%u bpp=%u linha=%u bytes=%lu "
        "(escrita por write() em /dev/fb0)", screen_width, screen_height,
        framebuffer_bits_per_pixel, framebuffer_line_length,
        (unsigned long)framebuffer_bytes);
    return 0;

fail:
    {
        int error = errno != 0 ? errno : EIO;

        /*
         * Diagnostico (2026-12-20): diz QUAL a verificacao que recusou o modo
         * e os valores lidos. Foi o que faltou no ensaio S32 (800x600): o
         * unico rasto era "errno 22" e nao se sabia se o problema era o
         * servico fb, o kernel ou a validacao daqui.
         */
        desktop_boot_log("framebuffer recusado (%s): %ux%u bpp=%u rgb=%u:%u/"
            "%u:%u/%u:%u linha=%u query=%d kernel=%d errno=%d", stage,
            (unsigned)variable.xres, (unsigned)variable.yres,
            (unsigned)variable.bits_per_pixel,
            (unsigned)variable.red.offset, (unsigned)variable.red.length,
            (unsigned)variable.green.offset, (unsigned)variable.green.length,
            (unsigned)variable.blue.offset, (unsigned)variable.blue.length,
            (unsigned)fixed.line_length, query_result, fix_from_kernel,
            error);
        close_framebuffer();
        errno = error;
    }
    return -1;
}

/*
 * Arranque da rede -- uma vez, DEPOIS do primeiro frame.
 *
 * O `rc` nao pode fazer isto: em arranque o RS esta saturado pelos workers do
 * USB/HDC e o `service up /service/e1000` ficou preso (visto no ui11: a maquina
 * parou em "rede: a testar /service/e1000"). Depois do desktop o sistema esta
 * calmo e o mesmo comando responde em menos de 1 s.
 *
 * Corre num filho, com stdout/stderr para /var/run/girotron-net.log: o desktop
 * nunca espera pela rede (R3) e o estado fica publicado para a sonda.
 */
static void net_activate(void)
{
    pid_t child;

    /* O script arbitra cliques concorrentes com mkdir atomico. Nao escrever
     * estado aqui: um segundo clique nao pode apagar o resultado do primeiro.
     * O congelamento observado ao ativar a rede ainda exige diagnostico no HP;
     * o script rs.inet consultado nao demonstra um reboot direto. */
    /* Lock pendente de uma tentativa anterior: se ja' estiver velho (>120 s),
     * remove-o. Sem isto, uma vez morto o netinit, TODOS os `rede` seguintes
     * ficavam em silencio (o pedido do utilizador). */
    {
        struct stat lock;

        if (stat("/var/run/girotron-net.lock", &lock) == 0) {
            if (time(NULL) - lock.st_mtime > 120)
                (void)rmdir("/var/run/girotron-net.lock");
            else {
                desktop_boot_log("rede: pedido ignorado (ativacao ja em "
                    "curso, lock de %ld s)",
                    (long)(time(NULL) - lock.st_mtime));
                return;
            }
        }
    }
    /* INET MANUAL (2026-12-01): ativa a pedido -- marca a politica,
     * corre o netinit num filho; o script publica o estado (R3). */
    {
        int fd = open("/etc/girotron-net-enable", O_WRONLY | O_CREAT, 0644);

        if (fd >= 0)
            close(fd);
    }
    child = fork();
    if (child < 0) {
        fprintf(stderr, "GiroTron: nao foi possivel ativar rede: %s\n",
            strerror(errno));
        return;
    }
    if (child != 0)
        return;                  /* pai segue; sem rede o desktop vive na mesma */
    {
        int log = open("/var/run/girotron-net.log",
            O_WRONLY | O_CREAT | O_APPEND, 0644);

        if (log >= 0) {
            (void)dup2(log, STDOUT_FILENO);
            (void)dup2(log, STDERR_FILENO);
            if (log > STDERR_FILENO)
                close(log);
        }
    }
    /*
     * Marca de PEDIDO EXPLICITO (2026-12-20): o /etc/girotron-netinit recusa
     * qualquer ativacao sem esta variavel, para a rede nunca arrancar na
     * inicializacao (o net_auto do rc.local, um clique esquecido, etc.). Este
     * e' o unico caminho que a define: comando `inet`/`rede` no console, botao
     * INET do modal de drivers e APLICAR do modal de internet.
     */
    (void)setenv("GIROTRON_NET_REQUEST", "1", 1);
    execl("/bin/sh", "sh", "/etc/girotron-netinit", (char *)NULL);
    fprintf(stderr, "GiroTron: exec netinit falhou: %s\n", strerror(errno));
    _exit(127);
}

static void publish_desktop_ready(void)
{
    int fd = open("/var/run/girotron.desktop.ready",
        O_WRONLY | O_CREAT | O_TRUNC, 0644);

    if (fd < 0) {
        fprintf(stderr, "GiroTron Desktop: nao foi possivel publicar "
            "prontidao: %s\n", strerror(errno));
        return;
    }
    if (close(fd) != 0) {
        fprintf(stderr, "GiroTron Desktop: erro fechando marcador de "
            "prontidao: %s\n", strerror(errno));
        return;
    }
    fprintf(stderr, "GiroTron Desktop: pronto em %ux%u\n",
        screen_width, screen_height);
}

/* GiroTron: rasto do ciclo do desktop para localizar um bloqueio interno.
 * O sys_outb(0xe9) (debugcon) nao esta disponivel para um comando de
 * utilizador, pelo que o canal e o stderr, que o rc redireciona para
 * /var/run/girotron-desktop.log (RAM, extraivel por QMP pmemsave). O marcador
 * "begin" sem o "end"/proximo "begin" seguinte identifica a rotina que prende o
 * ciclo. Limitado para nao encher o ficheiro quando o ciclo esta saudavel.
 *
 * DESLIGADO POR OMISSAO (2026-12-12): cada marcador e' uma escrita no VFS (que
 * no MINIX e' um servidor unico) e o ciclo faz ~20 por iteracao a 20 Hz. Para
 * diagnosticar, `export GIROTRON_DESKTOP_TRACE=1` no /usr/etc/rc.local antes de
 * lancar o desktop; sem isso o rasto nao escreve nada. */
static int loop_trace_enabled = -1;
static void loop_trace(const char *stage)
{
    if (loop_trace_enabled < 0) {
        const char *flag = getenv("GIROTRON_DESKTOP_TRACE");

        loop_trace_enabled = (flag != NULL && flag[0] == '1') ? 1 : 0;
    }
    if (!loop_trace_enabled || loop_trace_iter > 3000)
        return;
    fprintf(stderr, "GT_LOOP iter=%ld %s\n", loop_trace_iter, stage);
    fflush(stderr);
}

/*
 * GiroTron: leitor de entrada num processo FILHO (2026-12-08).
 *
 * O ciclo principal prendia no select()/read() do /dev/kbdmux quando o
 * servico/mux de entrada nao respondia a prontidao (ignorava o timeout de
 * 50 ms): a interface congelava e o relogio da barra parava (o vestigio).
 * A leitura passa para um filho que pode bloquear a vontade; o filho entrega
 * os eventos num pipe e o ciclo principal le o pipe em modo nao-bloqueante (o
 * pipe honra O_NONBLOCK), pelo que o ciclo NUNCA prende. Se o filho bloquear
 * (input preso), o rasto GT_LOOP mostra em que ponto.
 */
static int input_pipe_read_fd = -1;
static pid_t input_reader_pid = -1;

static void send_input_frame(int write_fd, unsigned char source,
    const struct input_event *event)
{
    unsigned char frame[1 + sizeof(struct input_event)];
    ssize_t written;

    frame[0] = source;
    memcpy(frame + 1, event, sizeof(*event));
    written = write(write_fd, frame, sizeof(frame));
    (void)written;    /* pipe cheio/erro: descarta; o filho nunca bloqueia */
}

/* Filho do leitor de entrada: reabre os dispositivos DEPOIS do fork.
 *
 * O pai abre /dev/kbdmux e /dev/mousemux (O_NONBLOCK) ANTES de o servidor
 * `input` existir -- no arranque o rc so o lanca apos o marcador
 * girotron.desktop.ready, e o desktop abre a entrada logo a seguir ao
 * primeiro frame. Um fd aberto antes do servidor ficar de pe pode nunca
 * ficar pronto, e o select() deste filho ficava mudo para sempre: a
 * interface aparecia e teclado/rato nao respondiam (era o defeito no HP
 * real, que nao e do boot: a emulacao PS/2 do BIOS morre quando o worker
 * USB toma o controlador, e os fds herdados nunca mais acordam).
 *
 * Aqui o filho FECHA os fds herdados e reabre os dispositivos ele proprio,
 * sem O_NONBLOCK (pode bloquear: e para isso que e um filho). Reabre tambem
 * quando o select() fica mudo por 30 ciclos seguidos (30 s sem um evento =
 * fd herdado de um servidor que entretanto morreu) ou quando o select()
 * devolve erro. Assim a entrada volta sem reiniciar o desktop -- o
 * try_reopen_input_devices() do pai so trata de fds fechados (< 0) e nunca
 * alcancava este caso. O pipe para o pai continua o unico caminho de
 * eventos, e o ciclo principal nunca bloqueia. */
static int input_idle_cycles;

static void input_reader_reopen_devices(void)
{
    if (keyboard_fd >= 0) {
        (void)close(keyboard_fd);
        keyboard_fd = -1;
    }
    if (mouse_fd >= 0) {
        (void)close(mouse_fd);
        mouse_fd = -1;
    }
    keyboard_fd = open("/dev/kbdmux", O_RDONLY);
    mouse_fd = open("/dev/mousemux", O_RDONLY);
    input_idle_cycles = 0;
}

static void input_reader_loop(int write_fd)
{
    struct input_event events[INPUT_BATCH];
    int flags = fcntl(write_fd, F_GETFL, 0);

    if (flags >= 0)
        (void)fcntl(write_fd, F_SETFL, flags | O_NONBLOCK);
    input_reader_reopen_devices();
    for (;;) {
        fd_set read_set;
        struct timeval tick;
        int max_fd = -1;
        int ready;
        size_t i;
        size_t count;

        loop_trace("child select begin");
        FD_ZERO(&read_set);
        if (keyboard_fd >= 0) {
            FD_SET(keyboard_fd, &read_set);
            max_fd = keyboard_fd;
        }
        if (mouse_fd >= 0) {
            FD_SET(mouse_fd, &read_set);
            if (mouse_fd > max_fd)
                max_fd = mouse_fd;
        }
        tick.tv_sec = 1;
        tick.tv_usec = 0;
        if (max_fd < 0) {
            usleep(200000);
            input_reader_reopen_devices();
            continue;
        }
        ready = select(max_fd + 1, &read_set, NULL, NULL, &tick);
        loop_trace("child select returned");
        if (ready < 0) {
            if (errno == EINTR)
                continue;
            loop_trace("child select error");
            input_reader_reopen_devices();
            continue;
        }
        if (ready == 0) {
            /* 30 s sem um unico evento: os fds herdados estao mudos (o
             * servidor input que os criou ja nao esta de pe). Reabre e
             * volta a esperar, em vez de esperar para sempre. */
            if (++input_idle_cycles >= 30)
                input_reader_reopen_devices();
            continue;
        }
        input_idle_cycles = 0;
        if (keyboard_fd >= 0 && FD_ISSET(keyboard_fd, &read_set)) {
            ssize_t bytes;
            loop_trace("child kbd read begin");
            bytes = read(keyboard_fd, events, sizeof(events));
            loop_trace("child kbd read returned");
            if (bytes > 0) {
                count = (size_t)bytes / sizeof(events[0]);
                for (i = 0; i < count; i++)
                    send_input_frame(write_fd, 1, &events[i]);
            }
        }
        if (mouse_fd >= 0 && FD_ISSET(mouse_fd, &read_set)) {
            ssize_t bytes;
            loop_trace("child mouse read begin");
            bytes = read(mouse_fd, events, sizeof(events));
            loop_trace("child mouse read returned");
            if (bytes > 0) {
                count = (size_t)bytes / sizeof(events[0]);
                for (i = 0; i < count; i++)
                    send_input_frame(write_fd, 2, &events[i]);
            }
        }
    }
}

static int start_input_reader(void)
{
    int fds[2];
    pid_t pid;
    int flags;

    if (keyboard_fd < 0 && mouse_fd < 0)
        return -1;
    if (pipe(fds) != 0) {
        fprintf(stderr, "GiroTron Desktop: pipe de entrada falhou: %s\n",
            strerror(errno));
        return -1;
    }
    pid = fork();
    if (pid < 0) {
        fprintf(stderr, "GiroTron Desktop: fork leitor de entrada falhou: "
            "%s\n", strerror(errno));
        close(fds[0]);
        close(fds[1]);
        return -1;
    }
    if (pid == 0) {
        close(fds[0]);
        input_reader_loop(fds[1]);
        _exit(0);
    }
    close(fds[1]);
    input_reader_pid = pid;
    input_pipe_read_fd = fds[0];
    flags = fcntl(input_pipe_read_fd, F_GETFL, 0);
    if (flags >= 0)
        (void)fcntl(input_pipe_read_fd, F_SETFL, flags | O_NONBLOCK);
    /* O filho passa a ser o dono dos fds do mux; o pai le o pipe. */
    if (keyboard_fd >= 0) {
        close(keyboard_fd);
        keyboard_fd = -1;
    }
    if (mouse_fd >= 0) {
        close(mouse_fd);
        mouse_fd = -1;
    }
    fprintf(stderr, "GiroTron Desktop: leitor de entrada no filho %d; "
        "o ciclo le o pipe (nunca bloqueia)\n", (int)pid);
    return 0;
}

static int drain_input_pipe(void)
{
    size_t frames = 0;
    int read_any = 0;

    if (input_pipe_read_fd < 0)
        return 0;
    for (;;) {
        unsigned char frame[1 + sizeof(struct input_event)];
        struct input_event event;
        ssize_t bytes;

        bytes = read(input_pipe_read_fd, frame, sizeof(frame));
        if (bytes == 0) {
            fprintf(stderr, "GiroTron Desktop: leitor de entrada fechou "
                "o pipe; retomando leitura direta\n");
            desktop_boot_log("leitor de entrada fechou o pipe; retomando "
                "leitura direta");
            close(input_pipe_read_fd);
            input_pipe_read_fd = -1;
            input_reader_pid = -1;
            input_failed = 1;
            input_retry_last = time(NULL);
            input_pipe_pending = 0;
            dirty = 1;
            return read_any;
        }
        if (bytes < 0) {
            if (errno == EAGAIN || errno == EINTR) {
                input_pipe_pending = 0;
                return read_any;
            }
            {
                int error = errno;

                fprintf(stderr, "GiroTron Desktop: erro lendo pipe de "
                    "entrada (errno %d: %s); retomando leitura direta\n",
                    error, strerror(error));
                desktop_boot_log("erro lendo pipe de entrada (errno %d: %s); "
                    "retomando leitura direta", error, strerror(error));
                close(input_pipe_read_fd);
                input_pipe_read_fd = -1;
                input_reader_pid = -1;
                input_failed = 1;
                input_retry_last = time(NULL);
                input_pipe_pending = 0;
                dirty = 1;
                return read_any;
            }
        }
        if ((size_t)bytes < sizeof(frame)) {
            fprintf(stderr, "GiroTron Desktop: quadro parcial no pipe de "
                "entrada; descartado\n");
            desktop_boot_log("quadro parcial no pipe de entrada; descartado");
            input_pipe_pending = 0;
            return read_any;
        }
        read_any = 1;
        memcpy(&event, frame + 1, sizeof(event));
        screensaver_reset();
        if (frame[0] == 2) {
            count_input_source(&event, 1);
            process_mouse_events(&event, 1);
        } else {
            keyboard_event_count++;
            count_input_source(&event, 0);
            handle_key(&event);
        }
        dirty = 1;
        if (++frames >= INPUT_BATCH) {
            input_pipe_pending = 1;
            return read_any;
        }
    }
}

/*
 * A sonda de volumes do arranque so' arranca com a ENTRADA VIVA (2026-12-16) E
 * com a FASE PESADA DO RC TERMINADA (2026-12-17).
 *
 * Chamada a cada iteracao do ciclo (eolite_job_poll). Enquanto o utilizador nao
 * tiver dado um evento de teclado ou rato -- e o prazo de seguranca nao tiver
 * passado -- nao se faz nem um `open()` a um no de dispositivo no processo do
 * desktop nem se lanca o filho da sonda. Era a sonda a correr cedo que punha os
 * pedidos ao devman a' frente da publicacao de /dev/kbdmux e /dev/mousemux pelo
 * servidor `input` (ver eolite_diag_autorun), deixando o GiroTron sem teclado e
 * sem rato no PC real.
 *
 * PORQUE TAMBEM ESPERA PELO RC: depois do primeiro frame o rc.local ainda faz a
 * fase pesada do arranque -- start_keyboard_services(), PCI/HDAudio e a tomada
 * do disco pelo at_wini/ahci, que e' quem monta as particoes do HD. O VFS do
 * MINIX 3.3 e' um servidor unico: enquanto essa fase corre, qualquer leitura de
 * ficheiro (ou escrita no /dev/fb0) de qualquer processo espera. Se a sonda
 * (que abre cada `cNdMpK` e monta FAT/NTFS) arrancar no primeiro evento do
 * rato, ela entra exactamente nessa fase -- era a "lentidao logo apos a
 * interface" que so' desaparecia quando as particoes montavam e o audio
 * terminava de ser tentado, com o teclado e o rato instaveis enquanto durava.
 *
 * O veredicto do disco e' o MESMO que o proprio rc usa para seguir em frente
 * (rc.local, espera do HDC em start_hdc_startup):
 *   /var/run/girotron-hdc-boot.status = ativo|desativado*|indisponivel*|
 *                                       tempo esgotado*
 * Sem esse ficheiro (imagem sem este rc), vale o prazo de entrada de sempre.
 */
enum {
    EOLITE_RC_VERDICT_NONE = 0,   /* sem ficheiro de estado do rc */
    EOLITE_RC_VERDICT_PENDING,    /* aguardando/iniciando (fase pesada a correr) */
    EOLITE_RC_VERDICT_FINAL       /* ativo/desativado/indisponivel/esgotado */
};

static int eolite_status_is_rc_verdict(const char *text)
{
    return strncmp(text, "ativo", 5) == 0 ||
        strncmp(text, "desativado", 10) == 0 ||
        strncmp(text, "indisponivel", 12) == 0 ||
        strncmp(text, "tempo esgotado", 14) == 0;
}

/*
 * Le o veredicto do disco, no maximo uma vez por segundo (o ciclo corre a
 * ~200 ms e nao vale a pena ler /var/run em cada iteracao -- cada leitura e'
 * VFS).
 *
 * Os dois ficheiros que o rc escreve sao considerados em conjunto: basta UM
 * deles ter veredicto final. Motivo medido em QEMU (2026-12-17): o worker do
 * HDC sai com 239 e deixa `girotron-hdc-boot.status` em `aguardando`, enquanto
 * `girotron-at-wini.status` ja' diz `ativo` (o serial mostra
 * `iniciando at_wini: ativo` e `iniciando ahci: ativo` DEPOIS de
 * `HDAudio ativo`). Exigir os dois prendia a sonda ate' ao tecto sem motivo.
 */
static int eolite_rc_disk_verdict(void)
{
    static int cached_verdict = EOLITE_RC_VERDICT_NONE;
    static time_t cached_at = (time_t)-1;
    char hdc[64];
    char at_wini[64];
    time_t now = time(NULL);

    if (cached_at != (time_t)-1 && now != (time_t)-1 && now == cached_at)
        return cached_verdict;
    cached_at = now;
    hdc[0] = '\0';
    at_wini[0] = '\0';
    read_status_component("/var/run/girotron-hdc-boot.status", hdc,
        sizeof(hdc));
    read_status_component("/var/run/girotron-at-wini.status", at_wini,
        sizeof(at_wini));
    if (eolite_status_is_rc_verdict(hdc) ||
            eolite_status_is_rc_verdict(at_wini))
        cached_verdict = EOLITE_RC_VERDICT_FINAL;
    else if (hdc[0] != '\0' || at_wini[0] != '\0')
        cached_verdict = EOLITE_RC_VERDICT_PENDING;
    else
        cached_verdict = EOLITE_RC_VERDICT_NONE;
    return cached_verdict;
}

static void eolite_boot_scan_poll(void)
{
    time_t now = time(NULL);
    int input_alive = keyboard_event_count > 0 || mouse_event_count > 0;
    int verdict;
    long elapsed;

    if (eolite_boot_scan_done)
        return;
    if (eolite_diag_autorun) {
        /* Outro caminho (F5, Eolita, comando do console) ligou a sonda. */
        eolite_boot_scan_done = 1;
        return;
    }
    if (now == (time_t)-1 || desktop_boot_stamp == (time_t)0)
        return;
    elapsed = (long)(now - desktop_boot_stamp);
    if (elapsed < 0)
        elapsed = 0;
    /* 1. Entrada publicada (ou prazo de seguranca). */
    if (!input_alive && elapsed < (long)EOLITE_BOOT_SCAN_DELAY)
        return;
    /*
     * 2. Fase do rc terminada. "PENDING" = o rc ja' escreveu o estado e ainda
     *    nao deu veredicto (a tomar o disco / a montar / a tentar o audio):
     *    espera-se. Sem ficheiro nenhum (imagem antiga) nao ha o que esperar.
     */
    verdict = eolite_rc_disk_verdict();
    if (verdict == EOLITE_RC_VERDICT_PENDING &&
            elapsed < (long)EOLITE_BOOT_SCAN_WAIT_MAX)
        return;
    eolite_diag_autorun = 1;
    eolite_boot_scan_done = 1;
    /* Arranque = recenseamento de NOMES apenas (2026-12-20): as particoes do
     * HD nao sao abertas/montadas/medidas aqui -- so' ao clique (botao
     * esquerdo) na unidade ou no F5. Ver eolite_diag_full/eolite_diag_target. */
    eolite_diag_full = 0;
    eolite_diag_target[0] = '\0';
    eolite_scan_sources();
    dirty = 1;
    fprintf(stderr, "GiroTron Desktop: sonda de volumes lancada (teclado=%llu "
        "rato=%llu eventos, rc=%s, %ld s)\n", keyboard_event_count,
        mouse_event_count,
        verdict == EOLITE_RC_VERDICT_FINAL ? "disco pronto" :
        verdict == EOLITE_RC_VERDICT_PENDING ? "sem veredicto (prazo)" :
        "sem ficheiro de estado", elapsed);
    desktop_boot_log("Eolita: sonda de volumes lancada com a entrada ja' "
        "publicada (teclado=%llu rato=%llu eventos, rc=%s, %ld s)",
        keyboard_event_count, mouse_event_count,
        verdict == EOLITE_RC_VERDICT_FINAL ? "disco pronto" :
        verdict == EOLITE_RC_VERDICT_PENDING ? "sem veredicto (prazo)" :
        "sem ficheiro de estado", elapsed);
}

static volatile sig_atomic_t desktop_alarm_fired;

static void desktop_alarm_handler(int signal_number)
{
    (void)signal_number;
    desktop_alarm_fired = 1;
}

/*
 * desktop_tick_wait() saiu (2026-12-18). Era um pause() ate ao alarm(1) -- um
 * SEGUNDO de espera -- usado em dois sitios do ciclo: sem descritores de
 * entrada e na primeira leitura vazia de um select que acordou "pronto".
 * Com o kbdmux/mousemux a abrir mais tarde (o rc so arranca /service/input
 * depois do primeiro frame) o ciclo ficava a 1 Hz -- o vigia mostrava
 * iteracoes/s=1 e loop_lentas=4 -- e a interface parecia instavel. Os dois
 * sitios passaram a usar a cadencia do resto do ciclo:
 *     usleep(RESTART_TICK_MS * 1000);   (50 ms)
 *     desktop_idle_tick();
 * O alarm(1) continua a interromper o select() onde ele e' usado.
 */

static void desktop_idle_second(void)
{
    unsigned int ticks;
    unsigned int ticks_per_second =
        (1000U + RESTART_TICK_MS - 1U) / RESTART_TICK_MS;

    for (ticks = 0; ticks < ticks_per_second; ticks++)
        desktop_idle_tick();
}

int girotron_desktop(void)
{
    int running = 1;
    struct sigaction alarm_action;
    int ready_notified = 0;
    int keyboard_event_reported = 0;
    int keyboard_idle_reported = 0;
    long keyboard_idle_last_report = 0;
    char input_status[64];
    char pckbd_status[64];
    time_t desktop_start_time;

    memset(&alarm_action, 0, sizeof(alarm_action));
    alarm_action.sa_handler = desktop_alarm_handler;
    alarm_action.sa_flags = 0;
    sigemptyset(&alarm_action.sa_mask);
    if (sigaction(SIGALRM, &alarm_action, NULL) != 0) {
        fprintf(stderr, "GiroTron Desktop: nao foi possivel instalar "
            "o timer da interface: %s\n", strerror(errno));
        return -1;
    }

    desktop_frames = 0;
    desktop_idle_ticks = 0;
    desktop_empty_readiness_count = 0;
    if (wait_for_desktop_devices() != 0)
        goto fail;
    /* (2026-12-21) A senha de arranque e' confirmada no monitor, antes do menu
     * de opcoes de inicializacao (girotron_pass_gate em boot2.c): a interface
     * entra directamente, sem ecra de bloqueio. */
    fill_rect(0, 0, (int)screen_width, (int)screen_height,
        rgb(219, 234, 254));
    if (flush_framebuffer() != 0) {
        desktop_boot_log("erro ao limpar o framebuffer antes da interface: %s",
            strerror(errno));
        goto fail;
    }
    desktop_start_time = time(NULL);
    /* Instante do arranque da interface: prazo de seguranca da sonda de
     * volumes (eolite_boot_scan_poll). */
    desktop_boot_stamp = desktop_start_time;
    read_status_component("/var/run/girotron-input.status",
        input_status, sizeof(input_status));
    read_status_component("/var/run/girotron-pckbd.status",
        pckbd_status, sizeof(pckbd_status));
    fprintf(stderr, "GiroTron Desktop: input=%s; pckbd=%s\n",
        input_status[0] != '\0' ? input_status : "desconhecido",
        pckbd_status[0] != '\0' ? pckbd_status : "desconhecido");
    /* A faixa de letras e montada antes de abrir a primeira janela (que conta
     * como uso), mas o ficheiro de uso so e lido DEPOIS do primeiro frame
     * estar no ecra: a primeira pintura nao pode depender de stdio. */
    dock_rebuild_letters();
    /* Arranque por omissao na janela de boas-vindas (APP_HOME). O Utilitario IA
     * (dock "A") e' aberto pelo utilizador, apenas a partir do dock. */
    /* Arranque por omissao na janela de boas-vindas (APP_HOME). O Utilitario IA
     * (dock "A") e' aberto pelo utilizador, apenas a partir do dock. */
    open_window(APP_HOME);

    /*
     * ORDEM DE ARRANQUE (2026-11-29, revista em 2026-12-16).
     *
     * O modo VBE e posto em wait_for_desktop_devices()/open_framebuffer().
     * Entre esse instante e a primeira pintura so pode haver contas e
     * desenho: um open() lento -- ou preso a espera do servidor de entrada
     * enquanto o usbd toma as portas ao BIOS -- deixava o ecra preto sem
     * interface, e era o que obrigava a teclar para a interface aparecer.
     * O primeiro frame sai sempre, com ou sem teclado/rato.
     *
     * Logo a seguir ao frame abre-se a ENTRADA (teclado e rato), que passou a
     * ser o PRIMEIRO servico a arrancar -- ver o bloco "ENTRADA PRIMEIRO"
     * abaixo. A entrada e best esforco: se falhar, o ciclo volta a tenta-la
     * (try_reopen_input_devices()) e a interface nunca depende dela.
     */
    dirty = 1;
    draw_desktop();
    if (flush_framebuffer() != 0) {
        desktop_boot_log("erro ao escrever o primeiro frame: %s",
            strerror(errno));
        fprintf(stderr, "GiroTron Desktop: erro ao desenhar: %s\n",
            strerror(errno));
        goto fail;
    }
    desktop_frames++;
    dirty = 0;
    desktop_boot_log("primeiro frame escrito no framebuffer ANTES de abrir "
        "a entrada (kbdmux e mousemux ainda fechados)");
    publish_desktop_ready();
    ready_notified = 1;
    /*
     * INET so MANUAL (2026-12-01): o inet ja NAO arranca sozinho no boot.
     * E ativado pelo botao "ATIVAR INET" no modal de drivers (CTRL+ALT+U)
     * ou pelo comando `inet` no console. Ver net_activate().
     */

    /*
     * ENTRADA PRIMEIRO (teclado e rato) -- 2026-12-16.
     *
     * A interface ja esta no ecra (o primeiro frame foi escrito acima), logo
     * a entrada e o PRIMEIRO servico a arrancar: o teclado e o rato sao o que
     * o utilizador usa para tudo e nao podem esperar por mais nada.
     *
     * Antes, a entrada so abria no fim do arranque -- depois dos icones do
     * ambiente de trabalho, da contagem de uso, do som e do varrimento do
     * Eolita -- e quem teclasse cedo ficava ate ao fim desse varrimento sem
     * resposta. Agora tudo isso corre DEPOIS de a entrada estar ativa.
     *
     * O primeiro frame continua a sair ANTES de abrir a entrada (regra de
     * 2026-11-29, ver "ORDEM DE ARRANQUE" acima): o open() do mux pode
     * prender a espera do servidor de entrada -- quando o usbd toma as portas
     * ao BIOS -- e a interface nunca pode depender disso para aparecer.
     */
    (void)open_input_devices();
    /* O leitor de entrada passa para um filho; o ciclo principal le o pipe
     * e nunca bloqueia no /dev/kbdmux. */
    (void)start_input_reader();

    /*
     * Servicos menos criticos, ja com a entrada a responder: icones do
     * ambiente de trabalho, contagem de uso do dock, estado do som e o
     * volume guardado.
     *
     * O audio continua a ser A PEDIDO (icone SOM, PLAY no Player ou comando
     * do console -> som_activate()): nunca se arranca um servico de som no
     * arranque, porque isso coincide com a tomada do disco pelo at_wini/ahci
     * e parte as unidades do HD real.
     *
     * SOM DE ABERTURA (2026-12-19): removido. O WAV girotron-startup.wav ja'
     * nao toca no arranque -- o arranque fica em silencio e o audio so' sai
     * quando o utilizador carrega em SOM/PLAY (menos um open() a /dev/audio
     * durante a montagem das unidades).
     */
    desktop_icons_rescan();
    dock_usage_load();
    som_volume_load();
    som_volume_apply();
    som_status_load();
    idle_status_publish();

    /*
     * Eolita: fontes e montagem. A lista nasce aqui (RAM-disk e ambiente de
     * trabalho, fontes MINIX, sem um unico open() a um no de dispositivo); a
     * sonda de volumes (filho) so' arranca quando a entrada estiver publicada
     * (eolite_boot_scan_poll, no ciclo). Ver eolite_diag_autorun: a sonda a
     * correr cedo punha os opens de /dev em fila a' frente da publicacao de
     * /dev/kbdmux e /dev/mousemux e deixava a interface sem teclado e sem rato.
     */
    {
        /*
         * A sonda de volumes (filho) esta' DESLIGADA neste ponto
         * (eolite_diag_autorun = 0). O rc so' arranca /service/input e
         * /service/pckbd depois do marcador girotron.desktop.ready, e o filho
         * da sonda (que percorre /dev e faz open() a nos de bloco) punha esses
         * pedidos ao devman a' frente da publicacao de /dev/kbdmux e
         * /dev/mousemux -- era isso que deixava o GiroTron SEM teclado e SEM
         * rato no PC real. Quem liga a sonda e' eolite_boot_scan_poll(), no
         * ciclo, com a entrada ja' a responder. Aqui nasce so' a lista MINIX
         * (RAM-disk e ambiente de trabalho), sem um unico open() a um no de
         * dispositivo.
         */
        eolite_diag_autorun = 0;
        eolite_scan_sources();
        eolite_verify_volumes();
    }
    dirty = 1;
    printf("GiroTron Desktop ativo em %ux%u. Feche janelas sem sair da "
        "interface; desligar/reiniciar e pelo icone da barra.\n",
        screen_width, screen_height);
    fprintf(stderr, "GiroTron Desktop: use TAB/setas, ENTER e ESC; "
        "a janela inicial esta ativa\n");

    while (running) {
        fd_set read_set;
        struct timeval timeout;
        struct input_event events[INPUT_BATCH];
        int max_fd;
        int ready;
        int input_event_read = 0;

        loop_trace_iter++;
        /* Vigia: periodo desde a iteracao anterior (50 ms em repouso). */
        watchdog_note_iteration();
        loop_trace("begin");
        /*
         * ENTRADA PRIMEIRO (teclado e rato) -- 2026-12-16. O teclado e o rato
         * sao tratados no inicio de cada iteracao, antes de qualquer outro
         * servico: a resposta ao utilizador fica presa so a cadencia do ciclo
         * (~50 ms) e nao a soma dos polls que vinham a frente (relogio, USB,
         * consola, IA, som, ...). Era aqui que uma tecla podia esperar por um
         * ciclo inteiro de trabalho antes de chegar a janela.
         */
        loop_trace("input pipe begin");
        {
            struct timeval s0, s1;

            gettimeofday(&s0, NULL);
            input_event_read = drain_input_pipe();
            gettimeofday(&s1, NULL);
            watchdog_note_section(WATCHDOG_SEC_INPUT,
                watchdog_ms_since(&s0, &s1));
        }
        loop_trace("input pipe end");
        loop_trace("refresh_product_status begin");
        {
            struct timeval s0, s1;

            gettimeofday(&s0, NULL);
            if (refresh_product_status())
                dirty = 1;
            gettimeofday(&s1, NULL);
            watchdog_note_section(WATCHDOG_SEC_PRODUTO,
                watchdog_ms_since(&s0, &s1));
        }
        loop_trace("refresh_product_status end");
        /* A contagem de uso do dock e gravada fora do caminho do desenho e
         * so quando muda (pequeno ficheiro em /var/run). */
        if (dock_use_dirty && dock_usage_loaded)
            dock_usage_save();
        loop_trace("refresh_storage_diagnostics begin");
        /* So' com a janela de registos aberta (ver storage_window_open). */
        if (storage_window_open() && refresh_storage_diagnostics())
            dirty = 1;
        loop_trace("refresh_storage_diagnostics end");
        /* O relogio da barra de tarefas (o texto muda a cada segundo). A sonda
         * deixou de ter filho no ciclo do desktop: o comando `sonda` do console
         * lanca o binario /usr/bin/sonda e o console_poll/console_reap tratam
         * dele como de qualquer comando externo. */
        loop_trace("taskbar_clock_tick begin");
        {
            struct timeval s0, s1;

            gettimeofday(&s0, NULL);
            if (taskbar_clock_tick())
                dirty = 1;
            gettimeofday(&s1, NULL);
            watchdog_note_section(WATCHDOG_SEC_RELOGIO,
                watchdog_ms_since(&s0, &s1));
        }
        loop_trace("taskbar_clock_tick end");
        loop_trace("poll_usb_detection begin");
        {
            struct timeval s0, s1;

            gettimeofday(&s0, NULL);
            poll_usb_detection();
            /*
             * 2026-12-18: o `stat()`/leitura do log do usb_hid estava dentro
             * do draw_desktop(). Regra do projeto: o desenho NUNCA pede IPC --
             * com o VFS ocupado (o devmand a limpar/criar os nos de /dev, a
             * sonda de volumes, etc.) esse `stat()` prendia um frame 5 a 30 s
             * (vigia: draw_max_ms=31750, desenho=31,6 s, flush=0,1 s). Passa a
             * ser feito aqui, antes do desenho e com o tempo medido na seccao
             * "usb" do vigia.
             */
            refresh_usb_hid_status();
            refresh_started_indicators();
            gettimeofday(&s1, NULL);
            watchdog_note_section(WATCHDOG_SEC_USB,
                watchdog_ms_since(&s0, &s1));
        }
        loop_trace("poll_usb_detection end");
        {
            int eolite_slot;

            for (eolite_slot = 0; eolite_slot < MAX_WINDOWS; eolite_slot++) {
                if (windows[eolite_slot].open &&
                    windows[eolite_slot].app == APP_FILES &&
                    windows[eolite_slot].eolite_needs_refresh) {
                    eolite_refresh(&windows[eolite_slot], eolite_slot);
                    dirty = 1;
                }
            }
        }
        loop_trace("console_poll begin");
        {
            struct timeval s0, s1;

            gettimeofday(&s0, NULL);
            if (console_poll())
                dirty = 1;
            gettimeofday(&s1, NULL);
            watchdog_note_section(WATCHDOG_SEC_CONSOLE,
                watchdog_ms_since(&s0, &s1));
        }
        loop_trace("console_poll end");
        {
            struct timeval s0, s1;

            gettimeofday(&s0, NULL);
            eolite_job_poll();
            gettimeofday(&s1, NULL);
            watchdog_note_section(WATCHDOG_SEC_JOBS,
                watchdog_ms_since(&s0, &s1));
        }
        /*
         * Icones do ambiente de trabalho (2026-12-20): o `opendir` + um `stat`
         * por entrada sao IPC no VFS/MFS. Feitos a cada 2 s no ciclo principal
         * (o mesmo onde se le o teclado/rato) travavam o rato durante o
         * arrastar e o proprio rescan falhava -- os atalhos apareciam e
         * desapareciam. Agora so' de 30 em 30 s, como rede de seguranca: quem
         * atualiza a lista a tempo e' o `eolite_drop()` (arrastar para o fundo)
         * e o arranque.
         *
         * A comparacao e' por DIFERENCA de ticks (e nao `% 600`): o ciclo pode
         * saltar valores de `desktop_idle_ticks` e o modulo nunca dava 0 -- foi
         * o que deixou a pasta /desktop/sons sem icone no ensaio S27. O valor e'
         * de 10 s (e nao 30): com o convidado lento 600 ticks demoravam minutos
         * a passar. A lista tambem e' refeita quando a sonda de volumes termina
         * (e' nessa altura que o rc.local cria /desktop/sons).
         */
        if (desktop_icons_stamp == 0 ||
            desktop_idle_ticks - desktop_icons_stamp >=
                (unsigned long)(10 * DESKTOP_HEARTBEAT_TICKS)) {
            desktop_icons_stamp = desktop_idle_ticks;
            desktop_icons_rescan();
            dirty = 1;
        }
        /* Estado do som a cada 10 s (o filho de som_activate escreve-o) e
         * sincronizacao do volume partilhado: se o player (ou o console) mudar
         * o volume, /var/run/girotron-som.volume e a fonte de verdade. */
        if (desktop_idle_ticks - som_last_poll >=
                10 * DESKTOP_HEARTBEAT_TICKS) {
            som_last_poll = desktop_idle_ticks;
            som_status_load();
            idle_status_publish();
            (void)som_volume_sync();
            dirty = 1;
        }
        /*
         * Player de audio: le o estado publicado pelo /usr/bin/player num
         * ficheiro da RAM (~200 ms). A janela do Player e a unica coisa que
         * muda; o custo e um fopen/fclose curto e nunca ha I/O de audio aqui.
         */
        llm_poll();
        util_poll();
        shell_poll();
        if (player_poll())
            dirty = 1;
        loop_trace("msg_tick begin");
        if (msg_tick())
            dirty = 1;
        loop_trace("msg_tick end");
        if (keyboard_event_count == 0 && desktop_start_time != (time_t)-1) {
            time_t now = time(NULL);
            if (now != (time_t)-1) {
                long idle = (long)(now - desktop_start_time);

                if (!keyboard_idle_reported && idle >= 10) {
                    fprintf(stderr, "GiroTron Desktop: nenhum evento de teclado "
                        "em 10 s; /dev/kbdmux segue aberto (fd %d; stdin_tty=%s)\n",
                        keyboard_fd, isatty(STDIN_FILENO) ? "sim" : "nao");
                    desktop_boot_log("nenhum evento de teclado em 10 s; %d "
                        "frames escritos no framebuffer", desktop_frames);
                    keyboard_idle_reported = 1;
                    keyboard_idle_last_report = idle;
                } else if (keyboard_idle_reported &&
                           idle >= keyboard_idle_last_report + 30) {
                    /* Repeticao de 30 em 30 s: fica no registo a prova de que
                     * o ciclo continua a escrever frames com a entrada morta.
                     * E isto que separa "a interface trava" (frames param) de
                     * "a entrada morreu" (frames sobem, teclas nao chegam) --
                     * o cenario que aparece quando o BIOS remexe as portas USB
                     * ou a emulacao PS/2 deixa de entregar eventos. */
                    fprintf(stderr, "GiroTron Desktop: entrada sem eventos ha "
                        "%ld s; o ciclo segue (frames=%d)\n", idle,
                        desktop_frames);
                    desktop_boot_log("entrada sem eventos ha %ld s; %d "
                        "frames escritos no framebuffer", idle,
                        desktop_frames);
                    keyboard_idle_last_report = idle;
                }
            }
        }
        /*
         * Modal de reinicio. O contador tem de andar e de CHEGAR AO FIM mesmo
         * numa maquina sem RTC: usa o relogio de parede quando existe (o
         * cruzeiro, com time()) e o contador de ticks de 50 ms quando nao
         * existe. Era este o defeito -- so havia o caminho do time(), pelo
         * que com time() a falhar a contagem nunca chegava a zero e o
         * reinicio automatico nunca saia.
         */
        if (restart_modal_active) {
            long remaining;

            if (restart_tick_pending) {
                restart_tick_pending = 0;
                if (restart_ticks_left > 0)
                    restart_ticks_left--;
                dirty = 1;
            }
            remaining = restart_seconds_left();
            if (restart_last_shown != (time_t)remaining) {
                restart_last_shown = (time_t)remaining;
                dirty = 1;
            }
            if (remaining <= 0) {
                restart_modal_active = 0;
                dirty = 1;
                desktop_boot_log("contagem do modal chegou a 0: %s",
                    restart_focus == 0 ? "reiniciar" : "desligar");
                (void)desktop_reboot(restart_focus == 0 ? RB_AUTOBOOT :
                    RB_POWERDOWN);
            }
        }
        loop_trace("draw begin");
        if (dirty && !frame_deferred() && desktop_draw_due()) {
            struct timeval draw_start;
            struct timeval draw_mid;
            struct timeval draw_end;

            gettimeofday(&draw_start, NULL);
            draw_desktop();
            gettimeofday(&draw_mid, NULL);
            if (flush_framebuffer() != 0) {
                desktop_boot_log("erro ao escrever o frame %d: %s",
                    desktop_frames + 1, strerror(errno));
                fprintf(stderr, "GiroTron Desktop: erro ao desenhar: %s\n",
                    strerror(errno));
                break;
            }
            desktop_frames++;
            gettimeofday(&draw_end, NULL);
            {
                unsigned int draw_ms = watchdog_ms_since(&draw_start, &draw_end);

                watchdog_note_draw(draw_ms);
                watchdog_note_section(WATCHDOG_SEC_DRAW, draw_ms);
                /*
                 * 2026-12-18: separa o custo do DESENHO (CPU do desktop) do
                 * custo do FLUSH (write() ao /dev/fb0, que espera pelo VFS e
                 * pelo servico fb). Um frame do Eolita chegou a 31,7 s no
                 * vigia; esta linha diz qual das duas metades o pagou.
                 */
                if (draw_ms >= 1000)
                    desktop_boot_log("draw lento: total=%d ms desenho=%d ms "
                        "flush=%d ms blocos=%d frame=%d",
                        (int)draw_ms,
                        (int)watchdog_ms_since(&draw_start, &draw_mid),
                        (int)watchdog_ms_since(&draw_mid, &draw_end),
                        flush_last_blocks, desktop_frames);
            }
            /* O primeiro frame sai porque o ciclo marca dirty (relogio da barra,
             * estado dos servicos): nao depende de nenhuma tecla. Fica no
             * registo para separar "o desktop nao desenha" de "o ecra nao
             * mostra o que ja foi desenhado". */
            if (desktop_frames == 1)
                desktop_boot_log("primeiro frame escrito no framebuffer "
                    "(sem esperar por entrada)");
            dirty = 0;
            if (!ready_notified) {
                publish_desktop_ready();
                ready_notified = 1;
            }
            /* So agora, com o primeiro frame ja escrito no framebuffer, se le a
             * contagem de uso gravada (ver dock_usage_load). A interface ja
             * apareceu antes de qualquer fopen. */
            if (!dock_usage_loaded) {
                dock_usage_load();
                dirty = 1;
            }
        }

        /*
         * Sem entrada nenhuma a interface continua viva: espera-se o
         * mesmo intervalo e volta-se a tentar abrir a entrada. O
         * framebuffer e o relogio da barra continuam a marcar dirty,
         * pelo que o ecra nao congela.
         */
        if (input_reader_pid <= 0 &&
                (keyboard_fd < 0 || mouse_fd < 0) &&
                (time(NULL) - input_retry_last) >= 5) {
            input_retry_last = time(NULL);
            try_reopen_input_devices();
        }
        /*
         * 2026-12-18: depois de a entrada abrir mais tarde (o kbdmux/mousemux
         * so existem depois de o rc arrancar /service/input), o leitor volta a
         * ser o filho do pipe -- como no arranque. Sem isto o ciclo ficava com
         * os fds no processo principal, preso ao select()/alarm(1): 20 Hz
         * quando o select respeita o timeout e 1 Hz quando o ignora (era a
         * lentidao que o operador via como instabilidade). So' arranca um
         * leitor quando nao ha nenhum: dois leitores no mesmo mux roubam
         * eventos um ao outro (mux.bd).
         */
        if (input_reader_pid <= 0 && input_pipe_read_fd < 0 &&
                keyboard_fd >= 0 && mouse_fd >= 0) {
            if (start_input_reader() == 0) {
                input_failed = 0;
                desktop_boot_log("entrada: leitor em pipe (filho) arrancado "
                    "depois da abertura tardia; ciclo a 20 Hz");
                dirty = 1;
            }
        }
        /*
         * The reader child owns the device fds. Poll its nonblocking pipe at
         * the UI tick cadence instead of calling select() on the pipe: this
         * MINIX guest can ignore select timeouts even for an otherwise-ready
         * event loop.
         */
        if (input_reader_pid > 0 && input_pipe_read_fd >= 0 &&
                keyboard_fd < 0 && mouse_fd < 0) {
            loop_trace("input pipe poll wait");
            usleep(RESTART_TICK_MS * 1000);
            desktop_idle_tick();
            continue;
        }
        loop_trace("select begin");
        FD_ZERO(&read_set);
        max_fd = -1;
        if (keyboard_fd >= 0) {
            FD_SET(keyboard_fd, &read_set);
            max_fd = keyboard_fd;
        }
        if (mouse_fd >= 0) {
            FD_SET(mouse_fd, &read_set);
            if (mouse_fd > max_fd)
                max_fd = mouse_fd;
        }
        timeout.tv_sec = 0;
        timeout.tv_usec = RESTART_TICK_MS * 1000;
        if (max_fd < 0) {
            /*
             * Sem descritores de entrada (o kbdmux/mousemux ainda nao existem
             * -- ver open_input_devices): manter a cadencia de 50 ms. 2026-12-18:
             * aqui estava `desktop_tick_wait()` + `desktop_idle_second()`, uma
             * espera de alarm(1) que fazia o ciclo correr a 1 Hz enquanto a
             * entrada nao abria -- era a janela em que a interface nao
             * respondia a nada (o rato so chegava depois do ciclo acordar).
             */
            loop_trace("sem entrada: pausa de tick");
            usleep(RESTART_TICK_MS * 1000);
            desktop_idle_tick();
            continue;
        }
        /*
         * Some MINIX select() implementations ignore the timeout while waiting
         * on input descriptors. A periodic alarm interrupts that wait, while
         * ready input still wakes select immediately.
         */
        desktop_alarm_fired = 0;
        alarm(1);
        ready = select(max_fd + 1, &read_set, NULL, NULL, &timeout);
        alarm(0);
        loop_trace("select returned");
        if (ready < 0) {
            if (errno == EINTR && desktop_alarm_fired) {
                desktop_idle_second();
                continue;
            }
            if (errno == EINTR)
                continue;
            /*
             * Um erro no select tambem NAO pode terminar o desktop (era o
             * outro caminho para o ecra congelado): fecha-se a entrada,
             * regista-se e o ciclo volta a tentar. A interface e o que fica
             * sempre: ver PRINCIPIO-DA-INTERFACE.md.
             */
            fprintf(stderr, "GiroTron Desktop: erro aguardando entrada "
                "(errno %d: %s); fd fechado, interface continua\n", errno,
                strerror(errno));
            desktop_boot_log("entrada: erro no select (errno %d: %s); "
                "entrada fechada, interface continua", errno,
                strerror(errno));
            close_input_devices();
            input_failed = 1;
            input_retry_last = time(NULL);
            dirty = 1;
            continue;
        }
        if (ready == 0) {
            loop_trace("idle tick begin");
            desktop_idle_tick();
            loop_trace("idle tick end");
            continue;
        }
        if (keyboard_fd >= 0 && FD_ISSET(keyboard_fd, &read_set)) {
            loop_trace("kbd read begin");
            ssize_t bytes = read(keyboard_fd, events, sizeof(events));
            loop_trace("kbd read ret");
            if (bytes > 0) {
                size_t i;
                size_t count = (size_t)bytes / sizeof(events[0]);
                input_event_read = 1;
                keyboard_event_count += (unsigned long long)count;
                if (!keyboard_event_reported && count > 0) {
                    fprintf(stderr,
                        "GiroTron Desktop: teclado recebeu evento; "
                        "contador=%llu\n", keyboard_event_count);
                    keyboard_event_reported = 1;
                }
                for (i = 0; i < count; i++) {
                    count_input_source(&events[i], 0);
                    handle_key(&events[i]);
                }
                if (count > 0) {
                    /* Tecla chegou pelo caminho directo (sem o leitor em
                     * pipe): e atividade do utilizador -- sai do protetor de
                     * ecra. Era este o defeito: so o caminho do pipe
                     * reiniciava a contagem, pelo que com o leitor morto o
                     * protetor nunca saia ao teclar. */
                    screensaver_reset();
                    report_input_sources();
                    dirty = 1;
                }
            } else if (bytes < 0 && errno != EAGAIN && errno != EINTR) {
                /*
                 * DEFEITO CORRIGIDO (input que morre com o EHCI, 2026-12-02):
                 * aqui havia um `break` -- um erro de leitura no kbdmux
                 * (ENODEV/EIO quando o driver USB e retirado, ou quando o
                 * BIOS perde a emulacao PS/2 por o usbd tomar o OHCI)
                 * terminava o desktop. O ecra ficava com a ultima imagem e
                 * nada respondia: era o "congela na interface do GiroTron".
                 *
                 * PRINCIPIO DA INTERFACE: a perda da entrada NUNCA fecha o
                 * desktop. Fecha-se o fd, regista-se o motivo e o ciclo
                 * volta a tentar abrir a entrada a cada 5 s (a recuperacao
                 * manual continua no modal de drivers, CTRL+ALT+U >
                 * ENTRADA).
                 */
                int error = errno;

                fprintf(stderr, "GiroTron Desktop: erro lendo teclado "
                    "(errno %d: %s); a interface continua e a entrada sera "
                    "reaberta\n", error, strerror(error));
                desktop_boot_log("entrada: erro lendo /dev/kbdmux (errno %d: "
                    "%s); fd fechado, interface continua (reabre a cada 5 s)",
                    error, strerror(error));
                close(keyboard_fd);
                keyboard_fd = -1;
                keyboard_open_error = error;
                input_failed = 1;
                input_retry_last = time(NULL);
                dirty = 1;
            } else if (bytes == 0) {
                fprintf(stderr, "GiroTron Desktop: EOF em /dev/kbdmux; "
                    "fd fechado, interface continua\n");
                desktop_boot_log("entrada: EOF em /dev/kbdmux; fd fechado, "
                    "interface continua e entrada sera reaberta");
                close(keyboard_fd);
                keyboard_fd = -1;
                keyboard_open_error = 0;
                input_failed = 1;
                input_retry_last = time(NULL);
                dirty = 1;
            }
        }
        if (mouse_fd >= 0 && FD_ISSET(mouse_fd, &read_set)) {
            loop_trace("mouse read begin");
            ssize_t bytes = read(mouse_fd, events, sizeof(events));
            loop_trace("mouse read ret");
            if (bytes > 0) {
                input_event_read = 1;
                process_mouse_events(events,
                    (size_t)bytes / sizeof(events[0]));
            } else if (bytes < 0 && errno != EAGAIN && errno != EINTR) {
                int error = errno;
                fprintf(stderr,
                    "GiroTron Desktop: erro lendo mouse (errno %d: %s); "
                    "seguindo somente com teclado\n",
                    error, strerror(error));
                close(mouse_fd);
                mouse_fd = -1;
                mouse_open_error = error;
                input_failed = 1;
                input_retry_last = time(NULL);
                dirty = 1;
            } else if (bytes == 0) {
                fprintf(stderr, "GiroTron Desktop: EOF em /dev/mousemux; "
                    "fd fechado, interface continua\n");
                desktop_boot_log("entrada: EOF em /dev/mousemux; fd fechado, "
                    "interface continua e entrada sera reaberta");
                close(mouse_fd);
                mouse_fd = -1;
                mouse_open_error = 0;
                input_failed = 1;
                input_retry_last = time(NULL);
                dirty = 1;
            }
        }
        if (!input_event_read) {
            /*
             * A device may report readable while a nonblocking read returns
             * EAGAIN. Keep that false readiness from spinning the desktop.
             *
             * 2026-12-18: aqui estava `desktop_tick_wait()` -- um pause() a
             * espera do alarm(1), ou seja UM SEGUNDO inteiro de castigo na
             * primeira leitura vazia. Era isto que fazia o ciclo cair para
             * ~1 Hz e a interface parecer instavel (teclas e cliques
             * perdidos). A pausa passa a ser a mesma do resto do ciclo
             * (RESTART_TICK_MS = 50 ms), com um tick de inactividade.
             */
            loop_trace("empty readiness");
            desktop_empty_readiness_count++;
            usleep(RESTART_TICK_MS * 1000);
            desktop_idle_tick();
        }
        /*
         * PRINCIPIO DA INTERFACE: a perda da entrada nunca fecha o
         * desktop (antes um input_failed punha running=0 e a interface
         * desaparecia com o ecra ainda desenhado). Fica no registo e o
         * ciclo trata de reabrir a entrada.
         */
        if (input_reader_pid <= 0 && input_failed) {
            if ((time(NULL) - input_retry_last) >= 5) {
                input_retry_last = time(NULL);
                desktop_boot_log("entrada degradada: o desktop "
                    "continua; a reabrir teclado=%s rato=%s",
                    keyboard_fd >= 0 ? "ok" : "ausente",
                    mouse_fd >= 0 ? "ok" : "ausente");
                loop_trace("reopen input begin");
                try_reopen_input_devices();
                loop_trace("reopen input end");
                /* NAO relancar o leitor filho aqui (mux.bd): um segundo
                 * leitor a' roda do mesmo mux rouba eventos do primeiro
                 * e pode deixar o input mudo. O filho vivo reabre sozinho
                 * em 30 s (input_reader_loop); se tiver morrido, o pipe
                 * fechado marca input_failed e o drain trata disso. */
            }
        }
        /*
         * DEFEITO CORRIGIDO (botao vermelho, 2026-11-29): fechar a ULTIMA
         * janela NAO pode terminar o desktop.
         *
         * Antes, quando o numero de janelas abertas chegava a zero, este
         * bloco punha running = 0. O desktop saia, o ecra ficava com a ultima
         * imagem e nada voltava a responder -- era o "o botao vermelho da
         * janela principal trava tudo" quando so ela estava aberta.
         *
         * PRINCIPIO DA INTERFACE: a interface nunca desaparece por falta de
         * janelas. Fecha-se a janela, o dock e o icone de reinicio ficam, e
         * qualquer programa volta a abrir. Sair do desktop e so por accao
         * explicita no modal de reinicio/desligar.
         */
    }
    loop_trace("loop exited");
    fprintf(stderr, "GiroTron Desktop: ciclo terminado (running=%d, "
        "teclado=%d rato=%d); interface a sair\n", running, keyboard_fd,
        mouse_fd);

    close_input_devices();
    close_framebuffer();
    return 0;

fail:
    close_input_devices();
    close_framebuffer();
    return 1;
}

/* Utilitarios desmembrados: Status (S), Processos (P), Associacoes (A).
 * Cada um deles le' o que precisa quando e' aberto e nao fica a varrer o
 * sistema em segundo plano: o Status lanca UM filho que escreve um ficheiro
 * texto em /tmp quando a janela abre (ou quando se carrega F5) e util_poll()
 * le-o quando o filho acaba; as particoes/volumes vem da sonda de volumes e
 * dos registos ja' gravados em /var/run (status_add_local_lines), nunca de
 * I/O novo. O Processos le' /proc/<pid>/psinfo no processo principal (fonte
 * suportada pelo MINIX 3.3, sem mount/sleep) e e' refrescado ~1 s pelo
 * relogio em util_poll(). Cores do desktop (rgb()); o shell ANSI/PTY do
 * prototipo fica para uma fase seguinte. */
#define UTIL_STATUS_PATH "/tmp/girotron-util-status.txt"
#define UTIL_PROCS_PATH "/tmp/girotron-util-procs.txt"
#define UTIL_SAVE_PATH "/tmp/girotron-util-save.txt"
#define STATUS_LOG_PATH "/var/run/girotron-status.log"
#define UTIL_ROWS 28
/*
 * Linhas que caibem no painel escuro de uma janela de utilitario (o painel
 * comeca em `TITLE_HEIGHT + 52` e tem `window->height - 120` de altura). O
 * Gestor de Processos abre com 3/5 do ecra (460 px em 1024x768) e desenhava
 * sempre UTIL_ROWS * 16 = 448 px dentro de um painel de 340 px: a lista saia
 * da janela e continuava por cima do resto do ecra (defeito de 2026-12-17).
 * O valor devolvido tambem e' o passo de rolagem, para o scroll acompanhar a
 * janela em vez de uma constante.
 */
static int util_rows_for_panel(int panel_height)
{
    int rows = (panel_height - 16) / 16;

    if (rows < 1)
        rows = 1;
    if (rows > UTIL_ROWS)
        rows = UTIL_ROWS;
    return rows;
}

/* Painel das janelas de Status e de Processos. */
static int util_rows_fit(const struct app_window *window)
{
    return util_rows_for_panel(window->height - 120);
}
/*
 * Linhas de diagnostico que o Gerenciador de Status monta no processo
 * principal -- particoes/volumes de bloco (com tamanho e espaco livre) e o
 * registo de arranque -- e que ficam ACIMA do texto do filho (/dev, rede,
 * som). Ver status_add_local_lines().
 */
#define STATUS_LOCAL_MAX 12

static void util_close_window(struct app_window *window)
{
    window->open = 0; window->minimized = 0; active_window = -1; dirty = 1;
}

static void util_read_lines(struct app_window *window, const char *path)
{
    FILE *file = fopen(path, "r");
    char line[104];
    int n = 0;
    window->util_line_count = 0;
    if (file == NULL) return;
    while (n < 28 && fgets(line, sizeof(line), file) != NULL) {
        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r'))
            line[--len] = '\0';
        snprintf(window->util_lines[n], sizeof(window->util_lines[n]), "%s", line);
        n++;
    }
    (void)fclose(file);
    window->util_line_count = n;
}

static void util_start_child(struct app_window *window, int kind,
    const char *out_path, const char *script)
{
    pid_t child;
    if (window->util_child > 0) return;
    child = fork();
    if (child == 0) {
        int fd = open(out_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (fd >= 0) { (void)dup2(fd, 1); (void)dup2(fd, 2); if (fd > 2) close(fd); }
        execl("/bin/sh", "sh", "-c", script, (char *)NULL);
        _exit(127);
    }
    if (child > 0) { window->util_child = child; window->util_child_kind = kind; }
}

/* Grava as linhas do painel de Status no log persistente /var/run/girotron-status.log. */
static void status_log_write(struct app_window *window)
{
    FILE *f = fopen(STATUS_LOG_PATH, "a");
    if (!f)
        return;
    int i;
    for (i = 0; i < window->util_line_count; i++)
        fprintf(f, "%s\n", window->util_lines[i]);
    fclose(f);
}

static void util_poll(void)
{
    int i;
    for (i = 0; i < MAX_WINDOWS; i++) {
        struct app_window *w = &windows[i];
        int status;
        if (!w->open || w->util_child <= 0) continue;
        if (waitpid(w->util_child, &status, WNOHANG) != w->util_child) continue;
        if (w->util_child_kind == 1) {
            util_read_lines(w, UTIL_STATUS_PATH);
            /* Particoes/USB + registo de arranque, no topo do painel, e o
             * resumo dos volumes no cabecalho (antes do texto do filho). */
            status_add_local_lines(w);
            status_log_write(w);
            eolite_verify_line(w->util_status, sizeof(w->util_status));
        } else if (w->util_child_kind == 2) {
            util_read_lines(w, UTIL_PROCS_PATH);
            w->util_selected = 0; w->util_scroll = 0;
            snprintf(w->util_status, sizeof(w->util_status),
                "processos (%d linhas)", w->util_line_count);
        } else if (w->util_child_kind == 3) {
            util_read_lines(w, UTIL_SAVE_PATH);
            snprintf(w->util_status, sizeof(w->util_status), "%s",
                w->util_line_count > 0
                    ? w->util_lines[w->util_line_count - 1]
                    : "guardado em " ASSOC_PATH_RAM);
        }
        w->util_child = -1; w->util_child_kind = 0; dirty = 1;
        /* SEM loop automatico (2026-12-17): o painel lia o estado de novo
         * assim que o filho anterior acabava, sem espera nenhuma. Cada
         * leitura e' um /bin/sh -c com cat/head/ls/grep/df/awk (uns 15
         * processos), pelo que o "loop de 1 s" era, na pratica, um fluxo
         * continuo de fork+exec a competir com o ciclo da interface. Agora a
         * leitura e' UMA ao abrir a janela (make_window chama status_refresh)
         * e outra por F5; o que vem da sonda de volumes e do registo de
         * arranque e' memoria + ficheiros de /var/run ja' gravados
         * (status_add_local_lines). O Gestor de Processos deixou de usar
         * filho (le' /proc/<pid>/psinfo no processo principal) e e'
         * refrescado pelo relogio no fim desta funcao. */
    }
    /* Gestor de Processos: refresh ~1 s no processo principal (sem fork,
     * sem /bin/sh, sem sleep). procs_refresh() le' /proc/<pid>/psinfo. */
    {
        static time_t last_procs = 0;
        time_t now = time(NULL);
        if (now != (time_t)-1 && now != last_procs) {
            last_procs = now;
            for (i = 0; i < MAX_WINDOWS; i++) {
                if (windows[i].open && windows[i].app == APP_PROCS &&
                    !windows[i].minimized)
                    procs_refresh(&windows[i]);
            }
        }
    }
}

static uint32_t util_line_color(const char *line)
{
    if (strstr(line, "FALHOU") != NULL || strstr(line, "ausente") != NULL ||
        strstr(line, "erro") != NULL || strstr(line, "SEM-") != NULL)
        return rgb(248, 113, 113);
    if (strstr(line, "OK") != NULL || strstr(line, "presente") != NULL ||
        strstr(line, "ativo") != NULL)
        return rgb(74, 222, 128);
    /* Titulos de seccao e linhas de volume/dispositivo (diagnostico local). */
    if (strncmp(line, "== ", 3) == 0)
        return rgb(56, 189, 248);
    if (strncmp(line, "VOL ", 4) == 0 || strncmp(line, "DEV ", 4) == 0 ||
        strncmp(line, "USB ", 4) == 0 || strncmp(line, "SONDA:", 6) == 0)
        return rgb(125, 211, 252);
    if (line[0] == 'M' || line[0] == 'C')
        return rgb(125, 211, 252);
    return rgb(226, 232, 240);
}

static void util_draw_header(struct app_window *window, const char *title)
{
    int x = window->x + 20;
    int y = window->y + TITLE_HEIGHT + 12;
    draw_text(x, y, title, rgb(56, 189, 248), 1);
    draw_text(x + 430, y, "ESC fecha  TAB foco  SETAS navegam",
        rgb(100, 116, 139), 1);
    if (window->util_status[0] != '\0')
        draw_text(x, y + 18, window->util_status, rgb(148, 163, 184), 1);
}


/*
 * Diagnostico local do Gerenciador de Status (letra 'S') -- 2026-12-16.
 *
 * As linhas de cima sao montadas AQUI, no processo principal, a partir do que
 * a sonda de volumes ja publicou (`vol|` -> eolite_verify[], `dev|` ->
 * eolite_diag_lines[], census de /dev -> eolite_usb_census) e do registo de
 * arranque (read_startup_diagnostics()). Depois, o texto do filho (/dev, rede,
 * som, recolhido por status_refresh()) desce: o diagnostico fica no topo.
 *
 * Nada aqui abre um dispositivo nem faz I/O de disco: le-se memoria e o
 * registo de /var/run, tal como o resto do ciclo. E' o painel que responde a
 * "que particoes e USB tenho, de que tamanho e com quanto espaco livre".
 */
static void status_add_local_lines(struct app_window *window)
{
    static char boot[STARTUP_LOG_LINES][STARTUP_LOG_LINE_LENGTH];
    char head[STATUS_LOCAL_MAX][104];
    char line[128];
    int head_count = 0;
    int boot_count;
    int move;
    int i;

    /* Particoes/volumes de bloco que MONTAM: uma linha cada (tamanho + livre). */
    snprintf(head[head_count], sizeof(head[head_count]),
        "== PARTICOES E VOLUMES DE BLOCO ==");
    head_count++;
    for (i = 0; i < eolite_verify_count && i < EOLITE_VERIFY_MAX &&
            head_count < STATUS_LOCAL_MAX - 4; i++) {
        snprintf(head[head_count], sizeof(head[head_count]), "VOL %s",
            eolite_verify[i]);
        head_count++;
    }
    /*
     * Nenhum volume montou: a linha "VOLUMES:" (eolite_verify_line, no
     * cabecalho da janela) ja' diz se a sonda ainda corre ou se nada montou.
     */
    /* Resumo da sonda: fontes MINIX/HD/USB e quantas montam. */
    if (eolite_diag_summary[0] != '\0' && head_count < STATUS_LOCAL_MAX - 3) {
        snprintf(head[head_count], sizeof(head[head_count]), "SONDA: %.88s",
            eolite_diag_summary);
        head_count++;
    }
    /* As que NAO montam: motivo e, quando se sabe, o tamanho do dispositivo. */
    for (i = 0; i < eolite_diag_line_count &&
            head_count < STATUS_LOCAL_MAX - 3; i++) {
        snprintf(head[head_count], sizeof(head[head_count]), "DEV %.96s",
            eolite_diag_lines[i]);
        head_count++;
    }
    /* Pendrives que a sonda viu em /dev (entram no Goto; leitura a pedido). */
    if (eolite_usb_census_ready && head_count < STATUS_LOCAL_MAX - 2) {
        if (eolite_usb_census[0] != '\0')
            snprintf(line, sizeof(line), "USB %s (leitura a pedido)",
                eolite_usb_census);
        else
            snprintf(line, sizeof(line), "USB nenhum no usb_disk*");
        snprintf(head[head_count], sizeof(head[head_count]), "%s", line);
        head_count++;
    }
    /* Registo de arranque (BOOT / USB / INPUT). */
    if (head_count < STATUS_LOCAL_MAX - 1) {
        snprintf(head[head_count], sizeof(head[head_count]),
            "== REGISTO DE ARRANQUE (BOOT/USB/INPUT) ==");
        head_count++;
    }
    boot_count = read_startup_diagnostics(boot);
    for (i = 0; i < boot_count && head_count < STATUS_LOCAL_MAX; i++) {
        snprintf(head[head_count], sizeof(head[head_count]), " %.100s",
            boot[i]);
        head_count++;
    }

    /* O texto do filho desce para dar lugar ao diagnostico local. */
    move = window->util_line_count;
    if (move > 28 - head_count)
        move = 28 - head_count;
    if (move > 0)
        memmove(window->util_lines[head_count], window->util_lines[0],
            (size_t)move * sizeof(window->util_lines[0]));
    for (i = 0; i < head_count; i++)
        snprintf(window->util_lines[i], sizeof(window->util_lines[i]),
            "%s", head[i]);
    window->util_line_count = head_count + move;
}

/* ---------------- Gerenciador de Status (letra 'S') ------------------- */

static void status_refresh(struct app_window *window)
{
    /*
     * Leitura do estado num filho (nunca no ciclo). SEM `service -c up
     * /service/procfs`, SEM `mount -t procfs` e SEM `service refresh pci`
     * (2026-12-17): neste guest/PC o procfs NAO monta (rc.md §4.2 -- os nos
     * nao sao publicados e /proc/pci nao aparece) e um `mount` que fica
     * pendente prende o VFS. Com o VFS preso o desktop deixa de conseguir ler
     * o estado de /var/run e o ecra repete o ultimo quadro -- foi a
     * "lentidao"/congelamento medido com o painel aberto no arranque
     * (INVENTARIO §8.6 item 15). As linhas que dependem de /proc ficam vazias;
     * as particoes/USB vem do diagnostico local (status_add_local_lines) e da
     * sonda de volumes, que nao precisam do procfs.
     *
     * O painel nunca escreve nem monta nada: so' le ficheiros que o rc e os
     * servicos ja publicam (/var/run/*.status, os nos em /dev).
     */
    util_start_child(window, 1, UTIL_STATUS_PATH,
        "mi=$(cat /proc/meminfo 2>/dev/null | head -1); "
        "ps=$(head -1 /proc/stat 2>/dev/null); "
        "np=$(ls /proc 2>/dev/null | grep -c '^[0-9]'); "
        "dfb=$(df -k / 2>/dev/null | tail -1 | awk '{print $4}'); "
        "net=OFF; test -c /dev/ip0 -o -c /dev/eth0 && net=ON; "
        "test -r /var/run/girotron-net.status && "
        "grep -q CONFIGURADO /var/run/girotron-net.status 2>/dev/null && net=ON; "
        "echo \"MEM: $mi\"; echo \"CPU: $ps\"; "
        "grep -E '^cpu[0-9]' /proc/stat 2>/dev/null | while read c a b cc d e f g h i j; do "
        "t=$((a+b+cc+d+e+f+g+h+i+j)); id=$d; "
        "echo \"$c total=$t idle=$id\"; done; "
        "echo \"PROCS: $np\"; "
        "echo \"MEMBARRA: $mi | PROCS $np | DSK ${dfb}KB | NET:$net\"; "
        "echo -n 'DEV audio: '; test -c /dev/audio && echo OK || echo ausente; "
        "echo -n 'DEV kbdmux: '; test -c /dev/kbdmux && echo presente || echo ausente; "
        "echo -n 'DEV mousemux: '; test -c /dev/mousemux && echo presente || echo ausente; "
        "echo -n 'REDE: '; cat /var/run/girotron-net.status 2>/dev/null || echo ausente; "
        "echo -n 'SOM: '; cat /var/run/girotron-som.status 2>/dev/null || echo ausente; "
        "echo -n 'SOM DRV: '; cat /var/run/girotron-hdaudio.status 2>/dev/null || echo 'sem estado (driver nao correu)'; "
        "echo -n 'USB: '; cat /var/run/girotron-usb.status 2>/dev/null || echo ausente; "
        "echo -n 'VIGIA: '; head -1 /var/run/girotron-cpu.status 2>/dev/null || echo ausente; "
        "sed -n '2,4p' /var/run/girotron-cpu.status 2>/dev/null; "
        "echo \"DISCO: ${dfb}KB livres em /\"");
}

static void draw_status(struct app_window *window)
{
    int x = window->x + 20;
    int y = window->y + TITLE_HEIGHT + 52;
    int i;

    util_draw_header(window, "GERENCIADOR DE STATUS (dispositivos e drives)");
    fill_round_rect(x, y, window->width - 40, window->height - 120, 6,
        rgb(15, 23, 42));
    if (window->util_line_count == 0) {
        draw_text(x + 12, y + 12,
            "A ler /proc e /dev (F5 volta a ler)...",
            rgb(148, 163, 184), 1);
    }
    for (i = 0; i < window->util_line_count && i < util_rows_fit(window); i++) {
        draw_text(x + 12, y + 12 + i * 16, window->util_lines[i],
            util_line_color(window->util_lines[i]), 1);
    }
    draw_text(x, window->y + window->height - 34,
        "leitura unica ao abrir; F5 atualiza", rgb(56, 189, 248), 1);
}

static void status_key(struct app_window *window,
    const struct input_event *event)
{
    if (event->value != INPUT_PRESS)
        return;
    if (event->code == INPUT_KEY_ESCAPE) {
        util_close_window(window);
        return;
    }
    /*
     * F5 = a unica atualizacao pedida pelo utilizador (2026-12-17). A janela
     * le' uma vez ao abrir e nao volta a tocar em /dev, /proc nem nos registos
     * de /var/run ate' que se carregue aqui: e' isto que impede o painel de
     * competir com o ciclo da interface.
     */
    if (event->code == INPUT_KEY_F5) {
        snprintf(window->util_status, sizeof(window->util_status),
            "a ler estado dos dispositivos...");
        status_refresh(window);
        dirty = 1;
    }
}

/* ---------------- Gerenciador de Processos (letra 'P') ---------------- */

static int proc_killable(const char *line)
{
    static const char *const forbidden[] = {
        " init", " pm ", " rs ", " vfs ", " vm ", " sched",
        " tty ", " memory", " girotron ", " input", " pckbd",
        " devmand", " usbd ", " pci ", " procfs", NULL
    };
    int i;
    for (i = 0; forbidden[i] != NULL; i++)
        if (strstr(line, forbidden[i]) != NULL) return 0;
    return 1;
}

/* Fontes de dados de processos no MINIX 3.3 (confirmado na arvore):
 *
 *  - sysctl(KERN_PROC*): NAO existe no kernel. libkvm: NAO existe.
 *  - procfs (/proc/<pid>/psinfo, usado por ps/top/w): NAO serve neste
 *    GiroTron -- o procfs NAO monta no arranque e o `mount -t procfs` falha
 *    (rc.md §4.2: "/proc/pci: No such file or directory"). Sem /proc, esses
 *    programas ficam sem dados.
 *  - getsysinfo(PM_PROC_NR, SI_PROC_TAB, ...): a API do proprio PM
 *    (servers/pm/misc.c, `do_getsysinfo`), que devolve a tabela
 *    mproc[NR_PROCS]. Requer uid 0 (o girotron corre como root). A tabela
 *    esta' SEMPRE viva e nao depende de mount nenhum -- e' esta a fonte
 *    usada aqui.
 *
 * O header `mproc.h` e' incluido da arvore (mesma versao do PM que corre),
 * pelo que sizeof(struct mproc) == 1920 e sizeof*NR_PROCS == 491520 batem
 * certo com o PM (verificado: nm do PM da' mproc=491520). A struct NAO tem
 * utime/stime proprios (so' os dos filhos, mp_child_utime/stime) nem
 * memoria, por isso o Gestor mostra PID PPID ESTADO COMANDO.
 */
static void procs_refresh(struct app_window *window)
{
    struct mproc mtab[NR_PROCS];
    int i, n = 0;
    /*
     * A tabela do PM e' relida a cada ~1 s (util_poll). O refresh NAO pode
     * mexer na linha escolhida pelas setas: era o `util_selected = 0` de cada
     * segundo que punha outra vez a barra e o KIL no topo da lista e fazia o
     * SIGTERM ir para o processo errado (defeito reportado em 2026-12-17).
     * Guarda-se o PID da linha escolhida e, depois de reconstruir a lista,
     * procura-se outra vez esse PID; o indice so' e' usado como recurso
     * quando o processo escolhido ja' nao existe.
     */
    int selected_row = window->util_selected;
    long selected_pid = -1;

    if (selected_row > 0 && selected_row < window->util_line_count)
        selected_pid = strtol(window->util_lines[selected_row], NULL, 10);

    window->util_line_count = 0;
    window->util_selected = 0;

    if (getsysinfo(PM_PROC_NR, SI_PROC_TAB, mtab, sizeof(mtab)) != 0) {
        snprintf(window->util_status, sizeof(window->util_status),
            "PM: getsysinfo(SI_PROC_TAB) falhou");
        dirty = 1;
        return;
    }

    snprintf(window->util_lines[n], sizeof(window->util_lines[n]),
        "PID   PPID  EST  COMANDO");
    n++;

    for (i = 0; i < NR_PROCS && n < 28; i++) {
        const struct mproc *mp = &mtab[i];
        char state;
        int ppid = 0;

        if (mp->mp_magic != MP_MAGIC)
            continue;           /* tabela de outra versao do PM */
        if (!(mp->mp_flags & IN_USE))
            continue;
        if (mp->mp_pid <= 0)
            continue;

        if (mp->mp_flags & (ZOMBIE | TRACE_ZOMBIE))
            state = 'Z';
        else if (mp->mp_flags & (PROC_STOPPED | TRACE_STOPPED))
            state = 'T';
        else if (mp->mp_flags & EXITING)
            state = 'X';
        else if (mp->mp_flags & (WAITING | SIGSUSPENDED))
            state = 'S';
        else
            state = 'R';

        if (mp->mp_parent >= 0 && mp->mp_parent < NR_PROCS &&
            mtab[mp->mp_parent].mp_magic == MP_MAGIC)
            ppid = (int)mtab[mp->mp_parent].mp_pid;

        snprintf(window->util_lines[n], sizeof(window->util_lines[n]),
            "%-5d %-5d %-4c %.15s",
            (int)mp->mp_pid, ppid, state,
            mp->mp_name[0] != '\0' ? mp->mp_name : "?");
        n++;
    }

    window->util_line_count = n;
    /*
     * Devolve a escolha ao utilizador: primeiro pelo PID (a linha pode ter
     * mudado de posicao quando um processo nasceu ou morreu), depois pelo
     * indice, sempre dentro da lista nova. A rolagem acompanha para a linha
     * escolhida nao sair do ecra.
     */
    {
        int chosen = -1;

        for (i = 1; i < n; i++) {
            if (selected_pid > 0 &&
                    strtol(window->util_lines[i], NULL, 10) == selected_pid) {
                chosen = i;
                break;
            }
        }
        if (chosen < 0) {
            chosen = selected_row;
            if (chosen >= n)
                chosen = n - 1;
            if (chosen < 0)
                chosen = 0;
        }
        window->util_selected = chosen;
        if (window->util_scroll > chosen)
            window->util_scroll = chosen;
        if (chosen >= window->util_scroll + util_rows_fit(window))
            window->util_scroll = chosen - util_rows_fit(window) + 1;
        if (window->util_scroll < 0)
            window->util_scroll = 0;
    }
    snprintf(window->util_status, sizeof(window->util_status),
        "PM: %d processos (SI_PROC_TAB, sem /proc)", n - 1);
    dirty = 1;
}
/* (implementacao antiga por /proc removida; ver procs_refresh() acima) */

static void procs_kill_selected(struct app_window *window)
{
    const char *line;
    long pid;
    if (window->util_selected < 0 ||
        window->util_selected >= window->util_line_count) {
        snprintf(window->util_status, sizeof(window->util_status),
            "sem processo selecionado");
        dirty = 1; return;
    }
    line = window->util_lines[window->util_selected];
    if (!proc_killable(line)) {
        snprintf(window->util_status, sizeof(window->util_status),
            "processo de sistema: nao terminar");
        dirty = 1; return;
    }
    pid = strtol(line, NULL, 10);
    if (pid <= 1) {
        snprintf(window->util_status, sizeof(window->util_status), "pid invalido");
        dirty = 1; return;
    }
    if (kill((pid_t)pid, SIGTERM) == 0)
        snprintf(window->util_status, sizeof(window->util_status),
            "KIL pedido ao pid %ld (SIGTERM)", pid);
    else
        snprintf(window->util_status, sizeof(window->util_status),
            "KIL falhou pid %ld: %s", pid, strerror(errno));
    dirty = 1;
}

static void draw_procs(struct app_window *window)
{
    int x = window->x + 20;
    int y = window->y + TITLE_HEIGHT + 52;
    int i;
    util_draw_header(window,
        "GERENCIADOR DE PROCESSOS (PID PPID EST COMANDO) [KIL]");
    fill_round_rect(x, y, window->width - 40, window->height - 120, 6,
        rgb(15, 23, 42));
    if (window->util_line_count == 0) {
        draw_text(x + 12, y + 12,
            "A ler a tabela do PM (SI_PROC_TAB, loop 1 s)...",
            rgb(148, 163, 184), 1);
    }
    for (i = window->util_scroll;
         i < window->util_line_count &&
         i < window->util_scroll + util_rows_fit(window); i++) {
        int row_y = y + 12 + (i - window->util_scroll) * 16;
        uint32_t color = (i == window->util_selected)
            ? rgb(251, 191, 36) : rgb(226, 232, 240);
        draw_text(x + 12, row_y, window->util_lines[i], color, 1);
        if (i == window->util_selected)
            draw_button(window->x + window->width - 90, row_y - 4, 56, 18,
                "KIL", rgb(220, 38, 38));
    }
    draw_text(x, window->y + window->height - 34,
        "SETAS escolhem  K = KIL (loop automatico)",
        rgb(56, 189, 248), 1);
}

static void procs_key(struct app_window *window,
    const struct input_event *event)
{
    if (event->value != INPUT_PRESS) return;
    if (event->code == INPUT_KEY_ESCAPE) { util_close_window(window); return; }
    /* Sem F5/ENTER manuais: loop automatico via util_poll. */
    if (event->code == INPUT_KEY_K) { procs_kill_selected(window); return; }
    if (event->code == INPUT_KEY_UP_ARROW && window->util_selected > 0) {
        window->util_selected--;
        if (window->util_selected < window->util_scroll)
            window->util_scroll = window->util_selected;
    } else if (event->code == INPUT_KEY_DOWN_ARROW &&
               window->util_selected + 1 < window->util_line_count) {
        window->util_selected++;
        if (window->util_selected >= window->util_scroll + util_rows_fit(window))
            window->util_scroll = window->util_selected - util_rows_fit(window) + 1;
    }
}


/* ---------------- Associacoes de ficheiros (letra 'A') ---------------- */

static assoc_entry_t assoc_entries[ASSOC_MAX];
static int assoc_count;

static void assoc_reload_ram(struct app_window *window)
{
    int n = assoc_load_file(ASSOC_PATH_RAM, assoc_entries, ASSOC_MAX);
    assoc_count = (n < 0) ? 0 : n;
    window->util_count = assoc_count;
    if (assoc_count > 0)
        snprintf(window->util_status, sizeof(window->util_status),
            "%d associacao(oes) em %s", assoc_count, ASSOC_PATH_RAM);
    else
        snprintf(window->util_status, sizeof(window->util_status),
            "sem associacoes: crie a primeira (ex.: wav -> player)");
}

static void assoc_apply(struct app_window *window)
{
    int i;
    if (window->util_ext_len == 0 || window->util_prog_len == 0) {
        snprintf(window->util_status, sizeof(window->util_status),
            "extensao e programa sao obrigatorios");
        dirty = 1; return;
    }
    for (i = 0; i < assoc_count; i++) {
        if (strcmp(assoc_entries[i].ext, window->util_ext) == 0) {
            snprintf(assoc_entries[i].prog,
                sizeof(assoc_entries[i].prog), "%s", window->util_prog);
            snprintf(window->util_status, sizeof(window->util_status),
                "atualizado: %s -> %s", window->util_ext, window->util_prog);
            dirty = 1; return;
        }
    }
    if (assoc_count < ASSOC_MAX) {
        snprintf(assoc_entries[assoc_count].ext,
            sizeof(assoc_entries[assoc_count].ext), "%s", window->util_ext);
        snprintf(assoc_entries[assoc_count].prog,
            sizeof(assoc_entries[assoc_count].prog), "%s", window->util_prog);
        assoc_count++;
        window->util_count = assoc_count;
        snprintf(window->util_status, sizeof(window->util_status),
            "criado: %s -> %s (F5 guarda)", window->util_ext,
            window->util_prog);
    } else {
        snprintf(window->util_status, sizeof(window->util_status),
            "lista cheia (%d)", ASSOC_MAX);
    }
    dirty = 1;
}

static void assoc_save_all(struct app_window *window)
{
    FILE *file = fopen(ASSOC_PATH_RAM, "w");
    int i;
    if (file != NULL) {
        for (i = 0; i < assoc_count; i++)
            fprintf(file, "%s=%s\n", assoc_entries[i].ext,
                assoc_entries[i].prog);
        (void)fclose(file);
    }
    util_start_child(window, 3, UTIL_SAVE_PATH,
        "for d in /dev/c0d0p2 /dev/c0d0p0 /dev/c0d0p1 /dev/c0d0p3 "
        "/dev/c0d1p0 /dev/usb_disk2 /dev/usb_disk0; do "
        "m=/mnt/girotron-fat; mkdir -p $m 2>/dev/null; "
        "if mount -t vfat $d $m >/dev/null 2>&1; then "
        "cp /var/run/girotron-assoc.txt $m/GIROTRON.EXT 2>/dev/null && "
        "echo guardado na FAT $d; "
        "umount $m >/dev/null 2>&1; break; fi; done; "
        "echo guardado em /var/run/girotron-assoc.txt");
}

/*
 * Linha `index` da lista de associacoes (topo do texto, coordenada do ecra):
 * o desenho e o clique usam esta mesma funcao.
 */
static int assoc_row_y(const struct app_window *window, int index)
{
    return window->y + TITLE_HEIGHT + 52 + 70 +
        (index - window->util_scroll) * 16;
}

/* Apaga uma linha da lista (o "X" a direita de cada linha ou DELETE). */
static void assoc_delete_row(struct app_window *window, int index)
{
    int i;

    if (index < 0 || index >= assoc_count)
        return;
    for (i = index; i + 1 < assoc_count; i++)
        assoc_entries[i] = assoc_entries[i + 1];
    assoc_count--;
    window->util_count = assoc_count;
    if (window->util_selected >= assoc_count)
        window->util_selected = assoc_count > 0 ? assoc_count - 1 : 0;
    snprintf(window->util_status, sizeof(window->util_status),
        "associacao apagada (%d restantes; F5 guarda)", assoc_count);
    dirty = 1;
}

static void draw_assoc(struct app_window *window)
{
    int x = window->x + 20;
    int y = window->y + TITLE_HEIGHT + 52;
    int panel_w = window->width - 40;
    int i;
    /* Bordas: a cor MUDA quando o campo/lista recebe o foco (TAB ou clique). */
    uint32_t ext_edge = window->util_focus == 0 ? rgb(37, 99, 235)
        : rgb(148, 163, 184);
    uint32_t prog_edge = window->util_focus == 1 ? rgb(37, 99, 235)
        : rgb(148, 163, 184);
    uint32_t list_edge = window->util_focus == 2 ? rgb(37, 99, 235)
        : rgb(51, 65, 85);

    util_draw_header(window,
        "ASSOCIACOES DE FICHEIROS (extensao -> programa)");
    draw_text(x, y, "EXTENSAO:", rgb(148, 163, 184), 1);
    fill_round_rect(x + 90, y - 4, 170, 20, 4, rgb(254, 249, 195));
    draw_text(x + 98, y, window->util_ext, rgb(15, 23, 42), 1);
    draw_focus_outline(x + 87, y - 7, 176, 26, ext_edge);
    draw_text(x + 280, y, "PROGRAMA:", rgb(148, 163, 184), 1);
    fill_round_rect(x + 350, y - 4, panel_w - 360, 20, 4, rgb(191, 219, 254));
    draw_text(x + 358, y, window->util_prog, rgb(15, 23, 42), 1);
    draw_focus_outline(x + 347, y - 7, panel_w - 354, 26, prog_edge);
    draw_button(x, y + 24, 130, 24, "ASSOCIAR", rgb(22, 163, 74));
    draw_button(x + 140, y + 24, 160, 24, "GUARDAR (FAT)", rgb(37, 99, 235));
    fill_round_rect(x, y + 58, panel_w, window->height - 190, 6,
        rgb(15, 23, 42));
    draw_focus_outline(x - 3, y + 55, panel_w + 6, window->height - 184,
        list_edge);
    if (assoc_count == 0) {
        draw_text(x + 12, y + 70,
            "Sem associacoes. Ex.: ext wav, prog /usr/bin/player",
            rgb(148, 163, 184), 1);
    }
    for (i = window->util_scroll;
         i < assoc_count &&
         i < window->util_scroll + util_rows_for_panel(window->height - 190);
         i++) {
        char line[200];
        int row_y = assoc_row_y(window, i);
        uint32_t color = (i == window->util_selected)
            ? rgb(251, 191, 36) : rgb(163, 230, 53);

        if (i == window->util_selected && window->util_focus == 2)
            fill_round_rect(x + 4, row_y - 2, panel_w - 8, 16, 4,
                rgb(30, 41, 59));
        snprintf(line, sizeof(line), "%s -> %s",
            assoc_entries[i].ext, assoc_entries[i].prog);
        draw_text(x + 12, row_y, line, color, 1);
        /* "X" a direita: um clique aqui apaga a linha. */
        draw_text(x + panel_w - 22, row_y, "X",
            i == window->util_selected ? rgb(248, 113, 113)
            : rgb(190, 18, 60), 1);
    }
    draw_text(x, window->y + window->height - 34,
        "TAB muda foco  setas escolhem  ENTER associa  X apaga  F5 guarda  ESC fecha",
        rgb(56, 189, 248), 1);
}

/*
 * Rato nas Associacoes: clique nos campos poe o foco (a borda muda de cor),
 * nos botoes associa/guarda, numa linha escolhe-a e no "X" apaga-a.
 * Mesmas coordenadas de draw_assoc().
 */
static void assoc_click(struct app_window *window, int local_x, int y,
    int content_y)
{
    /* local_x e' relativo a janela; draw_assoc desenha em x = window->x + 20. */
    int pad = 20;
    int top = content_y + 52;
    int panel_w = window->width - 40;
    int rows = util_rows_for_panel(window->height - 190);
    int i;

    dirty = 1;
    if (y >= top - 6 && y < top + 18) {
        if (local_x >= pad + 86 && local_x < pad + 264) {
            window->util_focus = 0;
            return;
        }
        if (local_x >= pad + 346 && local_x < pad + panel_w - 10) {
            window->util_focus = 1;
            return;
        }
    }
    if (y >= top + 22 && y < top + 50) {
        if (local_x >= pad && local_x < pad + 132) {
            window->util_focus = 2;
            assoc_apply(window);
            return;
        }
        if (local_x >= pad + 138 && local_x < pad + 302) {
            assoc_save_all(window);
            return;
        }
    }
    for (i = window->util_scroll;
         i < assoc_count && i < window->util_scroll + rows; i++) {
        int row_y = assoc_row_y(window, i);

        if (y < row_y - 2 || y >= row_y + 16)
            continue;
        if (local_x < pad || local_x >= pad + panel_w)
            return;
        if (local_x >= pad + panel_w - 34) {
            window->util_selected = i;
            window->util_focus = 2;
            assoc_delete_row(window, i);
            return;
        }
        window->util_selected = i;
        window->util_focus = 2;
        snprintf(window->util_status, sizeof(window->util_status),
            "%s -> %s", assoc_entries[i].ext, assoc_entries[i].prog);
        return;
    }
}

static void assoc_key(struct app_window *window,
    const struct input_event *event)
{
    char ch = 0;
    if (event->value != INPUT_PRESS) return;
    if (event->code == INPUT_KEY_ESCAPE) { util_close_window(window); return; }
    if (event->code == INPUT_KEY_TAB) {
        window->util_focus = (window->util_focus + 1) % 3; return;
    }
    if (event->code == INPUT_KEY_F5) { assoc_save_all(window); return; }
    if (window->util_focus == 2) {
        if (event->code == INPUT_KEY_UP_ARROW && window->util_selected > 0)
            window->util_selected--;
        else if (event->code == INPUT_KEY_DOWN_ARROW &&
                 window->util_selected + 1 < assoc_count)
            window->util_selected++;
        /* A lista tem de caber no painel: rolagem acompanha a escolha. */
        if (window->util_selected < window->util_scroll)
            window->util_scroll = window->util_selected;
        else if (window->util_selected >= window->util_scroll +
                 util_rows_for_panel(window->height - 190))
            window->util_scroll = window->util_selected -
                util_rows_for_panel(window->height - 190) + 1;
        if (window->util_scroll < 0)
            window->util_scroll = 0;
        if (event->code == INPUT_KEY_DELETE)
            assoc_delete_row(window, window->util_selected);
        if (event->code == INPUT_KEY_ENTER)
            assoc_apply(window);
        return;
    }
    if (event->code == INPUT_KEY_ENTER) {
        assoc_apply(window);
        window->util_focus = 2;
        return;
    }
    if (event->code == INPUT_KEY_BACKSPACE) {
        if (window->util_focus == 0 && window->util_ext_len > 0)
            window->util_ext[--window->util_ext_len] = '\0';
        else if (window->util_focus == 1 && window->util_prog_len > 0)
            window->util_prog[--window->util_prog_len] = '\0';
        return;
    }
    ch = llm_event_char(event);
    if (ch == 0) return;
    if (window->util_focus == 0) {
        if (window->util_ext_len < sizeof(window->util_ext) - 1) {
            window->util_ext[window->util_ext_len++] =
                (char)tolower((unsigned char)ch);
            window->util_ext[window->util_ext_len] = '\0';
        }
    } else if (window->util_focus == 1 &&
               window->util_prog_len < sizeof(window->util_prog) - 1) {
        window->util_prog[window->util_prog_len++] = ch;
        window->util_prog[window->util_prog_len] = '\0';
    }
}

/* ---------------- Shell (letra 'S', sub-menu) ----------------
 * Grid de celulas com cor por cima do canal do Terminal: sem PTY, sem tty,
 * sem tcsetattr -- o desktop ja tem o teclado nao-bloqueante e o console ja
 * corre comandos em filho para um ficheiro. Aqui so se pinta o ANSI
 * (ESC [ ...) desse mesmo texto. Linha UNICA "comando params..."
 * (ex.: dir c:\): os parametros vao na mesma linha e chegam ao programa
 * como argv via console_run(). */

#define SHELL_COLS_MAX 96
#define SHELL_ROWS_MAX 28
#define SHELL_FG_DEFAULT 0x00CCCCCCu
#define SHELL_BG_DEFAULT 0x00111111u

static const uint32_t shell_palette[16] = {
    0x00000000u, 0x00AA0000u, 0x0000AA00u, 0x00AA5500u,
    0x000000AAu, 0x00AA00AAu, 0x00AAAAAAu, 0x00AAAAAAu,
    0x00555555u, 0x00FF5555u, 0x0055FF55u, 0x00FFFF55u,
    0x005555FFu, 0x00FF55FFu, 0x0055FFFFu, 0x00FFFFFFu
};
static size_t shell_seen[MAX_WINDOWS];
static void shell_feed(struct app_window *window, char c);

static void shell_clear(struct app_window *window)
{
    int r, c;
    window->shell_cols = SHELL_COLS_MAX;
    window->shell_rows = SHELL_ROWS_MAX;
    window->shell_cx = 0; window->shell_cy = 0;
    window->shell_fg = SHELL_FG_DEFAULT; window->shell_bg = SHELL_BG_DEFAULT;
    window->shell_scroll = 0; window->shell_state = 0;
    window->shell_nparams = 0; window->shell_curparam = -1;
    for (r = 0; r < SHELL_ROWS_MAX; r++)
        for (c = 0; c < SHELL_COLS_MAX; c++) {
            window->shell_grid[r][c].ch = ' ';
            window->shell_grid[r][c].fg = window->shell_fg;
            window->shell_grid[r][c].bg = window->shell_bg;
        }
}

/*
 * Linha VIVA da Shell (modo normal, sem ecra alternativo): e' a linha 0 do
 * grid. O que o PTY/console escreve sem '\n' fica ali e e' desenhado entre o
 * historico e o prompt; cada '\n' fecha-a no scrollback (shell_commit_line) e
 * limpa-a. Antes o '\n' fazia cy++ e cometia SEMPRE a linha 0: a partir da
 * 2.a linha o historico repetia a 1.a e o resto perdia-se.
 */
static void shell_line_grid_clear(struct app_window *window)
{
    int c;

    for (c = 0; c < SHELL_COLS_MAX; c++) {
        window->shell_grid[0][c].ch = ' ';
        window->shell_grid[0][c].fg = window->shell_fg;
        window->shell_grid[0][c].bg = window->shell_bg;
    }
    window->shell_cx = 0;
    window->shell_cy = 0;
}

/* Acrescenta uma linha ao scrollback da Shell (apara espacos a direita). */
static void shell_hist_line_add(struct app_window *window, const char *text)
{
    char line[97];
    int e;

    snprintf(line, sizeof(line), "%s", text != NULL ? text : "");
    e = (int)strlen(line) - 1;
    while (e >= 0 && line[e] == ' ')
        line[e--] = '\0';
    if (window->shell_hist_line_count >= 512) {
        memmove(&window->shell_hist_lines[0][0],
            &window->shell_hist_lines[1][0],
            sizeof(window->shell_hist_lines[0]) * 511);
        window->shell_hist_line_count = 511;
    }
    snprintf(window->shell_hist_lines[window->shell_hist_line_count],
        sizeof(window->shell_hist_lines[0]), "%s", line);
    window->shell_hist_line_count++;
}

static void shell_reset(struct app_window *window)
{
    int slot = (int)(window - windows);
    const char *text = console_text[slot];
    size_t len = console_text_length[slot];
    size_t i;
    shell_clear(window);
    window->shell_input[0] = '\0';
    window->shell_input_length = 0;
    for (i = 0; i < len; i++)
        shell_feed(window, text[i]);
    shell_seen[slot] = len;
}

/* Rola o ecra do PTY (grid) uma linha para cima (modo PTY). */
static void shell_scroll_up(struct app_window *window)
{
    int r, c;

    memmove(&window->shell_grid[0][0], &window->shell_grid[1][0],
        sizeof(window->shell_grid[0]) * (SHELL_ROWS_MAX - 1));
    r = SHELL_ROWS_MAX - 1;
    for (c = 0; c < SHELL_COLS_MAX; c++) {
        window->shell_grid[r][c].ch = ' ';
        window->shell_grid[r][c].fg = window->shell_fg;
        window->shell_grid[r][c].bg = window->shell_bg;
    }
}

static void shell_apply_sgr(struct app_window *window)
{
    int i;
    if (window->shell_nparams == 0) {
        window->shell_fg = SHELL_FG_DEFAULT;
        window->shell_bg = SHELL_BG_DEFAULT;
        return;
    }
    for (i = 0; i < window->shell_nparams; i++) {
        int p = window->shell_params[i];
        if (p == 0) { window->shell_fg = SHELL_FG_DEFAULT;
                      window->shell_bg = SHELL_BG_DEFAULT; }
        else if (p >= 30 && p <= 37) window->shell_fg = shell_palette[p - 30];
        else if (p >= 90 && p <= 97) window->shell_fg = shell_palette[p - 90 + 8];
        else if (p >= 40 && p <= 47) window->shell_bg = shell_palette[p - 40];
        else if (p >= 100 && p <= 107) window->shell_bg = shell_palette[p - 100 + 8];
        else if (p == 39) window->shell_fg = SHELL_FG_DEFAULT;
        else if (p == 49) window->shell_bg = SHELL_BG_DEFAULT;
    }
}

static void shell_csi(struct app_window *window, char final)
{
    /* Buffer alternativo fullscreen (programas interactivos): a sonda de
     * background continua a drenar o PTY; ao sair, o scrollback volta. */
    if (window->shell_nparams > 0 && window->shell_params[0] == 1049 &&
        final == 'h') {
        memset(window->shell_alt, ' ', sizeof(window->shell_alt));
        window->shell_alt_active = 1;
        window->shell_alt_cx = 0; window->shell_alt_cy = 0;
        return;
    }
    if (window->shell_nparams > 0 && window->shell_params[0] == 1049 &&
        final == 'l') {
        window->shell_alt_active = 0;
        return;
    }

    if (final == 'm') {
        shell_apply_sgr(window);
    } else if (final == 'K') {
        int c;
        for (c = window->shell_cx; c < window->shell_cols; c++) {
            window->shell_grid[window->shell_cy][c].ch = ' ';
            window->shell_grid[window->shell_cy][c].fg = window->shell_fg;
            window->shell_grid[window->shell_cy][c].bg = window->shell_bg;
        }
    } else if (final == 'J') {
        /* ESC[2J / ESC[3J (o `clear` do /bin/sh escreve-os): limpa o ecra E o
         * scrollback -- o draw_shell desenha o historico, nao o grid. */
        if (window->shell_nparams == 0 || window->shell_params[0] == 2 ||
            window->shell_params[0] == 3)
            window->shell_hist_line_count = 0;
        shell_clear(window);
    } else if (final == 'H' || final == 'f') {
        int row = window->shell_nparams > 0 ? window->shell_params[0] : 1;
        int col = window->shell_nparams > 1 ? window->shell_params[1] : 1;
        if (row < 1) row = 1; if (col < 1) col = 1;
        window->shell_cy = row - 1; window->shell_cx = col - 1;
        if (window->shell_cy >= SHELL_ROWS_MAX)
            window->shell_cy = SHELL_ROWS_MAX - 1;
        if (window->shell_cx >= SHELL_COLS_MAX)
            window->shell_cx = SHELL_COLS_MAX - 1;
    } else if (final == 'A') {
        int n = window->shell_nparams > 0 ? window->shell_params[0] : 1;
        window->shell_cy -= n; if (window->shell_cy < 0) window->shell_cy = 0;
    } else if (final == 'B') {
        int n = window->shell_nparams > 0 ? window->shell_params[0] : 1;
        window->shell_cy += n;
        if (window->shell_cy >= SHELL_ROWS_MAX)
            window->shell_cy = SHELL_ROWS_MAX - 1;
    } else if (final == 'C') {
        int n = window->shell_nparams > 0 ? window->shell_params[0] : 1;
        window->shell_cx += n;
        if (window->shell_cx >= SHELL_COLS_MAX)
            window->shell_cx = SHELL_COLS_MAX - 1;
    } else if (final == 'D') {
        int n = window->shell_nparams > 0 ? window->shell_params[0] : 1;
        window->shell_cx -= n; if (window->shell_cx < 0) window->shell_cx = 0;
    }
    window->shell_nparams = 0; window->shell_curparam = -1;
}

/* Fecha a linha corrente do grid no scrollback infinito (a 1a linha fica
 * no topo; as novas caem sempre por baixo das antigas). */
static void shell_commit_row(struct app_window *window, int row)
{
    char line[97];
    int c;
    if (row < 0 || row >= SHELL_ROWS_MAX)
        return;
    for (c = 0; c < 96; c++)
        line[c] = window->shell_grid[row][c].ch != '\0' ?
            window->shell_grid[row][c].ch : ' ';
    line[96] = '\0';
    shell_hist_line_add(window, line);
}

static void shell_commit_line(struct app_window *window)
{
    shell_commit_row(window, 0);
}

static void shell_feed_alt(struct app_window *window, char c)
{
    if (c == '\r') { window->shell_alt_cx = 0; return; }
    if (c == '\n') {
        window->shell_alt_cx = 0; window->shell_alt_cy++;
        if (window->shell_alt_cy >= 28) {
            memmove(&window->shell_alt[0][0], &window->shell_alt[1][0],
                sizeof(window->shell_alt[0]) * 27);
            memset(window->shell_alt[27], ' ', sizeof(window->shell_alt[27]));
            window->shell_alt_cy = 27;
        }
        return;
    }
    if (c == '\b' || c == 127) {
        if (window->shell_alt_cx > 0) window->shell_alt_cx--;
        return;
    }
    if (c >= 32 && c <= 126) {
        if (window->shell_alt_cx >= 96) {
            window->shell_alt_cx = 0; window->shell_alt_cy++;
            if (window->shell_alt_cy >= 28)
                window->shell_alt_cy = 27;
        }
        window->shell_alt[window->shell_alt_cy][window->shell_alt_cx] = c;
        window->shell_alt_cx++;
    }
}

static void shell_feed(struct app_window *window, char c)
{
    if (window->shell_state == 1) {
        window->shell_state = (c == '[') ? 2 : 0;
        if (window->shell_state == 2) {
            window->shell_nparams = 0; window->shell_curparam = -1;
        }
        return;
    }
    if (window->shell_state == 2) {
        if (c >= '0' && c <= '9') {
            if (window->shell_curparam < 0) {
                if (window->shell_nparams < 8)
                    window->shell_params[window->shell_nparams++] = 0;
                window->shell_curparam =
                    window->shell_nparams > 0 ? window->shell_nparams - 1 : -1;
            }
            if (window->shell_curparam >= 0)
                window->shell_params[window->shell_curparam] =
                    window->shell_params[window->shell_curparam] * 10 + (c - '0');
            return;
        }
        if (c == ';') {
            window->shell_curparam = -1;
            if (window->shell_nparams < 8)
                window->shell_params[window->shell_nparams++] = 0;
            window->shell_curparam = window->shell_nparams - 1;
            return;
        }
        window->shell_state = 0;
        shell_csi(window, c);
        return;
    }
    if (c == '\033') { window->shell_state = 1; return; }
    if (c == '\r') { window->shell_cx = 0; return; }
    if (window->shell_alt_active) { shell_feed_alt(window, c); return; }
    if (window->shell_pty_active) {
        /*
         * Modo PTY (por omissao): o draw_shell desenha as 28 linhas do grid,
         * tal como o terminal do PTY as escreve. '\n' desce cy e, ao passar do
         * fundo, rola o grid. O scrollback (shell_hist_lines) so' e' usado
         * quando o PTY e' desligado (F2): shell_pty_stop copia o ecra para la'.
         */
        if (c == '\n') {
            window->shell_cx = 0;
            window->shell_cy++;
            if (window->shell_cy >= SHELL_ROWS_MAX) {
                shell_scroll_up(window);
                window->shell_cy = SHELL_ROWS_MAX - 1;
            }
            return;
        }
        if (c == '\b' || c == 127) {
            if (window->shell_cx > 0) {
                window->shell_cx--;
                window->shell_grid[window->shell_cy][window->shell_cx].ch = ' ';
            }
            return;
        }
        if (c >= 32 && c <= 126) {
            if (window->shell_cx >= SHELL_COLS_MAX) {
                window->shell_cx = 0;
                window->shell_cy++;
                if (window->shell_cy >= SHELL_ROWS_MAX) {
                    shell_scroll_up(window);
                    window->shell_cy = SHELL_ROWS_MAX - 1;
                }
            }
            window->shell_grid[window->shell_cy][window->shell_cx].ch = c;
            window->shell_grid[window->shell_cy][window->shell_cx].fg =
                window->shell_fg;
            window->shell_grid[window->shell_cy][window->shell_cx].bg =
                window->shell_bg;
            window->shell_cx++;
        }
        return;
    }
    /* Modo CMD (sem PTY): a linha 0 do grid e' a linha viva; cada '\n'
     * fecha-a no scrollback, que e' o que o draw_shell desenha de cima para
     * baixo, com o prompt "$" a seguir ao texto. */
    if (c == '\n') {
        /* Fecha a linha viva no scrollback e abre outra, vazia. */
        shell_commit_line(window);
        shell_line_grid_clear(window);
        return;
    }
    if (c == '\b' || c == 127) {
        if (window->shell_cx > 0) {
            window->shell_cx--;
            window->shell_grid[0][window->shell_cx].ch = ' ';
            window->shell_grid[0][window->shell_cx].fg = window->shell_fg;
            window->shell_grid[0][window->shell_cx].bg = window->shell_bg;
        }
        return;
    }
    if (c >= 32 && c <= 126) {
        if (window->shell_cx >= SHELL_COLS_MAX) {
            shell_commit_line(window);
            shell_line_grid_clear(window);
        }
        window->shell_cy = 0;
        window->shell_grid[0][window->shell_cx].ch = c;
        window->shell_grid[0][window->shell_cx].fg = window->shell_fg;
        window->shell_grid[0][window->shell_cx].bg = window->shell_bg;
        window->shell_cx++;
    }
}

/* Linha UNICA "comando params...": parte no primeiro espaco e entrega ao
 * console_run existente (que ja passa os parametros como argv). */
static void shell_run(struct app_window *window)
{
    char line[CONSOLE_INPUT_MAX + 1];
    int slot = (int)(window - windows);
    size_t i;

    while (window->shell_input_length > 0 &&
           window->shell_input[window->shell_input_length - 1] == ' ')
        window->shell_input[--window->shell_input_length] = '\0';
    if (window->shell_input_length == 0)
        return;
    snprintf(line, sizeof(line), "%s", window->shell_input);

    shell_hist_push(window, line);
    shell_line_push_undo(window);
    if (!shell_builtin_run(window, line)) {
        /* Eco DENTRO do grid (historico partilhado com o Terminal): */
        console_text_append_text(slot, "$ ");
        for (i = 0; line[i] != '\0'; i++)
            console_text_append(slot, &line[i], 1);
        console_text_append_text(slot, "\n");
        shell_launch_line(window, line);
    }

    window->shell_input[0] = '\0';
    window->shell_input_length = 0;
    window->shell_cursor = 0;
    window->shell_anchor = -1;
    window->shell_hist_idx = -1;
    window->shell_saved_valid = 0;
    window->shell_scroll = 0;
    dirty = 1;
}


static void shell_poll(void)
{
    int i;
    for (i = 0; i < MAX_WINDOWS; i++) {
        struct app_window *w = &windows[i];
        const char *text;
        size_t len, j;
        if (!w->open || w->app != APP_SHELL) continue;
        text = console_text[i];
        len = console_text_length[i];
        if (len < shell_seen[i]) shell_seen[i] = 0;
        for (j = shell_seen[i]; j < len; j++)
            shell_feed(w, text[j]);
        if (len != shell_seen[i]) {
            shell_seen[i] = len;
            dirty = 1;
        }
        shell_poll_run(w);
        shell_pty_poll(w);
    }
}

static void draw_shell(struct app_window *window)
{
    int x = window->x + WINDOW_PAD_X + 8;
    int y = window->y + TITLE_HEIGHT + 36;
    int panel_w = window->width - 2 * (WINDOW_PAD_X + 8);
    int rows = SHELL_ROWS_MAX;
    int prows = rows - 1; /* ultima linha visivel = prompt (modo normal) */
    int r, c;

    util_draw_header(window,
        window->shell_alt_active
            ? "SHELL FULLSCREEN (teclas byte-a-byte, F2 sai)"
            : window->shell_pty_active
                ? "SHELL (PTY interactivo byte-a-byte, F2 desliga)"
                : "SHELL (ANSI) - editor no grid, ENTER executa");
    fill_round_rect(x, y, panel_w, rows * 12 + 8, 6, rgb(17, 17, 17));
    if (window->shell_alt_active) {
        /* Ecrã cheio do programa (sonda em background ja drenou o PTY). */
        for (r = 0; r < rows; r++) {
            int row_y = y + 4 + r * 12;
            draw_text_raw(x, row_y, window->shell_alt[r],
                rgb(226, 232, 240), 1);
        }
        draw_text(x, window->y + window->height - 34,
            "FULLSCREEN: teclas vao byte-a-byte; F2 regressa ao scrollback",
            rgb(56, 189, 248), 1);
        return;
    }
    if (window->shell_pty_active) {
        /* CMD real: o grid E' o ecra do PTY (prompt do /bin/sh incluido,
         * na ultima linha do fluxo). Cursor em bloco verde-amarelo na
         * posicao real do cursor do shell. */
        for (r = 0; r < rows; r++) {
            int row_y = y + 4 + r * 12;
            for (c = 0; c < window->shell_cols; c++) {
                char one[2];
                one[0] = window->shell_grid[r][c].ch;
                one[1] = '\0';
                draw_text_raw(x + c * 6, row_y, one,
                    window->shell_grid[r][c].fg != 0
                        ? window->shell_grid[r][c].fg : SHELL_FG_DEFAULT, 1);
            }
        }
        fill_rect(x + window->shell_cx * 6,
            y + 4 + window->shell_cy * 12, 6, 8, rgb(154, 205, 50));
        draw_text(x, window->y + window->height - 34,
            "PTY: ENTER executa  Ctrl+C interrompe  F2 desliga  "
            "ESC fecha",
            rgb(56, 189, 248), 1);
        return;
    }
    /*
     * CMD/editor (2026-12-19): o texto cai de CIMA para baixo e o prompt "$"
     * segue a ultima linha escrita -- a linha 1 do painel e' a primeira linha
     * do scrollback visivel. So' quando as linhas enchem o painel e' que o
     * conteudo sobe e o prompt fica no fundo (como no cmd do Windows). Antes o
     * historico ficava sempre encostado ao topo e o prompt na ULTIMA linha do
     * grid, com 27 linhas vazias no meio: parecia um prompt fixo no fundo.
     */
    {
        int total = window->shell_hist_line_count;
        int first;
        int drawn = 0;
        int prompt_row;
        int live_len = 0;
        char live[97];
        int li;

        /* A linha viva (grid[0]) e' o que o PTY/console escreveu ainda sem
         * '\n' (o prompt da shell PTY, a linha a ser ecoada, uma saida
         * parcial). Sem isto o prompt do /bin/sh e o eco ficavam invisiveis
         * ate' ao primeiro '\n'. */
        for (li = SHELL_COLS_MAX - 1; li >= 0; li--)
            if (window->shell_grid[0][li].ch != ' ' &&
                window->shell_grid[0][li].ch != '\0') {
                live_len = li + 1;
                break;
            }
        for (li = 0; li < SHELL_COLS_MAX; li++)
            live[li] = window->shell_grid[0][li].ch != '\0' ?
                window->shell_grid[0][li].ch : ' ';
        live[SHELL_COLS_MAX] = '\0';

        if (window->shell_scroll > 0) {
            first = total - prows - window->shell_scroll;
            if (first < 0)
                first = 0;
        } else {
            first = total > prows ? total - prows : 0;
        }
        for (r = 0; r < prows; r++) {
            int idx = first + r;

            if (idx >= total)
                break;
            draw_text_raw(x, y + 4 + r * 12, window->shell_hist_lines[idx],
                rgb(204, 204, 204), 1);
            drawn++;
        }
        if (window->shell_scroll == 0 && live_len > 0 && drawn < prows) {
            draw_text_raw(x, y + 4 + drawn * 12, live, rgb(204, 204, 204), 1);
            drawn++;
        }
        prompt_row = drawn > prows ? prows : drawn;
        if (window->shell_scroll > 0) {
            /* PgUp: o prompt sai do ecra e a barra de estado diz onde se esta. */
            char buf[96];

            snprintf(buf, sizeof(buf), "...%d linhas atras (PgDn volta ao fim)",
                window->shell_scroll);
            draw_text_raw(x, y + 4 + prows * 12, buf, rgb(251, 191, 36), 1);
        } else {
            /* Prompt "$ ..." na linha a seguir ao texto, com cursor. */
            int py = y + 4 + prompt_row * 12;
            int i;

            draw_text_raw(x, py, "$", rgb(154, 205, 50), 1);
            draw_text_raw(x + 8, py, " ", rgb(226, 232, 240), 1);
            for (i = 0; window->shell_input[i] != '\0' &&
                i < SHELL_COLS_MAX - 4; i++) {
                char one[2];
                int sel = window->shell_anchor >= 0 &&
                    ((i >= window->shell_anchor && i < window->shell_cursor) ||
                     (i >= window->shell_cursor && i < window->shell_anchor));
                one[0] = window->shell_input[i]; one[1] = '\0';
                if (sel) fill_rect(x + 12 + i * 6, py, 6, 8, rgb(30, 64, 175));
                draw_text_raw(x + 12 + i * 6, py, one,
                    window->console_running ? rgb(148, 163, 184)
                                            : rgb(226, 232, 240), 1);
            }
            fill_rect(x + 12 + window->shell_cursor * 6, py, 2, 8,
                rgb(154, 205, 50));
            if (window->console_running)
                draw_text_raw(x + panel_w - 90, py, "...a correr",
                    rgb(251, 191, 36), 1);
            if (window->shell_searching) {
                char buf[160];
                snprintf(buf, sizeof(buf), "[busca: %s]", window->shell_search);
                draw_text_raw(x + 12 + window->shell_input_length * 6 + 12, py,
                    buf, rgb(251, 191, 36), 1);
            }
        }
    }
    draw_text(x, window->y + window->height - 34,
        "ENTER executa  Ctrl+V cola+executa  F2 PTY  PgUp/PgDn rola  ESC fecha",
        rgb(56, 189, 248), 1);
}



static void shell_key(struct app_window *window,
    const struct input_event *event)
{
    char ch = 0;
    int code = event->code;
    int len = (int)window->shell_input_length;
    if (event->value != INPUT_PRESS) return;
    if (event->code == INPUT_KEY_ESCAPE) { util_close_window(window); return; }
    if (code == INPUT_KEY_F2) {
        if (window->shell_pty_active) shell_pty_stop(window);
        else { window->shell_pty_restarts = 0; (void)shell_pty_start(window); }
        return;
    }
    if (window->shell_pty_active) {
        char b[1]; char escb[3]; escb[0]=(char)27; escb[1]='[';
        if (ctrl_down && code == INPUT_KEY_V) { shell_paste_and_run(window); return; }
        if (code == INPUT_KEY_ENTER) {
            char line[CONSOLE_INPUT_MAX + 1]; int slot2 = (int)(window - windows);
            size_t ln = window->shell_input_length;
            while (ln > 0 && window->shell_input[ln - 1] == ' ') ln--;
            window->shell_input[ln] = '\0'; window->shell_input_length = ln;
            if (ln == 0) { shell_pty_write(window, "\n", 1); dirty = 1; return; }
            snprintf(line, sizeof(line), "%s", window->shell_input);
            shell_hist_push(window, line);
            if (shell_builtin_run(window, line)) {
                /* clear/ls/dir: o comando correu no desktop (a saida ja' foi
                 * para o grid); manda um ENTER vazio ao /bin/sh para dar um
                 * prompt novo. */
                shell_pty_write(window, "\n", 1);
            } else if (shell_pty_intercept(window, line)) {
                size_t li; console_text_append_text(slot2, "$ ");
                for (li = 0; line[li] != '\0'; li++)
                    console_text_append(slot2, &line[li], 1);
                console_text_append_text(slot2, "\n");
                shell_pty_write(window, "\n", 1);
            } else {
                shell_pty_write(window, line, strlen(line));
                shell_pty_write(window, "\n", 1);
            }
            window->shell_input[0]='\0'; window->shell_input_length=0;
            window->shell_cursor=0; window->shell_anchor=-1;
            window->shell_hist_idx=-1; window->shell_saved_valid=0;
            window->shell_scroll=0; dirty = 1; return;
        }
        if (code == INPUT_KEY_BACKSPACE) {
            if (window->shell_cursor > 0) {
                memmove(window->shell_input + window->shell_cursor - 1,
                    window->shell_input + window->shell_cursor,
                    window->shell_input_length - (size_t)window->shell_cursor + 1);
                window->shell_input_length--; window->shell_cursor--;
            }
            b[0]=8; shell_pty_write(window, b, 1); dirty=1; return;
        }
        if (code == INPUT_KEY_TAB) { b[0]=9; shell_pty_write(window,b,1); return; }
        if (code == INPUT_KEY_UP_ARROW) {
            if (window->shell_hist_count > 0) {
                if (window->shell_hist_idx < 0) {
                    snprintf(window->shell_saved, sizeof(window->shell_saved), "%s", window->shell_input);
                    window->shell_saved_valid = 1;
                    window->shell_hist_idx = window->shell_hist_count - 1;
                } else if (window->shell_hist_idx > 0) window->shell_hist_idx--;
                shell_line_set(window, window->shell_hist[window->shell_hist_idx]);
            }
            escb[2]='A'; shell_pty_write(window, escb, 3); dirty=1; return;
        }
        if (code == INPUT_KEY_DOWN_ARROW) {
            if (window->shell_hist_idx >= 0) {
                if (window->shell_hist_idx < window->shell_hist_count - 1) {
                    window->shell_hist_idx++;
                    shell_line_set(window, window->shell_hist[window->shell_hist_idx]);
                } else {
                    window->shell_hist_idx = -1;
                    shell_line_set(window, window->shell_saved_valid ? window->shell_saved : "");
                }
            }
            escb[2]='B'; shell_pty_write(window, escb, 3); dirty=1; return;
        }
        if (code == INPUT_KEY_LEFT_ARROW) {
            if (window->shell_cursor > 0) window->shell_cursor--;
            escb[2]='D'; shell_pty_write(window, escb, 3); dirty=1; return;
        }
        if (code == INPUT_KEY_RIGHT_ARROW) {
            if (window->shell_cursor < (int)window->shell_input_length) window->shell_cursor++;
            escb[2]='C'; shell_pty_write(window, escb, 3); dirty=1; return;
        }
        if (ctrl_down && code == INPUT_KEY_C) { b[0]=3; shell_pty_write(window,b,1); return; }
        if (ctrl_down && code == INPUT_KEY_D) { b[0]=4; shell_pty_write(window,b,1); return; }
        if (ctrl_down && code == INPUT_KEY_L) { b[0]=12; shell_pty_write(window,b,1); return; }
        if (ctrl_down && code == INPUT_KEY_U) {
            shell_line_push_undo(window); window->shell_input[0]='\0';
            window->shell_input_length=0; window->shell_cursor=0;
            window->shell_anchor=-1; b[0]=21; shell_pty_write(window,b,1);
            dirty=1; return;
        }
        if (ctrl_down && code == INPUT_KEY_A) {
            window->shell_cursor=0; window->shell_anchor=-1; dirty=1; return; }
        if (ctrl_down && code == INPUT_KEY_E) {
            window->shell_cursor=(int)window->shell_input_length;
            window->shell_anchor=-1; dirty=1; return; }
        {
            char ch2 = llm_event_char(event);
            if (ch2 != 0 && window->shell_input_length < CONSOLE_INPUT_MAX) {
                size_t at=(size_t)window->shell_cursor;
                memmove(window->shell_input+at+1, window->shell_input+at,
                    window->shell_input_length-at+1);
                window->shell_input[at]=ch2; window->shell_input_length++;
                window->shell_cursor++; b[0]=ch2; shell_pty_write(window,b,1);
            }
        }
        dirty=1; return;
    }

    if (ctrl_down && code == INPUT_KEY_V) { shell_paste_and_run(window); return; }
    if (ctrl_down && code == INPUT_KEY_C) {
        if (window->shell_anchor >= 0) {
            int fd = open(CONSOLE_CLIPBOARD_PATH, O_WRONLY | O_CREAT | O_TRUNC, 0644);
            if (fd >= 0) {
                int a = window->shell_anchor < window->shell_cursor
                    ? window->shell_anchor : window->shell_cursor;
                int b = window->shell_anchor < window->shell_cursor
                    ? window->shell_cursor : window->shell_anchor;
                (void)write(fd, window->shell_input + a, (size_t)(b - a));
                close(fd);
            }
            window->shell_anchor = -1; dirty = 1;
        } else if (window->console_running && window->console_pid > 0) {
            (void)kill(window->console_pid, SIGINT);
            snprintf(window->util_status, sizeof(window->util_status),
                "SIGINT enviado ao comando (pid %d)", (int)window->console_pid);
            dirty = 1;
        }
        return;
    }
    if (ctrl_down && code == INPUT_KEY_L) {
        shell_clear(window); shell_feed(window, '$'); shell_feed(window, ' ');
        dirty = 1; return;
    }
    if (ctrl_down && code == INPUT_KEY_A) {
        window->shell_cursor = 0; window->shell_anchor = -1; dirty = 1; return;
    }
    if (ctrl_down && code == INPUT_KEY_E) {
        window->shell_cursor = len; window->shell_anchor = -1; dirty = 1; return;
    }
    if (ctrl_down && code == INPUT_KEY_U) {
        shell_line_push_undo(window);
        window->shell_input[0] = '\0'; window->shell_input_length = 0;
        window->shell_cursor = 0; window->shell_anchor = -1; dirty = 1; return;
    }
    if (ctrl_down && code == INPUT_KEY_K) {
        shell_line_push_undo(window);
        window->shell_input_length = (size_t)window->shell_cursor;
        window->shell_input[window->shell_input_length] = '\0';
        window->shell_anchor = -1; dirty = 1; return;
    }
    if (ctrl_down && code == INPUT_KEY_Z) {
        if (window->shell_has_undo) {
            snprintf(window->shell_redo, sizeof(window->shell_redo), "%s",
                window->shell_input);
            window->shell_has_redo = 1;
            shell_line_set(window, window->shell_undo);
            window->shell_has_undo = 0;
        }
        dirty = 1; return;
    }
    if (ctrl_down && code == INPUT_KEY_Y) {
        if (window->shell_has_redo) {
            snprintf(window->shell_undo, sizeof(window->shell_undo), "%s",
                window->shell_input);
            window->shell_has_undo = 1;
            shell_line_set(window, window->shell_redo);
            window->shell_has_redo = 0;
        }
        dirty = 1; return;
    }
    if (ctrl_down && code == INPUT_KEY_R) {
        window->shell_searching = !window->shell_searching;
        if (!window->shell_searching) window->shell_search[0] = '\0';
        dirty = 1; return;
    }
    if (ctrl_down && code == INPUT_KEY_D) {
        if (len == 0) util_close_window(window);
        return;
    }
    if (code == INPUT_KEY_HOME) {
        window->shell_cursor = 0;
        if (!shift_down) window->shell_anchor = -1;
        dirty = 1; return;
    }
    if (code == INPUT_KEY_END) {
        window->shell_cursor = len;
        if (!shift_down) window->shell_anchor = -1;
        dirty = 1; return;
    }
    if (code == INPUT_KEY_LEFT_ARROW) {
        if (shift_down && window->shell_anchor < 0)
            window->shell_anchor = window->shell_cursor;
        if (window->shell_cursor > 0) window->shell_cursor--;
        if (!shift_down) window->shell_anchor = -1;
        dirty = 1; return;
    }
    if (code == INPUT_KEY_RIGHT_ARROW) {
        if (shift_down && window->shell_anchor < 0)
            window->shell_anchor = window->shell_cursor;
        if (window->shell_cursor < len) window->shell_cursor++;
        if (!shift_down) window->shell_anchor = -1;
        dirty = 1; return;
    }
    if (code == INPUT_KEY_UP_ARROW) {
        if (window->shell_hist_count == 0) return;
        if (window->shell_hist_idx < 0) {
            snprintf(window->shell_saved, sizeof(window->shell_saved), "%s",
                window->shell_input);
            window->shell_saved_valid = 1;
            window->shell_hist_idx = window->shell_hist_count - 1;
        } else if (window->shell_hist_idx > 0) {
            window->shell_hist_idx--;
        }
        shell_line_push_undo(window);
        shell_line_set(window, window->shell_hist[window->shell_hist_idx]);
        dirty = 1; return;
    }
    if (code == INPUT_KEY_DOWN_ARROW) {
        if (window->shell_hist_idx < 0) return;
        if (window->shell_hist_idx + 1 < window->shell_hist_count) {
            window->shell_hist_idx++;
            shell_line_push_undo(window);
            shell_line_set(window,
                window->shell_hist[window->shell_hist_idx]);
        } else {
            window->shell_hist_idx = -1;
            shell_line_push_undo(window);
            shell_line_set(window,
                window->shell_saved_valid ? window->shell_saved : "");
        }
        dirty = 1; return;
    }
    if (code == INPUT_KEY_F8) {
        int hi;
        for (hi = window->shell_hist_count - 1; hi >= 0; hi--) {
            if (strstr(window->shell_hist[hi],
                       window->shell_input) != NULL) {
                shell_line_push_undo(window);
                shell_line_set(window, window->shell_hist[hi]);
                window->shell_hist_idx = hi;
                break;
            }
        }
        dirty = 1; return;
    }
    if (code == INPUT_KEY_TAB) {
        static const char *const cmds[] = {
            "cat ", "ls ", "ps ", "dir ", "sonda", "eolita ",
            "player ", "sh ", "kill ", "df ", "netstat ", "ping ",
            "reboot", "poweroff",
            "pkgin update", "pkgin list ", "pkgin search ",
            "pkgin install ", "pkgin remove ", "pkgin installed",
            "pkgin_all update", "pkgin_cd ", "pkgin_sets ",
            "pkg_add ", "pkg_delete ", "pkg_info ", "pkg_create ",
            NULL
        };
        char best[CONSOLE_INPUT_MAX + 1];
        size_t bestlen = 0;
        int ci;
        best[0] = '\0';
        for (ci = 0; cmds[ci] != NULL; ci++) {
            size_t cl = strlen(cmds[ci]), kk = 0;
            while (kk < (size_t)len && kk < cl &&
                   window->shell_input[kk] == cmds[ci][kk]) kk++;
            if (kk == (size_t)len && cl > bestlen) {
                snprintf(best, sizeof(best), "%s", cmds[ci]);
                bestlen = cl;
            }
        }
        if (bestlen > (size_t)len) {
            shell_line_push_undo(window);
            shell_line_set(window, best);
        }
        dirty = 1; return;
    }
    if (event->code == INPUT_KEY_ENTER) { shell_run(window); return; }
    if (event->code == INPUT_KEY_PAGE_UP) {
        /* Uma pagina = as linhas de historico que cabem no painel. O limite e'
         * o historico que existe: rolar mais do que isso so' mostrava vazio. */
        int page = SHELL_ROWS_MAX - 1;
        int max_scroll = window->shell_hist_line_count - page;

        if (max_scroll < 0)
            max_scroll = 0;
        window->shell_scroll += page;
        if (window->shell_scroll > max_scroll)
            window->shell_scroll = max_scroll;
        dirty = 1; return;
    }
    if (event->code == INPUT_KEY_PAGE_DOWN) {
        window->shell_scroll -= SHELL_ROWS_MAX - 1;
        if (window->shell_scroll < 0) window->shell_scroll = 0;
        dirty = 1; return;
    }
    if (event->code == INPUT_KEY_BACKSPACE) {
        if (window->shell_input_length > 0)
            window->shell_input[--window->shell_input_length] = '\0';
        dirty = 1; return;
    }
    ch = llm_event_char(event);
    if (ch == 0) return;
    if (window->shell_input_length < CONSOLE_INPUT_MAX) {
        window->shell_input[window->shell_input_length++] = ch;
        window->shell_input[window->shell_input_length] = '\0';
        dirty = 1;
    }
}

/* Preenche a linha unica da shell com "prog ficheiro" (sem executar):
 * e' o destino dos ficheiros do Eolita sem associacao. */
static void shell_prefill_line(struct app_window *window, const char *line)
{
    if (window == NULL || line == NULL)
        return;
    snprintf(window->shell_input, sizeof(window->shell_input), "%s", line);
    window->shell_input_length = strlen(window->shell_input);
    window->shell_scroll = 0;
}

/* Le as associacoes do PRIMEIRO FAT/USB acessivel (/GIROTRON.EXT) para a
 * RAM (/var/run/girotron-assoc.txt) -- num filho, nunca no ciclo. Os
 * candidatos sao os mesmos do guardar (assoc_save_all). Nunca no arranque:
 * so' quando o utilizador abre o Eolita. */
static void assoc_load_from_fat_async(struct app_window *window)
{
    util_start_child(window, 4, UTIL_SAVE_PATH,
        "for d in /dev/c0d0p2 /dev/c0d0p0 /dev/c0d0p1 /dev/c0d0p3 "
        "/dev/c0d1p0 /dev/usb_disk2 /dev/usb_disk0; do "
        "m=/mnt/girotron-fat; mkdir -p $m 2>/dev/null; "
        "if mount -t vfat $d $m >/dev/null 2>&1; then "
        "if [ -r $m/GIROTRON.EXT ]; then "
        "cp $m/GIROTRON.EXT /var/run/girotron-assoc.txt 2>/dev/null && "
        "echo \"assoc carregadas de $d:/GIROTRON.EXT\"; "
        "umount $m >/dev/null 2>&1; break; "
        "else umount $m >/dev/null 2>&1; fi; fi; done; "
        "echo assoc verificadas");
}

/* ---------------- Editor de linha da Shell (sem caixa separada) -------
 * O prompt "$ " vive NO grid, na ultima linha livre. Cola (Ctrl+V) executa:
 * cada linha colada entra na fila e shell_poll_run() lanca-a quando o
 * comando anterior acabou. Binarios GUI sao lancados como o dock faz
 * (filho directo); o resto corre pelo canal do console e a saida e'
 * interceptada para o grid. */

static void shell_line_push_undo(struct app_window *window)
{
    snprintf(window->shell_undo, sizeof(window->shell_undo), "%s",
        window->shell_input);
    window->shell_has_undo = 1;
    window->shell_has_redo = 0;
}

static void shell_hist_push(struct app_window *window, const char *line)
{
    if (line[0] == '\0')
        return;
    if (window->shell_hist_count > 0 &&
        strcmp(window->shell_hist[window->shell_hist_count - 1], line) == 0)
        return;
    if (window->shell_hist_count >= 64) {
        memmove(&window->shell_hist[0][0], &window->shell_hist[1][0],
            sizeof(window->shell_hist[0]) * 63);
        window->shell_hist_count = 63;
    }
    snprintf(window->shell_hist[window->shell_hist_count],
        sizeof(window->shell_hist[0]), "%s", line);
    window->shell_hist_count++;
}

static void shell_line_set(struct app_window *window, const char *line)
{
    snprintf(window->shell_input, sizeof(window->shell_input), "%s", line);
    window->shell_input_length = strlen(window->shell_input);
    window->shell_cursor = (int)window->shell_input_length;
    window->shell_anchor = -1;
}

static int shell_is_gui_binary(const char *cmd)
{
    /* pkgsrc/pkgin sao utilitarios de texto: correm pelo canal capturado
     * (ou no PTY byte-a-byte), nunca como "binario GUI" directo. */
    if (cmd != NULL &&
        (strcmp(cmd, "pkgin") == 0 || strcmp(cmd, "girotron_pkgin") == 0 ||
         strcmp(cmd, "/usr/bin/pkgin") == 0 ||
         strcmp(cmd, "/usr/bin/girotron_pkgin") == 0 ||
         strncmp(cmd, "pkg_", 4) == 0 ||
         strncmp(cmd, "pkgin_", 6) == 0))
        return 0;
    static const char *const guis[] = {
        "/usr/bin/player", "player",
        "/usr/bin/girotron_llm", "girotron_llm",
        "/usr/bin/girotron_player", "girotron_player",
        "eolita", "explorador", "girotron", NULL
    };
    int i;
    if (cmd == NULL || cmd[0] == '\0')
        return 0;
    for (i = 0; guis[i] != NULL; i++)
        if (strcmp(cmd, guis[i]) == 0)
            return 1;
    return 0;
}

static int shell_prog_exists(const char *prog)
{
    /* pkgin embutido (girotron_pkg.c) nao e' um ficheiro separado: conta
     * como comando disponivel para a shell/console o despacharem. */
    if (prog != NULL &&
        (strcmp(prog, "pkgin") == 0 || strcmp(prog, "girotron_pkgin") == 0))
        return 1;

    char path[256];
    struct stat st;
    const char *dirs[] = { "", "/usr/bin/", "/bin/", "/usr/pkg/bin/", NULL };
    int i;
    if (prog == NULL || prog[0] == '\0')
        return 0;
    if (strchr(prog, '/') != NULL)
        return stat(prog, &st) == 0 && (st.st_mode & 0111) != 0;
    for (i = 0; dirs[i] != NULL; i++) {
        snprintf(path, sizeof(path), "%s%s", dirs[i], prog);
        if (stat(path, &st) == 0 && (st.st_mode & 0111) != 0)
            return 1;
    }
    return 0;
}

/* Uma linha de saida de comando embutido: no modo PTY vai para o grid (o que
 * draw_shell desenha nesse modo); no modo CMD vai para o scrollback. */
static void shell_output_line(struct app_window *window, const char *text)
{
    if (window->shell_pty_active) {
        const char *p;

        for (p = text; *p != '\0'; p++)
            shell_feed(window, *p);
        shell_feed(window, '\n');
        return;
    }
    shell_hist_line_add(window, text);
}

/*
 * Comandos embutidos da Shell (2026-12-19, S21): `clear`/`cls`, `ls` e `dir`.
 *
 * Correm no proprio desktop -- sem fork, sem /bin/sh e sem PTY -- e escrevem
 * directamente no scrollback (shell_hist_lines), que rola com PgUp/PgDn.
 * `dir [pasta]` lista em formato comprido (<DIR> / tamanho) com cabecalhos de
 * pagina ("pagina N de M"); `ls [pasta]` lista so' os nomes em colunas.
 * O historico tem 512 linhas e a listagem e' cortada em 200 entradas para nao
 * empurrar o que la' estava.
 */
static int shell_builtin_list(struct app_window *window, const char *args,
    int long_format)
{
    char path[CONSOLE_INPUT_MAX + 1];
    char line[128];
    DIR *directory;
    struct dirent *entry;
    int total = 0, dirs = 0, files = 0, printed = 0;
    int pages, page = 0;
    const int per_page = 20;
    const int max_entries = 200;
    size_t plen;

    while (*args == ' ')
        args++;
    if (*args == '\0')
        snprintf(path, sizeof(path), "/");
    else
        snprintf(path, sizeof(path), "%s", args);
    plen = strlen(path);
    while (plen > 1 && path[plen - 1] == '/')
        path[--plen] = '\0';
    directory = opendir(path);
    if (directory == NULL) {
        snprintf(line, sizeof(line), "dir: '%s': %s", path, strerror(errno));
        shell_output_line(window, line);
        return 0;
    }
    while ((entry = readdir(directory)) != NULL) {
        if (strcmp(entry->d_name, ".") == 0 ||
            strcmp(entry->d_name, "..") == 0)
            continue;
        total++;
        if (total >= max_entries)
            break;
    }
    rewinddir(directory);
    pages = total > 0 ? (total + per_page - 1) / per_page : 1;
    if (long_format)
        snprintf(line, sizeof(line), " Diretorio: %s  (%d pagina(s))", path,
            pages);
    else
        snprintf(line, sizeof(line), " Diretorio: %s", path);
    shell_output_line(window, line);
    if (long_format) {
        while ((entry = readdir(directory)) != NULL) {
            char full[CONSOLE_INPUT_MAX * 2 + 4];
            struct stat info;
            int is_dir = 0;
            long size = 0;

            if (strcmp(entry->d_name, ".") == 0 ||
                strcmp(entry->d_name, "..") == 0)
                continue;
            if (printed >= max_entries) {
                shell_output_line(window, " ... (lista cortada)");
                break;
            }
            if (printed % per_page == 0) {
                page++;
                snprintf(line, sizeof(line),
                    "--- pagina %d de %d (PgUp/PgDn rola) ---", page, pages);
                shell_output_line(window, line);
            }
            snprintf(full, sizeof(full), "%s/%s", path, entry->d_name);
            if (stat(full, &info) == 0) {
                if (S_ISDIR(info.st_mode))
                    is_dir = 1;
                else
                    size = (long)info.st_size;
            }
            if (is_dir) {
                dirs++;
                snprintf(line, sizeof(line), "  <DIR>          %s",
                    entry->d_name);
            } else {
                files++;
                snprintf(line, sizeof(line), "  %10ld   %s", size,
                    entry->d_name);
            }
            shell_output_line(window, line);
            printed++;
        }
        snprintf(line, sizeof(line), " %d pasta(s), %d ficheiro(s)", dirs,
            files);
        shell_output_line(window, line);
    } else {
        char row[97];
        size_t used = 0;

        row[0] = '\0';
        while ((entry = readdir(directory)) != NULL) {
            size_t nl;

            if (strcmp(entry->d_name, ".") == 0 ||
                strcmp(entry->d_name, "..") == 0)
                continue;
            if (printed >= max_entries) {
                if (used > 0)
                    shell_output_line(window, row);
                shell_output_line(window, " ... (lista cortada)");
                used = 0;
                row[0] = '\0';
                break;
            }
            nl = strlen(entry->d_name);
            if (used > 0 && used + 1 + nl > 92) {
                shell_output_line(window, row);
                used = 0;
                row[0] = '\0';
            }
            if (used > 0) {
                row[used++] = ' ';
                row[used] = '\0';
            }
            if (used + nl < sizeof(row) - 1) {
                memcpy(row + used, entry->d_name, nl + 1);
                used += nl;
            }
            printed++;
        }
        if (used > 0)
            shell_output_line(window, row);
        snprintf(line, sizeof(line), " %d entrada(s)", printed);
        shell_output_line(window, line);
    }
    closedir(directory);
    return 1;
}

/* Devolve 1 quando `line` e' um comando embutido: nesse caso o eco "$ linha"
 * e a saida ja' ficaram no scrollback (nada vai para o console nem para o PTY). */
static int shell_builtin_run(struct app_window *window, const char *line)
{
    char cmd[CONSOLE_INPUT_MAX + 1];
    char echo[CONSOLE_INPUT_MAX + 4];
    const char *args;
    const char *p = line;
    size_t i = 0;

    while (*p == ' ')
        p++;
    while (p[i] != '\0' && p[i] != ' ' && i < sizeof(cmd) - 1) {
        cmd[i] = p[i];
        i++;
    }
    cmd[i] = '\0';
    args = p + i;
    while (*args == ' ')
        args++;
    if (cmd[0] == '\0')
        return 0;
    if (strcmp(cmd, "clear") == 0 || strcmp(cmd, "cls") == 0 ||
        strcmp(cmd, "CLEAR") == 0 || strcmp(cmd, "CLS") == 0) {
        window->shell_hist_line_count = 0;
        window->shell_scroll = 0;
        if (window->shell_pty_active)
            shell_clear(window);            /* ecra do PTY inteiro */
        else
            shell_line_grid_clear(window);  /* so' a linha viva */
        dirty = 1;
        return 1;
    }
    if (strcmp(cmd, "ls") == 0 || strcmp(cmd, "LS") == 0 ||
        strcmp(cmd, "dir") == 0 || strcmp(cmd, "DIR") == 0) {
        if (window->shell_pty_active)
            shell_feed(window, '\n');       /* fecha a linha do prompt do PTY */
        snprintf(echo, sizeof(echo), "$ %s", p);
        shell_output_line(window, echo);
        (void)shell_builtin_list(window, args,
            strcasecmp(cmd, "dir") == 0);
        window->shell_scroll = 0;
        dirty = 1;
        return 1;
    }
    /*
     * INET (2026-12-21): `inet`/`rede` no Shell faz o mesmo que no console
     * -- pede a rede ao /etc/girotron-netinit (net_activate, com
     * GIROTRON_NET_REQUEST=1) e diz onde ver o estado. Antes a palavra estava
     * na lista `known` e caia no console_run, sem resposta clara no Shell: o
     * operador ficava sem saber se o pedido saiu (queixa "a ativacao do drive
     * de internet a pedido ... tambem deve ser pelo shell").
     */
    if (strcmp(cmd, "inet") == 0 || strcmp(cmd, "rede") == 0 ||
        strcmp(cmd, "INET") == 0 || strcmp(cmd, "REDE") == 0) {
        if (window->shell_pty_active)
            shell_feed(window, '\n');
        shell_output_line(window, "$ inet  (pedido de rede ao netinit)");
        net_activate();
        shell_output_line(window,
            "Rede: pedido enviado (a ligar em fundo).");
        shell_output_line(window,
            "Estado: /var/run/girotron-net.status   Log: "
            "/var/run/girotron-net.log");
        shell_output_line(window,
            "Icone NET: cinza=desligada  amarelo=a ligar  verde=pronta  "
            "vermelho=falhou");
        window->shell_scroll = 0;
        dirty = 1;
        return 1;
    }
    /*
     * SENHA (2026-12-20): `senha <senha nova>` grava um registo novo no LBA 2
     * do disco fixo (3..8/USB como alternativa); `senha limpar` apaga-o. O eco
     * nao mostra a senha.
     */
    if (strcmp(cmd, "senha") == 0 || strcmp(cmd, "SENHA") == 0 ||
        strcmp(cmd, "password") == 0) {
        char report[160];

        if (window->shell_pty_active)
            shell_feed(window, '\n');
        shell_output_line(window, "$ senha ******");
        (void)password_command(args, report, sizeof(report));
        shell_output_line(window, report);
        window->shell_scroll = 0;
        dirty = 1;
        return 1;
    }
    return 0;
}

static int shell_launch_line(struct app_window *window, const char *line)
{
    char cmd[CONSOLE_INPUT_MAX + 1];
    char args[CONSOLE_INPUT_MAX + 1];
    char *sp;
    int slot = (int)(window - windows);

    snprintf(cmd, sizeof(cmd), "%s", line);
    sp = strchr(cmd, ' ');
    if (sp != NULL) {
        *sp = '\0';
        snprintf(args, sizeof(args), "%s", sp + 1);
        while (args[0] == ' ') memmove(args, args + 1, strlen(args));
    } else {
        args[0] = '\0';
    }
    if (shell_builtin_run(window, line))
        return 1;
    /* start/run/shell <prog> [params]: lanca como o dock (filho directo). */
    if (strcmp(cmd, "start") == 0 || strcmp(cmd, "run") == 0 ||
        strcmp(cmd, "shell") == 0) {
        char prog[CONSOLE_INPUT_MAX + 1];
        char pargs[CONSOLE_INPUT_MAX + 1];
        char *sp2;
        if (args[0] == '\0') {
            console_text_append_text(slot,
                "uso: start <programa> [parametros]\n");
            return 0;
        }
        snprintf(prog, sizeof(prog), "%s", args);
        sp2 = strchr(prog, ' ');
        if (sp2 != NULL) {
            *sp2 = '\0';
            snprintf(pargs, sizeof(pargs), "%s", sp2 + 1);
            while (pargs[0] == ' ') memmove(pargs, pargs + 1, strlen(pargs));
        } else {
            pargs[0] = '\0';
        }
        if (!shell_prog_exists(prog)) {
            console_text_append_text(slot, "nao conheco o comando: ");
            console_text_append_text(slot, prog);
            console_text_append_text(slot, "\n");
            return 0;
        }
        {
            pid_t child = fork();
            if (child == 0) {
                if (pargs[0] != '\0')
                    execlp(prog, prog, pargs, (char *)NULL);
                else
                    execlp(prog, prog, (char *)NULL);
                _exit(127);
            }
            if (child > 0) {
                char note[CONSOLE_INPUT_MAX + 64];
                snprintf(note, sizeof(note),
                    "[start %s pid %d%s]\n", prog, (int)child,
                    pargs[0] != '\0' ? " (a correr)" : "");
                console_text_append_text(slot, note);
                snprintf(window->util_status, sizeof(window->util_status),
                    "lancado: %s (pid %d)", prog, (int)child);
            }
            dirty = 1;
            return 1;
        }
    }
    /* reboot / REBOOT / sair / SAIR (caixa alta ou baixa): reset FORCADO
     * sem esperar nada -- reutiliza desktop_reboot() (caminho forcado:
     * service down em fundo + SIGKILL + sync + /sbin/reboot, sem sleep). */
    if (strcmp(cmd, "reboot") == 0 || strcmp(cmd, "REBOOT") == 0 ||
        strcmp(cmd, "sair") == 0 || strcmp(cmd, "SAIR") == 0) {
        console_text_append_text(slot, "[reboot forcado...]\n");
        (void)desktop_reboot(RB_AUTOBOOT);
        return 1;
    }
    /* pkgin/pkgsrc e comandos MINIX conhecidos: canal capturado. */
    {
        static const char *const known[] = {
            "ls", "cat", "ps", "dir", "sh", "echo", "kill", "df",
            "netstat", "ping", "sonda", "inet", "rede", "pkgin",
            "girotron_pkgin", "date", "id", "whoami", "hostname",
            "pwd", "cd", "mkdir", "rmdir", "rm", "cp", "mv", "grep",
            "head", "tail", "wc", "sleep", "uname", "mount", "umount",
            "reboot", "poweroff", "halt", "sync", NULL
        };
        int i, found = 0;
        if (shell_is_gui_binary(cmd) && !shell_prog_exists(cmd))
            found = 0;
        else if (shell_prog_exists(cmd) ||
                 strncmp(cmd, "pkg_", 4) == 0 ||
                 strncmp(cmd, "pkgin_", 6) == 0)
            found = 1;
        for (i = 0; known[i] != NULL && !found; i++)
            if (strcmp(cmd, known[i]) == 0)
                found = 1;
        if (!found) {
            console_text_append_text(slot, "nao conheco o comando: ");
            console_text_append_text(slot, cmd);
            console_text_append_text(slot,
                "\n(use start/run/shell <programa> [params] para binarios)\n");
            dirty = 1;
            return 0;
        }
    }
    snprintf(window->console_input, sizeof(window->console_input), "%s", cmd);
    window->console_input_length = strlen(window->console_input);
    snprintf(window->console_args, sizeof(window->console_args), "%s", args);
    window->console_args_length = strlen(window->console_args);
    window->console_line = 0;
    console_run(window, slot);
    dirty = 1;
    return 1;
}


static void shell_execute_line(struct app_window *window, const char *line)
{
    if (line == NULL || line[0] == '\0')
        return;
    shell_hist_push(window, line);
    (void)shell_launch_line(window, line);
}

static void shell_paste_and_run(struct app_window *window)
{
    FILE *file = fopen(CONSOLE_CLIPBOARD_PATH, "r");
    char line[CONSOLE_INPUT_MAX + 1];
    int n = 0;

    window->shell_queue_count = 0;
    if (file == NULL) {
        snprintf(window->util_status, sizeof(window->util_status),
            "clipboard vazio (Ctrl+V sem texto)");
        dirty = 1;
        return;
    }
    while (n < 8 && fgets(line, sizeof(line), file) != NULL) {
        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r'))
            line[--len] = '\0';
        if (line[0] == '\0')
            continue;
        snprintf(window->shell_queue[n], sizeof(window->shell_queue[0]),
            "%s", line);
        n++;
    }
    (void)fclose(file);
    window->shell_queue_count = n;
    snprintf(window->util_status, sizeof(window->util_status),
        n > 0 ? "a colar e executar %d linha(s)..." : "clipboard sem linhas",
        n);
    dirty = 1;
}

static void shell_poll_run(struct app_window *window)
{
    char line[CONSOLE_INPUT_MAX + 1];
    if (window->console_running || window->shell_queue_count <= 0)
        return;
    snprintf(line, sizeof(line), "%s", window->shell_queue[0]);
    if (window->shell_queue_count > 1)
        memmove(&window->shell_queue[0][0], &window->shell_queue[1][0],
            sizeof(window->shell_queue[0]) * (window->shell_queue_count - 1));
    window->shell_queue_count--;
    shell_execute_line(window, line);
}

/* Intercepta a linha ANTES de ela ir para o /bin/sh do PTY (shell CMD):
 * reboot/sair e start/run/shell sao tratados aqui; palavra inicial
 * desconhecida -> "nao conheco o comando" e a linha NUNCA chega ao
 * master; o resto (MINIX, rede, sonda, inet, pkgin...) vai inteiro
 * para o sh, cuja saida volta pelo master para o grid. */
static int shell_pty_intercept(struct app_window *window, const char *line)
{
    char cmd[CONSOLE_INPUT_MAX + 1]; char args[CONSOLE_INPUT_MAX + 1];
    const char *p = line; int slot = (int)(window - windows); size_t i;
    while (*p == ' ') p++;
    i = 0;
    while (p[i] != '\0' && p[i] != ' ' && i < sizeof(cmd) - 1) { cmd[i]=p[i]; i++; }
    cmd[i] = '\0';
    snprintf(args, sizeof(args), "%s", p + i);
    while (args[0] == ' ') memmove(args, args + 1, strlen(args));
    if (cmd[0] == '\0') return 0;
    if (strcmp(cmd,"reboot")==0||strcmp(cmd,"REBOOT")==0||
        strcmp(cmd,"sair")==0||strcmp(cmd,"SAIR")==0) {
        console_text_append_text(slot, "[reboot forcado...]\n");
        (void)desktop_reboot(RB_AUTOBOOT); return 1;
    }
    if (strcmp(cmd,"start")==0||strcmp(cmd,"run")==0||strcmp(cmd,"shell")==0) {
        char prog[CONSOLE_INPUT_MAX+1]; char pargs[CONSOLE_INPUT_MAX+1]; char *sp2;
        if (args[0]=='\0') {
            console_text_append_text(slot,"uso: start <programa> [parametros]\n");
            return 1;
        }
        snprintf(prog,sizeof(prog),"%s",args); sp2=strchr(prog,' ');
        if (sp2!=NULL) {
            *sp2='\0'; snprintf(pargs,sizeof(pargs),"%s",sp2+1);
            while (pargs[0]==' ') memmove(pargs,pargs+1,strlen(pargs));
        } else pargs[0]='\0';
        if (!shell_prog_exists(prog)) {
            console_text_append_text(slot,"nao conheco o comando: ");
            console_text_append_text(slot,prog);
            console_text_append_text(slot,"\n"); return 1;
        }
        { pid_t child=fork();
          if (child==0) {
            if (pargs[0]!='\0') execlp(prog,prog,pargs,(char*)NULL);
            else execlp(prog,prog,(char*)NULL);
            _exit(127);
          }
          if (child>0) {
            char note[CONSOLE_INPUT_MAX+64];
            snprintf(note,sizeof(note),"[start %s pid %d%s]\n",prog,(int)child,
                pargs[0]!='\0'?" (a correr)":"");
            console_text_append_text(slot,note);
          }
          dirty=1;
        }
        return 1;
    }
    {
        static const char *const known[] = {
            "ls","cat","ps","dir","sh","echo","kill","df","netstat","ping",
            "sonda","inet","rede","pkgin","girotron_pkgin","date","id",
            "whoami","hostname","pwd","cd","mkdir","rmdir","rm","cp","mv",
            "grep","head","tail","wc","sleep","uname","mount","umount",
            "reboot","poweroff","halt","sync","clear","env","vi","edit",
            "more","less",NULL };
        int k;
        for (k=0; known[k]!=NULL; k++)
            if (strcmp(cmd,known[k])==0) return 0;
        if (shell_prog_exists(cmd)||strncmp(cmd,"pkg_",4)==0||
            strncmp(cmd,"pkgin_",6)==0) return 0;
    }
    console_text_append_text(slot,"nao conheco o comando: ");
    console_text_append_text(slot,cmd);
    console_text_append_text(slot,"\n(use start/run/shell <programa> [params] para binarios)\n");
    dirty=1; return 1;
}

/* ---------------- Canal PTY interactivo (F2 na Shell) ----------------
 * Moldura classica do MINIX (a do telnetd/pty.c): o pai abre
 * /dev/ptypX (master), o filho faz setsid() e abre /dev/ttypX (escravo)
 * como stdin/stdout/stderr e corre /bin/sh. O desktop le o master sem
 * bloquear (O_NONBLOCK + drenagem curta por ciclo) e alimenta o grid;
 * cada tecla vai byte-a-byte para o master quando o PTY esta activo.
 * Sem PTY, a shell continua no canal do console (filho + ficheiro). */

static int shell_pty_start(struct app_window *window)
{
    char pty_name[32];
    char tty_name[32];
    int master = -1;
    int i;
    pid_t child;

    if (window->shell_pty_active)
        return 0;
    for (i = 0; i < 16; i++) {
        snprintf(pty_name, sizeof(pty_name), "/dev/ptyp%c",
            i < 10 ? '0' + i : 'a' + i - 10);
        master = open(pty_name, O_RDWR | O_NONBLOCK);
        if (master >= 0)
            break;
    }
    if (master < 0) {
        snprintf(window->util_status, sizeof(window->util_status),
            "PTY: sem /dev/ptyp* livre (%s)", strerror(errno));
        dirty = 1;
        return -1;
    }
    {
        size_t pl = strlen(pty_name);
        snprintf(tty_name, sizeof(tty_name), "/dev/ttyp%c",
            pl > 0 ? pty_name[pl - 1] : '0');
    }

    child = fork();
    if (child == 0) {
        int slave;
        (void)setsid();
        slave = open(tty_name, O_RDWR);
        if (slave < 0)
            _exit(127);
        {
            /* Winsize do grid da Shell (96x28): programas full-screen
             * desenham no tamanho certo sem resize manual. */
            struct winsize ws;
            memset(&ws, 0, sizeof(ws));
            ws.ws_col = 96; ws.ws_row = 28;
            (void)ioctl(slave, TIOCSWINSZ, &ws);
        }
        (void)dup2(slave, 0);
        (void)dup2(slave, 1);
        (void)dup2(slave, 2);
        if (slave > 2)
            close(slave);
        close(master);
        (void)setenv("TERM", "vt100", 1);
        (void)setenv("HOME", "/root", 1);
        (void)setenv("PATH", "/bin:/sbin:/usr/bin:/usr/sbin:/usr/pkg/bin", 1);
        execl("/bin/sh", "sh", "-i", (char *)NULL);
        _exit(127);
    }
    if (child < 0) {
        close(master);
        return -1;
    }
    window->shell_pty_master = master;
    window->shell_pty_pid = child;
    window->shell_pty_active = 1;
    window->shell_queue_count = 0;
    /* O ecra do PTY comeca LIMPO e no TOPO (linha 0): a mensagem e o prompt
     * do /bin/sh caem na primeira linha, nao a meio do painel (o '\n' inicial
     * que aqui estava punha tudo uma linha abaixo e, se o grid tivesse restos
     * do modo CMD, o PTY comecava onde o cursor tivesse ficado). */
    shell_clear(window);
    {
        const char *msg = "[Shell CMD (PTY): /bin/sh interactivo "
                          "byte-a-byte. F2 desliga, "
                          "ESC fecha]\n";
        const char *p;
        for (p = msg; *p != '\0'; p++)
            shell_feed(window, *p);
    }
    snprintf(window->util_status, sizeof(window->util_status),
        "PTY activo (%s, shell pid %d)", tty_name, (int)child);
    dirty = 1;
    return 0;
}

static void shell_pty_stop(struct app_window *window)
{
    if (window->shell_pty_master >= 0) {
        close(window->shell_pty_master);
        window->shell_pty_master = -1;
    }
    if (window->shell_pty_pid > 0) {
        int guard;
        (void)kill(window->shell_pty_pid, SIGHUP);
        /* Recolhe o filho (sem zombie): espera curta e limitada. */
        for (guard = 0; guard < 100; guard++) {
            if (waitpid(window->shell_pty_pid, NULL, WNOHANG) != 0)
                break;
            (void)usleep(10000);
        }
        window->shell_pty_pid = -1;
    }
    /* O que estava no ecra do PTY passa para o scrollback do modo CMD (as
     * linhas vazias ficam de fora) e o grid fica livre para a linha viva. */
    {
        int row;
        for (row = 0; row < SHELL_ROWS_MAX; row++) {
            int c, has = 0;
            for (c = 0; c < SHELL_COLS_MAX; c++)
                if (window->shell_grid[row][c].ch != ' ' &&
                    window->shell_grid[row][c].ch != '\0') {
                    has = 1;
                    break;
                }
            if (has)
                shell_commit_row(window, row);
        }
        shell_line_grid_clear(window);
        window->shell_scroll = 0;
    }
    window->shell_pty_active = 0;
    snprintf(window->util_status, sizeof(window->util_status),
        "PTY desligado (canal do console)");
    dirty = 1;
}

static void shell_pty_write(struct app_window *window, const char *bytes,
    size_t length)
{
    size_t done = 0;
    if (!window->shell_pty_active || window->shell_pty_master < 0)
        return;
    while (done < length) {
        ssize_t n = write(window->shell_pty_master, bytes + done,
            length - done);
        if (n <= 0)
            break;
        done += (size_t)n;
    }
}

static void shell_pty_poll(struct app_window *window)
{
    char buf[512];
    ssize_t n;
    size_t i;

    if (!window->shell_pty_active || window->shell_pty_master < 0)
        return;
    /* Drena sem bloquear: ate 4 leituras curtas por ciclo. */
    for (i = 0; i < 4; i++) {
        n = read(window->shell_pty_master, buf, sizeof(buf));
        if (n <= 0)
            break;
        {
            ssize_t j;
            for (j = 0; j < n; j++)
                shell_feed(window, buf[j]);
        }
        dirty = 1;
        if ((size_t)n < sizeof(buf))
            break;
    }
    /* Filho morto? Reinicia o PTY (janela aberta) para a shell CMD nunca
     * ficar muda; limite de 3 reinicios seguidos (F2 volta a ligar). */
    if (window->shell_pty_pid > 0) {
        int status;
        if (waitpid(window->shell_pty_pid, &status, WNOHANG) ==
            window->shell_pty_pid) {
            close(window->shell_pty_master);
            window->shell_pty_master = -1;
            window->shell_pty_pid = -1;
            window->shell_pty_active = 0;
            if (window->shell_pty_restarts < 3 &&
                shell_pty_start(window) == 0) {
                window->shell_pty_restarts++;
                snprintf(window->util_status, sizeof(window->util_status),
                    "PTY: shell reiniciada (tentativa %d)",
                    window->shell_pty_restarts);
            } else {
                snprintf(window->util_status, sizeof(window->util_status),
                    "PTY: shell terminou (F2 para religar)");
            }
            dirty = 1;
        }
    }
}
