#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "girotron_fat.h"

#define GFAT_EOC32 0x0FFFFFFFu

/* Prototipos internos: a ordem das seccoes neste ficheiro nao e' a ordem de
 * utilizacao, pelo que todas as funcoes estaticas ficam declaradas aqui. */
static uint16_t le16(const uint8_t *p);
static uint32_t le32(const uint8_t *p);
static void put16(uint8_t *p, uint16_t value);
static void put32(uint8_t *p, uint32_t value);
static int raw_read(gfat_t *fs, uint64_t lba, uint32_t count, void *buffer);
static int raw_write(gfat_t *fs, uint64_t lba, uint32_t count,
    const void *buffer);
static int read_sector(gfat_t *fs, uint64_t lba, const uint8_t **sector);
static void forget_sector(gfat_t *fs);
static uint64_t cluster_lba(const gfat_t *fs, uint32_t cluster);
static int cluster_valid(const gfat_t *fs, uint32_t cluster);
static int fat_get(gfat_t *fs, uint32_t cluster, uint32_t *value);
static int fat_set(gfat_t *fs, uint32_t cluster, uint32_t value);
/* Versoes sem guarda de cluster: servem FAT[0]/FAT[1] (bits de estado). */
static int fat_get_index(gfat_t *fs, uint32_t cluster, uint32_t *value);
static int fat_set_index(gfat_t *fs, uint32_t cluster, uint32_t value);
static int fat_chain_flags(const gfat_t *fs, uint32_t *eoc, uint32_t *bad);
static int fat_is_eoc(const gfat_t *fs, uint32_t value);
static int chain_alloc(gfat_t *fs, uint32_t *cluster);
static int chain_free(gfat_t *fs, uint32_t cluster, uint32_t *freed);
static int chain_seek(gfat_t *fs, uint32_t first, uint32_t index,
    int allocate, uint32_t *out, uint32_t *first_out);
static int fsinfo_save(gfat_t *fs);
static void fat_time_now(uint16_t *date, uint16_t *time_value);
static uint8_t lfn_checksum(const uint8_t short_name[11]);
static int name_char_allowed(unsigned char ch);
static void short_name_number(uint8_t out[11], unsigned sequence);
static void short_name_build(const char *name, unsigned sequence,
    uint8_t out[11]);
static void short_name_text(const uint8_t short_name[11], char out[13]);
static size_t utf8_append(char *buffer, size_t used, size_t capacity,
    uint16_t code);
static void entry_from_raw(const uint8_t raw[32], gfat_dirent_t *entry);
static int dir_next_raw(gfat_dir_t *dir, const uint8_t **raw);
static size_t lfn_build_name(const uint16_t *parts, int count, char *name,
    size_t capacity);
static int entry_read(gfat_t *fs, uint64_t lba, uint32_t offset,
    uint8_t out[32]);
static int entry_write(gfat_t *fs, uint64_t lba, uint32_t offset,
    const uint8_t raw[32]);
static int name_matches(const char *candidate, const char *wanted);
static int dir_find_entry(gfat_t *fs, uint32_t dir_cluster, const char *name,
    gfat_dirent_t *entry, gfat_dir_t *found);
static int dirent_update(gfat_t *fs, const gfat_dirent_t *entry);
static void lfn_entry_build(const char *name, uint32_t order, int last,
    uint8_t checksum, uint8_t out[32]);
static void dirent_raw_build(const uint8_t short_name[11], uint8_t attr,
    uint32_t first_cluster, uint32_t size, uint8_t out[32]);
static int short_name_unique(gfat_t *fs, uint32_t dir_cluster,
    const uint8_t candidate[11]);
static int dir_extend(gfat_t *fs, uint32_t dir_cluster, uint64_t *lba,
    uint32_t *offset);
static int dir_slot_find(gfat_t *fs, uint32_t dir_cluster, uint32_t needed,
    uint64_t *out_lba, uint32_t *out_offset);
static int dir_write_group(gfat_t *fs, uint64_t lba, uint32_t offset,
    uint32_t group, const char *name, const uint8_t short_name[11],
    uint8_t attr, uint32_t first_cluster, uint32_t size);
static int dir_init_dot(gfat_t *fs, uint32_t cluster, uint32_t parent);
static int dir_mark_deleted(gfat_t *fs, const gfat_dir_t *dir);
static int dir_add_entry(gfat_t *fs, uint32_t dir_cluster, const char *name,
    uint8_t attr, uint32_t first_cluster, uint32_t size, gfat_dirent_t *out);
static int volume_label(gfat_t *fs, char *label, size_t capacity);
static uint32_t dir_parent(gfat_t *fs, uint32_t dir_cluster);
#define GFAT_BAD32 0x0FFFFFF7u
#define GFAT_EOC16 0xFFF8u
#define GFAT_BAD16 0xFFF7u
#define GFAT_EOC12 0xFF8u
#define GFAT_BAD12 0xFF7u
#define GFAT_FSINFO_LEAD 0x41615252u
#define GFAT_FSINFO_STRUC 0x61417272u
#define GFAT_FSINFO_TRAIL 0xAA550000u
#define GFAT_DIRENT_SIZE 32u

static uint16_t le16(const uint8_t *p)
{
    return (uint16_t)(p[0] | (uint16_t)((uint16_t)p[1] << 8));
}

static uint32_t le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
        ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void put16(uint8_t *p, uint16_t value)
{
    p[0] = (uint8_t)(value & 0xFF);
    p[1] = (uint8_t)(value >> 8);
}

static void put32(uint8_t *p, uint32_t value)
{
    p[0] = (uint8_t)(value & 0xFF);
    p[1] = (uint8_t)((value >> 8) & 0xFF);
    p[2] = (uint8_t)((value >> 16) & 0xFF);
    p[3] = (uint8_t)((value >> 24) & 0xFF);
}

static int fail(int error)
{
    return error > 0 ? -error : -EIO;
}

/* ---------------------------- I/O de setores ---------------------------- */

static int raw_read(gfat_t *fs, uint64_t lba, uint32_t count, void *buffer)
{
    size_t bytes;
    ssize_t got;

    if (fs->bytes_per_sector == 0)
        return -EINVAL;
    if (fs->total_sectors != 0 && lba + count > fs->total_sectors)
        return -EINVAL;
    bytes = (size_t)count * fs->bytes_per_sector;
    /* lseek+read em vez de pread: o MINIX nao expoe pread/pwrite ao utilizador
     * e o acesso e sempre sequencial e alinhado ao setor. */
    if (lseek(fs->fd, (off_t)(lba * fs->bytes_per_sector), SEEK_SET) < 0)
        return -errno;
    got = read(fs->fd, buffer, bytes);
    if (got < 0)
        return -errno;
    if ((size_t)got != bytes)
        return -EIO;
    return 0;
}

static int raw_write(gfat_t *fs, uint64_t lba, uint32_t count,
    const void *buffer)
{
    size_t bytes;
    ssize_t wrote;

    if (!fs->writable)
        return -EROFS;
    if (fs->io_error != 0)
        return fs->io_error;
    if (fs->total_sectors != 0 && lba + count > fs->total_sectors)
        return -EINVAL;
    bytes = (size_t)count * fs->bytes_per_sector;
    if (lseek(fs->fd, (off_t)(lba * fs->bytes_per_sector), SEEK_SET) < 0)
        return -errno;
    wrote = write(fs->fd, buffer, bytes);
    if (wrote < 0 || (size_t)wrote != bytes) {
        fs->io_error = wrote < 0 ? -errno : -EIO;
        return fs->io_error;
    }
    fs->write_count++;
    fs->dirty = 1;
    return 0;
}

/* Cache de um setor: evita reler a FAT e o diretorio a cada varrimento. */
static int read_sector(gfat_t *fs, uint64_t lba, const uint8_t **sector)
{
    int result;

    if (!fs->cache_valid || fs->cache_lba != lba) {
        result = raw_read(fs, lba, 1, fs->cache);
        if (result != 0)
            return result;
        fs->cache_lba = lba;
        fs->cache_valid = 1;
    }
    *sector = fs->cache;
    return 0;
}

static void forget_sector(gfat_t *fs)
{
    fs->cache_valid = 0;
}

static uint64_t cluster_lba(const gfat_t *fs, uint32_t cluster)
{
    return fs->data_lba + (uint64_t)(cluster - 2) * fs->sectors_per_cluster;
}

static int cluster_valid(const gfat_t *fs, uint32_t cluster)
{
    return cluster >= 2 && cluster <= fs->max_cluster;
}

/* ------------------------------- FAT ------------------------------------ */

/*
 * Acesso a uma entrada da FAT por indice. O indice pode ser 0/1 -- ao contrario
 * de fat_get/fat_set, que so aceitam clusters de dados (>= 2). E preciso para
 * ler/escrever os bits de estado do volume em FAT[1].
 */
static int fat_get_index(gfat_t *fs, uint32_t cluster, uint32_t *value)
{
    const uint8_t *sector;
    uint64_t lba;
    uint32_t offset;
    uint32_t pair;
    int result;

    if (fs->fat_bits == 32) {
        lba = fs->fat_lba + (cluster * 4) / fs->bytes_per_sector;
        offset = (cluster * 4) % fs->bytes_per_sector;
        result = read_sector(fs, lba, &sector);
        if (result != 0)
            return result;
        *value = le32(sector + offset) & GFAT_EOC32;
        return 0;
    }
    if (fs->fat_bits == 16) {
        lba = fs->fat_lba + (cluster * 2) / fs->bytes_per_sector;
        offset = (cluster * 2) % fs->bytes_per_sector;
        result = read_sector(fs, lba, &sector);
        if (result != 0)
            return result;
        *value = le16(sector + offset);
        return 0;
    }
    lba = fs->fat_lba + (cluster + cluster / 2) / fs->bytes_per_sector;
    offset = (cluster + cluster / 2) % fs->bytes_per_sector;
    result = read_sector(fs, lba, &sector);
    if (result != 0)
        return result;
    if (offset + 2 > fs->bytes_per_sector) {
        /* Entrada de 12 bits partida entre dois setores. */
        const uint8_t *next;

        pair = sector[offset];
        result = read_sector(fs, lba + 1, &next);
        if (result != 0)
            return result;
        pair |= (uint32_t)next[0] << 8;
    } else {
        pair = le16(sector + offset);
    }
    *value = (cluster & 1) ? ((pair >> 4) & 0xFFF) : (pair & 0xFFF);
    return 0;
}

static int fat_chain_flags(const gfat_t *fs, uint32_t *eoc, uint32_t *bad)
{
    if (fs->fat_bits == 32) {
        *eoc = GFAT_EOC32;
        *bad = GFAT_BAD32;
    } else if (fs->fat_bits == 16) {
        *eoc = GFAT_EOC16;
        *bad = GFAT_BAD16;
    } else {
        *eoc = GFAT_EOC12;
        *bad = GFAT_BAD12;
    }
    return 0;
}

static int fat_is_eoc(const gfat_t *fs, uint32_t value)
{
    uint32_t eoc;
    uint32_t bad;

    fat_chain_flags(fs, &eoc, &bad);
    (void)bad;
    return value >= eoc;
}

static int fat_set_index(gfat_t *fs, uint32_t cluster, uint32_t value)
{
    uint8_t buffer[GFAT_SECTOR_MAX];
    uint64_t lba;
    uint32_t offset;
    uint32_t fat;
    uint32_t pair;
    int result;

    if (!fs->writable)
        return -EROFS;
    for (fat = 0; fat < fs->num_fats; fat++) {
        uint64_t base = fs->fat_lba + (uint64_t)fat * fs->fat_sectors;

        if (fs->fat_bits == 32) {
            lba = base + (cluster * 4) / fs->bytes_per_sector;
            offset = (cluster * 4) % fs->bytes_per_sector;
            result = raw_read(fs, lba, 1, buffer);
            if (result != 0)
                return result;
            put32(buffer + offset, (le32(buffer + offset) & 0xF0000000u) |
                (value & GFAT_EOC32));
        } else if (fs->fat_bits == 16) {
            lba = base + (cluster * 2) / fs->bytes_per_sector;
            offset = (cluster * 2) % fs->bytes_per_sector;
            result = raw_read(fs, lba, 1, buffer);
            if (result != 0)
                return result;
            put16(buffer + offset, (uint16_t)value);
        } else {
            lba = base + (cluster + cluster / 2) / fs->bytes_per_sector;
            offset = (cluster + cluster / 2) % fs->bytes_per_sector;
            result = raw_read(fs, lba, 1, buffer);
            if (result != 0)
                return result;
            if (offset + 2 > fs->bytes_per_sector) {
                uint8_t second[GFAT_SECTOR_MAX];

                pair = buffer[offset];
                result = raw_read(fs, lba + 1, 1, second);
                if (result != 0)
                    return result;
                pair |= (uint32_t)second[0] << 8;
                if (cluster & 1)
                    pair = (pair & 0x000Fu) |
                        (((value & 0xFFFu) << 4) & 0xFFF0u);
                else
                    pair = (pair & 0xF000u) | (value & 0xFFFu);
                buffer[offset] = (uint8_t)(pair & 0xFF);
                second[0] = (uint8_t)((pair >> 8) & 0xFF);
                result = raw_write(fs, lba, 1, buffer);
                if (result != 0)
                    return result;
                result = raw_write(fs, lba + 1, 1, second);
                if (result != 0)
                    return result;
                forget_sector(fs);
                continue;
            }
            pair = le16(buffer + offset);
            if (cluster & 1)
                pair = (pair & 0x000Fu) | (((value & 0xFFFu) << 4) & 0xFFF0u);
            else
                pair = (pair & 0xF000u) | (value & 0xFFFu);
            put16(buffer + offset, (uint16_t)pair);
        }
        result = raw_write(fs, lba, 1, buffer);
        if (result != 0)
            return result;
    }
    forget_sector(fs);
    return 0;
}

