/* Teste host do extrator tar do GiroTron (Linux/WSL).
 *
 * Uso: tar_test <arquivo.tar.gz> <pasta-destino>
 * Descomprime, extrai e diz quantos ficheiros/pastas/links sairam. Quem compara
 * o conteudo e o script (diff -r contra a arvore de origem).
 */
#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "girotron_inflate.h"
#include "girotron_tar.h"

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
    gbuf_t tar;
    unsigned char *packed;
    size_t packed_length = 0;
    const char *error = "sem erro";
    char tar_error[256];
    int result;

    if (argc != 3) {
        fprintf(stderr, "uso: %s <arquivo.tar.gz> <destino>\n", argv[0]);
        return 2;
    }
    packed = read_file(argv[1], &packed_length);
    gbuf_init(&tar);
    result = ginflate_gzip(packed, packed_length, &tar, &error);
    free(packed);
    if (result != 0) {
        printf("FALHA descompressao (%d): %s\n", result, error);
        gbuf_free(&tar);
        return 1;
    }
    tar_error[0] = '\0';
    result = gtar_extract_to(tar.data, tar.length, argv[2], tar_error,
        sizeof(tar_error));
    printf("tar: %lu bytes descomprimidos, extracao devolveu %d%s%s\n",
        (unsigned long)tar.length, result, tar_error[0] != '\0' ? " - " : "",
        tar_error);
    gbuf_free(&tar);
    return result == 0 ? 0 : 1;
}