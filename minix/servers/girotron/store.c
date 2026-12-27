#define _XOPEN_SOURCE 700
#define _POSIX_C_SOURCE 200809L

#include <minix/girotron_hdc.h>

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define HDC_BITS (GIROTRON_HDC_VECTOR_WORDS * 32)
#define JOURNAL_LINE_CAPACITY (GIROTRON_HDC_MAX_TEXT * 2 + 32)
#define RECALL_MIN_SIMILARITY 60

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

static int normalize_text(const char *input, size_t length,
                          char output[GIROTRON_HDC_MAX_TEXT + 1])
{
    size_t i;
    size_t written = 0;
    int pending_space = 0;

    if (input == NULL || length == 0 || length > GIROTRON_HDC_MAX_TEXT) {
        return EINVAL;
    }
    for (i = 0; i < length; i++) {
        unsigned char byte = (unsigned char)input[i];
        if (byte == '\0' || (byte < 32 && !isspace(byte)) || byte == 127) {
            return EINVAL;
        }
        if (isspace(byte)) {
            if (written > 0) {
                pending_space = 1;
            }
            continue;
        }
        if (pending_space) {
            if (written == GIROTRON_HDC_MAX_TEXT) {
                return EMSGSIZE;
            }
            output[written++] = ' ';
            pending_space = 0;
        }
        if (written == GIROTRON_HDC_MAX_TEXT) {
            return EMSGSIZE;
        }
        output[written++] = (char)byte;
    }
    if (written == 0) {
        return EINVAL;
    }
    output[written] = '\0';
    return 0;
}

static void add_token(long sums[HDC_BITS], char *token, size_t *token_length,
                      size_t *token_count)
{
    uint32_t state;
    size_t word;
    size_t bit;

    if (*token_length < 2) {
        *token_length = 0;
        return;
    }
    token[*token_length] = '\0';
    if (!is_stop_word(token)) {
        state = hash_token(token);
        if (state == 0) {
            state = UINT32_C(0x9e3779b9);
        }
        for (word = 0; word < GIROTRON_HDC_VECTOR_WORDS; word++) {
            uint32_t random_bits = next_random(&state);
            for (bit = 0; bit < 32; bit++) {
                sums[word * 32 + bit] +=
                    (random_bits & (UINT32_C(1) << bit)) ? 1 : -1;
            }
        }
        (*token_count)++;
    }
    *token_length = 0;
}

static int encode_text(const char *text,
                       uint32_t output[GIROTRON_HDC_VECTOR_WORDS])
{
    long sums[HDC_BITS] = { 0 };
    char token[GIROTRON_HDC_MAX_TEXT + 1];
    size_t token_length = 0;
    size_t token_count = 0;
    size_t i;

    for (i = 0; text[i] != '\0'; i++) {
        unsigned char byte = (unsigned char)text[i];
        if (isalnum(byte) || byte >= 128) {
            if (token_length + 1 < sizeof(token)) {
                token[token_length++] =
                    byte < 128 ? (char)tolower(byte) : (char)byte;
            }
        } else {
            add_token(sums, token, &token_length, &token_count);
        }
    }
    add_token(sums, token, &token_length, &token_count);
    if (token_count == 0) {
        return EINVAL;
    }
    for (i = 0; i < GIROTRON_HDC_VECTOR_WORDS; i++) {
        output[i] = 0;
    }
    for (i = 0; i < HDC_BITS; i++) {
        if (sums[i] >= 0) {
            output[i / 32] |= UINT32_C(1) << (i % 32);
        }
    }
    return 0;
}

static uint32_t text_checksum(const char *text, size_t length)
{
    size_t i;
    uint32_t hash = UINT32_C(2166136261);
    for (i = 0; i < length; i++) {
        hash ^= (unsigned char)text[i];
        hash *= UINT32_C(16777619);
    }
    return hash;
}

