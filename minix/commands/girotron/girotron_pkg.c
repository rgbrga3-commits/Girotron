#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include "girotron_http.h"
#include "girotron_inflate.h"
#include "girotron_pkg.h"
#include "girotron_tar.h"

#define GPKG_CONF_DEFAULT "/etc/girotron/pkgin.conf"
#define GPKG_PREFIX_DEFAULT "/usr/pkg"
#define GPKG_NAME_MAX 64
#define GPKG_VERSION_MAX 32
#define GPKG_FILE_MAX 128
#define GPKG_INDEX_MAX 1024

typedef struct {
    char name[GPKG_NAME_MAX];
    char version[GPKG_VERSION_MAX];
    unsigned long long size;
    char file[GPKG_FILE_MAX];
} gpkg_entry_t;

typedef struct {
    char repository[512];
    char prefix[256];
} gpkg_conf_t;

static const char *conf_path(void)
{
    const char *from_environment = getenv("GIROTRON_PKGIN_CONF");

    return from_environment != NULL && from_environment[0] != '\0' ?
        from_environment : GPKG_CONF_DEFAULT;
}

static const char *prefix_override(void)
{
    const char *from_environment = getenv("GIROTRON_PKGIN_PREFIX");

    return from_environment != NULL && from_environment[0] != '\0' ?
        from_environment : NULL;
}

static void config_defaults(gpkg_conf_t *conf)
{
    memset(conf, 0, sizeof(*conf));
    snprintf(conf->prefix, sizeof(conf->prefix), "%s", GPKG_PREFIX_DEFAULT);
}

/* Le o ficheiro de configuracao: linhas "chave valor", # comenta. */
static int config_load(gpkg_conf_t *conf, FILE *out)
{
    FILE *file;
    char line[600];
    const char *override;

    config_defaults(conf);
    file = fopen(conf_path(), "r");
    if (file == NULL) {
        fprintf(out, "sem %s: diga onde esta o repositorio.\n", conf_path());
        fprintf(out, "  mkdir -p /etc/girotron\n");
        fprintf(out, "  printf 'repositorio http://maquina/pasta\\n' > %s\n",
            conf_path());
        return -1;
    }
    while (fgets(line, sizeof(line), file) != NULL) {
        char *cursor = line;
        char *key;
        char *value;
        char *end;

        while (*cursor == ' ' || *cursor == '\t')
            cursor++;
        if (*cursor == '#' || *cursor == '\n' || *cursor == '\0')
            continue;
        end = cursor + strlen(cursor);
        while (end > cursor && (end[-1] == '\n' || end[-1] == '\r' ||
                end[-1] == ' ' || end[-1] == '\t'))
            *--end = '\0';
        key = cursor;
        while (*cursor != ' ' && *cursor != '\t' && *cursor != '\0')
            cursor++;
        if (*cursor == '\0')
            continue;
        *cursor++ = '\0';
        while (*cursor == ' ' || *cursor == '\t')
            cursor++;
        value = cursor;
        if (strcmp(key, "repositorio") == 0 || strcmp(key, "repository") == 0)
            snprintf(conf->repository, sizeof(conf->repository), "%s", value);
        else if (strcmp(key, "prefixo") == 0 || strcmp(key, "prefix") == 0)
            snprintf(conf->prefix, sizeof(conf->prefix), "%s", value);
    }
    fclose(file);
    override = prefix_override();
    if (override != NULL)
        snprintf(conf->prefix, sizeof(conf->prefix), "%s", override);
    if (conf->repository[0] == '\0') {
        fprintf(out, "%s sem a linha 'repositorio'.\n", conf_path());
        return -1;
    }
    if (strncmp(conf->repository, "https://", 8) == 0) {
        fprintf(out, "o repositorio e https: esta imagem nao tem TLS. "
            "Use http:// ou um espelho local.\n");
        return -1;
    }
    return 0;
}

static int ensure_directory(const char *path)
{
    if (mkdir(path, 0755) == 0 || errno == EEXIST)
        return 0;
    return -1;
}

/* O indice e o registo do que foi instalado vivem no prefixo (o /var/run e
 * ram-disk e perde-se no arranque). */
static void state_path(const gpkg_conf_t *conf, const char *name, char *out,
    size_t capacity)
{
    snprintf(out, capacity, "%s/pkgin/%s", conf->prefix, name);
}

