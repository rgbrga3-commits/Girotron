#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include "girotron_desktop.h"

#ifdef GIROTRON_MINIX_IPC
#include <minix/girotron_hdc.h>
#include <minix/girotron_ipc.h>
#endif

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

#define HV_WORDS 32
#define HV_BITS (HV_WORDS * 32)
#define MAX_FILE_BYTES (1024UL * 1024UL)
#define MAX_TOKENS_PER_FILE 8192UL
#define MAX_FILES 10000
#define MAX_DEPTH 24
#define MAX_RESULTS 10
#define GIROTRON_MAX_INPUT 2048
#define TOKEN_CAPACITY 96

typedef struct {
    char path[PATH_MAX];
    unsigned long size;
    unsigned long mtime;
    uint32_t vector[HV_WORDS];
} Document;

typedef struct {
    long sums[HV_BITS];
    char token[TOKEN_CAPACITY];
    size_t token_length;
    unsigned long token_count;
} Encoder;

typedef struct {
    size_t document_index;
    double score;
} SearchResult;

static Document *documents;
static size_t document_count;
static size_t document_capacity;
static const Document *previous_documents;
static size_t previous_document_count;
static char data_root[PATH_MAX];
static char documents_root[PATH_MAX];
static char index_path[PATH_MAX];

static int path_join(char *output, size_t capacity, const char *left,
                     const char *right)
{
    int written = snprintf(output, capacity, "%s/%s", left, right);
    if (written < 0 || (size_t)written >= capacity) {
        fprintf(stderr, "caminho longo demais: %s/%s\n", left, right);
        return -1;
    }
    return 0;
}

static int make_directory(const char *path)
{
    struct stat status;
    if (stat(path, &status) == 0) {
        if (S_ISDIR(status.st_mode)) {
            return 0;
        }
        fprintf(stderr, "o caminho existe, mas não é uma pasta: %s\n", path);
        return -1;
    }
    if (errno != ENOENT) {
        fprintf(stderr, "não foi possível verificar %s: %s\n", path,
                strerror(errno));
        return -1;
    }
    if (mkdir(path, 0755) != 0 && errno != EEXIST) {
        fprintf(stderr, "não foi possível criar %s: %s\n", path,
                strerror(errno));
        return -1;
    }
    return 0;
}

static int has_control_characters(const char *text)
{
    const unsigned char *cursor = (const unsigned char *)text;
    while (*cursor != '\0') {
        if (*cursor < 32 || *cursor == 127) {
            return 1;
        }
        cursor++;
    }
    return 0;
}

static int is_safe_relative_path(const char *path)
{
    const char *component = path;
    if (path[0] == '/' || path[0] == '\0' || has_control_characters(path)) {
        return 0;
    }
    while (*component != '\0') {
        const char *end = strchr(component, '/');
        size_t length = end == NULL ? strlen(component) :
                                      (size_t)(end - component);
        if (length == 0 ||
            (length == 1 && component[0] == '.') ||
            (length == 2 && component[0] == '.' && component[1] == '.')) {
            return 0;
        }
        if (end == NULL) {
            break;
        }
        component = end + 1;
    }
    return 1;
}

static int is_supported_file(const char *name)
{
    static const char *extensions[] = {
        ".txt", ".md", ".csv", ".json", ".rst", ".py", ".c", ".h",
        ".log", ".html", ".htm", NULL
    };
    const char *dot = strrchr(name, '.');
    size_t i;
    if (dot == NULL) {
        return 0;
    }
    for (i = 0; extensions[i] != NULL; i++) {
        const char *left = dot;
        const char *right = extensions[i];
        while (*left != '\0' && *right != '\0' &&
               tolower((unsigned char)*left) == (unsigned char)*right) {
            left++;
            right++;
        }
        if (*left == '\0' && *right == '\0') {
            return 1;
        }
    }
    return 0;
}

static uint32_t hash_token(const char *token)
{
    const unsigned char *cursor = (const unsigned char *)token;
    uint32_t hash = UINT32_C(2166136261);
    while (*cursor != '\0') {
        hash ^= (uint32_t)*cursor++;
        hash *= UINT32_C(16777619);
    }
    return hash;
}

