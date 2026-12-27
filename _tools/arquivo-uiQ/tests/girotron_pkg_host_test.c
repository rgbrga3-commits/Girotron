/* Teste host do gestor de pacotes do GiroTron (Linux/WSL).
 *
 * Uso: pkg_test <url-base> <prefixo> <conf>
 *
 * Exercita o ciclo completo contra um repositorio local: update (descarregar o
 * indice), list, install (descarregar + gzip + tar), verificar os ficheiros
 * instalados e remove (apagar o que entrou). O prefixo e a conf vao por
 * variaveis de ambiente para nao tocar em /usr/pkg nem em /etc do host.
 */
#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "girotron_pkg.h"

static int failures;

static void check(int condition, const char *what)
{
    printf("%s %s\n", condition ? "ok   " : "FALHA", what);
    if (!condition)
        failures++;
}

static int run(int count, const char *first, const char *second)
{
    char *arguments[3];

    arguments[0] = (char *)"pkgin";
    arguments[1] = (char *)first;
    arguments[2] = (char *)second;
    return gpkgin_main(count, arguments, stdout);
}

int main(int argc, char **argv)
{
    char path[600];

    if (argc != 4) {
        fprintf(stderr, "uso: %s <url-base> <prefixo> <conf>\n", argv[0]);
        return 2;
    }
    setenv("GIROTRON_PKGIN_PREFIX", argv[2], 1);
    setenv("GIROTRON_PKGIN_CONF", argv[3], 1);

    printf("== pkgin update ==\n");
    check(run(2, "update", NULL) == 0, "update descarrega o indice");

    printf("== pkgin list ==\n");
    check(run(2, "list", NULL) == 0, "list le o indice");

    printf("== pkgin install ola ==\n");
    check(run(3, "install", "ola") == 0, "install descarrega e extrai");

    snprintf(path, sizeof(path), "%s/bin/ola", argv[2]);
    check(access(path, F_OK) == 0, "ficheiro bin/ola instalado");
    snprintf(path, sizeof(path), "%s/share/ola/dados.txt", argv[2]);
    check(access(path, F_OK) == 0, "ficheiro share/ola/dados.txt instalado");
    snprintf(path, sizeof(path), "%s/bin", argv[2]);
    check(access(path, X_OK) == 0, "pasta bin criada");

    printf("== pkgin installed ==\n");
    check(run(2, "installed", NULL) == 0, "installed lista o pacote");

    printf("== pkgin remove ola ==\n");
    check(run(3, "remove", "ola") == 0, "remove apaga o que o pacote pos");
    snprintf(path, sizeof(path), "%s/bin/ola", argv[2]);
    check(access(path, F_OK) != 0, "bin/ola desapareceu");
    snprintf(path, sizeof(path), "%s/share/ola/dados.txt", argv[2]);
    check(access(path, F_OK) != 0, "share/ola/dados.txt desapareceu");
    snprintf(path, sizeof(path), "%s/pkgin/instalados/ola", argv[2]);
    check(access(path, F_OK) != 0, "registo do pacote apagado");

    printf("%s: %d falhas\n",
        failures == 0 ? "PKG_TESTES_OK" : "PKG_TESTES_FALHARAM", failures);
    return failures == 0 ? 0 : 1;
}