/* Entradas da FAT com a guarda de cluster (a API normal do resto do ficheiro). */
static int fat_get(gfat_t *fs, uint32_t cluster, uint32_t *value)
{
    if (!cluster_valid(fs, cluster))
        return -EINVAL;
    return fat_get_index(fs, cluster, value);
}

static int fat_set(gfat_t *fs, uint32_t cluster, uint32_t value)
{
    if (!cluster_valid(fs, cluster))
        return -EINVAL;
    return fat_set_index(fs, cluster, value);
}

/* Liberta a cadeia e devolve o numero de clusters libertados. */
static int chain_free(gfat_t *fs, uint32_t cluster, uint32_t *freed)
{
    uint32_t count = 0;
    uint32_t eoc;
    uint32_t bad;
    uint32_t limit;

    fat_chain_flags(fs, &eoc, &bad);
    (void)eoc;
    limit = fs->total_clusters + 2;
    while (cluster_valid(fs, cluster)) {
        uint32_t next;
        int result;

        if (limit-- == 0)
            return -EIO; /* cadeia circular: para nao corromper mais */
        result = fat_get(fs, cluster, &next);
        if (result != 0)
            return result;
        result = fat_set(fs, cluster, 0);
        if (result != 0)
            return result;
        count++;
        if (fat_is_eoc(fs, next) || next == bad || !cluster_valid(fs, next))
            break;
        cluster = next;
    }
    if (freed != NULL)
        *freed = count;
    if (count > 0 && fs->fs_free_count != 0xFFFFFFFFu) {
        fs->fs_free_count += count;
        fs->fsinfo_dirty = 1;
    }
    return 0;
}

/*
 * Corta a cadeia para os primeiros `keep` clusters (0 = liberta a cadeia toda)
 * e devolve em `first_out` o primeiro cluster que resta.
 *
 * E a peca que faltava para uma gravacao falhada nao estragar o volume: sem
 * isto, um ENOSPC a meio de uma copia deixava na FAT clusters alocados que
 * nenhum ficheiro referencia -- exactamente o "ficheiro perdido"/"cluster
 * orfao" que fazia o scandisk do Windows "reparar" um volume FAT32 que so
 * tinha sido escrito pelo GiroTron.
 */
static int chain_trim(gfat_t *fs, uint32_t first, uint32_t keep,
    uint32_t *first_out)
{
    uint32_t cluster = first;
    uint32_t index = 0;
    uint32_t eoc;
    uint32_t bad;
    uint32_t limit;

    fat_chain_flags(fs, &eoc, &bad);
    if (first_out != NULL)
        *first_out = first;
    if (!cluster_valid(fs, cluster))
        return 0;
    if (keep == 0) {
        uint32_t freed = 0;
        int result = chain_free(fs, first, &freed);

        (void)freed;
        if (result != 0)
            return result;
        if (first_out != NULL)
            *first_out = 0;
        return 0;
    }
    limit = fs->total_clusters + 2;
    while (index + 1 < keep) {
        uint32_t next;
        int result = fat_get(fs, cluster, &next);

        if (result != 0)
            return result;
        if (fat_is_eoc(fs, next) || next == bad || !cluster_valid(fs, next))
            return 0; /* cadeia mais curta do que `keep`: nada a cortar */
        cluster = next;
        index++;
        if (limit-- == 0)
            return -EIO;
    }
    {
        uint32_t next;
        uint32_t freed = 0;
        int result = fat_get(fs, cluster, &next);

        if (result != 0)
            return result;
        if (fat_is_eoc(fs, next) || next == bad || !cluster_valid(fs, next))
            return 0;
        result = chain_free(fs, next, &freed);
        (void)freed;
        if (result != 0)
            return result;
        return fat_set(fs, cluster, eoc);
    }
}

static int chain_seek(gfat_t *fs, uint32_t first, uint32_t index,
    int allocate, uint32_t *out, uint32_t *first_out)
{
    uint32_t cluster = first;
    uint32_t step;
    uint32_t eoc;
    uint32_t bad;

    fat_chain_flags(fs, &eoc, &bad);
    (void)eoc;
    if (!cluster_valid(fs, cluster)) {
        if (!allocate || index != 0)
            return -ENOENT;
        {
            int result = chain_alloc(fs, &cluster);

            if (result != 0)
                return result;
            if (first_out != NULL)
                *first_out = cluster;
            *out = cluster;
            return 0;
        }
    }
    for (step = 0; step < index; step++) {
        uint32_t next;
        int result = fat_get(fs, cluster, &next);

        if (result != 0)
            return result;
        if (next >= eoc || next == bad || !cluster_valid(fs, next)) {
            uint32_t extra;

            if (!allocate)
                return -ENOENT;
            result = chain_alloc(fs, &extra);
            if (result != 0)
                return result;
            result = fat_set(fs, cluster, extra);
            if (result != 0)
                return result;
            next = extra;
        }
        cluster = next;
    }
    *out = cluster;
    if (first_out != NULL)
        *first_out = first;
    return 0;
}

static int chain_alloc(gfat_t *fs, uint32_t *cluster);

static int chain_alloc(gfat_t *fs, uint32_t *cluster)
{
    static uint8_t zero[GFAT_SECTOR_MAX];
    uint32_t total = fs->total_clusters;
    uint32_t base;
    uint32_t offset;
    uint32_t eoc;
    uint32_t bad;
    int result;

    if (!fs->writable)
        return -EROFS;
    if (total == 0)
        return -EIO;
    fat_chain_flags(fs, &eoc, &bad);
    (void)bad;
    base = fs->next_free_hint >= 2 ? fs->next_free_hint - 2 : 0;
    for (offset = 0; offset < total; offset++) {
        uint32_t candidate = 2 +
            (uint32_t)(((uint64_t)base + offset) % total);
        uint32_t value;
        uint32_t sector;

        result = fat_get(fs, candidate, &value);
        if (result != 0)
            return result;
        if (value != 0)
            continue;
        result = fat_set(fs, candidate, eoc);
        if (result != 0)
            return result;
        memset(zero, 0, fs->bytes_per_sector);
        for (sector = 0; sector < fs->sectors_per_cluster; sector++) {
            result = raw_write(fs, cluster_lba(fs, candidate) + sector, 1,
                zero);
            if (result != 0)
                return result;
        }
        fs->next_free_hint = candidate + 1;
        if (fs->fs_free_count != 0xFFFFFFFFu) {
            if (fs->fs_free_count > 0)
                fs->fs_free_count--;
            fs->fsinfo_dirty = 1;
        }
        *cluster = candidate;
        return 0;
    }
    return -ENOSPC;
}

/* ------------------------------- FSInfo --------------------------------- */

static int fsinfo_save(gfat_t *fs)
{
    uint8_t buffer[GFAT_SECTOR_MAX];
    int result;

    if (fs->fsinfo_lba < 0 || !fs->fsinfo_dirty || !fs->writable)
        return 0;
    result = raw_read(fs, (uint64_t)fs->fsinfo_lba, 1, buffer);
    if (result != 0)
        return result;
    if (le32(buffer) != GFAT_FSINFO_LEAD ||
        le32(buffer + 484) != GFAT_FSINFO_STRUC)
        return 0;
    if (fs->fs_free_count != 0xFFFFFFFFu)
        put32(buffer + 488, fs->fs_free_count);
    put32(buffer + 492, fs->next_free_hint);
    result = raw_write(fs, (uint64_t)fs->fsinfo_lba, 1, buffer);
    if (result != 0)
        return result;
    /*
     * O Windows formata sempre duas copias do FSInfo: a principal (setor 1) e a
     * de reserva (setor 7, logo a seguir ao boot sector de reserva). Deixar a
     * de reserva com a contagem velha e um dos motivos pelos quais o chkdsk
     * decide "reparar" o volume. Escreve-se a mesma imagem nas duas.
     */
    if (fs->fsinfo_lba == 1 && fs->bk_boot == 6) {
        uint8_t back[GFAT_SECTOR_MAX];

        result = raw_read(fs, 7, 1, back);
        if (result == 0 && le32(back) == GFAT_FSINFO_LEAD &&
            le32(back + 484) == GFAT_FSINFO_STRUC)
            result = raw_write(fs, 7, 1, buffer);
    }
    if (result != 0)
        return result;
    fs->fsinfo_dirty = 0;
    return 0;
}

/* ----------------------------- Leitura/escrita --------------------------- */

static int entry_read(gfat_t *fs, uint64_t lba, uint32_t offset,
    uint8_t out[32]);
static int entry_write(gfat_t *fs, uint64_t lba, uint32_t offset,
    const uint8_t raw[32]);

static int dirent_update(gfat_t *fs, const gfat_dirent_t *entry)
{
    uint8_t raw[32];
    uint16_t date;
    uint16_t time_value;
    int result;

    if (entry->entry_lba == 0 && entry->entry_offset == 0)
        return -EINVAL;
    result = entry_read(fs, entry->entry_lba, entry->entry_offset, raw);
    if (result != 0)
        return result;
    put16(raw + 20, (uint16_t)(entry->first_cluster >> 16));
    put16(raw + 26, (uint16_t)(entry->first_cluster & 0xFFFFu));
    put32(raw + 28, entry->size);
    fat_time_now(&date, &time_value);
    put16(raw + 22, time_value);
    put16(raw + 24, date);
    return entry_write(fs, entry->entry_lba, entry->entry_offset, raw);
}

int gfat_read(gfat_t *fs, const gfat_dirent_t *entry, uint64_t offset,
    void *buffer, uint32_t length)
{
    uint8_t *destination = (uint8_t *)buffer;
    uint32_t remaining = length;
    uint32_t cluster_offset;
    uint32_t cluster;
    uint32_t cluster_index;
    uint32_t done = 0;
    int result;

    if (fs == NULL || entry == NULL || buffer == NULL)
        return -EINVAL;
    if (length == 0 || (entry->attr & GFAT_ATTR_DIRECTORY) != 0)
        return 0;
    if (offset >= entry->size)
        return 0;
    if (offset + length > entry->size)
        remaining = (uint32_t)(entry->size - offset);
    cluster_index = (uint32_t)(offset / fs->cluster_bytes);
    cluster_offset = (uint32_t)(offset % fs->cluster_bytes);
    result = chain_seek(fs, entry->first_cluster, cluster_index, 0, &cluster,
        NULL);
    if (result != 0)
        return result;
    while (remaining > 0) {
        uint32_t in_cluster = fs->cluster_bytes - cluster_offset;
        uint32_t chunk = remaining < in_cluster ? remaining : in_cluster;
        uint32_t sector_index = cluster_offset / fs->bytes_per_sector;
        uint32_t sector_offset = cluster_offset % fs->bytes_per_sector;
        uint64_t lba = cluster_lba(fs, cluster);
        uint32_t next;

        while (chunk > 0) {
            uint32_t take = fs->bytes_per_sector - sector_offset;

            if (take > chunk)
                take = chunk;
            result = raw_read(fs, lba + sector_index, 1, fs->cache);
            if (result != 0)
                return done > 0 ? (int)done : result;
            fs->cache_valid = 0;
            memcpy(destination, fs->cache + sector_offset, take);
            destination += take;
            done += take;
            remaining -= take;
            chunk -= take;
            cluster_offset += take;
            sector_index++;
            sector_offset = 0;
        }
        if (remaining == 0)
            break;
        result = fat_get(fs, cluster, &next);
        if (result != 0)
            return done > 0 ? (int)done : result;
        if (!cluster_valid(fs, next))
            return done > 0 ? (int)done : -EIO;
        cluster = next;
        cluster_offset = 0;
    }
    return (int)done;
}