static uint32_t next_random(uint32_t *state)
{
    uint32_t value = *state;
    value ^= value << 13;
    value ^= value >> 17;
    value ^= value << 5;
    *state = value;
    return value;
}

static int is_stop_word(const char *token)
{
    static const char *words[] = {
        "a", "as", "ao", "aos", "com", "da", "das", "de", "do", "dos",
        "e", "em", "na", "nas", "no", "nos", "o", "os", "ou", "para",
        "por", "que", "se", "um", "uma", "the", "and", "for", "of", "to",
        NULL
    };
    size_t i;
    for (i = 0; words[i] != NULL; i++) {
        if (strcmp(token, words[i]) == 0) {
            return 1;
        }
    }
    return 0;
}

static void encoder_add_token(Encoder *encoder)
{
    uint32_t state;
    size_t word;
    size_t bit;
    if (encoder->token_length < 2) {
        encoder->token_length = 0;
        return;
    }
    encoder->token[encoder->token_length] = '\0';
    if (!is_stop_word(encoder->token) &&
        encoder->token_count < MAX_TOKENS_PER_FILE) {
        state = hash_token(encoder->token);
        if (state == 0) {
            state = UINT32_C(0x9e3779b9);
        }
        for (word = 0; word < HV_WORDS; word++) {
            uint32_t random_bits = next_random(&state);
            for (bit = 0; bit < 32; bit++) {
                encoder->sums[word * 32 + bit] +=
                    (random_bits & (UINT32_C(1) << bit)) ? 1 : -1;
            }
        }
        encoder->token_count++;
    }
    encoder->token_length = 0;
}

static void encoder_add_byte(Encoder *encoder, unsigned char byte)
{
    if (isalnum(byte) || byte >= 128) {
        if (encoder->token_length + 1 < sizeof(encoder->token)) {
            encoder->token[encoder->token_length++] =
                byte < 128 ? (char)tolower(byte) : (char)byte;
        }
    } else {
        encoder_add_token(encoder);
    }
}

static void encoder_finish(Encoder *encoder, uint32_t output[HV_WORDS])
{
    size_t i;
    encoder_add_token(encoder);
    for (i = 0; i < HV_WORDS; i++) {
        output[i] = 0;
    }
    if (encoder->token_count == 0) {
        return;
    }
    for (i = 0; i < HV_BITS; i++) {
        if (encoder->sums[i] >= 0) {
            output[i / 32] |= UINT32_C(1) << (i % 32);
        }
    }
}

static int encode_text_file(const char *path, uint32_t output[HV_WORDS])
{
    FILE *file;
    Encoder encoder;
    int byte;
    struct stat status;
    memset(&encoder, 0, sizeof(encoder));

    if (stat(path, &status) != 0) {
        fprintf(stderr, "não foi possível verificar %s: %s\n", path,
                strerror(errno));
        return -1;
    }
    if (!S_ISREG(status.st_mode) || (unsigned long)status.st_size > MAX_FILE_BYTES) {
        return 0;
    }
    file = fopen(path, "rb");
    if (file == NULL) {
        fprintf(stderr, "não foi possível abrir %s: %s\n", path,
                strerror(errno));
        return -1;
    }
    while ((byte = fgetc(file)) != EOF) {
        if (byte == 0) {
            fclose(file);
            return 0;
        }
        encoder_add_byte(&encoder, (unsigned char)byte);
    }
    if (ferror(file)) {
        fprintf(stderr, "erro ao ler %s\n", path);
        fclose(file);
        return -1;
    }
    if (fclose(file) != 0) {
        fprintf(stderr, "erro ao fechar %s\n", path);
        return -1;
    }
    encoder_finish(&encoder, output);
    return encoder.token_count == 0 ? 0 : 1;
}

static int append_document(const Document *document)
{
    Document *resized;
    size_t new_capacity;
    if (document_count >= MAX_FILES) {
        fprintf(stderr, "limite de %d arquivos atingido\n", MAX_FILES);
        return -1;
    }
    if (document_count == document_capacity) {
        new_capacity = document_capacity == 0 ? 32 : document_capacity * 2;
        resized = (Document *)realloc(documents,
                                      new_capacity * sizeof(*documents));
        if (resized == NULL) {
            fprintf(stderr, "memória insuficiente para o índice\n");
            return -1;
        }
        documents = resized;
        document_capacity = new_capacity;
    }
    documents[document_count++] = *document;
    return 0;
}

