#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>

#include "girotron_http.h"

#define GHTTP_BUFFER 4096
#define GHTTP_MAX_REDIRECTS 5
#define GHTTP_TIMEOUT_SECONDS 20

typedef struct {
    char host[256];
    int port;
    char path[1024];
} gurl_t;

/* Copia com limite conhecido. Ao contrario do snprintf, nao ha surpresas com o
 * tamanho: ou cabe, ou e recusado (um URL cortado a meio liga ao sitio errado). */
static int append_text(char *out, size_t capacity, size_t *used,
    const char *text)
{
    size_t length = strlen(text);

    if (capacity == 0 || *used + 1 > capacity)
        return -1;
    if (length + 1 > capacity - *used)
        return -1;
    memcpy(out + *used, text, length);
    *used += length;
    out[*used] = '\0';
    return 0;
}

static void number_text(char *out, size_t capacity, long value)
{
    snprintf(out, capacity, "%ld", value);
}

/* Mensagem com %s e %d (e o que estas mensagens precisam; sem printf de
 * tamanho desconhecido). */
static void format_message(char *out, size_t capacity, const char *format,
    const char *text, long first, long second)
{
    size_t used = 0;

    if (out == NULL || capacity == 0)
        return;
    out[0] = '\0';
    while (*format != '\0') {
        char piece[32];

        if (format[0] == '%' && (format[1] == 's' || format[1] == 'd')) {
            const char *source = text;

            if (format[1] == 'd') {
                number_text(piece, sizeof(piece),
                    format[2] == '2' ? second : first);
                source = piece;
                format += format[2] == '2' ? 3 : 2;
            } else {
                format += 2;
            }
            if (append_text(out, capacity, &used,
                    source != NULL ? source : "") != 0)
                return;
            continue;
        }
        {
            if (capacity <= used + 1)
                return;
            out[used++] = *format++;
            out[used] = '\0';
        }
    }
}

static void set_error(char *error, size_t capacity, const char *format,
    const char *argument)
{
    format_message(error, capacity, format, argument, 0, 0);
}

static int build_url(char *out, size_t capacity, const char *prefix,
    const char *middle, const char *suffix)
{
    size_t used = 0;

    out[0] = '\0';
    if (append_text(out, capacity, &used, prefix) != 0 ||
            append_text(out, capacity, &used, middle) != 0 ||
            append_text(out, capacity, &used, suffix) != 0) {
        out[0] = '\0';
        return -1;
    }
    return 0;
}

static int copy_text(char *out, size_t capacity, const char *text)
{
    size_t used = 0;

    out[0] = '\0';
    return append_text(out, capacity, &used, text);
}

static int append_to(char *out, size_t capacity, const char *text)
{
    size_t used = strlen(out);

    return append_text(out, capacity, &used, text);
}

/* Separa "http://host[:port]/caminho". So http: um cliente sem TLS nao pode
 * fingir que fala https (dizer isso e a diferenca entre falhar e mentir). */
static int url_split(const char *url, gurl_t *out, char *error,
    size_t error_capacity)
{
    const char *cursor;
    const char *slash;
    size_t host_length;

    if (url == NULL) {
        set_error(error, error_capacity, "URL vazio%s", NULL);
        return -EINVAL;
    }
    if (strncmp(url, "http://", 7) != 0) {
        if (strncmp(url, "https://", 8) == 0)
            set_error(error, error_capacity,
                "https precisa de TLS e esta imagem so tem http%s", NULL);
        else
            set_error(error, error_capacity, "so http:// e suportado%s", NULL);
        return -EINVAL;
    }
    cursor = url + 7;
    slash = strchr(cursor, '/');
    host_length = slash != NULL ? (size_t)(slash - cursor) : strlen(cursor);
    if (host_length == 0 || host_length >= sizeof(out->host)) {
        set_error(error, error_capacity, "URL sem maquina valida%s", NULL);
        return -EINVAL;
    }
    memcpy(out->host, cursor, host_length);
    out->host[host_length] = '\0';
    out->port = 80;
    {
        char *colon = strrchr(out->host, ':');

        if (colon != NULL) {
            long port = strtol(colon + 1, NULL, 10);

            if (port <= 0 || port > 65535) {
                set_error(error, error_capacity, "porta invalida no URL%s",
                    NULL);
                return -EINVAL;
            }
            out->port = (int)port;
            *colon = '\0';
        }
    }
    if (slash != NULL)
        snprintf(out->path, sizeof(out->path), "%s", slash);
    else
        snprintf(out->path, sizeof(out->path), "/");
    return 0;
}