int gfat_write(gfat_t *fs, gfat_dirent_t *entry, uint64_t offset,
    const void *buffer, uint32_t length)
{
    const uint8_t *source = (const uint8_t *)buffer;
    uint32_t remaining = length;
    uint32_t cluster_offset;
    uint32_t cluster;
    uint32_t cluster_index;
    uint32_t written = 0;
    uint32_t first_cluster;
    uint32_t original_size;
    int dropped = 0;
    int result;

    if (fs == NULL || entry == NULL || buffer == NULL)
        return -EINVAL;
    if (!fs->writable)
        return -EROFS;
    if (length == 0 || (entry->attr & GFAT_ATTR_DIRECTORY) != 0)
        return 0;
    original_size = entry->size;
    cluster_index = (uint32_t)(offset / fs->cluster_bytes);
    cluster_offset = (uint32_t)(offset % fs->cluster_bytes);
    first_cluster = entry->first_cluster;
    result = chain_seek(fs, entry->first_cluster, cluster_index, 1, &cluster,
        &first_cluster);
    if (result != 0)
        return result;
    while (remaining > 0) {
        uint32_t in_cluster = fs->cluster_bytes - cluster_offset;
        uint32_t chunk = remaining < in_cluster ? remaining : in_cluster;
        uint32_t sector_index = cluster_offset / fs->bytes_per_sector;
        uint32_t sector_offset = cluster_offset % fs->bytes_per_sector;
        uint64_t lba = cluster_lba(fs, cluster);
        uint32_t next;

        while (chunk > 0) {
            uint32_t take = fs->bytes_per_sector - sector_offset;

            if (take > chunk)
                take = chunk;
            if (take == fs->bytes_per_sector) {
                result = raw_write(fs, lba + sector_index, 1, source);
            } else {
                result = raw_read(fs, lba + sector_index, 1, fs->cache);
                if (result == 0) {
                    memcpy(fs->cache + sector_offset, source, take);
                    result = raw_write(fs, lba + sector_index, 1, fs->cache);
                }
            }
            fs->cache_valid = 0;
            if (result != 0)
                goto fail;
            source += take;
            written += take;
            remaining -= take;
            chunk -= take;
            cluster_offset += take;
            sector_index++;
            sector_offset = 0;
        }
        if (remaining == 0)
            break;
        result = fat_get(fs, cluster, &next);
        if (result != 0)
            goto fail;
        if (!cluster_valid(fs, next)) {
            uint32_t extra;

            result = chain_alloc(fs, &extra);
            if (result != 0)
                goto fail;
            result = fat_set(fs, cluster, extra);
            if (result != 0)
                goto fail;
            next = extra;
        }
        cluster = next;
        cluster_offset = 0;
    }
    if (entry->first_cluster == 0 && first_cluster != 0)
        entry->first_cluster = first_cluster;
    if (offset + written > entry->size)
        entry->size = (uint32_t)(offset + written);
    result = dirent_update(fs, entry);
    if (result != 0) {
        /*
         * Sem entrada no diretorio o ficheiro nao existe do lado do Windows:
         * guardar os clusters seria deixar "ficheiros perdidos" na FAT. O
         * tamanho volta ao antigo e os clusters novos devolvem-se a FAT.
         */
        dropped = 1;
        entry->size = original_size;
        goto fail;
    }
    return (int)written;

fail:
    /*
     * Gravacao interrompida (ENOSPC, EIO, direntorio recusado). O que o disco
     * ja aceitou fica com tamanho declarado -- nunca ha clusters orfaos nem
     * tamanho a apontar para uma cadeia mais curta:
     *   - `keep_size` e o tamanho que o ficheiro pode declarar (o antigo, ou o
     *     que chegou a ser escrito quando ha dados novos);
     *   - `keep_clusters` e o numero de clusters que esse tamanho precisa;
     *   - o resto da cadeia volta a FAT (chain_trim) e o diretorio e reescrito.
     */
    {
        uint32_t keep_size = entry->size;
        uint32_t keep_clusters;
        uint32_t trimmed = first_cluster;
        uint32_t committed = (uint32_t)(offset + written);

        if (!dropped && written > 0 && committed > keep_size)
            keep_size = committed;
        keep_clusters = keep_size == 0 ? 0 :
            (keep_size + fs->cluster_bytes - 1) / fs->cluster_bytes;
        if (chain_trim(fs, first_cluster, keep_clusters, &trimmed) == 0) {
            entry->first_cluster = trimmed;
            entry->size = keep_size;
            (void)dirent_update(fs, entry);
        }
    }
    return dropped || written == 0 ? result : (int)written;
}

/* ------------------------- Pesquisa e contagem --------------------------- */

static int entry_read(gfat_t *fs, uint64_t lba, uint32_t offset, uint8_t out[32])
{
    const uint8_t *sector;
    int result;

    if (offset + GFAT_DIRENT_SIZE > fs->bytes_per_sector)
        return -EINVAL;
    result = read_sector(fs, lba, &sector);
    if (result != 0)
        return result;
    memcpy(out, sector + offset, GFAT_DIRENT_SIZE);
    return 0;
}

static int entry_write(gfat_t *fs, uint64_t lba, uint32_t offset,
    const uint8_t raw[32])
{
    uint8_t sector[GFAT_SECTOR_MAX];
    int result;

    if (offset + GFAT_DIRENT_SIZE > fs->bytes_per_sector)
        return -EINVAL;
    result = raw_read(fs, lba, 1, sector);
    if (result != 0)
        return result;
    memcpy(sector + offset, raw, GFAT_DIRENT_SIZE);
    result = raw_write(fs, lba, 1, sector);
    if (result != 0)
        return result;
    forget_sector(fs);
    return 0;
}

static int name_matches(const char *candidate, const char *wanted)
{
    size_t index = 0;

    for (;;) {
        unsigned char left = (unsigned char)candidate[index];
        unsigned char right = (unsigned char)wanted[index];

        if (left >= 'a' && left <= 'z')
            left = (unsigned char)(left - 'a' + 'A');
        if (right >= 'a' && right <= 'z')
            right = (unsigned char)(right - 'a' + 'A');
        if (left != right)
            return 0;
        if (left == '\0')
            return 1;
        index++;
    }
}

static int dir_find_entry(gfat_t *fs, uint32_t dir_cluster, const char *name,
    gfat_dirent_t *entry, gfat_dir_t *found)
{
    gfat_dir_t dir;
    int result = gfat_dir_open(fs, dir_cluster, &dir);

    if (result != 0)
        return result;
    for (;;) {
        result = gfat_dir_next(&dir, entry);
        if (result < 0)
            return result;
        if (result == 0)
            return -ENOENT;
        if (name_matches(entry->name, name) ||
            name_matches(entry->short_name, name)) {
            if (found != NULL)
                *found = dir;
            return 0;
        }
    }
}

int gfat_dir_find(gfat_t *fs, uint32_t dir_cluster, const char *name,
    gfat_dirent_t *entry)
{
    if (fs == NULL || entry == NULL || name == NULL || name[0] == '\0')
        return -EINVAL;
    return dir_find_entry(fs, dir_cluster, name, entry, NULL);
}

int gfat_dir_count(gfat_t *fs, uint32_t dir_cluster, uint32_t *directories,
    uint32_t *files)
{
    gfat_dir_t dir;
    gfat_dirent_t entry;
    uint32_t dirs = 0;
    uint32_t regular = 0;
    int result;

    if (fs == NULL)
        return -EINVAL;
    result = gfat_dir_open(fs, dir_cluster, &dir);
    if (result != 0)
        return result;
    for (;;) {
        result = gfat_dir_next(&dir, &entry);
        if (result < 0)
            return result;
        if (result == 0)
            break;
        if ((entry.attr & GFAT_ATTR_DIRECTORY) != 0)
            dirs++;
        else
            regular++;
    }
    if (directories != NULL)
        *directories = dirs;
    if (files != NULL)
        *files = regular;
    return 0;
}

/* @@FIM@@ */

static void entry_from_raw(const uint8_t raw[32], gfat_dirent_t *entry)
{
    memset(entry, 0, sizeof(*entry));
    entry->attr = raw[11];
    entry->mtime = le16(raw + 22);
    entry->mdate = le16(raw + 24);
    entry->first_cluster = ((uint32_t)le16(raw + 20) << 16) | le16(raw + 26);
    entry->size = le32(raw + 28);
    short_name_text(raw, entry->short_name);
    memcpy(entry->name, entry->short_name, strlen(entry->short_name) + 1);
}

/* Avanca uma entrada de 32 bytes. 1 = entrada, 0 = fim, < 0 = erro. */
static int dir_next_raw(gfat_dir_t *dir, const uint8_t **raw)
{
    gfat_t *fs = dir->fs;
    uint32_t per_sector = fs->bytes_per_sector / GFAT_DIRENT_SIZE;

    if (dir->done)
        return 0;
    if (dir->cache_valid && dir->index < per_sector) {
        *raw = dir->cache + dir->index * GFAT_DIRENT_SIZE;
        dir->index++;
        return 1;
    }
    if (dir->cache_valid) {
        dir->sector++;
        if (dir->dir_cluster == 0) {
            uint32_t total = (fs->root_entries * GFAT_DIRENT_SIZE +
                fs->bytes_per_sector - 1) / fs->bytes_per_sector;

            if (dir->sector >= total) {
                dir->done = 1;
                return 0;
            }
        } else if (dir->sector >= fs->sectors_per_cluster) {
            uint32_t next;
            int result = fat_get(fs, dir->cluster, &next);

            if (result != 0)
                return result;
            if (!cluster_valid(fs, next)) {
                dir->done = 1;
                return 0;
            }
            if (next == dir->cluster) {
                dir->done = 1;       /* ciclo A->A: diretorio avariado */
                return 0;
            }
            dir->cluster = next;
            dir->sector = 0;
        }
    } else {
        dir->sector = 0;
    }
    dir->lba = dir->dir_cluster == 0
        ? fs->fat16_root_lba + dir->sector
        : cluster_lba(fs, dir->cluster) + dir->sector;
    /*
     * Guarda contra cadeias circulares: um diretorio avariado (cluster A -> A)
     * faria este ciclo correr para sempre -- e a interface a ler um diretorio
     * nao pode ficar presa por causa de um disco estragado. O teto e o numero de
     * setores do volume, que nenhum diretorio real atinge.
     */
    if (++dir->sectors_read > fs->total_sectors) {
        dir->done = 1;
        return 0;
    }
    {
        int result = raw_read(fs, dir->lba, 1, dir->cache);

        if (result != 0)
            return result;
    }
    dir->cache_valid = 1;
    dir->index = 0;
    *raw = dir->cache;
    dir->index = 1;
    return 1;
}

int gfat_dir_open(gfat_t *fs, uint32_t dir_cluster, gfat_dir_t *dir)
{
    if (fs == NULL || dir == NULL)
        return -EINVAL;
    if (dir_cluster == GFAT_ROOT && fs->fat_bits == 32)
        dir_cluster = fs->root_cluster;
    if (dir_cluster != 0 && !cluster_valid(fs, dir_cluster))
        return -EINVAL;
    memset(dir, 0, sizeof(*dir));
    dir->fs = fs;
    dir->dir_cluster = dir_cluster;
    dir->cluster = dir_cluster;
    dir->index = 0;
    dir->cache_valid = 0;
    return 0;
}

/* Monta o nome a partir do grupo de entradas LFN ja reunido. */
static size_t lfn_build_name(const uint16_t *parts, int count, char *name,
    size_t capacity)
{
    size_t used = 0;
    int index;
    int i;

    name[0] = '\0';
    for (index = 0; index < count; index++) {
        int stop = 0;

        for (i = 0; i < 13; i++) {
            uint16_t code = parts[index * 13 + i];

            if (code == 0 || code == 0xFFFF) {
                stop = 1;
                break;
            }
            used = utf8_append(name, used, capacity, code);
        }
        if (stop)
            break;
    }
    if (used < capacity)
        name[used] = '\0';
    return used;
}

int gfat_dir_next(gfat_dir_t *dir, gfat_dirent_t *entry)
{
    uint16_t parts[20 * 13];
    int parts_count = 0;
    uint8_t lfn_signature = 0;
    int have_lfn = 0;

    if (dir == NULL || entry == NULL || dir->fs == NULL)
        return -EINVAL;
    for (;;) {
        const uint8_t *raw;
        uint64_t raw_lba;
        uint32_t raw_offset;
        int result = dir_next_raw(dir, &raw);

        if (result <= 0)
            return result;
        raw_lba = dir->lba;
        raw_offset = (dir->index - 1) * GFAT_DIRENT_SIZE;
        if (raw[0] == 0x00)
            return 0; /* fim logico do diretorio */
        if (raw[0] == 0xE5) {
            have_lfn = 0;
            parts_count = 0;
            continue;
        }
        if (raw[11] == GFAT_ATTR_LFN) {
            uint32_t order = raw[0] & 0x1F;
            uint16_t chunk[13];
            int i;

            if (order == 0 || order > 20) {
                have_lfn = 0;
                parts_count = 0;
                continue;
            }
            for (i = 0; i < 5; i++)
                chunk[i] = le16(raw + 1 + i * 2);
            for (i = 0; i < 6; i++)
                chunk[5 + i] = le16(raw + 14 + i * 2);
            chunk[11] = le16(raw + 28);
            chunk[12] = le16(raw + 30);
            memcpy(&parts[(order - 1) * 13], chunk, sizeof(chunk));
            if ((raw[0] & 0x40) != 0) {
                lfn_signature = raw[13];
                parts_count = (int)order;
                dir->group_lba = raw_lba;
                dir->group_offset = raw_offset;
            } else if (parts_count < (int)order) {
                parts_count = (int)order;
            }
            have_lfn = 1;
            continue;
        }
        if ((raw[11] & GFAT_ATTR_VOLUME_ID) != 0) {
            have_lfn = 0;
            parts_count = 0;
            continue;
        }
        entry_from_raw(raw, entry);
        dir->entry_lba = raw_lba;
        dir->entry_offset = raw_offset;
        dir->group_entries = have_lfn ? (uint32_t)parts_count : 0;
        entry->dir_cluster = dir->dir_cluster;
        entry->entry_lba = raw_lba;
        entry->entry_offset = raw_offset;
        if (entry->short_name[0] == '.' &&
            (entry->short_name[1] == '\0' ||
                (entry->short_name[1] == '.' && entry->short_name[2] == '\0')))
            continue; /* "." e ".." nao interessam ao explorador */
        if (have_lfn && parts_count > 0 && lfn_signature == lfn_checksum(raw)) {
            size_t used = lfn_build_name(parts, parts_count, entry->name,
                sizeof(entry->name));

            if (used == 0)
                memcpy(entry->name, entry->short_name,
                    strlen(entry->short_name) + 1);
        }
        return 1;
    }
}