static const Document *find_previous_document(const char *path,
                                             unsigned long size,
                                             unsigned long mtime)
{
    size_t i;
    for (i = 0; i < previous_document_count; i++) {
        if (previous_documents[i].size == size &&
            previous_documents[i].mtime == mtime &&
            strcmp(previous_documents[i].path, path) == 0) {
            return &previous_documents[i];
        }
    }
    return NULL;
}

static int scan_directory(const char *full_path, const char *relative_path,
                          int depth)
{
    DIR *directory;
    struct dirent *entry;
    int added = 0;
    if (depth > MAX_DEPTH) {
        fprintf(stderr, "profundidade máxima ignorada: %s\n", full_path);
        return 0;
    }
    directory = opendir(full_path);
    if (directory == NULL) {
        fprintf(stderr, "não foi possível abrir a pasta %s: %s\n", full_path,
                strerror(errno));
        return -1;
    }
    while ((entry = readdir(directory)) != NULL) {
        char child_path[PATH_MAX];
        char child_relative[PATH_MAX];
        struct stat status;
        if (entry->d_name[0] == '.' ||
            has_control_characters(entry->d_name)) {
            continue;
        }
        if (path_join(child_path, sizeof(child_path), full_path,
                      entry->d_name) != 0) {
            continue;
        }
        if (*relative_path == '\0') {
            if (snprintf(child_relative, sizeof(child_relative), "%s",
                         entry->d_name) >= (int)sizeof(child_relative)) {
                fprintf(stderr, "caminho relativo longo demais; ignorado\n");
                continue;
            }
        } else if (path_join(child_relative, sizeof(child_relative),
                             relative_path, entry->d_name) != 0) {
            continue;
        }
        if (lstat(child_path, &status) != 0) {
            fprintf(stderr, "não foi possível verificar %s: %s\n",
                    child_path, strerror(errno));
            continue;
        }
        if (S_ISLNK(status.st_mode)) {
            continue;
        }
        if (S_ISDIR(status.st_mode)) {
            int nested = scan_directory(child_path, child_relative, depth + 1);
            if (nested < 0) {
                closedir(directory);
                return -1;
            }
            added += nested;
            continue;
        }
        if (!S_ISREG(status.st_mode) || !is_supported_file(entry->d_name) ||
            (unsigned long)status.st_size > MAX_FILE_BYTES) {
            continue;
        }
        {
            Document document;
            char absolute_path[PATH_MAX];
            int encoded;
            memset(&document, 0, sizeof(document));
            if (snprintf(document.path, sizeof(document.path), "%s",
                         child_relative) >= (int)sizeof(document.path)) {
                fprintf(stderr, "caminho longo demais; ignorado: %s\n",
                        child_path);
                continue;
            }
            if (snprintf(absolute_path, sizeof(absolute_path), "%s",
                         child_path) >= (int)sizeof(absolute_path)) {
                continue;
            }
            {
                const Document *previous = find_previous_document(
                    child_relative, (unsigned long)status.st_size,
                    (unsigned long)status.st_mtime);
                if (previous != NULL) {
                    if (append_document(previous) != 0) {
                        closedir(directory);
                        return -1;
                    }
                    added++;
                    continue;
                }
            }
            encoded = encode_text_file(absolute_path, document.vector);
            if (encoded < 0) {
                continue;
            }
            if (encoded == 0) {
                continue;
            }
            document.size = (unsigned long)status.st_size;
            document.mtime = (unsigned long)status.st_mtime;
            if (append_document(&document) != 0) {
                closedir(directory);
                return -1;
            }
            added++;
        }
    }
    if (closedir(directory) != 0) {
        fprintf(stderr, "erro ao fechar a pasta %s\n", full_path);
        return -1;
    }
    return added;
}

