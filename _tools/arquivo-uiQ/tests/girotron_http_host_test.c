/* Teste host do cliente HTTP do GiroTron (Linux/WSL, contra um servidor local).
 *
 * Uso: http_test <url-base> <ficheiro-esperado>
 *
 * Exercita o que o cliente tem de saber tratar para descarregar pacotes:
 *   1. ficheiro normal (Content-Length);
 *   2. redireccionamento 302;
 *   3. Transfer-Encoding: chunked;
 *   4. 404 tem de falhar;
 *   5. https tem de ser recusado com um motivo que se entenda.
 */
#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "girotron_http.h"

static int failures;

static void check(int condition, const char *what)
{
    printf("%s %s\n", condition ? "ok   " : "FALHA", what);
    if (!condition)
        failures++;
}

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

static int same_as_expected(const char *path, const unsigned char *expected,
    size_t expected_length)
{
    FILE *file = fopen(path, "rb");
    unsigned char *data = NULL;
    long size = 0;
    int same;

    if (file == NULL)
        return 0;
    if (fseek(file, 0, SEEK_END) == 0 && (size = ftell(file)) >= 0 &&
            fseek(file, 0, SEEK_SET) == 0 && (size_t)size == expected_length) {
        data = (unsigned char *)malloc((size_t)size + 1);
        if (data != NULL &&
                fread(data, 1, (size_t)size, file) == (size_t)size)
            same = memcmp(data, expected, expected_length) == 0;
        else
            same = 0;
    } else {
        same = 0;
    }
    free(data);
    fclose(file);
    return same;
}

int main(int argc, char **argv)
{
    char url[512];
    char error[256];
    ghttp_result_t result;
    unsigned char *expected;
    size_t expected_length = 0;

    if (argc != 3) {
        fprintf(stderr, "uso: %s <url-base> <ficheiro-esperado>\n", argv[0]);
        return 2;
    }
    expected = read_file(argv[2], &expected_length);

    snprintf(url, sizeof(url), "%s/pacote.tgz", argv[1]);
    error[0] = '\0';
    check(ghttp_download(url, "baixado.tgz", &result, error, sizeof(error)) == 0,
        "descarregar um ficheiro normal");
    check(result.status == 200 && result.length == expected_length,
        "tamanho igual ao esperado (Content-Length)");
    check(same_as_expected("baixado.tgz", expected, expected_length),
        "conteudo identico ao original");

    snprintf(url, sizeof(url), "%s/redirect", argv[1]);
    check(ghttp_download(url, "redirect.tgz", &result, error, sizeof(error)) == 0,
        "seguir o redireccionamento 302");
    check(same_as_expected("redirect.tgz", expected, expected_length),
        "conteudo do redireccionamento identico");

    snprintf(url, sizeof(url), "%s/chunked", argv[1]);
    check(ghttp_download(url, "chunked.tgz", &result, error, sizeof(error)) == 0,
        "descodificar Transfer-Encoding: chunked");
    check(same_as_expected("chunked.tgz", expected, expected_length),
        "conteudo chunked identico");

    snprintf(url, sizeof(url), "%s/nao-existe", argv[1]);
    error[0] = '\0';
    check(ghttp_download(url, "falhado.tgz", &result, error, sizeof(error)) != 0,
        "404 tem de falhar");
    check(strstr(error, "404") != NULL, "o erro diz 404");
    check(access("falhado.tgz", F_OK) != 0,
        "o ficheiro meio descarregado foi removido");

    snprintf(url, sizeof(url), "https://exemplo.invalid/pacote.tgz");
    error[0] = '\0';
    check(ghttp_get(url, NULL, NULL, &result, error, sizeof(error)) != 0,
        "https tem de ser recusado");
    check(strstr(error, "TLS") != NULL,
        "a recusa do https explica que falta TLS");

    free(expected);
    printf("%s: %d falhas\n", failures == 0 ? "HTTP_TESTES_OK" : "HTTP_TESTES_FALHARAM",
        failures);
    return failures == 0 ? 0 : 1;
}