/* @@FIM@@ */

/* ------------------------ Escrita em diretorios -------------------------- */

static void lfn_entry_build(const char *name, uint32_t order, int last,
    uint8_t checksum, uint8_t out[32])
{
    size_t length = strlen(name);
    int i;

    memset(out, 0xFF, 32);
    out[11] = GFAT_ATTR_LFN;
    out[12] = 0;
    out[13] = checksum;
    out[26] = 0;
    out[27] = 0;
    out[0] = (uint8_t)((order & 0x1Fu) | (last ? 0x40u : 0x00u));
    for (i = 0; i < 13; i++) {
        size_t index = (size_t)(order - 1) * 13 + (size_t)i;
        uint16_t code = 0xFFFF;
        int position;

        if (index < length)
            code = (uint8_t)name[index];
        else if (index == length)
            code = 0;
        if (i < 5)
            position = 1 + i * 2;
        else if (i < 11)
            position = 14 + (i - 5) * 2;
        else
            position = 28 + (i - 11) * 2;
        out[position] = (uint8_t)(code & 0xFF);
        out[position + 1] = (uint8_t)(code >> 8);
    }
}

static void dirent_raw_build(const uint8_t short_name[11], uint8_t attr,
    uint32_t first_cluster, uint32_t size, uint8_t out[32])
{
    uint16_t date;
    uint16_t time_value;

    memset(out, 0, 32);
    memcpy(out, short_name, 11);
    out[11] = attr;
    fat_time_now(&date, &time_value);
    put16(out + 14, time_value);
    put16(out + 16, date);
    put16(out + 18, date);
    put16(out + 20, (uint16_t)(first_cluster >> 16));
    put16(out + 22, time_value);
    put16(out + 24, date);
    put16(out + 26, (uint16_t)(first_cluster & 0xFFFFu));
    put32(out + 28, size);
}

static int short_name_unique(gfat_t *fs, uint32_t dir_cluster,
    const uint8_t candidate[11])
{
    char text[13];
    gfat_dirent_t entry;

    short_name_text(candidate, text);
    return gfat_dir_find(fs, dir_cluster, text, &entry) == 0 ? 0 : 1;
}

/* Acrescenta um cluster vazio a cadeia do diretorio (FAT32/subdiretorios). */
static int dir_extend(gfat_t *fs, uint32_t dir_cluster, uint64_t *lba,
    uint32_t *offset)
{
    uint32_t cluster = dir_cluster;
    uint32_t next;
    uint32_t extra;
    int result;

    if (!cluster_valid(fs, cluster))
        return -EINVAL;
    for (;;) {
        result = fat_get(fs, cluster, &next);
        if (result != 0)
            return result;
        if (!cluster_valid(fs, next))
            break;
        cluster = next;
    }
    result = chain_alloc(fs, &extra);
    if (result != 0)
        return result;
    result = fat_set(fs, cluster, extra);
    if (result != 0)
        return result;
    *lba = cluster_lba(fs, extra);
    *offset = 0;
    return 0;
}

/* Procura "needed" entradas livres contiguas (dentro do mesmo setor). */
static int dir_slot_find(gfat_t *fs, uint32_t dir_cluster, uint32_t needed,
    uint64_t *out_lba, uint32_t *out_offset)
{
    gfat_dir_t dir;
    uint32_t per_sector = fs->bytes_per_sector / GFAT_DIRENT_SIZE;
    uint32_t run = 0;
    uint64_t run_lba = 0;
    uint32_t run_offset = 0;
    int result;

    if (needed > per_sector)
        return -ENAMETOOLONG;
    result = gfat_dir_open(fs, dir_cluster, &dir);
    if (result != 0)
        return result;
    for (;;) {
        const uint8_t *raw;
        uint64_t lba;
        uint32_t offset;

        result = dir_next_raw(&dir, &raw);
        if (result < 0)
            return result;
        if (result == 0)
            break;
        lba = dir.lba;
        offset = (dir.index - 1) * GFAT_DIRENT_SIZE;
        if (offset == 0)
            run = 0; /* The writer accepts groups contained in one sector. */
        if (raw[0] == 0x00) {
            uint32_t available = per_sector - offset / GFAT_DIRENT_SIZE;
            uint32_t empty = 0;
            uint32_t index;

            if (run == 0) {
                run_lba = lba;
                run_offset = offset;
                run = 0;
            }
            for (index = 0; index < available &&
                    raw[index * GFAT_DIRENT_SIZE] == 0x00; index++)
                empty++;
            if (run + empty >= needed) {
                *out_lba = run_lba;
                *out_offset = run_offset;
                return 0;
            }
            /* A 0x00 entry terminates the entire directory, not just this
             * sector. When moving to the next sector, turn the unused tail
             * into deleted entries so Windows can reach the new group. */
            {
                uint8_t tail[GFAT_SECTOR_MAX];
                result = raw_read(fs, lba, 1, tail);
                if (result != 0)
                    return result;
                for (index = offset; index < fs->bytes_per_sector;
                        index += GFAT_DIRENT_SIZE)
                    tail[index] = 0xE5;
                result = raw_write(fs, lba, 1, tail);
                if (result != 0)
                    return result;
                forget_sector(fs);
            }
            dir.index = per_sector;
            run = 0;
            continue;
        }
        if (raw[0] == 0xE5) {
            if (run == 0) {
                run_lba = lba;
                run_offset = offset;
            }
            run++;
            if (run >= needed) {
                *out_lba = run_lba;
                *out_offset = run_offset;
                return 0;
            }
            continue;
        }
        run = 0;
    }
    if (dir.dir_cluster == 0)
        return -ENOSPC;
    return dir_extend(fs, dir.dir_cluster, out_lba, out_offset);
}

/* Escreve o grupo LFN + entrada 8.3 num unico setor. */
static int dir_write_group(gfat_t *fs, uint64_t lba, uint32_t offset,
    uint32_t group, const char *name, const uint8_t short_name[11],
    uint8_t attr, uint32_t first_cluster, uint32_t size)
{
    uint8_t sector[GFAT_SECTOR_MAX];
    uint8_t checksum = lfn_checksum(short_name);
    uint32_t index;
    int result;

    if (group == 0 || offset + group * GFAT_DIRENT_SIZE > fs->bytes_per_sector)
        return -EINVAL;
    result = raw_read(fs, lba, 1, sector);
    if (result != 0)
        return result;
    for (index = 0; index < group; index++) {
        uint8_t raw[32];

        if (index + 1 < group) {
            uint32_t order = group - 1 - index;

            lfn_entry_build(name, order, order == group - 1, checksum, raw);
        } else {
            dirent_raw_build(short_name, attr, first_cluster, size, raw);
        }
        memcpy(sector + offset + index * GFAT_DIRENT_SIZE, raw,
            GFAT_DIRENT_SIZE);
    }
    result = raw_write(fs, lba, 1, sector);
    forget_sector(fs);
    return result;
}

static int mount_fail(gfat_t *fs, int error)
{
    if (fs->cache != NULL) {
        free(fs->cache);
        fs->cache = NULL;
    }
    return fail(error);
}

int gfat_mount(gfat_t *fs, int fd, int writable, uint64_t total_sectors)
{
    uint8_t bpb[512];
    uint8_t info[512];
    uint32_t sectors_per_cluster;
    uint32_t root_entries;
    uint32_t total16;
    uint32_t fat16_sectors;
    uint32_t root_dir_sectors;
    uint32_t fsinfo;
    uint64_t data_sectors;
    uint64_t clusters;
    ssize_t got;

    if (fs == NULL || fd < 0)
        return -EINVAL;
    memset(fs, 0, sizeof(*fs));
    fs->fd = fd;
    fs->writable = writable ? 1 : 0;
    fs->fsinfo_lba = -1;
    fs->fs_free_count = 0xFFFFFFFFu;
    fs->cache = (uint8_t *)malloc(GFAT_SECTOR_MAX);
    if (fs->cache == NULL)
        return -ENOMEM;
    if (lseek(fd, 0, SEEK_SET) < 0)
        return mount_fail(fs, errno);
    got = read(fd, bpb, sizeof(bpb));
    if (got < 0)
        return mount_fail(fs, errno);
    if (got != (ssize_t)sizeof(bpb))
        return mount_fail(fs, EIO);
    if (bpb[510] != 0x55 || bpb[511] != 0xAA)
        return mount_fail(fs, EINVAL);
    fs->bytes_per_sector = le16(bpb + 11);
    if (fs->bytes_per_sector != 512 && fs->bytes_per_sector != 1024 &&
        fs->bytes_per_sector != 2048 && fs->bytes_per_sector != 4096)
        return mount_fail(fs, EINVAL);
    sectors_per_cluster = bpb[13];
    if (sectors_per_cluster == 0 ||
        (sectors_per_cluster & (sectors_per_cluster - 1)) != 0 ||
        sectors_per_cluster > 128)
        return mount_fail(fs, EINVAL);
    fs->sectors_per_cluster = sectors_per_cluster;
    fs->cluster_bytes = fs->bytes_per_sector * sectors_per_cluster;
    fs->reserved_sectors = le16(bpb + 14);
    fs->num_fats = bpb[16];
    if (fs->num_fats == 0)
        return mount_fail(fs, EINVAL);
    root_entries = le16(bpb + 17);
    total16 = le16(bpb + 19);
    fat16_sectors = le16(bpb + 22);
    fs->fat_sectors = fat16_sectors != 0 ? fat16_sectors : le32(bpb + 36);
    if (fs->fat_sectors == 0)
        return mount_fail(fs, EINVAL);
    fs->total_sectors = total16 != 0 ? total16 : le32(bpb + 32);
    if (fs->total_sectors == 0)
        return mount_fail(fs, EINVAL);
    if (total_sectors != 0 && total_sectors < fs->total_sectors)
        fs->total_sectors = total_sectors;
    root_dir_sectors = ((root_entries * 32) + (fs->bytes_per_sector - 1)) /
        fs->bytes_per_sector;
    fs->fat_lba = fs->reserved_sectors;
    fs->fat16_root_lba = fs->fat_lba +
        (uint64_t)fs->num_fats * fs->fat_sectors;
    fs->data_lba = fs->fat16_root_lba + root_dir_sectors;
    fs->root_entries = root_entries;
    if (fs->data_lba >= fs->total_sectors)
        return mount_fail(fs, EINVAL);
    data_sectors = fs->total_sectors - fs->data_lba;
    clusters = data_sectors / sectors_per_cluster;
    if (clusters == 0 || clusters > 0x0FFFFFF5u)
        return mount_fail(fs, EINVAL);
    fs->total_clusters = (uint32_t)clusters;
    fs->max_cluster = (uint32_t)clusters + 1;
    if (clusters < 4085)
        fs->fat_bits = 12;
    else if (clusters < 65525)
        fs->fat_bits = 16;
    else
        fs->fat_bits = 32;
    {
        uint64_t need;

        if (fs->fat_bits == 32)
            need = (uint64_t)(fs->total_clusters + 2) * 4;
        else if (fs->fat_bits == 16)
            need = (uint64_t)(fs->total_clusters + 2) * 2;
        else
            need = ((uint64_t)(fs->total_clusters + 2) * 3 + 1) / 2;
        if ((uint64_t)fs->fat_sectors * fs->bytes_per_sector < need)
            return mount_fail(fs, EINVAL);
    }
    fs->next_free_hint = 2;
    fs->root_cluster = 0;
    if (fs->fat_bits != 32)
        return 0;
    fs->root_cluster = le32(bpb + 44);
    if (!cluster_valid(fs, fs->root_cluster))
        fs->root_cluster = 2;
    fs->bk_boot = le16(bpb + 50);
    fsinfo = le16(bpb + 48);
    if (fsinfo == 0 || fsinfo >= fs->reserved_sectors)
        return 0;
    fs->fsinfo_lba = (int)fsinfo;
    if (lseek(fd, (off_t)fsinfo * fs->bytes_per_sector, SEEK_SET) < 0)
        return 0;
    if (read(fd, info, sizeof(info)) != (ssize_t)sizeof(info))
        return 0;
    if (le32(info) != GFAT_FSINFO_LEAD || le32(info + 484) != GFAT_FSINFO_STRUC)
        return 0;
    {
        uint32_t free_count = le32(info + 488);
        uint32_t next_free = le32(info + 492);

        if (free_count != 0xFFFFFFFFu && free_count <= fs->total_clusters)
            fs->fs_free_count = free_count;
        if (next_free >= 2 && next_free <= fs->max_cluster)
            fs->next_free_hint = next_free;
    }
    return 0;
}