static int save_index(void)
{
    char temporary_path[PATH_MAX];
    FILE *file;
    size_t i;
    size_t word;
    if (path_join(temporary_path, sizeof(temporary_path), data_root,
                  ".girotron-index-v1.tmp") != 0) {
        return -1;
    }
    file = fopen(temporary_path, "w");
    if (file == NULL) {
        fprintf(stderr, "não foi possível gravar %s: %s\n", temporary_path,
                strerror(errno));
        return -1;
    }
    for (i = 0; i < document_count; i++) {
        if (fprintf(file, "%s\t%lu\t%lu\t", documents[i].path,
                    documents[i].size, documents[i].mtime) < 0) {
            fprintf(stderr, "erro ao escrever o índice\n");
            fclose(file);
            remove(temporary_path);
            return -1;
        }
        for (word = 0; word < HV_WORDS; word++) {
            if (fprintf(file, "%08lx",
                        (unsigned long)documents[i].vector[word]) < 0) {
                fprintf(stderr, "erro ao escrever o índice\n");
                fclose(file);
                remove(temporary_path);
                return -1;
            }
        }
        if (fputc('\n', file) == EOF) {
            fprintf(stderr, "erro ao escrever o índice\n");
            fclose(file);
            remove(temporary_path);
            return -1;
        }
    }
    if (fclose(file) != 0) {
        fprintf(stderr, "erro ao fechar o índice temporário\n");
        remove(temporary_path);
        return -1;
    }
    if (rename(temporary_path, index_path) != 0) {
        fprintf(stderr, "não foi possível atualizar %s: %s\n", index_path,
                strerror(errno));
        remove(temporary_path);
        return -1;
    }
    return 0;
}

static int load_index(void)
{
    FILE *file = fopen(index_path, "r");
    char line[PATH_MAX + 512];
    if (file == NULL) {
        if (errno != ENOENT) {
            fprintf(stderr, "não foi possível ler o índice %s: %s\n",
                    index_path, strerror(errno));
        }
        return 0;
    }
    while (fgets(line, sizeof(line), file) != NULL) {
        char *size_field;
        char *mtime_field;
        char *vector_field;
        char *end;
        unsigned long parsed_size;
        unsigned long parsed_mtime;
        size_t i;
        Document document;
        size_t path_length;
        size_t vector_length;
        path_length = strlen(line);
        if (path_length > 0 && line[path_length - 1] == '\n') {
            line[--path_length] = '\0';
        }
        size_field = strchr(line, '\t');
        if (size_field == NULL) {
            fprintf(stderr, "registro inválido ignorado no índice\n");
            continue;
        }
        *size_field++ = '\0';
        mtime_field = strchr(size_field, '\t');
        if (mtime_field == NULL) {
            fprintf(stderr, "registro inválido ignorado no índice\n");
            continue;
        }
        *mtime_field++ = '\0';
        vector_field = strchr(mtime_field, '\t');
        if (vector_field == NULL || !is_safe_relative_path(line) ||
            strlen(line) >= sizeof(document.path)) {
            fprintf(stderr, "caminho inválido ignorado no índice\n");
            continue;
        }
        *vector_field++ = '\0';
        parsed_size = strtoul(size_field, &end, 10);
        if (*size_field == '\0' || *end != '\0') {
            fprintf(stderr, "tamanho inválido ignorado no índice\n");
            continue;
        }
        parsed_mtime = strtoul(mtime_field, &end, 10);
        if (*mtime_field == '\0' || *end != '\0') {
            fprintf(stderr, "data inválida ignorada no índice\n");
            continue;
        }
        vector_length = strlen(vector_field);
        if (vector_length != HV_WORDS * 8) {
            fprintf(stderr, "vetor inválido ignorado no índice\n");
            continue;
        }
        memset(&document, 0, sizeof(document));
        memcpy(document.path, line, strlen(line) + 1);
        document.size = parsed_size;
        document.mtime = parsed_mtime;
        for (i = 0; i < HV_WORDS; i++) {
            char word_text[9];
            unsigned long value;
            memcpy(word_text, vector_field + i * 8, 8);
            word_text[8] = '\0';
            value = strtoul(word_text, &end, 16);
            if (*end != '\0' || value > UINT32_MAX) {
                break;
            }
            document.vector[i] = (uint32_t)value;
        }
        if (i != HV_WORDS) {
            fprintf(stderr, "vetor inválido ignorado no índice\n");
            continue;
        }
        if (append_document(&document) != 0) {
            fclose(file);
            return -1;
        }
    }
    if (ferror(file)) {
        fprintf(stderr, "erro ao ler o índice %s\n", index_path);
        fclose(file);
        return -1;
    }
    if (fclose(file) != 0) {
        fprintf(stderr, "erro ao fechar o índice %s\n", index_path);
        return -1;
    }
    return 0;
}