static int socket_connect(const gurl_t *url, char *error, size_t capacity)
{
    struct hostent *host;
    struct sockaddr_in address;
    int fd;

    host = gethostbyname(url->host);
    if (host == NULL || host->h_addrtype != AF_INET ||
            host->h_length != (int)sizeof(struct in_addr)) {
        set_error(error, capacity, "nao foi possivel resolver '%s'", url->host);
        return -1;
    }
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_port = htons((unsigned short)url->port);
    memcpy(&address.sin_addr, host->h_addr_list[0], sizeof(address.sin_addr));
    fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        set_error(error, capacity, "socket() falhou (errno %s)", "");
        return -1;
    }
    {
        struct timeval timeout;

        timeout.tv_sec = GHTTP_TIMEOUT_SECONDS;
        timeout.tv_usec = 0;
        (void)setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout,
            sizeof(timeout));
        (void)setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout,
            sizeof(timeout));
    }
    if (connect(fd, (struct sockaddr *)&address, sizeof(address)) != 0) {
        format_message(error, capacity,
            "nao foi possivel ligar a %s:%d (errno %d2)", url->host, url->port,
            errno);
        close(fd);
        return -1;
    }
    return fd;
}

/* --- leitura com buffer: as linhas do cabecalho e o corpo vem daqui --- */

typedef struct {
    int fd;
    unsigned char buffer[GHTTP_BUFFER];
    size_t start;
    size_t end;
    int failed;
} greader_t;

static ssize_t reader_fill(greader_t *reader)
{
    ssize_t got;

    if (reader->start < reader->end)
        return (ssize_t)(reader->end - reader->start);
    got = read(reader->fd, reader->buffer, sizeof(reader->buffer));
    if (got < 0) {
        reader->failed = 1;
        return -1;
    }
    reader->start = 0;
    reader->end = (size_t)got;
    return got;
}

/* Le uma linha terminada em CRLF (ou LF); devolve -1 no fim dos dados. */
static int reader_line(greader_t *reader, char *line, size_t capacity)
{
    size_t length = 0;

    for (;;) {
        ssize_t available = reader_fill(reader);

        if (available <= 0)
            return -1;
        while (reader->start < reader->end) {
            unsigned char byte = reader->buffer[reader->start++];

            if (byte == '\n') {
                while (length > 0 && line[length - 1] == '\r')
                    length--;
                line[length] = '\0';
                return 0;
            }
            if (length + 1 < capacity)
                line[length++] = (char)byte;
        }
    }
}

static int reader_bytes(greader_t *reader, void *destination, size_t length)
{
    unsigned char *out = (unsigned char *)destination;

    while (length > 0) {
        ssize_t available = reader_fill(reader);
        size_t take;

        if (available <= 0)
            return -1;
        take = (size_t)available < length ? (size_t)available : length;
        if (out != NULL) {
            memcpy(out, reader->buffer + reader->start, take);
            out += take;
        }
        reader->start += take;
        length -= take;
    }
    return 0;
}

/* ------------------------------- Corpo ---------------------------------- */

typedef struct {
    ghttp_sink_fn sink;
    void *context;
    unsigned long long delivered;
} body_target_t;

static int deliver(body_target_t *target, const void *bytes, size_t length)
{
    if (length == 0)
        return 0;
    target->delivered += length;
    if (target->sink == NULL)
        return 0;
    return target->sink(target->context, bytes, length);
}

/* Entrega ate `max` bytes do buffer interno. Devolve >0 entregues, 0 no fim
 * dos dados, -1 em erro de rede e -2 se o sink recusou. */
static long reader_take(greader_t *reader, body_target_t *target, size_t max)
{
    ssize_t available = reader_fill(reader);
    size_t take;
    int result;

    if (available < 0)
        return -1;
    if (available == 0)
        return 0;
    take = (size_t)available < max ? (size_t)available : max;
    result = deliver(target, reader->buffer + reader->start, take);
    if (result != 0)
        return -2;
    reader->start += take;
    return (long)take;
}

static int body_copy(greader_t *reader, body_target_t *target,
    unsigned long long known_length, int have_length, int chunked,
    char *error, size_t capacity)
{
    if (chunked) {
        for (;;) {
            char line[128];
            unsigned long long size;
            char *end;

            if (reader_line(reader, line, sizeof(line)) != 0) {
                set_error(error, capacity, "resposta chunked truncada%s", NULL);
                return -EIO;
            }
            size = strtoull(line, &end, 16);
            if (end == line) {
                set_error(error, capacity, "chunk sem tamanho%s", NULL);
                return -EIO;
            }
            if (size == 0) {
                while (reader_line(reader, line, sizeof(line)) == 0) {
                    if (line[0] == '\0')
                        break;
                }
                return 0;
            }
            while (size > 0) {
                long taken = reader_take(reader, target,
                    size > 65536 ? 65536 : (size_t)size);

                if (taken <= 0) {
                    set_error(error, capacity, "chunk interrompido%s", NULL);
                    return -EIO;
                }
                size -= (unsigned long long)taken;
            }
            if (reader_bytes(reader, NULL, 2) != 0) {
                set_error(error, capacity, "chunk sem CRLF final%s", NULL);
                return -EIO;
            }
        }
    }
    while (!have_length || known_length > 0) {
        long taken = reader_take(reader, target,
            have_length && known_length < 65536 ?
            (size_t)known_length : 65536);

        if (taken == 0)
            break;                  /* fim por fecho da ligacao */
        if (taken < 0) {
            set_error(error, capacity, "corpo interrompido%s", NULL);
            return -EIO;
        }
        if (have_length)
            known_length -= (unsigned long long)taken;
    }
    return 0;
}

