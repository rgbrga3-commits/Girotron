#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include "girotron_inflate.h"

#define GINFLATE_MAX_BITS 15
#define GINFLATE_SYMBOLS (288 + 30)

void gbuf_init(gbuf_t *buffer)
{
    if (buffer == NULL)
        return;
    buffer->data = NULL;
    buffer->length = 0;
    buffer->capacity = 0;
}

void gbuf_free(gbuf_t *buffer)
{
    if (buffer == NULL)
        return;
    free(buffer->data);
    gbuf_init(buffer);
}

int gbuf_reserve(gbuf_t *buffer, size_t extra)
{
    size_t need;
    size_t capacity;
    unsigned char *grown;

    if (buffer == NULL)
        return -EINVAL;
    if (extra > (size_t)-1 - buffer->length)
        return -ENOMEM;
    need = buffer->length + extra;
    if (need <= buffer->capacity)
        return 0;
    capacity = buffer->capacity != 0 ? buffer->capacity : 65536;
    while (capacity < need) {
        if (capacity > ((size_t)-1) / 2)
            return -ENOMEM;
        capacity *= 2;
    }
    grown = (unsigned char *)realloc(buffer->data, capacity);
    if (grown == NULL)
        return -ENOMEM;
    buffer->data = grown;
    buffer->capacity = capacity;
    return 0;
}

int gbuf_append(gbuf_t *buffer, const void *bytes, size_t length)
{
    if (length == 0)
        return 0;
    if (gbuf_reserve(buffer, length) != 0)
        return -ENOMEM;
    memcpy(buffer->data + buffer->length, bytes, length);
    buffer->length += length;
    return 0;
}

unsigned int gcrc32(const unsigned char *bytes, size_t length)
{
    static unsigned int table[256];
    static int ready;
    unsigned int crc = 0xFFFFFFFFu;
    size_t index;

    if (!ready) {
        unsigned int value;
        int bit;

        for (value = 0; value < 256; value++) {
            unsigned int current = value;

            for (bit = 0; bit < 8; bit++)
                current = (current & 1) != 0 ?
                    0xEDB88320u ^ (current >> 1) : current >> 1;
            table[value] = current;
        }
        ready = 1;
    }
    for (index = 0; index < length; index++)
        crc = table[(crc ^ bytes[index]) & 0xFFu] ^ (crc >> 8);
    return crc ^ 0xFFFFFFFFu;
}

/* ----------------------------- Leitor de bits ---------------------------- */

typedef struct {
    const unsigned char *input;
    size_t length;
    size_t position;
    unsigned int bits;
    int count;
    int overrun;
} gbits_t;

static unsigned int bits_take(gbits_t *bits, int count)
{
    unsigned int value;

    if (count == 0)
        return 0;
    while (bits->count < count) {
        if (bits->position >= bits->length) {
            bits->overrun = 1;
            return 0;
        }
        bits->bits |= (unsigned int)bits->input[bits->position++] << bits->count;
        bits->count += 8;
    }
    value = bits->bits & ((1u << count) - 1u);
    bits->bits >>= count;
    bits->count -= count;
    return value;
}

/* Descarta os bits ate ao byte seguinte. Os bytes que estavam no buffer voltam
 * a ficar disponiveis (so os bytes inteiros, nunca um byte a meio). */
static void bits_align(gbits_t *bits)
{
    bits->position -= (size_t)(bits->count / 8);
    bits->bits = 0;
    bits->count = 0;
}

/* --------------------------- Arvores de Huffman -------------------------- */

typedef struct {
    unsigned short count[GINFLATE_MAX_BITS + 1];
    unsigned short symbol[GINFLATE_SYMBOLS];
} gtree_t;

static int tree_build(gtree_t *tree, const unsigned char *lengths, int symbols)
{
    int counts[GINFLATE_MAX_BITS + 1];
    int offsets[GINFLATE_MAX_BITS + 1];
    int index;
    int bit;
    int left = 1;

    memset(tree, 0, sizeof(*tree));
    memset(counts, 0, sizeof(counts));
    for (index = 0; index < symbols; index++) {
        if (lengths[index] > GINFLATE_MAX_BITS)
            return -1;
        counts[lengths[index]]++;
    }
    if (counts[0] == symbols)
        return 0;               /* arvore vazia: valida num bloco dinamico */
    for (bit = 1; bit <= GINFLATE_MAX_BITS; bit++) {
        left <<= 1;
        left -= counts[bit];
        if (left < 0)
            return -1;          /* codigos incompletos */
    }
    offsets[1] = 0;
    for (bit = 1; bit < GINFLATE_MAX_BITS; bit++)
        offsets[bit + 1] = offsets[bit] + counts[bit];
    for (index = 0; index < symbols; index++) {
        if (lengths[index] != 0)
            tree->symbol[offsets[lengths[index]]++] = (unsigned short)index;
    }
    for (bit = 0; bit <= GINFLATE_MAX_BITS; bit++)
        tree->count[bit] = (unsigned short)counts[bit];
    return 0;
}