static unsigned int count_bits(uint32_t value)
{
    unsigned int count = 0;
    while (value != 0) {
        count += value & 1U;
        value >>= 1;
    }
    return count;
}

static int search_before(const SearchResult *left, const SearchResult *right)
{
    if (left->score != right->score) {
        return left->score > right->score;
    }
    return strcmp(documents[left->document_index].path,
                  documents[right->document_index].path) < 0;
}

static void search_documents(const char *query)
{
    Encoder encoder;
    uint32_t query_vector[HV_WORDS];
    SearchResult results[MAX_RESULTS];
    size_t result_count = 0;
    size_t i;
    memset(&encoder, 0, sizeof(encoder));
    while (*query != '\0') {
        encoder_add_byte(&encoder, (unsigned char)*query++);
    }
    encoder_finish(&encoder, query_vector);
    if (encoder.token_count == 0) {
        printf("Digite pelo menos uma palavra para buscar.\n");
        return;
    }
    for (i = 0; i < document_count; i++) {
        SearchResult candidate;
        size_t word;
        unsigned int same_bits = 0;
        size_t insert_at;
        candidate.document_index = i;
        for (word = 0; word < HV_WORDS; word++) {
            same_bits += count_bits(~(query_vector[word] ^
                                      documents[i].vector[word]));
        }
        candidate.score = 100.0 * (double)same_bits / (double)HV_BITS;
        insert_at = 0;
        while (insert_at < result_count &&
               !search_before(&candidate, &results[insert_at])) {
            insert_at++;
        }
        if (insert_at >= MAX_RESULTS) {
            continue;
        }
        if (result_count < MAX_RESULTS) {
            result_count++;
        }
        {
            size_t move;
            for (move = result_count - 1; move > insert_at; move--) {
                results[move] = results[move - 1];
            }
        }
        results[insert_at] = candidate;
    }
    if (result_count == 0) {
        printf("Ainda não há arquivos indexados. Use `scan`.\n");
        return;
    }
    printf("Resultados aproximados (similaridade HDC):\n");
    for (i = 0; i < result_count; i++) {
        const Document *document = &documents[results[i].document_index];
        printf("  %5.1f%%  %s (%lu bytes)\n", results[i].score,
               document->path, document->size);
    }
}

static int refresh_index(void)
{
    Document *previous = documents;
    size_t previous_count = document_count;
    size_t previous_capacity = document_capacity;
    int found;
    documents = NULL;
    document_count = 0;
    document_capacity = 0;
    previous_documents = previous;
    previous_document_count = previous_count;
    found = scan_directory(documents_root, "", 0);
    previous_documents = NULL;
    previous_document_count = 0;
    if (found < 0) {
        free(documents);
        documents = previous;
        document_count = previous_count;
        document_capacity = previous_capacity;
        return -1;
    }
    if (save_index() != 0) {
        free(previous);
        return -1;
    }
    free(previous);
    printf("Indexados %lu arquivo(s) de texto em %s.\n",
           (unsigned long)document_count, documents_root);
    return 0;
}

static void print_help(void)
{
    printf("Comandos do GiroTron:\n"
           "  scan                 reindexar os arquivos em documentos/\n"
           "  search <texto>       buscar por similaridade HDC\n"
#ifdef GIROTRON_MINIX_IPC
           "  learn <texto>        guardar texto na memoria HDC do servico\n"
           "  recall <texto>       recuperar memoria por similaridade\n"
           "  memstatus            mostrar estado do servico HDC/SDM\n"
#endif
           "  run <arquivo.py>     executar script usando o TinyPy instalado\n"
           "  list                 listar os arquivos indexados\n"
           "  status               mostrar estado da memória local\n"
           "  --desktop            abrir a interface gráfica GiroTron/VBE\n"
           "  help                 mostrar esta ajuda\n"
           "  exit                 sair\n\n"
           "O runtime TinyPy é opcional. Configure GIROTRON_TINYPY com o "
           "caminho do executável,\n"
           "ou instale `tinypy` no PATH. Execute apenas scripts em que "
           "confia.\n"
           "\nAdicione arquivos em: %s\n", documents_root);
}