/* Comparacao sem maiusculas: escrita aqui para nao depender de strcasecmp nem
 * de strcasestr, que variam entre bibliotecas C. */
static int lower(unsigned char byte)
{
    return byte >= 'A' && byte <= 'Z' ? byte - 'A' + 'a' : byte;
}

static int same_text_nocase(const char *left, const char *right)
{
    while (*left != '\0' && *right != '\0') {
        if (lower((unsigned char)*left) != lower((unsigned char)*right))
            return 0;
        left++;
        right++;
    }
    return *left == '\0' && *right == '\0';
}

static int contains_nocase(const char *text, const char *needle)
{
    size_t length = strlen(needle);

    if (length == 0)
        return 1;
    for (; *text != '\0'; text++) {
        size_t index;

        for (index = 0; index < length; index++) {
            if (text[index] == '\0' ||
                    lower((unsigned char)text[index]) !=
                    lower((unsigned char)needle[index]))
                break;
        }
        if (index == length)
            return 1;
    }
    return 0;
}

/* ----------------------------- Um pedido -------------------------------- */

/* Devolve 0 com o corpo entregue, 1 se ha redireccionamento em `location`. */
static int http_once(const gurl_t *target_url, body_target_t *target,
    ghttp_result_t *result, char *error, size_t capacity, char *location,
    size_t location_capacity)
{
    greader_t reader;
    char line[1024];
    char request[1400];
    unsigned long long content_length = 0;
    int have_length = 0;
    int chunked = 0;
    int fd;
    int status = 0;
    size_t request_length;
    int body_result;

    fd = socket_connect(target_url, error, capacity);
    if (fd < 0)
        return -EIO;
    request_length = (size_t)snprintf(request, sizeof(request),
        "GET %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: GiroTron/1.0\r\n"
        "Accept: */*\r\nConnection: close\r\n\r\n",
        target_url->path, target_url->host);
    if (request_length >= sizeof(request)) {
        set_error(error, capacity, "pedido HTTP demasiado longo%s", NULL);
        close(fd);
        return -EINVAL;
    }
    {
        size_t done = 0;

        while (done < request_length) {
            ssize_t written = write(fd, request + done,
                request_length - done);

            if (written <= 0) {
                set_error(error, capacity, "falhou o envio do pedido%s", NULL);
                close(fd);
                return -EIO;
            }
            done += (size_t)written;
        }
    }
    memset(&reader, 0, sizeof(reader));
    reader.fd = fd;
    if (reader_line(&reader, line, sizeof(line)) != 0) {
        set_error(error, capacity, "sem resposta do servidor%s", NULL);
        close(fd);
        return -EIO;
    }
    if (sscanf(line, "HTTP/%*d.%*d %d", &status) != 1) {
        set_error(error, capacity, "a resposta nao e HTTP%s", NULL);
        close(fd);
        return -EIO;
    }
    location[0] = '\0';
    for (;;) {
        char *colon;

        if (reader_line(&reader, line, sizeof(line)) != 0) {
            set_error(error, capacity, "cabecalho HTTP truncado%s", NULL);
            close(fd);
            return -EIO;
        }
        if (line[0] == '\0')
            break;
        colon = strchr(line, ':');
        if (colon == NULL)
            continue;
        *colon = '\0';
        colon++;
        while (*colon == ' ')
            colon++;
        if (same_text_nocase(line, "Content-Length")) {
            content_length = strtoull(colon, NULL, 10);
            have_length = 1;
        } else if (same_text_nocase(line, "Transfer-Encoding")) {
            if (contains_nocase(colon, "chunked"))
                chunked = 1;
        } else if (same_text_nocase(line, "Location")) {
            if (copy_text(location, location_capacity, colon) != 0)
                location[0] = '\0';
        }
    }
    if (result != NULL)
        result->status = status;
    if (status >= 300 && status < 400 && location[0] != '\0') {
        close(fd);
        return 1;
    }
    if (status < 200 || status >= 300) {
        format_message(error, capacity, "o servidor respondeu HTTP %d", NULL,
            status, 0);
        close(fd);
        return -EIO;
    }
    body_result = body_copy(&reader, target, content_length, have_length,
        chunked, error, capacity);
    close(fd);
    if (body_result != 0)
        return body_result;
    if (result != NULL)
        result->length = target->delivered;
    return 0;
}

