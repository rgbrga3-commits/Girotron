/*
 * girotron_fat - FAT12/FAT16/FAT32 (leitura e escrita) para o GiroTron.
 *
 * Objetivo: dar ao explorador de ficheiros (Eolite GiroTron) acesso a
 * unidades FAT sem depender de um servidor de sistema de ficheiros: a
 * biblioteca fala diretamente com o dispositivo de blocos (setores de 512
 * bytes ou maiores) ou com um ficheiro-imagem.
 *
 * Compatibilidade: apenas POSIX (open/pread/pwrite/lseek) e stdint, pelo que
 * o mesmo codigo corre no MINIX e no host (testes em _tools/Test-Girotron-
 * Fat32.sh com imagens criadas por mkfs.vfat).
 *
 * Convencoes: 0 = sucesso; < 0 = -errno (EINVAL, ENOSPC, ENOENT, EIO, EROFS).
 */
#ifndef GIROTRON_FAT_H
#define GIROTRON_FAT_H

#include <stddef.h>
#include <stdint.h>

#define GFAT_NAME_MAX 256
#define GFAT_SECTOR_MAX 4096

#define GFAT_ATTR_READ_ONLY 0x01
#define GFAT_ATTR_HIDDEN    0x02
#define GFAT_ATTR_SYSTEM    0x04
#define GFAT_ATTR_VOLUME_ID 0x08
#define GFAT_ATTR_DIRECTORY 0x10
#define GFAT_ATTR_ARCHIVE   0x20
#define GFAT_ATTR_LFN       0x0F

#define GFAT_ROOT 0u /* nome de volume raiz de qualquer FAT */

typedef struct {
    char name[GFAT_NAME_MAX]; /* nome longo (LFN) ou 8.3 quando nao ha LFN */
    char short_name[13];      /* 8.3 com pontos, para diagnostico */
    uint8_t attr;
    uint32_t size;
    uint32_t first_cluster;
    uint16_t mdate;
    uint16_t mtime;
    /* localizacao da entrada no disco (permite atualizar/apagar no lugar) */
    uint32_t dir_cluster;
    uint64_t entry_lba;
    uint32_t entry_offset;
} gfat_dirent_t;

typedef struct {
    int fd;
    int writable;
    uint64_t total_sectors;
    uint32_t bytes_per_sector;
    uint32_t sectors_per_cluster;
    uint32_t cluster_bytes;
    uint32_t reserved_sectors;
    uint32_t num_fats;
    uint32_t fat_sectors;
    uint64_t fat_lba;          /* setor inicial da FAT #0 */
    uint64_t data_lba;         /* setor inicial da area de dados */
    uint32_t root_cluster;     /* FAT32 */
    uint32_t root_entries;     /* FAT12/16 */
    uint64_t fat16_root_lba;   /* FAT12/16: diretorio raiz fixo */
    uint32_t total_clusters;
    uint32_t max_cluster;
    int fat_bits;
    uint32_t next_free_hint;
    uint32_t fs_free_count;    /* 0xFFFFFFFF = desconhecido */
    int fsinfo_lba;            /* -1 quando nao ha FSInfo (FAT12/16) */
    int fsinfo_dirty;
    int bk_boot;               /* setor do boot sector de reserva (FAT32: 6) */
    int dirty;                 /* ha alteracoes pendentes de sync */
    int io_error;              /* erro persistente: nunca marcar limpo depois */
    /* cache de um setor (leitura) */
    uint8_t *cache;
    uint64_t cache_lba;
    int cache_valid;
    /* diagnostico */
    uint32_t write_count;
} gfat_t;

typedef struct {
    gfat_t *fs;
    uint32_t dir_cluster;
    uint32_t cluster; /* cluster do diretorio usado na iteracao */
    uint32_t sector;  /* indice do setor dentro do cluster */
    uint32_t index;   /* indice da entrada dentro do setor */
    uint64_t lba;     /* cache do setor atual */
    int cache_valid;
    uint8_t cache[GFAT_SECTOR_MAX];
    int done;
    /* posicoes registadas na ultima entrada devolvida (para apagar/renomear) */
    uint64_t entry_lba;
    uint32_t entry_offset;
    uint64_t group_lba;
    uint32_t group_offset;
    uint32_t group_entries;
    uint32_t sectors_read; /* guarda contra uma cadeia circular (volumes avariados) */
} gfat_dir_t;

/* Monta o volume. total_sectors em setores de 512 bytes quando known>0. */
int gfat_mount(gfat_t *fs, int fd, int writable, uint64_t total_sectors);
void gfat_unmount(gfat_t *fs);
int gfat_sync(gfat_t *fs);
const char *gfat_type_name(const gfat_t *fs);
int gfat_volume_info(gfat_t *fs, char *label, size_t label_capacity,
    uint64_t *total_bytes, uint64_t *free_bytes);

/*
 * Estado do volume tal como o Windows 10 o olha. `gfat_status` so le (nao toca
 * no disco) e e o que a sonda e a caixa MSX publicam depois de gravar. Os
 * campos com -1/0xFFFFFFFF significam "nao foi possivel determinar".
 */
typedef struct {
    int dirty;            /* 1 = FAT[1] sem o bit de encerramento limpo */
    int hard_error;       /* 1 = FAT[1] com o bit de erro de disco */
    int fats_differ;      /* 1 = FAT#1 != FAT#0; -1 = nao comparado */
    uint32_t lost_clusters;  /* alocados e fora de qualquer cadeia */
    uint32_t files;          /* ficheiros vistos na arvore */
    uint32_t bad_chains;     /* tamanho no diretorio != clusters da cadeia */
    uint32_t free_fat;       /* livres contados pela FAT */
    uint32_t free_fsinfo;    /* o que o FSInfo diz (0xFFFFFFFF = desconhecido) */
} gfat_status_t;

