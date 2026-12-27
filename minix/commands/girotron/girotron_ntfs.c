/*
 * girotron_ntfs - implementacao (o contrato esta em girotron_ntfs.h).
 *
 * Estruturas e offsets seguem a documentacao do driver NTFS do KolibriOS
 * (kenel/trunk/fs/ntfs.inc), que e a referencia usada neste projeto: de la
 * vieram os nomes de campo e os filtros de listagem (namespace DOS 8.3 e
 * registos de sistema).
 */

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "girotron_ntfs.h"

/* Rasto opcional da escrita/diagnostico (compilar com -DGNTFS_DEBUG_WRITE). */
#ifdef GNTFS_DEBUG_WRITE
#define GNTFS_TRACE(...) fprintf(stderr, "GNTFS: " __VA_ARGS__)
#else
#define GNTFS_TRACE(...) do { } while (0)
#endif

#define GNTFS_FIXUP_STRIDE 512
#define GNTFS_RECORD_MIN 512u
#define GNTFS_RECORD_MAX 65536u
#define GNTFS_INDEX_MIN 512u
#define GNTFS_INDEX_MAX 65536u

/* --------------------------------------------------------------------------
 * Ajudantes de leitura
 * ------------------------------------------------------------------------ */

static uint16_t
gntfs_le16(const uint8_t *p)
{
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t
gntfs_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
        ((uint32_t)p[3] << 24);
}

static uint64_t
gntfs_le64(const uint8_t *p)
{
    return (uint64_t)gntfs_le32(p) | ((uint64_t)gntfs_le32(p + 4) << 32);
}

static void
gntfs_put16(uint8_t *p, uint16_t value)
{
    p[0] = (uint8_t)(value & 0xff);
    p[1] = (uint8_t)(value >> 8);
}

static int
gntfs_power_of_two(uint32_t value)
{
    return value != 0 && (value & (value - 1)) == 0;
}

/* --------------------------------------------------------------------------
 * Diagnostico: porque falhou a ultima escrita.
 *
 * O Eolita mostra este texto ao utilizador. Sem ele, uma recusa da biblioteca
 * chega ao ecra como "erro -95", que nao ajuda ninguem -- e foi o que
 * aconteceu no primeiro ensaio em disco real, em que o F8 nao ativava a
 * escrita e nao havia forma de saber o motivo.
 * ------------------------------------------------------------------------ */

static const char *
gntfs_code_text(int code)
{
    switch (code) {
    case 0:
        return "ok";
    case -EROFS:
        return "volume em somente leitura (NTFS precisa do F8 no Eolita)";
    case -ENOSPC:
        return "sem espaco: clusters livres do volume ou indice do diretorio";
    case -ENOTSUP:
        return "operacao nao suportada nesta versao (indice com varias folhas, "
            "$ATTRIBUTE_LIST ou atributo comprimido)";
    case -ERANGE:
        return "valor/numero de corridas acima do limite desta versao (64)";
    case -ENOMEM:
        return "sem memoria para os buffers de escrita";
    case -EIO:
        return "erro de E/S no dispositivo";
    case -ENOENT:
        return "entrada nao encontrada";
    case -EEXIST:
        return "ja existe uma entrada com esse nome";
    case -EISDIR:
        return "e um diretorio";
    case -ENOTEMPTY:
        return "o diretorio nao esta vazio";
    case -EINVAL:
        return "pedido invalido";
    case -EACCES:
        return "sem permissao de escrita no dispositivo";
    default:
        return "erro nao classificado";
    }
}

/* Guarda o motivo exato (o primeiro, que e o que esta mais perto da causa). */
static int
gntfs_fail(gntfs_t *fs, int code, const char *reason)
{
    if (fs != NULL && code < 0) {
        fs->last_error = code;
        if (reason != NULL)
            snprintf(fs->reason, sizeof(fs->reason), "%s", reason);
    }
    return code;
}

/* Limpa o diagnostico antes de uma operacao de escrita. */
static void
gntfs_reason_clear(gntfs_t *fs)
{
    if (fs != NULL) {
        fs->last_error = 0;
        fs->reason[0] = '\0';
    }
}

/* Fecha uma operacao: se ninguem disse o motivo, deduz-se do codigo. */
static int
gntfs_reason_close(gntfs_t *fs, int code)
{
    if (fs != NULL && code < 0 && fs->reason[0] == '\0') {
        fs->last_error = code;
        snprintf(fs->reason, sizeof(fs->reason), "%s",
            gntfs_code_text(code));
    }
    return code;
}

const char *
gntfs_last_error(const gntfs_t *fs)
{
    if (fs == NULL || fs->last_error == 0)
        return "";
    return fs->reason;
}

const char *
gntfs_error_name(int code)
{
    switch (code) {
    case 0:
        return "ok";
    case -EROFS:
        return "EROFS";
    case -ENOSPC:
        return "ENOSPC";
    case -ENOTSUP:
        return "ENOTSUP";
    case -ERANGE:
        return "ERANGE";
    case -ENOMEM:
        return "ENOMEM";
    case -EIO:
        return "EIO";
    case -ENOENT:
        return "ENOENT";
    case -EEXIST:
        return "EEXIST";
    case -EISDIR:
        return "EISDIR";
    case -ENOTEMPTY:
        return "ENOTEMPTY";
    case -EINVAL:
        return "EINVAL";
    case -EACCES:
        return "EACCES";
    case -ENAMETOOLONG:
        return "ENAMETOOLONG";
    default:
        return "erro";
    }
}

/* pread que nao desiste a meio (o driver de blocos pode devolver pouco). */
static int
gntfs_read_at(gntfs_t *fs, uint64_t offset, void *buffer, uint32_t length)
{
    uint8_t *out = buffer;
    uint32_t done = 0;

    while (done < length) {
        ssize_t got = pread(fs->fd, out + done, length - done,
            (off_t)(offset + done));
        if (got < 0) {
            if (errno == EINTR)
                continue;
            return -errno;
        }
        if (got == 0)
            return -EIO;
        done += (uint32_t)got;
    }
    fs->reads++;
    return 0;
}

/*
 * "clusters_per_x" no boot sector: positivo = numero de clusters; negativo =
 * 2^-n bytes. Devolve o tamanho em bytes, ou "fallback" se o valor nao fizer
 * sentido (o MKNTFS e o Windows usam 1 cluster ou 1 kB/4 kB).
 */
static uint32_t
gntfs_size_from_count(const gntfs_t *fs, int8_t count, uint32_t low,
    uint32_t high, uint32_t fallback)
{
    uint32_t size;

    if (count < 0) {
        if (count < -31)
            return fallback;
        size = 1u << (uint32_t)(-count);
    } else {
        if (count == 0)
            return fallback;
        size = (uint32_t)count * fs->cluster_bytes;
    }
    if (size < low || size > high || !gntfs_power_of_two(size))
        return fallback;
    return size;
}

/*
 * Corrige o "update sequence" do registo: cada setor de 512 bytes termina com
 * uma copia do numero de sequencia, cujo valor verdadeiro esta guardado no
 * array a seguir ao cabecalho.
 */
static int
gntfs_apply_fixups(uint8_t *record, uint32_t length)
{
    uint16_t sequence_offset, sequence_size, sequence_number;
    uint32_t sectors, i;

    if (length % GNTFS_FIXUP_STRIDE != 0)
        return -EINVAL;
    sequence_offset = gntfs_le16(record + 4);
    sequence_size = gntfs_le16(record + 6);
    if (sequence_size < 2)
        return -EINVAL;
    if ((uint32_t)sequence_offset + (uint32_t)sequence_size * 2 > length)
        return -EINVAL;
    sequence_number = gntfs_le16(record + sequence_offset);
    sectors = length / GNTFS_FIXUP_STRIDE;
    for (i = 0; i < sectors; i++) {
        uint8_t *tail = record + (i + 1) * GNTFS_FIXUP_STRIDE - 2;
        if (gntfs_le16(tail) != sequence_number)
            return -EIO;
        gntfs_put16(tail, gntfs_le16(record + sequence_offset +
            2 * (i + 1)));
    }
    return 0;
}

/* --------------------------------------------------------------------------
 * Fase 2: runlists (VCN -> LCN) e leitura de registos do $MFT
 * ------------------------------------------------------------------------ */

/*
 * Descodifica um runlist ($DATA non-resident). O cabecalho de cada corrida
 * diz quantos bytes tem o comprimento e o deslocamento; os deslocamentos sao
 * relativos ao LCN anterior e uma corrida sem deslocamento e um buraco
 * (sparse), que nao altera a base.
 */
static int
gntfs_decode_runs(const uint8_t *data, uint32_t length, gntfs_run_t *runs,
    size_t max_runs, size_t *run_count, uint64_t *total_clusters)
{
    size_t used = 0;
    uint64_t vcn = 0, lcn = 0, clusters_total = 0;
    uint32_t index = 0;

    while (index < length) {
        uint8_t header = data[index++];
        uint32_t length_bytes, offset_bytes, i;
        uint64_t clusters, run_lcn;

        if (header == 0)
            break;                       /* fim da lista */
        length_bytes = header & 0x0F;
        offset_bytes = header >> 4;
        if (length_bytes == 0 || length_bytes > 8 || offset_bytes > 8)
            return -EINVAL;
        if (index + length_bytes + offset_bytes > length)
            return -EINVAL;
        clusters = 0;
        for (i = 0; i < length_bytes; i++)
            clusters |= (uint64_t)data[index + i] << (8 * i);
        index += length_bytes;
        if (clusters == 0)
            return -EINVAL;
        if (offset_bytes == 0) {
            run_lcn = GNTFS_LCN_SPARSE;  /* buraco: nao muda a base do LCN */
        } else {
            uint64_t raw = 0;
            uint32_t bits = offset_bytes * 8;
            for (i = 0; i < offset_bytes; i++)
                raw |= (uint64_t)data[index + i] << (8 * i);
            if (bits < 64 && (raw & (1ull << (bits - 1))) != 0)
                raw |= ~((1ull << bits) - 1);   /* extensao de sinal */
            lcn = (uint64_t)((int64_t)lcn + (int64_t)raw);
            run_lcn = lcn;
        }
        index += offset_bytes;

        if (used >= max_runs)
            return -ERANGE;              /* volume maior do que aceitamos */
        runs[used].vcn = vcn;
        runs[used].lcn = run_lcn;
        runs[used].clusters = clusters;
        used++;
        vcn += clusters;
        clusters_total += clusters;
    }
    if (used == 0)
        return -EINVAL;
    *run_count = used;
    *total_clusters = clusters_total;
    return 0;
}

/* Le "length" bytes a partir de um deslocamento em bytes dentro das corridas. */
static int
gntfs_read_runs(gntfs_t *fs, const gntfs_run_t *runs, size_t run_count,
    uint64_t offset, void *buffer, uint32_t length)
{
    uint8_t *out = buffer;
    uint64_t cluster = offset / fs->cluster_bytes;
    uint64_t within = offset % fs->cluster_bytes;
    uint32_t done = 0;
    size_t i;

    for (i = 0; i < run_count && done < length; i++) {
        uint64_t run_start = runs[i].vcn;
        uint64_t run_end = runs[i].vcn + runs[i].clusters;

        if (cluster >= run_end)
            continue;
        if (cluster < run_start)
            return -EIO;                 /* buraco em zona pedida */
        while (done < length && cluster < run_end) {
            uint64_t room = (run_end - cluster) * fs->cluster_bytes - within;
            uint32_t take = length - done;

            if (room < take)
                take = (uint32_t)room;
            if (runs[i].lcn == GNTFS_LCN_SPARSE) {
                memset(out + done, 0, take);
            } else {
                int r = gntfs_read_at(fs,
                    runs[i].lcn * fs->cluster_bytes +
                    (cluster - run_start) * fs->cluster_bytes + within,
                    out + done, take);
                if (r < 0)
                    return r;
            }
            done += take;
            cluster++;
            within = 0;
        }
    }
    return (int)done;
}

/* Le o registo "number" para o buffer indicado (com fixups aplicados). */
static int
gntfs_read_record_into(gntfs_t *fs, uint64_t number, uint8_t *buffer)
{
    uint64_t offset = number * fs->record_bytes;
    int r;

    if (fs->mft_run_count == 0) {
        /* Bootstrap: o primeiro registo do $MFT vive em mft_lcn. */
        r = gntfs_read_at(fs, fs->mft_lcn * fs->cluster_bytes + offset, buffer,
            fs->record_bytes);
    } else {
        r = gntfs_read_runs(fs, fs->mft_runs, fs->mft_run_count, offset, buffer,
            fs->record_bytes);
    }
    if (r < 0)
        return r;
    return gntfs_apply_fixups(buffer, fs->record_bytes);
}

/* Le o registo "number" do $MFT para fs->record. */
static int
gntfs_read_record_raw(gntfs_t *fs, uint64_t number, const uint8_t **out)
{
    int r;

    if (fs->record == NULL) {
        fs->record = malloc(fs->record_bytes);
        if (fs->record == NULL)
            return -ENOMEM;
    }
    r = gntfs_read_record_into(fs, number, fs->record);
    if (r < 0)
        return r;
    *out = fs->record;
    return 0;
}

/* --------------------------------------------------------------------------
 * Atributos: iteracao e procura
 * ------------------------------------------------------------------------ */

typedef struct {
    uint32_t type;
    uint32_t length;          /* tamanho total, com cabecalho */
    int non_resident;
    int named;
    uint16_t flags;           /* attributeFlags */
    uint16_t attribute_id;    /* attributeID (0x0E) */
    const uint8_t *name;      /* UTF-16LE, se "named" */
    uint8_t name_length;
    /* residente */
    const uint8_t *value;
    uint32_t value_length;
    /* non-resident */
    uint64_t data_size;
    uint64_t allocated_size;
    uint64_t first_vcn;
    uint64_t last_vcn;
    const uint8_t *runs;
    uint32_t runs_length;
} gntfs_attr_t;

/*
 * Le o atributo em *cursor. Devolve 1 = atributo lido, 0 = fim da lista,
 * < 0 = -errno. Usa os offsets do cabecalho de atributo NTFS (que coincidem
 * com os nomes do driver do KolibriOS: attributeType 0, sizeWithHeader 4,
 * nonResidentFlag 8, nameOffset 0x0A, sizeWithoutHeader 0x10, dataRunsOffset
 * 0x20, attributeRealSize 0x30).
 */
static int
gntfs_next_attr(const uint8_t *record, uint32_t limit, uint32_t *cursor,
    gntfs_attr_t *attr)
{
    uint32_t offset = *cursor;
    uint32_t length, name_offset;
    uint8_t name_length;

    memset(attr, 0, sizeof(*attr));
    if (offset + 16 > limit)
        return 0;
    attr->type = gntfs_le32(record + offset);
    if (attr->type == GNTFS_ATTR_END || attr->type == 0)
        return 0;
    length = gntfs_le32(record + offset + 4);
    if (length < 16 || offset + length > limit || (length & 7) != 0) {
        GNTFS_TRACE("next_attr: atributo invalido off=%u len=%u limite=%u\n",
            offset, length, limit);
        return -EINVAL;
    }
    attr->length = length;
    attr->non_resident = record[offset + 8] != 0;
    name_length = record[offset + 9];
    name_offset = gntfs_le16(record + offset + 0x0A);
    attr->flags = gntfs_le16(record + offset + 0x0C);
    attr->attribute_id = gntfs_le16(record + offset + 0x0E);
    attr->named = name_length != 0;
    if (attr->named) {
        if (name_offset + (uint32_t)name_length * 2 > length)
            return -EINVAL;
        attr->name = record + offset + name_offset;
        attr->name_length = name_length;
    }
    if (!attr->non_resident) {
        uint32_t value_length = gntfs_le32(record + offset + 0x10);
        uint32_t value_offset = gntfs_le16(record + offset + 0x14);

        if (value_offset + value_length > length)
            return -EINVAL;
        attr->value = record + offset + value_offset;
        attr->value_length = value_length;
        attr->data_size = value_length;
    } else {
        uint32_t runs_offset = gntfs_le16(record + offset + 0x20);

        if (runs_offset < 0x40 || runs_offset > length)
            return -EINVAL;
        attr->first_vcn = gntfs_le64(record + offset + 0x10);
        attr->last_vcn = gntfs_le64(record + offset + 0x18);
        attr->allocated_size = gntfs_le64(record + offset + 0x28);
        attr->data_size = gntfs_le64(record + offset + 0x30);
        attr->runs = record + offset + runs_offset;
        attr->runs_length = length - runs_offset;
    }
    *cursor = offset + length;
    return 1;
}

/* Compara o nome de um atributo (UTF-16LE) com uma cadeia ASCII. */
static int
gntfs_attr_name_is(const gntfs_attr_t *attr, const char *name)
{
    size_t i, length = strlen(name);

    if (!attr->named || attr->name_length != length)
        return 0;
    for (i = 0; i < length; i++) {
        if (attr->name[2 * i] != (uint8_t)name[i] || attr->name[2 * i + 1] != 0)
            return 0;
    }
    return 1;
}

/*
 * Procura o primeiro atributo com este tipo. Quando "name" nao e NULL, so
 * aceita atributos com esse nome ($I30 nas pastas). Devolve 1 = encontrado,
 * 0 = nao existe, < 0 = -errno.
 */
static int
gntfs_find_attr(const uint8_t *record, uint32_t record_length, uint32_t type,
    const char *name, gntfs_attr_t *attr)
{
    uint32_t cursor = gntfs_le16(record + 0x14); /* attributeOffset */
    int r;

    if (cursor + 16 > record_length)
        return -EINVAL;
    for (;;) {
        r = gntfs_next_attr(record, record_length, &cursor, attr);
        if (r <= 0)
            return r;
        if (attr->type != type)
            continue;
        if (name == NULL)
            return 1;
        if (gntfs_attr_name_is(attr, name))
            return 1;
    }
}

/* Como gntfs_find_attr, mas prefere o atributo sem nome (o caso normal). */
static int
gntfs_find_unnamed_attr(const uint8_t *record, uint32_t record_length,
    uint32_t type, gntfs_attr_t *attr)
{
    uint32_t cursor = gntfs_le16(record + 0x14);
    gntfs_attr_t found;
    int have_found = 0;
    int r;

    if (cursor + 16 > record_length)
        return -EINVAL;
    for (;;) {
        r = gntfs_next_attr(record, record_length, &cursor, attr);
        if (r <= 0)
            break;
        if (attr->type != type)
            continue;
        if (!attr->named) {
            return 1;
        }
        if (!have_found) {
            found = *attr;
            have_found = 1;
        }
    }
    if (have_found) {
        *attr = found;
        return 1;
    }
    return 0;
}

/* --------------------------------------------------------------------------
 * $ATTRIBUTE_LIST (0x20): quando os atributos de um ficheiro nao cabem num
 * registo, o NTFS muda alguns para registos de extensao e lista-os aqui. Sem
 * isto nao se le a raiz de um volume criado pelo mkntfs, porque o $INDEX_ROOT
 * (a propria lista de ficheiros) fica num registo de extensao.
 *
 * Entrada: atributo 0x00, tamanho 0x04, nameLength 0x06, nameOffset 0x07,
 * lowestVCN 0x08, fileReference 0x10, attributeID 0x18.
 * ------------------------------------------------------------------------ */

#define GNTFS_ATTR_LIST_MAX (64 * 1024)
#define GNTFS_ATTR_LIST_MIN 26