static int hex_value(char byte)
{
    if (byte >= '0' && byte <= '9') {
        return byte - '0';
    }
    if (byte >= 'a' && byte <= 'f') {
        return byte - 'a' + 10;
    }
    if (byte >= 'A' && byte <= 'F') {
        return byte - 'A' + 10;
    }
    return -1;
}

static int load_record(girotron_hdc_store_t *store, char *line)
{
    char *first_colon = strchr(line, ':');
    char *second_colon;
    char *end;
    unsigned long length;
    unsigned long checksum;
    size_t i;
    char text[GIROTRON_HDC_MAX_TEXT + 1];
    uint32_t vector[GIROTRON_HDC_VECTOR_WORDS];
    int result;

    if (first_colon == NULL || first_colon == line ||
        (size_t)(first_colon - line) > 3) {
        return EINVAL;
    }
    for (i = 0; i < (size_t)(first_colon - line); i++) {
        if (line[i] < '0' || line[i] > '9') {
            return EINVAL;
        }
    }
    errno = 0;
    length = strtoul(line, &end, 10);
    if (errno != 0 || end != first_colon || length == 0 ||
        length > GIROTRON_HDC_MAX_TEXT) {
        return EINVAL;
    }
    second_colon = first_colon + 1;
    if (strlen(second_colon) < 10 || second_colon[8] != ':') {
        return EINVAL;
    }
    for (i = 0; i < 8; i++) {
        if (hex_value(second_colon[i]) < 0) {
            return EINVAL;
        }
    }
    errno = 0;
    checksum = strtoul(second_colon, &end, 16);
    if (errno != 0 || end != second_colon + 8) {
        return EINVAL;
    }
    second_colon = end + 1;
    if (strlen(second_colon) != length * 2 + 1 ||
        second_colon[length * 2] != '\n') {
        return EINVAL;
    }
    for (i = 0; i < length; i++) {
        int high = hex_value(second_colon[i * 2]);
        int low = hex_value(second_colon[i * 2 + 1]);
        if (high < 0 || low < 0) {
            return EINVAL;
        }
        text[i] = (char)((high << 4) | low);
    }
    text[length] = '\0';
    if (strchr(text, '\0') != text + length ||
        text_checksum(text, length) != (uint32_t)checksum) {
        return EINVAL;
    }
    result = encode_text(text, vector);
    if (result != 0) {
        return EINVAL;
    }
    if (store->count == GIROTRON_HDC_MAX_RECORDS) {
        return ENOSPC;
    }
    memcpy(store->records[store->count].text, text, length + 1);
    memcpy(store->records[store->count].vector, vector, sizeof(vector));
    store->count++;
    return 0;
}

static int load_journal(girotron_hdc_store_t *store)
{
    FILE *file;
    char line[JOURNAL_LINE_CAPACITY];
    int result = 0;

    file = fopen(store->journal_path, "r+");
    if (file == NULL) {
        return errno == ENOENT ? 0 : errno;
    }
    if (fchmod(fileno(file), S_IRUSR | S_IWUSR) != 0) {
        result = errno != 0 ? errno : EIO;
        fclose(file);
        return result;
    }
    for (;;) {
        long start = ftell(file);
        size_t length;
        if (start < 0) {
            result = errno != 0 ? errno : EIO;
            break;
        }
        if (fgets(line, sizeof(line), file) == NULL) {
            if (ferror(file)) {
                result = errno != 0 ? errno : EIO;
            }
            break;
        }
        length = strlen(line);
        if (length == 0 || line[length - 1] != '\n') {
            if (!feof(file)) {
                result = EINVAL;
            } else if (ftruncate(fileno(file), (off_t)start) != 0 ||
                       fsync(fileno(file)) != 0) {
                result = errno != 0 ? errno : EINVAL;
            }
            break;
        }
        result = load_record(store, line);
        if (result != 0) {
            break;
        }
    }
    if (fclose(file) != 0 && result == 0) {
        result = errno != 0 ? errno : EIO;
    }
    return result;
}

