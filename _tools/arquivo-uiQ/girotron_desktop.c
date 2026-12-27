#define _POSIX_C_SOURCE 200809L
/* inet_aton/htons: a MINIX expoe-os com esta macro (ver commands/arp/arp.c). */
#define _NETBSD_SOURCE 1

#include <arpa/inet.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <minix/fb.h>
#include <minix/girotron_hdc.h>
#include <minix/girotron_ipc.h>
#include <minix/input.h>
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
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/reboot.h>
#include <sys/ioc_disk.h>
#include <sys/ioc_fb.h>
#include <time.h>
#include <unistd.h>
#include "girotron_fat.h"
#include "girotron_ntfs.h"
#include "girotron_pkg.h"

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
#define CONSOLE_BUTTON_OFFSET (CONSOLE_INPUT_OFFSET + 22)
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
#define SONDA_CLIPBOARD_NAME "sonda.txt"
#define SONDA_CHUNK_MAX 1024
/* A sonda e a fotografia de um arranque a meio: no diagnostico de 2026-11-23
 * mostrou "pci: iniciando" e nao permitia decidir se o PCI acabou ativo ou se
 * expirou os 20 s do rc (a diferenca entre "ha disco USB" e "nao ha nada").
 * Alguns segundos depois volta a ler os estados e o fim do registo: o arranque
 * e um filme, nao uma fotografia. */
#define SONDA_RESAMPLE_SECONDS 12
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
    { APP_STORAGE,  "Persistencia HDC",   'P', 0x0f766e }
};

/* Parametros do Eolita (explorador de ficheiros): precisam de estar antes do
 * struct app_window porque a janela guarda este estado. */
#define EOLITE_MAX_ITEMS 120
#define EOLITE_NAME_MAX 64
#define EOLITE_PATH_MAX 144
#define EOLITE_TEXT_MAX 2048
#define EOLITE_SOURCES_MAX 24
#define EOLITE_ROW_HEIGHT 15
#define EOLITE_LIST_ROWS 12
#define EOLITE_COPY_BUFFER 4096

#define EOLITE_MODE_LIST 0
#define EOLITE_MODE_PREVIEW 1
#define EOLITE_MODE_EDIT 2
#define EOLITE_MODE_NAME 3
#define EOLITE_MODE_CONFIRM 4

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
    /* Console: linha em edicao, posicao de leitura da saida, scroll e estado. */
    char console_input[CONSOLE_INPUT_MAX + 1];
    size_t console_input_length;
    size_t console_read_offset;
    size_t console_scroll;
    int console_running;
    pid_t console_pid;
    int console_button_focus;
    /* Eolita: fonte atual, diretorio, lista, seleccao e modo de interacao. */
    int eolite_source;
    int eolite_cluster;
    int eolite_count;
    int eolite_selected;
    int eolite_scroll;
    int eolite_mode;
    int eolite_input_length;
    int eolite_text_length;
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
};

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
/* Relogio de recurso do modal: conta iteracoes de 50 ms do ciclo principal
 * (uma por cada select que expira sem entrada). Sem isto, uma maquina sem
 * RTC ficava com time() a falhar, o contador parado e o reset nunca saia. */
static int restart_ticks_left;
static int restart_tick_pending;
static int dock_restore_slot = -1;   /* janela minimizada com F5 a restaurar */
static int cursor_x;
static int cursor_y;
static int dragging_window = -1;
static int drag_dx;
static int drag_dy;
static int file_drag_slot = -1;
static int file_drag_x, file_drag_y, file_drag_moved, file_drag_open;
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
static int request_usb_start(void);
static int dirty = 1;
static int input_failed;