static int
gntfs_attribute_list_find(gntfs_t *fs, uint64_t base_number, uint32_t type,
    const char *name, gntfs_attr_t *attr)
{
    const uint8_t *data;
    uint8_t *owned = NULL;
    uint64_t length;
    uint32_t offset = 0;
    size_t name_length = name != NULL ? strlen(name) : 0;
    gntfs_attr_t list;
    int r;

    r = gntfs_find_attr(fs->record, fs->record_bytes, 0x20, NULL, &list);
    if (r <= 0)
        return r;
    if (list.non_resident) {
        gntfs_run_t runs[GNTFS_RUN_MAX];
        size_t run_count = 0;
        uint64_t clusters = 0;

        if (list.data_size == 0 || list.data_size > GNTFS_ATTR_LIST_MAX)
            return -ERANGE;
        r = gntfs_decode_runs(list.runs, list.runs_length, runs, GNTFS_RUN_MAX,
            &run_count, &clusters);
        if (r < 0)
            return r;
        owned = malloc((size_t)list.data_size);
        if (owned == NULL)
            return -ENOMEM;
        r = gntfs_read_runs(fs, runs, run_count, 0, owned,
            (uint32_t)list.data_size);
        if (r < 0) {
            free(owned);
            return r;
        }
        data = owned;
        length = list.data_size;
    } else {
        if (list.value_length > GNTFS_ATTR_LIST_MAX)
            return -ERANGE;
        data = list.value;
        length = list.value_length;
    }

    while ((uint64_t)offset + GNTFS_ATTR_LIST_MIN <= length) {
        uint32_t entry_offset = offset;
        uint32_t entry_type = gntfs_le32(data + entry_offset);
        uint16_t entry_length = gntfs_le16(data + entry_offset + 4);
        uint8_t entry_name_length = data[entry_offset + 6];
        uint8_t entry_name_offset = data[entry_offset + 7];
        uint64_t reference = gntfs_le64(data + entry_offset + 0x10) &
            0x0000FFFFFFFFFFFFull;
        uint16_t attribute_id = gntfs_le16(data + entry_offset + 0x18);
        int matches = 0;

        if (entry_type == GNTFS_ATTR_END || entry_type == 0)
            break;
        if (entry_length < GNTFS_ATTR_LIST_MIN ||
            (uint64_t)entry_offset + entry_length > length)
            break;
        offset = entry_offset + entry_length;
        if (entry_type != type)
            continue;
        if (name == NULL) {
            matches = entry_name_length == 0;
        } else if (entry_name_length == name_length &&
            (uint32_t)entry_name_offset + (uint32_t)entry_name_length * 2 <=
                entry_length) {
            size_t i;

            matches = 1;
            for (i = 0; i < name_length; i++) {
                if (data[entry_offset + entry_name_offset + 2 * i] !=
                        (uint8_t)name[i] ||
                    data[entry_offset + entry_name_offset + 2 * i + 1] != 0) {
                    matches = 0;
                    break;
                }
            }
        }
        if (!matches || reference == base_number)
            continue;
        if (fs->record_ext == NULL) {
            fs->record_ext = malloc(fs->record_bytes);
            if (fs->record_ext == NULL) {
                free(owned);
                return -ENOMEM;
            }
        }
        r = gntfs_read_record_into(fs, reference, fs->record_ext);
        if (r < 0)
            continue;
        r = gntfs_find_attr(fs->record_ext, fs->record_bytes, type, name, attr);
        if (r == 1 && attr->attribute_id == attribute_id) {
            free(owned);
            return 1;
        }
    }
    free(owned);
    return 0;
}

/* Procura o atributo no registo e, se preciso, nos registos de extensao. */
static int
gntfs_find_attr_full(gntfs_t *fs, uint64_t number, uint32_t type,
    const char *name, gntfs_attr_t *attr)
{
    int r = gntfs_find_attr(fs->record, fs->record_bytes, type, name, attr);

    if (r != 0)
        return r;
    return gntfs_attribute_list_find(fs, number, type, name, attr);
}

static int
gntfs_find_unnamed_attr_full(gntfs_t *fs, uint64_t number, uint32_t type,
    gntfs_attr_t *attr)
{
    int r = gntfs_find_unnamed_attr(fs->record, fs->record_bytes, type, attr);

    if (r != 0)
        return r;
    return gntfs_attribute_list_find(fs, number, type, NULL, attr);
}

/* Le o registo "number" e confirma que e um FILE. */
static int
gntfs_record_load(gntfs_t *fs, uint64_t number, const uint8_t **out)
{
    const uint8_t *record;
    int r;

    if (number > 0xFFFFFFFFFFFFull)
        return -EINVAL;
    r = gntfs_read_record_raw(fs, number, &record);
    if (r < 0)
        return r;
    if (memcmp(record, "FILE", 4) != 0)
        return -EINVAL;
    if (out != NULL)
        *out = record;
    return 0;
}

/* $MFT e um ficheiro: a sua $DATA (0x80) da o mapa VCN->LCN do proprio $MFT. */
static int
gntfs_load_mft(gntfs_t *fs)
{
    uint64_t clusters = 0;
    const uint8_t *record;
    gntfs_attr_t attr;
    int r;

    r = gntfs_record_load(fs, GNTFS_MFT_RECORD, &record);
    if (r < 0)
        return r;
    r = gntfs_find_unnamed_attr_full(fs, GNTFS_MFT_RECORD, GNTFS_ATTR_DATA,
        &attr);
    if (r <= 0)
        return -ENOTSUP;
    if (!attr.non_resident)
        return -ENOTSUP;                /* $MFT residente nao existe na pratica */
    if ((attr.flags & (GNTFS_ATTR_FLAG_COMPRESSED | GNTFS_ATTR_FLAG_ENCRYPTED |
            GNTFS_ATTR_FLAG_SPARSE)) != 0)
        return -ENOTSUP;
    r = gntfs_decode_runs(attr.runs, attr.runs_length, fs->mft_runs,
        GNTFS_RUN_MAX, &fs->mft_run_count, &clusters);
    if (r < 0) {
        fs->mft_run_count = 0;
        return r;
    }
    fs->mft_clusters = clusters;
    fs->mft_bytes = attr.data_size;
    return 0;
}

/*
 * Fase 1: identifica o volume e a geometria. "total_sectors" (do chamador) esta
 * em setores de 512 bytes, como no FAT; 0 quando nao se sabe.
 */
int
gntfs_mount(gntfs_t *fs, int fd, uint64_t total_sectors)
{
    uint8_t boot[512];
    const uint8_t *record;
    int r;

    if (fs == NULL || fd < 0)
        return -EINVAL;
    memset(fs, 0, sizeof(*fs));
    fs->fd = fd;
    r = gntfs_read_at(fs, 0, boot, sizeof(boot));
    if (r < 0)
        return r;
    if (memcmp(boot + 3, "NTFS    ", 8) != 0)
        return -EINVAL;                 /* assinatura OEM do NTFS */
    fs->bytes_per_sector = gntfs_le16(boot + 0x0B);
    fs->sectors_per_cluster = boot[0x0D];
    if (fs->bytes_per_sector < 256 || fs->bytes_per_sector > 4096 ||
        !gntfs_power_of_two(fs->bytes_per_sector))
        return -EINVAL;
    if (fs->sectors_per_cluster == 0 || fs->sectors_per_cluster > 128 ||
        !gntfs_power_of_two(fs->sectors_per_cluster))
        return -EINVAL;
    fs->cluster_bytes = fs->bytes_per_sector * fs->sectors_per_cluster;
    fs->total_sectors = gntfs_le64(boot + 0x28);
    fs->mft_lcn = gntfs_le64(boot + 0x30);
    fs->mftmirr_lcn = gntfs_le64(boot + 0x38);
    if (fs->total_sectors == 0 && total_sectors != 0)
        fs->total_sectors = total_sectors;
    if (total_sectors != 0 && fs->total_sectors > total_sectors)
        fs->total_sectors = total_sectors;
    if (fs->total_sectors == 0)
        return -EINVAL;                 /* sem tamanho nao ha geometria */
    fs->total_clusters = fs->total_sectors / fs->sectors_per_cluster;
    if (fs->mft_lcn == 0 || fs->mft_lcn >= fs->total_clusters) {
        /*
         * NTFS 1.2 (e alguns volumes antigos): total a 32 bits em 0x28 e $MFT
         * em 0x2C. Deteta-se pela inconsistencia do campo de 64 bits.
         */
        uint32_t legacy_total = gntfs_le32(boot + 0x28);
        uint64_t legacy_mft = gntfs_le32(boot + 0x2C);

        if (legacy_total == 0 || legacy_mft == 0 ||
            legacy_mft >= (uint64_t)legacy_total / fs->sectors_per_cluster)
            return -EINVAL;
        fs->total_sectors = legacy_total;
        fs->total_clusters = fs->total_sectors / fs->sectors_per_cluster;
        fs->mft_lcn = legacy_mft;
        fs->mftmirr_lcn = gntfs_le32(boot + 0x30);
        fs->version_major = 1;
        fs->version_minor = 2;
    } else {
        fs->version_major = 3;
        fs->version_minor = 1;
    }
    fs->record_bytes = gntfs_size_from_count(fs, (int8_t)boot[0x40],
        GNTFS_RECORD_MIN, GNTFS_RECORD_MAX, 1024);
    fs->index_bytes = gntfs_size_from_count(fs, (int8_t)boot[0x44],
        GNTFS_INDEX_MIN, GNTFS_INDEX_MAX, 4096);
    fs->volume_serial = gntfs_le64(boot + 0x48);
    r = gntfs_load_mft(fs);
    if (r < 0) {
        gntfs_unmount(fs);
        return r;
    }
    r = gntfs_record_load(fs, GNTFS_ROOT_RECORD, &record);
    if (r < 0) {
        gntfs_unmount(fs);
        return r;
    }
    return 0;
}

void
gntfs_unmount(gntfs_t *fs)
{
    if (fs == NULL)
        return;
    free(fs->record);
    free(fs->record_ext);
    free(fs->index);
    fs->record = NULL;
    fs->record_ext = NULL;
    fs->index = NULL;
    fs->fd = -1;
}

/* --------------------------------------------------------------------------
 * Fase 3: pastas ($INDEX_ROOT residente e $INDEX_ALLOCATION com INDX)
 *
 * Layouts (os mesmos nomes usados no driver do KolibriOS):
 *   cabecalho de no   : indexOffset 0x00, nodeRealSize 0x04,
 *                       nodeAllocatedSize 0x08, nonLeafFlag 0x0C
 *   entrada de indice : fileRecordReference 0x00, tamanho 0x08,
 *                       indexRawSize 0x0A, indexFlags 0x0C, $Filename 0x10
 *   registo INDX      : "INDX" 0x00, fixups 0x04/0x06, recordVCN 0x10,
 *                       cabecalho de no 0x18
 *   $Filename         : fileCreated 0x08, fileModified 0x10, fileAccessed
 *                       0x20, fileAllocatedSize 0x28, fileRealSize 0x30,
 *                       fileFlags 0x38, fileNameLength 0x40, namespace 0x41,
 *                       fileName 0x42 (relativos ao inicio do $Filename)
 * ------------------------------------------------------------------------ */

#define GNTFS_INDEX_ENTRY_FLAG_SUBNODE 0x01
#define GNTFS_INDEX_ENTRY_FLAG_LAST 0x02
#define GNTFS_INDEX_ROOT_HEADER 0x10
#define GNTFS_INDEX_RECORD_HEADER 0x18
#define GNTFS_FILENAME_MIN 0x42

static int
gntfs_node_check(const uint8_t *node, uint32_t available,
    uint32_t *entries_offset, uint32_t *used, int *non_leaf)
{
    uint32_t index_offset = gntfs_le32(node);
    uint32_t node_used = gntfs_le32(node + 4);
    uint32_t node_allocated = gntfs_le32(node + 8);

    if (index_offset < 0x10 || index_offset > available)
        return -EINVAL;
    if (node_used < index_offset || node_used > available)
        return -EINVAL;
    if (node_allocated != 0 && node_allocated < node_used)
        return -EINVAL;
    *entries_offset = index_offset;
    *used = node_used;
    *non_leaf = (gntfs_le32(node + 0x0C) & 1) != 0;
    return 0;
}

typedef struct {
    uint64_t ref;              /* fileRecordReference (48 bits) */
    uint32_t length;           /* tamanho da entrada */
    uint32_t flags;            /* indexFlags */
    const uint8_t *filename;   /* corpo do $Filename */
    uint32_t filename_length;  /* bytes de $Filename disponiveis */
    uint64_t child_vcn;
    int has_child;
} gntfs_index_t;

static int
gntfs_entry_parse(const uint8_t *entry, uint32_t available, gntfs_index_t *out)
{
    uint32_t length, key_length;
    uint16_t flags;

    if (available < 0x10)
        return -EINVAL;
    length = gntfs_le16(entry + 8);
    key_length = gntfs_le16(entry + 0x0A);
    flags = gntfs_le16(entry + 0x0C);
    if (length < 0x10 || length > available || (length & 7) != 0)
        return -EINVAL;
    memset(out, 0, sizeof(*out));
    out->ref = gntfs_le64(entry) & 0x0000FFFFFFFFFFFFull;
    out->length = length;
    out->flags = flags;
    out->has_child = (flags & GNTFS_INDEX_ENTRY_FLAG_SUBNODE) != 0;
    if (out->has_child && length >= 0x18)
        out->child_vcn = gntfs_le64(entry + length - 8);
    out->filename = entry + 0x10;
    out->filename_length = length - 0x10;
    /*
     * O keyLength da entrada e o tamanho do corpo do $Filename (sem o
     * cabecalho de 0x10 da entrada). Serve de limite mais apertado quando for
     * menor, mas nunca se subtrai 0x10 de novo: foi exatamente esse engano que
     * fazia todos os nomes falharem a conversao.
     */
    if (key_length >= 0x10 && key_length < out->filename_length)
        out->filename_length = key_length;
    return 0;
}

/* UTF-16LE -> UTF-8 (BMP; pares surrogate combinados, invalidos dao '?'). */
static int
gntfs_utf16_to_utf8(const uint8_t *name, size_t characters, char *out,
    size_t capacity)
{
    size_t i, used = 0;

    if (capacity == 0)
        return -EINVAL;
    for (i = 0; i < characters; i++) {
        uint32_t code = (uint32_t)name[2 * i] |
            ((uint32_t)name[2 * i + 1] << 8);
        size_t need;

        if (code == 0)
            break;
        if (code >= 0xD800 && code <= 0xDBFF) {
            uint32_t low = 0;

            if (i + 1 < characters)
                low = (uint32_t)name[2 * i + 2] |
                    ((uint32_t)name[2 * i + 3] << 8);
            if (low >= 0xDC00 && low <= 0xDFFF) {
                code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
                i++;
            } else {
                code = '?';
            }
        } else if (code >= 0xDC00 && code <= 0xDFFF) {
            code = '?';                  /* surrogate solto */
        }
        need = code < 0x80 ? 1 : (code < 0x800 ? 2 : (code < 0x10000 ? 3 : 4));
        if (used + need + 1 > capacity)
            return -ERANGE;
        if (need == 1) {
            out[used++] = (char)code;
        } else if (need == 2) {
            out[used++] = (char)(0xC0 | (code >> 6));
            out[used++] = (char)(0x80 | (code & 0x3F));
        } else if (need == 3) {
            out[used++] = (char)(0xE0 | (code >> 12));
            out[used++] = (char)(0x80 | ((code >> 6) & 0x3F));
            out[used++] = (char)(0x80 | (code & 0x3F));
        } else {
            out[used++] = (char)(0xF0 | (code >> 18));
            out[used++] = (char)(0x80 | ((code >> 12) & 0x3F));
            out[used++] = (char)(0x80 | ((code >> 6) & 0x3F));
            out[used++] = (char)(0x80 | (code & 0x3F));
        }
    }
    out[used] = '\0';
    return (int)used;
}

/* Converte uma entrada de indice na informacao que a Eolita mostra. */
static int
gntfs_entry_to_dirent(const gntfs_index_t *entry, gntfs_dirent_t *out)
{
    const uint8_t *filename = entry->filename;
    uint8_t characters;
    int r;

    if (entry->filename_length < GNTFS_FILENAME_MIN)
        return -EINVAL;
    memset(out, 0, sizeof(*out));
    out->mft_ref = entry->ref;
    out->ctime = gntfs_le64(filename + 0x08);
    out->mtime = gntfs_le64(filename + 0x10);
    out->atime = gntfs_le64(filename + 0x20);
    out->allocated = gntfs_le64(filename + 0x28);
    out->size = gntfs_le64(filename + 0x30);
    out->file_flags = gntfs_le32(filename + 0x38);
    out->namespace = filename[0x41];
    out->is_dir = (out->file_flags & GNTFS_FILE_DIRECTORY) != 0;
    out->is_system = entry->ref < 16;
    characters = filename[0x40];
    if ((uint32_t)characters * 2 > entry->filename_length - GNTFS_FILENAME_MIN)
        return -EINVAL;
    r = gntfs_utf16_to_utf8(filename + 0x42, characters, out->name,
        sizeof(out->name));
    if (r < 0)
        return r;
    if (out->name[0] == '\0')
        return -EINVAL;
    return 0;
}

/* --------------------------------------------------------------------------
 * Iteracao da arvore de indices
 * ------------------------------------------------------------------------ */

/* Liberta o no atual (nao mexe nos niveis ja recolhidos). */
static void
gntfs_node_release(gntfs_dir_t *dir)
{
    free(dir->node);
    dir->node = NULL;
    dir->node_bytes = 0;
    dir->node_used = 0;
    dir->offset = 0;
    dir->has_children = 0;
}

/* Recolhe os VCN dos sub-nos do no atual (arvore B do NTFS). */
static int
gntfs_dir_collect_children(gntfs_dir_t *dir)
{
    struct gntfs_dir_level *level;
    uint32_t offset = dir->offset;
    size_t count = 0;

    if (dir->depth >= GNTFS_DEPTH_MAX)
        return -ERANGE;
    level = &dir->levels[dir->depth];
    level->count = 0;
    level->next = 0;
    while (offset < dir->node_used && count < GNTFS_CHILD_MAX) {
        gntfs_index_t entry;
        int r = gntfs_entry_parse(dir->node + offset,
            dir->node_used - offset, &entry);

        if (r < 0)
            return r;
        if (entry.has_child)
            level->vcns[count++] = entry.child_vcn;
        else if ((entry.flags & GNTFS_INDEX_ENTRY_FLAG_LAST) != 0 &&
            entry.length >= 0x18)
            level->vcns[count++] = gntfs_le64(dir->node + offset +
                entry.length - 8);
        offset += entry.length;
        if ((entry.flags & GNTFS_INDEX_ENTRY_FLAG_LAST) != 0)
            break;
    }
    level->count = count;
    return 0;
}

/* Valida o no em dir->node (base = inicio do cabecalho de no). */
static int
gntfs_dir_prepare_node(gntfs_dir_t *dir, uint32_t base)
{
    uint32_t entries_offset, used;
    int non_leaf, r;

    r = gntfs_node_check(dir->node + base, dir->node_bytes - base,
        &entries_offset, &used, &non_leaf);
    if (r < 0)
        return r;
    dir->offset = base + entries_offset;
    dir->node_used = base + used;
    dir->has_children = non_leaf;
#ifdef GNTFS_DEBUG_DUMP
    fprintf(stderr,
        "GNTFS: no base=%u offset=%u usado=%u nonleaf=%d bytes=%u\n", base,
        dir->offset, dir->node_used, dir->has_children, dir->node_bytes);
    {
        uint32_t walk = dir->offset;

        while (walk + 0x10 <= dir->node_used) {
            gntfs_index_t debug_entry;

            if (gntfs_entry_parse(dir->node + walk,
                    dir->node_used - walk, &debug_entry) < 0)
                break;
            fprintf(stderr,
                "GNTFS:   entrada off=%u len=%u flags=0x%04x filho=%d vcn=%llu",
                walk, debug_entry.length, debug_entry.flags,
                debug_entry.has_child,
                (unsigned long long)debug_entry.child_vcn);
            {
                gntfs_dirent_t debug_dirent;

                if (gntfs_entry_to_dirent(&debug_entry, &debug_dirent) >= 0)
                    fprintf(stderr, " nome=\"%s\"", debug_dirent.name);
            }
            fprintf(stderr, "\n");
            walk += debug_entry.length;
            if ((debug_entry.flags & GNTFS_INDEX_ENTRY_FLAG_LAST) != 0)
                break;
        }
    }
#endif
    if (non_leaf)
        return gntfs_dir_collect_children(dir);
    return 0;
}

/* Le o INDX do VCN indicado e faz dele o no atual (desce um nivel). */
static int
gntfs_dir_load_index(gntfs_dir_t *dir, uint64_t vcn)
{
    gntfs_t *fs = dir->fs;
    uint64_t offset;
    uint8_t *buffer;
    int r;

    if (dir->run_count == 0) {
        dir->error = -ENOENT;            /* sem $INDEX_ALLOCATION */
        return -ENOENT;
    }
    if (dir->depth + 1 >= GNTFS_DEPTH_MAX) {
        dir->error = -ERANGE;
        return -ERANGE;
    }
    buffer = malloc(fs->index_bytes);
    if (buffer == NULL) {
        dir->error = -ENOMEM;
        return -ENOMEM;
    }
    /*
     * O VCN dos registos de indice conta clusters quando o registo e maior ou
     * igual ao cluster; caso contrario conta registos (situacao rara).
     */
    offset = fs->index_bytes >= fs->cluster_bytes ?
        vcn * fs->cluster_bytes : vcn * fs->index_bytes;
    r = gntfs_read_runs(fs, dir->runs, dir->run_count, offset, buffer,
        fs->index_bytes);
    if (r < 0) {
        free(buffer);
        dir->error = r;
        return r;
    }
    if (r != (int)fs->index_bytes || memcmp(buffer, "INDX", 4) != 0) {
        free(buffer);
        dir->error = -EINVAL;
        return -EINVAL;
    }
    r = gntfs_apply_fixups(buffer, fs->index_bytes);
    if (r < 0) {
        free(buffer);
        dir->error = r;
        return r;
    }
    gntfs_node_release(dir);
    dir->node = buffer;
    dir->node_bytes = fs->index_bytes;
    dir->depth++;
    r = gntfs_dir_prepare_node(dir, GNTFS_INDEX_RECORD_HEADER);
    if (r < 0)
        dir->error = r;
    return r;
}

/* Avanca para o no seguinte da arvore; 1 = ha no novo, 0 = fim. */
static int
gntfs_dir_advance(gntfs_dir_t *dir)
{
    gntfs_node_release(dir);
    for (;;) {
        struct gntfs_dir_level *level = &dir->levels[dir->depth];

        if (level->next < level->count) {
            uint64_t vcn = level->vcns[level->next++];

            if (gntfs_dir_load_index(dir, vcn) == 0)
                return 1;
            continue;                    /* salta sub-nos ilegiveis */
        }
        if (dir->depth == 0)
            return 0;
        dir->depth--;                    /* volta ao pai */
    }
}