/* ------------------------- Criar/apagar/renomear ------------------------- */

static int dir_init_dot(gfat_t *fs, uint32_t cluster, uint32_t parent)
{
    uint8_t sector[GFAT_SECTOR_MAX];
    uint8_t dot[11];
    uint8_t dotdot[11];
    uint8_t raw[32];
    /* O pai da raiz e' 0 em FAT (mesmo em FAT32: e' o que o mkfs.vfat grava e
     * o que o fsck/Windows esperam). So subdiretorios reais usam um cluster. */
    uint32_t parent_cluster = parent == GFAT_ROOT ? 0 : parent;

    memset(sector, 0, fs->bytes_per_sector);
    memset(dot, ' ', 11);
    memset(dotdot, ' ', 11);
    dot[0] = '.';
    dotdot[0] = '.';
    dotdot[1] = '.';
    dirent_raw_build(dot, GFAT_ATTR_DIRECTORY, cluster, 0, raw);
    memcpy(sector, raw, GFAT_DIRENT_SIZE);
    dirent_raw_build(dotdot, GFAT_ATTR_DIRECTORY, parent_cluster, 0, raw);
    memcpy(sector + GFAT_DIRENT_SIZE, raw, GFAT_DIRENT_SIZE);
    return raw_write(fs, cluster_lba(fs, cluster), 1, sector);
}

static int dir_mark_deleted(gfat_t *fs, const gfat_dir_t *dir)
{
    uint64_t lba = dir->group_entries > 0 ? dir->group_lba : dir->entry_lba;
    uint32_t offset = dir->group_entries > 0 ? dir->group_offset :
        dir->entry_offset;
    uint32_t count = dir->group_entries + 1;
    uint8_t sector[GFAT_SECTOR_MAX];
    uint32_t index;
    int result;

    if (count == 0)
        return -EINVAL;
    if (offset + count * GFAT_DIRENT_SIZE > fs->bytes_per_sector) {
        /* Grupo partido entre setores: apaga entrada a entrada. */
        for (index = 0; index < count; index++) {
            uint32_t position = offset + index * GFAT_DIRENT_SIZE;
            uint64_t sector_lba = lba + position / fs->bytes_per_sector;
            uint32_t sector_offset = position % fs->bytes_per_sector;

            result = entry_read(fs, sector_lba, sector_offset, sector);
            if (result != 0)
                return result;
            sector[0] = 0xE5;
            result = entry_write(fs, sector_lba, sector_offset, sector);
            if (result != 0)
                return result;
        }
        return 0;
    }
    result = raw_read(fs, lba, 1, sector);
    if (result != 0)
        return result;
    for (index = 0; index < count; index++)
        sector[offset + index * GFAT_DIRENT_SIZE] = 0xE5;
    result = raw_write(fs, lba, 1, sector);
    forget_sector(fs);
    return result;
}

static int dir_add_entry(gfat_t *fs, uint32_t dir_cluster, const char *name,
    uint8_t attr, uint32_t first_cluster, uint32_t size, gfat_dirent_t *out)
{
    uint8_t short_name[11];
    uint32_t length;
    uint32_t lfn_count;
    uint64_t lba;
    uint32_t offset;
    unsigned sequence = 0;
    int result;

    if (!fs->writable)
        return -EROFS;
    if (name == NULL || name[0] == '\0' || strchr(name, '/') != NULL)
        return -EINVAL;
    length = (uint32_t)strlen(name);
    if (length > GFAT_NAME_MAX - 1)
        return -ENAMETOOLONG;
    lfn_count = (length + 12) / 13;
    if (lfn_count == 0 || lfn_count > 20)
        return -ENAMETOOLONG;
    for (;;) {
        short_name_build(name, sequence, short_name);
        if (short_name_unique(fs, dir_cluster, short_name))
            break;
        sequence++;
        if (sequence > 99)
            return -EEXIST;
    }
    result = dir_slot_find(fs, dir_cluster, lfn_count + 1, &lba, &offset);
    if (result != 0)
        return result;
    result = dir_write_group(fs, lba, offset, lfn_count + 1, name, short_name,
        attr, first_cluster, size);
    if (result != 0)
        return result;
    if (out != NULL)
        return dir_find_entry(fs, dir_cluster, name, out, NULL);
    return 0;
}

void gfat_unmount(gfat_t *fs)
{
    if (fs == NULL)
        return;
    /*
     * Fecho de seguranca: quem se esquecer do gfat_sync nao deixa no FSInfo uma
     * contagem de clusters livres velha (o chkdsk do Windows corrige-a e da
     * isso como "volume sujo"). Os dados ja foram escritos directamente.
     */
    if (fs->writable && fs->fd >= 0)
        (void)fsinfo_save(fs);
    if (fs->cache != NULL) {
        free(fs->cache);
        fs->cache = NULL;
    }
    fs->fd = -1;
    fs->cache_valid = 0;
}

/* -------------------------- Informacao do volume ------------------------- */

static int volume_label(gfat_t *fs, char *label, size_t capacity)
{
    gfat_dir_t dir;
    int result;

    if (label != NULL && capacity > 0)
        label[0] = '\0';
    result = gfat_dir_open(fs, GFAT_ROOT, &dir);
    if (result != 0)
        return result;
    for (;;) {
        const uint8_t *raw;

        result = dir_next_raw(&dir, &raw);
        if (result < 0)
            return result;
        if (result == 0)
            return 0;
        if (raw[0] == 0x00)
            return 0;
        if (raw[0] == 0xE5 || raw[11] == GFAT_ATTR_LFN)
            continue;
        if ((raw[11] & GFAT_ATTR_VOLUME_ID) == 0)
            continue;
        {
            char text[13];

            short_name_text(raw, text);
            if (label != NULL && capacity > 0)
                snprintf(label, capacity, "%s", text);
        }
        return 0;
    }
}

int gfat_volume_info(gfat_t *fs, char *label, size_t label_capacity,
    uint64_t *total_bytes, uint64_t *free_bytes)
{
    uint32_t free_clusters = 0;
    int result;

    if (fs == NULL)
        return -EINVAL;
    if (total_bytes != NULL)
        *total_bytes = (uint64_t)fs->total_clusters * fs->cluster_bytes;
    if (label != NULL && label_capacity > 0) {
        result = volume_label(fs, label, label_capacity);
        if (result != 0 || label[0] == '\0')
            snprintf(label, label_capacity, "%s", gfat_type_name(fs));
    }
    if (free_bytes == NULL)
        return 0;
    if (fs->fs_free_count != 0xFFFFFFFFu) {
        *free_bytes = (uint64_t)fs->fs_free_count * fs->cluster_bytes;
        return 0;
    }
    {
        uint32_t cluster;

        for (cluster = 2; cluster <= fs->max_cluster; cluster++) {
            uint32_t value;

            result = fat_get(fs, cluster, &value);
            if (result != 0)
                return result;
            if (value == 0)
                free_clusters++;
        }
    }
    *free_bytes = (uint64_t)free_clusters * fs->cluster_bytes;
    return 0;
}

static uint32_t dir_parent(gfat_t *fs, uint32_t dir_cluster)
{
    gfat_dir_t dir;
    uint32_t parent = dir_cluster;
    int result;

    if (gfat_dir_open(fs, dir_cluster, &dir) != 0)
        return dir_cluster;
    for (;;) {
        const uint8_t *raw;

        result = dir_next_raw(&dir, &raw);
        if (result <= 0)
            break;
        if (raw[0] == 0x00)
            break;
        if (raw[0] == 0xE5 || raw[11] == GFAT_ATTR_LFN)
            continue;
        if (raw[0] == '.' && raw[1] == '.' && raw[2] == ' ') {
            parent = ((uint32_t)le16(raw + 20) << 16) | le16(raw + 26);
            break;
        }
    }
    if (parent == 0)
        parent = fs->fat_bits == 32 ? fs->root_cluster : GFAT_ROOT;
    return parent;
}

int gfat_lookup(gfat_t *fs, uint32_t start_cluster, const char *path,
    gfat_dirent_t *entry)
{
    uint32_t cluster = start_cluster;
    const char *cursor = path;
    int result;

    if (fs == NULL || path == NULL || entry == NULL)
        return -EINVAL;
    while (*cursor == ' ')
        cursor++;
    if (path[0] == '/' || *cursor == '\0')
        cluster = GFAT_ROOT;
    while (*cursor != '\0') {
        char part[GFAT_NAME_MAX];
        size_t length = 0;
        gfat_dirent_t current;

        while (*cursor == '/')
            cursor++;
        if (*cursor == '\0')
            break;
        while (cursor[length] != '\0' && cursor[length] != '/')
            length++;
        if (length >= sizeof(part))
            return -ENAMETOOLONG;
        memcpy(part, cursor, length);
        part[length] = '\0';
        cursor += length;
        if (strcmp(part, ".") == 0)
            continue;
        if (strcmp(part, "..") == 0) {
            cluster = dir_parent(fs, cluster);
            continue;
        }
        result = gfat_dir_find(fs, cluster, part, &current);
        if (result != 0)
            return result;
        if (*cursor == '\0') {
            *entry = current;
            return 0;
        }
        if ((current.attr & GFAT_ATTR_DIRECTORY) == 0)
            return -ENOTDIR;
        cluster = current.first_cluster != 0 ? current.first_cluster :
            (fs->fat_bits == 32 ? fs->root_cluster : GFAT_ROOT);
    }
    return -ENOENT;
}

int gfat_sync(gfat_t *fs)
{
    int result;

    if (fs == NULL)
        return -EINVAL;
    if (fs->io_error != 0)
        return fs->io_error;
    result = fsinfo_save(fs);
    if (result != 0)
        return result;
    fs->dirty = 0;
    return 0;
}

int gfat_create(gfat_t *fs, uint32_t dir_cluster, const char *name,
    int directory, gfat_dirent_t *entry)
{
    gfat_dirent_t existing;
    uint32_t first_cluster = 0;
    int result;

    if (fs == NULL || name == NULL || name[0] == '\0')
        return -EINVAL;
    if (!fs->writable)
        return -EROFS;
    result = gfat_dir_find(fs, dir_cluster, name, &existing);
    if (result == 0)
        return -EEXIST;
    if (result != -ENOENT)
        return result;
    if (directory) {
        result = chain_alloc(fs, &first_cluster);
        if (result != 0)
            return result;
    }
    result = dir_add_entry(fs, dir_cluster, name,
        directory ? GFAT_ATTR_DIRECTORY : GFAT_ATTR_ARCHIVE, first_cluster, 0,
        entry);
    if (result != 0) {
        if (first_cluster != 0)
            chain_free(fs, first_cluster, NULL);
        return result;
    }
    if (directory)
        return dir_init_dot(fs, first_cluster, dir_cluster);
    return 0;
}

int gfat_remove(gfat_t *fs, uint32_t dir_cluster, const char *name)
{
    gfat_dirent_t entry;
    gfat_dir_t dir;
    int result;

    if (fs == NULL || name == NULL || name[0] == '\0')
        return -EINVAL;
    if (!fs->writable)
        return -EROFS;
    result = dir_find_entry(fs, dir_cluster, name, &entry, &dir);
    if (result != 0)
        return result;
    if ((entry.attr & GFAT_ATTR_DIRECTORY) != 0) {
        uint32_t directories = 0;
        uint32_t files = 0;

        result = gfat_dir_count(fs, entry.first_cluster, &directories, &files);
        if (result != 0)
            return result;
        if (directories > 0 || files > 0)
            return -ENOTEMPTY;
    }
    if (entry.first_cluster != 0) {
        result = chain_free(fs, entry.first_cluster, NULL);
        if (result != 0)
            return result;
    }
    return dir_mark_deleted(fs, &dir);
}

