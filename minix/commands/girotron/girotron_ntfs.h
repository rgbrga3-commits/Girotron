/*
 * girotron_ntfs - NTFS (leitura) para o GiroTron.
 *
 * Objetivo: dar ao explorador de ficheiros (Eolite GiroTron) acesso a volumes
 * NTFS sem depender de um servidor de sistema de ficheiros: a biblioteca fala
 * diretamente com o dispositivo de blocos (ou com um ficheiro-imagem), tal
 * como girotron_fat.c faz para FAT.
 *
 * Compatibilidade: apenas POSIX (pread/lseek) e stdint, pelo que o mesmo codigo
 * corre no MINIX e no host (testes em _tools/Test-Girotron-Ntfs.sh com imagens
 * criadas por mkntfs + ntfscp).
 *
 * Fases implementadas nesta versao (as fases 1-3 do plano):
 *   1. deteccao e geometria (boot sector, bytes/setor, setores/cluster, $MFT);
 *   2. $MFT: fixups, iteracao de atributos, runlists (VCN->LCN);
 *   3. pastas: $INDEX_ROOT (0x90) residente e $INDEX_ALLOCATION (0xA0) com
 *      registos INDX, filtrando nomes DOS 8.3 e ficheiros de sistema;
 *   4. ler ficheiros ($DATA 0x80 residente e non-resident) - util para copiar
 *      para fora, sem qualquer escrita no volume.
 *
 * Regras de seguranca: a leitura nunca escreve no volume. A escrita (fase 6)
 * so existe depois de `gntfs_mount_rw()`, escreve apenas registos do `$MFT`,
 * o `$Bitmap` (e o `$MFT::$BITMAP`), o `$MFTMirr` quando o `$MFT` cresce e o
 * indice do diretorio de destino; atributos com compressao/sparse/cifra sao
 * recusados em vez de adivinhados.
 *
 * Convencoes: 0 = sucesso; < 0 = -errno (EINVAL, ENOTSUP, ENOENT, EIO, ERANGE).
 */
#ifndef GIROTRON_NTFS_H
#define GIROTRON_NTFS_H

#include <stddef.h>
#include <stdint.h>

#define GNTFS_NAME_MAX 256
#define GNTFS_RUN_MAX 64         /* corridas do $MFT que aceitamos mapear */
#define GNTFS_DEPTH_MAX 8        /* profundidade da arvore de indices */
#define GNTFS_CHILD_MAX 64       /* sub-nos INDX em fila por nivel */

/* Atributos NTFS usados nesta versao */
#define GNTFS_ATTR_STANDARD 0x10
#define GNTFS_ATTR_ATTR_LIST 0x20
#define GNTFS_ATTR_FILENAME 0x30
#define GNTFS_ATTR_VOLUME_NAME 0x60
#define GNTFS_ATTR_VOLUME_INFO 0x70
#define GNTFS_ATTR_DATA 0x80
#define GNTFS_ATTR_INDEX_ROOT 0x90
#define GNTFS_ATTR_INDEX_ALLOC 0xA0
#define GNTFS_ATTR_BITMAP 0xB0
#define GNTFS_ATTR_END 0xFFFFFFFFu

/* Bits de atributo que recusamos (nao os sabemos interpretar) */
#define GNTFS_ATTR_FLAG_COMPRESSED 0x0001
#define GNTFS_ATTR_FLAG_ENCRYPTED 0x4000
#define GNTFS_ATTR_FLAG_SPARSE 0x8000

/* Flags do $Filename */
#define GNTFS_FILE_READ_ONLY 0x0001
#define GNTFS_FILE_HIDDEN 0x0002
#define GNTFS_FILE_SYSTEM 0x0004
#define GNTFS_FILE_DIRECTORY 0x10000000

/* Namespaces de nome: 2 = DOS 8.3 (ignorado), 0/1/3 = nome real */
#define GNTFS_NS_DOS 2

#define GNTFS_ROOT_RECORD 5u     /* registo do diretorio raiz */
#define GNTFS_MFT_RECORD 0u      /* registo do proprio $MFT */
#define GNTFS_MFTMIRR_RECORD 1u  /* copia dos primeiros registos do $MFT */
#define GNTFS_VOLUME_RECORD 3u   /* $Volume */
#define GNTFS_BITMAP_RECORD 6u   /* $Bitmap (clusters livres/ocupados) */

/* Namespaces de nome: 1 = so nome longo (o que criamos), 3 = longo + 8.3 */
#define GNTFS_NS_WIN32 1
#define GNTFS_NS_WIN32_DOS 3

/* Cabecalho de registo FILE e de atributo (fase 6) */
#define GNTFS_USA_OFFSET 0x30
#define GNTFS_ATTR_OFFSET 0x38
#define GNTFS_RECORD_FLAG_IN_USE 0x0001
#define GNTFS_RECORD_FLAG_DIRECTORY 0x0002
#define GNTFS_BITMAP_CHUNK 512u  /* bytes de bitmap lidos de cada vez */