/* --------------------------------------------------------------------------
 * Interface de pastas
 * ------------------------------------------------------------------------ */

int
gntfs_dir_open(gntfs_t *fs, uint64_t dir_ref, gntfs_dir_t *dir)
{
    gntfs_attr_t attr;
    uint64_t clusters = 0;
    int r;

    if (fs == NULL || dir == NULL)
        return -EINVAL;
    memset(dir, 0, sizeof(*dir));
    dir->fs = fs;
    dir->dir_ref = dir_ref;
    r = gntfs_record_load(fs, dir_ref, NULL);
    if (r < 0)
        return r;
    r = gntfs_find_attr_full(fs, dir_ref, GNTFS_ATTR_INDEX_ROOT, "$I30", &attr);
    if (r < 0)
        return r;
    if (r == 0 || attr.non_resident ||
        attr.value_length <= GNTFS_INDEX_ROOT_HEADER)
        return -ENOENT;
    dir->node_bytes = attr.value_length;
    dir->node = malloc(dir->node_bytes);
    if (dir->node == NULL)
        return -ENOMEM;
    memcpy(dir->node, attr.value, dir->node_bytes);
    r = gntfs_dir_prepare_node(dir, GNTFS_INDEX_ROOT_HEADER);
    if (r < 0) {
        gntfs_dir_close(dir);
        return r;
    }
    /* Sem $INDEX_ALLOCATION nao ha sub-nos: a lista inteira cabe no $INDEX_ROOT. */
    r = gntfs_find_attr_full(fs, dir_ref, GNTFS_ATTR_INDEX_ALLOC, "$I30", &attr);
    if (r > 0 && attr.non_resident &&
        (attr.flags & (GNTFS_ATTR_FLAG_COMPRESSED | GNTFS_ATTR_FLAG_ENCRYPTED |
            GNTFS_ATTR_FLAG_SPARSE)) == 0) {
        r = gntfs_decode_runs(attr.runs, attr.runs_length, dir->runs,
            GNTFS_RUN_MAX, &dir->run_count, &clusters);
        if (r < 0)
            dir->run_count = 0;
    } else {
        dir->run_count = 0;
    }
    return 0;
}

void
gntfs_dir_close(gntfs_dir_t *dir)
{
    if (dir == NULL)
        return;
    gntfs_node_release(dir);
}

int
gntfs_dir_next(gntfs_dir_t *dir, gntfs_dirent_t *entry)
{
    if (dir == NULL || entry == NULL)
        return -EINVAL;
    for (;;) {
        /*
         * Num no nao-folha as entradas sao chaves verdadeiras (o limite
         * superior de cada sub-arvore), nao copias: se so se listassem as
         * folhas, faltariam esses nomes (era o que acontecia com os
         * separadores "-12", "-24" e "Relatorio Final 2026.bin"). Por isso se
         * emitem as chaves de todos os niveis; a ordenacao fica a cargo de quem
         * mostra a lista (a Eolita ordena por nome).
         */
        if (dir->node != NULL && dir->offset < dir->node_used) {
            gntfs_index_t parsed;
            int r = gntfs_entry_parse(dir->node + dir->offset,
                dir->node_used - dir->offset, &parsed);

            if (r < 0)
                return r;
            dir->offset += parsed.length;
            if ((parsed.flags & GNTFS_INDEX_ENTRY_FLAG_LAST) != 0)
                continue;                /* entrada de fim de no */
            if (gntfs_entry_to_dirent(&parsed, entry) < 0)
                continue;                /* entrada ilegivel: salta */
            if (entry->namespace == GNTFS_NS_DOS)
                continue;                /* nome DOS 8.3 (ha um nome longo) */
            return 1;
        }
        if (gntfs_dir_advance(dir) == 0)
            return 0;
    }
}

/* NTFS e insensivel a maiusculas por omissao (mas preserva-as). */
static int
gntfs_name_equal(const char *a, const char *b)
{
    for (;;) {
        char ca = *a++, cb = *b++;

        if (ca >= 'A' && ca <= 'Z')
            ca = (char)(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'Z')
            cb = (char)(cb - 'A' + 'a');
        if (ca != cb)
            return 0;
        if (ca == '\0')
            return 1;
    }
}

int
gntfs_dir_find(gntfs_t *fs, uint64_t dir_ref, const char *name,
    gntfs_dirent_t *entry)
{
    gntfs_dir_t dir;
    int r;

    if (name == NULL)
        return -EINVAL;
    r = gntfs_dir_open(fs, dir_ref, &dir);
    if (r < 0)
        return r;
    for (;;) {
        r = gntfs_dir_next(&dir, entry);
        if (r <= 0)
            break;
        if (gntfs_name_equal(entry->name, name)) {
            gntfs_dir_close(&dir);
            return 1;
        }
    }
    gntfs_dir_close(&dir);
    return r < 0 ? r : 0;
}

int
gntfs_dir_count(gntfs_t *fs, uint64_t dir_ref, uint32_t *directories,
    uint32_t *files)
{
    gntfs_dir_t dir;
    gntfs_dirent_t entry;
    uint32_t dirs = 0, items = 0;
    int r;

    r = gntfs_dir_open(fs, dir_ref, &dir);
    if (r < 0)
        return r;
    for (;;) {
        r = gntfs_dir_next(&dir, &entry);
        if (r < 0) {
            gntfs_dir_close(&dir);
            return r;
        }
        if (r == 0)
            break;
        if (entry.is_dir)
            dirs++;
        else
            items++;
    }
    gntfs_dir_close(&dir);
    if (directories != NULL)
        *directories = dirs;
    if (files != NULL)
        *files = items;
    return 0;
}

/* --------------------------------------------------------------------------
 * Fase 4 (leitura) e diagnostico
 * ------------------------------------------------------------------------ */

const char *
gntfs_type_name(const gntfs_t *fs)
{
    return fs->version_major == 1 ? "NTFS 1.2" : "NTFS";
}

/* $DATA (0x80) sem nome de um registo, recusando o que nao entendemos. */
static int
gntfs_record_data(gntfs_t *fs, uint64_t mft_ref, gntfs_attr_t *attr)
{
    int r = gntfs_record_load(fs, mft_ref, NULL);

    if (r < 0)
        return r;
    r = gntfs_find_unnamed_attr_full(fs, mft_ref, GNTFS_ATTR_DATA, attr);
    if (r <= 0)
        return -ENOENT;
    if ((attr->flags & (GNTFS_ATTR_FLAG_COMPRESSED | GNTFS_ATTR_FLAG_ENCRYPTED |
            GNTFS_ATTR_FLAG_SPARSE)) != 0)
        return -ENOTSUP;
    return 0;
}

int
gntfs_read_file(gntfs_t *fs, uint64_t mft_ref, uint64_t offset, void *buffer,
    uint32_t length)
{
    gntfs_attr_t attr;
    gntfs_run_t runs[GNTFS_RUN_MAX];
    size_t run_count = 0;
    uint64_t clusters = 0;
    int r;

    if (fs == NULL || buffer == NULL)
        return -EINVAL;
    r = gntfs_record_data(fs, mft_ref, &attr);
    if (r < 0)
        return r;
    if (!attr.non_resident) {
        /* O valor aponta para o buffer do registo: copiar ja, sem mais leituras. */
        uint64_t available = attr.value_length;

        if (offset >= available)
            return 0;
        if (length > available - offset)
            length = (uint32_t)(available - offset);
        if (length == 0)
            return 0;
        memcpy(buffer, attr.value + offset, length);
        return (int)length;
    }
    if (offset >= attr.data_size)
        return 0;
    if (length > attr.data_size - offset)
        length = (uint32_t)(attr.data_size - offset);
    if (length == 0)
        return 0;
    r = gntfs_decode_runs(attr.runs, attr.runs_length, runs, GNTFS_RUN_MAX,
        &run_count, &clusters);
    if (r < 0)
        return r;
    return gntfs_read_runs(fs, runs, run_count, offset, buffer, length);
}

int
gntfs_read(gntfs_t *fs, const gntfs_dirent_t *entry, uint64_t offset,
    void *buffer, uint32_t length)
{
    if (entry == NULL)
        return -EINVAL;
    if (entry->is_dir)
        return -EISDIR;
    return gntfs_read_file(fs, entry->mft_ref, offset, buffer, length);
}

int
gntfs_record_info(gntfs_t *fs, uint64_t mft_ref, uint8_t *magic,
    uint16_t *flags, uint32_t *attributes, uint64_t *data_size,
    int *data_resident)
{
    const uint8_t *record;
    gntfs_attr_t attr;
    uint32_t cursor, count = 0;
    int r, found = 0;

    if (fs == NULL)
        return -EINVAL;
    r = gntfs_record_load(fs, mft_ref, &record);
    if (r < 0)
        return r;
    if (magic != NULL)
        memcpy(magic, record, 4);
    if (flags != NULL)
        *flags = gntfs_le16(record + 0x16);
    cursor = gntfs_le16(record + 0x14);
    for (;;) {
        r = gntfs_next_attr(record, fs->record_bytes, &cursor, &attr);
        if (r <= 0)
            break;
        count++;
        if (attr.type == GNTFS_ATTR_DATA && !found) {
            found = 1;
            if (data_size != NULL)
                *data_size = attr.data_size;
            if (data_resident != NULL)
                *data_resident = !attr.non_resident;
        }
    }
    if (attributes != NULL)
        *attributes = count;
    return 0;
}

int
gntfs_record_attributes(gntfs_t *fs, uint64_t mft_ref, char *out,
    size_t capacity)
{
    const uint8_t *record;
    gntfs_attr_t attr;
    uint32_t cursor;
    size_t used = 0;
    int r;

    if (fs == NULL || out == NULL || capacity == 0)
        return -EINVAL;
    out[0] = '\0';
    r = gntfs_record_load(fs, mft_ref, &record);
    if (r < 0)
        return r;
    cursor = gntfs_le16(record + 0x14);
    for (;;) {
        char name[32];
        size_t i;

        r = gntfs_next_attr(record, fs->record_bytes, &cursor, &attr);
        if (r <= 0)
            break;
        name[0] = '\0';
        for (i = 0; attr.named && i < attr.name_length && i + 1 < sizeof(name);
            i++)
            name[i] = (char)attr.name[2 * i];
        name[i] = '\0';
        r = snprintf(out + used, capacity - used,
            "0x%02x%s%s%s vlen=%u len=%u%s\n", attr.type,
            attr.named ? " \"" : " ", name, attr.named ? "\"" : "",
            attr.value_length, attr.length,
            attr.non_resident ? " (nao residente)" : "");
        if (r < 0 || (size_t)r >= capacity - used)
            break;
        used += (size_t)r;
    }
    return 0;
}

/* Conta clusters livres no $Bitmap (registo 6). 1 = cluster em uso. */
static int
gntfs_count_free_clusters(gntfs_t *fs, uint64_t *free_clusters)
{
    gntfs_attr_t attr;
    gntfs_run_t runs[GNTFS_RUN_MAX];
    size_t run_count = 0;
    uint64_t clusters = 0, bits, position = 0, free_bits = 0, bitmap_bytes;
    uint8_t chunk[4096];
    int r;

    if (fs->total_clusters > 32 * 1024 * 1024)
        return -ERANGE;                  /* bitmap > 4 MiB: nao vale a pena ler */
    r = gntfs_record_data(fs, 6, &attr);
    if (r < 0)
        return r;
    if (!attr.non_resident)
        return -ENOTSUP;
    r = gntfs_decode_runs(attr.runs, attr.runs_length, runs, GNTFS_RUN_MAX,
        &run_count, &clusters);
    if (r < 0)
        return r;
    bits = fs->total_clusters;
    bitmap_bytes = (bits + 7) / 8;
    while (position < bitmap_bytes) {
        uint32_t take = (uint32_t)sizeof(chunk);
        uint32_t i;

        if (bitmap_bytes - position < take)
            take = (uint32_t)(bitmap_bytes - position);
        r = gntfs_read_runs(fs, runs, run_count, position, chunk, take);
        if (r < 0)
            return r;
        for (i = 0; i < take; i++) {
            uint64_t base = (position + i) * 8;
            int bit;

            for (bit = 0; bit < 8; bit++) {
                if (base + (uint64_t)bit >= bits)
                    break;
                if ((chunk[i] & (1u << bit)) == 0)
                    free_bits++;
            }
        }
        position += take;
    }
    *free_clusters = free_bits;
    return 0;
}

int
gntfs_volume_info(gntfs_t *fs, char *label, size_t label_capacity,
    uint64_t *total_bytes, uint64_t *used_bytes)
{
    gntfs_attr_t attr;
    uint64_t free_clusters = 0;
    int r;

    if (fs == NULL)
        return -EINVAL;
    if (label != NULL && label_capacity > 0)
        label[0] = '\0';
    if (total_bytes != NULL)
        *total_bytes = fs->total_sectors * fs->bytes_per_sector;
    if (used_bytes != NULL)
        *used_bytes = 0;                 /* 0 = desconhecido */
    r = gntfs_record_load(fs, 3, NULL);       /* $Volume */
    if (r < 0)
        return r;
    r = gntfs_find_unnamed_attr_full(fs, 3, 0x60, &attr);   /* $VOLUME_NAME */
    if (r > 0 && !attr.non_resident && label != NULL && label_capacity > 0) {
        if (gntfs_utf16_to_utf8(attr.value, attr.value_length / 2, label,
                label_capacity) < 0)
            label[0] = '\0';
    }
    r = gntfs_find_unnamed_attr_full(fs, 3, 0x70, &attr);   /* $VOLUME_INFORMATION */
    if (r > 0 && !attr.non_resident && attr.value_length >= 12 &&
        attr.value[8] >= 1 && attr.value[8] <= 4) {
        fs->version_major = attr.value[8];
        fs->version_minor = attr.value[9];
    }
    if (used_bytes != NULL && fs->total_clusters != 0 &&
        gntfs_count_free_clusters(fs, &free_clusters) == 0 &&
        free_clusters <= fs->total_clusters)
        *used_bytes = (fs->total_clusters - free_clusters) * fs->cluster_bytes;
    return 0;
}

/* ==========================================================================
 * Fase 6: escrita
 *
 * Escreve-se apenas o que uma criacao de ficheiro obriga: registos do $MFT (os
 * ficheiros novos e o registo 0 quando o $MFT cresce), o $MFTMirr (primeiros
 * registos), o $Bitmap (clusters ocupados), o $MFT::$BITMAP (registos ocupados)
 * e o $INDEX_ROOT do diretorio de destino.
 *
 * Nao ha $LogFile, exatamente como no ntfscp do ntfs-3g: a escrita e "suja" e so
 * e segura com o volume parado, que e o caso do GiroTron (abre, escreve, fecha).
 * ======================================================================== */

/* Escrita completa: o driver de blocos pode aceitar menos do que se pede. */
static int
gntfs_write_at(gntfs_t *fs, uint64_t offset, const void *buffer, uint32_t length)
{
    const uint8_t *in = buffer;
    uint32_t done = 0;

    while (done < length) {
        ssize_t put = pwrite(fs->fd, in + done, length - done,
            (off_t)(offset + done));

        if (put < 0) {
            if (errno == EINTR)
                continue;
            return -errno;
        }
        if (put == 0)
            return -EIO;
        done += (uint32_t)put;
    }
    fs->writes++;
    return 0;
}

/* Escreve "length" bytes no deslocamento "offset" das corridas indicadas. */
static int
gntfs_write_runs(gntfs_t *fs, const gntfs_run_t *runs, size_t run_count,
    uint64_t offset, const void *buffer, uint32_t length)
{
    const uint8_t *in = buffer;
    uint64_t cluster = offset / fs->cluster_bytes;
    uint64_t within = offset % fs->cluster_bytes;
    uint32_t done = 0;
    size_t i;

    for (i = 0; i < run_count && done < length; i++) {
        uint64_t run_end = runs[i].vcn + runs[i].clusters;

        if (cluster >= run_end)
            continue;
        if (cluster < runs[i].vcn)
            return -EIO;
        while (done < length && cluster < run_end) {
            uint64_t room = (run_end - cluster) * fs->cluster_bytes - within;
            uint32_t take = length - done;
            int r;

            if (room < take)
                take = (uint32_t)room;
            if (runs[i].lcn == GNTFS_LCN_SPARSE)
                return -ENOTSUP;         /* nao escrevemos buracos */
            r = gntfs_write_at(fs,
                runs[i].lcn * fs->cluster_bytes +
                (cluster - runs[i].vcn) * fs->cluster_bytes + within,
                in + done, take);
            if (r < 0)
                return r;
            done += take;
            cluster++;
            within = 0;
        }
    }
    return (int)done;
}

/*
 * Prepara o "update sequence" antes de gravar: os valores verdadeiros voltam
 * para o array de correcao e cada setor de 512 bytes termina com o numero de
 * sequencia. Num registo novo o array tem zeros (nao ha valores a preservar).
 */
static int
gntfs_set_fixups(uint8_t *record, uint32_t length, uint16_t sequence)
{
    uint16_t sequence_offset = gntfs_le16(record + 4);
    uint16_t sequence_size = gntfs_le16(record + 6);
    uint32_t sectors = length / GNTFS_FIXUP_STRIDE, i;

    if (length == 0 || length % GNTFS_FIXUP_STRIDE != 0)
        return -EINVAL;
    if (sequence_size != sectors + 1)
        return -EINVAL;
    if ((uint32_t)sequence_offset + (uint32_t)sequence_size * 2 > length)
        return -EINVAL;
    gntfs_put16(record + sequence_offset, sequence);
    for (i = 0; i < sectors; i++) {
        uint8_t *tail = record + (i + 1) * GNTFS_FIXUP_STRIDE - 2;

        gntfs_put16(record + sequence_offset + 2 * (i + 1), gntfs_le16(tail));
        gntfs_put16(tail, sequence);
    }
    return 0;
}

/* Numero de sequencia atual de um registo (guardado no array de correcao). */
static uint16_t
gntfs_record_sequence(const gntfs_t *fs, const uint8_t *record)
{
    uint16_t offset = gntfs_le16(record + 4);

    if ((uint32_t)offset + 2 > fs->record_bytes)
        return 0;
    return gntfs_le16(record + offset);
}

/* Grava o registo "number" aplicando o update sequence. */
static int
gntfs_write_record(gntfs_t *fs, uint64_t number, uint8_t *buffer)
{
    uint64_t offset = number * fs->record_bytes;
    int r;

    if (!fs->writable)
        return -EROFS;
    r = gntfs_set_fixups(buffer, fs->record_bytes,
        gntfs_record_sequence(fs, buffer));
    if (r < 0)
        return r;
    if (fs->mft_run_count == 0)
        return gntfs_write_at(fs, fs->mft_lcn * fs->cluster_bytes + offset,
            buffer, fs->record_bytes);
    r = gntfs_write_runs(fs, fs->mft_runs, fs->mft_run_count, offset, buffer,
        fs->record_bytes);
    if (r < 0)
        return r;
    return r == (int)fs->record_bytes ? 0 : -EIO;
}

static void
gntfs_put32(uint8_t *p, uint32_t value)
{
    p[0] = (uint8_t)(value & 0xff);
    p[1] = (uint8_t)((value >> 8) & 0xff);
    p[2] = (uint8_t)((value >> 16) & 0xff);
    p[3] = (uint8_t)((value >> 24) & 0xff);
}

static void
gntfs_put64(uint8_t *p, uint64_t value)
{
    gntfs_put32(p, (uint32_t)(value & 0xffffffffu));
    gntfs_put32(p + 4, (uint32_t)(value >> 32));
}

/* --------------------------------------------------------------------------
 * $Bitmap (registo 6): que clusters do volume estao ocupados
 * ------------------------------------------------------------------------ */

/* Corridas do $DATA do $Bitmap, carregadas a primeira vez que fazem falta. */
static int
gntfs_bitmap_load(gntfs_t *fs)
{
    gntfs_attr_t attr;
    uint64_t clusters = 0;
    int r;

    if (fs->bitmap_run_count != 0)
        return 0;
    r = gntfs_record_data(fs, GNTFS_BITMAP_RECORD, &attr);
    if (r < 0)
        return gntfs_fail(fs, r, "nao foi possivel ler o $DATA do $Bitmap");
    if (!attr.non_resident)
        return gntfs_fail(fs, -ENOTSUP, "$Bitmap residente: volume invulgar");
    r = gntfs_decode_runs(attr.runs, attr.runs_length, fs->bitmap_runs,
        GNTFS_RUN_MAX, &fs->bitmap_run_count, &clusters);
    if (r < 0) {
        fs->bitmap_run_count = 0;
        return gntfs_fail(fs, r, "$Bitmap com mais corridas do que as 64 que "
            "esta versao mapeia");
    }
    fs->bitmap_clusters = clusters;
    return 0;
}

