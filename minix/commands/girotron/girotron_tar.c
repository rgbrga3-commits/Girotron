#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include "girotron_tar.h"

#define TAR_BLOCK 512

/* Campo numerico octal do tar; aceita tambem base-256 (GNU) quando o bit alto
 * esta posto. */
static unsigned long long field_number(const unsigned char *field, size_t size)
{
    unsigned long long value = 0;
    size_t index = 0;

    if (size == 0)
        return 0;
    if ((field[0] & 0x80u) != 0) {       /* base-256 */
        for (index = 1; index < size; index++)
            value = (value << 8) | field[index];
        return value;
    }
    while (index < size && field[index] == ' ')
        index++;
    for (; index < size; index++) {
        unsigned char digit = field[index];

        if (digit == ' ' || digit == '\0')
            break;
        if (digit < '0' || digit > '7')
            return 0;
        value = value * 8 + (unsigned long long)(digit - '0');
    }
    return value;
}

static int field_checksum(const unsigned char *header)
{
    int sum = 0;
    int index;

    for (index = 0; index < TAR_BLOCK; index++) {
        unsigned char byte = header[index];

        if (index >= 148 && index < 156)
            byte = ' ';
        sum += byte;
    }
    return sum;
}

static void field_text(const unsigned char *field, size_t size, char *out,
    size_t capacity)
{
    size_t length = 0;

    while (length < size && field[length] != '\0')
        length++;
    while (length > 0 && field[length - 1] == ' ')
        length--;
    if (capacity == 0)
        return;
    if (length >= capacity)
        length = capacity - 1;
    memcpy(out, field, length);
    out[length] = '\0';
}

/* Um nome que sai de `base` e um risco: recusa-se em vez de adivinhar. */
static int name_is_safe(const char *name)
{
    const char *cursor = name;
    const char *component = name;

    if (name[0] == '\0' || name[0] == '/')
        return 0;
    for (;;) {
        if (*cursor == '/' || *cursor == '\0') {
            size_t length = (size_t)(cursor - component);

            if (length == 0 || (length == 1 && component[0] == '.'))
                return 0;
            if (length == 2 && component[0] == '.' && component[1] == '.')
                return 0;
            if (*cursor == '\0')
                return 1;
            component = cursor + 1;
        }
        cursor++;
    }
}

/* Normaliza o nome do membro: tira "./" do inicio, as barras repetidas, os
 * "/./" e a barra final. Os ".." ficam de proposito: quem os julga e
 * name_is_safe, que os recusa. Um membro reduzido a nada ("." ou "./") e a
 * propria raiz: nao se extrai nada. */
static void name_normalise(char *name)
{
    char *read = name;
    char *write = name;

    while (read[0] == '.' && read[1] == '/')
        read += 2;
    while (*read != '\0') {
        if (read[0] == '/' && read[1] == '/') {
            read++;
            continue;
        }
        if (read[0] == '/' && read[1] == '.' && read[2] == '/') {
            read += 2;
            continue;
        }
        if (read[0] == '/' && read[1] == '.' && read[2] == '\0') {
            read += 2;
            continue;
        }
        *write++ = *read++;
    }
    if (write != name && write[-1] == '/')
        write--;
    *write = '\0';
}

/* Cria as pastas que faltam para `relative` dentro de `base`. */
static int make_parents(const char *base, const char *relative)
{
    char path[1024];
    size_t length;
    char *cursor;
    size_t base_length = strlen(base);

    length = (size_t)snprintf(path, sizeof(path), "%s/%s", base, relative);
    if (length >= sizeof(path))
        return -ENAMETOOLONG;
    while (length > 0 && path[length] != '/')
        length--;
    if (length == 0)
        return 0;
    path[length] = '\0';
    for (cursor = path + base_length + 1; ; cursor++) {
        if (*cursor == '/' || *cursor == '\0') {
            char kept = *cursor;

            *cursor = '\0';
            if (mkdir(path, 0755) != 0 && errno != EEXIST)
                return -errno;
            if (kept == '\0')
                break;
            *cursor = kept;
        }
    }
    return 0;
}