static int load_raw_record(void *context, const void *data, uint32_t length)
{
    girotron_hdc_store_t *store = context;
    char normalized[GIROTRON_HDC_MAX_TEXT + 1];
    uint32_t vector[GIROTRON_HDC_VECTOR_WORDS];
    int result;

    if (data == NULL || length == 0 || length > GIROTRON_HDC_MAX_TEXT ||
        memchr(data, '\0', length) != NULL) {
        return EINVAL;
    }
    result = normalize_text(data, length, normalized);
    if (result != 0 || strlen(normalized) != length ||
        memcmp(normalized, data, length) != 0) {
        return EINVAL;
    }
    result = encode_text(normalized, vector);
    if (result != 0) {
        return EINVAL;
    }
    if (store->count == GIROTRON_HDC_MAX_RECORDS) {
        return ENOSPC;
    }
    memcpy(store->records[store->count].text, normalized, length + 1);
    memcpy(store->records[store->count].vector, vector, sizeof(vector));
    store->count++;
    return 0;
}

static int emit_live_records(void *context, girotron_raw_emit emit,
                             void *emit_context)
{
    girotron_hdc_store_t *store = context;
    size_t i;

    for (i = 0; i < store->count; i++) {
        size_t length = strlen(store->records[i].text);
        int result = emit(emit_context, store->records[i].text,
                          (uint32_t)length);
        if (result != 0) {
            return result;
        }
    }
    return 0;
}

static int append_raw_record(girotron_hdc_store_t *store, const char *text,
                             size_t length)
{
    int result = girotron_raw_append(&store->raw, text, (uint32_t)length);

    if (result == ENOSPC) {
        result = girotron_raw_compact(&store->raw, emit_live_records, store);
        if (result == 0) {
            result = girotron_raw_append(&store->raw, text, (uint32_t)length);
        }
    }
    return result;
}

static int append_record(girotron_hdc_store_t *store, const char *text,
                         size_t length)
{
    FILE *file;
    size_t i;
    int result = 0;

    if (store->raw_enabled) {
        if (!store->raw_formatted) {
            return ENODEV;
        }
        return append_raw_record(store, text, length);
    }

    file = fopen(store->journal_path, "a");
    if (file == NULL) {
        return errno != 0 ? errno : EIO;
    }
    if (fchmod(fileno(file), S_IRUSR | S_IWUSR) != 0) {
        result = errno != 0 ? errno : EIO;
    }
    if (result == 0 &&
        fprintf(file, "%lu:%08lx:", (unsigned long)length,
                (unsigned long)text_checksum(text, length)) < 0) {
        result = errno != 0 ? errno : EIO;
    }
    for (i = 0; result == 0 && i < length; i++) {
        if (fprintf(file, "%02x", (unsigned char)text[i]) < 0) {
            result = errno != 0 ? errno : EIO;
        }
    }
    if (result == 0 && fputc('\n', file) == EOF) {
        result = errno != 0 ? errno : EIO;
    }
    if (result == 0 && fflush(file) != 0) {
        result = errno != 0 ? errno : EIO;
    }
    if (result == 0 && fsync(fileno(file)) != 0) {
        result = errno != 0 ? errno : EIO;
    }
    if (fclose(file) != 0 && result == 0) {
        result = errno != 0 ? errno : EIO;
    }
    return result;
}

int girotron_hdc_store_init(girotron_hdc_store_t *store,
                            const char *journal_path)
{
    int result;

    if (store == NULL || journal_path == NULL || journal_path[0] == '\0') {
        return EINVAL;
    }
    memset(store, 0, sizeof(*store));
    store->records = calloc(GIROTRON_HDC_MAX_RECORDS,
                            sizeof(store->records[0]));
    if (store->records == NULL) {
        return ENOMEM;
    }
    store->journal_path = journal_path;
    result = load_journal(store);
    if (result != 0) {
        girotron_hdc_store_destroy(store);
    }
    return result;
}