/* Le/grava bytes do $Bitmap (deslocamento em bytes, nao em clusters). */
static int
gntfs_bitmap_read(gntfs_t *fs, uint64_t offset, void *buffer, uint32_t length)
{
    int r = gntfs_bitmap_load(fs);

    if (r < 0)
        return r;
    return gntfs_read_runs(fs, fs->bitmap_runs, fs->bitmap_run_count, offset,
        buffer, length);
}

static int
gntfs_bitmap_write(gntfs_t *fs, uint64_t offset, const void *buffer,
    uint32_t length)
{
    int r = gntfs_bitmap_load(fs);

    if (r < 0)
        return r;
    r = gntfs_write_runs(fs, fs->bitmap_runs, fs->bitmap_run_count, offset,
        buffer, length);
    if (r < 0)
        return r;
    return r == (int)length ? 0 : -EIO;
}

/* Marca ("used" != 0) ou desmarca um bloco de clusters no $Bitmap. */
static int
gntfs_bitmap_set(gntfs_t *fs, uint64_t first, uint64_t count, int used)
{
    uint8_t chunk[GNTFS_BITMAP_CHUNK];
    uint64_t cluster = first;

    while (count > 0) {
        uint64_t byte = cluster / 8;
        uint32_t within = (uint32_t)(cluster % 8);
        uint32_t take = 8 - within;
        uint32_t offset = (uint32_t)(byte % GNTFS_BITMAP_CHUNK);
        uint32_t room = GNTFS_BITMAP_CHUNK - offset;
        uint32_t i;

        if (take > count)
            take = (uint32_t)count;
        if (take > room)
            take = room;
        if (gntfs_bitmap_read(fs, byte - offset, chunk, room) < 0)
            return -EIO;
        for (i = 0; i < take; i++) {
            uint8_t bit = (uint8_t)(1u << (within + i));

            if (used)
                chunk[offset + i] |= bit;
            else
                chunk[offset + i] &= (uint8_t)~bit;
        }
        if (gntfs_bitmap_write(fs, byte - offset, chunk, room) < 0)
            return -EIO;
        cluster += take;
        count -= take;
    }
    return 0;
}

/*
 * Procura "count" clusters livres seguidos. Le o bitmap em blocos de 512 bytes
 * (4096 clusters) e guarda uma dica do ultimo sitio usado, para nao varrer o
 * volume todo de cada vez. 1 = encontrou (em *first), 0 = sem espaco.
 */
static int
gntfs_bitmap_find_free(gntfs_t *fs, uint64_t count, uint64_t *first)
{
    uint8_t chunk[GNTFS_BITMAP_CHUNK];
    uint64_t start, cluster, chunk_base = 0, run_start = 0, run = 0;
    uint32_t chunk_bytes = 0;
    uint64_t bitmap_bytes;
    int r;

    if (count == 0 || count > fs->total_clusters)
        return -EINVAL;
    r = gntfs_bitmap_load(fs);
    if (r < 0)
        return r;
    start = fs->alloc_hint;
    if (start == 0 || start >= fs->total_clusters)
        start = 1;                        /* o cluster 0 e sempre do sistema */
    bitmap_bytes = (fs->total_clusters + 7) / 8;
    for (cluster = start; cluster + count <= fs->total_clusters; cluster++) {
        uint64_t byte = cluster / 8;
        uint32_t index;

        if (chunk_bytes == 0 || byte < chunk_base ||
            byte >= chunk_base + chunk_bytes) {
            uint32_t offset = (uint32_t)(byte % GNTFS_BITMAP_CHUNK);
            uint32_t room = GNTFS_BITMAP_CHUNK - offset;
            uint64_t left = bitmap_bytes - (byte - offset);

            if (left < room)
                room = (uint32_t)left;
            if (room == 0)
                break;
            if (gntfs_bitmap_read(fs, byte - offset, chunk, room) < 0)
                return -EIO;
            chunk_base = byte - offset;
            chunk_bytes = room;
        }
        index = (uint32_t)(byte - chunk_base);
        if ((chunk[index] & (uint8_t)(1u << (cluster % 8))) != 0) {
            run = 0;
            continue;
        }
        if (run == 0)
            run_start = cluster;
        run++;
        if (run >= count) {
            *first = run_start;
            fs->alloc_hint = run_start + count;
            return 1;
        }
    }
    return 0;
}

/* Aloca clusters de dados: marca-os no $Bitmap. 1 = ok, 0 = sem espaco. */
static int
gntfs_alloc_clusters(gntfs_t *fs, uint64_t count, uint64_t *first)
{
    int r;

    if (!fs->writable)
        return gntfs_fail(fs, -EROFS, "volume em somente leitura: premir F8 "
            "no Eolita para montar o NTFS em escrita");
    r = gntfs_bitmap_find_free(fs, count, first);
    if (r == 0)
        return gntfs_fail(fs, -ENOSPC,
            "o $Bitmap nao tem clusters livres suficientes");
    if (r < 0)
        return r;
    r = gntfs_bitmap_set(fs, *first, count, 1);
    if (r < 0)
        return r;
    return 1;
}

/* Liberta clusters (truncar/apagar um ficheiro). */
static int
gntfs_free_clusters_range(gntfs_t *fs, uint64_t first, uint64_t count)
{
    if (!fs->writable)
        return -EROFS;
    if (count == 0)
        return 0;
    if (first + count > fs->total_clusters)
        return -EINVAL;
    if (gntfs_bitmap_set(fs, first, count, 0) < 0)
        return -EIO;
    if (first < fs->alloc_hint)
        fs->alloc_hint = first;
    return 0;
}

/* --------------------------------------------------------------------------
 * $MFT::$BITMAP (atributo 0xB0 sem nome do registo 0): registos ocupados
 * ------------------------------------------------------------------------ */

/* Le o byte do $MFT::$BITMAP que cobre "record". O registo 0 tem de estar em
 * fs->record (residente) ou as corridas sao usadas diretamente. */
static int
gntfs_mft_bitmap_byte(gntfs_t *fs, const gntfs_attr_t *attr, uint64_t record,
    uint8_t *value, gntfs_run_t *runs, size_t *run_count)
{
    uint64_t byte = record / 8;
    uint64_t clusters = 0;
    int r;

    if (!attr->non_resident) {
        if (byte >= attr->value_length ||
            attr->value < fs->record ||
            attr->value + attr->value_length > fs->record + fs->record_bytes)
            return -ERANGE;
        *value = attr->value[byte];
        *run_count = 0;
        return 0;
    }
    r = gntfs_decode_runs(attr->runs, attr->runs_length, runs, GNTFS_RUN_MAX,
        run_count, &clusters);
    if (r < 0)
        return r;
    r = gntfs_read_runs(fs, runs, *run_count, byte, value, 1);
    if (r < 0)
        return r;
    return 0;
}

/* 1 = registo ocupado segundo o $MFT::$BITMAP. */
static int
gntfs_mft_record_used(gntfs_t *fs, uint64_t record, int *used)
{
    gntfs_attr_t attr;
    gntfs_run_t runs[GNTFS_RUN_MAX];
    size_t run_count = 0;
    uint8_t value = 0;
    int r;

    r = gntfs_record_load(fs, GNTFS_MFT_RECORD, NULL);
    if (r < 0)
        return r;
    r = gntfs_find_unnamed_attr(fs->record, fs->record_bytes, GNTFS_ATTR_BITMAP,
        &attr);
    if (r <= 0)
        return r < 0 ? r : -ENOENT;
    r = gntfs_mft_bitmap_byte(fs, &attr, record, &value, runs, &run_count);
    if (r < 0)
        return r;
    *used = (value & (uint8_t)(1u << (record % 8))) != 0;
    return 0;
}

/* Marca/desmarca um registo no $MFT::$BITMAP (registo 0 incluido). */
static int
gntfs_mft_record_set_used(gntfs_t *fs, uint64_t record, int used)
{
    gntfs_attr_t attr;
    gntfs_run_t runs[GNTFS_RUN_MAX];
    size_t run_count = 0;
    uint8_t value = 0;
    uint8_t bit = (uint8_t)(1u << (record % 8));
    int r;

    r = gntfs_record_load(fs, GNTFS_MFT_RECORD, NULL);
    if (r < 0)
        return r;
    r = gntfs_find_unnamed_attr(fs->record, fs->record_bytes, GNTFS_ATTR_BITMAP,
        &attr);
    if (r <= 0)
        return r < 0 ? r : -ENOENT;
    r = gntfs_mft_bitmap_byte(fs, &attr, record, &value, runs, &run_count);
    if (r < 0)
        return r;
    value = used ? (uint8_t)(value | bit) : (uint8_t)(value & ~bit);
    if (run_count == 0) {
        /* Residente: o bitmap vive dentro do registo 0, em fs->record. */
        ((uint8_t *)attr.value)[record / 8] = value;
        return gntfs_write_record(fs, GNTFS_MFT_RECORD, fs->record);
    }
    r = gntfs_write_runs(fs, runs, run_count, record / 8, &value, 1);
    if (r < 0)
        return r;
    return r == 1 ? 0 : -EIO;
}

/* Quantos registos cabem no $MFT (tamanho de $DATA / tamanho do registo). */
static uint64_t
gntfs_mft_records(const gntfs_t *fs)
{
    return fs->mft_bytes / fs->record_bytes;
}

static int gntfs_mft_extend(gntfs_t *fs);

/*
 * Escolhe e marca um registo livre do $MFT (os 0..15 sao do sistema). Se o
 * bitmap estiver cheio o $MFT cresce um bloco e volta a tentar: assim o volume
 * nunca fica sem sítio para ficheiros novos, mesmo depois de muitas criacoes.
 */
static int
gntfs_mft_alloc_record(gntfs_t *fs, uint64_t *number)
{
    uint64_t record, records = gntfs_mft_records(fs);
    int r;

    if (!fs->writable)
        return -EROFS;
    for (record = 16; record < records; record++) {
        int used = 1;

        r = gntfs_mft_record_used(fs, record, &used);
        if (r < 0)
            return r;
        if (used)
            continue;
        *number = record;
        return gntfs_mft_record_set_used(fs, record, 1);
    }
    r = gntfs_mft_extend(fs);
    GNTFS_TRACE("mft_alloc: bitmap cheio em %llu registos, extend=%d\n",
        (unsigned long long)records, r);
    if (r < 0)
        return r;
    return gntfs_mft_alloc_record(fs, number);
}

/* --------------------------------------------------------------------------
 * Construcao de atributos e registos
 * ------------------------------------------------------------------------ */

/* FILETIME: 100 ns desde 1601-01-01 (a unidade de tempo do NTFS). */
static uint64_t
gntfs_now_filetime(void)
{
    time_t now = time(NULL);

    if (now <= 0)
        now = 1;
    return (uint64_t)now * 10000000ull + 116444736000000000ull;
}

/*
 * Atributo residente: cabecalho de 0x18, nome em UTF-16 e valor. O tamanho
 * total e alinhado a 8 (regra dos registos FILE).
 */
static int
gntfs_attr_put_resident(uint8_t *buffer, uint32_t *offset, uint32_t limit,
    uint32_t type, const char *name, const void *value, uint32_t value_length,
    uint16_t attribute_id)
{
    uint32_t name_chars = name != NULL ? (uint32_t)strlen(name) : 0;
    uint32_t header = 0x18 + name_chars * 2;
    uint32_t total = header + value_length;
    uint32_t start = *offset;
    uint32_t i;

    total = (total + 7) & ~7u;
    if (start + total > limit)
        return -ENOSPC;
    memset(buffer + start, 0, total);
    gntfs_put32(buffer + start, type);
    gntfs_put32(buffer + start + 4, total);
    buffer[start + 8] = 0;                       /* residencia */
    buffer[start + 9] = (uint8_t)name_chars;
    gntfs_put16(buffer + start + 0x0A,
        (uint16_t)(name_chars != 0 ? 0x18 : 0));
    gntfs_put16(buffer + start + 0x0C, 0);       /* flags */
    gntfs_put16(buffer + start + 0x0E, attribute_id);
    gntfs_put32(buffer + start + 0x10, value_length);
    gntfs_put16(buffer + start + 0x14, (uint16_t)header);
    gntfs_put16(buffer + start + 0x16, 0);       /* indice na tabela de valores */
    for (i = 0; i < name_chars; i++)
        gntfs_put16(buffer + start + 0x18 + 2 * i, (uint16_t)name[i]);
    if (value_length != 0 && value != NULL)
        memcpy(buffer + start + header, value, value_length);
    *offset = start + total;
    return 0;
}

/*
 * Atributo non-resident: cabecalho de 0x40, nome opcional e runlist. Usado para
 * o $DATA dos ficheiros maiores do que um registo.
 */
static int
gntfs_attr_put_nonresident(uint8_t *buffer, uint32_t *offset, uint32_t limit,
    uint32_t type, const char *name, const void *runs, uint32_t runs_length,
    uint64_t first_vcn, uint64_t last_vcn, uint64_t allocated_size,
    uint64_t data_size, uint64_t initialized_size, uint16_t attribute_id)
{
    uint32_t name_chars = name != NULL ? (uint32_t)strlen(name) : 0;
    uint32_t runs_offset = 0x40 + ((name_chars * 2 + 7) & ~7u);
    uint32_t total = runs_offset + runs_length;
    uint32_t start = *offset;
    uint32_t i;

    total = (total + 7) & ~7u;
    if (start + total > limit)
        return -ENOSPC;
    memset(buffer + start, 0, total);
    gntfs_put32(buffer + start, type);
    gntfs_put32(buffer + start + 4, total);
    buffer[start + 8] = 1;                       /* non-resident */
    buffer[start + 9] = (uint8_t)name_chars;
    gntfs_put16(buffer + start + 0x0A,
        (uint16_t)(name_chars != 0 ? 0x40 : 0));
    gntfs_put16(buffer + start + 0x0C, 0);
    gntfs_put16(buffer + start + 0x0E, attribute_id);
    gntfs_put64(buffer + start + 0x10, first_vcn);
    gntfs_put64(buffer + start + 0x18, last_vcn);
    gntfs_put16(buffer + start + 0x20, (uint16_t)runs_offset);
    gntfs_put16(buffer + start + 0x22, 0);       /* compression_unit */
    gntfs_put32(buffer + start + 0x24, 0);
    gntfs_put64(buffer + start + 0x28, allocated_size);
    gntfs_put64(buffer + start + 0x30, data_size);
    gntfs_put64(buffer + start + 0x38, initialized_size);
    for (i = 0; i < name_chars; i++)
        gntfs_put16(buffer + start + 0x40 + 2 * i, (uint16_t)name[i]);
    memcpy(buffer + start + runs_offset, runs, runs_length);
    *offset = start + total;
    return 0;
}

/* Cabecalho de um registo FILE novo (o update sequence fica a zeros). */
static void
gntfs_record_begin(uint8_t *buffer, uint32_t record_bytes, uint16_t sequence,
    uint16_t flags, uint16_t hard_links)
{
    uint32_t sectors = record_bytes / GNTFS_FIXUP_STRIDE;

    memset(buffer, 0, record_bytes);
    memcpy(buffer, "FILE", 4);
    gntfs_put16(buffer + 4, GNTFS_USA_OFFSET);
    gntfs_put16(buffer + 6, (uint16_t)(sectors + 1));
    gntfs_put16(buffer + 0x0A, 0);               /* logfile sequence number */
    gntfs_put16(buffer + 0x0C, 0);
    gntfs_put16(buffer + 0x10, sequence);
    gntfs_put16(buffer + 0x12, hard_links);
    gntfs_put16(buffer + 0x14, GNTFS_ATTR_OFFSET);
    gntfs_put16(buffer + 0x16, flags);
    gntfs_put32(buffer + 0x18, record_bytes);    /* bytes_in_use */
    gntfs_put32(buffer + 0x1C, record_bytes);    /* bytes_allocated */
    gntfs_put64(buffer + 0x20, 0);               /* base record */
    gntfs_put16(buffer + 0x28, 0);               /* next_attribute_id */
    gntfs_put32(buffer + 0x2C, 0);               /* alinhamento (NTFS 3.x) */
}

/* Fecha a lista de atributos (marcador 0xFFFFFFFF). */
static void
gntfs_record_end(uint8_t *buffer, uint32_t offset)
{
    gntfs_put32(buffer + offset, GNTFS_ATTR_END);
    gntfs_put32(buffer + offset + 4, 0);
    gntfs_put32(buffer + 0x18, offset + 8);      /* bytes_in_use */
}

/* --------------------------------------------------------------------------
 * Runlists (escrita) e nomes
 * ------------------------------------------------------------------------ */

/*
 * Codifica um runlist a partir de corridas consecutivas de VCN. Cada corrida
 * leva um byte de cabecalho com, no nibble alto, quantos bytes tem o
 * deslocamento (relativo ao LCN anterior) e, no baixo, quantos tem o
 * comprimento.
 *
 * Todos os campos levam *o mesmo* numero de bytes (o maior que alguma corrida
 * precisa). A especificacao permite tamanhos diferentes por corrida, mas o
 * ntfs-3g (v2021.8.22) recusa esses runlists com "couldn't decompress runlist"
 * e le o ficheiro como 0 bytes. Comprovado com o banco de imagens: os
 * runlists com 0x11/0x22/0x33 uniformes sao lidos; misturar (0x11 numa corrida
 * e 0x22 noutra, ou 0x12 numa so) da ficheiro vazio.
 */
static int
gntfs_encode_runs(const gntfs_run_t *runs, size_t run_count, uint8_t *out,
    uint32_t capacity, uint32_t *length)
{
    uint64_t previous = 0;
    uint32_t used = 0, width = 0;
    size_t i;

    if (run_count == 0)
        return -EINVAL;
    /*
     * Primeira passagem: o tamanho minimo de cada corrida. O deslocamento e um
     * numero *com sinal* em complemento para dois, pelo que o tamanho tem de
     * ser o primeiro em que o bit de sinal caiba (positivo com bit 7 a 0,
     * negativo com bit 7 a 1).
     */
    previous = 0;
    for (i = 0; i < run_count; i++) {
        uint64_t clusters = runs[i].clusters, value, magnitude;
        int64_t delta;
        uint32_t length_bytes = 0, offset_bytes;

        if (clusters == 0 || runs[i].lcn == GNTFS_LCN_SPARSE)
            return -EINVAL;               /* nao escrevemos buracos */
        delta = (int64_t)runs[i].lcn - (int64_t)previous;
        if (delta == 0)
            return -EINVAL;               /* corridas iguais deviam estar juntas */
        value = clusters;
        while (value != 0) {
            length_bytes++;
            value >>= 8;
        }
        magnitude = (uint64_t)(delta < 0 ? -delta : delta);
        for (offset_bytes = 1; offset_bytes < 8; offset_bytes++) {
            uint64_t limit = 1ull << (8 * offset_bytes - 1);

            if (delta > 0 ? magnitude < limit : magnitude <= limit)
                break;
        }
        if (length_bytes == 0 || length_bytes > 8 || offset_bytes > 8)
            return -EINVAL;
        if (length_bytes > width)
            width = length_bytes;
        if (offset_bytes > width)
            width = offset_bytes;
        previous = runs[i].lcn;
    }
    if (width == 0 || width > 8)
        return -EINVAL;

    /* Segunda passagem: escrever tudo com a mesma largura. */
    previous = 0;
    for (i = 0; i < run_count; i++) {
        uint64_t clusters = runs[i].clusters, value, magnitude;
        int64_t delta = (int64_t)runs[i].lcn - (int64_t)previous;
        uint32_t j;

        if (used + 1 + 2 * width > capacity)
            return -ENOSPC;
        out[used++] = (uint8_t)((width << 4) | width);
        value = clusters;
        for (j = 0; j < width; j++) {
            out[used++] = (uint8_t)(value & 0xff);
            value >>= 8;
        }
        magnitude = (uint64_t)delta;       /* complemento para dois */
        for (j = 0; j < width; j++) {
            out[used++] = (uint8_t)(magnitude & 0xff);
            magnitude >>= 8;
        }
        previous = runs[i].lcn;
    }
    if (used + 1 > capacity)
        return -ENOSPC;
    out[used++] = 0;                      /* fim da lista */
    *length = used;
    return 0;
}