int gfat_rename(gfat_t *fs, uint32_t dir_cluster, const char *from,
    const char *to)
{
    gfat_dirent_t entry;
    gfat_dirent_t existing;
    gfat_dir_t dir;
    uint8_t raw_entry[32];
    uint8_t old_short[11];
    uint8_t new_short[11];
    uint32_t new_lfn_count;
    uint32_t old_lfn_count;
    unsigned sequence;
    int same_short = 0;
    int result;

    if (fs == NULL || from == NULL || to == NULL || to[0] == '\0')
        return -EINVAL;
    if (!fs->writable)
        return -EROFS;
    if (strcmp(from, to) == 0)
        return 0;
    if (strchr(to, '/') != NULL)
        return -EINVAL;
    result = dir_find_entry(fs, dir_cluster, from, &entry, &dir);
    if (result != 0)
        return result;
    result = gfat_dir_find(fs, dir_cluster, to, &existing);
    if (result == 0) {
        /* Se o "conflito" e' a propria entrada (nome igual a menos de caixa),
         * trata-se de uma renomeacao de caixa e nao de uma colisao. */
        if (existing.entry_lba != entry.entry_lba ||
            existing.entry_offset != entry.entry_offset)
            return -EEXIST;
    } else if (result != -ENOENT) {
        return result;
    }
    result = entry_read(fs, entry.entry_lba, entry.entry_offset, raw_entry);
    if (result != 0)
        return result;
    memcpy(old_short, raw_entry, 11);
    for (sequence = 0;; sequence++) {
        short_name_build(to, sequence, new_short);
        if (memcmp(new_short, old_short, 11) == 0) {
            same_short = 1;
            break;
        }
        if (short_name_unique(fs, dir_cluster, new_short))
            break;
        if (sequence > 99)
            return -EEXIST;
    }
    new_lfn_count = ((uint32_t)strlen(to) + 12) / 13;
    old_lfn_count = dir.group_entries;
    if (same_short && new_lfn_count == old_lfn_count && new_lfn_count > 0 &&
        dir.group_offset + new_lfn_count * GFAT_DIRENT_SIZE <=
            fs->bytes_per_sector) {
        uint8_t sector[GFAT_SECTOR_MAX];
        uint8_t checksum = lfn_checksum(old_short);
        uint32_t index;

        result = raw_read(fs, dir.group_lba, 1, sector);
        if (result != 0)
            return result;
        for (index = 0; index < new_lfn_count; index++) {
            uint8_t raw[32];
            uint32_t order = new_lfn_count - index;

            lfn_entry_build(to, order, order == new_lfn_count, checksum, raw);
            memcpy(sector + dir.group_offset + index * GFAT_DIRENT_SIZE, raw,
                GFAT_DIRENT_SIZE);
        }
        result = raw_write(fs, dir.group_lba, 1, sector);
        forget_sector(fs);
        return result;
    }
    result = dir_add_entry(fs, dir_cluster, to, entry.attr,
        entry.first_cluster, entry.size, NULL);
    if (result != 0)
        return result;
    return dir_mark_deleted(fs, &dir);
}

int gfat_truncate(gfat_t *fs, gfat_dirent_t *entry)
{
    int result;

    if (fs == NULL || entry == NULL)
        return -EINVAL;
    if (!fs->writable)
        return -EROFS;
    if ((entry->attr & GFAT_ATTR_DIRECTORY) != 0)
        return -EISDIR;
    if (entry->first_cluster != 0) {
        result = chain_free(fs, entry->first_cluster, NULL);
        if (result != 0)
            return result;
    }
    entry->first_cluster = 0;
    entry->size = 0;
    return dirent_update(fs, entry);
}

const char *gfat_type_name(const gfat_t *fs)
{
    if (fs == NULL)
        return "FAT?";
    if (fs->fat_bits == 32)
        return "FAT32";
    if (fs->fat_bits == 16)
        return "FAT16";
    return "FAT12";
}

/* @@FIM@@ */
/* ------------------------- Nomes, datas, UTF-8 --------------------------- */

static void fat_time_now(uint16_t *date, uint16_t *time_value)
{
    time_t now = time(NULL);
    struct tm *parts;

    if (now == (time_t)-1) {
        *date = (uint16_t)((1980 - 1980) << 9 | (1 << 5) | 1);
        *time_value = 0;
        return;
    }
    parts = localtime(&now);
    if (parts == NULL || parts->tm_year < 80) {
        *date = (uint16_t)((1 << 5) | 1);
        *time_value = 0;
        return;
    }
    *date = (uint16_t)(((parts->tm_year - 80) << 9) |
        (((parts->tm_mon + 1) & 0x0F) << 5) | (parts->tm_mday & 0x1F));
    *time_value = (uint16_t)(((parts->tm_hour & 0x1F) << 11) |
        ((parts->tm_min & 0x3F) << 5) | ((parts->tm_sec / 2) & 0x1F));
}

static size_t utf8_append(char *buffer, size_t used, size_t capacity,
    uint16_t code)
{
    if (code == 0)
        return used;
    if (code < 0x80) {
        if (used + 1 < capacity)
            buffer[used++] = (char)code;
        return used;
    }
    if (code < 0x800) {
        if (used + 2 < capacity) {
            buffer[used++] = (char)(0xC0 | (code >> 6));
            buffer[used++] = (char)(0x80 | (code & 0x3F));
        }
        return used;
    }
    if (used + 3 < capacity) {
        buffer[used++] = (char)(0xE0 | (code >> 12));
        buffer[used++] = (char)(0x80 | ((code >> 6) & 0x3F));
        buffer[used++] = (char)(0x80 | (code & 0x3F));
    }
    return used;
}

/* Gera o nome 8.3 (sem numero de colisao). sequence=0 => sem "~N". */
static void short_name_number(uint8_t out[11], unsigned sequence);

static void short_name_build(const char *name, unsigned sequence,
    uint8_t out[11])
{
    const char *dot;
    const char *p;
    uint8_t base[8];
    uint8_t ext[3];
    int base_length = 0;
    int ext_length = 0;
    int i;
    int needs_tail = 0;

    memset(out, ' ', 11);
    memset(base, ' ', sizeof(base));
    memset(ext, ' ', sizeof(ext));
    dot = strrchr(name, '.');
    for (i = 0; i < 8 && name[i] != '\0'; i++) {
        unsigned char ch = (unsigned char)name[i];

        if (dot != NULL && name + i >= dot)
            break;
        if (ch == ' ' || ch == '.') {
            needs_tail = 1;
            continue;
        }
        if (!name_char_allowed(ch)) {
            base[base_length++] = '_';
            needs_tail = 1;
            continue;
        }
        if (ch >= 'a' && ch <= 'z')
            ch = (unsigned char)(ch - 'a' + 'A');
        base[base_length++] = ch;
    }
    if (name[0] == '\0')
        base[base_length++] = '_';
    if (base_length == 0) {
        base[base_length++] = '_';
        needs_tail = 1;
    }
    /* O nome curto tem de levar "~N" quando houve truncagem: base com mais de
     * 8 caracteres ou extensao com mais de 3. */
    {
        size_t base_source = dot != NULL ? (size_t)(dot - name) : strlen(name);
        size_t ext_source = dot != NULL ? strlen(dot + 1) : 0;

        if (base_source > 8 || ext_source > 3)
            needs_tail = 1;
    }
    if (dot != NULL) {
        for (p = dot + 1; *p != '\0' && ext_length < 3; p++) {
            unsigned char ch = (unsigned char)*p;

            if (!name_char_allowed(ch)) {
                ext[ext_length++] = '_';
                continue;
            }
            if (ch >= 'a' && ch <= 'z')
                ch = (unsigned char)(ch - 'a' + 'A');
            ext[ext_length++] = ch;
        }
    }
    memcpy(out, base, 8);
    memcpy(out + 8, ext, 3);
    if (sequence > 0 || needs_tail)
        short_name_number(out, sequence > 0 ? sequence : 1);
}

static void short_name_number(uint8_t out[11], unsigned sequence)
{
    char tail[8];
    int length;

    if (sequence == 0)
        return;
    snprintf(tail, sizeof(tail), "~%u", sequence % 100);
    length = (int)strlen(tail);
    if (length > 7)
        length = 7;
    memcpy(out + 8 - length, tail, (size_t)length);
}

static void short_name_text(const uint8_t short_name[11], char out[13])
{
    int base = 8;
    int ext = 3;
    int i;
    size_t used = 0;

    while (base > 0 && short_name[base - 1] == ' ')
        base--;
    while (ext > 0 && short_name[8 + ext - 1] == ' ')
        ext--;
    for (i = 0; i < base && used + 1 < 13; i++)
        out[used++] = (char)short_name[i];
    if (ext > 0 && used + 1 < 13)
        out[used++] = '.';
    for (i = 0; i < ext && used + 1 < 13; i++)
        out[used++] = (char)short_name[8 + i];
    out[used] = '\0';
}

static uint8_t lfn_checksum(const uint8_t short_name[11])
{
    uint8_t sum = 0;
    int i;

    for (i = 0; i < 11; i++)
        sum = (uint8_t)(((sum & 1) << 7) + (sum >> 1) + short_name[i]);
    return sum;
}

static int name_char_allowed(unsigned char ch)
{
    if (ch >= 'A' && ch <= 'Z')
        return 1;
    if (ch >= 'a' && ch <= 'z')
        return 1;
    if (ch >= '0' && ch <= '9')
        return 1;
    if (ch >= 0x80)
        return 1; /* o nome longo aguenta UTF-8 */
    if (strchr("$%'-_@~`!(){}^#&", ch) != NULL)
        return 1;
    return 0;
}




/* ====================== Estado do volume (o que o Windows ve) =============
 *
 * O Windows 10 corre o chkdsk quando a FAT[1] diz "sujo" e repara tudo o que
 * nao bate: cadeias com mais/menos clusters do que o tamanho, clusters
 * alocados fora de qualquer cadeia (.CHK), FAT#1 diferente da FAT#0 e FSInfo a
 * mentir. Estas rotinas dizem -- sem escrever nada -- o que ele vai encontrar,
 * para a sonda provar o estado real do volume e para o desktop marcar o volume
 * como limpo antes de o utilizador o levar ao Windows.
 */
#define GFAT_STATUS_FAT_SECTORS 4096u  /* tecto da comparacao FAT#1 vs FAT#0 */

typedef struct {
    uint8_t *bits;
    uint32_t max_cluster;
} gfat_map_t;

static int map_init(gfat_map_t *map, uint32_t max_cluster)
{
    size_t bytes = ((size_t)max_cluster / 8) + 1;

    map->bits = (uint8_t *)calloc(bytes, 1);
    map->max_cluster = max_cluster;
    return map->bits == NULL ? -ENOMEM : 0;
}

static void map_free(gfat_map_t *map)
{
    if (map->bits != NULL)
        free(map->bits);
    map->bits = NULL;
}

static void map_set(gfat_map_t *map, uint32_t cluster)
{
    if (cluster <= map->max_cluster)
        map->bits[cluster / 8] |= (uint8_t)(1u << (cluster % 8));
}

static int map_test(const gfat_map_t *map, uint32_t cluster)
{
    if (cluster > map->max_cluster)
        return 1;
    return (map->bits[cluster / 8] & (1u << (cluster % 8))) != 0;
}

/* Percorre a cadeia, marca os clusters e devolve quantos tem. */
static uint32_t status_chain(gfat_t *fs, gfat_map_t *map, uint32_t first)
{
    uint32_t cluster = first;
    uint32_t count = 0;
    uint32_t limit = fs->total_clusters + 2;
    uint32_t eoc;
    uint32_t bad;

    fat_chain_flags(fs, &eoc, &bad);
    (void)eoc;
    while (cluster_valid(fs, cluster) && limit-- > 0) {
        uint32_t next;

        if (map_test(map, cluster))
            break;              /* ciclo ou cluster partilhado */
        map_set(map, cluster);
        count++;
        if (fat_get(fs, cluster, &next) != 0)
            break;
        if (fat_is_eoc(fs, next) || next == bad)
            break;
        cluster = next;
    }
    return count;
}
static void status_dir(gfat_t *fs, gfat_map_t *map, uint32_t cluster,
    gfat_status_t *out, int depth)
{
    gfat_dir_t dir;
    gfat_dirent_t entry;

    if (depth > 16)
        return;
    if (cluster == GFAT_ROOT) {
        /* A raiz FAT32 tem cadeia propria; a FAT12/16 usa setor fixo. */
        if (fs->fat_bits == 32 && fs->root_cluster >= 2)
            (void)status_chain(fs, map, fs->root_cluster);
    } else {
        (void)status_chain(fs, map, cluster);
    }
    if (gfat_dir_open(fs, cluster, &dir) != 0)
        return;
    while (gfat_dir_next(&dir, &entry) == 1) {
        uint32_t clusters;
        uint32_t need;

        if ((entry.attr & GFAT_ATTR_DIRECTORY) != 0) {
            status_dir(fs, map, entry.first_cluster, out, depth + 1);
            continue;
        }
        if ((entry.attr & GFAT_ATTR_VOLUME_ID) != 0)
            continue;
        out->files++;
        if (entry.size == 0) {
            if (entry.first_cluster != 0)
                out->bad_chains++;
            continue;
        }
        clusters = status_chain(fs, map, entry.first_cluster);
        need = (entry.size + fs->cluster_bytes - 1) / fs->cluster_bytes;
        if (clusters != need)
            out->bad_chains++;
    }
}