int girotron_hdc_store_init_raw(girotron_hdc_store_t *store,
                                const girotron_raw_dev_t *device)
{
    int result;

    if (store == NULL || device == NULL || device->read == NULL ||
        device->write == NULL) {
        return EINVAL;
    }
    memset(store, 0, sizeof(*store));
    store->records = calloc(GIROTRON_HDC_MAX_RECORDS,
                            sizeof(store->records[0]));
    if (store->records == NULL) {
        return ENOMEM;
    }
    store->raw_enabled = 1;
    result = girotron_raw_open(&store->raw, device);
    if (result == ENOENT) {
        return 0;
    }
    if (result == 0) {
        store->raw_formatted = 1;
        result = girotron_raw_replay(&store->raw, load_raw_record, store);
    }
    if (result != 0) {
        girotron_hdc_store_destroy(store);
    }
    return result;
}

int girotron_hdc_store_format_raw(girotron_hdc_store_t *store)
{
    int result;

    if (store == NULL || store->records == NULL || !store->raw_enabled) {
        return EINVAL;
    }
    result = girotron_raw_format(&store->raw, &store->raw.dev);
    if (result != 0) {
        store->journal_failed = 1;
        return result;
    }
    store->count = 0;
    store->raw_formatted = 1;
    store->journal_failed = 0;
    return 0;
}

void girotron_hdc_store_destroy(girotron_hdc_store_t *store)
{
    if (store != NULL) {
        free(store->records);
        memset(store, 0, sizeof(*store));
    }
}

int girotron_hdc_store_learn(girotron_hdc_store_t *store,
                             const char *text, size_t length)
{
    char normalized[GIROTRON_HDC_MAX_TEXT + 1];
    uint32_t vector[GIROTRON_HDC_VECTOR_WORDS];
    size_t normalized_length;
    int result;

    if (store == NULL || store->records == NULL) {
        return EINVAL;
    }
    if (store->journal_failed) {
        return EIO;
    }
    if (store->count == GIROTRON_HDC_MAX_RECORDS) {
        return ENOSPC;
    }
    result = normalize_text(text, length, normalized);
    if (result != 0) {
        return result;
    }
    result = encode_text(normalized, vector);
    if (result != 0) {
        return result;
    }
    normalized_length = strlen(normalized);
    result = append_record(store, normalized, normalized_length);
    if (result != 0) {
        store->journal_failed = 1;
        return result;
    }
    memcpy(store->records[store->count].text, normalized,
           normalized_length + 1);
    memcpy(store->records[store->count].vector, vector, sizeof(vector));
    store->count++;
    return 0;
}

int girotron_hdc_store_recall(girotron_hdc_store_t *store,
                              const char *query, size_t length,
                              char *output, size_t output_capacity,
                              int *similarity)
{
    char normalized[GIROTRON_HDC_MAX_TEXT + 1];
    uint32_t vector[GIROTRON_HDC_VECTOR_WORDS];
    size_t i;
    size_t best_index = 0;
    int best_similarity = -1;
    int result;

    if (store == NULL || store->records == NULL || output == NULL ||
        output_capacity == 0 || similarity == NULL) {
        return EINVAL;
    }
    if (store->count == 0) {
        return ENOENT;
    }
    result = normalize_text(query, length, normalized);
    if (result != 0) {
        return result;
    }
    result = encode_text(normalized, vector);
    if (result != 0) {
        return result;
    }
    for (i = 0; i < store->count; i++) {
        size_t word;
        unsigned int same_bits = 0;
        int score;
        for (word = 0; word < GIROTRON_HDC_VECTOR_WORDS; word++) {
            uint32_t bits = ~(vector[word] ^ store->records[i].vector[word]);
            while (bits != 0) {
                same_bits += bits & 1U;
                bits >>= 1;
            }
        }
        score = (int)(100U * same_bits / HDC_BITS);
        if (score > best_similarity) {
            best_similarity = score;
            best_index = i;
        }
    }
    if (best_similarity < RECALL_MIN_SIMILARITY) {
        return ENOENT;
    }
    if (strlen(store->records[best_index].text) + 1 > output_capacity) {
        return EMSGSIZE;
    }
    strcpy(output, store->records[best_index].text);
    *similarity = best_similarity;
    return 0;
}