/* UTF-8 -> UTF-16LE (BMP + pares surrogate). Devolve caracteres ou -errno. */
static int
gntfs_utf8_to_utf16(const char *name, uint8_t *out, size_t capacity)
{
    const uint8_t *p = (const uint8_t *)name;
    size_t used = 0;

    if (name == NULL)
        return -EINVAL;
    while (*p != '\0') {
        uint32_t code = *p++;
        uint32_t points[2];
        size_t count = 1, i;

        if (code < 0x80) {
            /* ok */
        } else if ((code & 0xE0) == 0xC0) {
            if ((p[0] & 0xC0) != 0x80)
                return -EINVAL;
            code = ((code & 0x1F) << 6) | (p[0] & 0x3F);
            p += 1;
        } else if ((code & 0xF0) == 0xE0) {
            if ((p[0] & 0xC0) != 0x80 || (p[1] & 0xC0) != 0x80)
                return -EINVAL;
            code = ((code & 0x0F) << 12) | ((p[0] & 0x3F) << 6) |
                (p[1] & 0x3F);
            p += 2;
        } else if ((code & 0xF8) == 0xF0) {
            if ((p[0] & 0xC0) != 0x80 || (p[1] & 0xC0) != 0x80 ||
                (p[2] & 0xC0) != 0x80)
                return -EINVAL;
            code = ((code & 0x07) << 18) | ((p[0] & 0x3F) << 12) |
                ((p[1] & 0x3F) << 6) | (p[2] & 0x3F);
            p += 3;
        } else {
            return -EINVAL;
        }
        if (code == 0 || code > 0x10FFFF || (code >= 0xD800 && code <= 0xDFFF))
            return -EINVAL;
        if (code >= 0x10000) {
            uint32_t rest = code - 0x10000;

            points[0] = 0xD800 + (rest >> 10);
            points[1] = 0xDC00 + (rest & 0x3FF);
            count = 2;
        } else {
            points[0] = code;
        }
        if (used + count * 2 > capacity)
            return -ERANGE;
        for (i = 0; i < count; i++) {
            gntfs_put16(out + used, (uint16_t)points[i]);
            used += 2;
        }
    }
    return (int)(used / 2);
}

/* Caracteres que o NTFS proibe num nome (os mesmos que o Windows recusa). */
static int
gntfs_name_char_ok(uint32_t code)
{
    if (code < 0x20)
        return 0;
    switch (code) {
    case '"': case '*': case '/': case ':': case '<': case '>': case '?':
    case '\\': case '|':
        return 0;
    }
    return 1;
}

/* Valida o nome antes de escrever e conta caracteres UTF-16. */
static int
gntfs_name_check(const char *name, uint32_t *characters)
{
    const uint8_t *p = (const uint8_t *)name;
    uint32_t count = 0;

    if (name == NULL || name[0] == '\0')
        return -EINVAL;
    if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0)
        return -EINVAL;
    while (*p != '\0') {
        uint32_t code = *p++;

        if (code < 0x80) {
            /* ok */
        } else if ((code & 0xE0) == 0xC0) {
            if ((p[0] & 0xC0) != 0x80)
                return -EINVAL;
            code = ((code & 0x1F) << 6) | (p[0] & 0x3F);
            p += 1;
        } else if ((code & 0xF0) == 0xE0) {
            if ((p[0] & 0xC0) != 0x80 || (p[1] & 0xC0) != 0x80)
                return -EINVAL;
            code = ((code & 0x0F) << 12) | ((p[0] & 0x3F) << 6) |
                (p[1] & 0x3F);
            p += 2;
        } else {
            return -EINVAL;               /* fora do BMP: recusado por agora */
        }
        if (!gntfs_name_char_ok(code))
            return -EINVAL;
        count++;
        if (count > 255)
            return -ENAMETOOLONG;
    }
    if (count == 0)
        return -EINVAL;
    if (characters != NULL)
        *characters = count;
    return 0;
}

/*
 * Maiuscula como o NTFS faz no indice. Para ASCII e Latina-1 e o mapeamento
 * obvio; o resto fica como esta (o $UpCase do volume so mudaria nomes exoticos,
 * que os testes nao usam).
 */
static uint16_t
gntfs_upcase(uint16_t code)
{
    if (code >= 'a' && code <= 'z')
        return (uint16_t)(code - 'a' + 'A');
    if (code >= 0xE0 && code <= 0xFE && code != 0xF7)
        return (uint16_t)(code - 0x20);
    return code;
}

/* -1/0/1 como o collate do NTFS: compara caracteres em maiuscula. Os nomes
 * chegam como UTF-16LE em bytes (nunca como uint16_t*, para nao depender do
 * alinhamento). */
static int
gntfs_collate(const uint8_t *a, uint32_t a_chars, const uint8_t *b,
    uint32_t b_chars)
{
    uint32_t shared = a_chars < b_chars ? a_chars : b_chars;
    uint32_t i;

    for (i = 0; i < shared; i++) {
        uint16_t up_a = gntfs_upcase(gntfs_le16(a + 2 * i));
        uint16_t up_b = gntfs_upcase(gntfs_le16(b + 2 * i));

        if (up_a != up_b)
            return up_a < up_b ? -1 : 1;
    }
    if (a_chars == b_chars)
        return 0;
    return a_chars < b_chars ? -1 : 1;
}

/* --------------------------------------------------------------------------
 * Indice do diretorio de destino ($INDEX_ROOT residente)
 * ------------------------------------------------------------------------ */

/*
 * Insere a entrada num no folha ja em memoria (a raiz residente ou um registo
 * INDX). O cabecalho de no comeca em "base" e os seus valores sao relativos a
 * esse ponto, como manda o formato. Devolve 0, -EEXIST (nome repetido) ou
 * -ENOSPC (o no encheu: seria preciso dividi-lo).
 */
static int
gntfs_node_insert(uint8_t *node, uint32_t node_bytes, uint32_t base,
    uint64_t file_ref, const uint8_t *filename_body, uint32_t body_length,
    const uint8_t *name_utf16, uint32_t characters)
{
    uint32_t index_offset, used, allocated, walk, end;
    uint32_t entry_length = (0x10 + body_length + 7) & ~7u;
    int r;

    if (base + 0x10 > node_bytes)
        return -EINVAL;
    index_offset = gntfs_le32(node + base);
    used = gntfs_le32(node + base + 4);
    allocated = gntfs_le32(node + base + 8);
    if ((gntfs_le32(node + base + 0x0C) & 1) != 0)
        return -EINVAL;                  /* nao e folha */
    if (index_offset < 0x10 || used < index_offset ||
        base + used > node_bytes)
        return -EINVAL;
    if (allocated == 0 || allocated > node_bytes - base)
        allocated = node_bytes - base;
    if (used + entry_length > allocated)
        return -ENOSPC;
    walk = base + index_offset;
    end = base + used;
    for (;;) {
        gntfs_index_t entry;
        int position = 1;

        if (walk + 0x10 > end)
            return -EINVAL;
        r = gntfs_entry_parse(node + walk, end - walk, &entry);
        if (r < 0)
            return r;
        if ((entry.flags & GNTFS_INDEX_ENTRY_FLAG_LAST) == 0) {
            uint32_t key_bytes = (uint32_t)node[walk + 0x10 + 0x40] * 2;

            if (key_bytes + GNTFS_FILENAME_MIN > entry.filename_length)
                return -EINVAL;
            position = gntfs_collate(name_utf16, characters,
                node + walk + 0x10 + 0x42, node[walk + 0x10 + 0x40]);
            if (position == 0)
                return -EEXIST;
        }
        if ((entry.flags & GNTFS_INDEX_ENTRY_FLAG_LAST) != 0 || position < 0) {
            memmove(node + walk + entry_length, node + walk, end - walk);
            memset(node + walk, 0, entry_length);
            gntfs_put64(node + walk, file_ref);
            gntfs_put16(node + walk + 8, (uint16_t)entry_length);
            gntfs_put16(node + walk + 0x0A, (uint16_t)body_length);
            gntfs_put16(node + walk + 0x0C, 0);          /* sem sub-no */
            memcpy(node + walk + 0x10, filename_body, body_length);
            gntfs_put32(node + base + 4, used + entry_length);
            return 0;
        }
        if (walk + entry.length > end)
            return -EINVAL;
        walk += entry.length;
    }
}

/* Corpo de $Filename (o que vai tanto no atributo como na entrada de indice). */
static void
gntfs_filename_fill(uint8_t *out, uint64_t parent_ref, uint64_t ctime,
    uint64_t mtime, uint64_t atime, uint64_t allocated, uint64_t real,
    uint32_t file_flags, uint8_t namespace_id, const uint8_t *name_utf16,
    uint32_t characters)
{
    memset(out, 0, GNTFS_FILENAME_MIN + characters * 2);
    gntfs_put64(out, parent_ref);
    gntfs_put64(out + 0x08, ctime);
    gntfs_put64(out + 0x10, mtime);
    gntfs_put64(out + 0x18, mtime);
    gntfs_put64(out + 0x20, atime);
    gntfs_put64(out + 0x28, allocated);
    gntfs_put64(out + 0x30, real);
    gntfs_put32(out + 0x38, file_flags);
    gntfs_put32(out + 0x3C, 0);                  /* reparse / EA */
    out[0x40] = (uint8_t)characters;
    out[0x41] = namespace_id;
    memcpy(out + 0x42, name_utf16, characters * 2);
}

/*
 * Insere uma entrada no $INDEX_ROOT do diretorio. So aceita indices residentes
 * de folha (flags nonLeaf = 0): assim que o NTFS desce para registos INDX, o
 * indice passa a ser uma arvore e a insercao exige partir nos (divisao de INDX,
 * $INDEX_ALLOCATION e $BITMAP do indice), que e a fase seguinte. Devolve
 * -ENOTSUP nesse caso, em vez de deixar a arvore inconsistente.
 */
static int
gntfs_index_insert_resident(gntfs_t *fs, uint64_t dir_ref, uint64_t file_ref,
    const uint8_t *filename_body, uint32_t body_length,
    const uint8_t *name_utf16, uint32_t characters)
{
    gntfs_attr_t attr;
    uint8_t *value;
    uint32_t base, offset, used, allocated, flags;
    uint32_t entry_length = 0x10 + body_length;
    uint32_t walk;
    int r;

    r = gntfs_record_load(fs, dir_ref, NULL);
    if (r < 0)
        return r;
    r = gntfs_find_attr(fs->record, fs->record_bytes, GNTFS_ATTR_INDEX_ROOT,
        "$I30", &attr);
    if (r <= 0)
        return r < 0 ? r : -ENOTSUP;
    if (attr.non_resident || attr.value_length < GNTFS_INDEX_ROOT_HEADER + 0x10)
        return -ENOTSUP;
    value = (uint8_t *)attr.value;
    base = GNTFS_INDEX_ROOT_HEADER;
    offset = base + gntfs_le32(value + base);          /* indexOffset */
    used = base + gntfs_le32(value + base + 4);        /* nodeRealSize */
    allocated = base + gntfs_le32(value + base + 8);   /* nodeAllocatedSize */
    flags = gntfs_le32(value + base + 0x0C);
    if ((flags & 1) != 0)
        return -ENOTSUP;                  /* arvore: ha sub-nos a descer */
    if (allocated > attr.value_length)
        return -EINVAL;
    if (offset + 0x10 > used)
        return -EINVAL;
    entry_length = (entry_length + 7) & ~7u;
    if (used + entry_length > allocated)
        return gntfs_fail(fs, -ENOSPC, "o $INDEX_ROOT residente do diretorio "
            "de destino encheu (dividir nos nao esta implementado)");

    /* Posicao ordenada: antes da primeira chave maior (a entrada LAST fica). */
    walk = offset;
    for (;;) {
        gntfs_index_t entry;
        int position = 1;                 /* 1 = continuar a procurar */

        r = gntfs_entry_parse(value + walk, used - walk, &entry);
        if (r < 0)
            return r;
        if ((entry.flags & GNTFS_INDEX_ENTRY_FLAG_LAST) == 0) {
            uint8_t key_chars = value[walk + 0x10 + 0x40];
            uint32_t key_bytes = (uint32_t)key_chars * 2;

            if (key_bytes + GNTFS_FILENAME_MIN > entry.filename_length)
                return -EINVAL;
            position = gntfs_collate(name_utf16, characters,
                value + walk + 0x10 + 0x42, key_chars);
            if (position == 0)
                return -EEXIST;           /* o nome ja existe nesta pasta */
        }
        if ((entry.flags & GNTFS_INDEX_ENTRY_FLAG_LAST) != 0 || position < 0) {
            memmove(value + walk + entry_length, value + walk, used - walk);
            memset(value + walk, 0, entry_length);
            gntfs_put64(value + walk, file_ref);
            gntfs_put16(value + walk + 8, (uint16_t)entry_length);
            gntfs_put16(value + walk + 0x0A, (uint16_t)body_length);
            gntfs_put16(value + walk + 0x0C, 0);     /* sem sub-no */
            memcpy(value + walk + 0x10, filename_body, body_length);
            gntfs_put32(value + base + 4, used + entry_length - base);
            return gntfs_write_record(fs, dir_ref, fs->record);
        }
        if (walk + entry.length > used)
            return -EINVAL;
        walk += entry.length;
    }
}

/*
 * Insere a entrada no indice do diretorio, seja ele uma raiz residente (folha)
 * ou uma arvore de registos INDX. O caminho da arvore e o normal -- o mkntfs e
 * o Windows criam sempre $INDEX_ALLOCATION na raiz -- por isso desce-se pelos
 * sub-nos ate a folha que cobre o nome novo e insere-se ai.
 *
 * O que nao se faz (ainda): dividir um no cheio (-ENOSPC) e inserir um nome
 * menor do que a primeira chave da folha (-ENOTSUP), porque a procura por nome
 * do ntfs-3g desce pelos separadores do pai e precisaria de os corrigir.
 */
static int
gntfs_index_insert(gntfs_t *fs, uint64_t dir_ref, uint64_t file_ref,
    const uint8_t *filename_body, uint32_t body_length,
    const uint8_t *name_utf16, uint32_t characters)
{
    gntfs_attr_t root_attr, alloc_attr;
    gntfs_run_t runs[GNTFS_RUN_MAX];
    uint8_t *node;
    size_t run_count = 0;
    uint64_t clusters = 0, vcn;
    uint32_t node_bytes, depth;
    int r;

    r = gntfs_record_load(fs, dir_ref, NULL);
    if (r < 0)
        return r;
    r = gntfs_find_attr(fs->record, fs->record_bytes, GNTFS_ATTR_INDEX_ROOT,
        "$I30", &root_attr);
    if (r <= 0)
        return r < 0 ? r : gntfs_fail(fs, -ENOTSUP,
            "o diretorio de destino nao tem $INDEX_ROOT $I30");
    if (root_attr.non_resident || root_attr.value_length < 0x20)
        return gntfs_fail(fs, -ENOTSUP,
            "o $INDEX_ROOT do diretorio de destino e non-resident");
    if ((gntfs_le32(root_attr.value + GNTFS_INDEX_ROOT_HEADER + 0x0C) & 1) == 0)
        return gntfs_reason_close(fs, gntfs_index_insert_resident(fs, dir_ref,
            file_ref, filename_body, body_length, name_utf16, characters));
    r = gntfs_find_attr(fs->record, fs->record_bytes, GNTFS_ATTR_INDEX_ALLOC,
        "$I30", &alloc_attr);
    if (r <= 0)
        return r < 0 ? r : gntfs_fail(fs, -ENOTSUP,
            "o $INDEX_ROOT diz que ha sub-nos mas falta o $INDEX_ALLOCATION");
    if (!alloc_attr.non_resident)
        return gntfs_fail(fs, -ENOTSUP,
            "o $INDEX_ALLOCATION do diretorio esta residente");
    r = gntfs_decode_runs(alloc_attr.runs, alloc_attr.runs_length, runs,
        GNTFS_RUN_MAX, &run_count, &clusters);
    if (r < 0)
        return gntfs_fail(fs, r, "corridas do $INDEX_ALLOCATION acima de 64");
    node_bytes = root_attr.value_length;
    node = malloc(node_bytes);
    if (node == NULL)
        return -ENOMEM;
    memcpy(node, root_attr.value, node_bytes);
    for (depth = 0; depth < GNTFS_DEPTH_MAX; depth++) {
        uint32_t base = depth == 0 ? GNTFS_INDEX_ROOT_HEADER :
            GNTFS_INDEX_RECORD_HEADER;
        uint32_t index_offset = gntfs_le32(node + base);
        uint32_t used = gntfs_le32(node + base + 4);
        uint32_t walk, end, offset_bytes;
        int found = 0;

        if (index_offset < 0x10 || base + used > node_bytes) {
            free(node);
            return -EINVAL;
        }
        walk = base + index_offset;
        end = base + used;
        vcn = 0;
        while (walk + 0x10 <= end) {
            gntfs_index_t entry;
            int position = 1;

            r = gntfs_entry_parse(node + walk, end - walk, &entry);
            if (r < 0)
                break;
            if ((entry.flags & GNTFS_INDEX_ENTRY_FLAG_LAST) == 0)
                position = gntfs_collate(name_utf16, characters,
                    node + walk + 0x10 + 0x42, node[walk + 0x10 + 0x40]);
            if (entry.has_child && (position <= 0 ||
                    (entry.flags & GNTFS_INDEX_ENTRY_FLAG_LAST) != 0)) {
                vcn = entry.child_vcn;
                found = 1;
                break;
            }
            if ((entry.flags & GNTFS_INDEX_ENTRY_FLAG_LAST) != 0)
                break;
            walk += entry.length;
        }
        if (!found) {
            free(node);
            GNTFS_TRACE("indice: no sem sub-no em profundidade %u\n",
                (unsigned)depth);
            return gntfs_fail(fs, -ENOTSUP,
                "arvore de indices do diretorio fora dos 8 niveis desta versao");
        }
        free(node);
        node = malloc(fs->index_bytes);
        if (node == NULL)
            return -ENOMEM;
        node_bytes = fs->index_bytes;
        offset_bytes = fs->index_bytes >= fs->cluster_bytes ?
            vcn * fs->cluster_bytes : vcn * fs->index_bytes;
        r = gntfs_read_runs(fs, runs, run_count, offset_bytes, node,
            fs->index_bytes);
        if (r < 0 || r != (int)fs->index_bytes ||
            memcmp(node, "INDX", 4) != 0) {
            free(node);
            GNTFS_TRACE("indice: INDX vcn=%llu ilegivel (%d)\n",
                (unsigned long long)vcn, r);
            return r < 0 ? r : -EIO;
        }
        r = gntfs_apply_fixups(node, fs->index_bytes);
        if (r < 0) {
            free(node);
            return r;
        }
        if ((gntfs_le32(node + GNTFS_INDEX_RECORD_HEADER + 0x0C) & 1) != 0)
            continue;                    /* ainda nao e folha: descer mais */
        /* Um nome menor que a primeira chave da folha exigiria mudar o
         * separador do pai: melhor recusar do que gravar algo que a procura
         * por nome nao encontra. */
        {
            uint32_t first = GNTFS_INDEX_RECORD_HEADER +
                gntfs_le32(node + GNTFS_INDEX_RECORD_HEADER);
            gntfs_index_t entry;

            if (first + 0x10 <= node_bytes &&
                gntfs_entry_parse(node + first, node_bytes - first, &entry) == 0 &&
                (entry.flags & GNTFS_INDEX_ENTRY_FLAG_LAST) == 0 &&
                gntfs_collate(name_utf16, characters, node + first + 0x10 + 0x42,
                    node[first + 0x10 + 0x40]) < 0) {
                free(node);
                GNTFS_TRACE("indice: nome antes da 1.a chave da folha\n");
                return gntfs_fail(fs, -ENOTSUP, "indice do diretorio em arvore: "
                    "o nome cai antes da 1.a chave da folha (dividir nos nao "
                    "esta implementado)");
            }
        }
        /*
         * O mesmo do lado de cima: a folha pode ter um limite superior (a
         * entrada de fim com o nome do separador do pai). Se o nome novo for
         * maior do que esse limite, o separador do pai deixaria de valer e a
         * procura por nome do ntfs-3g iria para outra folha. Atualizar o
         * separador (e a entrada de fim) e o passo seguinte; aqui recusa-se.
         */
        {
            uint32_t first = GNTFS_INDEX_RECORD_HEADER +
                gntfs_le32(node + GNTFS_INDEX_RECORD_HEADER);
            uint32_t end = GNTFS_INDEX_RECORD_HEADER +
                gntfs_le32(node + GNTFS_INDEX_RECORD_HEADER + 4);
            uint32_t walk = first;
            gntfs_index_t entry;

            while (walk + 0x10 <= end) {
                if (gntfs_entry_parse(node + walk, end - walk, &entry) < 0)
                    break;
                if ((entry.flags & GNTFS_INDEX_ENTRY_FLAG_LAST) != 0) {
                    /* A entrada de fim so tem nome quando a folha tem limite
                     * superior (separador do pai). Sem esse nome (o caso
                     * normal) nao ha nada a comparar. */
                    if (entry.length >= 0x42 + 2 &&
                        node[walk + 0x10 + 0x40] != 0) {
                        uint8_t chars = node[walk + 0x10 + 0x40];

                        if (gntfs_collate(name_utf16, characters,
                                node + walk + 0x10 + 0x42, chars) > 0) {
                            free(node);
                            GNTFS_TRACE("indice: nome depois do limite "
                                "superior da folha\n");
                            return gntfs_fail(fs, -ENOTSUP, "indice do "
                                "diretorio em arvore: o nome passa o limite "
                                "superior da folha (separador do pai)");
                        }
                    }
                    break;
                }
                walk += entry.length;
            }
        }
        r = gntfs_node_insert(node, node_bytes, GNTFS_INDEX_RECORD_HEADER,
            file_ref, filename_body, body_length, name_utf16, characters);
        if (r < 0) {
            GNTFS_TRACE("indice: folha cheia/erro na insercao (%d, %u bytes "
                "usados de %u)\n", r, gntfs_le32(node + 0x18 + 4),
                gntfs_le32(node + 0x18 + 8));
            free(node);
            if (r == -ENOSPC)
                return gntfs_fail(fs, -ENOSPC, "folha do indice do diretorio "
                    "de destino cheia (dividir nos nao esta implementado)");
            return gntfs_reason_close(fs, r);
        }
        r = gntfs_set_fixups(node, fs->index_bytes,
            gntfs_record_sequence(fs, node));
        if (r < 0) {
            free(node);
            return r;
        }
        r = gntfs_write_runs(fs, runs, run_count, offset_bytes, node,
            fs->index_bytes);
        free(node);
        if (r < 0)
            return r;
        return r == (int)fs->index_bytes ? 0 : -EIO;
    }
    free(node);
    return -ERANGE;
}