/* Decodifica um simbolo percorrendo a arvore canonica bit a bit. */
static int tree_decode(gbits_t *bits, const gtree_t *tree)
{
    int code = 0;
    int first = 0;
    int index = 0;
    int length;

    for (length = 1; length <= GINFLATE_MAX_BITS; length++) {
        int count;

        code |= (int)bits_take(bits, 1);
        if (bits->overrun)
            return -1;
        count = tree->count[length];
        if (code - first < count)
            return tree->symbol[index + (code - first)];
        index += count;
        first = (first + count) << 1;
        code <<= 1;
    }
    return -1;
}

/* --------------------------- Blocos DEFLATE ------------------------------ */

static const unsigned short length_base[29] = {
    3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51,
    59, 67, 83, 99, 115, 131, 163, 195, 227, 258
};

static const unsigned char length_extra[29] = {
    0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4,
    5, 5, 5, 5, 0
};

static const unsigned short distance_base[30] = {
    1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385,
    513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577
};

static const unsigned char distance_extra[30] = {
    0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10,
    10, 11, 11, 12, 12, 13, 13
};

static const unsigned char code_length_order[19] = {
    16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15
};

static int fixed_trees(gtree_t *literals, gtree_t *distances)
{
    unsigned char lengths[GINFLATE_SYMBOLS];
    int index;

    for (index = 0; index < 144; index++)
        lengths[index] = 8;
    for (; index < 256; index++)
        lengths[index] = 9;
    for (; index < 280; index++)
        lengths[index] = 7;
    for (; index < 288; index++)
        lengths[index] = 8;
    if (tree_build(literals, lengths, 288) != 0)
        return -1;
    for (index = 0; index < 30; index++)
        lengths[index] = 5;
    if (tree_build(distances, lengths, 30) != 0)
        return -1;
    return 0;
}

static int dynamic_trees(gbits_t *bits, gtree_t *literals, gtree_t *distances)
{
    unsigned char lengths[GINFLATE_SYMBOLS];
    unsigned char code_lengths[19];
    gtree_t code_tree;
    int literal_count;
    int distance_count;
    int code_count;
    int index;

    literal_count = (int)bits_take(bits, 5) + 257;
    distance_count = (int)bits_take(bits, 5) + 1;
    code_count = (int)bits_take(bits, 4) + 4;
    if (bits->overrun || literal_count > 286 || distance_count > 30)
        return -1;
    memset(code_lengths, 0, sizeof(code_lengths));
    for (index = 0; index < code_count; index++)
        code_lengths[code_length_order[index]] =
            (unsigned char)bits_take(bits, 3);
    if (bits->overrun)
        return -1;
    if (tree_build(&code_tree, code_lengths, 19) != 0)
        return -1;
    memset(lengths, 0, sizeof(lengths));
    index = 0;
    while (index < literal_count + distance_count) {
        int symbol = tree_decode(bits, &code_tree);
        int repeat = 0;
        int value = 0;

        if (symbol < 0 || bits->overrun)
            return -1;
        if (symbol < 16) {
            lengths[index++] = (unsigned char)symbol;
            continue;
        }
        if (symbol == 16) {
            if (index == 0)
                return -1;
            value = lengths[index - 1];
            repeat = 3 + (int)bits_take(bits, 2);
        } else if (symbol == 17) {
            repeat = 3 + (int)bits_take(bits, 3);
        } else {
            repeat = 11 + (int)bits_take(bits, 7);
        }
        if (bits->overrun || index + repeat > literal_count + distance_count)
            return -1;
        while (repeat-- > 0)
            lengths[index++] = (unsigned char)value;
    }
    if (lengths[256] == 0)
        return -1;              /* sem codigo de fim de bloco */
    if (tree_build(literals, lengths, literal_count) != 0)
        return -1;
    if (tree_build(distances, lengths + literal_count, distance_count) != 0)
        return -1;
    return 0;
}

static int stored_block(gbits_t *bits, gbuf_t *output, const char **error)
{
    unsigned int length;
    unsigned int inverse;

    bits_align(bits);
    if (bits->position + 4 > bits->length) {
        *error = "bloco stored truncado";
        return -EIO;
    }
    length = (unsigned int)bits->input[bits->position] |
        ((unsigned int)bits->input[bits->position + 1] << 8);
    inverse = (unsigned int)bits->input[bits->position + 2] |
        ((unsigned int)bits->input[bits->position + 3] << 8);
    bits->position += 4;
    if ((length ^ 0xFFFFu) != inverse) {
        *error = "bloco stored com LEN/NLEN incoerentes";
        return -EIO;
    }
    if (bits->position + length > bits->length) {
        *error = "bloco stored maior do que os dados";
        return -EIO;
    }
    if (gbuf_append(output, bits->input + bits->position, length) != 0) {
        *error = "sem memoria para o bloco stored";
        return -ENOMEM;
    }
    bits->position += length;
    return 0;
}