int ghttp_get(const char *url, ghttp_sink_fn sink, void *context,
    ghttp_result_t *result, char *error, size_t error_capacity)
{
    char current[1024];
    int attempt;

    if (error != NULL && error_capacity > 0)
        error[0] = '\0';
    if (result != NULL) {
        result->status = 0;
        result->length = 0;
        result->final_url[0] = '\0';
    }
    if (copy_text(current, sizeof(current), url != NULL ? url : "") != 0) {
        set_error(error, error_capacity, "URL demasiado longo%s", NULL);
        return -EINVAL;
    }
    for (attempt = 0; attempt <= GHTTP_MAX_REDIRECTS; attempt++) {
        gurl_t target;
        body_target_t body;
        char location[1024];
        char authority[300];
        int outcome;

        if (url_split(current, &target, error, error_capacity) != 0)
            return -EINVAL;
        /* A autoridade tem de manter a porta: um redireccionamento para
         * "/pacote.tgz" num servidor na porta 50068 so serve nessa porta. */
        if (target.port == 80) {
            if (copy_text(authority, sizeof(authority), target.host) != 0) {
                set_error(error, error_capacity, "URL demasiado longo%s", NULL);
                return -EINVAL;
            }
        } else {
            char port_text[16];

            number_text(port_text, sizeof(port_text), target.port);
            if (build_url(authority, sizeof(authority), target.host, ":",
                    port_text) != 0) {
                set_error(error, error_capacity, "URL demasiado longo%s", NULL);
                return -EINVAL;
            }
        }
        body.sink = sink;
        body.context = context;
        body.delivered = 0;
        outcome = http_once(&target, &body, result, error, error_capacity,
            location, sizeof(location));
        if (outcome == 0) {
            if (result != NULL)
                (void)copy_text(result->final_url, sizeof(result->final_url),
                    current);
            return 0;
        }
        if (outcome != 1)
            return outcome;
        if (strncmp(location, "http://", 7) == 0) {
            if (copy_text(current, sizeof(current), location) != 0) {
                set_error(error, error_capacity, "URL demasiado longo%s", NULL);
                return -EINVAL;
            }
        } else if (location[0] == '/') {
            if (build_url(current, sizeof(current), "http://", authority,
                    location) != 0) {
                set_error(error, error_capacity, "URL demasiado longo%s", NULL);
                return -EINVAL;
            }
        } else {
            char base[1024];
            char *slash;

            if (copy_text(base, sizeof(base), target.path) != 0) {
                set_error(error, error_capacity, "URL demasiado longo%s", NULL);
                return -EINVAL;
            }
            slash = strrchr(base, '/');
            if (slash != NULL)
                slash[1] = '\0';
            else
                (void)copy_text(base, sizeof(base), "/");
            if (build_url(current, sizeof(current), "http://", authority,
                    base) != 0 || append_to(current, sizeof(current),
                    location) != 0) {
                set_error(error, error_capacity, "URL demasiado longo%s", NULL);
                return -EINVAL;
            }
        }
    }
    set_error(error, error_capacity,
        "demasiados redireccionamentos (mais de 5)%s", NULL);
    return 1;
}

typedef struct {
    int fd;
    int failed;
} file_sink_t;

static int file_sink(void *context, const void *bytes, size_t length)
{
    file_sink_t *file = (file_sink_t *)context;
    size_t done = 0;

    while (done < length) {
        ssize_t written = write(file->fd, (const char *)bytes + done,
            length - done);

        if (written <= 0) {
            file->failed = 1;
            return -EIO;
        }
        done += (size_t)written;
    }
    return 0;
}

int ghttp_download(const char *url, const char *path, ghttp_result_t *result,
    char *error, size_t error_capacity)
{
    file_sink_t file;
    int outcome;

    if (path == NULL) {
        set_error(error, error_capacity, "destino vazio%s", NULL);
        return -EINVAL;
    }
    file.fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    file.failed = 0;
    if (file.fd < 0) {
        if (error != NULL && error_capacity > 0)
            format_message(error, error_capacity,
                "nao foi possivel criar '%s' (errno %d)", path, errno, 0);
        return -errno;
    }
    outcome = ghttp_get(url, file_sink, &file, result, error, error_capacity);
    close(file.fd);
    if (outcome != 0) {
        (void)unlink(path);         /* meio pacote nao serve a ninguem */
        return outcome;
    }
    return 0;
}