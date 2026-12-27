/*
 * Cliente HTTP/1.0 minimo para o GiroTron (GET sobre sockets POSIX).
 *
 * A imagem nao tem wget/ftp/curl. Sem isto nao se descarrega nada da rede, e
 * sem descarregar nao ha pkgin. Limites ditos por inteiro:
 *   - so http:// (o https:// precisa de TLS, que esta imagem nao tem);
 *   - GET simples, com redireccionamentos (maximo 5) e chunked;
 *   - nao usa variaveis de ambiente nem proxies.
 */
#ifndef GIROTRON_HTTP_H
#define GIROTRON_HTTP_H

#include <stddef.h>

typedef int (*ghttp_sink_fn)(void *context, const void *bytes, size_t length);

typedef struct {
    int status;                     /* 200, 404, 301... (0 = sem resposta) */
    unsigned long long length;      /* bytes entregues ao sink/ficheiro */
    char final_url[1024];           /* depois dos redireccionamentos */
} ghttp_result_t;

/* GET do URL. O corpo e entregue ao sink por pedacos. Devolve 0 so com 2xx. */
int ghttp_get(const char *url, ghttp_sink_fn sink, void *context,
    ghttp_result_t *result, char *error, size_t error_capacity);

/* GET do URL gravado num ficheiro (cria/trunca). Devolve 0 so com 2xx. */
int ghttp_download(const char *url, const char *path, ghttp_result_t *result,
    char *error, size_t error_capacity);

#endif /* GIROTRON_HTTP_H */