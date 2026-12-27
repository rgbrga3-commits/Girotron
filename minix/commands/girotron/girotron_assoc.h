/*
 * girotron_assoc - associacoes ext -> programa (gestor de extensoes).
 *
 * Ficheiro de dados texto, uma linha por associacao:
 *   ext=programa + caminho de argumentos opcional
 * Ex.:  wav=/usr/bin/player
 *       txt=/usr/bin/girotron
 * Guardado na RAM (/var/run/girotron-assoc.txt) e sincronizado para o
 * PRIMEIRO volume FAT acessivel (/GIROTRON.EXT) nos dispositivos
 * candidatos, para sobreviver ao reboot quando houver disco FAT montavel.
 *
 * Sem I/O no ciclo de desenho: ler/escrever corre sempre num filho
 * (ver os chamadores no desktop).
 */
#ifndef GIROTRON_ASSOC_H
#define GIROTRON_ASSOC_H

#include <stddef.h>

#define ASSOC_PATH_RAM "/var/run/girotron-assoc.txt"
#define ASSOC_PATH_FAT "/GIROTRON.EXT"
#define ASSOC_MAX 128
#define ASSOC_EXT_MAX 32
#define ASSOC_PROG_MAX 160

typedef struct {
    char ext[ASSOC_EXT_MAX];
    char prog[ASSOC_PROG_MAX];
} assoc_entry_t;

/* Carrega o ficheiro dado (RAM ou FAT ja extraido para tmp). Devolve o
 * numero de associacoes (>=0) ou -1 se nao existir. */
int assoc_load_file(const char *path, assoc_entry_t *out, int max_entries);

/* Procura a extensao (sem ponto, minusculas). Devolve 1 e copia o programa
 * para out/out_size quando existe. */
int assoc_find(const assoc_entry_t *entries, int count, const char *ext,
               char *out, size_t out_size);

/* Extrai a extensao de um nome de ficheiro para out (minusculas, sem ponto).
 * Devolve 1 se existe extensao. */
int assoc_ext_of(const char *name, char *out, size_t out_size);

#endif /* GIROTRON_ASSOC_H */