static int state_ready(const gpkg_conf_t *conf, FILE *out)
{
    char directory[400];

    snprintf(directory, sizeof(directory), "%s/pkgin", conf->prefix);
    if (ensure_directory(conf->prefix) != 0 ||
            ensure_directory(directory) != 0) {
        fprintf(out, "nao foi possivel criar '%s' (errno %d)\n", directory,
            errno);
        return -1;
    }
    snprintf(directory, sizeof(directory), "%s/pkgin/instalados",
        conf->prefix);
    if (ensure_directory(directory) != 0) {
        fprintf(out, "nao foi possivel criar '%s' (errno %d)\n", directory,
            errno);
        return -1;
    }
    return 0;
}

static int read_all(const char *path, gbuf_t *buffer)
{
    FILE *file = fopen(path, "rb");
    unsigned char chunk[8192];
    size_t got;

    if (file == NULL)
        return -errno;
    while ((got = fread(chunk, 1, sizeof(chunk), file)) > 0) {
        if (gbuf_append(buffer, chunk, got) != 0) {
            fclose(file);
            return -ENOMEM;
        }
    }
    fclose(file);
    return 0;
}

/* Cada linha do indice: nome versao tamanho ficheiro. */
static int index_load(const char *path, gpkg_entry_t *entries, int maximum,
    int *count, FILE *out)
{
    FILE *file = fopen(path, "r");
    char line[600];
    int used = 0;

    *count = 0;
    if (file == NULL) {
        fprintf(out, "sem indice em %s: corra 'pkgin update' primeiro.\n", path);
        return -1;
    }
    while (fgets(line, sizeof(line), file) != NULL && used < maximum) {
        gpkg_entry_t entry;
        char *cursor = line;

        while (*cursor == ' ' || *cursor == '\t')
            cursor++;
        if (*cursor == '#' || *cursor == '\n' || *cursor == '\0')
            continue;
        memset(&entry, 0, sizeof(entry));
        if (sscanf(cursor, "%63s %31s %llu %127s", entry.name, entry.version,
                &entry.size, entry.file) != 4)
            continue;
        entries[used++] = entry;
    }
    fclose(file);
    *count = used;
    return 0;
}

static const gpkg_entry_t *index_find(const gpkg_entry_t *entries, int count,
    const char *name)
{
    int index;

    for (index = 0; index < count; index++) {
        if (strcmp(entries[index].name, name) == 0)
            return &entries[index];
    }
    return NULL;
}

static void installed_path(const gpkg_conf_t *conf, const char *name, char *out,
    size_t capacity)
{
    snprintf(out, capacity, "%s/pkgin/instalados/%s", conf->prefix, name);
}

static int command_update(const gpkg_conf_t *conf, FILE *out)
{
    char index_path[400];
    char url[1024];
    char error[256];
    ghttp_result_t result;

    if (state_ready(conf, out) != 0)
        return 1;
    state_path(conf, "indice.txt", index_path, sizeof(index_path));
    snprintf(url, sizeof(url), "%s/indice.txt", conf->repository);
    fprintf(out, "a descarregar %s\n", url);
    error[0] = '\0';
    if (ghttp_download(url, index_path, &result, error, sizeof(error)) != 0) {
        fprintf(out, "falhou: %s\n", error);
        return 1;
    }
    fprintf(out, "indice actualizado (%llu bytes, HTTP %d)\n", result.length,
        result.status);
    return 0;
}

typedef struct {
    FILE *file;
    unsigned int count;
} record_t;

static int record_sink(void *context, const gtar_entry_t *entry,
    const unsigned char *data, size_t length)
{
    record_t *record = (record_t *)context;

    (void)data;
    (void)length;
    if (entry->name[0] != '\0') {
        fprintf(record->file, "%c %s\n", entry->type, entry->name);
        record->count++;
    }
    return 0;
}