#ifdef GIROTRON_MINIX_IPC
static void learn_memory(const char *text)
{
    int record_count;
    int result = girotron_ipc_learn(text, strlen(text), &record_count);
    if (result != 0) {
        fprintf(stderr, "falha ao aprender texto via HDC/SDM: %d\n", result);
        return;
    }
    printf("Memoria persistida; registros: %d.\n", record_count);
}

static void recall_memory(const char *query)
{
    char output[GIROTRON_HDC_MAX_TEXT + 1];
    int similarity;
    int result = girotron_ipc_recall(query, strlen(query), output,
                                     sizeof(output), &similarity);
    if (result == ENOENT) {
        printf("Nenhuma memoria suficientemente semelhante.\n");
    } else if (result != 0) {
        fprintf(stderr, "falha ao consultar HDC/SDM: %d\n", result);
    } else {
        printf("Memoria (%d%%): %s\n", similarity, output);
    }
}

static void print_memory_status(void)
{
    int record_count;
    int result = girotron_ipc_status(&record_count);
    if (result != 0) {
        fprintf(stderr, "falha ao consultar estado HDC/SDM: %d\n", result);
        return;
    }
    printf("Registros persistidos no servico HDC/SDM: %d\n", record_count);
}
#endif

static void print_status(void)
{
    printf("Base de dados: %s\n"
           "Pasta de documentos: %s\n"
           "Arquivos indexados: %lu\n"
           "Vetor por arquivo: %d bits\n",
           data_root, documents_root, (unsigned long)document_count, HV_BITS);
}

static void list_documents(void)
{
    size_t i;
    if (document_count == 0) {
        printf("Nenhum arquivo indexado. Adicione arquivos e use `scan`.\n");
        return;
    }
    for (i = 0; i < document_count; i++) {
        printf("  %s (%lu bytes)\n", documents[i].path, documents[i].size);
    }
}

static int read_vga_input(const char *prompt, char *buffer, size_t capacity)
{
    size_t length;
    int ch;

    fputs(prompt, stdout);
    fflush(stdout);
    if (fgets(buffer, capacity, stdin) == NULL) {
        return ferror(stdin) ? -1 : 0;
    }

    length = strlen(buffer);
    while (length > 0 &&
           (buffer[length - 1] == '\n' || buffer[length - 1] == '\r')) {
        buffer[--length] = '\0';
    }
    if (length == capacity - 1 && !feof(stdin)) {
        while ((ch = getchar()) != '\n' && ch != EOF) {
        }
        fprintf(stderr, "Entrada longa demais; tente novamente.\n");
        return -1;
    }
    return 1;
}