#define GNTFS_LCN_SPARSE 0xFFFFFFFFFFFFFFFFull

typedef struct {
    uint64_t vcn;     /* primeiro VCN da corrida */
    uint64_t lcn;     /* LCN inicial (GNTFS_LCN_SPARSE quando e buraco) */
    uint64_t clusters;
} gntfs_run_t;

typedef struct {
    char name[GNTFS_NAME_MAX]; /* nome no volume (UTF-8) */
    uint64_t mft_ref;         /* numero do registo (48 bits) */
    uint64_t size;            /* $DATA real, em bytes */
    uint64_t allocated;       /* tamanho alocado no $Filename */
    uint64_t mtime;           /* FILETIME (100 ns desde 1601) */
    uint64_t atime;
    uint64_t ctime;
    uint32_t file_flags;      /* $Filename.fileFlags */
    uint8_t namespace;        /* 1/3 = nome longo */
    int is_dir;
    int is_system;            /* metaficheiro ($MFT, $Bitmap, ...) */
} gntfs_dirent_t;

typedef struct gntfs {
    int fd;
    int writable;                 /* 1 depois de gntfs_mount_rw() */
    uint32_t bytes_per_sector;
    uint32_t sectors_per_cluster;
    uint32_t cluster_bytes;
    uint64_t total_sectors;
    uint64_t total_clusters;
    uint64_t mft_lcn;
    uint64_t mftmirr_lcn;
    uint32_t record_bytes;
    uint32_t index_bytes;
    uint64_t volume_serial;
    int version_major;
    int version_minor;
    /* corridas do $MFT ($DATA do registo 0) */
    gntfs_run_t mft_runs[GNTFS_RUN_MAX];
    size_t mft_run_count;
    uint64_t mft_clusters;
    uint64_t mft_bytes;
    /* buffers de trabalho */
    uint8_t *record;              /* um registo FILE */
    uint8_t *record_ext;          /* registo de extensao ($ATTRIBUTE_LIST) */
    uint8_t *index;               /* um registo INDX */
    uint64_t reads;
    /* fase 6 (escrita) */
    uint64_t writes;
    uint16_t sequence;            /* numero de sequencia do proximo registo */
    gntfs_run_t bitmap_runs[GNTFS_RUN_MAX];  /* $DATA do $Bitmap (registo 6) */
    size_t bitmap_run_count;
    uint64_t bitmap_clusters;
    uint64_t alloc_hint;          /* primeiro cluster a procurar livre */
    /* diagnostico: porque falhou a ultima operacao (0 = nenhuma) */
    int last_error;
    char reason[112];
} gntfs_t;

struct gntfs_dir_level {
    uint64_t vcns[GNTFS_CHILD_MAX];
    size_t count;
    size_t next;
};

typedef struct {
    gntfs_t *fs;
    uint64_t dir_ref;
    uint8_t *node;                /* no atual (raiz residente ou INDX) */
    uint32_t node_bytes;
    uint32_t node_used;
    uint32_t offset;
    int node_is_index;            /* 1 = veio de $INDEX_ALLOCATION */
    int has_children;
    struct gntfs_dir_level levels[GNTFS_DEPTH_MAX];
    size_t depth;
    gntfs_run_t runs[GNTFS_RUN_MAX];
    size_t run_count;
    int done;
    int error;                   /* ultimo erro ao descer a arvore (0 = ok) */
} gntfs_dir_t;

/* Fase 1: monta o volume (identifica NTFS e a geometria). total_sectors=0
 * quando o chamador nao sabe o tamanho do dispositivo. */
int gntfs_mount(gntfs_t *fs, int fd, uint64_t total_sectors);
void gntfs_unmount(gntfs_t *fs);
const char *gntfs_type_name(const gntfs_t *fs);
int gntfs_volume_info(gntfs_t *fs, char *label, size_t label_capacity,
    uint64_t *total_bytes, uint64_t *used_bytes);

/* Fase 3: pastas. dir_ref = 5 e a raiz; use o mft_ref de uma gntfs_dirent_t
 * para descer. 1 = entrada devolvida, 0 = fim, < 0 = erro. */
int gntfs_dir_open(gntfs_t *fs, uint64_t dir_ref, gntfs_dir_t *dir);
void gntfs_dir_close(gntfs_dir_t *dir);
int gntfs_dir_next(gntfs_dir_t *dir, gntfs_dirent_t *entry);
int gntfs_dir_find(gntfs_t *fs, uint64_t dir_ref, const char *name,
    gntfs_dirent_t *entry);