/* --------------------------------------------------------------------------
 * Criacao de ficheiros
 * ------------------------------------------------------------------------ */
/* Acima disto o $DATA deixa de ser residente e passa a usar clusters. */
#define GNTFS_DATA_RESIDENT_MAX 700u

/* Sequencia para um registo novo: 1 se nunca foi usado, senao o anterior + 1.
 * (O cabecalho tem de ser lido ate ao offset 0x12: 16 bytes nao chegavam.) */
static uint16_t
gntfs_record_next_sequence(gntfs_t *fs, uint64_t number)
{
    uint8_t header[32];
    uint64_t offset = number * fs->record_bytes;
    int r;

    if (fs->mft_run_count == 0)
        r = gntfs_read_at(fs, fs->mft_lcn * fs->cluster_bytes + offset,
            header, sizeof(header));
    else
        r = gntfs_read_runs(fs, fs->mft_runs, fs->mft_run_count, offset,
            header, sizeof(header));
    if (r < 0 || memcmp(header, "FILE", 4) != 0)
        return 1;
    return (uint16_t)(gntfs_le16(header + 0x10) + 1);
}

/* Numero de sequencia que o registo "number" tem agora (0 se ilegivel). */
static uint16_t
gntfs_record_seq_of(gntfs_t *fs, uint64_t number)
{
    uint8_t header[32];
    uint64_t offset = number * fs->record_bytes;
    int r;

    if (fs->mft_run_count == 0)
        r = gntfs_read_at(fs, fs->mft_lcn * fs->cluster_bytes + offset,
            header, sizeof(header));
    else
        r = gntfs_read_runs(fs, fs->mft_runs, fs->mft_run_count, offset,
            header, sizeof(header));
    if (r < 0 || memcmp(header, "FILE", 4) != 0)
        return 0;
    return gntfs_le16(header + 0x10);
}

/* Valor de $STANDARD_INFORMATION (48 bytes no NTFS 1.2, 72 no 3.x). */
static uint32_t
gntfs_standard_value(uint8_t *out, const gntfs_t *fs, uint64_t ctime,
    uint64_t mtime, uint64_t atime, uint32_t file_flags, uint32_t security_id)
{
    uint32_t length = fs->version_major >= 3 ? 72 : 48;

    memset(out, 0, length);
    gntfs_put64(out, ctime);
    gntfs_put64(out + 0x08, mtime);
    gntfs_put64(out + 0x10, mtime);
    gntfs_put64(out + 0x18, atime);
    gntfs_put32(out + 0x20, file_flags);
    gntfs_put32(out + 0x24, 0);                  /* max_versions */
    gntfs_put32(out + 0x28, 1);                  /* version */
    gntfs_put32(out + 0x2C, 0);                  /* class_id */
    if (length == 72) {
        gntfs_put32(out + 0x30, 0);              /* owner_id */
        gntfs_put32(out + 0x34, security_id);
        gntfs_put64(out + 0x38, 0);              /* quota_charged */
        gntfs_put64(out + 0x40, 0);              /* usn */
    }
    return length;
}

/* Le o security_id de um registo (para o ficheiro novo herdar o do pai). */
static uint32_t
gntfs_record_security_id(gntfs_t *fs, uint64_t number)
{
    gntfs_attr_t attr;
    uint32_t value = 0;

    if (gntfs_record_load(fs, number, NULL) < 0)
        return 0;
    if (gntfs_find_unnamed_attr(fs->record, fs->record_bytes, GNTFS_ATTR_STANDARD,
            &attr) <= 0)
        return 0;
    if (attr.value_length >= 0x38 && !attr.non_resident)
        value = gntfs_le32(attr.value + 0x34);
    return value;
}

/*
 * Cria um ficheiro em "dir_ref" com "length" bytes de "data" (pode ser NULL com
 * length 0, para so criar). Devolve 0 ou -errno; "created" pode ser NULL.
 *
 * Ordem: valida o nome, aloca clusters (so se o $DATA nao couber residente),
 * escolhe um registo no $MFT, escreve o registo FILE (SI + FN + DATA) e insere a
 * entrada no indice do diretorio. Se algo falhar a meio, o que ja estava marcado
 * e desfeito para o volume nao ficar com lixo alocado.
 */
/* Numero de clusters por bloco de indice, como o campo de 1 byte do
 * $INDEX_ROOT o guarda: positivo quando o bloco e maior ou igual ao cluster,
 * negativo (-N = 2^N bytes) quando e menor. */
static uint8_t
gntfs_index_clusters_byte(const gntfs_t *fs)
{
    uint32_t clusters = fs->index_bytes / fs->cluster_bytes;

    if (clusters >= 1)
        return (uint8_t)clusters;
    {
        uint32_t power = 0, size = fs->index_bytes;

        while (size > 1) {
            size >>= 1;
            power++;
        }
        return (uint8_t)(256 - power);
    }
}

/*
 * Valor do $INDEX_ROOT ($I30) de uma pasta vazia: cabecalho do indice com a
 * entrada de fim (LAST) e "room" bytes no total. O espaco a seguir a entrada de
 * fim fica reservado para as entradas que a pasta ganhar depois, ate ao tamanho
 * do bloco de indice.
 */
static int
gntfs_index_root_empty(gntfs_t *fs, uint8_t *out, uint32_t room)
{
    uint32_t entries = 0x10;         /* cabecalho do indice: entries_offset */
    uint32_t used, end;

    if (room < 0x10 + entries + 0x10)
        return -ENOSPC;
    memset(out, 0, room);
    gntfs_put32(out, GNTFS_ATTR_FILENAME);        /* o que o indice indexa */
    gntfs_put32(out + 4, 1);                     /* colacao FILE_NAME */
    gntfs_put32(out + 8, fs->index_bytes);        /* tamanho do bloco */
    out[0x0C] = gntfs_index_clusters_byte(fs);
    used = entries + 0x10;                        /* + entrada de fim */
    gntfs_put32(out + 0x10, entries);             /* index_entries_offset */
    gntfs_put32(out + 0x14, used);                /* index_entries_size */
    gntfs_put32(out + 0x18, room - 0x10);         /* node_allocated_size */
    gntfs_put32(out + 0x1C, 0);                   /* folha, sem sub-nos */
    /* Entrada de fim: sem referencia, comprimento 0x10, flags LAST. */
    end = 0x10 + used - 0x10;
    gntfs_put16(out + end + 8, 0x10);
    gntfs_put16(out + end + 0x0A, 0);
    gntfs_put16(out + end + 0x0C, (uint16_t)GNTFS_INDEX_ENTRY_FLAG_LAST);
    return 0;
}

static int
gntfs_create_in_dir(gntfs_t *fs, uint64_t dir_ref, const char *name,
    const void *data, uint64_t length, int is_dir, gntfs_dirent_t *created)
{
    uint8_t name_utf16[2 * (GNTFS_NAME_MAX + 1)];
    uint8_t filename_body[0x42 + 2 * GNTFS_NAME_MAX];
    uint8_t standard[72];
    uint8_t runs[64];
    uint8_t *buffer = NULL;
    gntfs_dirent_t probe;
    uint64_t dir_sequence, record = 0, lcn = 0, clusters = 0;
    uint64_t allocated, now = gntfs_now_filetime();
    uint64_t parent_ref, file_ref;
    uint32_t characters = 0, body_length, offset, runs_length = 0;
    uint32_t standard_length, security_id;
    uint16_t sequence;
    int resident, r;

    if (!fs->writable)
        return -EROFS;
    r = gntfs_name_check(name, &characters);
    if (r < 0)
        return r;
    r = gntfs_utf8_to_utf16(name, name_utf16, sizeof(name_utf16));
    if (r < 0)
        return r;
    if ((uint32_t)r != characters)
        return -EINVAL;
    r = gntfs_dir_find(fs, dir_ref, name, &probe);
    if (r < 0)
        return r;
    if (r == 1)
        return -EEXIST;
    dir_sequence = gntfs_record_seq_of(fs, dir_ref);
    if (dir_sequence == 0)
        return -EIO;
    parent_ref = dir_ref | ((uint64_t)dir_sequence << 48);
    security_id = gntfs_record_security_id(fs, dir_ref);

    resident = is_dir || length <= GNTFS_DATA_RESIDENT_MAX;
    if (!resident) {
        clusters = (length + fs->cluster_bytes - 1) / fs->cluster_bytes;
        if (clusters == 0)
            clusters = 1;
        r = gntfs_alloc_clusters(fs, clusters, &lcn);
        if (r <= 0)
            return r < 0 ? r : -ENOSPC;
    }
    r = gntfs_mft_alloc_record(fs, &record);
    if (r < 0) {
        if (fs->reason[0] == '\0')
            gntfs_fail(fs, r, "o $MFT nao tem registos livres e nao foi "
                "possivel cresce-lo");
        goto undo_clusters;
    }
    sequence = gntfs_record_next_sequence(fs, record);
    buffer = malloc(fs->record_bytes);
    if (buffer == NULL) {
        r = -ENOMEM;
        goto undo_record;
    }
    if (!resident) {
        gntfs_run_t run;

        run.vcn = 0;
        run.lcn = lcn;
        run.clusters = clusters;
        r = gntfs_encode_runs(&run, 1, runs, sizeof(runs), &runs_length);
        if (r < 0)
            goto undo_buffer;
        if (data != NULL && length != 0) {
            uint64_t written = 0;

            while (written < length) {
                uint32_t take = (uint32_t)(length - written);

                if (take > 0x00100000u)
                    take = 0x00100000u;
                r = gntfs_write_at(fs, lcn * fs->cluster_bytes + written,
                    (const uint8_t *)data + written, take);
                if (r < 0)
                    goto undo_buffer;
                written += take;
            }
        }
    }
    allocated = resident ? length : clusters * fs->cluster_bytes;
    file_ref = record | ((uint64_t)sequence << 48);
    gntfs_filename_fill(filename_body, parent_ref, now, now, now, allocated,
        length, is_dir ? GNTFS_FILE_DIRECTORY : 0, GNTFS_NS_WIN32, name_utf16,
        characters);
    body_length = 0x42 + characters * 2;
    standard_length = gntfs_standard_value(standard, fs, now, now, now,
        is_dir ? GNTFS_FILE_DIRECTORY : 0, security_id);

    gntfs_record_begin(buffer, fs->record_bytes, sequence,
        (uint16_t)(GNTFS_RECORD_FLAG_IN_USE |
            (is_dir ? GNTFS_RECORD_FLAG_DIRECTORY : 0)), 1);
    offset = GNTFS_ATTR_OFFSET;
    r = gntfs_attr_put_resident(buffer, &offset, fs->record_bytes,
        GNTFS_ATTR_STANDARD, NULL, standard, standard_length, 0);
    if (r == 0)
        r = gntfs_attr_put_resident(buffer, &offset, fs->record_bytes,
            GNTFS_ATTR_FILENAME, NULL, filename_body, body_length, 1);
    if (r == 0) {
        if (is_dir) {
            /*
             * Pasta: em vez de $DATA leva o $INDEX_ROOT ($I30) vazio. O valor
             * ocupa o espaco que sobra no registo (ate ao tamanho do bloco de
             * indice), para as primeiras entradas caberem sem crescer nada.
             */
            uint8_t index_value[0x400];
            uint32_t room = fs->record_bytes - offset - 8;

            if (room > 0x18 + 8)
                room -= 0x18 + 8;                 /* cabecalho do atributo */
            room &= ~7u;
            if (room > fs->index_bytes)
                room = fs->index_bytes;
            if (room > sizeof(index_value))
                room = (uint32_t)sizeof(index_value);
            r = gntfs_index_root_empty(fs, index_value, room);
            if (r == 0)
                r = gntfs_attr_put_resident(buffer, &offset, fs->record_bytes,
                    GNTFS_ATTR_INDEX_ROOT, "$I30", index_value, room, 2);
        } else if (resident) {
            r = gntfs_attr_put_resident(buffer, &offset, fs->record_bytes,
                GNTFS_ATTR_DATA, NULL, data, (uint32_t)length, 2);
        } else {
            r = gntfs_attr_put_nonresident(buffer, &offset, fs->record_bytes,
                GNTFS_ATTR_DATA, NULL, runs, runs_length, 0, clusters - 1,
                allocated, length, length, 2);
        }
    }
    if (r < 0)
        goto undo_buffer;
    gntfs_record_end(buffer, offset);
    gntfs_put16(buffer + 0x28, 3);            /* next_attribute_id */
    gntfs_put32(buffer + 0x2C, (uint32_t)record);   /* mft_record_number */
    r = gntfs_write_record(fs, record, buffer);
    if (r < 0)
        goto undo_buffer;
    r = gntfs_index_insert(fs, dir_ref, file_ref, filename_body, body_length,
        name_utf16, characters);
    if (r < 0)
        goto undo_record;
    free(buffer);
    if (created != NULL) {
        memset(created, 0, sizeof(*created));
        snprintf(created->name, sizeof(created->name), "%s", name);
        created->mft_ref = record;
        created->size = length;
        created->allocated = allocated;
        created->is_dir = is_dir ? 1 : 0;
        created->ctime = now;
        created->mtime = now;
        created->atime = now;
        created->namespace = GNTFS_NS_WIN32;
    }
    return 0;

undo_buffer:
    free(buffer);
undo_record:
    gntfs_mft_record_set_used(fs, record, 0);
undo_clusters:
    if (!resident && clusters != 0)
        gntfs_free_clusters_range(fs, lcn, clusters);
    return r;
}

static int gntfs_mft_update_mirror(gntfs_t *fs);

/*
 * Reescreve o registo "number" com um $DATA novo (clusters e tamanhos),
 * copiando todos os outros atributos tal e qual. E este o caminho para crescer
 * um ficheiro (mais clusters) e para crescer o $MFT (o registo 0 muda de
 * tamanho). "patch_allocated"/"patch_real" maiores que zero atualizam tambem o
 * $Filename (o $MFT e o unico caso em que isso interessa).
 *
 * Se o registo tiver $ATTRIBUTE_LIST, os descritores de la ficariam a apontar
 * para tamanhos antigos: nesse caso recusa-se (-ENOTSUP) em vez de mentir.
 */
static int
gntfs_record_rewrite_data(gntfs_t *fs, uint64_t number, const void *runs,
    uint32_t runs_length, uint64_t first_vcn, uint64_t last_vcn,
    uint64_t allocated, uint64_t data_size, uint64_t initialized,
    uint64_t patch_allocated, uint64_t patch_real, uint16_t data_id)
{
    uint8_t *source, *target;
    uint32_t cursor, offset;
    uint32_t data_at = 0, data_total;
    uint16_t sequence;
    gntfs_attr_t dummy;
    int r;

    if (!fs->writable)
        return -EROFS;
    r = gntfs_record_load(fs, number, NULL);
    if (r < 0)
        return r;
    r = gntfs_find_attr(fs->record, fs->record_bytes, GNTFS_ATTR_ATTR_LIST, NULL,
        &dummy);
    if (r != 0)
        return r < 0 ? r : -ENOTSUP;
    source = malloc(fs->record_bytes);
    target = malloc(fs->record_bytes);
    if (source == NULL || target == NULL) {
        free(source);
        free(target);
        return -ENOMEM;
    }
    memcpy(source, fs->record, fs->record_bytes);
    sequence = gntfs_record_seq_of(fs, number);
    gntfs_record_begin(target, fs->record_bytes, sequence,
        gntfs_le16(source + 0x16), gntfs_le16(source + 0x12));
    gntfs_put16(target + 0x28, gntfs_le16(source + 0x28));
    gntfs_put32(target + 0x2C, (uint32_t)number);
    offset = GNTFS_ATTR_OFFSET;
    cursor = gntfs_le16(source + 0x14);
    for (;;) {
        uint32_t start = cursor;
        uint32_t length;

        r = gntfs_next_attr(source, fs->record_bytes, &cursor, &dummy);
        if (r < 0)
            break;
        if (r == 0)
            break;
        if (dummy.type == GNTFS_ATTR_DATA && !dummy.named && !dummy.non_resident &&
                runs != NULL)
            continue;                        /* residente: substituido abaixo */
        if (dummy.type == GNTFS_ATTR_DATA && !dummy.named &&
                dummy.non_resident && runs != NULL)
            continue;                        /* non-residente: idem */
        length = dummy.length;
        if (offset + length > fs->record_bytes) {
            r = -ENOSPC;
            break;
        }
        memcpy(target + offset, source + start, length);
        if (dummy.type == GNTFS_ATTR_FILENAME && !dummy.non_resident &&
            dummy.value_length >= 0x38 && patch_allocated != 0 &&
            patch_real != 0) {
            uint32_t value_start = offset +
                (uint32_t)(dummy.value - source);

            gntfs_put64(target + value_start + 0x28, patch_allocated);
            gntfs_put64(target + value_start + 0x30, patch_real);
        }
        offset += length;
    }
    if (r < 0) {
        free(source);
        free(target);
        return r;
    }
    /*
     * O $DATA novo volta ao lugar do antigo (a ordem dos atributos importa: o
     * NTFS mantem-nos ordenados por tipo) e a lista fecha-se com o marcador.
     */
    if (runs != NULL && runs_length != 0) {
        data_total = (0x40 + runs_length + 7) & ~7u;
        if (offset + data_total > fs->record_bytes) {
            free(source);
            free(target);
            return -ENOSPC;
        }
        if (data_at != 0 && data_at < offset) {
            /* Abrir espaco no lugar do $DATA antigo, para a ordem por tipo se
             * manter. O atributo novo e escrito no inicio desse espaco. */
            memmove(target + data_at + data_total, target + data_at,
                offset - data_at);
        } else {
            data_at = offset;
        }
        offset += data_total;
        r = gntfs_attr_put_nonresident(target, &data_at, fs->record_bytes,
            GNTFS_ATTR_DATA, NULL, runs, runs_length, first_vcn, last_vcn,
            allocated, data_size, initialized, data_id);
        if (r < 0) {
            free(source);
            free(target);
            return r;
        }
    }
    gntfs_record_end(target, offset);
    r = gntfs_write_record(fs, number, target);
    free(source);
    free(target);
    if (r < 0)
        return r;
    if (number == GNTFS_MFT_RECORD) {
        /* O registo 0 mudou: as corridas do $MFT sao outras e o espelho
         * ($MFTMirr) tem de acompanhar. */
        fs->mft_run_count = 0;
        r = gntfs_load_mft(fs);
        if (r < 0)
            return r;
        return gntfs_mft_update_mirror(fs);
    }
    return 0;
}

/*
 * O $MFTMirr guarda uma copia dos primeiros registos do $MFT (o maior entre 4
 * registos e 1 cluster). Sempre que o registo 0 muda -- crescer o $MFT -- a
 * copia fica desatualizada e o ntfsfix nota.
 */
static int
gntfs_mft_update_mirror(gntfs_t *fs)
{
    gntfs_attr_t attr;
    gntfs_run_t runs[GNTFS_RUN_MAX];
    uint8_t *buffer;
    uint64_t clusters = 0, records, mft_records, index;
    size_t run_count = 0;
    int r;

    if (!fs->writable)
        return -EROFS;
    r = gntfs_record_load(fs, GNTFS_MFTMIRR_RECORD, NULL);
    if (r < 0)
        return r;
    r = gntfs_find_unnamed_attr(fs->record, fs->record_bytes, GNTFS_ATTR_DATA,
        &attr);
    if (r <= 0)
        return r < 0 ? r : -ENOTSUP;
    if (!attr.non_resident)
        return -ENOTSUP;
    r = gntfs_decode_runs(attr.runs, attr.runs_length, runs, GNTFS_RUN_MAX,
        &run_count, &clusters);
    if (r < 0)
        return r;
    records = attr.data_size / fs->record_bytes;
    if (records == 0)
        records = clusters * fs->cluster_bytes / fs->record_bytes;
    mft_records = fs->mft_bytes / fs->record_bytes;
    if (records > mft_records)
        records = mft_records;
    buffer = malloc(fs->record_bytes);
    if (buffer == NULL)
        return -ENOMEM;
    r = 0;
    for (index = 0; index < records; index++) {
        r = gntfs_read_record_into(fs, index, buffer);
        if (r < 0)
            break;
        /* O espelho tem de ficar com a mesma forma em disco (com o update
         * sequence aplicado outra vez). */
        r = gntfs_set_fixups(buffer, fs->record_bytes,
            gntfs_record_sequence(fs, buffer));
        if (r < 0)
            break;
        r = gntfs_write_runs(fs, runs, run_count, index * fs->record_bytes,
            buffer, fs->record_bytes);
        if (r < 0)
            break;
        if (r != (int)fs->record_bytes) {
            r = -EIO;
            break;
        }
        r = 0;
    }
    free(buffer);
    return r;
}