static int run_vga_ui(void)
{
    char choice[32];
    char text[GIROTRON_HDC_MAX_TEXT + 2];

    for (;;) {
        int input_status;

        printf("\n"
               "+--------------------------------------------------------------+\n"
               "| GIROTRON - INTERFACE REDUZIDA (VGA TEXTO)                    |\n"
               "+--------------------------------------------------------------+\n"
               "| 1. Buscar arquivos       2. Reindexar documentos             |\n"
               "| 3. Aprender memoria HDC  4. Recuperar memoria HDC             |\n"
               "| 5. Estado da memoria     6. Listar documentos                |\n"
               "| 7. Ajuda                 0. Sair para o login MINIX           |\n"
               "+--------------------------------------------------------------+\n"
               "Dados locais: %s\n", documents_root);

        input_status = read_vga_input("Opcao: ", choice, sizeof(choice));
        if (input_status == 0) {
            return 0;
        }
        if (input_status < 0) {
            continue;
        }

        if (strcmp(choice, "0") == 0) {
            return 0;
        } else if (strcmp(choice, "1") == 0) {
            input_status = read_vga_input("Buscar texto: ", text,
                                          sizeof(text));
            if (input_status == 0) {
                return 0;
            }
            if (input_status > 0) {
                search_documents(text);
            }
        } else if (strcmp(choice, "2") == 0) {
            if (refresh_index() != 0) {
                fprintf(stderr, "A indexacao nao foi concluida.\n");
            }
        } else if (strcmp(choice, "3") == 0) {
#ifdef GIROTRON_MINIX_IPC
            input_status = read_vga_input("Texto para aprender: ", text,
                                          sizeof(text));
            if (input_status == 0) {
                return 0;
            }
            if (input_status > 0 && text[0] != '\0') {
                learn_memory(text);
            }
#else
            fprintf(stderr, "Memoria HDC indisponivel nesta compilacao.\n");
#endif
        } else if (strcmp(choice, "4") == 0) {
#ifdef GIROTRON_MINIX_IPC
            input_status = read_vga_input("Consulta de memoria: ", text,
                                          sizeof(text));
            if (input_status == 0) {
                return 0;
            }
            if (input_status > 0 && text[0] != '\0') {
                recall_memory(text);
            }
#else
            fprintf(stderr, "Memoria HDC indisponivel nesta compilacao.\n");
#endif
        } else if (strcmp(choice, "5") == 0) {
#ifdef GIROTRON_MINIX_IPC
            print_memory_status();
#else
            fprintf(stderr, "Memoria HDC indisponivel nesta compilacao.\n");
#endif
        } else if (strcmp(choice, "6") == 0) {
            list_documents();
        } else if (strcmp(choice, "7") == 0) {
            print_help();
        } else {
            fprintf(stderr, "Opcao invalida.\n");
        }
    }
}

static int run_tinypy(const char *script)
{
    const char *runtime = getenv("GIROTRON_TINYPY");
    struct stat status;
    pid_t child;
    pid_t waited;
    int child_status;

    if (*script == '\0' || has_control_characters(script)) {
        fprintf(stderr, "Uso: run <arquivo.py>\n");
        return -1;
    }
    if (stat(script, &status) != 0) {
        fprintf(stderr, "não foi possível acessar %s: %s\n", script,
                strerror(errno));
        return -1;
    }
    if (!S_ISREG(status.st_mode)) {
        fprintf(stderr, "o script não é um arquivo regular: %s\n", script);
        return -1;
    }

    child = fork();
    if (child < 0) {
        fprintf(stderr, "não foi possível iniciar o TinyPy: %s\n",
                strerror(errno));
        return -1;
    }
    if (child == 0) {
        if (runtime != NULL && *runtime != '\0') {
            if (strchr(runtime, '/') != NULL) {
                execl(runtime, runtime, script, (char *)NULL);
            } else {
                execlp(runtime, runtime, script, (char *)NULL);
            }
        } else {
            execlp("tinypy", "tinypy", script, (char *)NULL);
        }
        fprintf(stderr, "não foi possível executar TinyPy: %s\n",
                strerror(errno));
        _exit(127);
    }

    do {
        waited = waitpid(child, &child_status, 0);
    } while (waited < 0 && errno == EINTR);
    if (waited < 0) {
        fprintf(stderr, "erro aguardando o TinyPy: %s\n", strerror(errno));
        return -1;
    }
    if (WIFEXITED(child_status)) {
        int exit_code = WEXITSTATUS(child_status);
        if (exit_code != 0) {
            fprintf(stderr, "TinyPy terminou com código %d.\n", exit_code);
            return -1;
        }
        return 0;
    }
    if (WIFSIGNALED(child_status)) {
        fprintf(stderr, "TinyPy foi interrompido pelo sinal %d.\n",
                WTERMSIG(child_status));
        return -1;
    }
    fprintf(stderr, "TinyPy terminou sem um estado de saída normal.\n");
    return -1;
}

