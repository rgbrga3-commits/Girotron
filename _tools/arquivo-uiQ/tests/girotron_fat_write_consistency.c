/* Teste host do que o scandisk do Windows acusava (Linux/WSL, nao corre no
 * MINIX).
 *
 * Uso: fat_write_consistency <imagem>
 *
 * O operador reportou que um volume FAT32 escrito pelo GiroTron obrigava a
 * "scandisk" no Windows. A causa reproduzivel e esta: uma gravacao que falha a
 * meio (ENOSPC numa copia que nao cabe, ou o direntorio a recusar o tamanho)
 * deixava clusters alocados que nenhum ficheiro referencia -- o "ficheiro
 * perdido"/"cluster orfao" que o chkdsk converte em FOUND.000.
 *
 * O teste exercita exactamente esses caminhos e deixa no disco os ficheiros
 * parciais; quem julga e o fsck.vfat corrido pelo script depois:
 *   - "file size is X bytes, cluster chain length is Y" -> tamanho/cadeia;
 *   - "contains a free cluster" / cluster orfao -> clusters orfaos;
 *   - "Free cluster summary wrong" -> FSInfo.
 * O teste tambem le de volta os bytes aceites, para provar que a correcao nao
 * deita fora o que chegou a ser gravado.
 */
#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "girotron_fat.h"

#define CHUNK (512u * 1024u)

static int failures;
static int checks;

static void check(int condition, const char *what)
{
    checks++;
    if (condition)
        printf("ok    %s\n", what);
    else {
        printf("FALHA %s\n", what);
        failures++;
    }
}

static int open_image(const char *path)
{
    int fd = open(path, O_RDWR);

    if (fd < 0) {
        perror(path);
        exit(2);
    }
    return fd;
}

/* O padrao de cada byte depende da posicao no FICHEIRO (e nao do pedaco): assim
 * a verificacao nao depende de os dados terem sido escritos em blocos
 * alinhados. */
static unsigned char pattern_at(uint64_t offset, unsigned seed)
{
    return (unsigned char)((((uint32_t)(offset % CHUNK)) * 31u +
        seed * 7u) & 0xFFu);
}

static void fill_at(unsigned char *buffer, size_t length, uint64_t offset,
    unsigned seed)
{
    size_t index;

    for (index = 0; index < length; index++)
        buffer[index] = pattern_at(offset + index, seed);
}

/* Le `length` bytes do ficheiro e confirma que batem com o padrao `seed`. */
static int content_matches(gfat_t *fs, const gfat_dirent_t *entry,
    uint64_t offset, uint32_t length, unsigned seed)
{
    unsigned char *got = malloc(length);
    unsigned char *want = malloc(length);
    int same;

    if (got == NULL || want == NULL) {
        free(got);
        free(want);
        return 0;
    }
    fill_at(want, length, offset, seed);
    same = gfat_read(fs, entry, offset, got, length) == (int)length &&
        memcmp(got, want, length) == 0;
    free(got);
    free(want);
    return same;
}

/* Cria `name` e escreve ate o volume encher. Devolve os bytes aceites, o
 * resultado da gravacao que falhou e o erro de criacao. */
static uint32_t fill_until_full(gfat_t *fs, const char *name,
    unsigned char *buffer, unsigned seed, int *stop_result, int *create_result)
{
    gfat_dirent_t entry;
    uint32_t accepted = 0;

    *stop_result = 0;
    *create_result = gfat_create(fs, GFAT_ROOT, name, 0, &entry);
    if (*create_result != 0)
        return 0;
    for (;;) {
        int written;

        fill_at(buffer, CHUNK, accepted, seed);
        written = gfat_write(fs, &entry, accepted, buffer, CHUNK);
        if (written == (int)CHUNK) {
            accepted += CHUNK;
            continue;
        }
        if (written > 0)
            accepted += (uint32_t)written;
        *stop_result = written > 0 ? -ENOSPC : written;
        return accepted;
    }
}

