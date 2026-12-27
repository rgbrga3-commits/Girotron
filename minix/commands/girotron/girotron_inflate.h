/*
 * Descompressao gzip/DEFLATE para o GiroTron (RFC 1951 e RFC 1952).
 *
 * Existe por uma razao pratica: a imagem nao tem gzip/bzip2/xz. Sem isto nao se
 * desempacota um pacote .tgz descarregado da rede. O codigo e de proposito
 * pequeno e sem dependencias para poder ser testado no host (Linux/WSL) com os
 * ficheiros reais do gzip.
 */
#ifndef GIROTRON_INFLATE_H
#define GIROTRON_INFLATE_H

#include <stddef.h>

/* Buffer que cresce sozinho: a descompressao nao sabe o tamanho de antemao. */
typedef struct {
    unsigned char *data;
    size_t length;
    size_t capacity;
} gbuf_t;

void gbuf_init(gbuf_t *buffer);
void gbuf_free(gbuf_t *buffer);
int gbuf_reserve(gbuf_t *buffer, size_t extra);
int gbuf_append(gbuf_t *buffer, const void *bytes, size_t length);

/* Descomprime um ficheiro gzip inteiro (cabecalho + DEFLATE + CRC32/ISIZE).
 * Devolve 0 em sucesso e -EINVAL/-EIO em erro, com `*error` a explicar. */
int ginflate_gzip(const unsigned char *input, size_t input_length,
    gbuf_t *output, const char **error);

/* So o DEFLATE, sem cabecalho (para reutilizar noutros formatos). */
int ginflate_raw(const unsigned char *input, size_t input_length,
    gbuf_t *output, const char **error);

/* CRC32 da RFC 1952 (polinomio 0xEDB88320). */
unsigned int gcrc32(const unsigned char *bytes, size_t length);

#endif /* GIROTRON_INFLATE_H */