/* Compara a FAT#1 com a FAT#0 (com tecto: nao vale varrer 8 MB por gravacao). */
static int status_fat_mirror(gfat_t *fs)
{
    uint32_t sectors = fs->fat_sectors;
    uint8_t *a;
    uint8_t *b;
    uint32_t index;
    int result = 0;

    if (fs->num_fats < 2 || sectors == 0)
        return -1;
    if (sectors > GFAT_STATUS_FAT_SECTORS)
        sectors = GFAT_STATUS_FAT_SECTORS;
    a = (uint8_t *)malloc(fs->bytes_per_sector);
    b = (uint8_t *)malloc(fs->bytes_per_sector);
    if (a == NULL || b == NULL) {
        free(a);
        free(b);
        return -1;
    }
    for (index = 0; index < sectors; index++) {
        if (raw_read(fs, fs->fat_lba + index, 1, a) != 0 ||
            raw_read(fs, fs->fat_lba + fs->fat_sectors + index, 1, b) != 0) {
            result = -1;
            break;
        }
        if (memcmp(a, b, fs->bytes_per_sector) != 0) {
            result = 1;
            break;
        }
    }
    free(a);
    free(b);
    return result;
}
int gfat_status(gfat_t *fs, gfat_status_t *out)
{
    gfat_map_t map;
    gfat_status_t status;
    uint32_t value;
    uint32_t cluster;
    uint32_t eoc;
    uint32_t bad;
    const uint8_t *info;

    if (fs == NULL || out == NULL)
        return -EINVAL;
    memset(&status, 0, sizeof(status));
    status.fats_differ = -1;
    status.free_fsinfo = 0xFFFFFFFFu;
    if (fat_get_index(fs, 1, &value) == 0) {
        if (fs->fat_bits == 32) {
            status.dirty = (value & 0x08000000u) == 0;
            status.hard_error = (value & 0x04000000u) != 0;
        } else if (fs->fat_bits == 16) {
            status.dirty = (value & 0x8000u) == 0;
            status.hard_error = (value & 0x4000u) != 0;
        } else {
            status.dirty = (value & 0x0800u) == 0;
            status.hard_error = (value & 0x0400u) != 0;
        }
    }
    status.fats_differ = status_fat_mirror(fs);
    if (map_init(&map, fs->max_cluster) != 0)
        return -ENOMEM;
    status_dir(fs, &map, GFAT_ROOT, &status, 0);
    fat_chain_flags(fs, &eoc, &bad);
    for (cluster = 2; cluster <= fs->max_cluster; cluster++) {
        uint32_t next;

        if (fat_get(fs, cluster, &next) != 0)
            continue;
        /* Livre = entrada 0. Tudo o resto (proximo cluster ou EOC) esta em uso:
         * a versao anterior contava o EOC como livre e a contagem nunca batia
         * com o FSInfo. */
        if (next == 0) {
            status.free_fat++;
        } else if (next != bad && !map_test(&map, cluster)) {
            status.lost_clusters++;
        }
    }
    map_free(&map);
    if (fs->fsinfo_lba >= 0 &&
        read_sector(fs, (uint64_t)fs->fsinfo_lba, &info) == 0 &&
        le32(info) == GFAT_FSINFO_LEAD &&
        le32(info + 484) == GFAT_FSINFO_STRUC)
        status.free_fsinfo = le32(info + 488);
    *out = status;
    return 0;
}

/* Limpa o bit de "volume sujo" (e o de erro de disco) em FAT[1]. */
int gfat_mark_clean(gfat_t *fs)
{
    uint32_t value;
    int result;

    if (fs == NULL)
        return -EINVAL;
    if (fs->io_error != 0)
        return fs->io_error;
    if (!fs->writable)
        return -EROFS;
    result = fat_get_index(fs, 1, &value);
    if (result != 0)
        return result;
    if (fs->fat_bits == 32) {
        /* So LIGA o bit de encerrado limpo (ClnShutBit). O bit de erro de
         * disco (HrdErrBit) fica como esta: o Windows e o mkfs.vfat deixam-no
         * a 1 nos volumes sãos (FAT[1] = 0x0FFFFFFF) e os utilitarios recusam
         * um volume onde ele apareca a 0 sem motivo. */
        value |= 0x08000000u;
    } else if (fs->fat_bits == 16) {
        value |= 0x8000u;
    } else {
        value |= 0x0800u;
    }
    result = fat_set_index(fs, 1, value);
    if (result == 0)
        fs->dirty = 1;
    return result;
}

/* ========================= Scandisk (corrigir) ========================= */

/* Copia a FAT#0 para as restantes (a FAT32 tem duas e o espelho e obrigatorio). */
static int fat_mirror_copy(gfat_t *fs)
{
    uint8_t *buffer;
    uint32_t index;
    uint32_t fat;

    if (fs->num_fats < 2 || fs->fat_sectors == 0)
        return 0;
    buffer = (uint8_t *)malloc(fs->bytes_per_sector);
    if (buffer == NULL)
        return -ENOMEM;
    for (index = 0; index < fs->fat_sectors; index++) {
        int result = raw_read(fs, fs->fat_lba + index, 1, buffer);

        if (result != 0) {
            free(buffer);
            return result;
        }
        for (fat = 1; fat < fs->num_fats; fat++) {
            result = raw_write(fs, fs->fat_lba +
                (uint64_t)fat * fs->fat_sectors + index, 1, buffer);
            if (result != 0) {
                free(buffer);
                return result;
            }
        }
    }
    free(buffer);
    forget_sector(fs);
    return 0;
}

/*
 * Repoe FAT[1] no valor canonico do volume: 0x0FFFFFFF (FAT32), 0xFFFF (FAT16)
 * ou 0xFFF (FAT12). E o valor que o mkfs.vfat e o Windows escrevem: tem o bit
 * de encerrado limpo (ClnShut) posto e o de erro de disco (HrdErr) TAMBEM --
 * nos volumes saos esse bit esta sempre a 1, e "limpar" os bits reservados faz
 * o mtools recusar a FAT ("Initial bytes of fat is not 0xff").
 */
static int fat_state_fix(gfat_t *fs, gfat_repair_t *report)
{
    uint32_t value;
    uint32_t canonical;
    uint32_t clean_bit;
    int result;

    if (fs->fat_bits == 32) {
        canonical = 0x0FFFFFFFu;
        clean_bit = 0x08000000u;
    } else if (fs->fat_bits == 16) {
        canonical = 0xFFFFu;
        clean_bit = 0x8000u;
    } else {
        canonical = 0xFFFu;
        clean_bit = 0x0800u;
    }
    result = fat_get_index(fs, 1, &value);
    if (result != 0)
        return result;
    if ((value & clean_bit) == 0)
        report->clean_bit_fixed = 1;
    if (value == canonical)
        return 0;
    report->state_fixed = 1;
    result = fat_set_index(fs, 1, canonical);
    if (result == 0)
        fs->dirty = 1;
    return result;
}

/*
 * Devolve a FAT os clusters alocados que nenhuma cadeia usa. A marca dos usados
 * vem do mesmo varrimento da arvore que o gfat_status faz (status_dir), o que
 * garante que "perdido" quer dizer a mesma coisa no relatorio e na correcao.
 */
static int repair_free_lost(gfat_t *fs, uint32_t *freed)
{
    gfat_map_t map;
    gfat_status_t mark;
    uint32_t cluster;
    uint32_t next;
    uint32_t eoc;
    uint32_t bad;
    int result = 0;

    *freed = 0;
    memset(&mark, 0, sizeof(mark));
    if (map_init(&map, fs->max_cluster) != 0)
        return -ENOMEM;
    status_dir(fs, &map, GFAT_ROOT, &mark, 0);
    fat_chain_flags(fs, &eoc, &bad);
    (void)eoc;
    for (cluster = 2; cluster <= fs->max_cluster; cluster++) {
        if (fat_get(fs, cluster, &next) != 0)
            continue;
        if (next == 0 || next == bad || map_test(&map, cluster))
            continue;
        result = fat_set(fs, cluster, 0);
        if (result != 0)
            break;
        (*freed)++;
    }
    map_free(&map);
    if (result != 0)
        return result;
    if (*freed > 0 && fs->fs_free_count != 0xFFFFFFFFu) {
        fs->fs_free_count += *freed;
        fs->fsinfo_dirty = 1;
    }
    return 0;
}

/* Recalcula a contagem de livres e o "proximo livre" do FSInfo. */
static int repair_fsinfo(gfat_t *fs, gfat_repair_t *report)
{
    gfat_status_t now;
    uint32_t cluster;
    uint32_t next;
    int result;

    if (fs->fsinfo_lba < 0)
        return 0;
    result = gfat_status(fs, &now);
    if (result != 0)
        return result;
    if (now.free_fsinfo != 0xFFFFFFFFu && now.free_fsinfo == now.free_fat)
        return 0;                    /* a contagem ja bate certo */
    fs->fs_free_count = now.free_fat;
    fs->next_free_hint = 0xFFFFFFFFu;
    for (cluster = 2; cluster <= fs->max_cluster; cluster++) {
        if (fat_get(fs, cluster, &next) == 0 && next == 0) {
            fs->next_free_hint = cluster;
            break;
        }
    }
    fs->fsinfo_dirty = 1;
    report->fsinfo_fixed = 1;
    return 0;
}

int gfat_repair(gfat_t *fs, gfat_repair_t *out)
{
    gfat_status_t before;
    gfat_repair_t report;
    uint32_t freed = 0;
    int result;

    if (fs == NULL)
        return -EINVAL;
    if (!fs->writable)
        return -EROFS;
    memset(&report, 0, sizeof(report));
    result = gfat_status(fs, &before);
    if (result != 0)
        return result;
    report.lost_clusters = before.lost_clusters;
    report.bad_chains = before.bad_chains;
    if (before.fats_differ == 1) {
        result = fat_mirror_copy(fs);
        if (result != 0)
            return result;
        report.mirror_fixed = 1;
    }
    if (before.dirty || before.hard_error) {
        /* O bit de erro de disco nao e um defeito (nos volumes saos esta
         * sempre a 1): fat_state_fix repoe o valor canonico seja qual for. */
        result = fat_state_fix(fs, &report);
        if (result != 0)
            return result;
    }
    result = repair_free_lost(fs, &freed);
    if (result != 0)
        return result;
    report.freed_clusters = freed;
    result = repair_fsinfo(fs, &report);
    if (result != 0)
        return result;
    result = gfat_sync(fs);
    if (result != 0)
        return result;
    if (out != NULL)
        *out = report;
    return 0;
}

/* =========================== Formatar (format) ========================== */

/* Escrita de setores sem volume montado (lseek+write: o MINIX nao tem pwrite). */
static int format_write(int fd, uint64_t lba, uint32_t count,
    const void *buffer, uint32_t bytes_per_sector)
{
    size_t bytes = (size_t)count * bytes_per_sector;
    ssize_t wrote;

    if (lseek(fd, (off_t)(lba * bytes_per_sector), SEEK_SET) < 0)
        return -errno;
    wrote = write(fd, buffer, bytes);
    if (wrote < 0)
        return -errno;
    if ((size_t)wrote != bytes)
        return -EIO;
    return 0;
}

/* Layout do volume (o mesmo calculo do mkfs: a FAT cresce ate estabilizar). */
typedef struct {
    uint32_t bytes_per_sector;
    uint32_t sectors_per_cluster;
    uint32_t reserved;
    uint32_t num_fats;
    uint32_t root_entries;
    uint32_t root_sectors;
    uint32_t fat_sectors;
    uint32_t total_clusters;
} format_layout_t;

static int format_layout(int fat_bits, uint64_t total_sectors,
    uint32_t bytes_per_sector, uint32_t sectors_per_cluster,
    format_layout_t *layout);

/* Setores por cluster preferidos (a tabela que o mkfs.vfat usa). */
static uint32_t format_cluster_sectors(uint64_t total_sectors,
    uint32_t bytes_per_sector, int fat_bits)
{
    uint64_t megabytes = total_sectors * bytes_per_sector / (1024 * 1024);

    if (fat_bits == 12)
        return 1;
    if (fat_bits == 16) {
        if (megabytes <= 128)
            return 2;
        if (megabytes <= 256)
            return 4;
        if (megabytes <= 512)
            return 8;
        if (megabytes <= 1024)
            return 16;
        if (megabytes <= 2048)
            return 32;
        return 64;
    }
    if (megabytes <= 260)
        return 1;
    if (megabytes <= 8192)
        return 8;
    if (megabytes <= 16384)
        return 16;
    if (megabytes <= 32768)
        return 32;
    return 64;
}

/*
 * Setores por cluster que cabem na gama de clusters do tipo (FAT12 < 4085,
 * FAT16 < 65525, FAT32 >= 65525). Comeca no valor preferido da tabela e so
 * sobe se a contagem nao couber -- um volume formatado com um BPB fora da gama
 * e recusado pelo Windows, que o volta a formatar.
 */
static int format_pick_spc(uint64_t total_sectors, uint32_t bytes_per_sector,
    int fat_bits, format_layout_t *layout)
{
    static const uint32_t candidates[] = { 1, 2, 4, 8, 16, 32, 64, 128 };
    uint32_t preferred = format_cluster_sectors(total_sectors,
        bytes_per_sector, fat_bits);
    size_t index;
    int pass;

    for (pass = 0; pass < 2; pass++) {
        for (index = 0; index < sizeof(candidates) / sizeof(candidates[0]);
            index++) {
            uint32_t spc = candidates[index];
            int fits;

            if (pass == 0 ? spc < preferred : spc >= preferred)
                continue;
            if (format_layout(fat_bits, total_sectors, bytes_per_sector, spc,
                    layout) != 0)
                continue;
            if (fat_bits == 12)
                fits = layout->total_clusters < 4085;
            else if (fat_bits == 16)
                fits = layout->total_clusters >= 4085 &&
                    layout->total_clusters < 65525;
            else
                fits = layout->total_clusters >= 65525;
            if (fits)
                return 0;
        }
    }
    return -EINVAL;
}

