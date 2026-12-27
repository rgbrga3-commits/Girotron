/*
 * Sonda de escrita NTFS (fase 6): forca de proposito os cenarios que o teste
 * principal evita para que a suite fique verde - ficheiro com mais de uma
 * corrida (runlist com deslocamento negativo), escrita bloco a bloco como o
 * Eolita faz ao colar, e pastas com nomes suficientes para dividir o indice.
 *
 * Uso: ntfs_write_probe <imagem> <cenario>
 *   runs      2 corridas num ficheiro (grande.bin + b.bin pelo meio)
 *   manyruns  escreve lote.bin em blocos de 4096 bytes (32 blocos)
 *   bigdir    cria nomes ate o indice sair da folha unica
 *   reserve   escreve, apaga e volta a escrever o mesmo nome 8 vezes
 *
 * Devolve 0 quando o cenario correu o que devia; imprime sempre os passos.
 */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "girotron_ntfs.h"

#define BLOCK 4096
#define BIG_BLOCKS 16
#define SCENARIO_BLOCKS 32

static unsigned char block[BLOCK];
static unsigned char big[BIG_BLOCKS * BLOCK];

/* Padrao de bytes por deslocamento absoluto: permite comparar sem confundir
 * buffers de tamanhos diferentes. */
static unsigned char pattern(unsigned long long offset)
{
    return (unsigned char)(((offset * 7) + 1) & 0xffu);
}

static void fill(unsigned char *out, size_t length, unsigned long long base)
{
    size_t index;

    for (index = 0; index < length; index++)
        out[index] = pattern(base + index);
}

static const char *error_name(int value)
{
    static char text[32];

    if (value >= 0) {
        snprintf(text, sizeof(text), "%d", value);
        return text;
    }
    snprintf(text, sizeof(text), "%d (%s)", value, strerror(-value));
    return text;
}

/* Le "name" de volta e confirma o que foi escrito. Devolve 1 se igual. */
static int verify(const char *image, const char *name, uint32_t offset,
    uint32_t length)
{
    gntfs_t fs;
    gntfs_dirent_t entry;
    static unsigned char out[BLOCK];
    int fd;
    int equal = 0;
    int r;

    fd = open(image, O_RDONLY);
    if (fd < 0)
        return 0;
    r = gntfs_mount(&fs, fd, 0);
    if (r < 0) {
        close(fd);
        return 0;
    }
    if (gntfs_dir_find(&fs, GNTFS_ROOT_RECORD, name, &entry) == 1) {
        uint32_t done = 0;

        while (done < length) {
            uint32_t take = length - done;
            uint32_t index;

            if (take > sizeof(out))
                take = sizeof(out);
            r = gntfs_read(&fs, &entry, offset + done, out, take);
            if (r != (int)take)
                break;
            for (index = 0; index < take; index++) {
                if (out[index] != pattern(offset + done + index))
                    break;
            }
            if (index != take)
                break;
            done += take;
        }
        if (done == length)
            equal = 1;
    }
    gntfs_unmount(&fs);
    close(fd);
    return equal;
}

static int scenario_mkdir(const char *image)
{
    gntfs_t fs;
    gntfs_dirent_t directory;
    int fd;
    int r;

    fd = open(image, O_RDWR);
    if (fd < 0)
        return -errno;
    r = gntfs_mount_rw(&fs, fd, 0);
    if (r < 0) {
        close(fd);
        return r;
    }
    r = gntfs_create_dir(&fs, GNTFS_ROOT_RECORD, "Nova Pasta", &directory);
    printf("    criar pasta \"Nova Pasta\" = %s (registo %llu)\n",
        error_name(r), (unsigned long long)directory.mft_ref);
    if (r == 0) {
        int dentro = gntfs_write_file(&fs, directory.mft_ref, "dentro.txt", 0,
            block, 64, 1, NULL);

        printf("    criar ficheiro dentro = %s\n", error_name(dentro));
        if (r == 0)
            r = dentro;
    }
    gntfs_unmount(&fs);
    close(fd);
    return r;
}

