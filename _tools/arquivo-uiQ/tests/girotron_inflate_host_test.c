/* Teste host do descompressor gzip do GiroTron (Linux/WSL).
 *
 * Uso: inflate_test <ficheiro.gz> <ficheiro-original>
 * Sai 0 se o conteudo descomprimido for byte-a-byte igual ao original.
 */
#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "girotron_inflate.h"

static unsigned char *read_file(const char *path, size_t *length)
{
    FILE *file = fopen(path, "rb");
    unsigned char *data;
    long size;

    if (file == NULL) {
        perror(path);
        exit(2);
    }
    if (fseek(file, 0, SEEK_END) != 0 || (size = ftell(file)) < 0 ||
            fseek(file, 0, SEEK_SET) != 0) {
        perror(path);
        exit(2);
    }
    data = (unsigned char *)malloc((size_t)size + 1);
    if (data == NULL)
        exit(2);
    if (fread(data, 1, (size_t)size, file) != (size_t)size) {
        perror(path);
        exit(2);
    }
    fclose(file);
    *length = (size_t)size;
    return data;
}

int main(int argc, char **argv)
{
    gbuf_t output;
    unsigned char *packed;
    unsigned char *plain;
    size_t packed_length = 0;
    size_t plain_length = 0;
    const char *error = "sem erro";
    int result;

    if (argc != 3) {
        fprintf(stderr, "uso: %s <ficheiro.gz> <original>\n", argv[0]);
        return 2;
    }
    packed = read_file(argv[1], &packed_length);
    plain = read_file(argv[2], &plain_length);
    gbuf_init(&output);
    result = ginflate_gzip(packed, packed_length, &output, &error);
    if (result != 0) {
        printf("FALHA descompressao (%d): %s\n", result, error);
        free(packed);
        free(plain);
        gbuf_free(&output);
        return 1;
    }
    if (output.length != plain_length ||
            memcmp(output.data, plain, plain_length) != 0) {
        printf("FALHA conteudo difere (%lu bytes descomprimidos, %lu esperados)\n",
            (unsigned long)output.length, (unsigned long)plain_length);
        free(packed);
        free(plain);
        gbuf_free(&output);
        return 1;
    }
    printf("ok    %s: %lu bytes iguais ao original\n", argv[1],
        (unsigned long)output.length);
    free(packed);
    free(plain);
    gbuf_free(&output);
    return 0;
}