static int command_install(const gpkg_conf_t *conf, const char *name, FILE *out)
{
    gpkg_entry_t entries[GPKG_INDEX_MAX];
    const gpkg_entry_t *entry;
    char index_path[400];
    char cache[400];
    char package[1024];
    char url[1024];
    char record_path[500];
    char error[256];
    char tar_error[256];
    const char *reason = "sem erro";
    gbuf_t packed;
    gbuf_t content;
    ghttp_result_t result;
    record_t record;
    FILE *file;
    int count = 0;

    if (state_ready(conf, out) != 0)
        return 1;
    state_path(conf, "indice.txt", index_path, sizeof(index_path));
    if (index_load(index_path, entries, GPKG_INDEX_MAX, &count, out) != 0)
        return 1;
    entry = index_find(entries, count, name);
    if (entry == NULL) {
        fprintf(out, "'%s' nao esta no indice (%d pacotes). Veja 'pkgin list'.\n",
            name, count);
        return 1;
    }
    snprintf(cache, sizeof(cache), "%s/pkgin/cache", conf->prefix);
    if (ensure_directory(cache) != 0) {
        fprintf(out, "nao foi possivel criar '%s' (errno %d)\n", cache, errno);
        return 1;
    }
    snprintf(package, sizeof(package), "%s/%s", cache, entry->file);
    snprintf(url, sizeof(url), "%s/%s", conf->repository, entry->file);
    fprintf(out, "a descarregar %s (%llu bytes anunciados)\n", url, entry->size);
    error[0] = '\0';
    if (ghttp_download(url, package, &result, error, sizeof(error)) != 0) {
        fprintf(out, "falhou: %s\n", error);
        return 1;
    }
    if (entry->size != 0 && result.length != entry->size)
        fprintf(out, "aviso: o indice dizia %llu bytes e vieram %llu\n",
            entry->size, result.length);
    gbuf_init(&packed);
    gbuf_init(&content);
    if (read_all(package, &packed) != 0) {
        fprintf(out, "nao foi possivel ler %s\n", package);
        gbuf_free(&packed);
        gbuf_free(&content);
        return 1;
    }
    error[0] = '\0';
    if (ginflate_gzip(packed.data, packed.length, &content, &reason) != 0) {
        fprintf(out, "pacote invalido (%s): %s\n", entry->file, reason);
        gbuf_free(&packed);
        gbuf_free(&content);
        return 1;
    }
    gbuf_free(&packed);
    installed_path(conf, entry->name, record_path, sizeof(record_path));
    file = fopen(record_path, "w");
    if (file == NULL) {
        fprintf(out, "nao foi possivel registar em %s (errno %d)\n",
            record_path, errno);
        gbuf_free(&content);
        return 1;
    }
    record.file = file;
    record.count = 0;
    tar_error[0] = '\0';
    if (gtar_walk(content.data, content.length, record_sink, &record,
            tar_error, sizeof(tar_error)) != 0) {
        fclose(file);
        fprintf(out, "pacote invalido: %s\n", tar_error);
        (void)unlink(record_path);
        gbuf_free(&content);
        return 1;
    }
    fclose(file);
    tar_error[0] = '\0';
    if (gtar_extract_to(content.data, content.length, conf->prefix, tar_error,
            sizeof(tar_error)) != 0) {
        fprintf(out, "extracao falhou: %s\n", tar_error);
        (void)unlink(record_path);
        gbuf_free(&content);
        return 1;
    }
    gbuf_free(&content);
    fprintf(out, "instalado %s %s: %u entradas em %s\n", entry->name,
        entry->version, record.count, conf->prefix);
    fprintf(out, "os binarios ficam em %s/bin (por exemplo %s/bin/%s).\n",
        conf->prefix, conf->prefix, entry->name);
    fprintf(out, "nota: este gestor nao corre scripts de instalacao (+INSTALL) "
        "de proposito.\n");
        {
        char adir[512], apath[512], exe[512];
        FILE *af;
        snprintf(adir, sizeof(adir), "%s/pkgin/atalhos", conf->prefix);
        (void)mkdir(adir, 0755); /* EEXIST e' normal: a pasta ja existe */
        snprintf(exe, sizeof(exe), "%s/bin/%s", conf->prefix, name);
        if (access(exe, X_OK) != 0)
            snprintf(exe, sizeof(exe), "%s/bin/%s", conf->prefix, entry->name);
        snprintf(apath, sizeof(apath), "%s/%s.origem", adir, name);
        af = fopen(apath, "w");
        if (af != NULL) {
            fprintf(af, "/\n%s\n", exe);
            (void)fclose(af);
            fprintf(out, "atalho no ambiente: %s (lanca %s)\n", name, exe);
        }
    }
return 0;
}

static int command_remove(const gpkg_conf_t *conf, const char *name, FILE *out)
{
    static char directories[64][512];
    char record_path[500];
    char line[600];
    FILE *file;
    int directory_count = 0;
    int removed = 0;

    installed_path(conf, name, record_path, sizeof(record_path));
    file = fopen(record_path, "r");
    if (file == NULL) {
        fprintf(out, "'%s' nao esta instalado (sem %s)\n", name, record_path);
        return 1;
    }
    while (fgets(line, sizeof(line), file) != NULL) {
        char type = line[0];
        char *member = line + 2;
        char path[1024];
        char *end = member + strlen(member);

        while (end > member && (end[-1] == '\n' || end[-1] == '\r'))
            *--end = '\0';
        if (member[0] == '\0')
            continue;
        snprintf(path, sizeof(path), "%s/%s", conf->prefix, member);
        if (type == '5') {
            size_t length = strlen(path);

            if (directory_count < 64 && length < sizeof(directories[0])) {
                memcpy(directories[directory_count], path, length + 1);
                directory_count++;
            }
            continue;
        }
        if (unlink(path) == 0)
            removed++;
    }
    fclose(file);
    while (directory_count > 0) {
        directory_count--;
        (void)rmdir(directories[directory_count]);
    }
    if (unlink(record_path) != 0) {
        fprintf(out, "removidos %d ficheiros, mas o registo %s ficou\n",
            removed, record_path);
        return 1;
    }
    fprintf(out, "'%s' removido (%d ficheiros)\n", name, removed);
    return 0;
}