static int decode_block(gbits_t *bits, gbuf_t *output, const gtree_t *literals,
    const gtree_t *distances, const char **error)
{
    for (;;) {
        int symbol = tree_decode(bits, literals);

        if (symbol < 0 || bits->overrun) {
            *error = "simbolo invalido no bloco";
            return -EIO;
        }
        if (symbol < 256) {
            if (gbuf_reserve(output, 1) != 0) {
                *error = "sem memoria para o texto";
                return -ENOMEM;
            }
            output->data[output->length++] = (unsigned char)symbol;
            continue;
        }
        if (symbol == 256)
            return 0;
        {
            int index = symbol - 257;
            int length;
            int distance_symbol;
            int distance;

            if (index >= 29) {
                *error = "codigo de comprimento invalido";
                return -EIO;
            }
            length = (int)length_base[index] +
                (int)bits_take(bits, length_extra[index]);
            distance_symbol = tree_decode(bits, distances);
            if (distance_symbol < 0 || distance_symbol >= 30 ||
                bits->overrun) {
                *error = "codigo de distancia invalido";
                return -EIO;
            }
            distance = (int)distance_base[distance_symbol] +
                (int)bits_take(bits, distance_extra[distance_symbol]);
            if (bits->overrun || distance <= 0 ||
                (size_t)distance > output->length) {
                *error = "distancia fora da janela";
                return -EIO;
            }
            if (gbuf_reserve(output, (size_t)length) != 0) {
                *error = "sem memoria para a copia";
                return -ENOMEM;
            }
            while (length-- > 0) {
                output->data[output->length] =
                    output->data[output->length - (size_t)distance];
                output->length++;
            }
        }
    }
}

static int inflate_core(gbits_t *bits, gbuf_t *output, const char **error)
{
    int last;

    do {
        int type;

        last = (int)bits_take(bits, 1);
        type = (int)bits_take(bits, 2);
        if (bits->overrun) {
            *error = "dados DEFLATE truncados";
            return -EIO;
        }
        if (type == 0) {
            int result = stored_block(bits, output, error);

            if (result != 0)
                return result;
        } else if (type == 1 || type == 2) {
            gtree_t literals;
            gtree_t distances;

            if (type == 1) {
                if (fixed_trees(&literals, &distances) != 0) {
                    *error = "arvore fixa invalida";
                    return -EIO;
                }
            } else if (dynamic_trees(bits, &literals, &distances) != 0) {
                *error = "arvore dinamica invalida";
                return -EIO;
            }
            if (decode_block(bits, output, &literals, &distances, error) != 0)
                return -EIO;
        } else {
            *error = "tipo de bloco reservado";
            return -EIO;
        }
    } while (!last);
    return 0;
}

static unsigned int inflate_le32(const unsigned char *bytes)
{
    return (unsigned int)bytes[0] | ((unsigned int)bytes[1] << 8) |
        ((unsigned int)bytes[2] << 16) | ((unsigned int)bytes[3] << 24);
}

int ginflate_raw(const unsigned char *input, size_t input_length,
    gbuf_t *output, const char **error)
{
    gbits_t bits;

    if (input == NULL || output == NULL) {
        if (error != NULL)
            *error = "argumentos invalidos";
        return -EINVAL;
    }
    memset(&bits, 0, sizeof(bits));
    bits.input = input;
    bits.length = input_length;
    return inflate_core(&bits, output, error);
}

int ginflate_gzip(const unsigned char *input, size_t input_length,
    gbuf_t *output, const char **error)
{
    size_t offset = 10;
    unsigned int flags;
    int result;

    if (error != NULL)
        *error = "sem erro";
    if (input == NULL || output == NULL || input_length < 18) {
        if (error != NULL)
            *error = "ficheiro gzip demasiado curto";
        return -EINVAL;
    }
    if (input[0] != 0x1F || input[1] != 0x8B || input[2] != 8) {
        if (error != NULL)
            *error = "nao e um ficheiro gzip (metodo != deflate)";
        return -EINVAL;
    }
    flags = input[3];
    if ((flags & 0x04u) != 0) {                 /* FEXTRA */
        size_t extra;

        if (offset + 2 > input_length) {
            if (error != NULL)
                *error = "cabecalho gzip truncado (FEXTRA)";
            return -EINVAL;
        }
        extra = (size_t)input[offset] | ((size_t)input[offset + 1] << 8);
        offset += 2 + extra;
    }
    if ((flags & 0x08u) != 0) {                 /* FNAME */
        while (offset < input_length && input[offset] != 0)
            offset++;
        offset++;
    }
    if ((flags & 0x10u) != 0) {                 /* FCOMMENT */
        while (offset < input_length && input[offset] != 0)
            offset++;
        offset++;
    }
    if ((flags & 0x02u) != 0)                   /* FHCRC */
        offset += 2;
    if (offset + 8 > input_length) {
        if (error != NULL)
            *error = "cabecalho gzip sem dados";
        return -EINVAL;
    }
    result = ginflate_raw(input + offset, input_length - offset - 8, output,
        error);
    if (result != 0)
        return result;
    if (inflate_le32(input + input_length - 8) !=
            gcrc32(output->data, output->length) ||
        inflate_le32(input + input_length - 4) !=
            (unsigned int)(output->length & 0xFFFFFFFFu)) {
        if (error != NULL)
            *error = "CRC32/ISIZE do gzip nao batem com o conteudo";
        return -EIO;
    }
    return 0;
}