/*
 * Cresce o $MFT um cluster: aloca no $Bitmap, acrescenta a corrida ao $DATA do
 * registo 0, alarga o $MFT::$BITMAP (residente) para cobrir os registos novos e
 * atualiza o $MFTMirr. Os registos novos ficam livres: quem chamou escolhe um.
 *
 * Recusa (-ENOTSUP) os casos que exigiriam mexer em $ATTRIBUTE_LIST ou no
 * bitmap non-residente do $MFT (volumes muito grandes): mais vale falhar do que
 * deixar o volume inconsistente.
 */
static int
gntfs_mft_extend(gntfs_t *fs)
{
    gntfs_attr_t data_attr, bitmap_attr;
    uint8_t *buffer = NULL, *bitmap = NULL;
    uint8_t runs_bytes[GNTFS_RUN_MAX * 17 + 8];
    uint8_t bitmap_runs_bytes[GNTFS_RUN_MAX * 17 + 8];
    gntfs_run_t runs[GNTFS_RUN_MAX + 1];
    gntfs_run_t bitmap_runs[GNTFS_RUN_MAX + 1];
    size_t run_count = fs->mft_run_count;
    size_t bitmap_run_count = 0;
    uint64_t clusters = fs->mft_clusters, lcn = 0, bitmap_lcn = 0;
    uint64_t records, new_records, new_bytes, data_bytes, allocated;
    uint64_t bitmap_allocated = 0, bitmap_data = 0, bitmap_size = 0;
    uint64_t bitmap_want = 0;
    uint32_t offset, runs_length = 0, bitmap_length = 0;
    uint32_t bitmap_runs_length = 0, i;
    uint16_t sequence;
    gntfs_attr_t extra;
    int bitmap_resident;
    int r;

    if (!fs->writable)
        return -EROFS;
    if (run_count == 0 || run_count >= GNTFS_RUN_MAX)
        return -ENOTSUP;
    records = fs->mft_bytes / fs->record_bytes;
    new_records = records + fs->cluster_bytes / fs->record_bytes;
    new_bytes = (new_records + 7) / 8;
    if (new_bytes > 0x10000)
        return -ENOTSUP;
    /* Alocar primeiro: gntfs_alloc_clusters carrega o registo 6 para fs->record,
     * por isso a leitura do registo 0 tem de vir depois. */
    r = gntfs_alloc_clusters(fs, 1, &lcn);
    if (r <= 0)
        return r < 0 ? r : -ENOSPC;
    r = gntfs_record_load(fs, GNTFS_MFT_RECORD, NULL);
    if (r < 0)
        goto undo;
    /* $ATTRIBUTE_LIST no registo 0: os descritores ficariam desatualizados. */
    r = gntfs_find_attr(fs->record, fs->record_bytes, GNTFS_ATTR_ATTR_LIST, NULL,
        &extra);
    if (r != 0) {
        r = r < 0 ? r : -ENOTSUP;
        goto undo;
    }
    r = gntfs_find_unnamed_attr(fs->record, fs->record_bytes, GNTFS_ATTR_DATA,
        &data_attr);
    if (r <= 0) {
        r = r < 0 ? r : -ENOTSUP;
        goto undo;
    }
    if (!data_attr.non_resident) {
        r = -ENOTSUP;
        goto undo;
    }
    r = gntfs_find_unnamed_attr(fs->record, fs->record_bytes, GNTFS_ATTR_BITMAP,
        &bitmap_attr);
    if (r <= 0) {
        r = r < 0 ? r : -ENOTSUP;
        goto undo;
    }
    bitmap_resident = !bitmap_attr.non_resident;
    if (bitmap_resident) {
        if (bitmap_attr.value_length > new_bytes) {
            r = -EINVAL;
            goto undo;
        }
        bitmap_size = new_bytes;
    } else {
        /*
         * O mkntfs deixa o bitmap do $MFT *fora* do registo: o valor vive nos
         * clusters do proprio bitmap (data size pequeno, allocated size = 1
         * cluster). Crescer o $MFT so precisa de mais bytes quando se passa um
         * multiplo de 8 registos; quando passa, pede-se espaco ao $Bitmap.
         */
        uint64_t bitmap_clusters = 0;

        r = gntfs_decode_runs(bitmap_attr.runs, bitmap_attr.runs_length,
            bitmap_runs, GNTFS_RUN_MAX, &bitmap_run_count, &bitmap_clusters);
        if (r < 0)
            goto undo;
        if (bitmap_run_count == 0) {
            r = -ENOTSUP;
            goto undo;
        }
        bitmap_data = bitmap_attr.data_size;
        bitmap_allocated = bitmap_attr.allocated_size != 0 ?
            bitmap_attr.allocated_size : bitmap_clusters * fs->cluster_bytes;
        if (new_bytes > bitmap_allocated) {
            uint64_t want = (new_bytes - bitmap_allocated +
                fs->cluster_bytes - 1) / fs->cluster_bytes;

            if (bitmap_run_count >= GNTFS_RUN_MAX) {
                r = -ENOTSUP;
                goto undo;
            }
            r = gntfs_alloc_clusters(fs, want, &bitmap_lcn);
            if (r <= 0) {
                r = r < 0 ? r : -ENOSPC;
                goto undo;
            }
            bitmap_want = want;
            if (bitmap_runs[bitmap_run_count - 1].lcn +
                    bitmap_runs[bitmap_run_count - 1].clusters == bitmap_lcn) {
                bitmap_runs[bitmap_run_count - 1].clusters += want;
            } else {
                bitmap_runs[bitmap_run_count].vcn = bitmap_clusters;
                bitmap_runs[bitmap_run_count].lcn = bitmap_lcn;
                bitmap_runs[bitmap_run_count].clusters = want;
                bitmap_run_count++;
            }
            bitmap_allocated += want * fs->cluster_bytes;
        }
        /* O runlist do bitmap tem de ir sempre no atributo (mesmo quando o
         * valor caiba no espaco que ja existia). */
        r = gntfs_encode_runs(bitmap_runs, bitmap_run_count, bitmap_runs_bytes,
            sizeof(bitmap_runs_bytes), &bitmap_runs_length);
        if (r < 0)
            goto undo;
        bitmap_size = new_bytes > bitmap_data ? new_bytes : bitmap_data;
    }
    /* Copiar as corridas do $MFT e acrescentar o cluster novo (ou estender a
     * ultima corrida, quando calha em seguida). */
    for (i = 0; i < run_count; i++)
        runs[i] = fs->mft_runs[i];
    if (runs[run_count - 1].lcn + runs[run_count - 1].clusters == lcn) {
        runs[run_count - 1].clusters++;
        clusters++;
    } else {
        runs[run_count].vcn = clusters;
        runs[run_count].lcn = lcn;
        runs[run_count].clusters = 1;
        run_count++;
        clusters++;
    }
    r = gntfs_encode_runs(runs, run_count, runs_bytes, sizeof(runs_bytes),
        &runs_length);
    if (r < 0)
        goto undo;
    data_bytes = new_records * fs->record_bytes;
    allocated = clusters * fs->cluster_bytes;
    bitmap = malloc((size_t)bitmap_size);
    buffer = malloc(fs->record_bytes);
    if (bitmap == NULL || buffer == NULL) {
        free(bitmap);
        free(buffer);
        r = -ENOMEM;
        goto undo;
    }
    memset(bitmap, 0, (size_t)bitmap_size);
    if (bitmap_resident) {
        memcpy(bitmap, bitmap_attr.value, bitmap_attr.value_length);
        bitmap_length = (uint32_t)new_bytes;
    } else {
        /*
         * Trazer o bitmap para memoria, deixar livres os registos que o $MFT
         * esta a ganhar e grava-lo de volta (o valor pode ter crescido).
         */
        uint64_t read_bytes = bitmap_data < bitmap_size ? bitmap_data :
            bitmap_size;

        if (read_bytes != 0) {
            r = gntfs_read_runs(fs, bitmap_runs, bitmap_run_count, 0, bitmap,
                (uint32_t)read_bytes);
            if (r < 0 || r != (int)read_bytes) {
                free(bitmap);
                free(buffer);
                r = r < 0 ? r : -EIO;
                goto undo;
            }
        }
        for (i = (uint32_t)records; i < (uint32_t)new_records; i++)
            bitmap[i / 8] &= (uint8_t)~(1u << (i % 8));
        r = gntfs_write_runs(fs, bitmap_runs, bitmap_run_count, 0, bitmap,
            (uint32_t)bitmap_size);
        if (r < 0 || r != (int)bitmap_size) {
            free(bitmap);
            free(buffer);
            r = r < 0 ? r : -EIO;
            goto undo;
        }
        bitmap_length = (uint32_t)bitmap_size;
    }
    sequence = gntfs_record_seq_of(fs, GNTFS_MFT_RECORD);
    gntfs_record_begin(buffer, fs->record_bytes, sequence,
        GNTFS_RECORD_FLAG_IN_USE, 1);
    offset = GNTFS_ATTR_OFFSET;
    /* $STANDARD_INFORMATION e $Filename sao copiados tal e qual (o nome fica),
     * mas os tamanhos do $Filename passam a refletir o $MFT maior. */
    {
        gntfs_attr_t std_attr, name_attr;
        uint8_t name_value[0x42 + 2 * 64];

        if (gntfs_find_unnamed_attr(fs->record, fs->record_bytes,
                GNTFS_ATTR_STANDARD, &std_attr) <= 0 ||
            gntfs_find_unnamed_attr(fs->record, fs->record_bytes,
                GNTFS_ATTR_FILENAME, &name_attr) <= 0 ||
            name_attr.non_resident || name_attr.value_length > sizeof(name_value)) {
            free(bitmap);
            free(buffer);
            r = -ENOTSUP;
            goto undo;
        }
        memcpy(name_value, name_attr.value, name_attr.value_length);
        gntfs_put64(name_value + 0x28, allocated);
        gntfs_put64(name_value + 0x30, data_bytes);
        r = gntfs_attr_put_resident(buffer, &offset, fs->record_bytes,
            GNTFS_ATTR_STANDARD, NULL, std_attr.value, std_attr.value_length, 0);
        if (r == 0)
            r = gntfs_attr_put_resident(buffer, &offset, fs->record_bytes,
                GNTFS_ATTR_FILENAME, NULL, name_value,
                name_attr.value_length, 1);
    }
    if (r == 0)
        r = gntfs_attr_put_nonresident(buffer, &offset, fs->record_bytes,
            GNTFS_ATTR_DATA, NULL, runs_bytes, runs_length, 0, clusters - 1,
            allocated, data_bytes, data_bytes, 2);
    if (r == 0) {
        if (bitmap_resident) {
            r = gntfs_attr_put_resident(buffer, &offset, fs->record_bytes,
                GNTFS_ATTR_BITMAP, NULL, bitmap, bitmap_length, 3);
        } else {
            uint64_t total = bitmap_allocated / fs->cluster_bytes;

            r = gntfs_attr_put_nonresident(buffer, &offset, fs->record_bytes,
                GNTFS_ATTR_BITMAP, NULL, bitmap_runs_bytes, bitmap_runs_length,
                0, total != 0 ? total - 1 : 0, bitmap_allocated, bitmap_length,
                bitmap_length, 3);
        }
    }
    free(bitmap);
    if (r < 0) {
        free(buffer);
        goto undo;
    }
    gntfs_record_end(buffer, offset);
    gntfs_put16(buffer + 0x28, 4);            /* next_attribute_id */
    r = gntfs_write_record(fs, GNTFS_MFT_RECORD, buffer);
    free(buffer);
    if (r < 0)
        goto undo;
    fs->mft_run_count = 0;
    r = gntfs_load_mft(fs);
    if (r < 0)
        return r;
    return gntfs_mft_update_mirror(fs);

undo:
    if (bitmap_lcn != 0 && bitmap_want != 0)
        gntfs_free_clusters_range(fs, bitmap_lcn, bitmap_want);
    if (lcn != 0)
        gntfs_free_clusters_range(fs, lcn, 1);
    return r;
}

/* Tira a entrada com este nome do $INDEX_ROOT do diretorio (contrario do
 * gntfs_index_insert). Tambem so aceita indices residentes de folha. */
static int
gntfs_index_remove_resident(gntfs_t *fs, uint64_t dir_ref,
    const uint8_t *name_utf16, uint32_t characters)
{
    gntfs_attr_t attr;
    uint8_t *value;
    uint32_t base, offset, used, walk;
    int r;

    r = gntfs_record_load(fs, dir_ref, NULL);
    if (r < 0)
        return r;
    r = gntfs_find_attr(fs->record, fs->record_bytes, GNTFS_ATTR_INDEX_ROOT,
        "$I30", &attr);
    if (r <= 0)
        return r < 0 ? r : -ENOTSUP;
    if (attr.non_resident || attr.value_length < GNTFS_INDEX_ROOT_HEADER + 0x10)
        return -ENOTSUP;
    value = (uint8_t *)attr.value;
    base = GNTFS_INDEX_ROOT_HEADER;
    offset = base + gntfs_le32(value + base);
    used = base + gntfs_le32(value + base + 4);
    if ((gntfs_le32(value + base + 0x0C) & 1) != 0)
        return -ENOTSUP;                 /* arvore: ha sub-nos */
    walk = offset;
    while (walk + 0x10 <= used) {
        gntfs_index_t entry;

        r = gntfs_entry_parse(value + walk, used - walk, &entry);
        if (r < 0)
            return r;
        if ((entry.flags & GNTFS_INDEX_ENTRY_FLAG_LAST) != 0)
            return -ENOENT;
        if (gntfs_collate(name_utf16, characters, value + walk + 0x10 + 0x42,
                value[walk + 0x10 + 0x40]) == 0) {
            memmove(value + walk, value + walk + entry.length,
                used - walk - entry.length);
            gntfs_put32(value + base + 4,
                used - entry.length - base);
            return gntfs_write_record(fs, dir_ref, fs->record);
        }
        if (walk + entry.length > used)
            return -EINVAL;
        walk += entry.length;
    }
    return -ENOENT;
}

/* --------------------------------------------------------------------------
 * Percurso do indice com visitante (atualizar tamanhos, remover entradas)
 *
 * O ntfs-3g le os tamanhos que mostra da copia do $Filename guardada no indice,
 * nao do registo: por isso crescer um ficheiro obriga a mexer tambem na entrada
 * do indice. O mesmo percurso serve para remover.
 * ------------------------------------------------------------------------ */

typedef struct {
    const uint8_t *name_utf16;
    uint32_t characters;
    uint64_t allocated;                  /* visitante de tamanhos */
    uint64_t real;
} gntfs_index_cookie_t;

/*
 * Desce pelo indice pelo caminho que cobre "name" e chama "visit" no no onde a
 * entrada vive (a raiz residente ou a folha INDX). O visitante altera o no em
 * memoria e devolve 0 quando tratou do assunto; o percurso grava o no (registo
 * do diretorio ou registo INDX) nesse caso. Devolve 0 ou -errno.
 */
static int
gntfs_index_visit(gntfs_t *fs, uint64_t dir_ref, const uint8_t *name_utf16,
    uint32_t characters,
    int (*visit)(uint8_t *node, uint32_t node_bytes, uint32_t base,
        const gntfs_index_cookie_t *cookie),
    const gntfs_index_cookie_t *cookie)
{
    gntfs_attr_t root_attr, alloc_attr;
    gntfs_run_t runs[GNTFS_RUN_MAX];
    uint8_t *node;
    size_t run_count = 0;
    uint64_t clusters = 0, vcn;
    uint32_t node_bytes, depth;
    int r;

    r = gntfs_record_load(fs, dir_ref, NULL);
    if (r < 0)
        return r;
    r = gntfs_find_attr(fs->record, fs->record_bytes, GNTFS_ATTR_INDEX_ROOT,
        "$I30", &root_attr);
    if (r <= 0)
        return r < 0 ? r : -ENOTSUP;
    if (root_attr.non_resident || root_attr.value_length < 0x20)
        return -ENOTSUP;
    node_bytes = root_attr.value_length;
    node = malloc(node_bytes);
    if (node == NULL)
        return -ENOMEM;
    memcpy(node, root_attr.value, node_bytes);
    if ((gntfs_le32(node + GNTFS_INDEX_ROOT_HEADER + 0x0C) & 1) == 0) {
        r = visit(node, node_bytes, GNTFS_INDEX_ROOT_HEADER, cookie);
        if (r == 0) {
            memcpy((uint8_t *)root_attr.value, node, node_bytes);
            r = gntfs_write_record(fs, dir_ref, fs->record);
        }
        free(node);
        return r;
    }
    r = gntfs_find_attr(fs->record, fs->record_bytes, GNTFS_ATTR_INDEX_ALLOC,
        "$I30", &alloc_attr);
    if (r <= 0) {
        free(node);
        return r < 0 ? r : -ENOTSUP;
    }
    if (!alloc_attr.non_resident) {
        free(node);
        return -ENOTSUP;
    }
    r = gntfs_decode_runs(alloc_attr.runs, alloc_attr.runs_length, runs,
        GNTFS_RUN_MAX, &run_count, &clusters);
    if (r < 0) {
        free(node);
        return r;
    }
    for (depth = 0; depth < GNTFS_DEPTH_MAX; depth++) {
        uint32_t base = depth == 0 ? GNTFS_INDEX_ROOT_HEADER :
            GNTFS_INDEX_RECORD_HEADER;
        uint32_t index_offset = gntfs_le32(node + base);
        uint32_t used = gntfs_le32(node + base + 4);
        uint32_t walk, end;
        uint64_t offset_bytes;
        int found = 0;

        if (index_offset < 0x10 || base + used > node_bytes) {
            free(node);
            return -EINVAL;
        }
        walk = base + index_offset;
        end = base + used;
        vcn = 0;
        while (walk + 0x10 <= end) {
            gntfs_index_t entry;
            int position = 1;

            r = gntfs_entry_parse(node + walk, end - walk, &entry);
            if (r < 0)
                break;
            if ((entry.flags & GNTFS_INDEX_ENTRY_FLAG_LAST) == 0)
                position = gntfs_collate(name_utf16, characters,
                    node + walk + 0x10 + 0x42, node[walk + 0x10 + 0x40]);
            if (entry.has_child && (position <= 0 ||
                    (entry.flags & GNTFS_INDEX_ENTRY_FLAG_LAST) != 0)) {
                vcn = entry.child_vcn;
                found = 1;
                break;
            }
            if ((entry.flags & GNTFS_INDEX_ENTRY_FLAG_LAST) != 0)
                break;
            walk += entry.length;
        }
        if (!found) {
            free(node);
            return -ENOENT;
        }
        free(node);
        node = malloc(fs->index_bytes);
        if (node == NULL)
            return -ENOMEM;
        node_bytes = fs->index_bytes;
        offset_bytes = fs->index_bytes >= fs->cluster_bytes ?
            vcn * fs->cluster_bytes : vcn * fs->index_bytes;
        r = gntfs_read_runs(fs, runs, run_count, offset_bytes, node,
            fs->index_bytes);
        if (r < 0 || r != (int)fs->index_bytes || memcmp(node, "INDX", 4) != 0) {
            free(node);
            return r < 0 ? r : -EIO;
        }
        r = gntfs_apply_fixups(node, fs->index_bytes);
        if (r < 0) {
            free(node);
            return r;
        }
        if ((gntfs_le32(node + GNTFS_INDEX_RECORD_HEADER + 0x0C) & 1) != 0)
            continue;                    /* nao e folha: descer mais */
        r = visit(node, node_bytes, GNTFS_INDEX_RECORD_HEADER, cookie);
        if (r != 0) {
            free(node);
            return r;
        }
        r = gntfs_set_fixups(node, fs->index_bytes,
            gntfs_record_sequence(fs, node));
        if (r == 0) {
            r = gntfs_write_runs(fs, runs, run_count, offset_bytes, node,
                fs->index_bytes);
            if (r >= 0 && r != (int)fs->index_bytes)
                r = -EIO;
        }
        free(node);
        return r < 0 ? r : 0;
    }
    free(node);
    return -ERANGE;
}

/* Atualiza os tamanhos do $Filename da entrada com este nome. */
static int
gntfs_index_patch_visit(uint8_t *node, uint32_t node_bytes, uint32_t base,
    const gntfs_index_cookie_t *cookie)
{
    uint32_t index_offset = gntfs_le32(node + base);
    uint32_t used = gntfs_le32(node + base + 4);
    uint32_t walk = base + index_offset, end = base + used;

    (void)node_bytes;
    while (walk + 0x10 <= end) {
        gntfs_index_t entry;

        if (gntfs_entry_parse(node + walk, end - walk, &entry) < 0)
            return -ENOENT;
        if ((entry.flags & GNTFS_INDEX_ENTRY_FLAG_LAST) != 0)
            return -ENOENT;
        if (gntfs_collate(cookie->name_utf16, cookie->characters,
                node + walk + 0x10 + 0x42, node[walk + 0x10 + 0x40]) == 0) {
            gntfs_put64(node + walk + 0x10 + 0x28, cookie->allocated);
            gntfs_put64(node + walk + 0x10 + 0x30, cookie->real);
            return 0;
        }
        walk += entry.length;
    }
    return -ENOENT;
}