static int command_list(const gpkg_conf_t *conf, const char *filter, FILE *out)
{
    gpkg_entry_t entries[GPKG_INDEX_MAX];
    char index_path[400];
    int count = 0;
    int index;
    int shown = 0;

    state_path(conf, "indice.txt", index_path, sizeof(index_path));
    if (index_load(index_path, entries, GPKG_INDEX_MAX, &count, out) != 0)
        return 1;
    fprintf(out, "repositorio %s (%d pacotes)\n", conf->repository, count);
    for (index = 0; index < count; index++) {
        if (filter != NULL && strstr(entries[index].name, filter) == NULL)
            continue;
        fprintf(out, "  %-24s %-12s %llu bytes  %s\n", entries[index].name,
            entries[index].version, entries[index].size,
            entries[index].file);
        shown++;
    }
    if (filter != NULL)
        fprintf(out, "%d pacotes com '%s'\n", shown, filter);
    return 0;
}

static int command_installed(const gpkg_conf_t *conf, FILE *out)
{
    char directory[400];
    DIR *dir;
    struct dirent *item;
    int shown = 0;

    snprintf(directory, sizeof(directory), "%s/pkgin/instalados", conf->prefix);
    dir = opendir(directory);
    if (dir == NULL) {
        fprintf(out, "nada instalado (sem %s)\n", directory);
        return 0;
    }
    fprintf(out, "instalado em %s:\n", conf->prefix);
    while ((item = readdir(dir)) != NULL) {
        if (item->d_name[0] == '.')
            continue;
        fprintf(out, "  %s\n", item->d_name);
        shown++;
    }
    closedir(dir);
    fprintf(out, "%d pacotes\n", shown);
    return 0;
}

static void usage(FILE *out)
{
    fprintf(out, "pkgin — gestor de pacotes do GiroTron (http, sem TLS)\n");
    fprintf(out, "  pkgin update              descarrega o indice do repositorio\n");
    fprintf(out, "  pkgin list [texto]        lista (ou filtra) os pacotes\n");
    fprintf(out, "  pkgin search <texto>      procura no nome\n");
    fprintf(out, "  pkgin install <nome>      descarrega e instala em /usr/pkg\n");
    fprintf(out, "  pkgin remove <nome>       apaga o que o pacote instalou\n");
    fprintf(out, "  pkgin installed           o que esta instalado\n");
    fprintf(out, "Configuracao: %s (repositorio http://...)\n", conf_path());
}

int gpkgin_main(int argument_count, char **arguments, FILE *out)
{
    gpkg_conf_t conf;

    if (out == NULL)
        out = stdout;
    if (argument_count < 2) {
        usage(out);
        return 0;
    }
    if (strcmp(arguments[1], "help") == 0 || strcmp(arguments[1], "-h") == 0 ||
            strcmp(arguments[1], "--help") == 0) {
        usage(out);
        return 0;
    }
    /* O `installed` nao precisa de repositorio configurado. */
    if (strcmp(arguments[1], "installed") == 0) {
        if (config_load(&conf, out) != 0)
            config_defaults(&conf);
        return command_installed(&conf, out);
    }
    if (config_load(&conf, out) != 0)
        return 1;
    if (strcmp(arguments[1], "update") == 0)
        return command_update(&conf, out);
    if (strcmp(arguments[1], "list") == 0)
        return command_list(&conf, argument_count > 2 ? arguments[2] : NULL,
            out);
    if (strcmp(arguments[1], "search") == 0) {
        if (argument_count < 3) {
            fprintf(out, "search precisa de um texto\n");
            return 1;
        }
        return command_list(&conf, arguments[2], out);
    }
    if (strcmp(arguments[1], "install") == 0) {
        if (argument_count < 3) {
            fprintf(out, "install precisa do nome do pacote\n");
            return 1;
        }
        return command_install(&conf, arguments[2], out);
    }
    if (strcmp(arguments[1], "remove") == 0) {
        if (argument_count < 3) {
            fprintf(out, "remove precisa do nome do pacote\n");
            return 1;
        }
        return command_remove(&conf, arguments[2], out);
    }
    fprintf(out, "subcomando desconhecido: %s\n", arguments[1]);
    usage(out);
    return 1;
}