int gtar_walk(const unsigned char *data, size_t length, gtar_sink_fn sink,
    void *context, char *error, size_t error_capacity)
{
    size_t offset = 0;
    char long_name[GTAR_NAME_MAX];
    int has_long_name = 0;

    if (error != NULL && error_capacity > 0)
        error[0] = '\0';
    long_name[0] = '\0';
    while (offset + TAR_BLOCK <= length) {
        const unsigned char *header = data + offset;
        unsigned long long size;
        char type;
        gtar_entry_t entry;
        int result;

        if (header[0] == '\0')
            break;                       /* fim do arquivo (bloco a zero) */
        if ((int)field_number(header + 148, 8) != field_checksum(header)) {
            if (error != NULL)
                snprintf(error, error_capacity,
                    "cabecalho tar com checksum errado no byte %lu",
                    (unsigned long)offset);
            return -EINVAL;
        }
        size = field_number(header + 124, 12);
        type = (char)header[156];
        memset(&entry, 0, sizeof(entry));
        entry.mode = (unsigned int)field_number(header + 100, 8) & 07777u;
        field_text(header + 157, 100, entry.link, sizeof(entry.link));
        if (has_long_name) {
            snprintf(entry.name, sizeof(entry.name), "%s", long_name);
            has_long_name = 0;
        } else if (header[345] != '\0') {
            char prefix[156];
            char name[101];

            field_text(header + 345, 155, prefix, sizeof(prefix));
            field_text(header, 100, name, sizeof(name));
            snprintf(entry.name, sizeof(entry.name), "%s/%s", prefix, name);
        } else {
            field_text(header, 100, entry.name, sizeof(entry.name));
        }
        name_normalise(entry.name);
        offset += TAR_BLOCK;
        if (size > length - offset) {
            if (error != NULL)
                snprintf(error, error_capacity,
                    "membro '%s' maior do que o arquivo", entry.name);
            return -EINVAL;
        }
        if (type == 'L') {               /* nome longo GNU */
            snprintf(long_name, sizeof(long_name), "%.*s", (int)size,
                (const char *)(data + offset));
            has_long_name = 1;
        } else if (type == 'x' || type == 'g' || type == 'K') {
            /* cabecalhos pax/globais: ignorados de proposito */
        } else {
            if (type == '5')
                entry.type = '5';
            else if (type == '2')
                entry.type = '2';
            else
                entry.type = '0';
            entry.size = size;
            if (sink != NULL && entry.name[0] != '\0') {
                result = sink(context, &entry, data + offset, (size_t)size);
                if (result != 0)
                    return result;
            }
        }
        offset += (size_t)((size + TAR_BLOCK - 1) / TAR_BLOCK) * TAR_BLOCK;
    }
    return 0;
}

typedef struct {
    const char *base;
    char *error;
    size_t error_capacity;
    unsigned int files;
    unsigned int directories;
    unsigned int links;
    unsigned long long bytes;
} extract_context_t;

static int extract_sink(void *raw, const gtar_entry_t *entry,
    const unsigned char *data, size_t length)
{
    extract_context_t *context = (extract_context_t *)raw;
    char path[1024];

    if (!name_is_safe(entry->name)) {
        if (context->error != NULL)
            snprintf(context->error, context->error_capacity,
                "caminho recusado no pacote: '%s'", entry->name);
        return -EINVAL;
    }
    if ((size_t)snprintf(path, sizeof(path), "%s/%s", context->base,
            entry->name) >= sizeof(path)) {
        if (context->error != NULL)
            snprintf(context->error, context->error_capacity,
                "caminho demasiado longo: '%s'", entry->name);
        return -ENAMETOOLONG;
    }
    if (make_parents(context->base, entry->name) != 0) {
        if (context->error != NULL)
            snprintf(context->error, context->error_capacity,
                "nao foi possivel criar as pastas de '%s'", entry->name);
        return -EIO;
    }
    if (entry->type == '5') {
        if (mkdir(path, entry->mode != 0 ? (mode_t)entry->mode : 0755) != 0 &&
                errno != EEXIST) {
            if (context->error != NULL)
                snprintf(context->error, context->error_capacity,
                    "nao foi possivel criar a pasta '%s' (errno %d)", path,
                    errno);
            return -errno;
        }
        context->directories++;
        return 0;
    }
    if (entry->type == '2') {
        (void)unlink(path);
        if (symlink(entry->link, path) != 0) {
            if (context->error != NULL)
                snprintf(context->error, context->error_capacity,
                    "nao foi possivel criar o link '%s' (errno %d)", path,
                    errno);
            return -errno;
        }
        context->links++;
        return 0;
    }
    {
        int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        size_t done = 0;

        if (fd < 0) {
            if (context->error != NULL)
                snprintf(context->error, context->error_capacity,
                    "nao foi possivel criar '%s' (errno %d)", path, errno);
            return -errno;
        }
        while (done < length) {
            ssize_t written = write(fd, data + done, length - done);

            if (written <= 0) {
                close(fd);
                if (context->error != NULL)
                    snprintf(context->error, context->error_capacity,
                        "falhou a escrita em '%s' (errno %d)", path, errno);
                return -EIO;
            }
            done += (size_t)written;
        }
        close(fd);
        if (entry->mode != 0)
            (void)chmod(path, (mode_t)(entry->mode & 07777u));
        context->files++;
        context->bytes += length;
        return 0;
    }
}

int gtar_extract_to(const unsigned char *data, size_t length, const char *base,
    char *error, size_t error_capacity)
{
    extract_context_t context;
    int result;

    if (data == NULL || base == NULL) {
        if (error != NULL && error_capacity > 0)
            snprintf(error, error_capacity, "argumentos invalidos");
        return -EINVAL;
    }
    memset(&context, 0, sizeof(context));
    context.base = base;
    context.error = error;
    context.error_capacity = error_capacity;
    if (mkdir(base, 0755) != 0 && errno != EEXIST) {
        if (error != NULL && error_capacity > 0)
            snprintf(error, error_capacity, "nao foi possivel criar '%s'", base);
        return -errno;
    }
    result = gtar_walk(data, length, extract_sink, &context, error,
        error_capacity);
    if (result != 0)
        return result;
    return 0;
}