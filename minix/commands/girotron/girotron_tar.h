/*
 * Leitura e extracao de arquivos tar (formato ustar/GNU) para o GiroTron.
 *
 * A imagem nao tem tar. Um pacote .tgz e tar+gzip, por isso esta camada tem de
 * existir antes de qualquer gestor de pacotes. So le: nao cria arquivos.
 */
#ifndef GIROTRON_TAR_H
#define GIROTRON_TAR_H

#include <stddef.h>

#define GTAR_NAME_MAX 300
#define GTAR_LINK_MAX 120

typedef struct {
    char name[GTAR_NAME_MAX];   /* caminho limpo, sem prefixo ustar */
    char link[GTAR_LINK_MAX];   /* destino de symlink/hardlink */
    unsigned long long size;
    unsigned int mode;          /* permissoes (bits 07777) */
    char type;                  /* '0' ficheiro, '5' pasta, '2' symlink */
} gtar_entry_t;

/* Chamada por cada membro. `data` so e valido durante a chamada. Devolver
 * diferente de 0 interrompe a leitura. */
typedef int (*gtar_sink_fn)(void *context, const gtar_entry_t *entry,
    const unsigned char *data, size_t length);

/* Percorre o arquivo. Devolve 0, ou -EINVAL em arquivo invalido (com `error`). */
int gtar_walk(const unsigned char *data, size_t length, gtar_sink_fn sink,
    void *context, char *error, size_t error_capacity);

/* Extrai para `base` (cria pastas, ficheiros e symlinks). Recusa caminhos
 * absolutos e "..": um pacote nao escolhe onde escrever fora de `base`. */
int gtar_extract_to(const unsigned char *data, size_t length, const char *base,
    char *error, size_t error_capacity);

#endif /* GIROTRON_TAR_H */