static int set_paths(const char *root)
{
    if (snprintf(data_root, sizeof(data_root), "%s", root) >=
        (int)sizeof(data_root)) {
        fprintf(stderr, "caminho da base de dados longo demais\n");
        return -1;
    }
    if (path_join(documents_root, sizeof(documents_root), data_root,
                  "documentos") != 0 ||
        path_join(index_path, sizeof(index_path), data_root,
                  ".girotron-index-v1.tsv") != 0) {
        return -1;
    }
    if (make_directory(data_root) != 0 ||
        make_directory(documents_root) != 0) {
        return -1;
    }
    return 0;
}

int main(int argc, char **argv)
{
    char input[GIROTRON_MAX_INPUT];
    const char *root = argc > 1 ? argv[1] : "./girotron-data";
    int vga_ui = argc == 2 && strcmp(argv[1], "--vga-ui") == 0;
    if (argc == 2 && strcmp(argv[1], "--desktop") == 0) {
        return girotron_desktop();
    }
    if (vga_ui) {
        root = "/girotron-data";
    }
    if (argc > 2) {
        fprintf(stderr,
                "uso: %s [pasta-de-dados] | --desktop | --vga-ui\n",
                argv[0]);
        return 2;
    }
    if (vga_ui) {
        printf("GiroTron VGA: preparando pasta de dados.\n");
        fflush(stdout);
    }
    if (set_paths(root) != 0) {
        return 1;
    }
    if (vga_ui) {
        printf("GiroTron VGA: pastas prontas; carregando indice.\n");
        fflush(stdout);
    }
    if (load_index() != 0) {
        free(documents);
        return 1;
    }
    if (vga_ui) {
        printf("GiroTron VGA: indice carregado; indexando documentos.\n");
        fflush(stdout);
    }
    printf("GiroTron | protótipo de memória HDC\n");
    if (refresh_index() != 0) {
        free(documents);
        return 1;
    }
    if (vga_ui) {
        int result = run_vga_ui();
        free(documents);
        return result;
    }
    printf("Digite `help` para ver os comandos.\n");
    for (;;) {
        char *command;
        size_t length;
        printf("girotron> ");
        fflush(stdout);
        if (fgets(input, sizeof(input), stdin) == NULL) {
            if (ferror(stdin)) {
                fprintf(stderr, "erro ao ler o comando\n");
                free(documents);
                return 1;
            }
            break;
        }
        length = strlen(input);
        while (length > 0 &&
               (input[length - 1] == '\n' || input[length - 1] == '\r')) {
            input[--length] = '\0';
        }
        command = input;
        while (*command != '\0' && isspace((unsigned char)*command)) {
            command++;
        }
        if (strcmp(command, "exit") == 0 || strcmp(command, "sair") == 0 ||
            strcmp(command, "quit") == 0) {
            break;
        } else if (strcmp(command, "help") == 0) {
            print_help();
        } else if (strcmp(command, "status") == 0) {
            print_status();
#ifdef GIROTRON_MINIX_IPC
        } else if (strcmp(command, "memstatus") == 0) {
            print_memory_status();
        } else if (strncmp(command, "learn ", 6) == 0) {
            learn_memory(command + 6);
        } else if (strncmp(command, "recall ", 7) == 0) {
            recall_memory(command + 7);
        } else if (strcmp(command, "learn") == 0) {
            printf("Uso: learn <texto>\n");
        } else if (strcmp(command, "recall") == 0) {
            printf("Uso: recall <texto>\n");
#endif
        } else if (strcmp(command, "list") == 0) {
            list_documents();
        } else if (strcmp(command, "scan") == 0) {
            if (refresh_index() != 0) {
                fprintf(stderr, "a indexação não foi concluída\n");
            }
        } else if (strncmp(command, "run ", 4) == 0) {
            if (run_tinypy(command + 4) != 0) {
                fprintf(stderr, "não foi possível concluir o script.\n");
            }
        } else if (strncmp(command, "search ", 7) == 0) {
            search_documents(command + 7);
        } else if (strcmp(command, "search") == 0) {
            printf("Uso: search <texto>\n");
        } else if (strcmp(command, "run") == 0) {
            printf("Uso: run <arquivo.py>\n");
        } else if (*command == '\0') {
            continue;
        } else {
            printf("Comando desconhecido. Digite `help`.\n");
        }
    }
    free(documents);
    return 0;
}