static int scenario_runs(const char *image)
{
    gntfs_t fs;
    int fd;
    int r;

    fd = open(image, O_RDWR);
    if (fd < 0)
        return -errno;
    r = gntfs_mount_rw(&fs, fd, 0);
    if (r < 0) {
        close(fd);
        return r;
    }
    printf("    geometria: cluster=%u registo=%u\n", fs.cluster_bytes,
        fs.record_bytes);
    r = gntfs_write_file(&fs, GNTFS_ROOT_RECORD, "grande.bin", 0, big,
        BIG_BLOCKS * BLOCK, 1, NULL);
    printf("    criar grande.bin (%d clusters) = %s\n", BIG_BLOCKS,
        error_name(r));
    if (r < 0)
        goto out;
    r = gntfs_write_file(&fs, GNTFS_ROOT_RECORD, "b.bin", 0, block, BLOCK, 1,
        NULL);
    printf("    criar b.bin (1 cluster) = %s\n", error_name(r));
    if (r < 0)
        goto out;
    r = gntfs_write_file(&fs, GNTFS_ROOT_RECORD, "grande.bin", BIG_BLOCKS * BLOCK,
        block, BLOCK, 0, NULL);
    printf("    crescer grande.bin para %d clusters = %s\n", BIG_BLOCKS + 1,
        error_name(r));
out:
    gntfs_unmount(&fs);
    close(fd);
    return r;
}

static int scenario_restart(const char *image)
{
    gntfs_t fs;
    int fd;
    int r;

    /* Primeira sessao: o ficheiro fica com as corridas do inicio do volume. */
    fd = open(image, O_RDWR);
    if (fd < 0)
        return -errno;
    r = gntfs_mount_rw(&fs, fd, 0);
    if (r < 0) {
        close(fd);
        return r;
    }
    r = gntfs_write_file(&fs, GNTFS_ROOT_RECORD, "alto.bin", 0, big,
        BIG_BLOCKS * BLOCK, 1, NULL);
    printf("    criar alto.bin (%d clusters) = %s\n", BIG_BLOCKS,
        error_name(r));
    if (r >= 0) {
        r = gntfs_write_file(&fs, GNTFS_ROOT_RECORD, "b.bin", 0, block, BLOCK,
            1, NULL);
        printf("    criar b.bin (1 cluster) = %s\n", error_name(r));
    }
    gntfs_unmount(&fs);
    close(fd);
    if (r < 0)
        return r;

    /*
     * Segunda sessao: a dica de alocacao volta a zero, pelo que a corrida nova
     * fica num LCN mais baixo do que a ultima do ficheiro. O deslocamento do
     * runlist tem de sair negativo (complemento para dois).
     */
    fd = open(image, O_RDWR);
    if (fd < 0)
        return -errno;
    r = gntfs_mount_rw(&fs, fd, 0);
    if (r < 0) {
        close(fd);
        return r;
    }
    r = gntfs_write_file(&fs, GNTFS_ROOT_RECORD, "alto.bin",
        BIG_BLOCKS * BLOCK, block, BLOCK, 0, NULL);
    printf("    crescer alto.bin noutra sessao = %s\n", error_name(r));
    gntfs_unmount(&fs);
    close(fd);
    return r;
}

static int scenario_manyruns(const char *image)
{
    gntfs_t fs;
    int fd;
    int r;
    int index;

    fd = open(image, O_RDWR);
    if (fd < 0)
        return -errno;
    r = gntfs_mount_rw(&fs, fd, 0);
    if (r < 0) {
        close(fd);
        return r;
    }
    for (index = 0; index < SCENARIO_BLOCKS; index++) {
        fill(block, BLOCK, (unsigned long long)index * BLOCK);
        r = gntfs_write_file(&fs, GNTFS_ROOT_RECORD, "lote.bin",
            (uint64_t)index * BLOCK, block, BLOCK, index == 0, NULL);
        printf("    bloco %2d em %6u = %s\n", index, index * BLOCK,
            error_name(r));
        if (r < 0)
            break;
    }
    gntfs_unmount(&fs);
    close(fd);
    return r;
}