/* Remove a entrada do no (o inverso de gntfs_node_insert). */
static int
gntfs_index_remove_visit(uint8_t *node, uint32_t node_bytes, uint32_t base,
    const gntfs_index_cookie_t *cookie)
{
    uint32_t index_offset = gntfs_le32(node + base);
    uint32_t used = gntfs_le32(node + base + 4);
    uint32_t walk = base + index_offset, end = base + used;

    (void)node_bytes;
    while (walk + 0x10 <= end) {
        gntfs_index_t entry;

        if (gntfs_entry_parse(node + walk, end - walk, &entry) < 0)
            return -ENOENT;
        if ((entry.flags & GNTFS_INDEX_ENTRY_FLAG_LAST) != 0)
            return -ENOENT;
        if (gntfs_collate(cookie->name_utf16, cookie->characters,
                node + walk + 0x10 + 0x42, node[walk + 0x10 + 0x40]) == 0) {
            memmove(node + walk, node + walk + entry.length,
                end - walk - entry.length);
            gntfs_put32(node + base + 4, used - entry.length);
            return 0;
        }
        walk += entry.length;
    }
    return -ENOENT;
}

/* Tira a entrada do indice (raiz residente pelo caminho curto, arvore pelo
 * percurso com visitante). */
static int
gntfs_index_remove(gntfs_t *fs, uint64_t dir_ref, const uint8_t *name_utf16,
    uint32_t characters)
{
    gntfs_index_cookie_t cookie;
    gntfs_attr_t attr;
    int r;

    r = gntfs_record_load(fs, dir_ref, NULL);
    if (r < 0)
        return r;
    r = gntfs_find_attr(fs->record, fs->record_bytes, GNTFS_ATTR_INDEX_ROOT,
        "$I30", &attr);
    if (r > 0 && !attr.non_resident && attr.value_length > 0x20 &&
        (gntfs_le32(attr.value + GNTFS_INDEX_ROOT_HEADER + 0x0C) & 1) == 0)
        return gntfs_index_remove_resident(fs, dir_ref, name_utf16, characters);
    cookie.name_utf16 = name_utf16;
    cookie.characters = characters;
    cookie.allocated = 0;
    cookie.real = 0;
    return gntfs_index_visit(fs, dir_ref, name_utf16, characters,
        gntfs_index_remove_visit, &cookie);
}

/* Diz ao indice que o ficheiro passou a ter estes tamanhos. */
static int
gntfs_index_patch_sizes(gntfs_t *fs, uint64_t dir_ref, const char *name,
    uint64_t allocated, uint64_t real)
{
    uint8_t name_utf16[2 * (GNTFS_NAME_MAX + 1)];
    gntfs_index_cookie_t cookie;
    uint32_t characters = 0;
    int r;

    if (allocated == 0 && real == 0)
        return 0;
    r = gntfs_name_check(name, &characters);
    if (r < 0)
        return r;
    r = gntfs_utf8_to_utf16(name, name_utf16, sizeof(name_utf16));
    if (r < 0)
        return r;
    cookie.name_utf16 = name_utf16;
    cookie.characters = characters;
    cookie.allocated = allocated;
    cookie.real = real;
    return gntfs_index_visit(fs, dir_ref, name_utf16, characters,
        gntfs_index_patch_visit, &cookie);
}

/* Liberta todos os clusters de $DATA de um registo (apagar/truncar). */
static int
gntfs_release_data_clusters(gntfs_t *fs, uint64_t mft_ref)
{
    gntfs_attr_t attr;
    gntfs_run_t runs[GNTFS_RUN_MAX];
    size_t run_count = 0, i;
    uint64_t clusters = 0;
    int r;

    r = gntfs_record_load(fs, mft_ref, NULL);
    if (r < 0)
        return r;
    r = gntfs_find_unnamed_attr(fs->record, fs->record_bytes, GNTFS_ATTR_DATA,
        &attr);
    if (r <= 0)
        return r < 0 ? r : -ENOENT;
    if (!attr.non_resident)
        return 0;                        /* residente: nada a libertar */
    r = gntfs_decode_runs(attr.runs, attr.runs_length, runs, GNTFS_RUN_MAX,
        &run_count, &clusters);
    if (r < 0)
        return r;
    for (i = 0; i < run_count; i++) {
        if (runs[i].lcn == GNTFS_LCN_SPARSE)
            continue;
        r = gntfs_free_clusters_range(fs, runs[i].lcn, runs[i].clusters);
        if (r < 0)
            return r;
    }
    return 0;
}

/* Apaga um ficheiro: indice, clusters e registo (nesta ordem, para uma falha a
 * meio nunca deixar clusters perdidos sem dono). */
static int
gntfs_delete_in_dir(gntfs_t *fs, uint64_t dir_ref, const char *name)
{
    uint8_t name_utf16[2 * (GNTFS_NAME_MAX + 1)];
    gntfs_dirent_t entry;
    uint32_t characters = 0;
    int r;

    if (!fs->writable)
        return -EROFS;
    r = gntfs_name_check(name, &characters);
    if (r < 0)
        return r;
    r = gntfs_utf8_to_utf16(name, name_utf16, sizeof(name_utf16));
    if (r < 0)
        return r;
    r = gntfs_dir_find(fs, dir_ref, name, &entry);
    if (r < 0)
        return r;
    if (r == 0)
        return -ENOENT;
    if (entry.is_dir)
        return -EISDIR;
    r = gntfs_index_remove(fs, dir_ref, name_utf16, characters);
    if (r < 0)
        return r;
    r = gntfs_release_data_clusters(fs, entry.mft_ref);
    if (r < 0)
        return r;
    return gntfs_mft_record_set_used(fs, entry.mft_ref, 0);
}

/* --------------------------------------------------------------------------
 * Interface publica da fase 6
 * ------------------------------------------------------------------------ */

/*
 * Cresce um ficheiro non-residente ate "needed_clusters" clusters: aloca, junta
 * a corrida nova (ou estende a ultima, quando calha em seguida) e reescreve o
 * registo com o $DATA maior.
 */
static int
gntfs_file_extend(gntfs_t *fs, uint64_t mft_ref, uint64_t data_size,
    uint64_t needed_clusters)
{
    gntfs_attr_t attr;
    uint8_t runs_bytes[GNTFS_RUN_MAX * 17 + 8];
    gntfs_run_t runs[GNTFS_RUN_MAX + 1];
    size_t run_count = 0;
    uint64_t clusters = 0, want, lcn = 0, allocated;
    uint32_t runs_length = 0;
    uint16_t data_id = 2;
    int r;

    r = gntfs_record_load(fs, mft_ref, NULL);
    if (r < 0)
        return r;
    r = gntfs_find_unnamed_attr(fs->record, fs->record_bytes, GNTFS_ATTR_DATA,
        &attr);
    if (r <= 0)
        return r < 0 ? r : -ENOENT;
    if (!attr.non_resident)
        return -ENOTSUP;
    data_id = attr.attribute_id;
    r = gntfs_decode_runs(attr.runs, attr.runs_length, runs, GNTFS_RUN_MAX,
        &run_count, &clusters);
    if (r < 0)
        return r;
    if (needed_clusters <= clusters)
        return 0;
    if (run_count >= GNTFS_RUN_MAX)
        return -ENOTSUP;
    want = needed_clusters - clusters;
    r = gntfs_alloc_clusters(fs, want, &lcn);
    if (r <= 0)
        return r < 0 ? r : -ENOSPC;
    if (runs[run_count - 1].lcn + runs[run_count - 1].clusters == lcn) {
        runs[run_count - 1].clusters += want;
    } else {
        /*
         * A alocacao nova nao encosta a ultima corrida: o ficheiro passa a ter
         * mais do que uma corrida. O runlist leva o deslocamento com sinal (o
         * encode cuida disso), pelo que basta juntar a corrida no fim.
         */
        if (run_count >= GNTFS_RUN_MAX) {
            gntfs_free_clusters_range(fs, lcn, want);
            return -ENOTSUP;
        }
        runs[run_count].vcn = clusters;
        runs[run_count].lcn = lcn;
        runs[run_count].clusters = want;
        run_count++;
    }
    clusters += want;
    r = gntfs_encode_runs(runs, run_count, runs_bytes, sizeof(runs_bytes),
        &runs_length);
    if (r < 0)
        return r;
    allocated = clusters * fs->cluster_bytes;
    GNTFS_TRACE("extend ref=%llu clusters=%llu->%llu runs=%u runs_len=%u\n",
        (unsigned long long)mft_ref, (unsigned long long)(clusters - want),
        (unsigned long long)clusters, (unsigned)run_count,
        (unsigned)runs_length);
    r = gntfs_record_rewrite_data(fs, mft_ref, runs_bytes, runs_length, 0,
        clusters - 1, allocated, data_size, data_size, allocated, data_size,
        data_id);
    GNTFS_TRACE("extend rewrite=%d\n", r);
    return r;
}

/* Escreve num ficheiro que ja existe: cresce a alocacao se for preciso e
 * atualiza os tamanhos ($DATA e $Filename) quando o ficheiro cresce. */
static int
gntfs_write_existing(gntfs_t *fs, uint64_t dir_ref, gntfs_dirent_t *entry,
    uint64_t offset, const void *data, uint32_t length)
{
    gntfs_attr_t attr;
    gntfs_run_t runs[GNTFS_RUN_MAX];
    size_t run_count = 0;
    uint64_t clusters = 0, end, data_size, needed;
    uint16_t data_id;
    uint8_t runs_bytes[GNTFS_RUN_MAX * 17 + 8];
    uint32_t runs_length = 0;
    int r;

    if (length == 0)
        return 0;
    r = gntfs_record_load(fs, entry->mft_ref, NULL);
    if (r < 0)
        return r;
    r = gntfs_find_unnamed_attr(fs->record, fs->record_bytes, GNTFS_ATTR_DATA,
        &attr);
    if (r <= 0)
        return r < 0 ? r : -ENOENT;
    data_id = attr.attribute_id;
    if (!attr.non_resident) {
        if (offset + length > attr.value_length)
            return -ENOSPC;              /* residente nao cresce por aqui */
        memcpy((uint8_t *)attr.value + offset, data, length);
        return gntfs_write_record(fs, entry->mft_ref, fs->record);
    }
    data_size = attr.data_size;
    r = gntfs_decode_runs(attr.runs, attr.runs_length, runs, GNTFS_RUN_MAX,
        &run_count, &clusters);
    if (r < 0)
        return r;
    end = offset + length;
    needed = (end + fs->cluster_bytes - 1) / fs->cluster_bytes;
    if (needed > clusters) {
        r = gntfs_file_extend(fs, entry->mft_ref, data_size, needed);
        if (r < 0)
            return r;
        /* O registo foi reescrito: as corridas tem de ser lidas outra vez. */
        r = gntfs_record_load(fs, entry->mft_ref, NULL);
        if (r < 0)
            return r;
        r = gntfs_find_unnamed_attr(fs->record, fs->record_bytes,
            GNTFS_ATTR_DATA, &attr);
        if (r <= 0)
            return r < 0 ? r : -ENOENT;
        r = gntfs_decode_runs(attr.runs, attr.runs_length, runs, GNTFS_RUN_MAX,
            &run_count, &clusters);
        if (r < 0)
            return r;
    }
    r = gntfs_write_runs(fs, runs, run_count, offset, data, length);
    GNTFS_TRACE("existentes: write_runs=%d (pedido %u em %llu)\n", r, length,
        (unsigned long long)offset);
    if (r < 0)
        return r;
    if (r != (int)length)
        return -EIO;
    if (end > data_size) {
        r = gntfs_encode_runs(runs, run_count, runs_bytes, sizeof(runs_bytes),
            &runs_length);
        if (r < 0)
            return r;
        r = gntfs_record_rewrite_data(fs, entry->mft_ref, runs_bytes,
            runs_length, 0, clusters - 1, clusters * fs->cluster_bytes, end,
            end, clusters * fs->cluster_bytes, end, data_id);
        GNTFS_TRACE("existentes: reescrever tamanhos=%d (fim %llu)\n", r,
            (unsigned long long)end);
        if (r < 0)
            return r;
        entry->size = end;
        entry->allocated = clusters * fs->cluster_bytes;
        /* O ntfs-3g mostra os tamanhos da copia do $Filename que vive no
         * indice, por isso ela tambem tem de acompanhar. */
        r = gntfs_index_patch_sizes(fs, dir_ref, entry->name, entry->allocated,
            entry->size);
        if (r < 0)
            return r;
    }
    return (int)length;
}

/*
 * Le o bit "dirty" do $Volume::$VOLUME_INFORMATION (atributo 0x70). Com esse
 * bit posto, nem o Windows nem o ntfs-3g mexem no volume: e a causa mais comum
 * de o F8 do Eolita ser recusado, e a sonda mostra-o explicitamente.
 */
int
gntfs_volume_dirty(gntfs_t *fs, int *dirty)
{
    gntfs_attr_t attr;
    int r;

    if (fs == NULL || dirty == NULL)
        return -EINVAL;
    *dirty = 0;
    r = gntfs_record_load(fs, GNTFS_VOLUME_RECORD, NULL);
    if (r < 0)
        return r;
    r = gntfs_find_unnamed_attr(fs->record, fs->record_bytes,
        GNTFS_ATTR_VOLUME_INFO, &attr);
    if (r == 0)
        return -ENOENT;
    if (r < 0)
        return r;
    if (!attr.non_resident && attr.value_length >= 12 &&
        (gntfs_le16(attr.value + 10) & 0x0001) != 0)
        *dirty = 1;
    return 0;
}

/*
 * Limpa o bit dirty do $Volume (ver girotron_ntfs.h).
 *
 * A escritura e de um unico registo do $MFT: nao usa o $Bitmap nem as cadeias
 * de dados, por isso nao precisa da montagem de escrita (que recusa volumes
 * sujos exactamente por causa deste bit). O `writable` e ligado so durante a
 * chamada a gntfs_write_record e volta ao valor anterior no fim.
 */
int
gntfs_mark_clean(gntfs_t *fs)
{
    gntfs_attr_t attr;
    uint16_t flags;
    int was_writable;
    int r;

    if (fs == NULL)
        return -EINVAL;
    gntfs_reason_clear(fs);
    r = gntfs_record_load(fs, GNTFS_VOLUME_RECORD, NULL);
    if (r < 0)
        return gntfs_fail(fs, r, "nao foi possivel ler o registo $Volume");
    r = gntfs_find_unnamed_attr(fs->record, fs->record_bytes,
        GNTFS_ATTR_VOLUME_INFO, &attr);
    if (r == 0)
        return gntfs_fail(fs, -ENOENT,
            "o $Volume nao tem $VOLUME_INFORMATION");
    if (r < 0)
        return r;
    if (attr.non_resident || attr.value_length < 12)
        return gntfs_fail(fs, -EIO, "$VOLUME_INFORMATION com formato invalido");
    flags = gntfs_le16(attr.value + 10);
    if ((flags & 0x0001) == 0)
        return 0;                    /* ja estava limpo */
    /*
     * O atributo e residente, logo os bytes vivem dentro de fs->record: escreve-
     * se por indice no registo (attr.value e const, e bem: so se muda o bit
     * dentro do buffer que se vai gravar).
     */
    if (attr.value < fs->record ||
        attr.value + attr.value_length > fs->record + fs->record_bytes)
        return gntfs_fail(fs, -EIO,
            "$VOLUME_INFORMATION fora do registo $Volume");
    {
        uint8_t *field = fs->record + (attr.value - fs->record);

        gntfs_put16(field + 10, (uint16_t)(flags & ~0x0001));
    }
    was_writable = fs->writable;
    fs->writable = 1;
    r = gntfs_write_record(fs, GNTFS_VOLUME_RECORD, fs->record);
    fs->writable = was_writable;
    if (r < 0)
        return gntfs_fail(fs, r, "nao foi possivel gravar o registo $Volume");
    return 0;
}

int
gntfs_mount_rw(gntfs_t *fs, int fd, uint64_t total_sectors)
{
    gntfs_attr_t attr;
    int r;

    gntfs_reason_clear(fs);
    r = gntfs_mount(fs, fd, total_sectors);
    if (r < 0)
        return gntfs_fail(fs, r, "o volume nao se monta como NTFS");

    r = gntfs_record_load(fs, GNTFS_VOLUME_RECORD, NULL);
    if (r < 0) {
        gntfs_unmount(fs);
        return gntfs_fail(fs, r, "nao foi possivel ler o registo $Volume");
    }
    r = gntfs_find_unnamed_attr(fs->record, fs->record_bytes,
        GNTFS_ATTR_VOLUME_INFO, &attr);
    if (r > 0 && !attr.non_resident && attr.value_length >= 12 &&
        (gntfs_le16(attr.value + 10) & 0x0001) != 0) {
        gntfs_unmount(fs);
        /* O Windows deixa este bit posto quando nao fecha em condicoes
         * (desligar a forca, hibernacao/Fast Startup): recusa-se a escrever
         * para nao piorar o volume -- e o utilizador tem de correr o chkdsk. */
        return gntfs_fail(fs, -EROFS, "volume marcado como sujo (flag dirty no "
            "$Volume): correr o chkdsk no Windows (ou ntfsfix) e desligar o "
            "Fast Startup");
    }
    fs->writable = 1;
    fs->alloc_hint = 0;
    r = gntfs_bitmap_load(fs);
    if (r < 0) {
        fs->writable = 0;
        gntfs_unmount(fs);
        return r;                    /* gntfs_bitmap_load ja disse o motivo */
    }
    gntfs_reason_clear(fs);
    return 0;
}

int
gntfs_write_file(gntfs_t *fs, uint64_t dir_ref, const char *name,
    uint64_t offset, const void *data, uint32_t length, int create,
    gntfs_dirent_t *created)
{
    gntfs_dirent_t entry;
    int r;

    if (fs == NULL || !fs->writable)
        return gntfs_fail(fs, -EROFS, "volume em somente leitura: premir F8 "
            "no Eolita para montar o NTFS em escrita");
    if (name == NULL || (data == NULL && length != 0))
        return gntfs_fail(fs, -EINVAL, "pedido de escrita invalido");
    gntfs_reason_clear(fs);
    r = gntfs_dir_find(fs, dir_ref, name, &entry);
    if (r < 0)
        return gntfs_reason_close(fs, r);
    if (r == 0) {
        if (!create)
            return gntfs_fail(fs, -ENOENT, "o ficheiro nao existe nesta pasta");
        if (offset != 0)
            return gntfs_fail(fs, -EINVAL,
                "criar so e possivel a partir do inicio do ficheiro");
        r = gntfs_create_in_dir(fs, dir_ref, name, data, length, 0, created);
        return gntfs_reason_close(fs, r < 0 ? r : (int)length);
    }
    if (entry.is_dir)
        return gntfs_fail(fs, -EISDIR, "o nome pertence a um diretorio");
    if (create && offset == 0) {
        /* Substituir: a entrada e reescrita com o mesmo nome e dados novos. */
        r = gntfs_delete_in_dir(fs, dir_ref, name);
        if (r < 0)
            return gntfs_reason_close(fs, r);
        r = gntfs_create_in_dir(fs, dir_ref, name, data, length, 0, created);
        return gntfs_reason_close(fs, r < 0 ? r : (int)length);
    }
    r = gntfs_write_existing(fs, dir_ref, &entry, offset, data, length);
    if (r < 0)
        return gntfs_reason_close(fs, r);
    if (created != NULL)
        *created = entry;
    return r;
}

int
gntfs_delete_file(gntfs_t *fs, uint64_t dir_ref, const char *name)
{
    if (fs == NULL || !fs->writable)
        return gntfs_fail(fs, -EROFS, "volume em somente leitura: premir F8 "
            "no Eolita para montar o NTFS em escrita");
    gntfs_reason_clear(fs);
    return gntfs_reason_close(fs, gntfs_delete_in_dir(fs, dir_ref, name));
}

int
gntfs_create_dir(gntfs_t *fs, uint64_t dir_ref, const char *name,
    gntfs_dirent_t *created)
{
    if (fs == NULL || !fs->writable)
        return gntfs_fail(fs, -EROFS, "volume em somente leitura: premir F8 "
            "no Eolita para montar o NTFS em escrita");
    if (name == NULL)
        return gntfs_fail(fs, -EINVAL, "pedido de pasta sem nome");
    gntfs_reason_clear(fs);
    return gntfs_reason_close(fs,
        gntfs_create_in_dir(fs, dir_ref, name, NULL, 0, 1, created));
}

int
gntfs_free_clusters(gntfs_t *fs, uint64_t *free_clusters)
{
    if (fs == NULL || free_clusters == NULL)
        return -EINVAL;
    return gntfs_count_free_clusters(fs, free_clusters);
}