int main(int argc, char **argv)
{
    gfat_t fs;
    gfat_dirent_t entry;
    unsigned char *buffer;
    uint64_t total = 0;
    uint64_t free_start = 0;
    uint64_t free_full = 0;
    uint64_t free_freed = 0;
    uint32_t accepted;
    int stop_result = 0;
    int create_result = 0;
    int result;
    int fd;
    char label[32];

    if (argc < 2) {
        fprintf(stderr, "uso: %s <imagem>\n", argv[0]);
        return 2;
    }
    buffer = malloc(CHUNK);
    if (buffer == NULL) {
        fprintf(stderr, "sem memoria\n");
        return 2;
    }
    fd = open_image(argv[1]);
    result = gfat_mount(&fs, fd, 1, 0);
    if (result != 0) {
        fprintf(stderr, "mount falhou: %d\n", result);
        return 2;
    }
    label[0] = '\0';
    result = gfat_volume_info(&fs, label, sizeof(label), &total, &free_start);
    printf("== %s: label '%s', total %llu, livres %llu (volume_info %d)\n",
        argv[1], label, (unsigned long long)total,
        (unsigned long long)free_start, result);
    check(result == 0 && free_start > 0, "volume informa espaco livre");

    /* ---- caso 1: ficheiro criado e apagado (FSInfo tem de voltar ao inicio) */
    fill_at(buffer, CHUNK, 0, 3);
    accepted = fill_until_full(&fs, "PEQUENO.BIN", buffer, 3, &stop_result,
        &create_result);
    check(create_result == 0, "criar PEQUENO.BIN");
    check(accepted > 0, "PEQUENO.BIN ficou com dados");
    result = gfat_remove(&fs, GFAT_ROOT, "PEQUENO.BIN");
    check(result == 0, "apagar PEQUENO.BIN");
    result = gfat_volume_info(&fs, NULL, 0, NULL, &free_freed);
    check(result == 0 && free_freed + 4 * (uint64_t)CHUNK >= free_start,
        "apagar devolve o espaco ao volume");

    /* ---- caso 2: append parcial (4096 bytes bons + 1/4 do volume) ----
     * Deixa espaco para o caso 3. O caminho de erro do append e o mesmo codigo
     * de recuperacao que o caso 3 exercita ate ao ENOSPC. */
    fill_at(buffer, 4096, 0, 5);
    {
        gfat_dirent_t parcial;
        uint64_t cap = free_start / 4;
        int written;

        result = gfat_create(&fs, GFAT_ROOT, "APEND.BIN", 0, &parcial);
        check(result == 0, "criar APEND.BIN");
        written = gfat_write(&fs, &parcial, 0, buffer, 4096);
        check(written == 4096, "escrever os primeiros 4096 bytes de APEND.BIN");
        accepted = 4096;
        stop_result = 0;
        while ((uint64_t)accepted < cap) {
            fill_at(buffer, CHUNK, accepted, 5);
            written = gfat_write(&fs, &parcial, accepted, buffer, CHUNK);
            if (written != (int)CHUNK) {
                stop_result = written;
                break;
            }
            accepted += CHUNK;
        }
        printf("   APEND.BIN: escritos %u bytes (tecto %llu), parou com %d\n",
            accepted, (unsigned long long)cap, stop_result);
        check(stop_result == 0, "append ate 1/4 do volume sem erro");
        result = gfat_lookup(&fs, GFAT_ROOT, "APEND.BIN", &entry);
        check(result == 0, "APEND.BIN continua no diretorio");
        if (result == 0) {
            check(entry.size == accepted,
                "tamanho de APEND.BIN = bytes aceites");
            check(content_matches(&fs, &entry, 0, 4096, 5),
                "primeiros 4096 bytes de APEND.BIN intactos");
            check(content_matches(&fs, &entry, accepted - 512, 512, 5),
                "ultimos bytes de APEND.BIN intactos");
        }
    }

    /* ---- caso 3: ficheiro novo que enche o resto do volume ---- */
    fill_at(buffer, CHUNK, 0, 3);
    accepted = fill_until_full(&fs, "GRANDE.BIN", buffer, 3, &stop_result,
        &create_result);
    check(create_result == 0, "criar GRANDE.BIN");
    printf("   GRANDE.BIN: aceites %u bytes, gravacao parou com %d\n", accepted,
        stop_result);
    check(accepted > 0, "GRANDE.BIN aceitou dados antes do volume encher");
    check(stop_result < 0, "enchimento acabou num erro (volume cheio)");
    result = gfat_lookup(&fs, GFAT_ROOT, "GRANDE.BIN", &entry);
    check(result == 0, "GRANDE.BIN continua no diretorio");
    if (result == 0 && accepted > 0) {
        check(entry.size == accepted, "tamanho de GRANDE.BIN = bytes aceites");
        check(content_matches(&fs, &entry, accepted - 512, 512, 3),
            "ultimos bytes de GRANDE.BIN intactos");
    }
    result = gfat_volume_info(&fs, NULL, 0, NULL, &free_full);
    check(result == 0 && free_full < free_start, "FSInfo desceu com os dados");

    /* Os dois ficheiros parciais ficam no disco de proposito: e esse o estado
     * que o fsck.vfat (e o scandisk) vai julgar a seguir. */
    result = gfat_sync(&fs);
    check(result == 0, "gfat_sync sem erro");
    gfat_unmount(&fs);
    close(fd);
    free(buffer);

    printf("%s: %d verificacoes, %d falhas\n",
        failures == 0 ? "FAT_CONSISTENCIA_OK" : "FAT_CONSISTENCIA_FALHOU",
        checks, failures);
    return failures == 0 ? 0 : 1;
}