int gfat_status(gfat_t *fs, gfat_status_t *out);
/* Marca o volume como encerrado limpo (e sem erro de disco): e o bit que faz o
 * Windows correr o chkdsk no proximo arranque. */
int gfat_mark_clean(gfat_t *fs);

/*
 * Scandisk do GiroTron (`corrigir` no console): le o estado do volume e corrige
 * no lugar o que o chkdsk corrigiria sem perder dados:
 *
 *   1. FAT#1 (e seguintes) copiada da FAT#0 quando diferem -- e o que faz o
 *      Windows 10 dizer "ha um problema no disco";
 *   2. bits de estado em FAT[1]: poe o de encerrado limpo e repoe o valor
 *      canonico (0x0FFFFFFF / 0xFFFF / 0xFFF) -- e o que o Windows e o mkfs
 *      escrevem, e sem isso o chkdsk corre sempre;
 *   3. clusters alocados que nenhuma cadeia usa (perdidos): devolvem-se a FAT;
 *   4. FSInfo: contagem de livres e "proximo livre" recalculados (principal e
 *      copia de reserva, ver fsinfo_save).
 *
 * O que o scandisk NAO faz (fica no relatorio para o utilizador decidir):
 * cadeias cujo tamanho no diretorio nao bate com os clusters alocados
 * (`bad_chains`) -- encurtar ou estender um ficheiro exige escolher qual dos
 * dois lados esta certo, e isso e decisao de quem tem de recuperar os dados.
 *
 * Devolve 0 (mesmo quando nao havia nada a corrigir) ou -errno. `out` (pode ser
 * NULL) recebe o que foi feito.
 */
typedef struct {
    int clean_bit_fixed;     /* 1 = o bit de encerrado limpo foi posto */
    int state_fixed;         /* 1 = FAT[1] reposta no valor canonico */
    int mirror_fixed;        /* 1 = FAT#1 copiada da FAT#0 */
    uint32_t lost_clusters;  /* clusters perdidos encontrados */
    uint32_t freed_clusters; /* clusters perdidos devolvidos a FAT */
    int fsinfo_fixed;        /* 1 = contagem livre do FSInfo corrigida */
    uint32_t bad_chains;     /* cadeias com tamanho inconsistente (so aviso) */
} gfat_repair_t;

int gfat_repair(gfat_t *fs, gfat_repair_t *out);

/*
 * Formata (rapido) um volume FAT, ao estilo do chkdsk/mkfs: escreve o setor de
 * arranque, o FSInfo e a sua copia, as duas FATs e o diretorio raiz; nao varre a
 * area de dados. `total_sectors` e em setores de options->bytes_per_sector.
 *
 * options->fat_bits == 0 escolhe 12/16/32 pelo tamanho; sectors_per_cluster == 0
 * escolhe pela tabela habitual (1 setor ate 64 MB, 8 ate 8 GB, 16/32/64 acima).
 * A etiqueta vazia fica "GIROTRON".
 *
 * Devolve 0 ou -errno (o volume tem de ter clusters suficientes para o tipo
 * escolhido: FAT32 exige <= 65525 clusters, FAT12 < 4085).
 */
typedef struct {
    int fat_bits;                 /* 0 = escolher, 12, 16 ou 32 */
    uint32_t bytes_per_sector;    /* 0 = 512 */
    uint32_t sectors_per_cluster; /* 0 = escolher pelo tamanho */
    uint32_t volume_id;           /* 0 = gerar a partir do total */
    char label[12];               /* ate 11 caracteres; vazio = GIROTRON */
} gfat_format_t;

int gfat_format(int fd, uint64_t total_sectors, const gfat_format_t *options);

int gfat_dir_open(gfat_t *fs, uint32_t dir_cluster, gfat_dir_t *dir);
/* 1 = entrada devolvida, 0 = fim, < 0 = erro. Salta "." e ".." e o rotulo. */
int gfat_dir_next(gfat_dir_t *dir, gfat_dirent_t *entry);
int gfat_dir_find(gfat_t *fs, uint32_t dir_cluster, const char *name,
    gfat_dirent_t *entry);
int gfat_dir_count(gfat_t *fs, uint32_t dir_cluster, uint32_t *directories,
    uint32_t *files);
/* Resolve "DIR/SUB/FICHEIRO" a partir de start_cluster. */
int gfat_lookup(gfat_t *fs, uint32_t start_cluster, const char *path,
    gfat_dirent_t *entry);

int gfat_read(gfat_t *fs, const gfat_dirent_t *entry, uint64_t offset,
    void *buffer, uint32_t length);
/* Le/escreve devolvem os bytes transferidos ou -errno. */
int gfat_write(gfat_t *fs, gfat_dirent_t *entry, uint64_t offset,
    const void *buffer, uint32_t length);
int gfat_create(gfat_t *fs, uint32_t dir_cluster, const char *name, int directory,
    gfat_dirent_t *entry);
int gfat_remove(gfat_t *fs, uint32_t dir_cluster, const char *name);
int gfat_rename(gfat_t *fs, uint32_t dir_cluster, const char *from,
    const char *to);
int gfat_truncate(gfat_t *fs, gfat_dirent_t *entry);

#endif