static void count_input_source(const struct input_event *event, int mouse)
{
    unsigned int device_id = event->devid;

    if (mouse) {
        if (device_id == PCKBD_MOUSE_ID)
            pckbd_mouse_event_count++;
        else if (device_id >= USB_HID_MOUSE_FIRST_ID &&
            device_id <= USB_HID_MOUSE_LAST_ID)
            usb_hid_mouse_event_count++;
        else
            other_mouse_event_count++;
    } else {
        if (device_id == PCKBD_KEYBOARD_ID)
            pckbd_keyboard_event_count++;
        else if (device_id >= USB_HID_KEYBOARD_FIRST_ID &&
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
static int eolite_open_source(struct app_window *window, int slot);
static void eolite_refresh(struct app_window *window, int slot);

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
        snprintf(name, sizeof(name), "sonda-%d.txt", index);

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
static void eolite_enter(struct app_window *window, int slot)
{
    eolite_item_t *item = eolite_selected_item(window, slot);

    if (item == NULL)
        return;
    if ((item->attr & GFAT_ATTR_DIRECTORY) != 0) {
        eolite_descend(window, slot, item->name, item->cluster);
        return;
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

    if (eolite_source_count >= EOLITE_SOURCES_MAX)
        return;
    source = &eolite_sources[eolite_source_count];
    snprintf(source->label, sizeof(source->label), "%s", label);
    snprintf(source->device, sizeof(source->device), "%s", device);
    source->backend = backend;
    eolite_source_count++;
}

/* Deteta as unidades: RAM-disk (MINIX) e particoes FAT de HD/USB. */
/* ------------------------------ Operacoes -------------------------------- */

/* ------------------------------- Desenho --------------------------------- */

#define EOLITE_TOOLBAR_Y 8
#define EOLITE_PANEL_W 148
#define EOLITE_LIST_X (EOLITE_PANEL_W + 20)
#define EOLITE_GOTO_Y 44
#define EOLITE_GOTO_ROWS 6
#define EOLITE_ACTION_Y (EOLITE_GOTO_Y + 16 + EOLITE_GOTO_ROWS * 13)
#define EOLITE_LIST_Y (EOLITE_ACTION_Y + 84)
#define EOLITE_VISIBLE_ROWS 12

static void eolite_draw(struct app_window *window, int slot)
{
    int x = window->x + 14;
    int toolbar_y = window->y + TITLE_HEIGHT + EOLITE_TOOLBAR_Y;
    int list_x = window->x + EOLITE_LIST_X;
    int list_y = window->y + TITLE_HEIGHT + EOLITE_LIST_Y;
    int goto_y = window->y + TITLE_HEIGHT + EOLITE_GOTO_Y;
    int action_y = window->y + TITLE_HEIGHT + EOLITE_ACTION_Y;
    int row;
    char line[EOLITE_PATH_MAX + 24];
    char size_text[16];

    draw_button(x, toolbar_y, 30, 20, "", rgb(71, 85, 105));
    eolite_draw_icon(x + 9, toolbar_y + 4, EOLITE_ICON_BACK);
    draw_button(x + 34, toolbar_y, 30, 20, "", rgb(71, 85, 105));
    eolite_draw_icon(x + 43, toolbar_y + 4, EOLITE_ICON_FORWARD);
    draw_button(x + 68, toolbar_y, 30, 20, "", rgb(30, 64, 175));
    eolite_draw_icon(x + 77, toolbar_y + 4, EOLITE_ICON_UP);
    draw_button(x + 106, toolbar_y, 40, 20, "", rgb(124, 58, 237));
    eolite_draw_icon(x + 109, toolbar_y + 4, EOLITE_ICON_CUT);
    draw_text_raw(x + 125, toolbar_y + 7, "CT", rgb(255, 255, 255), 1);
    draw_button(x + 150, toolbar_y, 40, 20, "", rgb(37, 99, 235));
    eolite_draw_icon(x + 153, toolbar_y + 4, EOLITE_ICON_COPY);
    draw_text_raw(x + 169, toolbar_y + 7, "CP", rgb(255, 255, 255), 1);
    draw_button(x + 194, toolbar_y, 40, 20, "", rgb(22, 163, 74));
    eolite_draw_icon(x + 197, toolbar_y + 4, EOLITE_ICON_PASTE);
    draw_text_raw(x + 213, toolbar_y + 7, "CL", rgb(255, 255, 255), 1);
    draw_button(x + 238, toolbar_y, 40, 20, "", rgb(217, 119, 6));
    eolite_draw_icon(x + 241, toolbar_y + 4, EOLITE_ICON_NEWDIR);
    draw_text_raw(x + 257, toolbar_y + 7, "NP", rgb(255, 255, 255), 1);
    draw_button(x + 282, toolbar_y, 40, 20, "", rgb(71, 85, 105));
    eolite_draw_icon(x + 285, toolbar_y + 4, EOLITE_ICON_VIEW);
    draw_text_raw(x + 301, toolbar_y + 7, "VR", rgb(255, 255, 255), 1);
    draw_button(window->x + window->width - 118, toolbar_y, 46, 20, "CR",
        rgb(190, 18, 60));
    draw_button(window->x + window->width - 66, toolbar_y, 52, 20, "IR",
        rgb(22, 163, 74));
    draw_text_raw(x, toolbar_y + 26, "Eolita", rgb(37, 99, 235), 1);
    if (window->eolite_mode == EOLITE_MODE_NAME)
        snprintf(line, sizeof(line), "%s_", window->eolite_input);
    else
        snprintf(line, sizeof(line), "%s", window->eolite_dir);
    draw_text_raw(list_x, toolbar_y + 26, line, rgb(15, 23, 42), 1);

    draw_text_raw(x, goto_y, "Goto:", rgb(37, 99, 235), 1);
    for (row = 0; row < eolite_source_count && row < EOLITE_GOTO_ROWS; row++) {
        int item_y = goto_y + 14 + row * 13;

        if (row == window->eolite_source)
            fill_rect(x - 2, item_y - 1, EOLITE_PANEL_W, 12,
                rgb(219, 234, 254));
        eolite_draw_icon(x, item_y - 2,
            eolite_icon_for_source(&eolite_sources[row]));
        draw_text_raw(x + 17, item_y, eolite_sources[row].label,
            rgb(15, 23, 42), 1);
    }
    draw_text_raw(x, action_y, "Actions:", rgb(37, 99, 235), 1);
    draw_text_raw(x, action_y + 14, "F2 renomear  F6 nova pasta",
        rgb(51, 65, 85), 1);
    draw_text_raw(x, action_y + 26, "F7 novo      Del apagar",
        rgb(51, 65, 85), 1);
    draw_text_raw(x, action_y + 38, "F8 escrita NTFS  F9 copiar  F10 cortar  F11 colar  F12 texto",
        rgb(51, 65, 85), 1);
    draw_text_raw(x, action_y + 50, "F3 ver  F4 editar  G: ir para",
        rgb(51, 65, 85), 1);

    if (window->eolite_mode == EOLITE_MODE_PREVIEW ||
        window->eolite_mode == EOLITE_MODE_EDIT) {
        size_t index = 0;
        int text_row = 0;

        draw_text_raw(list_x, list_y,
            window->eolite_mode == EOLITE_MODE_EDIT ?
                "EDITAR (F4 grava)" : "PREVIEW (F3 volta, F4 edita)",
            rgb(37, 99, 235), 1);
        while (text_row < EOLITE_VISIBLE_ROWS + 6) {
            char visible[92];
            size_t used = 0;

            while (window->eolite_text[index] != '\0' &&
                window->eolite_text[index] != '\n' &&
                used + 1 < sizeof(visible))
                visible[used++] = window->eolite_text[index++];
            visible[used] = '\0';
            if (window->eolite_text[index] == '\n')
                index++;
            draw_text_raw(list_x, list_y + 16 + text_row * 13, visible,
                rgb(15, 23, 42), 1);
            text_row++;
            if (window->eolite_text[index] == '\0')
                break;
        }
        draw_text_raw(x, window->y + window->height - 22,
            window->eolite_message, rgb(71, 85, 105), 1);
        return;
    }

    draw_text_raw(list_x, list_y, "File", rgb(37, 99, 235), 1);
    draw_text_raw(list_x + 220, list_y, "Type", rgb(37, 99, 235), 1);
    draw_text_raw(list_x + 300, list_y, "Size", rgb(37, 99, 235), 1);
    for (row = 0; row < EOLITE_VISIBLE_ROWS; row++) {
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
    if (window->eolite_count == 0)
        draw_text_raw(list_x, list_y + 14, "pasta vazia ou sem acesso",
            rgb(185, 28, 28), 1);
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
    eolite_item_t *item = eolite_selected_item(window, slot);

    dirty = 1;
    if (local_y >= EOLITE_TOOLBAR_Y && local_y <= EOLITE_TOOLBAR_Y + 20) {
        if (local_x >= 14 && local_x <= 44) {
            eolite_go_up(window, slot);
        } else if (local_x >= 48 && local_x <= 78) {
            window->eolite_needs_refresh = 1;
        } else if (local_x >= 82 && local_x <= 112) {
            eolite_go_up(window, slot);
        } else if (local_x >= 120 && local_x <= 160) {
            if (item != NULL && strcmp(item->name, "..") != 0) {
                window->eolite_clipboard_cut = 1;
                eolite_copy_selected(window, item);
            }
        } else if (local_x >= 164 && local_x <= 203) {
            if (item != NULL && strcmp(item->name, "..") != 0) {
                window->eolite_clipboard_cut = 0;
                eolite_copy_selected(window, item);
            }
        } else if (local_x >= 208 && local_x <= 247) {
            eolite_paste_run(window, slot);
        } else if (local_x >= 252 && local_x <= 291) {
            eolite_begin_name(window, 3, "novo.txt");
        } else if (local_x >= 296 && local_x <= 335) {
            if (item != NULL && !eolite_item_is_directory(item) &&
                eolite_read_text(window, slot, item) >= 0) {
                snprintf(window->eolite_input,
                    sizeof(window->eolite_input), "%s", item->name);
                window->eolite_input_length =
                    (int)strlen(window->eolite_input);
                window->eolite_mode = EOLITE_MODE_PREVIEW;
            }
        } else if (local_x >= window->width - 118 &&
            local_x <= window->width - 72) {
            /* CR: scandisk/corrigir da unidade aberta. */
            eolite_corrigir(window, slot);
        } else if (local_x >= window->width - 66 &&
            local_x <= window->width - 14) {
            eolite_begin_name(window, 4, window->eolite_dir);
        }
        return;
    }
    if (local_y >= EOLITE_GOTO_Y + 14 &&
        local_y < EOLITE_GOTO_Y + 14 + EOLITE_GOTO_ROWS * 13) {
        int index = (local_y - (EOLITE_GOTO_Y + 14)) / 13;

        if (index >= 0 && index < eolite_source_count) {
            window->eolite_source = index;
            eolite_depth[slot] = 0;
            eolite_open_source(window, slot);
            window->eolite_selected = 0;
            window->eolite_scroll = 0;
            window->eolite_needs_refresh = 1;
        }
        return;
    }
    if (local_x >= EOLITE_LIST_X && local_y >= EOLITE_LIST_Y + 14) {
        int index = window->eolite_scroll +
            (local_y - EOLITE_LIST_Y - 14) / 15;

        if (index >= 0 && index < window->eolite_count) {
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

static void eolite_scan_sources(void)
{
    static int done;
    int disk;
    int unit;

    if (done)
        return;
    done = 1;
    eolite_add_source("RAM-disk /", "", EOLITE_BACKEND_MINIX);
    /*
     * Volumes de bloco. A varredura cobre os quatro discos IDE/AHCI (c0d0..c0d3)
     * porque um volume NTFS pode estar no segundo disco (por exemplo um disco de
     * dados com uma particao NTFS): antes so o c0d0 era olhado e essa unidade
     * nunca aparecia no Goto.
     */
    for (disk = 0; disk < 4; disk++) {
        for (unit = 0; unit < 4; unit++) {
            char path[EOLITE_PATH_MAX];
            char label[32];

            snprintf(path, sizeof(path), "/dev/c0d%dp%d", disk, unit);
            if (access(path, F_OK) != 0)
                continue;
            snprintf(label, sizeof(label), "HD %s", path + 5);
            eolite_add_source(label, path, EOLITE_BACKEND_FAT);
        }
    }
    for (unit = 0; unit < 4; unit++) {
        int part;
        char path[EOLITE_PATH_MAX];
        char label[32];
        int found = 0;

        /*
         * As particoes primeiro. O no do disco inteiro (/dev/usb_diskN) so
         * serve um volume "superfloppy" (FAT sem tabela de particoes): no
         * LBA 0 de um pendrive normal esta o MBR, nao um setor de arranque
         * FAT, e o gfat_mount() falha. A primeira versao tentava o disco
         * inteiro antes das particoes e saia no primeiro no que existisse,
         * pelo que a FAT32 do pendrive nunca abria -- o sonda.txt gravado
         * com F11 ia para a RAM-disk e o Windows (X:) nunca o via.
         */
        for (part = 0; part < 4 && !found; part++) {
            snprintf(path, sizeof(path), "/dev/usb_disk%dp%d", unit, part);
            if (access(path, F_OK) != 0)
                continue;
            snprintf(label, sizeof(label), "USB %s", path + 5);
            eolite_add_source(label, path, EOLITE_BACKEND_FAT);
            found = 1;
        }
        if (found)
            continue;
        snprintf(path, sizeof(path), "/dev/usb_disk%d", unit);
        if (access(path, F_OK) != 0)
            continue;
        snprintf(label, sizeof(label), "USB %s", path + 5);
        eolite_add_source(label, path, EOLITE_BACKEND_FAT);
    }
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

static int open_window(enum app_kind app)
{
    int slot;

    /* Contar o uso aqui, no unico caminho que cria janelas: rato, teclado e
     * atalho do dock passam todos por ca e contam da mesma maneira. */
    dock_note_use(app);
    slot = app_slot(app);
    if (slot >= 0) {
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
    if (app == APP_STORAGE) {
        windows[slot].width = (int)screen_width * 4 / 5;
        windows[slot].height = (int)screen_height * 4 / 5;
        windows[slot].storage_log_follow = 1;
    }
    if (app == APP_TERMINAL)
        console_reset(slot);
    if (app == APP_FILES) {
        /* O Eolita ganha mais espaco: duas colunas, acoes e listagem. */
        windows[slot].width = (int)screen_width * 4 / 5;
        windows[slot].height = (int)screen_height * 4 / 5;
        eolite_scan_sources();
        eolite_depth[slot] = 0;
        windows[slot].eolite_source = 0;
        windows[slot].eolite_mode = EOLITE_MODE_LIST;
        windows[slot].eolite_selected = 0;
        windows[slot].eolite_scroll = 0;
        eolite_open_source(&windows[slot], slot);
        eolite_refresh(&windows[slot], slot);
        snprintf(windows[slot].eolite_message,
            sizeof(windows[slot].eolite_message),
            "ENTER entrar  F5 atualiza+grava  F6 pasta  F7 ficheiro  "
            "F8 NTFS escrita  F9/F10 marcar  F11 colar/sonda  F12 texto");
    }
    if (windows[slot].width < 340)
        windows[slot].width = 340;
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

    switch (code) {
    case INPUT_KEY_UP_ARROW:
        window->eolite_selected--;
        break;
    case INPUT_KEY_DOWN_ARROW:
        window->eolite_selected++;
        break;
    case INPUT_KEY_PAGE_UP:
        window->eolite_selected -= EOLITE_LIST_ROWS;
        break;
    case INPUT_KEY_PAGE_DOWN:
        window->eolite_selected += EOLITE_LIST_ROWS;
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
        /* Atualizar a listagem *e* forcar o disco a gravar o que ainda esta no
         * cache (FLUSH CACHE): e o que torna seguro desligar logo a seguir. */
        eolite_flush_volume(window, slot);
        window->eolite_needs_refresh = 1;
        snprintf(window->eolite_message, sizeof(window->eolite_message),
            "atualizado: cache do disco gravado (FLUSH CACHE)");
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
        if (code == INPUT_KEY_F4)
            window->eolite_mode = EOLITE_MODE_EDIT;
        else if (code == INPUT_KEY_F3 || code == INPUT_KEY_BACKSPACE)
            window->eolite_mode = EOLITE_MODE_LIST;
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

/* Abre a fonte escolhida no painel Goto. */
static int eolite_open_source(struct app_window *window, int slot)
{
    eolite_source_t *source;
    int result;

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
    eolite_volume_writable_fd[slot] = 1;
    eolite_volume_fd[slot] = open(source->device, O_RDWR);
    if (eolite_volume_fd[slot] < 0) {
        /* Sem O_RDWR (driver com FLAG_READONLY ou permissoes): abrir em
         * leitura e dizer ao gfat que nao escreva, em vez de falhar a meio. */
        eolite_volume_writable_fd[slot] = 0;
        eolite_volume_fd[slot] = open(source->device, O_RDONLY);
    }
    if (eolite_volume_fd[slot] < 0) {
        snprintf(window->eolite_message, sizeof(window->eolite_message),
            "%s: sem acesso (errno %d: %s)", source->device,
            errno != 0 ? errno : EIO, strerror(errno != 0 ? errno : EIO));
        return -1;
    }
    result = gfat_mount(&eolite_volumes[slot], eolite_volume_fd[slot],
        eolite_volume_writable_fd[slot], 0);
    if (result != 0) {
        gfat_unmount(&eolite_volumes[slot]);
        close(eolite_volume_fd[slot]);
        eolite_volume_fd[slot] = open(source->device, O_RDONLY);
        if (eolite_volume_fd[slot] >= 0)
            result = gfat_mount(&eolite_volumes[slot], eolite_volume_fd[slot],
                0, 0);
    }
    if (result == 0) {
        eolite_volume_kind[slot] = EOLITE_VOLUME_FAT;
    } else {
        /*
         * Nao e FAT (ou esta corrompido): tentar NTFS, sempre somente leitura.
         * E aqui que o tipo de volume e escolhido, sem que as fontes precisem
         * de saber o formato de cada disco.
         */
        gntfs_unmount(&eolite_ntfs_volumes[slot]);
        if (eolite_volume_fd[slot] >= 0)
            close(eolite_volume_fd[slot]);
        eolite_volume_fd[slot] = open(source->device, O_RDONLY);
        if (eolite_volume_fd[slot] >= 0)
            result = gntfs_mount(&eolite_ntfs_volumes[slot],
                eolite_volume_fd[slot], 0);
        if (result != 0) {
            eolite_close_volume(slot);
            snprintf(window->eolite_message, sizeof(window->eolite_message),
                "%s: FAT nem NTFS (%d)", source->device, result);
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
        window->eolite_scroll + EOLITE_LIST_ROWS)
        window->eolite_scroll =
            window->eolite_selected - EOLITE_LIST_ROWS + 1;
}

static void eolite_refresh(struct app_window *window, int slot)
{
    int count;
    int show_parent;

    if (window->eolite_source < 0 ||
        window->eolite_source >= eolite_source_count) {
        eolite_scan_sources();
        window->eolite_source = 0;
        eolite_open_source(window, slot);
    }
    show_parent = eolite_show_parent(window, slot);
    if (eolite_sources[window->eolite_source].backend ==
            EOLITE_BACKEND_MINIX) {
        count = eolite_list_minix(window, slot, show_parent);
    } else {
        if (!eolite_volume_open[slot])
            eolite_open_source(window, slot);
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

        if (!window->open || window->app != APP_TERMINAL ||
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
        "fechada conta como resposta)\n\n");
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
            "estado da rede: %s", host, (unsigned)port, attempt, timeout,
            net_status[0] != '\0' ? net_status : "desconhecido");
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
             */
            printf("pkgin embutido (http + gzip + tar; sem scripts de "
                "instalacao)\n");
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
        pid_t child;
        char path[64];

        if (to->minimized || cursor_x < to->x ||
            cursor_x >= to->x + to->width || cursor_y < to->y ||
            cursor_y >= to->y + to->height)
            continue;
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
        return;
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
    char script[CONSOLE_INPUT_MAX + 512];
    char output_path[64];
    char exit_path[64];
    pid_t child;
    int written;

    if (window->console_input_length == 0)
        return;
    /* Espacos a mais no fim nao devem mudar o comando (nem esconder `sonda`). */
    while (window->console_input_length > 0 &&
        window->console_input[window->console_input_length - 1] == ' ') {
        window->console_input_length--;
        window->console_input[window->console_input_length] = '\0';
    }
    if (window->console_input_length == 0)
        return;
    memcpy(command, window->console_input, window->console_input_length + 1);
    /* Comando embutido: a sonda nao passa pelo /bin/sh, logo nao pode bloquear
     * (ao contrario da antiga sonda IPC, que matava o HDC). */
    if (strcmp(command, "sonda") == 0) {
        window->console_input[0] = '\0';
        window->console_input_length = 0;
        console_probe(window, slot);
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
            console_run_tool(window, slot, tool);
            dirty = 1;
            return;
        }
    }
    console_text_append_text(slot, "\n$ ");
    console_text_append_text(slot, command);
    console_text_append_text(slot, "\n");
    console_output_paths(slot, output_path, sizeof(output_path),
        exit_path, sizeof(exit_path));
    /* Sem apagar os ficheiros antigos, o varrimento voltaria a ler a saida do
     * comando anterior a partir do offset zero. */
    unlink(output_path);
    unlink(exit_path);
    written = snprintf(script, sizeof(script),
        "exec >%s 2>&1; { %s ; }; printf '%%d' $? > %s",
        output_path, command, exit_path);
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
        console_probe(window, slot);
        break;
    default:
        console_run(window, slot);
        break;
    }
}

/* ============================= Sonda GiroTron =============================
 *
 * Comando `sonda` do console (embutido, sem passar pelo /bin/sh). Faz um
 * retrato do arranque e responde com evidencia a duas perguntas antigas:
 * porque e que o disco USB nao aparece e porque e que o HDC nao funciona.
 *
 *   1. nos de /dev que o arranque deveria ter criado (presente/ausente);
 *   2. estado de cada servico (/var/run/girotron-*.status);
 *   3. tentativa de montagem FAT e NTFS dos discos que existam, o que separa
 *      "o no nao existe" de "o no existe mas o conteudo nao e reconhecido";
 *   4. veredicto por bloqueio, indicando a etapa do arranque que falhou;
 *   5. copia dos registos relevantes (os mesmos do painel DISK);
 *   6. relatorio completo no clipboard + resumo guardado em memoria.
 *
 * So faz open()/read() em ficheiros e dispositivos: nunca faz IPC, por isso
 * nao pode bloquear a interface (licao da sonda IPC antiga, que matava o HDC).
 * ======================================================================== */

static void sonda_store_full(int slot, FILE *report, const char *bytes,
    size_t length, int to_console)
{
    if (length == 0)
        return;
    if (report != NULL)
        fwrite(bytes, 1, length, report);
    if (to_console)
        console_text_append(slot, bytes, length);
    /* Espelho em memoria, com o mesmo teto do console: descarta o inicio. */
    if (length >= SONDA_REPORT_MAX - 1) {
        bytes += length - (SONDA_REPORT_MAX - 2);
        length = SONDA_REPORT_MAX - 2;
        sonda_report_length = 0;
    }
    if (sonda_report_length + length > SONDA_REPORT_MAX - 1) {
        size_t drop = sonda_report_length / 2;

        memmove(sonda_report, sonda_report + drop,
            sonda_report_length - drop);
        sonda_report_length -= drop;
    }
    memcpy(sonda_report + sonda_report_length, bytes, length);
    sonda_report_length += length;
    sonda_report[sonda_report_length] = '\0';
}

/* Vai para a janela (o utilizador esta a ver) e para o relatorio. */
static void sonda_store(int slot, FILE *report, const char *bytes,
    size_t length)
{
    sonda_store_full(slot, report, bytes, length, 1);
}

/* Vai so para o ficheiro/relatorio: os registos inundariam a janela. */
static void sonda_store_quiet(int slot, FILE *report, const char *bytes,
    size_t length)
{
    sonda_store_full(slot, report, bytes, length, 0);
}

static void sonda_line(int slot, FILE *report, const char *format, ...)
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
    sonda_store(slot, report, chunk, (size_t)written);
}

/* Um no de /dev: presente (com o modo) ou ausente com o errno. */
static void sonda_device(int slot, FILE *report, const char *path)
{
    struct stat info;

    if (stat(path, &info) != 0) {
        sonda_line(slot, report, "  %-20s AUSENTE   (errno %d)\n", path,
            errno != 0 ? errno : ENOENT);
        return;
    }
    sonda_line(slot, report,
        "  %-20s presente  modo=%04o rdev=0x%08x bytes=%llu\n", path,
        (unsigned)(info.st_mode & 07777), (unsigned)info.st_rdev,
        (unsigned long long)info.st_size);
}

/* ==================== Apontadores do arranque real =======================
 *
 * O primeiro diagnostico em hardware (2026-11-23) mostrou estados coerentes
 * com um arranque a MEIO ("pci: iniciando", "usb: devmand ativo; iniciando
 * PCI") e nao permitia responder a pergunta que interessa: o PCI acabou
 * ativo (e o at_wini sobe) ou expirou os 20 s do rc (e o armazenamento morre
 * sem retry)? Faltavam quatro coisas, que esta versao acrescenta:
 *
 *   1. TEMPOS: idade (mtime) de cada ficheiro de estado, para separar "mudou
 *      agora" de "morreu ha minutos";
 *   2. REGISTO DE ARRANQUE: /var/run/girotron-boot.log, onde o rc escreve
 *      cada passo com data e hora -- incluindo "tempo esgotado";
 *   3. RASTOS: girotron-pci-init.log, devmand-debug.log, girotron-hdc.log, o
 *      lock do PCI, o pid do devmand e os residuos girotron-timeout-*.expired
 *      (dizem QUAL comando expirou);
 *   4. cobertura: sondam-se TODOS os nos de bloco (nao so o primeiro, que foi
 *      o que produziu a leitura falsa "c0d0p0 somente leitura"), com o errno
 *      traduzido, e repete-se a leitura 12 s depois.
 * ====================================================================== */

/* Resultado dos probes de um bloco: distingue "sem driver" de "conteudo
 * ilegivel" de "so leitura" -- o que separa a causa do sintoma. */
typedef struct {
    int opened;                  /* nos que abriram em O_RDONLY */
    int recognized;              /* nos com FAT ou NTFS reconhecido */
    int writable;                /* nos que abriram em O_RDWR */
    int driver_absent;           /* nos que falharam com ENXIO (sem driver) */
    int unreadable;              /* nos que abriram mas sem volume conhecido */
    char readable[EOLITE_PATH_MAX];
    char writable_path[EOLITE_PATH_MAX];
} sonda_probe_t;

/* Nos de bloco presentes em /dev (todos os que existem, para o relatorio). */
typedef struct {
    char paths[SONDA_PROBE_LIMIT][EOLITE_PATH_MAX];
    int count;
    int usb_present;
    int hdc_present;
} sonda_nodes_t;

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
 * Uma linha da tabela de tempos. stat() nao abre nada: e seguro mesmo para o
 * FIFO /var/run/girotron-usb.request (abri-lo em O_RDONLY, como fazia a versao
 * anterior, bloqueia a interface enquanto ninguem o escreve).
 */
static void sonda_file_row(int slot, FILE *report, const char *path)
{
    struct stat info;
    char stamp[32];
    char age[32];

    if (stat(path, &info) != 0) {
        sonda_line(slot, report, "  %-38s inexistente (errno %d)\n", path,
            errno != 0 ? errno : ENOENT);
        return;
    }
    sonda_stamp(info.st_mtime, stamp, sizeof(stamp));
    sonda_age(info.st_mtime, age, sizeof(age));
    if (S_ISDIR(info.st_mode)) {
        sonda_line(slot, report, "  %-38s diretorio          %s\n", path, age);
        return;
    }
    if (S_ISFIFO(info.st_mode)) {
        sonda_line(slot, report, "  %-38s FIFO               %s\n", path, age);
        return;
    }
    if (info.st_size == 0) {
        sonda_line(slot, report, "  %-38s vazio (0 bytes)    %s (criado %s)\n",
            path, age, stamp);
        return;
    }
    sonda_line(slot, report, "  %-38s %8llu bytes     %s (%s)\n", path,
        (unsigned long long)info.st_size, age, stamp);
}

/* Traducao do errno que interessa aqui: ENXIO nao e "somente leitura". */
static const char *sonda_errno_meaning(int error)
{
    switch (error) {
    case ENXIO:
        return "sem driver/servico neste no (o MAKEDEV criou o no mas o "
            "at_wini/ahci/usb_storage nunca subiu para este minor)";
    case ENODEV:
        return "dispositivo nao suportado pelo driver";
    case EACCES:
        return "acesso negado pelo driver";
    case EROFS:
        return "volume somente leitura";
    case EBUSY:
        return "ocupado (ja montado ou em uso)";
    case ENOENT:
        return "no inexistente";
    case EIO:
        return "erro de E/S do driver";
    case EPERM:
        return "operacao proibida para este descritor";
    default:
        return "sem significado registado";
    }
}

/* Le um pid de um ficheiro e testa-o com kill(pid, 0): distingue "o devmand
 * esta vivo" de "o pid ficou de um arranque anterior". */
static void sonda_pid_state(int slot, FILE *report, const char *path)
{
    struct stat info;
    char text[32];
    char age[32];
    ssize_t bytes;
    long value;
    int descriptor;

    if (stat(path, &info) != 0) {
        sonda_line(slot, report, "  %-38s inexistente (errno %d)\n", path,
            errno != 0 ? errno : ENOENT);
        return;
    }
    descriptor = open(path, O_RDONLY);
    if (descriptor < 0) {
        sonda_line(slot, report, "  %-38s open falhou (errno %d: %s)\n", path,
            errno != 0 ? errno : EIO,
            strerror(errno != 0 ? errno : EIO));
        return;
    }
    bytes = read(descriptor, text, sizeof(text) - 1);
    close(descriptor);
    sonda_age(info.st_mtime, age, sizeof(age));
    if (bytes <= 0) {
        sonda_line(slot, report, "  %-38s ilegivel (%s)\n", path, age);
        return;
    }
    text[bytes] = '\0';
    text[strcspn(text, "\r\n")] = '\0';
    value = strtol(text, NULL, 10);
    if (value <= 0) {
        sonda_line(slot, report, "  %-38s pid invalido ('%s'; %s)\n", path,
            text, age);
        return;
    }
    errno = 0;
    if (kill((pid_t)value, 0) == 0 || errno == EPERM)
        sonda_line(slot, report, "  %-38s pid %ld VIVO (%s)\n", path, value,
            age);
    else
        sonda_line(slot, report, "  %-38s pid %ld MORTO (errno %d: %s; %s)\n",
            path, value, errno != 0 ? errno : ESRCH,
            strerror(errno != 0 ? errno : ESRCH), age);
}

/*
 * Copia um ficheiro de texto para o relatorio (nunca para a janela: inundava o
 * console). max_bytes e um tecto e, se o ficheiro for maior, copia-se o FIM --
 * num registo de arranque e a ultima linha que diz onde ficou.
 */
static void sonda_dump_file(int slot, FILE *report, const char *note,
    const char *path, off_t max_bytes)
{
    struct stat info;
    char buffer[SONDA_CHUNK_MAX];
    char stamp[32];
    char age[32];
    off_t start = 0;
    ssize_t bytes;
    int last = '\n';
    int descriptor;

    if (stat(path, &info) != 0) {
        sonda_line(slot, report, "\n%s: %s inexistente (errno %d)\n", note,
            path, errno != 0 ? errno : ENOENT);
        return;
    }
    sonda_stamp(info.st_mtime, stamp, sizeof(stamp));
    sonda_age(info.st_mtime, age, sizeof(age));
    if (info.st_size == 0) {
        sonda_line(slot, report, "\n%s: %s existe mas esta VAZIO (%s; %s)\n",
            note, path, age, stamp);
        return;
    }
    if ((off_t)info.st_size > max_bytes) {
        start = (off_t)info.st_size - max_bytes;
        sonda_line(slot, report, "\n%s: %s (%llu bytes; inicio omitido; %s)\n",
            note, path, (unsigned long long)info.st_size, age);
    } else {
        sonda_line(slot, report, "\n%s: %s (%llu bytes; %s)\n", note, path,
            (unsigned long long)info.st_size, age);
    }
    descriptor = open(path, O_RDONLY);
    if (descriptor < 0) {
        sonda_line(slot, report, "  open falhou (errno %d: %s)\n",
            errno != 0 ? errno : EIO,
            strerror(errno != 0 ? errno : EIO));
        return;
    }
    if (start > 0 && lseek(descriptor, start, SEEK_SET) < 0) {
        int error = errno != 0 ? errno : EIO;

        close(descriptor);
        sonda_line(slot, report, "  seek falhou (errno %d: %s)\n", error,
            strerror(error));
        return;
    }
    for (;;) {
        ssize_t index;

        bytes = read(descriptor, buffer, sizeof(buffer));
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
        sonda_store_quiet(slot, report, buffer, (size_t)bytes);
    }
    close(descriptor);
    if (last != '\n')
        sonda_line(slot, report, "\n");
}

/*
 * open() + montagem: e a unica forma de distinguir "o no nao existe" de "o no
 * existe mas nada o reconhece". Le em modo somente-leitura (o volume nunca e
 * alterado por uma sonda).
 */
static void sonda_mount_probe(int slot, FILE *report, const char *device,
    sonda_probe_t *probe)
{
    gfat_t fat;
    gntfs_t ntfs;
    char label[66];
    uint64_t total = 0;
    uint64_t free_bytes = 0;
    int fd;
    int fat_result;
    int ntfs_result;

    fd = open(device, O_RDONLY);
    if (fd < 0) {
        int error = errno != 0 ? errno : EIO;

        if (error == ENXIO)
            probe->driver_absent++;
        sonda_line(slot, report, "  %-20s open falhou (errno %d: %s) -- %s\n",
            device, error, strerror(error), sonda_errno_meaning(error));
        return;
    }
    probe->opened++;
    memset(&fat, 0, sizeof(fat));
    label[0] = '\0';
    fat_result = gfat_mount(&fat, fd, 0, 0);
    if (fat_result == 0) {
        gfat_volume_info(&fat, label, sizeof(label), &total, &free_bytes);
        sonda_line(slot, report,
            "  %-20s FAT %s OK rotulo='%s' total=%llu MB livres=%llu MB\n",
            device, gfat_type_name(&fat), label,
            (unsigned long long)(total / (1024ULL * 1024ULL)),
            (unsigned long long)(free_bytes / (1024ULL * 1024ULL)));
        if (probe->readable[0] == '\0')
            snprintf(probe->readable, sizeof(probe->readable), "%s", device);
        probe->recognized++;
        gfat_unmount(&fat);
        close(fd);
        return;
    }
    memset(&ntfs, 0, sizeof(ntfs));
    label[0] = '\0';
    ntfs_result = gntfs_mount(&ntfs, fd, 0);
    if (ntfs_result == 0) {
        gntfs_volume_info(&ntfs, label, sizeof(label), &total, &free_bytes);
        sonda_line(slot, report,
            "  %-20s NTFS OK rotulo='%s' total=%llu MB usados=%llu MB "
            "(somente leitura)\n", device, label,
            (unsigned long long)(total / (1024ULL * 1024ULL)),
            (unsigned long long)(free_bytes / (1024ULL * 1024ULL)));
        if (probe->readable[0] == '\0')
            snprintf(probe->readable, sizeof(probe->readable), "%s", device);
        probe->recognized++;
        gntfs_unmount(&ntfs);
        close(fd);
        return;
    }
    close(fd);
    probe->unreadable++;
    sonda_line(slot, report,
        "  %-20s conteudo ilegivel (gfat=%d gntfs=%d)\n", device, fat_result,
        ntfs_result);
}

/*
 * Prova de escrita, sem alterar um unico byte do volume:
 *   1. abrir em O_RDWR (e isto que diz se o driver deixa escrever);
 *   2. DIOCFLUSH -- o pedido que faz o at_wini/ahci mandarem o FLUSH CACHE
 *      do disco (sem ele um reset perde o que ficou no cache da placa);
 *   3. gntfs_mount_rw, que le o $Volume e o $Bitmap: se o NTFS recusar, a
 *      biblioteca diz o motivo exato (volume sujo, $Bitmap fora dos limites,
 *      registo sem espaco, ...).
 * E o que responde a "porque e que o Eolita nao grava nada neste disco?".
 */
static void sonda_write_probe(int slot, FILE *report, const char *device,
    sonda_probe_t *probe)
{
    gntfs_t ntfs;
    int fd;
    int r;

    fd = open(device, O_RDWR);
    if (fd < 0) {
        int error = errno != 0 ? errno : EIO;

        sonda_line(slot, report, "  %-20s O_RDWR falhou (errno %d: %s) -- %s\n",
            device, error, strerror(error), sonda_errno_meaning(error));
        return;
    }
    probe->writable++;
    if (probe->writable_path[0] == '\0')
        snprintf(probe->writable_path, sizeof(probe->writable_path), "%s",
            device);
    sonda_line(slot, report, "  %-20s O_RDWR ok\n", device);
    errno = 0;
    if (ioctl(fd, DIOCFLUSH) == 0)
        sonda_line(slot, report, "  %-20s FLUSH CACHE (DIOCFLUSH) ok\n",
            device);
    else
        sonda_line(slot, report, "  %-20s FLUSH CACHE falhou (errno %d: %s) "
            "-- desligar so depois de um fecho limpo\n", device,
            errno != 0 ? errno : EIO, strerror(errno != 0 ? errno : EIO));
    memset(&ntfs, 0, sizeof(ntfs));
    if (gntfs_mount(&ntfs, fd, 0) == 0) {
        int dirty = -1;

        if (gntfs_volume_dirty(&ntfs, &dirty) == 0)
            sonda_line(slot, report, "  %-20s NTFS $Volume: %s\n", device,
                dirty ? "MARCADO SUJO (flag dirty posto -> correr o chkdsk; "
                    "o Fast Startup do Windows tambem o deixa posto)"
                : "limpo (sem flag dirty)");
        gntfs_unmount(&ntfs);
    }
    memset(&ntfs, 0, sizeof(ntfs));
    r = gntfs_mount_rw(&ntfs, fd, 0);
    if (r == 0) {
        uint64_t free_clusters = 0;

        gntfs_free_clusters(&ntfs, &free_clusters);
        sonda_line(slot, report, "  %-20s NTFS escrita: OK (%llu clusters "
            "livres) -- F8 no Eolita monta este volume para escrita\n",
            device, (unsigned long long)free_clusters);
        gntfs_unmount(&ntfs);
    } else {
        sonda_line(slot, report, "  %-20s NTFS escrita recusada: %d (%s)%s%s\n",
            device, r, gntfs_error_name(r),
            gntfs_last_error(&ntfs)[0] != '\0' ? " - " : "",
            gntfs_last_error(&ntfs));
    }
    close(fd);
}
/*
 * TEMPOS: idades de todos os ficheiros do arranque. E o que permite dizer
 * "mudou ha 3 s" (ainda a caminho) em vez de "morreu ha 8 minutos" -- a
 * leitura que faltou no diagnostico anterior, que apanhou o arranque a meio.
 * Os nomes sao os que o rc escreve mesmo (confirmados no girotron_x86.rc): sem
 * esta lista a sonda mostra o que o rc nunca toca.
 */
static void sonda_timeline(int slot, FILE *report)
{
    static const char *const paths[] = {
        "/var/run/girotron-boot.log",
        "/var/run/girotron-rc-errors.log",
        "/var/run/girotron-hdc.log",
        "/var/run/girotron-pci-init.log",
        "/var/run/girotron-pci.status",
        "/var/run/girotron-at-wini.status",
        "/var/run/girotron-hdc-boot.status",
        "/var/run/girotron-hdc.status",
        "/var/run/girotron-usb.status",
        "/var/run/girotron-input.status",
        "/var/run/girotron-pckbd.status",
        "/var/run/girotron-usb.request",
        "/var/run/girotron.desktop.ready",
        "/var/run/girotron-usbd.started",
        "/var/run/girotron-pci.lock",
        "/var/run/devmand.pid",
        "/var/run/devmand-debug.log",
        "/var/run/girotron-hdc-formatted",
        "/var/run/girotron-bootlog-probe.log",
        "/var/run/girotron-bootlog-write.log",
        "/var/run/girotron-clipboard.txt"
    };
    char boot_line[160];
    size_t i;

    sonda_line(slot, report, "\nTEMPOS (idade = mtime; o arranque e um filme, "
        "nao uma fotografia)\n");
    boot_line[0] = '\0';
    read_status_component("/var/run/girotron-boot.log", boot_line,
        sizeof(boot_line));
    sonda_line(slot, report, "  arranque (1a linha do boot.log): %s\n",
        boot_line[0] != '\0' ? boot_line
                             : "ausente (o rc nunca chegou a escrever)");
    for (i = 0; i < sizeof(paths) / sizeof(paths[0]); i++)
        sonda_file_row(slot, report, paths[i]);
}

/*
 * Marcadores de variante do rc (/etc). Sao os que mudam o ramo do arranque:
 *   girotron-rawprobe-test   -> o rc termina logo apos o VBE (nada mais arranca);
 *   girotron-usb-io-test     -> variante de teste de I/O da imagem;
 *   girotron-bootlog         -> o rc espera pelos workers e grava o boot.log.
 * Sem eles listados, um arranque "estranho" parece um defeito e e so a variante.
 */
static void sonda_markers(int slot, FILE *report)
{
    static const char *const markers[] = {
        "/etc/girotron-rawprobe-test",
        "/etc/girotron-usb-io-test",
        "/etc/girotron-bootlog"
    };
    size_t i;
    int present = 0;

    sonda_line(slot, report, "\nMARCADORES DE VARIANTE (/etc)\n");
    for (i = 0; i < sizeof(markers) / sizeof(markers[0]); i++) {
        if (access(markers[i], F_OK) == 0) {
            sonda_line(slot, report, "  %-38s PRESENTE\n", markers[i]);
            present = 1;
        } else {
            sonda_line(slot, report, "  %-38s ausente\n", markers[i]);
        }
    }
    if (!present)
        sonda_line(slot, report, "  (nenhum: arranque de produto normal)\n");
}

/*
 * Verificacao FAT da ultima gravacao do Eolita/F11. O desktop deixa o
 * veredicto em /var/run/girotron-fat-verify.log (releitura byte a byte pelo
 * dispositivo + estado do volume). Este trecho e o que diz, sem margem para
 * duvida, se o Windows vai ou nao pedir o scandisk ao montar a unidade.
 */
static void sonda_fat_verdict(int slot, FILE *report)
{
    char line[160];
    FILE *log;

    sonda_line(slot, report, "\nVERIFICACAO FAT (ultima gravacao do Eolita)\n");
    log = fopen("/var/run/girotron-fat-verify.log", "r");
    if (log == NULL) {
        sonda_line(slot, report,
            "  (sem gravacao verificada nesta sessao; use F11 no Eolita)\n");
        return;
    }
    while (fgets(line, sizeof(line), log) != NULL)
        sonda_line(slot, report, "  %s", line);
    fclose(log);
    sonda_line(slot, report,
        "  Na pratica: com \"sujo=nao\", FAT#1 igual e 0 clusters perdidos, o\n"
        "  Windows 10 monta a unidade sem correr o chkdsk. \"sujo=SIM\" ou\n"
        "  clusters perdidos significam que o Windows vai reparar o volume --\n"
        "  e que a gravacao anterior foi interrompida (desligar sem ejetar,\n"
        "  Fast Startup do Windows, ou remover a unidade a meio).\n");
}

/*
 * Rede: driver escolhido, estado do inet e endereco. Sem isto, "a rede nao
 * funciona" nao diz se faltou driver, se o inet morreu ou se so nao houve DHCP.
 */
static void sonda_net(int slot, FILE *report)
{
    char line[256];
    FILE *log;

    sonda_line(slot, report, "\nREDE (driver + inet + endereco)\n");
    log = fopen("/var/run/girotron-net.status", "r");
    if (log == NULL) {
        sonda_line(slot, report, "  (sem /var/run/girotron-net.status)\n");
    } else {
        while (fgets(line, sizeof(line), log) != NULL) {
            line[strcspn(line, "\r\n")] = '\0';
            sonda_line(slot, report, "  %s\n", line);
        }
        fclose(log);
    }
    sonda_line(slot, report, "  daemon minixai: 0 = Master/Slave em TCP puro "
        "(8080 por omissao)\n");
    sonda_line(slot, report, "  registo: /var/run/girotron-net.log\n");
}

/*
 * Residuos de run_with_timeout: por cada comando vigiado o rc cria
 * /var/run/girotron-timeout-<pid>.cancel (com "cancel" quando acabou a tempo) e
 * .expired (que so fica com conteudo quando o comando foi morto). Logo, um
 * .expired com bytes e a prova de que houve timeout -- e o nome traz o pid do
 * comando, que o boot.log identifica ("command timed out after 20s: ...").
 */
static void sonda_timeout_residues(int slot, FILE *report)
{
    static const char prefix[] = "girotron-timeout-";
    struct dirent *entry;
    DIR *directory;
    int found = 0;

    sonda_line(slot, report, "\nRESIDUOS DE TIMEOUT (run_with_timeout)\n");
    directory = opendir("/var/run");
    if (directory == NULL) {
        sonda_line(slot, report, "  /var/run ilegivel (errno %d)\n",
            errno != 0 ? errno : ENOENT);
        return;
    }
    while ((entry = readdir(directory)) != NULL) {
        char path[160];

        if (strncmp(entry->d_name, prefix, sizeof(prefix) - 1) != 0)
            continue;
        snprintf(path, sizeof(path), "/var/run/%s", entry->d_name);
        found = 1;
        sonda_file_row(slot, report, path);
    }
    closedir(directory);
    if (!found)
        sonda_line(slot, report, "  nenhum: nenhum comando foi vigiado "
            "(ou os ficheiros foram limpos)\n");
}

/*
 * RASTOS: o que cada peca escreveu. O registo de arranque vem primeiro porque
 * e o unico que tem a cronologia completa com data e hora; o resto serve para
 * confirmar quem chegou a correr:
 *   girotron-pci-init.log  o rc deixa "service callback not reached" como
 *                          marcador; a 1a marca real do PCI substitui-o.
 *                          Em MINIX 0 = OK, logo "callback_entered=0" e
 *                          "init_complete=0" querem dizer que o servidor PCI
 *                          ARRANCOU bem (era lido ao contrario);
 *   devmand-debug.log      enumeracao USB (vazio = o usbd nao enumerou nada);
 *   girotron-hdc.log       mensagens dos controladores, escritas pelo usbd;
 *   girotron-rc-errors.log erros do proprio rc e o instante em que arrancou.
 */
static void sonda_traces(int slot, FILE *report)
{
    sonda_line(slot, report, "\nRASTOS\n");
    sonda_dump_file(slot, report, "REGISTO DE ARRANQUE (girotron-boot.log)",
        "/var/run/girotron-boot.log", SONDA_LOG_TAIL_BYTES);
    sonda_dump_file(slot, report, "SERVIDOR PCI (pci-init.log)",
        "/var/run/girotron-pci-init.log", SONDA_TRACE_TAIL_BYTES);
    /*
     * Veredicto do PCI na convencao da MINIX (0 = OK). Sem isto o relatorio
     * induzia em erro: o marcador "service callback not reached" que o rc
     * escreve ficava no ficheiro para sempre e "init_complete=0" era lido como
     * falha, quando 0 e exatamente o valor de sucesso.
     */
    {
        FILE *pci = fopen("/var/run/girotron-pci-init.log", "r");
        char pci_line[128];
        int entered = 0;
        int complete = 0;

        if (pci != NULL) {
            while (fgets(pci_line, sizeof(pci_line), pci) != NULL) {
                if (strncmp(pci_line, "callback_entered=", 17) == 0)
                    entered = (pci_line[17] == '0');
                else if (strncmp(pci_line, "init_complete=", 14) == 0)
                    complete = (pci_line[14] == '0');
            }
            fclose(pci);
        }
        if (complete)
            sonda_line(slot, report, "  -> PCI: OK (0 = sucesso em MINIX)\n");
        else if (entered)
            sonda_line(slot, report, "  -> PCI: o callback chegou mas o init "
                "nao completou; ver a ultima linha acima\n");
        else
            sonda_line(slot, report, "  -> PCI: o servidor PCI nao chegou a "
                "correr (o marcador do rc continua no ficheiro)\n");
    }
    sonda_dump_file(slot, report, "DEVMAND / USB (devmand-debug.log)",
        "/var/run/devmand-debug.log", SONDA_TRACE_TAIL_BYTES);
    sonda_dump_file(slot, report, "CONTROLADORES USB (girotron-hdc.log)",
        "/var/run/girotron-hdc.log", SONDA_TRACE_TAIL_BYTES);
    sonda_dump_file(slot, report, "ERROS DO RC (rc-errors.log)",
        "/var/run/girotron-rc-errors.log", SONDA_TRACE_TAIL_BYTES);
}

/*
 * Escrita no ecra/serie: e por aqui que o arranque se pode prender. Com o VBE
 * ativo ninguem le /dev/console nem /dev/tty00 e a escrita enchia o buffer --
 * foi assim que o worker do rc ficou preso no arranque de 2026-11-24 (o lock
 * do PCI por remover e o usbd nunca lancado). O teste abre com O_NONBLOCK,
 * escreve um espaco e fecha: nunca bloqueia a interface e diz qual dos nos
 * esta cheio.
 *
 * Este no e ECO. O registo que conta fica em ficheiro (/var/run/*.log, ver
 * PROCEDIMENTO-GERAL.md R1): um `/dev/tty00` que recusa a escrita (errno 5
 * neste hardware) nao pode retirar nenhuma evidencia do arranque.
 */
static void sonda_terminal(int slot, FILE *report)
{
    static const char *const nodes[] = {
        "/dev/tty00",
        "/dev/console"
    };
    size_t i;

    sonda_line(slot, report, "\nTERMINAL (escrita no ecra/serie; o "
        "rc escreve aqui o diagnostico do arranque)\n");
    for (i = 0; i < sizeof(nodes) / sizeof(nodes[0]); i++) {
        int error;
        int fd;
        ssize_t written;

        fd = open(nodes[i], O_WRONLY | O_NONBLOCK);
        if (fd < 0) {
            error = errno;
            sonda_line(slot, report, "  %-16s open falhou (errno %d: %s)\n",
                nodes[i], error, strerror(error));
            continue;
        }
        errno = 0;
        written = write(fd, " ", 1);
        error = errno;
        close(fd);
        if (written == 1)
            sonda_line(slot, report, "  %-16s aceita escrita (buffer com "
                "espaco)\n", nodes[i]);
        else if (error == EAGAIN)
            sonda_line(slot, report, "  %-16s CAIXA CHEIA: ninguem le "
                "este no -- era aqui que o boot_status do rc ficava preso "
                "(EAGAIN)\n", nodes[i]);
        else
            sonda_line(slot, report, "  %-16s escrita falhou (errno %d: %s)\n",
                nodes[i], error, strerror(error));
    }
    sonda_line(slot, report, "  (o rc escreve o registo em ficheiro ANTES "
        "do eco; o boot.log fica completo mesmo com o terminal cheio)\n");
}

/* Estado dos processos/servicos que o rc arranca: o pid do devmand e o
 * marcador do usbd. O marcador e um ficheiro vazio (o rc faz ": >"), pelo que
 * se le a existencia e nao um pid. */
static void sonda_processes(int slot, FILE *report)
{
    static const char usbd_marker[] = "/var/run/girotron-usbd.started";

    sonda_line(slot, report, "\nPROCESSOS\n");
    sonda_pid_state(slot, report, "/var/run/devmand.pid");
    if (access(usbd_marker, F_OK) == 0)
        sonda_line(slot, report, "  %-38s PRESENTE (marcador: o rc lancou o "
            "usbd)\n", usbd_marker);
    else
        sonda_line(slot, report, "  %-38s ausente (o rc nunca lancou o usbd)\n",
            usbd_marker);
}

/* Que ficheiros de estado existem e o que dizem (nomes reais do rc).
 *
 * 64 bytes e nao 32: o rc escreve estados longos ("procurando pendrive com
 * particao HDC 0xDA" = 41 caracteres) e com 32 o `snprintf` cortava a palavra a
 * meio ("...com partica" na sonda de 2026-12-02). O limite aqui e so o tamanho
 * de um estado; nao ha razao para o apertar. */
typedef struct {
    char pci[64];
    char at_wini[64];
    char hdc_boot[64];
    char hdc[64];
    char usb[64];
    char input[64];
    char pckbd[64];
} sonda_services_t;

static void sonda_service(int slot, FILE *report, const char *name,
    const char *path, char *compact, size_t capacity)
{
    char raw[128];
    char text[96];

    read_status_component(path, raw, sizeof(raw));
    if (raw[0] == '\0')
        snprintf(text, sizeof(text), "ausente");
    else
        compact_service_status(raw, text, sizeof(text));
    sonda_line(slot, report, "  %-10s %-11s %s\n", name, text, path);
    if (compact != NULL && capacity > 0)
        snprintf(compact, capacity, "%s", text);
}

/* Le os sete estados de servico de uma so vez: a primeira amostra e a
 * re-amostra usam exactamente a mesma leitura, para as comparar. */
static void sonda_read_services(int slot, FILE *report, sonda_services_t *svc)
{
    memset(svc, 0, sizeof(*svc));
    sonda_service(slot, report, "pci", "/var/run/girotron-pci.status",
        svc->pci, sizeof(svc->pci));
    sonda_service(slot, report, "at_wini", "/var/run/girotron-at-wini.status",
        svc->at_wini, sizeof(svc->at_wini));
    sonda_service(slot, report, "hdc-boot",
        "/var/run/girotron-hdc-boot.status", svc->hdc_boot,
        sizeof(svc->hdc_boot));
    sonda_service(slot, report, "hdc", "/var/run/girotron-hdc.status",
        svc->hdc, sizeof(svc->hdc));
    sonda_service(slot, report, "usb", "/var/run/girotron-usb.status",
        svc->usb, sizeof(svc->usb));
    sonda_service(slot, report, "input", "/var/run/girotron-input.status",
        svc->input, sizeof(svc->input));
    sonda_service(slot, report, "pckbd", "/var/run/girotron-pckbd.status",
        svc->pckbd, sizeof(svc->pckbd));
}

/*
 * O veredicto cruza a cadeia do arranque (estados) com a prova fisica (nos de
 * /dev e o que abre de facto). Era esta segunda metade que faltava: sem ela,
 * um no do MAKEDEV sem driver foi lido como "disco somente leitura".
 */
static void sonda_verdict(int slot, FILE *report, const sonda_services_t *svc,
    const sonda_nodes_t *nodes, const sonda_probe_t *probe)
{
    sonda_line(slot, report, "\nVEREDICTO (cadeia do arranque + prova fisica)\n");
    if (nodes->usb_present)
        sonda_line(slot, report,
            "  USB: ha no /dev/usb_disk*; ver acima se a montagem FAT/NTFS o "
            "reconhece.\n");
    else if (strcmp(svc->pci, "ativo") != 0)
        sonda_line(slot, report,
            "  USB: parou no PCI (%s); sem PCI ativo nenhum controlador "
            "sobe.\n", svc->pci);
    else if (strcmp(svc->usb, "ativo") != 0)
        sonda_line(slot, report,
            "  USB: usbd nao esta ativo (%s), logo o dispositivo nunca e "
            "enumerado. Evidencia: /var/run/girotron-usb.status e "
            "/var/run/devmand-debug.log.\n", svc->usb);
    else
        sonda_line(slot, report,
            "  USB: usbd ativo (%s) mas sem /dev/usb_disk*: falta a ligacao do "
            "dispositivo a porta. Ver /var/run/devmand-debug.log.\n", svc->usb);

    if (!nodes->hdc_present) {
        if (strcmp(svc->at_wini, "ativo") != 0)
            sonda_line(slot, report,
                "  HDC: at_wini nao esta ativo (%s); sem driver de disco nao "
                "ha /dev/c0d*p*.\n", svc->at_wini);
        else
            sonda_line(slot, report,
                "  HDC: at_wini ativo (%s) mas sem /dev/c0d*p*: falhou a "
                "deteccao de disco/particao (hdc=%s hdc-boot=%s).\n",
                svc->at_wini, svc->hdc, svc->hdc_boot);
    } else if (probe->driver_absent > 0 && probe->recognized == 0) {
        sonda_line(slot, report,
            "  HDC: os nos /dev/c0d*p* EXISTEM mas nenhum abre para I/O (%d "
            "deram ENXIO = sem driver por detras do no). Sao nos do MAKEDEV: "
            "nao ha volume nenhum para o Eolita e o servico HDC (hdc=%s "
            "hdc-boot=%s) nao desbloqueia isto enquanto o at_wini nao subir.\n",
            probe->driver_absent, svc->hdc, svc->hdc_boot);
    } else if (probe->recognized > 0) {
        sonda_line(slot, report,
            "  HDC: volume utilizavel em %s (%d gravaveis). O Eolita fala "
            "diretamente com o driver, pelo que o servico HDC (%s) so e "
            "preciso para formatar/registar.\n", probe->readable,
            probe->writable, svc->hdc);
    } else {
        sonda_line(slot, report,
            "  HDC: nos presentes mas nenhum volume reconhecido; ver as linhas "
            "de MONTAGEM acima.\n");
    }
    sonda_line(slot, report,
        "  Blocos: %d abriram; %d com volume reconhecido (%s); %d gravaveis "
        "(%s); %d sem driver (ENXIO); %d ilegiveis.\n", probe->opened,
        probe->recognized,
        probe->readable[0] != '\0' ? probe->readable : "nenhum",
        probe->writable,
        probe->writable_path[0] != '\0' ? probe->writable_path : "nenhum",
        probe->driver_absent, probe->unreadable);
    sonda_line(slot, report,
        "  Entrada: kbdmux/mousemux = o que o desktop abre de facto; input=%s "
        "pckbd=%s (o pckbd serve o rato PS/2 -- com a emulacao que o BIOS faz "
        "do rato USB -- e o console do kernel).\n", svc->input, svc->pckbd);
    if (mouse_fd >= 0)
        sonda_line(slot, report,
            "  Rato: /dev/mousemux aberto pelo desktop; eventos=%llu destes "
            "USB HID=%llu PS/2=%llu (o rato nao e opcional: sem ele o desktop "
            "nao abre).\n", mouse_event_count,
            usb_hid_mouse_event_count, pckbd_mouse_event_count);
    else if (mouse_open_error != 0)
        sonda_line(slot, report,
            "  Rato: /dev/mousemux NAO abriu (errno %d: %s) -- o desktop "
            "ficaria sem cursor; ver a seccao TERMINAL e os nos usb_mouse*.\n",
            mouse_open_error, strerror(mouse_open_error));
    else
        sonda_line(slot, report,
            "  Rato: /dev/mousemux ainda nao foi aberto (o desktop so o "
            "faz no arranque).\n");
}

/* Junta um no presente a lista de probes (tecto: SONDA_PROBE_LIMIT). */
static void sonda_nodes_add(sonda_nodes_t *nodes, const char *path)
{
    if (nodes->count >= SONDA_PROBE_LIMIT)
        return;
    snprintf(nodes->paths[nodes->count], EOLITE_PATH_MAX, "%s", path);
    nodes->count++;
}

/*
 * Lista os nos de /dev relevantes: stat() de todos e open() so dos que existem.
 * A versao anterior sondava apenas o PRIMEIRO de cada tipo, e como /dev/c0d0p0
 * existe sempre (no do MAKEDEV, mesmo sem driver) o "primeiro no" era um no sem
 * driver -- foi assim que um diagnostico anterior concluiu que o disco estava
 * so de leitura (errno 6 = ENXIO = sem driver, nao um volume protegido).
 */
static void sonda_devices(int slot, FILE *report, sonda_nodes_t *nodes)
{
    char probe[EOLITE_PATH_MAX];
    int unit;
    int part;

    memset(nodes, 0, sizeof(*nodes));
    sonda_line(slot, report, "\nNOS DE /dev\n");
    for (unit = 0; unit < 4; unit++) {
        snprintf(probe, sizeof(probe), "/dev/usb_disk%d", unit);
        sonda_device(slot, report, probe);
        if (access(probe, F_OK) == 0) {
            nodes->usb_present = 1;
            sonda_nodes_add(nodes, probe);
        }
        for (part = 0; part < 2; part++) {
            snprintf(probe, sizeof(probe), "/dev/usb_disk%dp%d", unit, part);
            sonda_device(slot, report, probe);
            if (access(probe, F_OK) == 0) {
                nodes->usb_present = 1;
                sonda_nodes_add(nodes, probe);
            }
        }
    }
    for (unit = 0; unit < 4; unit++) {
        snprintf(probe, sizeof(probe), "/dev/c0d%d", unit);
        sonda_device(slot, report, probe);
        if (access(probe, F_OK) == 0) {
            nodes->hdc_present = 1;
            sonda_nodes_add(nodes, probe);
        }
        for (part = 0; part < 4; part++) {
            snprintf(probe, sizeof(probe), "/dev/c0d%dp%d", unit, part);
            sonda_device(slot, report, probe);
            if (access(probe, F_OK) == 0) {
                nodes->hdc_present = 1;
                sonda_nodes_add(nodes, probe);
            }
        }
    }
    sonda_device(slot, report, "/dev/kbdmux");
    sonda_device(slot, report, "/dev/mousemux");
    sonda_device(slot, report, "/dev/pckbd");
    sonda_device(slot, report, "/dev/log");
    sonda_line(slot, report,
        "  %d nos de bloco presentes na lista de probes (tecto %d)\n",
        nodes->count, SONDA_PROBE_LIMIT);
}

/*
 * A sonda corre num PROCESSO FILHO.
 *
 * No 1o diagnostico em hardware real (HP EliteDesk 705 G1, 24-11-2026) a
 * interface congelava uns segundos de cada vez que a sonda corria:
 * sonda_mount_probe e sonda_write_probe fazem open()/DIOCFLUSH/montagem em
 * volumes que respondem devagar (dezenas de segundos no UHCI) e o ciclo do
 * desktop e uma so thread. Aqui so se escreve o relatorio no ficheiro do
 * clipboard; quem o mostra no ecra e o processo pai, quando este filho termina.
 *
 * O relatorio fica em /var/run/girotron-clipboard.txt, por isso LIMPAR o
 * console ou fechar a janela nao o perde -- e o Eolita escreve o ficheiro com
 * F11 (sonda.txt).
 */
static void sonda_write_first_sample(int slot, FILE *report, time_t now)
{
    sonda_services_t services;
    sonda_nodes_t nodes;
    sonda_probe_t probe;
    struct stat info;
    int i;

    memset(&probe, 0, sizeof(probe));
    sonda_line(slot, report, "SONDA GIROTRON  %s", ctime(&now));
    sonda_stamp(now, sonda_first_stamp, sizeof(sonda_first_stamp));
    sonda_line(slot, report, "barra de estado : %s\n", product_status);
    /* Existencia, nao conteudo: desktop.ready e um marcador de 0 bytes (ler o
     * conteudo dizia "ausente" com o marcador presente) e usb.request e um FIFO
     * (open() nele bloquearia a interface enquanto ninguem escrevesse). */
    if (stat("/var/run/girotron.desktop.ready", &info) == 0)
        sonda_line(slot, report, "desktop.ready   : marcador presente (%llu "
            "bytes) -- o desktop publicou prontidao\n",
            (unsigned long long)info.st_size);
    else
        sonda_line(slot, report, "desktop.ready   : ausente -- os workers do rc "
            "ainda esperam pelo desktop (ate 120 s/600 s)\n");
    if (stat("/var/run/girotron-usb.request", &info) == 0)
        sonda_line(slot, report, "usb.request     : presente%s -- pedido de "
            "arranque USB em curso\n",
            S_ISFIFO(info.st_mode) ? " (FIFO)" : "");
    else
        sonda_line(slot, report, "usb.request     : ausente -- o rc ja o "
            "consumiu ou nunca foi criado\n");
    /* Contadores do servidor de URBs do usbd, escritos em ficheiro para nao
     * competir com a captura serial. Dizem se os URBs dos drivers chegam ao
     * HCD e onde sao rejeitados (ENODEV = dispositivo nao ligado ao driver;
     * unreg = endpoint nao registado). */
    {
        FILE *urbstats = fopen("/var/run/girotron-urbstats", "r");
        char urb_line[128];

        if (urbstats != NULL) {
            if (fgets(urb_line, sizeof(urb_line), urbstats) != NULL) {
                urb_line[strcspn(urb_line, "\r\n")] = '\0';
                sonda_line(slot, report, "urb stats (usbd): %s\n",
                    urb_line);
            } else {
                sonda_line(slot, report,
                    "urb stats (usbd): ficheiro vazio\n");
            }
            fclose(urbstats);
        } else {
            sonda_line(slot, report, "urb stats (usbd): ausente -- o servico "
                "de URBs do usbd nao chegou a arrancar (quando o usbd arranca, "
                "o ficheiro existe sempre, com submits=0 se nenhum driver "
                "submeteu nada)\n");
        }
    }
    {
        static const char *const extra_stats[] = {
            "/var/run/girotron-urbclient",
            "/var/run/girotron-dispatcher",
        };
        static const char *const extra_labels[] = {
            "urb client (usbd)",
            "dispatcher (usbd)",
        };
        int extra;

        for (extra = 0; extra < 2; extra++) {
            FILE *f = fopen(extra_stats[extra], "r");
            char extra_line[128];

            if (f != NULL) {
                if (fgets(extra_line, sizeof(extra_line), f) != NULL) {
                    extra_line[strcspn(extra_line, "\r\n")] = '\0';
                    sonda_line(slot, report, "%s: %s\n",
                        extra_labels[extra], extra_line);
                } else {
                    sonda_line(slot, report, "%s: vazio\n",
                        extra_labels[extra]);
                }
                fclose(f);
            } else {
                sonda_line(slot, report, "%s: ausente\n",
                    extra_labels[extra]);
            }
        }
    }
    sonda_timeline(slot, report);

    sonda_line(slot, report, "\nSERVICOS (leitura ao vivo)\n");
    sonda_read_services(slot, report, &services);

    sonda_markers(slot, report);
    sonda_net(slot, report);
    sonda_fat_verdict(slot, report);
    sonda_processes(slot, report);
    sonda_terminal(slot, report);

    sonda_devices(slot, report, &nodes);

    sonda_line(slot, report, "\nMONTAGEM (somente leitura; todos os nos "
        "presentes)\n");
    if (nodes.count == 0) {
        sonda_line(slot, report, "  nenhum no de bloco em /dev: nada a "
            "montar\n");
    } else {
        for (i = 0; i < nodes.count && i < SONDA_MOUNT_LIMIT; i++)
            sonda_mount_probe(slot, report, nodes.paths[i], &probe);
        if (nodes.count > SONDA_MOUNT_LIMIT)
            sonda_line(slot, report, "  (%d nos ficaram por sondar: tecto "
                "%d)\n", nodes.count - SONDA_MOUNT_LIMIT, SONDA_MOUNT_LIMIT);
    }

    sonda_line(slot, report, "\nESCRITA (prova que nao altera o volume)\n");
    if (nodes.count == 0) {
        sonda_line(slot, report, "  sem volumes de bloco para testar\n");
    } else {
        int probed = 0;

        while (probed < SONDA_WRITE_LIMIT && probed < nodes.count) {
            sonda_write_probe(slot, report, nodes.paths[probed], &probe);
            probed++;
        }
        if (nodes.count > SONDA_WRITE_LIMIT)
            sonda_line(slot, report, "  (%d nos ficaram por testar: tecto "
                "%d)\n", nodes.count - SONDA_WRITE_LIMIT, SONDA_WRITE_LIMIT);
    }

    sonda_timeout_residues(slot, report);

    sonda_verdict(slot, report, &services, &nodes, &probe);

    sonda_traces(slot, report);

    sonda_line(slot, report, "\nREGISTOS DO PAINEL DISK (copia do ecra; pode "
        "estar ~1 s mais antiga que a leitura ao vivo de cima)\n");
    refresh_storage_diagnostics();
    sonda_store_quiet(slot, report, storage_log, storage_log_length);
    sonda_line(slot, report, "\nFIM DA SONDA (1a amostra)\n");
}

/*
 * Segunda amostra do relatorio, escrita pelo processo da sonda 12 s depois da
 * primeira: o que ela mostra e a TRANSICAO do arranque (por exemplo
 * "pci: iniciando" a caminho de "pci: ativo"). O ficheiro do clipboard e o
 * mesmo, aberto em "a" por quem chama.
 *
 * Nao faz probes de dispositivo de proposito (so le ficheiros de /var/run, que
 * estao em RAM): os probes de dispositivo ficam na 1a amostra, ja dentro do
 * processo filho da sonda, onde podem demorar sem congelar a interface.
 */
static void sonda_write_resample(int slot, FILE *report, time_t now)
{
    sonda_services_t services;

    sonda_line(slot, report,
        "\n===== SEGUNDA AMOSTRA (+%d s) %s", SONDA_RESAMPLE_SECONDS,
        now != (time_t)-1 ? ctime(&now) : "(hora indisponivel)\n");
    sonda_line(slot, report, "primeira amostra: %s\n",
        sonda_first_stamp[0] != '\0' ? sonda_first_stamp : "(sem registo)");
    sonda_line(slot, report, "\nESTADOS AGORA (comparar com a 1a amostra)\n");
    sonda_read_services(slot, report, &services);
    sonda_timeline(slot, report);
    sonda_processes(slot, report);
    sonda_timeout_residues(slot, report);
    /*
     * Os registos dos controladores e do PCI so existem depois de o arranque
     * chegar la: na 1a amostra (aos poucos segundos) ainda estao vazios. Sem os
     * repetir aqui, um sonda.txt com "usbd vivo e sem dispositivos" nao diz
     * quais os HCDs tentados nem se o PCI entregou o controlador -- foi o que
     * faltou no relatorio do HP EliteDesk 705 G1 (24-11-2026).
     */
    sonda_dump_file(slot, report, "CONTROLADORES USB (girotron-hdc.log)",
        "/var/run/girotron-hdc.log", SONDA_TRACE_TAIL_BYTES);
    sonda_dump_file(slot, report, "SERVIDOR PCI (girotron-pci-init.log)",
        "/var/run/girotron-pci-init.log", SONDA_TRACE_TAIL_BYTES);
    sonda_dump_file(slot, report, "ERROS DO RC (rc-errors.log)",
        "/var/run/girotron-rc-errors.log", SONDA_TRACE_TAIL_BYTES);
    sonda_dump_file(slot, report, "FIM DO REGISTO DE ARRANQUE",
        "/var/run/girotron-boot.log", SONDA_TRACE_TAIL_BYTES);
    sonda_line(slot, report, "\nFIM DA SONDA (2a amostra)\n");
}

/*
 * Relatorio completo (1a amostra + 2a amostra) dentro do processo filho da
 * sonda. E aqui que ficam os open()/DIOCFLUSH/montagens que demoram: o processo
 * pai nunca espera por isto, so recolhe o ficheiro no fim.
 */
static int sonda_run_report(int slot, int with_resample)
{
    FILE *report;
    time_t now = time(NULL);

    report = fopen(CONSOLE_CLIPBOARD_PATH, "w");
    if (report == NULL)
        return -1;
    sonda_report_length = 0;
    sonda_report[0] = '\0';
    sonda_write_first_sample(slot, report, now);
    fflush(report);
    if (fclose(report) != 0)
        return -1;
    if (!with_resample)
        return 0;
    /* A 2a amostra le a TRANSICAO do arranque: espera aqui, no filho. */
    sleep(SONDA_RESAMPLE_SECONDS);
    report = fopen(CONSOLE_CLIPBOARD_PATH, "a");
    if (report == NULL)
        return -1;
    sonda_write_resample(slot, report, time(NULL));
    fflush(report);
    return fclose(report) == 0 ? 0 : -1;
}

/*
 * Passa o relatorio do ficheiro para a janela do console. Corre no processo pai
 * quando o filho da sonda termina: le um ficheiro de /var/run (memoria) e por
 * isso nao bloqueia o ciclo.
 */
static void sonda_publish_report(int slot)
{
    char buffer[1024];
    FILE *report;
    size_t bytes;
    unsigned long total = 0;

    report = fopen(CONSOLE_CLIPBOARD_PATH, "r");
    if (report == NULL) {
        snprintf(windows[slot].result, sizeof(windows[slot].result),
            "Sonda pronta mas o relatorio %s nao abre (errno %d: %s).",
            CONSOLE_CLIPBOARD_PATH, errno, strerror(errno));
        return;
    }
    console_text_append_text(slot, "\n[sonda] relatorio concluido:\n");
    sonda_report_length = 0;
    sonda_report[0] = '\0';
    while ((bytes = fread(buffer, 1, sizeof(buffer), report)) > 0) {
        sonda_store_full(slot, NULL, buffer, bytes, 1);
        total += (unsigned long)bytes;
    }
    fclose(report);
    snprintf(windows[slot].result, sizeof(windows[slot].result),
        "Sonda pronta (%lu bytes) em " CONSOLE_CLIPBOARD_PATH
        "; F11 escreve %s.", total, SONDA_CLIPBOARD_NAME);
    /* A conclusao da sonda vai para a caixa MSX (modal com OK). */
    msx_box("Sonda GiroTron", windows[slot].result);
}

/*
 * O comando `sonda`: cria o processo que faz as probes e volta logo ao ciclo da
 * interface. Uma sonda de cada vez: duas escreveriam o mesmo ficheiro.
 */
static int console_probe(struct app_window *window, int slot)
{
    pid_t child;

    if (sonda_child_pid > 0) {
        snprintf(window->result, sizeof(window->result),
            "Sonda ja a correr em segundo plano (pid %d); aguarde o fim.",
            (int)sonda_child_pid);
        return 0;
    }
    console_text_append_text(slot,
        "\n$ sonda (segundo plano; a interface nao espera)\n");
    child = fork();
    if (child < 0) {
        snprintf(window->result, sizeof(window->result),
            "Sonda: nao foi possivel criar o processo (errno %d: %s).",
            errno, strerror(errno));
        return -1;
    }
    if (child == 0) {
        /*
         * Filho: o unico processo que faz open()/DIOCFLUSH/montagens. _exit()
         * de proposito -- exit() esvaziaria para o terminal (e para o registo)
         * os buffers de stdio herdados do pai, repetindo linhas.
         */
        (void)sonda_run_report(slot, 1);
        _exit(0);
    }
    sonda_child_pid = child;
    sonda_child_slot = slot;
    snprintf(window->result, sizeof(window->result),
        "Sonda a correr em segundo plano (pid %d): 1a amostra agora, 2a em "
        "%d s; o relatorio fica em " CONSOLE_CLIPBOARD_PATH ".",
        (int)child, SONDA_RESAMPLE_SECONDS);
    return 0;
}

/* Gancho do ciclo principal: 1 quando recolheu o filho da sonda (para
 * redesenhar). Nunca bloqueia: WNOHANG enquanto o filho corre. */
static int sonda_child_poll(void)
{
    int status;
    pid_t done;
    int slot = sonda_child_slot;

    if (sonda_child_pid <= 0)
        return 0;
    done = waitpid(sonda_child_pid, &status, WNOHANG);
    if (done != sonda_child_pid)
        return 0;
    sonda_child_pid = -1;
    sonda_child_slot = -1;
    if (slot < 0 || slot >= MAX_WINDOWS || !windows[slot].open ||
        windows[slot].app != APP_TERMINAL)
        return 0;
    sonda_publish_report(slot);
    return 1;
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

    if (event->code == INPUT_KEY_TAB) {
        /* TAB percorre os botoes do console (EXECUTAR/LIMPAR/COPIAR/SONDA). */
        window->console_button_focus =
            (window->console_button_focus + 1) % CONSOLE_BUTTON_COUNT;
        dirty = 1;
        return;
    }
    if (event->code == INPUT_KEY_ENTER) {
        if (window->console_input_length == 0)
            console_button_activate(window, slot);
        else
            console_run(window, slot);
        dirty = 1;
        return;
    }
    if (event->code == INPUT_KEY_BACKSPACE) {
        if (window->console_input_length > 0) {
            window->console_input_length--;
            window->console_input[window->console_input_length] = '\0';
        }
        dirty = 1;
        return;
    }
    ch = key_to_char(event->code);
    if (ch != '\0' && window->console_input_length < CONSOLE_INPUT_MAX) {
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
        "Console: `sonda` + ENTER varre o arranque; TAB escolhe botao; "
        "ALT+TAB janelas; COPIAR -> /var/run", rgb(37, 99, 235), 1,
        CONSOLE_LINE_HEIGHT, 2);
    if (length == 0) {
        int hint_y = rows_y;

        hint_y = draw_text_paragraph(x, hint_y, limit_x,
            "Escreva um comando e prima ENTER. Comandos uteis:",
            rgb(100, 116, 139), 1, CONSOLE_LINE_HEIGHT, 0);
        hint_y = draw_text_paragraph(x, hint_y, limit_x,
            "sonda  (no de /dev, servicos e registos; vai para o clipboard)",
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
        char input_line[CONSOLE_INPUT_MAX + 8];

        snprintf(input_line, sizeof(input_line), ">%s%s",
            window->console_input, window->console_running ? " ..." : "");
        (void)draw_text_paragraph(x, input_y, limit_x, input_line,
            rgb(30, 41, 59), 1, CONSOLE_LINE_HEIGHT, 0);
        if (window->console_scroll > 0)
            draw_text_raw(x, input_y + CONSOLE_LINE_HEIGHT + 2,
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
    draw_text(x + 18, y + 14, "REINICIAR O SISTEMA?", rgb(15, 23, 42), 2);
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

    if (shown < 0)
        shown = 0;
    if (shown > DOCK_VISIBLE_LETTERS)
        shown = DOCK_VISIBLE_LETTERS;
    dock_geometry(&dock_x, &dock_y, &dock_width);

    fill_rect(0, 0, (int)screen_width, (int)screen_height,
        rgb(219, 234, 254));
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
        if (mode_width + 20 < (int)screen_width)
            draw_text((int)screen_width - mode_width - 14, 10, mode_text,
                rgb(203, 213, 225), 1);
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
                    access("/var/run/girotron-usbd.started", F_OK) == 0 ?
                    rgb(250, 204, 21) : rgb(148, 163, 184), 1);
                draw_text(box_x - 76, 10, "NET",
                    access("/var/run/girotron-inet.started", F_OK) == 0 ?
                    rgb(250, 204, 21) : rgb(148, 163, 184), 1);
            }
        }
    }

    for (i = 0; i < z_count; i++)
        draw_window(z_order[i]);

    fill_round_rect(8, status_y, (int)screen_width - 16, 36, PANEL_RADIUS,
        rgb(255, 255, 255));
    if (mouse_fd >= 0) {
        snprintf(input_status_line, sizeof(input_status_line),
            "K PCKBD:%llu USB_HID:%llu OTHER:%llu | "
            "M PCKBD:%llu USB_HID:%llu OTHER:%llu",
            pckbd_keyboard_event_count, usb_hid_keyboard_event_count,
            other_keyboard_event_count, pckbd_mouse_event_count,
            usb_hid_mouse_event_count, other_mouse_event_count);
    } else if (mouse_open_error != 0) {
        snprintf(input_status_line, sizeof(input_status_line),
            "K PCKBD:%llu USB_HID:%llu OTHER:%llu | "
            "M PCKBD:%llu USB_HID:%llu OTHER:%llu ERR:%d",
            pckbd_keyboard_event_count, usb_hid_keyboard_event_count,
            other_keyboard_event_count, pckbd_mouse_event_count,
            usb_hid_mouse_event_count, other_mouse_event_count,
            mouse_open_error);
    } else {
        snprintf(input_status_line, sizeof(input_status_line),
            "K PCKBD:%llu USB_HID:%llu OTHER:%llu | "
            "M PCKBD:%llu USB_HID:%llu OTHER:%llu WAITING",
            pckbd_keyboard_event_count, usb_hid_keyboard_event_count,
            other_keyboard_event_count, pckbd_mouse_event_count,
            usb_hid_mouse_event_count, other_mouse_event_count);
    }
    draw_text(14, status_y + 4, input_status_line, rgb(15, 23, 42), 1);
    snprintf(service_status_line, sizeof(service_status_line), "%s",
        product_status);
    draw_text(14, status_y + 20, service_status_line, rgb(15, 23, 42), 1);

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
    draw_restart_modal();
    draw_drivers_modal();
    draw_netcfg_modal();
    /* A caixa MSX fica sempre por cima das janelas: e modal. */
    draw_msx_box();
    /*
     * O CURSOR E O ULTIMO (2026-12-02). E a unica coisa que tem de estar sempre
     * por cima de tudo -- janelas, baloes e qualquer modal. Desenhado antes dos
     * modais, eles passavam-lhe por cima e o rato "desaparecia" enquanto havia
     * uma caixa aberta.
     */
    draw_cursor();
}

static int flush_framebuffer(void)
{
    size_t written = 0;
    uint32_t row;

    for (row = 0; row < screen_height; row++) {
        const uint32_t *source = (const uint32_t *)
            ((const uint8_t *)pixels + (size_t)row * stride);
        uint8_t *destination = framebuffer_output +
            (size_t)row * framebuffer_line_length;
        uint32_t column;

        if (framebuffer_bits_per_pixel == 32) {
            memcpy(destination, source,
                (size_t)screen_width * sizeof(*source));
        } else {
            uint16_t *rgb565 = (uint16_t *)destination;
            for (column = 0; column < screen_width; column++) {
                uint32_t color = source[column];
                rgb565[column] = (uint16_t)(
                    (((color >> 19) & 0x1f) << 11) |
                    (((color >> 10) & 0x3f) << 5) |
                    ((color >> 3) & 0x1f));
            }
        }
    }

    if (lseek(framebuffer_fd, 0, SEEK_SET) < 0)
        return -1;
    while (written < framebuffer_bytes) {
        ssize_t result = write(framebuffer_fd,
            framebuffer_output + written, framebuffer_bytes - written);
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

/* Etapa do painel de arranque ja pintada (1..4): da a percentagem escrita no
 * ecra. Fica fora de qualquer dependencia de ficheiros, para a primeira
 * pintura nao poder falhar por causa de stdio. */
static int boot_panel_stage;

/*
 * Painel de arranque do desktop -- o "texto que aponta a carga".
 *
 * O modo VBE e posto aqui, dentro do desktop (wait_for_desktop_devices() ->
 * open_framebuffer()), portanto a partir desse instante o carregador e o rc
 * ja nao podem mostrar nada: com o menu VBE o rc nao escreve no ecra e o ecra
 * ficava preto desde o fim dos modulos ate ao primeiro frame.
 *
 * Cada etapa e pintada E lavada (flush_framebuffer()) antes da seguinte, pelo
 * que o ecra diz sempre em que passo vai o arranque e, se alguma coisa falhar,
 * diz tambem onde parou. O ultimo painel e substituido pelo primeiro frame da
 * interface -- e esse o sinal de que o VBE entrou mesmo em accao.
 */
static void desktop_panel_log(int x, int y, int columns, int max_lines)
{
    char text[2048];
    const char *lines[64];
    int line_count = 0;
    int shown;
    int index;
    int fd;
    ssize_t got;
    size_t cursor;

    fd = open("/var/run/girotron-boot.log", O_RDONLY | O_NONBLOCK);
    if (fd < 0)
        return;
    got = read(fd, text, sizeof(text) - 1);
    close(fd);
    if (got <= 0)
        return;
    text[got] = '\0';
    lines[line_count++] = text;
    for (cursor = 0; cursor < (size_t)got && line_count < 64; cursor++) {
        if (text[cursor] == '\n') {
            text[cursor] = '\0';
            if (cursor + 1 < (size_t)got)
                lines[line_count++] = text + cursor + 1;
        }
    }
    shown = line_count < max_lines ? line_count : max_lines;
    for (index = line_count - shown; index < line_count; index++) {
        char row[200];
        const char *source = lines[index];
        int length = (int)strlen(source);

        if (length > columns)
            length = columns;
        if (length >= (int)sizeof(row))
            length = (int)sizeof(row) - 1;
        if (length > 0)
            memcpy(row, source, (size_t)length);
        row[length] = '\0';
        draw_text(x, y + (index - (line_count - shown)) * 12, row,
            rgb(203, 213, 225), 1);
    }
}

static void desktop_boot_panel(const char *stage, const char *detail)
{
    char progress[80];
    int columns;

    if (pixels == NULL || framebuffer_fd < 0)
        return;
    if (boot_panel_stage < 4)
        boot_panel_stage++;
    columns = ((int)screen_width - 28) / 6;
    if (columns < 20)
        columns = 20;
    fill_rect(0, 0, (int)screen_width, (int)screen_height, rgb(8, 11, 24));
    fill_rect(0, 0, (int)screen_width, 30, rgb(15, 23, 42));
    draw_text(14, 10, "GIROTRON - CARREGAMENTO", rgb(226, 232, 240), 1);
    draw_text(14, 44, stage, rgb(147, 197, 253), 1);
    draw_text(14, 62, detail, rgb(203, 213, 225), 1);
    /* Progresso escrito no ecra: e o substituto do antigo marca de agua do
     * sistema de base -- diz, em percentagem, quanto do arranque ja esta
     * feito e quanta memoria ja foi entregue ao desktop. */
    snprintf(progress, sizeof(progress),
        "arranque: %d%%  memoria: ramroot entregue  modulos: 6/6",
        boot_panel_stage * 25);
    draw_text(14, 78, progress, rgb(134, 239, 172), 1);
    draw_text(14, 96, "registo do arranque (modulos e servicos):",
        rgb(148, 163, 184), 1);
    desktop_panel_log(14, 114, columns, 21);
    draw_text(14, (int)screen_height - 24,
        "este texto desaparece quando o primeiro frame da interface aparecer",
        rgb(148, 163, 184), 1);
    (void)flush_framebuffer();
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
        keyboard_open_error = 0;
        return 0;
    }
    keyboard_open_error = 0;
    fprintf(stderr, "GiroTron Desktop: /dev/kbdmux aberto (fd %d; "
        "stdin_tty=%s)\n", keyboard_fd,
        isatty(STDIN_FILENO) ? "sim" : "nao");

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
        mouse_open_error = 0;
        return 0;
    }
    mouse_open_error = 0;
    fprintf(stderr, "GiroTron Desktop: /dev/mousemux aberto (fd %d)\n",
        mouse_fd);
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
 * falha sem dizer por que. */
static void usb_disk_presence(char *value, size_t capacity)
{
    struct dirent *entry;
    struct stat status;
    DIR *directory;
    char path[64];
    size_t used = 0;
    size_t length;

    if (capacity == 0)
        return;
    snprintf(value, capacity, "ausente");
    directory = opendir("/dev");
    if (directory == NULL)
        return;
    value[0] = '\0';
    while ((entry = readdir(directory)) != NULL) {
        if (strncmp(entry->d_name, "usb_disk", 8) != 0 ||
            !isdigit((unsigned char)entry->d_name[8]))
            continue;
        snprintf(path, sizeof(path), "/dev/%s", entry->d_name);
        if (stat(path, &status) != 0 || !S_ISBLK(status.st_mode))
            continue;
        length = strlen(entry->d_name);
        if (used + length + (used != 0 ? 1 : 0) >= capacity - 1)
            break;
        if (used != 0)
            value[used++] = ',';
        memcpy(value + used, entry->d_name, length + 1);
        used += length;
    }
    closedir(directory);
    if (used == 0)
        snprintf(value, capacity, "ausente");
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
    } else if (strncmp(status, "procurando", 10) == 0) {
        /* O rc usa este verbo na fase em que ainda procura o pendrive
         * ("procurando pendrive com particao HDC 0xDA"). Sem esta linha o texto
         * cru caia no `else` e era cortado pelo buffer de quem chama. */
        snprintf(compact, capacity, "procurando");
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
static int wait_for_desktop_devices(void)
{
    int attempt;
    int last_error = ENXIO;

    for (attempt = 0; attempt < 300; attempt++) {
        if (open_framebuffer() != 0) {
            last_error = errno;
            close_framebuffer();
            if (attempt % 10 == 0) {
                fprintf(stderr, "GiroTron Desktop: aguardando "
                    "framebuffer (tentativa %d/300, errno %d: %s)\n",
                    attempt + 1, last_error, strerror(last_error));
                desktop_boot_log("aguardando framebuffer: tentativa "
                    "%d/300, errno %d: %s", attempt + 1, last_error,
                    strerror(last_error));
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
     * 0) Caixa MSX aberta: o botao OK tem prioridade e fecha-a. Fora do OK o
     *    clique NAO e engolido (2026-12-02): o rato tem de continuar a
     *    funcionar com a caixa aberta -- arrastar janelas, marcar ficheiros,
     *    usar o dock. A caixa fica por cima no desenho e fecha no OK, no ENTER
     *    ou no ESC; o rato nao fica preso por ela.
     */
    if (msx_active) {
        int ok_x;
        int ok_y;

        msx_ok_box(&ok_x, &ok_y);
        if (cursor_x >= ok_x && cursor_x < ok_x + MSX_OK_WIDTH &&
            cursor_y >= ok_y && cursor_y < ok_y + MSX_OK_HEIGHT) {
            msx_close();
            return;
        }
    }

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

    /* 2) Icone "֍" da barra superior: modal que reinicia ou desliga. */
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
static int desktop_reboot(int how)
{
    int result;

    errno = 0;
    result = reboot(how, "");
    if (result != 0) {
        int error = errno != 0 ? errno : EIO;

        fprintf(stderr, "GiroTron Desktop: reboot(%d) falhou: %s\n", how,
            strerror(error));
        desktop_boot_log("reboot(%d) falhou: %s", how, strerror(error));
        return -1;
    }
    return 0;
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
            restart_modal_active = 0;
            dirty = 1;
            return;
        }
        if (event->code == INPUT_KEY_TAB) {
            restart_focus = 1 - restart_focus;
            dirty = 1;
            return;
        }
        if (event->code == INPUT_KEY_ENTER) {
            int how = restart_focus == 0 ? RB_AUTOBOOT : RB_POWERDOWN;

            restart_modal_active = 0;
            dirty = 1;
            desktop_boot_log("CTRL+ALT+DEL: %s pedido",
                how == RB_AUTOBOOT ? "reinicio" : "power off");
            (void)desktop_reboot(how);
            return;
        }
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
            /* TAB pertence ao explorador: nao desfoca a janela. */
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
            if (event->code == INPUT_GD_X)
                cursor_x += event->value;
            else if (event->code == INPUT_GD_Y)
                cursor_y -= event->value;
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
    if (count > 0)
        report_input_sources();
}

/*
 * Limite de desenho (2026-11-27): com o rato a gerar eventos em continuacao
 * (~100 Hz num rato PS/2) o ciclo redesenhava o ecra inteiro a cada lote de
 * eventos -- cada frame sao ~3 MB escritos em /dev/fb0 -- e o desktop parecia
 * congelar. Aqui o desenho e adiado enquanto houver entrada pendente, mas
 * nunca mais de 4 vezes seguidas, para o cursor continuar a andar.
 */
static int
frame_deferred(void)
{
    static int deferred;
    fd_set pending_set;
    struct timeval no_wait;
    int pending;
    int nfds;

    if (keyboard_fd < 0)
        return 0;
    nfds = keyboard_fd + 1;
    FD_ZERO(&pending_set);
    FD_SET(keyboard_fd, &pending_set);
    if (mouse_fd >= 0) {
        FD_SET(mouse_fd, &pending_set);
        if (mouse_fd + 1 > nfds)
            nfds = mouse_fd + 1;
    }
    no_wait.tv_sec = 0;
    no_wait.tv_usec = 0;
    pending = select(nfds, &pending_set, NULL, NULL, &no_wait) > 0;
    if (pending && deferred < 4) {
        deferred++;
        return 1;
    }
    deferred = 0;
    return 0;
}

static int open_framebuffer(void)
{
    struct fb_var_screeninfo variable;
    struct fb_fix_screeninfo fixed;
    uint64_t required, pixel_storage, row_bytes;

    framebuffer_fd = open("/dev/fb0", O_RDWR);
    if (framebuffer_fd < 0)
        return -1;
    if (ioctl(framebuffer_fd, FBIOGET_VSCREENINFO, &variable) < 0 ||
        ioctl(framebuffer_fd, FBIOGET_FSCREENINFO, &fixed) < 0)
        goto fail;
    if (variable.xres == 0 || variable.yres == 0 ||
        variable.xres > 8192 || variable.yres > 8192 ||
        (variable.bits_per_pixel != 16 &&
         variable.bits_per_pixel != 32)) {
        errno = EINVAL;
        goto fail;
    }
    if (variable.bits_per_pixel == 32) {
        if (variable.red.offset != 16 || variable.green.offset != 8 ||
            variable.blue.offset != 0 || variable.red.length != 8 ||
            variable.green.length != 8 || variable.blue.length != 8) {
            errno = EINVAL;
            goto fail;
        }
    } else if (variable.red.offset != 11 || variable.green.offset != 5 ||
        variable.blue.offset != 0 || variable.red.length != 5 ||
        variable.green.length != 6 || variable.blue.length != 5) {
        errno = EINVAL;
        goto fail;
    }
    row_bytes = (uint64_t)variable.xres *
        (variable.bits_per_pixel / 8U);
    if (fixed.line_length < row_bytes ||
        fixed.line_length % (variable.bits_per_pixel / 8U) != 0) {
        errno = EINVAL;
        goto fail;
    }
    required = (uint64_t)fixed.line_length * variable.yres;
    pixel_storage = (uint64_t)variable.xres * variable.yres *
        sizeof(*pixels);
    if (required == 0 || required > 64ULL * 1024 * 1024 ||
        pixel_storage == 0 || pixel_storage > 64ULL * 1024 * 1024) {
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
    if (pixels == NULL || framebuffer_output == NULL)
        goto fail;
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
    if (access("/var/run/girotron-net.lock", F_OK) == 0)
        return;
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

int girotron_desktop(void)
{
    int running = 1;
    int ready_notified = 0;
    int desktop_frames = 0;
    int keyboard_event_reported = 0;
    int keyboard_idle_reported = 0;
    long keyboard_idle_last_report = 0;
    char input_status[64];
    char pckbd_status[64];
    time_t desktop_start_time;

    if (wait_for_desktop_devices() != 0)
        goto fail;
    desktop_start_time = time(NULL);
    read_status_component("/var/run/girotron-input.status",
        input_status, sizeof(input_status));
    read_status_component("/var/run/girotron-pckbd.status",
        pckbd_status, sizeof(pckbd_status));
    fprintf(stderr, "GiroTron Desktop: input=%s; pckbd=%s\n",
        input_status[0] != '\0' ? input_status : "desconhecido",
        pckbd_status[0] != '\0' ? pckbd_status : "desconhecido");
    /* Painel 1/4: e aqui que o VBE entra em accao (o /dev/fb0 respondeu), pelo
     * que a partir deste instante este painel e a unica informacao do arranque
     * que o operador tem -- e por isso que ele existe. */
    desktop_boot_panel("1/4 framebuffer e memoria: /dev/fb0 respondeu; a ramroot do carregador ja esta montada",
        "modulos do carregador: mod01_ds mod02_rs mod03_pm mod04_sched mod05_vfs mod06_memory");
    /* A faixa de letras e montada antes de abrir a primeira janela (que conta
     * como uso), mas o ficheiro de uso so e lido DEPOIS do primeiro frame
     * estar no ecra: a primeira pintura nao pode depender de stdio. */
    dock_rebuild_letters();
    desktop_boot_panel("2/4 dock: faixa de letras montada",
        "ordem por uso e submenu prontos");
    open_window(APP_HOME);
    desktop_boot_panel("3/4 janela inicial aberta",
        "a desenhar a interface completa");

    /*
     * ORDEM DE ARRANQUE (2026-11-29): primeiro o frame, depois a entrada.
     *
     * O modo VBE e posto em wait_for_desktop_devices()/open_framebuffer().
     * Entre esse instante e a primeira pintura so pode haver contas e
     * desenho: um open() lento -- ou preso a espera do servidor de entrada
     * enquanto o usbd toma as portas ao BIOS -- deixava o ecra preto sem
     * interface, e era o que obrigava a teclar para a interface aparecer.
     * Agora o primeiro frame sai sempre, com ou sem teclado/rato. A entrada
     * e aberta logo depois, continua a ser best esforco e volta a ser
     * tentada no ciclo (try_reopen_input_devices()).
     */
    desktop_boot_panel("4/4 a pintar o primeiro frame da interface",
        "a partir daqui o texto do arranque sai do ecra");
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
     * REDE (2026-12-02): o inet arranca UMA vez, depois do primeiro frame, se
     * o interruptor /etc/girotron-net-enable existir. Era o que o rc prometia
     * ("quem a arranca e o desktop") e o que faltava para o `ping` funcionar
     * sem o operador ter de abrir o modal de drivers. Continua a ser um filho
     * (net_activate faz fork) e so corre se ainda nao houver estado nem lock.
     */
    if (access("/etc/girotron-net-enable", F_OK) == 0 &&
            access("/var/run/girotron-net.status", F_OK) != 0 &&
            access("/var/run/girotron-net.lock", F_OK) != 0) {
        desktop_boot_log("rede: arranque automatico pedido (netinit)");
        net_activate();
    }
    /* So agora a contagem de uso gravada: a interface ja esta no ecra. */
    dock_usage_load();
    dirty = 1;
    /* Interface no ecra: abre-se a entrada, que pode esperar pelo servidor. */
    (void)open_input_devices();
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

        if (refresh_product_status())
            dirty = 1;
        /* A contagem de uso do dock e gravada fora do caminho do desenho e
         * so quando muda (pequeno ficheiro em /var/run). */
        if (dock_use_dirty && dock_usage_loaded)
            dock_usage_save();
        if (refresh_storage_diagnostics())
            dirty = 1;
        /* Os dois relogios do ciclo: o da barra de tarefas (texto muda a cada
         * segundo) e a recolha do filho da sonda -- este nunca bloqueia (a
         * sonda faz os probes no filho justamente para isto). */
        if (taskbar_clock_tick())
            dirty = 1;
        if (sonda_child_poll())
            dirty = 1;
        poll_usb_detection();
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
        if (console_poll())
            dirty = 1;
        eolite_job_poll();
        if (msg_tick())
            dirty = 1;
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
        if (dirty && !frame_deferred()) {
            draw_desktop();
            if (flush_framebuffer() != 0) {
                desktop_boot_log("erro ao escrever o frame %d: %s",
                    desktop_frames + 1, strerror(errno));
                fprintf(stderr, "GiroTron Desktop: erro ao desenhar: %s\n",
                    strerror(errno));
                break;
            }
            desktop_frames++;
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
        if ((keyboard_fd < 0 || mouse_fd < 0) &&
                (time(NULL) - input_retry_last) >= 5) {
            input_retry_last = time(NULL);
            try_reopen_input_devices();
        }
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
            (void)select(0, NULL, NULL, NULL, &timeout);
            /* Esta iteracao esperou 50 ms de relogio real: e um tick do
             * relogio de recurso do modal de reinicio. */
            restart_tick_pending = 1;
            continue;
        }
        ready = select(max_fd + 1, &read_set, NULL, NULL, &timeout);
        if (ready < 0) {
            if (errno == EINTR)
                continue;
            fprintf(stderr, "GiroTron Desktop: erro aguardando entrada: "
                "%s\n", strerror(errno));
            break;
        }
        if (ready == 0) {
            /* O select expirou: passaram 50 ms de relogio real. */
            restart_tick_pending = 1;
            continue;
        }
        if (keyboard_fd >= 0 && FD_ISSET(keyboard_fd, &read_set)) {
            ssize_t bytes = read(keyboard_fd, events, sizeof(events));
            if (bytes > 0) {
                size_t i;
                size_t count = (size_t)bytes / sizeof(events[0]);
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
                    report_input_sources();
                    dirty = 1;
                }
            } else if (bytes < 0 && errno != EAGAIN && errno != EINTR) {
                fprintf(stderr, "GiroTron Desktop: erro lendo teclado: %s\n",
                    strerror(errno));
                break;
            }
        }
        if (mouse_fd >= 0 && FD_ISSET(mouse_fd, &read_set)) {
            ssize_t bytes = read(mouse_fd, events, sizeof(events));
            if (bytes > 0)
                process_mouse_events(events,
                    (size_t)bytes / sizeof(events[0]));
            else if (bytes < 0 && errno != EAGAIN && errno != EINTR) {
                int error = errno;
                fprintf(stderr,
                    "GiroTron Desktop: erro lendo mouse (errno %d: %s); "
                    "seguindo somente com teclado\n",
                    error, strerror(error));
                close(mouse_fd);
                mouse_fd = -1;
                mouse_open_error = error;
                dirty = 1;
            }
        }
        /*
         * PRINCIPIO DA INTERFACE: a perda da entrada nunca fecha o
         * desktop (antes um input_failed punha running=0 e a interface
         * desaparecia com o ecra ainda desenhado). Fica no registo e o
         * ciclo trata de reabrir a entrada.
         */
        if (input_failed) {
            if ((time(NULL) - input_retry_last) >= 5) {
                input_retry_last = time(NULL);
                desktop_boot_log("entrada degradada: o desktop "
                    "continua; a reabrir teclado=%s rato=%s",
                    keyboard_fd >= 0 ? "ok" : "ausente",
                    mouse_fd >= 0 ? "ok" : "ausente");
                try_reopen_input_devices();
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

    close_input_devices();
    close_framebuffer();
    return 0;

fail:
    close_input_devices();
    close_framebuffer();
    return 1;
}