/*
 * Escolha do tipo e do tamanho do cluster. Tipo pedido pelo utilizador fica;
 * sem tipo, escolhe-se o mais pequeno que serve e que faz sentido para o
 * tamanho (FAT12 so ate 2 MB, FAT16 ate 512 MB) -- e o que se espera de um
 * pendrive.
 */
static int format_choose(uint64_t total_sectors, uint32_t bytes_per_sector,
    int wanted_bits, uint32_t wanted_spc, int *bits_out, uint32_t *spc_out,
    format_layout_t *layout)
{
    static const int order[] = { 12, 16, 32 };
    size_t index;

    if (wanted_bits != 0 && wanted_spc != 0) {
        *bits_out = wanted_bits;
        *spc_out = wanted_spc;
        return format_layout(wanted_bits, total_sectors, bytes_per_sector,
            wanted_spc, layout);
    }
    if (wanted_bits != 0) {
        if (format_pick_spc(total_sectors, bytes_per_sector, wanted_bits,
                layout) != 0)
            return -EINVAL;
        *bits_out = wanted_bits;
        *spc_out = layout->sectors_per_cluster;
        return 0;
    }
    for (index = 0; index < sizeof(order) / sizeof(order[0]); index++) {
        uint64_t bytes = total_sectors * bytes_per_sector;

        if (order[index] == 12 && bytes > (uint64_t)2 * 1024 * 1024)
            continue;
        if (order[index] == 16 && bytes > (uint64_t)512 * 1024 * 1024)
            continue;
        if (wanted_spc != 0) {
            if (format_layout(order[index], total_sectors, bytes_per_sector,
                    wanted_spc, layout) != 0)
                continue;
            *bits_out = order[index];
            *spc_out = wanted_spc;
            return 0;
        }
        if (format_pick_spc(total_sectors, bytes_per_sector, order[index],
                layout) == 0) {
            *bits_out = order[index];
            *spc_out = layout->sectors_per_cluster;
            return 0;
        }
    }
    return -EINVAL;
}

/* @@FAT_ADD@@ */

static int format_layout(int fat_bits, uint64_t total_sectors,
    uint32_t bytes_per_sector, uint32_t sectors_per_cluster,
    format_layout_t *layout)
{
    uint32_t fat_sectors = 1;
    uint32_t round = fat_bits == 12 ? 2 : 1;   /* FAT12: 1.5 bytes/entrada */

    if (total_sectors < 64 || bytes_per_sector < 512)
        return -EINVAL;
    memset(layout, 0, sizeof(*layout));
    layout->bytes_per_sector = bytes_per_sector;
    layout->sectors_per_cluster = sectors_per_cluster;
    layout->num_fats = 2;
    layout->reserved = fat_bits == 32 ? 32 : 1;
    layout->root_entries = fat_bits == 32 ? 0 : 512;
    layout->root_sectors =
        (layout->root_entries * 32 + bytes_per_sector - 1) / bytes_per_sector;
    for (;;) {
        uint64_t data = total_sectors - layout->reserved -
            (uint64_t)layout->num_fats * fat_sectors - layout->root_sectors;
        uint64_t clusters = data / sectors_per_cluster;
        uint64_t bytes;
        uint32_t needed;

        if (clusters < 2)
            return -ENOSPC;
        bytes = fat_bits == 12 ? (clusters + 2) * 3 / 2 :
            (clusters + 2) * (uint64_t)(fat_bits / 8);
        needed = (uint32_t)((bytes + bytes_per_sector - 1) /
            bytes_per_sector);
        if (needed < 1)
            needed = 1;
        needed = (needed + round - 1) / round * round;
        /*
         * A FAT nunca encolhe. Encolher faz o calculo oscilar (uma FAT maior
         * da menos clusters, que dao uma FAT menor, que da mais clusters...): no
         * FAT32 de 64 MB ficava a saltar entre 1008 e 1009 setores para sempre.
         */
        if (needed <= fat_sectors) {
            layout->fat_sectors = fat_sectors;
            layout->total_clusters = (uint32_t)((total_sectors -
                layout->reserved - (uint64_t)layout->num_fats * fat_sectors -
                layout->root_sectors) / sectors_per_cluster);
            return 0;
        }
        fat_sectors = needed;
        if (fat_sectors > total_sectors / 4)
            return -ENOSPC;
    }
}

int gfat_format(int fd, uint64_t total_sectors, const gfat_format_t *options)
{
    gfat_format_t defaults;
    format_layout_t layout;
    uint8_t *boot;
    uint8_t *fsinfo;
    uint8_t *zeros;
    uint32_t bytes_per_sector;
    uint32_t sectors_per_cluster;
    uint32_t volume_id;
    uint32_t fat_lba;
    uint32_t data_lba;
    char label[12];
    int fat_bits;
    int result = 0;
    size_t i;

    if (fd < 0 || total_sectors == 0)
        return -EINVAL;
    memset(&defaults, 0, sizeof(defaults));
    if (options == NULL)
        options = &defaults;
    bytes_per_sector = options->bytes_per_sector != 0 ?
        options->bytes_per_sector : 512;
    if (bytes_per_sector < 512 || bytes_per_sector > GFAT_SECTOR_MAX ||
        (bytes_per_sector & (bytes_per_sector - 1)) != 0)
        return -EINVAL;
    fat_bits = options->fat_bits;
    if (fat_bits != 0 && fat_bits != 12 && fat_bits != 16 && fat_bits != 32)
        return -EINVAL;
    if (options->sectors_per_cluster != 0 &&
        (options->sectors_per_cluster > 128 ||
        (options->sectors_per_cluster &
        (options->sectors_per_cluster - 1)) != 0))
        return -EINVAL;
    result = format_choose(total_sectors, bytes_per_sector, fat_bits,
        options->sectors_per_cluster, &fat_bits, &sectors_per_cluster,
        &layout);
    if (result != 0)
        return result;
    /* O tipo tem de servir a contagem de clusters: um BPB com a contagem fora
     * da gama do tipo e recusado pelo Windows (que formata de novo). */
    if (fat_bits == 32 && layout.total_clusters < 65525)
        return -EINVAL;
    if (fat_bits == 16 &&
        (layout.total_clusters < 4085 || layout.total_clusters >= 65525))
        return -EINVAL;
    if (fat_bits == 12 && layout.total_clusters >= 4085)
        return -EINVAL;
    volume_id = options->volume_id;
    if (volume_id == 0)
        volume_id = (uint32_t)(total_sectors * 2654435761u) ^ 0x4754524Eu;
    if (options->label[0] != '\0')
        snprintf(label, sizeof(label), "%s", options->label);
    else
        snprintf(label, sizeof(label), "GIROTRON");
    for (i = strlen(label); i < 11; i++)
        label[i] = ' ';
    label[11] = '\0';
    boot = (uint8_t *)calloc(1, bytes_per_sector);
    fsinfo = (uint8_t *)calloc(1, bytes_per_sector);
    zeros = (uint8_t *)calloc(1, bytes_per_sector);
    if (boot == NULL || fsinfo == NULL || zeros == NULL) {
        free(boot);
        free(fsinfo);
        free(zeros);
        return -ENOMEM;
    }
    /* ---- setor de arranque ---- */
    boot[0] = 0xEB;
    boot[1] = 0x58;
    boot[2] = 0x90;
    memcpy(boot + 3, "MSWIN4.1", 8);
    put16(boot + 11, (uint16_t)bytes_per_sector);
    boot[13] = (uint8_t)sectors_per_cluster;
    put16(boot + 14, (uint16_t)layout.reserved);
    boot[16] = (uint8_t)layout.num_fats;
    put16(boot + 17, (uint16_t)layout.root_entries);
    if (fat_bits != 32 && total_sectors < 0x10000u)
        put16(boot + 19, (uint16_t)total_sectors);
    put16(boot + 21, 0xF8);                  /* media: disco fixo */
    if (fat_bits != 32)
        put16(boot + 22, (uint16_t)layout.fat_sectors);
    put16(boot + 24, 63);                    /* setores por pista */
    put16(boot + 26, 255);                   /* cabecas */
    put32(boot + 28, 0);                     /* setores escondidos */
    if (fat_bits != 32 || total_sectors >= 0x10000u)
        put32(boot + 32, (uint32_t)total_sectors);
    if (fat_bits == 32) {
        put32(boot + 36, layout.fat_sectors);
        put16(boot + 40, 0);                 /* ambas as FATs ativas */
        put16(boot + 42, 0);                 /* versao 0.0 */
        put32(boot + 44, 2);                 /* cluster raiz */
        put16(boot + 48, 1);                 /* FSInfo */
        put16(boot + 50, 6);                 /* copia do setor de arranque */
        boot[64] = 0x80;                     /* unidade */
        boot[66] = 0x29;                     /* assinatura estendida */
        put32(boot + 67, volume_id);
        memcpy(boot + 71, label, 11);
        memcpy(boot + 82, "FAT32   ", 8);
    } else {
        boot[36] = 0x80;
        boot[38] = 0x29;
        put32(boot + 39, volume_id);
        memcpy(boot + 43, label, 11);
        memcpy(boot + 54, fat_bits == 16 ? "FAT16   " : "FAT12   ", 8);
    }
    boot[510] = 0x55;
    boot[511] = 0xAA;
    if (fat_bits == 32) {
        put32(fsinfo, GFAT_FSINFO_LEAD);
        put32(fsinfo + 484, GFAT_FSINFO_STRUC);
        put32(fsinfo + 488, layout.total_clusters - 1);  /* a raiz ocupa 1 */
        put32(fsinfo + 492, 3);
        fsinfo[510] = 0x55;
        fsinfo[511] = 0xAA;
    }
    /* ---- area reservada: boot, FSInfo e as duas copias ---- */
    for (i = 0; i < layout.reserved; i++) {
        const uint8_t *source = zeros;

        if (i == 0)
            source = boot;
        else if (fat_bits == 32 && i == 1)
            source = fsinfo;
        else if (fat_bits == 32 && i == 6)
            source = boot;
        else if (fat_bits == 32 && i == 7)
            source = fsinfo;
        result = format_write(fd, i, 1, source, bytes_per_sector);
        if (result != 0)
            goto done;
    }
    fat_lba = layout.reserved;
    /* ---- FATs a zero ---- */
    for (i = 0; i < layout.num_fats && result == 0; i++) {
        uint32_t index;

        for (index = 0; index < layout.fat_sectors; index++) {
            result = format_write(fd, fat_lba + (uint64_t)i *
                layout.fat_sectors + index, 1, zeros, bytes_per_sector);
            if (result != 0)
                break;
        }
    }
    if (result != 0)
        goto done;
    /* ---- entradas 0/1 de cada FAT (e 2 = raiz, no FAT32) ---- */
    if (fat_bits == 32) {
        put32(zeros, 0x0FFFFFF8u);
        put32(zeros + 4, 0x0FFFFFFFu);
        put32(zeros + 8, 0x0FFFFFFFu);   /* cluster 2 = diretorio raiz */
    } else if (fat_bits == 16) {
        put16(zeros, 0xFFF8u);
        put16(zeros + 2, 0xFFFFu);
    } else {
        zeros[0] = 0xF8;
        zeros[1] = 0xFF;
        zeros[2] = 0xFF;
    }
    for (i = 0; i < layout.num_fats; i++) {
        result = format_write(fd, fat_lba + (uint64_t)i * layout.fat_sectors,
            1, zeros, bytes_per_sector);
        if (result != 0)
            goto done;
    }
    data_lba = layout.reserved + layout.num_fats * layout.fat_sectors;
    /* ---- diretorio raiz ---- */
    memset(zeros, 0, bytes_per_sector);
    if (fat_bits == 32) {
        /* A entrada 2 da FAT (raiz) ja foi escrita com as entradas 0/1; aqui
         * so se limpa o cluster da raiz. */
        uint32_t index;

        for (index = 0; index < sectors_per_cluster; index++) {
            result = format_write(fd, data_lba + index, 1, zeros,
                bytes_per_sector);
            if (result != 0)
                goto done;
        }
    } else {
        uint32_t index;

        for (index = 0; index < layout.root_sectors; index++) {
            result = format_write(fd, data_lba + index, 1, zeros,
                bytes_per_sector);
            if (result != 0)
                goto done;
        }
    }
    /* ---- etiqueta do volume no diretorio raiz (entrada 0x08) ---- */
    {
        uint8_t entry[GFAT_SECTOR_MAX];

        memset(entry, 0, sizeof(entry));
        memcpy(entry, label, 11);
        entry[11] = GFAT_ATTR_VOLUME_ID;
        result = format_write(fd, data_lba, 1, entry, bytes_per_sector);
        if (result != 0)
            goto done;
    }
    /* O que ficou no disco e que conta: se nao montar, nao vale anunciar um
     * volume formatado. */
    {
        gfat_t check;
        int mounted;

        memset(&check, 0, sizeof(check));
        mounted = gfat_mount(&check, fd, 1, total_sectors);
        if (mounted != 0) {
            result = mounted;
            goto done;
        }
        if (check.fat_bits != fat_bits)
            result = -EINVAL;
        gfat_unmount(&check);
        if (result != 0)
            goto done;
    }
    result = 0;
done:
    free(boot);
    free(fsinfo);
    free(zeros);
    return result;
}