int gntfs_dir_count(gntfs_t *fs, uint64_t dir_ref, uint32_t *directories,
    uint32_t *files);

/* Fase 4 (leitura): devolve bytes lidos ou -errno. */
int gntfs_read(gntfs_t *fs, const gntfs_dirent_t *entry, uint64_t offset,
    void *buffer, uint32_t length);
int gntfs_read_file(gntfs_t *fs, uint64_t mft_ref, uint64_t offset,
    void *buffer, uint32_t length);

/* Diagnostico: atributos de um registo (usado pelos testes). */
int gntfs_record_info(gntfs_t *fs, uint64_t mft_ref, uint8_t *magic,
    uint16_t *flags, uint32_t *attributes, uint64_t *data_size,
    int *data_resident);
/* Diagnostico: uma linha por atributo (tipo, nome, tamanhos). */
int gntfs_record_attributes(gntfs_t *fs, uint64_t mft_ref, char *out,
    size_t capacity);

/* ---------------------------------------------------------------------------
 * Fase 6 (escrita). Sem `gntfs_mount_rw()` todas as funcoes abaixo devolvem
 * -EROFS: a biblioteca so escreve quando o chamador o pede de forma explicita.
 *
 * Caminho de uma criacao: $MFT::$BITMAP escolhe um registo livre (e o $MFT
 * cresce se nao houver nenhum), o $Bitmap marca os clusters ocupados pelos
 * dados (so quando o $DATA nao e residente) e o indice do diretorio de destino
 * ganha a entrada $Filename. Compressao/sparse/cifra e indices que ja sairam
 * do $INDEX_ROOT residente (arvore de registos INDX) sao recusados com
 * -ENOTSUP em vez de escritos pela metade.
 * ------------------------------------------------------------------------- */

/* Monta para escrita: le a geometria e carrega o $Bitmap. Falha com -EROFS se
 * o volume estiver marcado como sujo ($Volume::$VOLUME_INFORMATION). */
int gntfs_mount_rw(gntfs_t *fs, int fd, uint64_t total_sectors);

/* Cria (com create != 0) ou abre o ficheiro e escreve "length" bytes no
 * deslocamento "offset". Com create != 0 e offset 0 o ficheiro e truncado
 * primeiro. Devolve os bytes escritos ou -errno; "created" pode ser NULL e
 * recebe a entrada nova (util para confirmar tamanho e registo). */
int gntfs_write_file(gntfs_t *fs, uint64_t dir_ref, const char *name,
    uint64_t offset, const void *data, uint32_t length, int create,
    gntfs_dirent_t *created);

/* Apaga o ficheiro (liberta clusters, registo e entrada de indice). */
int gntfs_delete_file(gntfs_t *fs, uint64_t dir_ref, const char *name);

/* Cria uma pasta vazia (registo com o $INDEX_ROOT $I30, sem $DATA). E o que o
 * Eolita usa para copiar pastas para NTFS. */
int gntfs_create_dir(gntfs_t *fs, uint64_t dir_ref, const char *name,
    gntfs_dirent_t *created);

/* Clusters livres segundo o $Bitmap (1 = em uso), para os testes. */
int gntfs_free_clusters(gntfs_t *fs, uint64_t *free_clusters);

/* Texto do ultimo erro de escrita (vazio quando a ultima operacao correu bem).
 * Existe para o Eolita poder dizer *porque* recusou, em vez de so "erro -95". */
const char *gntfs_last_error(const gntfs_t *fs);

/* Nome curto do codigo de erro ("EROFS", "ENOTSUP", ...), para diagnosticos. */
const char *gntfs_error_name(int code);

/* 1 se o $Volume estiver marcado como sujo (bit 0 do $VOLUME_INFORMATION).
 * E o motivo mais comum de o Windows/ntfs-3g recusarem escrever num volume:
 * fica posto quando o Windows nao fecha em condicoes (fast startup, reset).
 * Devolve 0/-errno; "*dirty" recebe 0 ou 1. */
int gntfs_volume_dirty(gntfs_t *fs, int *dirty);

/*
 * Limpa o bit "dirty" do $Volume (o que o `ntfsfix` faz): le o registo 3, tira
 * o bit 0 dos flags do $VOLUME_INFORMATION e grava so esse registo, com o
 * volume montado em leitura. E isto que permite ao Eolita voltar a escrever num
 * NTFS que o Windows deixou sujo -- e o que o comando `corrigir` do console faz
 * quando o volume e NTFS.
 *
 * Nao mexe em mais nada: um NTFS a serio verifica-se com o chkdsk/ntfsfix. Por
 * isso o relatorio do console diz sempre que o volume NTFS so foi "desmarcado",
 * nao verificado.
 *
 * Devolve 0 (tambem quando ja estava limpo) ou -errno.
 */
int gntfs_mark_clean(gntfs_t *fs);

#endif