static int scenario_bigdir(const char *image)
{
    gntfs_t fs;
    char name[GNTFS_NAME_MAX];
    int fd;
    int r = 0;
    int index;

    fd = open(image, O_RDWR);
    if (fd < 0)
        return -errno;
    r = gntfs_mount_rw(&fs, fd, 0);
    if (r < 0) {
        close(fd);
        return r;
    }
    for (index = 1; index <= 40; index++) {
        snprintf(name, sizeof(name),
            "relatorio-do-girotron-com-nome-comprido-%02d.txt", index);
        r = gntfs_write_file(&fs, GNTFS_ROOT_RECORD, name, 0, block, 64, 1,
            NULL);
        printf("    criar %s = %s\n", name, error_name(r));
        if (r < 0)
            break;
    }
    gntfs_unmount(&fs);
    close(fd);
    return r;
}

static int scenario_reserve(const char *image)
{
    gntfs_t fs;
    int fd;
    int r = 0;
    int index;

    fd = open(image, O_RDWR);
    if (fd < 0)
        return -errno;
    r = gntfs_mount_rw(&fs, fd, 0);
    if (r < 0) {
        close(fd);
        return r;
    }
    for (index = 0; index < 8; index++) {
        r = gntfs_write_file(&fs, GNTFS_ROOT_RECORD, "ciclo.bin", 0, big,
            4 * BLOCK, 1, NULL);
        printf("    volta %d: escrever ciclo.bin = %s\n", index,
            error_name(r));
        if (r < 0)
            break;
        r = gntfs_delete_file(&fs, GNTFS_ROOT_RECORD, "ciclo.bin");
        printf("             apagar ciclo.bin   = %s\n", error_name(r));
        if (r < 0)
            break;
    }
    gntfs_unmount(&fs);
    close(fd);
    return r;
}

int main(int argc, char **argv)
{
    const char *image;
    const char *scenario;
    int r;

    if (argc < 3) {
        fprintf(stderr, "uso: %s <imagem> <cenario>\n", argv[0]);
        return 2;
    }
    image = argv[1];
    scenario = argv[2];
    fill(block, sizeof(block), 0);
    fill(big, sizeof(big), 0);

    if (strcmp(scenario, "runs") == 0)
        r = scenario_runs(image);
    else if (strcmp(scenario, "manyruns") == 0)
        r = scenario_manyruns(image);
    else if (strcmp(scenario, "restart") == 0)
        r = scenario_restart(image);
    else if (strcmp(scenario, "bigdir") == 0)
        r = scenario_bigdir(image);
    else if (strcmp(scenario, "mkdir") == 0)
        r = scenario_mkdir(image);
    else if (strcmp(scenario, "reserve") == 0)
        r = scenario_reserve(image);
    else {
        fprintf(stderr, "cenario desconhecido: %s\n", scenario);
        return 2;
    }
    printf("    resultado final = %s\n", error_name(r));

    if (strcmp(scenario, "runs") == 0 || strcmp(scenario, "restart") == 0) {
        const char *nome = strcmp(scenario, "runs") == 0 ? "grande.bin" :
            "alto.bin";

        printf("    %s bloco 0 legivel    = %d\n", nome,
            verify(image, nome, 0, BLOCK));
        printf("    %s bloco novo legivel = %d\n", nome,
            verify(image, nome, BIG_BLOCKS * BLOCK, BLOCK));
    }
    if (strcmp(scenario, "manyruns") == 0)
        printf("    lote.bin ultimo bloco legivel = %d\n",
            verify(image, "lote.bin", (SCENARIO_BLOCKS - 1) * BLOCK, BLOCK));
    return r < 0 ? 1 : 0;
}
